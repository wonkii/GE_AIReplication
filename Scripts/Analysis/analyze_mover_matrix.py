"""J-run analysis. Callback root snapshots are NOT the internal ShouldReconcile operands."""
import argparse,csv,math
from collections import defaultdict
from pathlib import Path
from statistics import median
from analyze_mover_research import read,num,vec,dist,pct

NAMES=[f'N0_A{a:03}' for a in (0,45,90,135,180)]+[f'TX0500_A{a:03}' for a in (0,45,90,135,180)]+['TX0100_A180','TX0250_A180','TX1000_A180','TX1200_A180','RX0500_A180','BOTH0500_A180']
ORDER=[NAMES[(i%16*5+i//16*3)%16] for i in range(80)]

def group(rows,key):
    out=defaultdict(list)
    for r in rows: out[int(r[key])].append(r)
    return out

def check(events,samples,ticks):
    issues=[]
    if not events or events[-1]['event']!='run_complete' or events[-1]['detail']!='all_matrix_trials': issues.append('run not complete')
    for kind in ('trial_start','trial_complete','turn','release'):
        seq=[(int(e['research_trial']),e['condition']) for e in events if e['event']==kind]
        if seq!=list(enumerate(ORDER,1)): issues.append(f'{kind}: sequence mismatch')
    E,S,T=group(events,'research_trial'),group(samples,'research_trial'),group(ticks,'trial')
    for i,name in enumerate(ORDER,1):
        es=E[i]; rs=S[i]; ts=T[i]
        if not rs or not ts: issues.append(f'{i}: samples/ticks missing'); continue
        if any(r['condition']!=name for r in rs+ts): issues.append(f'{i}: condition mismatch')
        times=[float(r['auto_trial_s']) for r in rs]
        if times[0]>.25 or times[-1]<7.25 or any(not 0<b-a<=.25 for a,b in zip(times,times[1:])): issues.append(f'{i}: sample coverage')
        if any(vec(r,p) is None for r in rs for p in ('root','visual','camera','server','script_intent')): issues.append(f'{i}: missing sample vectors')
        if len({r['segment'] for r in rs})!=1 or any(r['mode']!='3' for r in rs): issues.append(f'{i}: pawn/segment mismatch')
        starts=[e for e in es if e['event']=='burst_start']; ends=[e for e in es if e['event']=='burst_end']; sham=[e for e in es if e['event']=='sham_start']
        expected=0 if name.startswith('N0') else 1
        if len(starts)!=expected or len(ends)!=expected or len(sham)!=1-expected: issues.append(f'{i}: fault count')
        if expected and len(starts)==len(ends)==1:
            target=int(name.split('_')[0][-4:])/1000
            elapsed=float(ends[0]['auto_time_s'])-float(starts[0]['auto_time_s'])
            if not target-.002<=elapsed<=target+.06: issues.append(f'{i}: fault duration {elapsed:.3f} vs {target}')
        for role in ('server','client'):
            rr=[r for r in ts if r['role']==role]
            if len(rr)<100: issues.append(f'{i}: {role} tick coverage')
    return issues

def valid(r):
    return (num(r,'frame') is not None and num(r,'frame')>=0 and num(r,'frame')==num(r,'cache_frame') and num(r,'base_ms') is not None and num(r,'cache_base_ms') is not None and abs(num(r,'base_ms')-num(r,'cache_base_ms'))<.01 and vec(r,'root') is not None)

def summarize_ticks(rows):
    # Same tick label and cache time; first non-resim prediction is distinct from latest replay.
    server={}; first={}; latest={}; revisions=[]; used=0
    for r in rows:
        if not valid(r): continue
        used+=1; f=(int(r['frame']),round(float(r['base_ms']),2),round(float(r['step_ms']),2))
        if r['role']=='server' and r['resim']=='0': server.setdefault(f,r)
        if r['role']=='client':
            if r['resim']=='0': first.setdefault(f,r)
            if r['resim']=='1' and f in latest:
                revisions.append(dist(vec(r,'root'),vec(latest[f],'root')))
            latest[f]=r
    matched=first.keys()&server.keys()
    errors=[dist(vec(first[f],'root'),vec(server[f],'root')) for f in matched]
    input_delta=[]; angles=[]; velocity_delta=[]
    for f in matched:
        a,b=vec(first[f],'input'),vec(server[f],'input')
        if a is not None and b is not None:
            input_delta.append(dist(a,b))
            na,nb=math.hypot(*a[:2]),math.hypot(*b[:2])
            if na>.1 and nb>.1: angles.append(math.degrees(math.acos(max(-1,min(1,(a[0]*b[0]+a[1]*b[1])/(na*nb))))))
        va=tuple(num(first[f],k) for k in ('vx','vy','vz')); vb=tuple(num(server[f],k) for k in ('vx','vy','vz'))
        if None not in va+vb: velocity_delta.append(dist(va,vb))
    return dict(tick_rows=len(rows),cache_matched_rows=used,cache_match_fraction=used/len(rows) if rows else None,first_client_frames=len(first),matched_frames=len(matched),frame_match_fraction=len(matched)/len(first) if first else None,observed_first_prediction_gap_max_cm=max(errors,default=None),observed_first_prediction_gap_p95_cm=pct(errors,.95),input_pairs=len(input_delta),input_mismatch_fraction=sum(d>.1 for d in input_delta)/len(input_delta) if input_delta else None,max_input_angle_deg=max(angles,default=None),matched_velocity_gap_max_cm=max(velocity_delta,default=None),observed_replay_revision_count=len(revisions),observed_replay_revision_max_cm=max(revisions,default=None))

def summarize_samples(rs,es,rb):
    start=next(e for e in es if e['event'] in ('burst_start','sham_start')); turn=next(e for e in es if e['event']=='turn')
    end=next((e for e in es if e['event']=='burst_end'),start)
    fault=float(start['auto_time_s']); recovery=float(end['auto_time_s']); turn_t=float(turn['auto_time_s'])
    # Common turn-relative window (not recovery-relative) for fair sham comparison.
    w0,w1=turn_t,turn_t+2.4
    jumps=defaultdict(list); reverse=0.; lateral=0.; roll_steps=[]; rb_count=0
    for a,b in zip(rs,rs[1:]):
        ta,tb=float(a['time_s']),float(b['time_s']); dt=tb-ta
        if not 0<dt<=.25 or not (w0<=ta and tb<=w1): continue
        for p in ('root','visual','camera'): jumps[p].append(dist(vec(a,p),vec(b,p)))
        va,vb=vec(a,'visual'),vec(b,'visual'); u=vec(b,'script_intent')
        if u is not None and math.hypot(*u[:2])>.1:
            dx,dy=vb[0]-va[0],vb[1]-va[1]; reverse+=max(0,-dx*u[0]-dy*u[1]); lateral+=abs(-dx*u[1]+dy*u[0])
        if int(b['mover_rollbacks'])>int(a['mover_rollbacks']): roll_steps.append(dist(vec(a,'root'),vec(b,'root')))
    rb_count=sum(w0<=float(e['time_s'])<=w1 for e in rb)
    return dict(actual_fault_s=recovery-fault,turn_after_fault_s=turn_t-fault,rollbacks_in_window=rb_count,observed_root_step_max_cm=max(jumps['root'],default=None),visual_step_max_cm=max(jumps['visual'],default=None),camera_step_max_cm=max(jumps['camera'],default=None),rollback_interval_root_step_max_cm=max(roll_steps,default=None),reverse_cm_raw=reverse,lateral_cm_raw=lateral,server_now_gap_max_cm=max((num(r,'server_now_gap_cm') or 0 for r in rs if w0<=float(r['time_s'])<=w1),default=None))

def write(path,rows):
    if not rows:return
    with path.open('w',encoding='utf-8-sig',newline='') as f:
        w=csv.DictWriter(f,fieldnames=list(rows[0]));w.writeheader();w.writerows(rows)

def main():
    ap=argparse.ArgumentParser();ap.add_argument('folder',type=Path);args=ap.parse_args();p=args.folder
    events,samples,ticks,rb=[read(p/n) for n in ('auto_events.csv','samples.csv','simulation_ticks.csv','mover_rollbacks.csv')]
    issues=check(events,samples,ticks)
    if issues: raise SystemExit('INVALID RUN:\n'+'\n'.join(issues))
    E,S,T,R=group(events,'research_trial'),group(samples,'research_trial'),group(ticks,'trial'),group(rb,'research_trial')
    rows=[dict(trial=i,condition=name,**summarize_samples(S[i],E[i],R[i]),**summarize_ticks(T[i])) for i,name in enumerate(ORDER,1)]
    # Matched sham excess: compare to median of same direction, not to a different movement pattern.
    for row in rows:
        sham='N0_'+row['condition'].split('_')[-1]
        refs=[r for r in rows if r['condition']==sham]
        for k in ('reverse_cm_raw','lateral_cm_raw','visual_step_max_cm'):
            row[k+'_minus_sham_median']=row[k]-median(r[k] for r in refs)
    write(p/'matrix_trial_metrics.csv',rows)
    summary=[]
    for name in NAMES:
        rr=[r for r in rows if r['condition']==name]; out={'condition':name,'n':len(rr)}
        for k in rows[0]:
            if k in ('trial','condition'): continue
            vals=[r[k] for r in rr if r[k] is not None];out[k+'_median']=median(vals) if vals else None
        summary.append(out)
    write(p/'matrix_condition_metrics.csv',summary)
    print('Complete: 80 trials. Inspect cache_match_fraction and frame_match_fraction before interpreting tick estimates.')
    if any((r['frame_match_fraction'] or 0)<.8 for r in rows): print('WARNING: <80% frame match in one or more trials; do not treat these snapshots as true reconcile errors.')
if __name__=='__main__':main()
