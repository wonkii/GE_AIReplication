"""Summarize K-run baseline Mover observations. No inference of internal reconcile error."""
import argparse
import csv
import math
from collections import defaultdict
from pathlib import Path
from statistics import median

PROFILES = ('N0','L200_RX','L200_TX','L100_BOTH','J100_300_RX','J100_300_TX','P3_RX','P3_TX','BURST_BOTH')
ORDER = PROFILES + PROFILES[::-1] + PROFILES

def read(p):
    with p.open(encoding='utf-8-sig', newline='') as f:
        return list(csv.DictReader(f))

def num(r,k):
    try:
        x=float(r[k]); return x if math.isfinite(x) else None
    except (KeyError, ValueError, TypeError): return None

def vec(r,p):
    v=tuple(num(r,p+'_'+a) for a in 'xyz')
    return v if None not in v else None

def dist(a,b):
    return math.hypot(a[0]-b[0],a[1]-b[1])

def pct(xs,q):
    xs=sorted(x for x in xs if x is not None)
    if not xs: return None
    k=(len(xs)-1)*q; i=int(k)
    return xs[i]+(xs[min(i+1,len(xs)-1)]-xs[i])*(k-i)

def check(events,samples,rollbacks):
    issues=[]
    if not events or events[0]['event']!='run_start' or events[-1]['event']!='run_complete': issues.append('missing completed run')
    for event in ('trial_start','trial_complete','profile_start'):
        seq=[(int(e['research_trial']),e['condition']) for e in events if e['event']==event]
        if seq!=list(enumerate(ORDER,1)): issues.append('incorrect '+event+' order or coverage')
    for i,name in enumerate(ORDER,1):
        rs=[r for r in samples if int(r['research_trial'])==i]
        es=[e for e in events if int(e['research_trial'])==i]
        if not rs: issues.append(f'{i}: missing samples'); continue
        t=[float(r['auto_trial_s']) for r in rs]
        if t[0]>.5 or t[-1]<19.5 or any(not 0<b-a<=.5 for a,b in zip(t,t[1:])): issues.append(f'{i}: sample time coverage')
        if any(r['mode']!='3' or r['condition']!=name for r in rs): issues.append(f'{i}: wrong pawn or condition')
        if len({r['segment'] for r in rs})!=1: issues.append(f'{i}: split segment')
        if any(r['profile_applied']!='1' for r in rs if float(r['auto_trial_s'])>=5.3): issues.append(f'{i}: profile missing')
        if [e['detail'] for e in es if e['event']=='input']!=['W','S','release']*4: issues.append(f'{i}: input sequence')
        for event in ('burst_start','burst_end'):
            if sum(e['event']==event for e in es)!=(3 if name=='BURST_BOTH' else 0): issues.append(f'{i}: {event} count')
        for prefix in ('root','visual','camera','server'):
            if any(vec(r,prefix) is None for r in rs): issues.append(f'{i}: {prefix} missing')
        expected=max(int(r['mover_rollbacks']) for r in rs)
        actual=sum(int(e['research_trial'])==i for e in rollbacks)
        # A callback can arrive between the last sample and trial termination; flag rather than silently discard.
        if actual!=expected: issues.append(f'{i}: rollback count differs ({actual}/{expected})')
    return issues

def summarize(rows,rollbacks):
    # One row per post-tick observed server frame; use first observed predicted client frame.
    # This is an observational, same-frame-labelled proxy, NOT ShouldReconcile's state difference.
    server={}
    client={}
    for r in rows:
        sf=num(r,'server_last_sim_frame'); cf=num(r,'client_last_sim_frame')
        if sf is not None and sf>=0 and vec(r,'server') is not None: server[sf]=vec(r,'server')
        if cf is not None and cf>=0 and vec(r,'root') is not None: client.setdefault(cf,vec(r,'root'))
    active=[r for r in rows if float(r['auto_trial_s'])>=5.5]
    active_frames={num(r,'client_last_sim_frame') for r in active}
    matched=[dist(client[f],server[f]) for f in client.keys() & server.keys() & active_frames]
    jumps=defaultdict(list); speeds=defaultdict(list)
    reverse=0.; elapsed=0.; over=0.; event_frames=0; camera_jumps=[]
    rb_times=sorted(float(e['time_s']) for e in rollbacks)
    j=0
    for a,b in zip(rows,rows[1:]):
        if float(a['auto_trial_s'])<5.5: continue
        dt=float(b['time_s'])-float(a['time_s'])
        if not 0<dt<.25: continue
        elapsed+=dt
        for p in ('root','visual','camera'):
            x,y=vec(a,p),vec(b,p)
            if x is None or y is None: continue
            d=dist(x,y); jumps[p].append(d); speeds[p].append(d/dt)
        av,bv=vec(a,'visual'),vec(b,'visual')
        if av and bv:
            if dist(av,bv)/dt>750: over+=dt
            if a['auto_input']==b['auto_input'] and b['auto_input'] in ('W','S'):
                yaw=math.radians(float(b['auto_start_yaw'])); sign=1 if b['auto_input']=='W' else -1
                projection=sign*((bv[0]-av[0])*math.cos(yaw)+(bv[1]-av[1])*math.sin(yaw))
                reverse+=max(0,-projection)
        ta,tb=float(a['time_s']),float(b['time_s'])
        while j<len(rb_times) and rb_times[j]<=ta: j+=1
        if j<len(rb_times) and rb_times[j]<=tb:
            event_frames+=1
            if vec(a,'camera') and vec(b,'camera'): camera_jumps.append(dist(vec(a,'camera'),vec(b,'camera')))
    out={'samples':len(active),'observed_s':elapsed,'rollback_callbacks':len(rollbacks),'rollback_sample_intervals':event_frames,
         'visual_above_750_time_fraction':over/elapsed if elapsed else None,'reverse_input_cm_raw':reverse,
         'visual_offset_p95_cm':pct([num(r,'visual_offset_cm') for r in active],.95),
         'same_frame_pairs':len(matched),'active_client_frames':len({f for f in active_frames if f is not None and f>=0}),'same_frame_observed_gap_p95_cm':pct(matched,.95),
         'rollback_interval_camera_jump_max_cm':max(camera_jumps,default=None)}
    for p in ('root','visual','camera'):
        out[p+'_jump_max_cm']=max(jumps[p],default=None); out[p+'_speed_p95_cm_s']=pct(speeds[p],.95)
    return out

def rollback_intervals(rows,rollbacks):
    """Group callbacks by adjacent post-actor samples; report NET observed shift only."""
    ts=sorted(float(e['time_s']) for e in rollbacks)
    j=0; out=[]
    for a,b in zip(rows,rows[1:]):
        ta,tb=float(a['time_s']),float(b['time_s'])
        if float(a['auto_trial_s'])<5.5 or not 0<tb-ta<.25: continue
        while j<len(ts) and ts[j]<=ta: j+=1
        start=j
        while j<len(ts) and ts[j]<=tb: j+=1
        if j==start: continue
        record={'trial':b['research_trial'],'condition':b['condition'],'time_s':tb,'dt_s':tb-ta,'callback_count':j-start,'input_before':a['auto_input'],'input_after':b['auto_input']}
        yaw=math.radians(float(b['auto_start_yaw'])); sign={'W':1,'S':-1}.get(b['auto_input'])
        for prefix in ('root','visual','camera'):
            x,y=vec(a,prefix),vec(b,prefix)
            if x is None or y is None: continue
            dx,dy=y[0]-x[0],y[1]-x[1]
            record[prefix+'_dx_cm']=dx; record[prefix+'_dy_cm']=dy
            record[prefix+'_jump_cm']=math.hypot(dx,dy)
            record[prefix+'_signed_input_cm']=sign*(dx*math.cos(yaw)+dy*math.sin(yaw)) if sign and a['auto_input']==b['auto_input'] else None
        out.append(record)
    return out

def main():
    ap=argparse.ArgumentParser(description=__doc__); ap.add_argument('folder',type=Path); args=ap.parse_args()
    folder=args.folder
    e,s,r=(read(folder/f) for f in ('auto_events.csv','samples.csv','mover_rollbacks.csv'))
    issues=check(e,s,r)
    if issues:
        print('Coverage review required:\n'+'\n'.join(issues)); raise SystemExit(1)
    data=[]; intervals=[]
    for i,name in enumerate(ORDER,1):
        rows=[x for x in s if int(x['research_trial'])==i]
        start=float(rows[0]['time_s'])-float(rows[0]['auto_trial_s'])
        rb=[x for x in r if int(x['research_trial'])==i and float(x['time_s'])>=start+5.5]
        data.append({'trial':i,'condition':name,**summarize(rows,rb)})
        intervals.extend(rollback_intervals(rows,rb))
    output=folder/'research_trial_metrics.csv'
    with output.open('w',newline='',encoding='utf-8-sig') as f:
        w=csv.DictWriter(f,fieldnames=list(data[0])); w.writeheader(); w.writerows(data)
    if intervals:
        with (folder/'research_rollback_intervals.csv').open('w',newline='',encoding='utf-8-sig') as f:
            w=csv.DictWriter(f,fieldnames=list(intervals[0])); w.writeheader(); w.writerows(intervals)
    print('Coverage PASS (not proof of mitigation or network timing).')
    print('Condition | median rollback callbacks | median max visual jump cm | median reverse input cm (raw)')
    for name in PROFILES:
        group=[x for x in data if x['condition']==name]
        print(name,*(round(median(x[k] for x in group),3) for k in ('rollback_callbacks','visual_jump_max_cm','reverse_input_cm_raw')),sep=' | ')
    print(output)

if __name__=='__main__': main()
