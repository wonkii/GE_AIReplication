#!/usr/bin/env python3
"""Merge one or more Saved/TxTests/<GUID> runs, never silently pool duplicate cases."""
import argparse, bisect, csv, math, statistics
from pathlib import Path
PATTERNS = ['STRAIGHT','START','STOP','TURN90','REVERSE','WALL']
LOSSES = [0.,.25,1.2]

def read(p):
    with p.open(encoding='utf-8-sig', newline='') as f: return list(csv.DictReader(f))
def dist(a,b): return math.hypot(a[0]-b[0],a[1]-b[1])
def series(rows, prefix): return [(float(r[prefix+'_x']),float(r[prefix+'_y'])) for r in rows]
def interp(ts, xy, t):
    i=bisect.bisect_left(ts,t)
    if i==0: return xy[0]
    if i==len(ts): return xy[-1]
    a=(t-ts[i-1])/(ts[i]-ts[i-1]); return tuple(x+(y-x)*a for x,y in zip(xy[i-1],xy[i]))
def trace(ts,xy,a,b):
    n=max(1,math.ceil((b-a)*60)); step=(b-a)/n
    pts=[interp(ts,xy,a+i*step) for i in range(n+1)]
    ds=[dist(x,y) for x,y in zip(pts,pts[1:])]
    return sum(ds), max(ds)/step

def analyze(meta, directory, baselines):
    i=int(meta['id']); p=meta['pattern']; loss=float(meta['loss_s']); rep=int(meta['repeat']); stem=f'case_{i:03d}_'
    out={'id':i,'pattern':p,'loss_s':loss,'repeat':rep,'status':meta['status'],'verdict':'INCOMPLETE'}
    if meta['status']!='complete': return out
    try:
        rows=read(directory/(stem+'samples.csv')); ct=read(directory/(stem+'client_inputs.csv')); st=read(directory/(stem+'server_inputs.csv'))
        ts=[float(r['time']) for r in rows]; d=series(rows,'display'); root=series(rows,'root'); native=series(rows,'native'); server=series(rows,'server')
        if len(ts)<100 or ts[0]>0 or ts[-1]<6.3 or any(not math.isfinite(t) for t in ts) or any(y<=x for x,y in zip(ts,ts[1:])): raise ValueError('sample coverage/time')
        if not all(math.isfinite(v) for a in (d,root,native,server) for pt in a for v in pt): raise ValueError('non-finite positions')
        if not ct or not st: raise ValueError('missing input logs')
        a=float(meta['loss_start']); b=float(meta['loss_end']); vmax=float(meta['max_speed']); rad=float(meta['capsule_radius']); face=float(meta['wall_face'])
        if not (1<=a<=1.05 and abs((b-a)-loss)<=.05 and vmax>0): raise ValueError('fault timing/settings')
        loss_rows=[r for r in rows if a<=float(r['time'])<b]
        if loss>0 and not loss_rows: raise ValueError('missing loss samples')
        if any(int(r['loss'])!=(1 if loss>0 else 0) for r in loss_rows): raise ValueError('loss state mismatch')
        max_gap=max(y-x for x,y in zip(ts,ts[1:])); out['max_sample_gap_ms']=round(max_gap*1000,3); out['median_fps']=round(1/statistics.median(y-x for x,y in zip(ts,ts[1:])),2)
        out['isolated_loss_fraction']=round(sum(int(r['isolated']) for r in loss_rows)/len(loss_rows),3) if loss_rows else ''
        out['fallback_frames']=sum(int(r['fallback']) for r in rows)
        # Diagnostics only: preserve all existing verdict criteria. A false positive or
        # increased normal input lag must not be hidden by a faster loss detector.
        out['input_history_count']=meta.get('input_history_count','')
        pre_rows=[r for r in rows if .2<=float(r['time'])<a and int(r['client_ack'])>0]
        if pre_rows:
            backlogs=[(int(r['produced'])-int(r['client_ack'])) & 0xffffffff for r in pre_rows]
            out['pre_loss_ack_backlog_median']=statistics.median(backlogs)
            out['pre_loss_ack_backlog_max']=max(backlogs)
            out['pre_loss_root_server_gap_cm']=round(statistics.median(dist((float(r['root_x']),float(r['root_y'])),(float(r['server_x']),float(r['server_y']))) for r in pre_rows),3)
        first_isolated=next((float(r['time']) for r in rows if float(r['time'])>=a and int(r['isolated']) and r['phase']=='Local prediction'),None)
        out['first_local_prediction_ms']=round((first_isolated-a)*1000,3) if first_isolated is not None and loss>0 else ''
        out['pre_loss_isolated_frames']=sum(int(r['isolated']) for r in rows if .2<=float(r['time'])<a)
        out['normal_isolated_frames']=sum(int(r['isolated']) for r in rows) if loss==0 else ''

        out['final_display_native_cm']=round(dist(d[-1],native[-1]),4); out['final_display_root_cm']=round(dist(d[-1],root[-1]),4); out['final_root_server_cm']=round(dist(root[-1],server[-1]),4)
        gaps=[dist(x,y) for x,y in zip(d,native)]; out['peak_display_native_cm']=round(max(gaps),3)
        # Time after the fault until the final continuous normal segment (at least 0.2 s).
        bad=[j for j,r in enumerate(rows) if ts[j]>=b and (gaps[j]>1 or r['phase']!='Normal')]
        settle=ts[bad[-1]+1]-b if bad and bad[-1]+1<len(ts) else (0. if not bad else math.inf)
        out['recovery_s']=round(settle,3) if math.isfinite(settle) else ''
        out['recovery_peak_speed_cm_s']=round(trace(ts,d,b,min(b+3.,ts[-1]))[1],3)
        out['recovery_max_frame_step_cm']=round(max((dist(d[j-1],d[j]) for j in range(1,len(ts)) if b<=ts[j]<=b+3.),default=0.),3)
        # A repeated sequence on different server frames is native hold-last-input, not double processing of a new input.
        client={int(r['sequence']):(float(r['input_x']),float(r['input_y'])) for r in ct if int(r['sequence'])>0}
        if not client: raise ValueError('no client sequences')
        seqs=[int(r['sequence']) for r in st if int(r['sequence'])>0]
        if not seqs: raise ValueError('no server sequences')
        seen=set(seqs); shared=set(client)&seen
        out['produced_unique']=len(client); out['consumed_unique_matched']=len(shared); out['unobserved_sequences']=len(set(client)-seen)
        epoch=float(meta['start_wall_time'])
        during={int(r['sequence']) for r in ct if epoch+a<=float(r['wall_time'])<epoch+b and int(r['sequence'])>0}
        later={int(r['sequence']) for r in st if float(r['wall_time'])>=epoch+b and int(r['sequence'])>0}
        out['loss_generated_inputs']=len(during); out['loss_inputs_observed_after_restore']=len(during&later)
        out['loss_inputs_never_observed']=len(during-seen)
        before=[int(r['client_ack']) for r in rows if float(r['time'])<a]
        out['ack_progress_after_restore']=int(bool(before) and int(rows[-1]['client_ack'])>before[-1])
        out['held_sequence_ticks']=sum(x==y for x,y in zip(seqs,seqs[1:]))
        out['server_sequence_regressions']=sum(y<x for x,y in zip(seqs,seqs[1:]))
        frames=[int(r['server_frame']) for r in st]; out['duplicate_server_frames']=len(frames)-len(set(frames))
        out['input_payload_mismatch']=sum(dist(client[int(r['sequence'])],(float(r['input_x']),float(r['input_y'])))>1e-4 for r in st if int(r['sequence']) in shared)
        out['wall_penetration_cm']=''; out['wall_contact_observed']=''
        if p=='WALL':
            out['wall_penetration_cm']=round(max(0.,max(pt[0]+rad-face for v in (d,root,server) for pt in v)),3)
            out['wall_contact_observed']=int(max(pt[0]+rad for pt in server)>=face-5 and max(pt[0]+rad for pt in d)>=face-5)
        if max_gap>.05 or out['median_fps']<55 or not shared:
            out['verdict']='INVALID_TIMING_OR_INPUT'; return out
        valid=(out['server_sequence_regressions']==0 and out['duplicate_server_frames']==0 and out['input_payload_mismatch']==0 and out['final_display_native_cm']<=1 and out['final_display_root_cm']<=1 and out['final_root_server_cm']<=1 and out['recovery_s']!='' and out['ack_progress_after_restore']==1)
        if p=='WALL': valid=valid and out['wall_penetration_cm']<=2 and out['wall_contact_observed']==1
        if loss==0:
            pre=dist(interp(ts,d,.55),interp(ts,d,.95))/.4
            valid=valid and (pre<=5. if p=='START' else pre>=.8*vmax)
            out['normal_pre_loss_speed_cm_s']=round(pre,3)
            q0=interp(ts,d,1.8);q1=interp(ts,d,2.1);vx=(q1[0]-q0[0])/.3;vy=(q1[1]-q0[1])/.3
            if p in ('START','STOP','TURN90','REVERSE'):
                valid=valid and {'START':vx>=.8*vmax,'STOP':math.hypot(vx,vy)<=.1*vmax,'TURN90':vy>=.8*vmax,'REVERSE':vx<=-.8*vmax}[p]
            out['verdict']='BASELINE_OK' if valid else 'BASELINE_CHECK'; return out
        base=baselines.get((p,rep))
        if not base or base[0]['status']!='complete': out['verdict']='NO_BASELINE'; return out
        bm,bd=base
        if analyze(bm,bd,{})['verdict']!='BASELINE_OK': out['verdict']='INVALID_BASELINE'; return out
        br=read(bd/(f"case_{int(bm['id']):03d}_samples.csv")); bt=[float(r['time']) for r in br]; bp=series(br,'display')
        if len(bt)<100 or bt[0]>0 or bt[-1]<6.3 or any(y<=x or y-x>.05 for x,y in zip(bt,bt[1:])) or 1/statistics.median(y-x for x,y in zip(bt,bt[1:]))<55:
            out['verdict']='INVALID_BASELINE'; return out
        dd,ds=trace(ts,d,a,b); nd,ns=trace(bt,bp,a,b)
        out.update(loss_path_cm=round(dd,3),normal_path_cm=round(nd,3),loss_peak_speed_cm_s=round(ds,3),normal_peak_speed_cm_s=round(ns,3),path_error_cm=round(abs(dd-nd),3),peak_speed_error_cm_s=round(abs(ds-ns),3))
        # Include detection delay; compare displacements relative to the start to capture wrong-direction movement.
        n=max(1,math.ceil((b-a)*60)); d0=interp(ts,d,a); p0=interp(bt,bp,a)
        errs=[]
        for j in range(n+1):
            t=a+(b-a)*j/n; x=interp(ts,d,t); y=interp(bt,bp,t); errs.append(dist((x[0]-d0[0],x[1]-d0[1]),(y[0]-p0[0],y[1]-p0[1])))
        out['peak_relative_path_error_cm']=round(max(errs),3)
        # Compare time to a measurable input response; report without imposing a universal delay threshold.
        if p in ('START','STOP','TURN90','REVERSE'):
            def response(ti, pos):
                for j in range(1,91):
                    t=1.10+j/120.; v0=interp(ti,pos,t-1/120.); v1=interp(ti,pos,t)
                    vx=(v1[0]-v0[0])*120; vy=(v1[1]-v0[1])*120
                    hit={'START':vx>=.1*vmax,'STOP':math.hypot(vx,vy)<=.1*vmax,'TURN90':vy>=.1*vmax,'REVERSE':vx<=-.1*vmax}[p]
                    if hit: return round(t-1.10,4)
                return ''
            out['loss_input_response_s']=response(ts,d); out['normal_input_response_s']=response(bt,bp)
        valid=valid and out['recovery_peak_speed_cm_s']<=vmax+625. and abs(dd-nd)<=max(5.,nd*.05) and abs(ds-ns)<=max(25.,ns*.05) and max(errs)<=max(5.,nd*.05)
        out['verdict']='PASS_TARGETS' if valid else 'CHECK'
    except (OSError,KeyError,ValueError,IndexError,ZeroDivisionError) as e:
        out['verdict']='INVALID_DATA'; out['error']=str(e)
    return out

def main():
    ap=argparse.ArgumentParser(); ap.add_argument('runs',nargs='+',type=Path); ap.add_argument('--out',type=Path,default=Path('tx_test_summary.csv')); args=ap.parse_args()
    cases={}
    for directory in args.runs:
        for f in directory.glob('case_*_meta.csv'):
            m=read(f)[0]; i=int(m['id']); expected=(PATTERNS[(i//3)%6],LOSSES[i%3],i//18)
            if i not in range(54) or (m['pattern'],float(m['loss_s']),int(m['repeat']))!=expected: raise SystemExit(f'Wrong case metadata: {f}')
            if i in cases: raise SystemExit(f'Duplicate case {i}; select one run per shard.')
            cases[i]=(m,directory)
    if not cases: raise SystemExit('No case metadata found.')
    base={(m['pattern'],int(m['repeat'])):(m,d) for m,d in cases.values() if float(m['loss_s'])==0}
    result=[analyze(*cases[i],base) if i in cases else {'id':i,'pattern':PATTERNS[(i//3)%6],'loss_s':LOSSES[i%3],'repeat':i//18,'status':'missing','verdict':'INCOMPLETE'} for i in range(54)]
    keys=list(dict.fromkeys(k for r in result for k in r)); args.out.parent.mkdir(parents=True,exist_ok=True)
    with args.out.open('w',encoding='utf-8-sig',newline='') as f:
        w=csv.DictWriter(f,fieldnames=keys); w.writeheader(); w.writerows(result)
    from collections import Counter
    print(f'{len(cases)}/54 cases recorded; {dict(Counter(r["verdict"] for r in result))}; {args.out}')
    print('Input observation is not server approval of speculative display movement.')
if __name__=='__main__': main()
