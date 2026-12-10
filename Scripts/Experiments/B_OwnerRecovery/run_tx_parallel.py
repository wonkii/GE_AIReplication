#!/usr/bin/env python3
"""Run isolated UE editor workers and merge the existing TX validation CSVs.
Python 3.9+, standard library only. Run from PowerShell with the source editor closed.
"""
import argparse
import csv
import json
import os
from pathlib import Path
import shutil
import socket
import stat
import subprocess
import sys
import tempfile
import time
import uuid

COUNT = 54
MAP = '/Game/Research/OwnerRecovery/Maps/Lv_LocalRubberbandCompare'
DIRS = ('Config', 'Content', 'Source', 'Plugins', 'Binaries', 'Build', 'Shaders', 'Resources', 'Scripts', 'Tools')


def assigned(index, workers, amr=False):
    return {i for i in range(108 if amr else COUNT) if (i // (6 if amr else 3)) % workers == index}


def port_available(port):
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as tcp, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
            tcp.bind(('0.0.0.0', port))
            udp.bind(('0.0.0.0', port))
        return True
    except OSError:
        return False


def clone_project(project, target):
    target.mkdir()
    for f in project.iterdir():
        if f.is_file() and f.suffix.lower() in ('.uproject', '.uplugin'):
            shutil.copy2(f, target / f.name)
    for name in DIRS:
        if (project / name).is_dir():
            shutil.copytree(project / name, target / name, ignore=shutil.ignore_patterns('.git', '__pycache__'))
    # Fresh Saved, no original user/session data copied. Keep workers ticking in background.
    p = target / 'Saved/Config/WindowsEditor/EditorPerProjectUserSettings.ini'
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text('[/Script/UnrealEd.EditorPerformanceSettings]\nbThrottleCPUWhenNotForeground=False\n', encoding='utf-8')


def worker_args(editor, clone, project_name, index, count, port, log, amr=False):
    return [str(editor), str(clone / project_name), MAP,
            '-unattended', '-NoSplash', '-NoSound', '-NoLiveCoding', '-TxAutoWorker',
            f'-ABSLOG={log}', f'-TxWorkerIndex={index}', f'-TxWorkerCount={count}', f'-TxWorkerPort={port}'] + (['-AmrAutoSuite'] if amr else [])


def run_dirs(clone, amr=False):
    root = clone / ('Saved/AmrTests' if amr else 'Saved/TxTests')
    return sorted(p for p in root.iterdir() if p.is_dir()) if root.is_dir() else []


def case_ids(path):
    result = set()
    for f in path.glob('case_*_meta.csv'):
        with f.open(encoding='utf-8-sig', newline='') as stream:
            rows = list(csv.DictReader(stream))
        if len(rows) != 1:
            raise ValueError(f'Invalid metadata: {f}')
        i = int(rows[0]['id'])
        if i in result or f.name != f'case_{i:03d}_meta.csv':
            raise ValueError(f'Duplicate or wrong metadata filename: {f}')
        result.add(i)
    return result


def stop_process(p):
    if p.poll() is not None:
        return
    if os.name == 'nt':
        subprocess.run(['taskkill', '/PID', str(p.pid), '/T', '/F'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
    else:
        p.terminate()
    try:
        p.wait(timeout=15)
    except subprocess.TimeoutExpired:
        p.kill()
        p.wait(timeout=15)


def monitor(workers, timeout, startup_timeout):
    last = None
    while True:
        now = time.monotonic()
        counts = []
        for w in workers:
            dirs = run_dirs(w['clone'], w.get('amr',False))
            counts.append(sum(len(list(d.glob('case_*_meta.csv'))) for d in dirs))
            p = w['process']
            if p.poll() is None:
                if not dirs and now - w['started'] > startup_timeout:
                    w['issue'] = 'startup_timeout'
                    stop_process(p)
                elif now - w['started'] > timeout:
                    w['issue'] = 'worker_timeout'
                    stop_process(p)
        snapshot = tuple((n,w['process'].poll()) for n,w in zip(counts,workers))
        if snapshot != last:
            print(' | '.join(f'Worker {w["index"]}: {n}/{len(w["expected"])}' + (f' (exit {rc})' if rc is not None else '') for w,(n,rc) in zip(workers,snapshot)), flush=True)
            last = snapshot
        if all(w['process'].poll() is not None for w in workers):
            return
        time.sleep(2)


def cleanup_workspace(workspace):
    """Only called for our freshly created, independent temporary copies."""
    def remove_readonly(func, path, exc_info):
        if not isinstance(exc_info[1], PermissionError) or os.path.islink(path):
            raise exc_info[1]
        os.chmod(path, stat.S_IREAD | stat.S_IWRITE)
        func(path)
    for attempt in range(3):
        try:
            if workspace.exists():
                shutil.rmtree(workspace, onerror=remove_readonly)
            return None
        except OSError as exc:
            if attempt == 2:
                return str(exc)
            time.sleep(1)


def collect(workers, output, analyzer, amr=False):
    expected_count = 108 if amr else COUNT
    copied = []
    records = []
    usable_ids = set()
    for w in workers:
        target = output / f'worker_{w["index"]:02d}'
        target.mkdir(exist_ok=True)
        dirs = run_dirs(w['clone'], w.get('amr',False))
        item = dict(worker=w['index'], port=w['port'], expected=sorted(w['expected']),
                    exit_code=w['process'].poll() if w.get('process') else None, issue=w.get('issue'), recorded=[], status='missing')
        if len(dirs) != 1:
            item['issue'] = item['issue'] or f'expected_one_run_found_{len(dirs)}'
        for d in dirs:
            dest = target / d.name
            shutil.copytree(d, dest)
            try:
                ids = case_ids(dest)
                if not ids <= w['expected'] or ids & usable_ids or len(dirs) != 1:
                    raise ValueError('Wrong worker assignment, duplicate IDs, or multiple runs')
                usable_ids |= ids
                copied.append(dest)
                item['recorded'] = sorted(ids)
                status = dest / 'suite_status.txt'
                item['status'] = status.read_text(encoding='utf-8-sig').strip() if status.exists() else 'missing'
            except (OSError, ValueError, KeyError) as e:
                item['issue'] = str(e)
        records.append(item)
    analysis_rc = None
    summary = output / ('amr_test_summary.csv' if amr else 'tx_test_summary.csv')
    if usable_ids:
        analysis_rc = subprocess.run([sys.executable, str(analyzer), *map(str, copied), '--out', str(summary)], check=False).returncode
    verdicts = {}
    statuses = {}
    if summary.exists() and analysis_rc == 0:
        with summary.open(encoding='utf-8-sig', newline='') as f:
            for row in csv.DictReader(f):
                v = row['verdict']
                verdicts[v] = verdicts.get(v, 0) + 1
                status = row['status']
                statuses[status] = statuses.get(status, 0) + 1
    complete = len(usable_ids) == expected_count and analysis_rc == 0 and all(r['status']=='finished' and not r['issue'] and r['exit_code']==0 and r['recorded']==r['expected'] for r in records)
    measured = statuses.get('complete', 0)
    evaluated = sum(verdicts.get(v, 0) for v in (('MEASURED',) if amr else ('BASELINE_OK', 'BASELINE_CHECK', 'PASS_TARGETS', 'CHECK')))
    validation_complete = complete and measured == expected_count and evaluated == expected_count
    report = dict(execution_complete=complete, recorded_cases=len(usable_ids), expected_cases=expected_count,
                  measurement_complete_cases=measured, evaluated_cases=evaluated,
                  validation_complete=validation_complete, case_status_counts=statuses,
                  analysis_exit_code=analysis_rc, verdict_counts=verdicts, workers=records)
    (output / 'run_manifest.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    print(json.dumps({k:v for k,v in report.items() if k!='workers'}, indent=2), flush=True)
    return report


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--project', type=Path, default=Path(__file__).resolve().parents[3])
    ap.add_argument('--editor', type=Path, default=Path(r'C:\Program Files\Epic Games\Engines\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe'))
    ap.add_argument('--workers', type=int, default=2, choices=range(1,5))
    ap.add_argument('--base-port', type=int, default=17800)
    ap.add_argument('--startup-timeout', type=float, default=600, help='Seconds before first run directory must exist')
    ap.add_argument('--timeout', type=float, default=1800, help='Maximum seconds per worker including startup')
    ap.add_argument('--workspace', type=Path, help='Parent directory for temporary project copies (outside original project)')
    ap.add_argument('--amr', action='store_true', help='Run paired AMR OFF/ON 108 cases')
    ap.add_argument('--keep-workers', action='store_true')
    args = ap.parse_args()
    project = args.project.resolve(); editor = args.editor.resolve()
    name = 'GE_AIReplication.uproject'
    analyzer = project / ('Tools/Analysis/B_OwnerRecovery/analyze_amr_tests.py' if args.amr else 'Tools/Analysis/B_OwnerRecovery/analyze_tx_tests.py')
    if not (project / name).is_file() or not editor.is_file() or not analyzer.is_file():
        ap.error('Project, editor, or analyzer not found; check --project and --editor.')
    if not (project / 'Binaries/Win64/UnrealEditor-GE_AIReplication.dll').is_file():
        ap.error('Build Development Editor before running.')
    if args.startup_timeout <= 0 or args.timeout <= args.startup_timeout:
        ap.error('Require 0 < startup-timeout < timeout.')
    # Source editor must be closed. Avoid copying live binaries/unsaved state.
    if os.name == 'nt':
        for image in ('UnrealEditor.exe', 'UnrealEditor-Cmd.exe'):
            check = subprocess.run(['tasklist','/FI',f'IMAGENAME eq {image}','/FO','CSV','/NH'],capture_output=True,text=True,errors='replace',check=True)
            if image.lower() in check.stdout.lower():
                ap.error('Close all Unreal Editor instances before running.')
    ports = [args.base_port + 10*i for i in range(args.workers)]
    if any(not 1024 <= p <= 65000 or not port_available(p) for p in ports):
        ap.error('Worker port unavailable; choose another --base-port.')
    parent = (args.workspace or project.parent).resolve()
    if parent == project or project in parent.parents:
        ap.error('Workspace must be outside the source project.')
    parent.mkdir(parents=True, exist_ok=True)
    # Conservative disk estimate; no hardlinks, no sharing mutable project files.
    size = sum(f.stat().st_size for n in DIRS if (project/n).is_dir() for f in (project/n).rglob('*') if f.is_file())
    if shutil.disk_usage(parent).free < size*args.workers + 2*1024**3:
        ap.error('Insufficient workspace disk space for worker copies.')
    output = project / ('Saved/AmrParallel' if args.amr else 'Saved/TxParallel') / (time.strftime('%Y%m%d_%H%M%S')+'_'+uuid.uuid4().hex[:8])
    output.mkdir(parents=True)
    workspace = Path(tempfile.mkdtemp(prefix='tx_workers_', dir=parent))
    workers = []
    complete = False
    try:
        for i,port in enumerate(ports):
            clone = workspace / f'worker_{i:02d}'
            print(f'Preparing worker {i}: {clone}', flush=True)
            clone_project(project, clone)
            workers.append(dict(index=i, port=port, clone=clone, expected=assigned(i,args.workers,args.amr), amr=args.amr))
        for w in workers:
            log = output / f'worker_{w["index"]:02d}_editor.log'
            command = worker_args(editor,w['clone'],name,w['index'],args.workers,w['port'],log,args.amr)
            print(f'Starting worker {w["index"]} on port {w["port"]}',flush=True)
            w['process'] = subprocess.Popen(command, cwd=w['clone'])
            w['started'] = time.monotonic()
        monitor(workers,args.timeout,args.startup_timeout)
    except KeyboardInterrupt:
        print('Interrupted; collecting available results.',flush=True)
        for w in workers: w['issue']='interrupted'
    except Exception as e:
        print(f'Launcher error: {e}',file=sys.stderr,flush=True)
        for w in workers: w['issue']=str(e)
    finally:
        for w in workers:
            if w.get('process'): stop_process(w['process'])
        # If collection itself fails, leave copies intact for manual retrieval.
        report = collect(workers,output,analyzer,args.amr)
        if args.keep_workers or not report['validation_complete']:
            report['workspace_cleanup'] = 'retained'
            report['workspace_path'] = str(workspace)
            print(f'Worker copies retained: {workspace}',flush=True)
        else:
            error = cleanup_workspace(workspace)
            report['workspace_cleanup'] = 'failed' if error else 'removed'
            if error:
                report['workspace_path'] = str(workspace)
                report['workspace_cleanup_error'] = error
                print(f'Warning: temporary folder cleanup failed: {error}',file=sys.stderr,flush=True)
        (output / 'run_manifest.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
        print(f'Results: {output}',flush=True)
    if not report['execution_complete']:
        return 1
    return 0 if report['validation_complete'] else 2


if __name__ == '__main__':
    sys.exit(main())
