#!/usr/bin/env python3
"""Run checkpoint v1 in isolated UE workers; optionally record each paired case with OBS.
Windows/UE 5.8 Development Editor. OBS is optional for quantitative runs.
"""
import argparse
import getpass
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import uuid

import run_tx_parallel as base
sys.path.insert(0,str(Path(__file__).resolve().parents[3]/'Tools'/'Analysis'/'B_OwnerRecovery'))
from analyze_amr_checkpoint import analyze, expected_ids


def atomic_text(path, value):
    tmp=path.with_suffix(path.suffix+'.tmp'); tmp.write_text(value,encoding='utf-8'); tmp.replace(path)


def json_file(path, obj):
    atomic_text(path,json.dumps(obj,indent=2,ensure_ascii=False)+'\n')


def run_dirs(clone):
    p=clone/'Saved/AmrCheckpointTests'
    return sorted(x for x in p.iterdir() if x.is_dir()) if p.is_dir() else []


def assigned(expected,index,workers):
    return {i for i in expected if i//6%workers==index}


def worker_command(editor,clone,index,workers,port,log,repeats,pair,record,visualize=False,technical_view=False,manual_record=False):
    cmd=base.worker_args(editor,clone,'GE_AIReplication.uproject',index,workers,port,log,False)
    cmd += ['-AmrCheckpointSuite',f'-CheckpointRepeats={repeats}','-ExecCmds=t.MaxFPS 60']
    if pair is not None: cmd.append(f'-CheckpointPair={pair}')
    if record: cmd.extend(['-CheckpointRecord','-CheckpointVisualize'])
    elif visualize or manual_record: cmd.append('-CheckpointVisualize')
    if manual_record: cmd.append('-CheckpointManualRecord')
    if technical_view and not manual_record: cmd.append('-CheckpointTechnicalView')
    return cmd


class Recorder:
    """One OBS recording at a time. Never stop a pre-existing user's recording."""
    def __init__(self,client,output):
        self.client=client; self.output=output; self.output.mkdir(parents=True,exist_ok=True)
        self.active=None; self.owned=False; self.entries={}; self.offset=None
        if self.client.get_record_status().output_active: raise RuntimeError('Stop existing OBS recording first.')

    def poll(self,dirs,expected):
        if self.active is not None:
            folder,i=self.active; status=self.client.get_record_status()
            if not status.output_active or status.output_paused: raise RuntimeError('OBS recording stopped or paused unexpectedly')
            epoch=folder/f'case_{i:03d}_epoch.flag'
            if self.offset is None and epoch.exists():
                try: t=float(epoch.read_text(encoding='utf-8-sig').strip())
                except (OSError,ValueError): return
                self.offset=max(0.,status.output_duration/1000.-t)
            if (folder/f'case_{i:03d}_meta.csv').exists(): self.finish()
            return
        for folder in dirs:
            for ready in sorted(folder.glob('case_*_ready.flag')):
                i=int(ready.name.split('_')[1]); ack=folder/f'case_{i:03d}_recording.flag'
                if i not in expected: raise RuntimeError(f'unexpected recording case {i}')
                if i in self.entries or ack.exists(): continue
                if (folder/f'case_{i:03d}_meta.csv').exists(): raise RuntimeError(f'case {i} ended before recording')
                if self.client.get_record_status().output_active: raise RuntimeError('OBS busy before start')
                # Ownership only after StartRecord succeeds; no unrelated recording is stopped.
                self.client.start_record(); self.owned=True; self.active=(folder,i); self.offset=None
                deadline=time.monotonic()+8
                while not self.client.get_record_status().output_active:
                    if time.monotonic()>deadline: raise RuntimeError('OBS StartRecord timeout')
                    time.sleep(.05)
                atomic_text(ack,'recording\n'); print(f'OBS: case {i:03d} started',flush=True); return

    def finish(self,interrupted=False):
        if not self.owned: return
        folder,i=self.active
        response=self.client.stop_record(); self.owned=False; self.active=None
        source=Path(response.output_path)
        deadline=time.monotonic()+10
        while not source.is_file() or source.stat().st_size==0:
            if time.monotonic()>deadline: raise RuntimeError(f'OBS output missing: {source}')
            time.sleep(.1)
        dest=self.output/f'case_{i:03d}_raw{source.suffix.lower()}'
        if dest.exists(): raise RuntimeError(f'video already exists: {dest}')
        # Move the actual path returned by OBS, not a guessed filename.
        shutil.move(str(source),str(dest))
        self.entries[i]=dict(case=i,raw=dest.name,approx_t0_video_s=self.offset,interrupted=interrupted)
        json_file(self.output/'recordings.json',self.entries)
        print(f'OBS: case {i:03d} saved: {dest.name}',flush=True)

    def close(self):
        if self.owned:
            try: self.finish(interrupted=True)
            except Exception as e: print(f'OBS cleanup failed; check OBS and recording directory: {e}',file=sys.stderr,flush=True)


def monitor(workers,timeout,startup_timeout,recorder=None):
    last=None
    while True:
        now=time.monotonic(); snapshot=[]
        for w in workers:
            dirs=run_dirs(w['clone']); p=w['process']; snapshot.append((sum(len(list(d.glob('case_*_meta.csv'))) for d in dirs),p.poll()))
            if p.poll() is None and ((not dirs and now-w['started']>startup_timeout) or now-w['started']>timeout):
                w['issue']='startup_timeout' if not dirs else 'worker_timeout'; base.stop_process(p)
        if tuple(snapshot)!=last:
            print(' | '.join(f'Worker {w["index"]}: {n}/{len(w["expected"])}'+(f' (exit {rc})' if rc is not None else '') for w,(n,rc) in zip(workers,snapshot)),flush=True); last=tuple(snapshot)
        if recorder:
            recorder.poll(run_dirs(workers[0]['clone']),workers[0]['expected'])
        if all(w['process'].poll() is not None for w in workers):
            if recorder and recorder.owned:
                # Allow the final metadata/epoch to be consumed after process exit.
                recorder.poll(run_dirs(workers[0]['clone']),workers[0]['expected'])
            return
        time.sleep(.1 if recorder else 1.)


def ffmpeg_run(ffmpeg,args):
    subprocess.run([str(ffmpeg),'-hide_banner','-loglevel','error','-nostdin','-n','-filter_threads','2','-filter_complex_threads','2',*args],check=True)


def check_video(ffprobe,path,min_duration=17.5):
    raw=subprocess.check_output([str(ffprobe),'-v','error','-select_streams','v:0','-show_entries','stream=duration,width,height:format=duration','-of','json',str(path)],text=True)
    data=json.loads(raw); stream=data['streams'][0]
    duration=float(stream.get('duration') or data['format']['duration'])
    if duration<min_duration or not int(stream['width']) or not int(stream['height']):
        raise ValueError(f'video too short or invalid: {path.name} ({duration:.2f}s)')


def make_videos(ffmpeg,ffprobe,output,entries,expected):
    """Trim to approximate trial t=0; retain raw files for verification/manual re-alignment."""
    errors=[]; completed=set(); paired=set()
    for i in sorted(expected):
        e=entries.get(i)
        if not e or e['interrupted'] or e['approx_t0_video_s'] is None:
            errors.append(f'case {i:03d}: recording/epoch missing'); continue
        dest=output/f'case_{i:03d}.mp4'
        try:
            ffmpeg_run(ffmpeg,['-ss',f'{e["approx_t0_video_s"]:.6f}','-i',str(output/e['raw']),'-t','18','-map','0:v:0','-an','-vf','fps=60,scale=1920:1080:force_original_aspect_ratio=decrease,pad=1920:1080:(ow-iw)/2:(oh-ih)/2,setsar=1','-c:v','libx264','-threads','4','-preset','fast','-crf','20','-pix_fmt','yuv420p','-movflags','+faststart',str(dest)])
            check_video(ffprobe,dest)
            completed.add(i)
        except (OSError,ValueError,KeyError,IndexError,subprocess.CalledProcessError) as exc: errors.append(f'case {i:03d}: {exc}')
    for pair in sorted({i//2 for i in expected}):
        if not {2*pair,2*pair+1}<=completed: continue
        try:
            ffmpeg_run(ffmpeg,['-i',str(output/f'case_{2*pair:03d}.mp4'),'-i',str(output/f'case_{2*pair+1:03d}.mp4'),'-filter_complex','[0:v]scale=960:540,setsar=1[l];[1:v]scale=960:540,setsar=1[r];[l][r]hstack=inputs=2:shortest=1[v]','-map','[v]','-an','-c:v','libx264','-threads','4','-preset','fast','-crf','20','-pix_fmt','yuv420p','-movflags','+faststart',str(output/f'pair_{pair:03d}_Native_left_AMR_right.mp4')]); check_video(ffprobe,output/f'pair_{pair:03d}_Native_left_AMR_right.mp4'); paired.add(pair)
        except (OSError,ValueError,KeyError,IndexError,subprocess.CalledProcessError) as exc: errors.append(f'pair {pair:03d}: {exc}')
    return dict(individual=len(completed),pairs=len(paired),errors=errors,complete=not errors and completed==expected and len(paired)==len(expected)//2)


def collect(workers,output,expected):
    dirs=[]; records=[]; seen=set()
    for w in workers:
        runs=run_dirs(w['clone']); target=output/f'worker_{w["index"]:02d}'; target.mkdir()
        issue=w.get('issue'); ids=set(); status='missing'
        for folder in runs:
            dest=target/folder.name; shutil.copytree(folder,dest); dirs.append(dest)
            try:
                found=base.case_ids(dest)
                if found&seen or not found<=w['expected']: raise ValueError('duplicate or wrong worker case')
                seen|=found; ids|=found
                flag=dest/'suite_status.txt'; status=flag.read_text(encoding='utf-8-sig').strip() if flag.exists() else 'missing'
            except (OSError,KeyError,ValueError) as e: issue=str(e)
        if len(runs)!=1: issue=issue or f'expected one run, found {len(runs)}'
        records.append(dict(worker=w['index'],expected=sorted(w['expected']),recorded=sorted(ids),status=status,issue=issue,exit_code=w['process'].poll() if w.get('process') else None))
    analysis=analyze(dirs,output/'checkpoint_summary.csv',expected)
    execution=seen==expected and all(not r['issue'] and r['recorded']==r['expected'] and r['status']=='finished' and r['exit_code']==0 for r in records)
    return dict(expected_cases=len(expected),recorded_cases=len(seen),execution_complete=execution,validation_complete=execution and analysis['complete'],analysis=analysis,workers=records)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--project',type=Path,default=Path(__file__).resolve().parents[3]); p.add_argument('--editor',type=Path,default=Path(r'C:\Program Files\Epic Games\Engines\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe'))
    p.add_argument('--workers',type=int,choices=range(1,5),default=None); p.add_argument('--repeats',type=int,choices=(1,3),default=None); p.add_argument('--pair',type=int,help='zero-based pair ID; e.g. 35 = M05 TX1200, repeat 1')
    p.add_argument('--manual-record',action='store_true',help='One repeat, one worker; 15s initial preparation; no OBS automation; clean ground trails and log progress'); p.add_argument('--record',action='store_true'); p.add_argument('--visualize',action='store_true'); p.add_argument('--technical-view',action='store_true'); p.add_argument('--obs-port',type=int,default=4455); p.add_argument('--ffmpeg',default='ffmpeg'); p.add_argument('--ffprobe',default=None); p.add_argument('--base-port',type=int,default=17800); p.add_argument('--workspace',type=Path); p.add_argument('--keep-workers',action='store_true'); p.add_argument('--startup-timeout',type=float,default=600); p.add_argument('--timeout',type=float,default=14400)
    args=p.parse_args()
    if args.manual_record:
        if args.record or args.workers not in (None,1) or args.repeats not in (None,1): p.error('--manual-record requires one worker and one repeat; cannot combine with --record.')
        args.visualize=True; args.technical_view=False; args.workers=1; args.repeats=1
    project=args.project.resolve(); editor=args.editor.resolve(); workers_n=args.workers or (1 if args.record or args.visualize or args.pair is not None else 2); repeats=args.repeats or (1 if args.record or args.visualize or args.pair is not None else 3)
    if (args.record or args.visualize or args.pair is not None) and workers_n!=1: p.error('Recording, visualization, and selected pair require one worker.')
    try: expected=expected_ids(repeats,args.pair)
    except ValueError as e: p.error(str(e))
    if os.name!='nt': p.error('UE checkpoint runner requires Windows.')
    if not (project/'GE_AIReplication.uproject').is_file() or not editor.is_file() or not (project/'Binaries/Win64/UnrealEditor-GE_AIReplication.dll').is_file(): p.error('Check project/editor paths and build Development Editor Win64 first.')
    if not 0<args.startup_timeout<args.timeout: p.error('Invalid timeouts.')
    for image in ('UnrealEditor.exe','UnrealEditor-Cmd.exe'):
        # tasklist returns exit code 1 when the filtered process does not exist;
        # that is the expected safe state before launching isolated workers.
        found=subprocess.run(['tasklist','/FI',f'IMAGENAME eq {image}','/FO','CSV','/NH'],capture_output=True,text=True,errors='replace',check=False)
        if image.lower() in found.stdout.lower(): p.error('Close all Unreal Editor instances first.')
    ports=[args.base_port+10*i for i in range(workers_n)]
    if any(not 1024<=port<=65000 or not base.port_available(port) for port in ports): p.error('Port unavailable; change --base-port.')
    parent=(args.workspace or project.parent).resolve()
    if parent==project or project in parent.parents: p.error('Workspace must be outside project.')
    parent.mkdir(parents=True,exist_ok=True)
    size=sum(f.stat().st_size for n in base.DIRS if (project/n).is_dir() for f in (project/n).rglob('*') if f.is_file())
    if shutil.disk_usage(parent).free<size*workers_n+2*1024**3: p.error('Insufficient space for worker copies.')
    obs=None; ffmpeg=None; ffprobe=None
    if args.record:
        try: import obsws_python
        except ImportError: p.error('Install OBS dependency: python -m pip install -r Scripts/Experiments/B_OwnerRecovery/requirements_checkpoint_recording.txt')
        ffmpeg=shutil.which(args.ffmpeg)
        if not ffmpeg: p.error('FFmpeg not found; install or pass --ffmpeg full path.')
        ffprobe=shutil.which(args.ffprobe or str(Path(ffmpeg).with_name('ffprobe.exe'))) or shutil.which(args.ffprobe or 'ffprobe')
        if not ffprobe: p.error('FFprobe not found; install FFmpeg full binaries or pass --ffprobe.')
        password=os.environ.get('RAVS_OBS_PASSWORD') or getpass.getpass('OBS WebSocket password: ')
        obs=obsws_python.ReqClient(host='127.0.0.1',port=args.obs_port,password=password,timeout=5)
        if obs.get_record_status().output_active: p.error('Stop existing OBS recording before starting.')
        if shutil.disk_usage(project).free<2*1024**3: p.error('Insufficient space for videos; check recording disk too.')
    output=project/'Saved/AmrCheckpointParallel'/(time.strftime('%Y%m%d_%H%M%S')+'_'+uuid.uuid4().hex[:8]); output.mkdir(parents=True)
    recorder=Recorder(obs,output/'videos') if obs else None
    workspace=Path(tempfile.mkdtemp(prefix='amr_checkpoint_',dir=parent)); workers=[]; report={}; failure=None
    try:
        for i,port in enumerate(ports):
            clone=workspace/f'worker_{i:02d}'; print(f'Preparing {clone}',flush=True); base.clone_project(project,clone)
            workers.append(dict(index=i,clone=clone,port=port,expected=assigned(expected,i,workers_n)))
        for w in workers:
            cmd=worker_command(editor,w['clone'],w['index'],workers_n,w['port'],output/f'worker_{w["index"]:02d}_editor.log',repeats,args.pair,args.record,args.visualize,args.technical_view,args.manual_record)
            w['process']=subprocess.Popen(cmd,cwd=w['clone']); w['started']=time.monotonic()
        monitor(workers,args.timeout,args.startup_timeout,recorder)
    except (Exception,KeyboardInterrupt) as e:
        failure=str(e) or type(e).__name__; print(f'Run interrupted: {failure}',file=sys.stderr,flush=True)
        for w in workers: w['issue']=w.get('issue') or failure
    finally:
        if recorder: recorder.close()
        for w in workers:
            if w.get('process'): base.stop_process(w['process'])
        try: report=collect(workers,output,expected)
        except Exception as e: report=dict(execution_complete=False,validation_complete=False,collection_error=str(e))
        report.update(suite='checkpoint_manual_v13' if args.manual_record else 'checkpoint_v1',repeats=repeats,pair=args.pair,record_requested=args.record,manual_record=args.manual_record,visualize=args.visualize,technical_view=args.technical_view,first_preroll_s=15 if args.manual_record else 1,subsequent_preroll_s=1,postroll_s=0 if args.manual_record else 3,launcher_error=failure)
        if recorder:
            try: report['video']=make_videos(ffmpeg,ffprobe,output/'videos',recorder.entries,expected)
            except (Exception,KeyboardInterrupt) as e: report['video']=dict(complete=False,errors=[str(e)])
        success=report.get('validation_complete',False) and (not recorder or report.get('video',{}).get('complete',False)) and not failure
        report['workspace_path']=str(workspace)
        if success and not args.keep_workers:
            error=base.cleanup_workspace(workspace); report['workspace_cleanup']='failed' if error else 'removed'
            if error: report['workspace_cleanup_error']=error
        else: report['workspace_cleanup']='retained'
        json_file(output/'run_manifest.json',report); print(f'Results: {output}',flush=True)
    return 0 if success else 2

if __name__=='__main__': raise SystemExit(main())
