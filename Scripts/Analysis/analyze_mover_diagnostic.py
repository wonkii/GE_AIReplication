"""H/G diagnosis. Measured phase snapshots, never a substitute for ShouldReconcile operands.
Usage: python Scripts/Analysis/analyze_mover_diagnostic.py <one or more session directories>
"""
import argparse, csv, math, re
from bisect import bisect_left
from collections import Counter, defaultdict
from pathlib import Path
from statistics import median
from analyze_mover_research import read, num, vec, dist, pct

NAMES=('N0_A000','N0_A180','TX0500_A000','TX0500_A180','BOTH0500_A180','TX1200_A180')
ORDER=[NAMES[(i%6*5+i//6*2)%6] for i in range(18)]

def group(rows,k):
    out=defaultdict(list)
    for r in rows: out[int(r[k])].append(r)
    return out

def settings(e):
    m=re.fullmatch(r'smooth=([01])_camera=(root|visual)_client_rate=(\d+)_server_rate=(\d+)_send_count=(\d+)_fault_limit=(\d+)_disable_cvar=(-?\d+)',e['detail'])
    if not m: raise ValueError('invalid diagnostic settings event')
    sm,cam,cr,sr,send,fault,cvar=m.groups()
    if cr!=sr or cvar not in ('0','-1') or (sm=='0' and cam=='visual'): raise ValueError('incomparable settings')
    return ('M0' if sm=='0' else 'M1' if cam=='root' else 'M2', int(sm),int(cr),int(send),int(fault),int(cvar))

def validate(events, phases, samples):
    if not events or events[0]['event']!='run_start' or events[-1]['event']!='run_complete' or events[-1]['detail']!='all_diagnostic_trials': raise ValueError('run incomplete')
    for k in ('trial_start','trial_complete','turn','release','diag_settings'):
        seq=[(int(r['research_trial']),r['condition']) for r in events if r['event']==k]
        if seq!=list(enumerate(ORDER,1)): raise ValueError(f'{k}: order/coverage mismatch')
    cfgs={settings(e) for e in events if e['event']=='diag_settings'}
    if len(cfgs)!=1: raise ValueError('settings changed within run')
    cfg=cfgs.pop()
    E,P,S=group(events,'research_trial'),group(phases,'trial'),group(samples,'research_trial')
    seq=[int(r['seq']) for r in phases]
    if seq!=list(range(1,len(seq)+1)): raise ValueError('lost or reordered diagnostic records')
    for i,name in enumerate(ORDER,1):
        rr=P[i]; ss=S[i]; ee=E[i]
        if not rr or not ss or any(r['condition']!=name for r in rr+ss): raise ValueError(f'{i}: coverage/condition')
        if any(r['mode']!='3' for r in ss) or len({r['segment'] for r in ss})!=1: raise ValueError(f'{i}: wrong pawn')
        for role in ('client','server'):
            for phase in ('pre_sim','post_sim'):
                selected=[r for r in rr if r['role']==role and r['phase']==phase]
                if len(selected)<100: raise ValueError(f'{i}: {role}/{phase} insufficient')
                if phase=='pre_sim' and any(vec(r,'input') is None for r in selected): raise ValueError(f'{i}: pre input missing')
        for phase in ('end_frame','post_actor','finalize'):
            selected=[r for r in rr if r['role']=='client' and r['phase']==phase]
            if len(selected)<100: raise ValueError(f'{i}: {phase} insufficient')
            if any(vec(r,'root') is None or vec(r,'visual') is None for r in selected): raise ValueError(f'{i}: transform missing')
            if phase=='finalize' and any(vec(r,'sync') is None for r in selected): raise ValueError(f'{i}: finalized sync missing')
        end=[r for r in rr if r['phase']=='end_frame']
        et=[float(r['time_s']) for r in end]; frames=[int(r['engine_frame']) for r in end]
        t0=float(next(r['auto_time_s'] for r in ee if r['event']=='trial_start'))
        if et[0]-t0>.25 or et[-1]-t0<7.25 or any(not 0<b-a<=.25 for a,b in zip(et,et[1:])) or any(b<=a for a,b in zip(frames,frames[1:])): raise ValueError(f'{i}: end_frame coverage')
        if any(num(r,'np_smoothing')!=cfg[1] or num(r,'np_pending') is None or num(r,'np_offset') is None or num(r,'np_step_ms') is None or num(r,'np_step_ms')<=0 or num(r,'np_disable_smoothing')!=cfg[-1] for r in rr): raise ValueError(f'{i}: NP settings/clock missing or changed')
        if any(vec(r,'camera') is None for r in end): raise ValueError(f'{i}: camera missing')
        starts=[r for r in ee if r['event']=='burst_start']; ends=[r for r in ee if r['event']=='burst_end']; shams=[r for r in ee if r['event']=='sham_start']; n=int(not name.startswith('N0'))
        if (len(starts),len(ends),len(shams))!=(n,n,1-n): raise ValueError(f'{i}: fault coverage')
        if n:
            duration=int(name.split('_')[0][-4:])/1000
            actual=float(ends[0]['auto_time_s'])-float(starts[0]['auto_time_s'])
            if not duration-.002<=actual<=duration+.06: raise ValueError(f'{i}: fault duration {actual}')
    return cfg,E,P,S

def delta(a,b,p):
    x,y=vec(a,p),vec(b,p)
    return (y[0]-x[0],y[1]-x[1]) if x is not None and y is not None else None

def dot(a,b):return a[0]*b[0]+a[1]*b[1]

def frame_key(r):
    a,b,c=(num(r,k) for k in ('step_frame','base_ms','step_ms'))
    return (int(a),round(b,3),round(c,3)) if None not in (a,b,c) else None

def tick_evidence(rows):
    """pre input is the actual callback argument; post root is an observed transform, not SyncState."""
    pre={'client':{},'server':{}}; post={'client':{},'server':{}}; revisits=[]; input_repeats=0; pre_flags=post_flags=0
    for r in rows:
        role=r['role']; phase=r['phase']; key=frame_key(r)
        if key is None: continue
        if phase=='pre_sim':
            pre_flags+=r['resim']=='1'
            if key in pre[role] and role=='client': input_repeats+=1
            pre[role].setdefault(key,r)
        elif phase=='post_sim' and vec(r,'root') is not None:
            post_flags+=r['resim']=='1'
            if key in post[role] and role=='client': revisits.append(dist(vec(post[role][key],'root'),vec(r,'root')))
            post[role][key]=r
    pairs=pre['client'].keys()&pre['server'].keys()
    mismatches=[dist(vec(pre['client'][k],'input'),vec(pre['server'][k],'input')) for k in pairs if vec(pre['client'][k],'input') is not None and vec(pre['server'][k],'input') is not None]
    return dict(pre_raw_resim=pre_flags,post_raw_resim=post_flags,client_pre_key_revisits=input_repeats,client_post_key_revisits=len(revisits),observed_post_revision_max_cm=max(revisits,default=None),matched_first_observed_input_pairs=len(mismatches),matched_first_observed_input_mismatch_fraction=sum(x>.1 for x in mismatches)/len(mismatches) if mismatches else None)

def finalized_revisions(rows):
    # Match both pending-local index and authority mapping plus cache time. Even then this is
    # a finalized snapshot revision, not necessarily a pure reconcile caused by one rollback.
    seen={}; rev=[]; affected=0
    for r in rows:
        if r['phase']!='finalize': continue
        p=vec(r,'sync'); fields=[num(r,k) for k in ('np_pending','np_offset','cache_frame','cache_base_ms')]
        if p is None or None in fields: continue
        key=tuple(fields)
        if key in seen:
            old=seen[key]
            if num(r,'rollback_serial')>num(old,'rollback_serial'):
                rev.append(dist(vec(old,'sync'),p)); affected+=1
        seen[key]=r
    return dict(same_target_finalize_revision_count=affected,same_target_finalize_revision_max_cm=max(rev,default=None))

def intervals(rows,turn,angle):
    """Actual end-of-game-frame deltas; no claim that render thread presents these transforms."""
    rr=[r for r in rows if r['phase']=='end_frame']; out=[]
    # AutoStartYaw may be nonzero, so direction passed in world space via script below.
    u=(math.cos(math.radians(angle)),math.sin(math.radians(angle)))
    for a,b in zip(rr,rr[1:]):
        ta,tb=float(a['time_s']),float(b['time_s']); dt=tb-ta
        if not 0<dt<=.25 or not turn<=ta<tb<=turn+2.4: continue
        dr=delta(a,b,'root'); dv=delta(a,b,'visual'); dc=delta(a,b,'camera');
        pending=int(b['np_pending'])-int(a['np_pending']); off=int(b['np_offset'])-int(a['np_offset']);
        af,bf=num(a,'cache_frame'),num(b,'cache_frame'); frame=bf-af if None not in (af,bf) else None
        rb=int(b['rollback_serial'])-int(a['rollback_serial']); offd=(dv[0]-dr[0],dv[1]-dr[1])
        out.append(dict(time_s=tb,relative_turn_s=tb-turn,dt_s=dt,pending_delta=pending,offset_delta=off,cache_frame_delta=frame,rollback_delta=rb,root_step_cm=math.hypot(*dr),visual_step_cm=math.hypot(*dv),camera_step_cm=math.hypot(*dc),visual_offset_delta_cm=math.hypot(*offd),visual_signed_step_cm=dot(dv,u),visual_lateral_step_cm=abs(dv[0]*u[1]-dv[1]*u[0]),camera_signed_step_cm=dot(dc,u),visual_signed_speed_cms=dot(dv,u)/dt))
    return out

def path_at(times,positions,t):
    if t<times[0] or t>times[-1]:return None
    i=bisect_left(times,t)
    if i==0 or times[i]==t:return positions[i]
    f=(t-times[i-1])/(times[i]-times[i-1]);return tuple(positions[i-1][j]+f*(positions[i][j]-positions[i-1][j]) for j in (0,1))

def speed_windows(rows,turn,angle):
    # 100 ms fixed windows, interpolated from actual end-frame snapshots; not per-frame spikes.
    end=[r for r in rows if r['phase']=='end_frame'];times=[float(r['time_s'])-turn for r in end];u=(math.cos(math.radians(angle)),math.sin(math.radians(angle)))
    data={p:[vec(r,p) for r in end] for p in ('root','visual','camera')};out=[]
    for i in range(24):
        a,b=i/10,(i+1)/10; row={'window':i}
        for p,pos in data.items():
            x,y=path_at(times,pos,a),path_at(times,pos,b)
            if x is None or y is None: return []
            v=((y[0]-x[0])*10,(y[1]-x[1])*10)
            row[p+'_along']=dot(v,u);row[p+'_lateral']=v[0]*u[1]-v[1]*u[0]
        out.append(row)
    return out

def save(path,rows):
    if not rows:return
    with path.open('w',encoding='utf-8-sig',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=list(rows[0]));writer.writeheader();writer.writerows(rows)

def run(folder):
    events,phases,samples=[read(folder/n) for n in ('auto_events.csv','diagnostic_phases.csv','samples.csv')]
    cfg,E,P,S=validate(events,phases,samples); metrics=[]; all_intervals=[]; wins={}; modes={}
    for i,name in enumerate(ORDER,1):
        es=E[i];rr=P[i];turn=float(next(r['auto_time_s'] for r in es if r['event']=='turn'))
        yaw=num(S[i][0],'auto_start_yaw');
        if yaw is None:raise ValueError('missing yaw')
        angle=yaw+int(name[-3:]); ii=intervals(rr,turn,angle); ww=speed_windows(rr,turn,angle)
        if not ii or not ww:raise ValueError(f'{i}: no interval/window coverage')
        wins[i]=ww; modes[i]=name; all_intervals += [dict(trial=i,condition=name,**r) for r in ii]
        ee=[r for r in rr if r['phase']=='end_frame' and turn<=float(r['time_s'])<=turn+2.4]
        pp={r['engine_frame']:r for r in rr if r['phase']=='post_actor'}
        stages=[dist(vec(r,'visual'),vec(pp[r['engine_frame']],'visual')) for r in ee if r['engine_frame'] in pp]
        present=[r for r in ee if vec(r,'presentation') is not None]
        pending=[r for r in ee if vec(r,'pending_sync') is not None]
        p_gap=[dist(vec(r,'presentation'),vec(r,'root')) for r in present]
        p_mesh=[dist(vec(r,'presentation'),vec(r,'visual')) for r in present]
        maxstep=lambda k:max(r[k] for r in ii)
        metrics.append(dict(group=cfg[0],trial=i,condition=name,**tick_evidence(rr),**finalized_revisions(rr),end_frame_intervals=len(ii),presentation_valid_samples=len(present),pending_sync_valid_samples=len(pending),presentation_root_max_gap_cm=max(p_gap,default=None),presentation_mesh_max_gap_cm=max(p_mesh,default=None),rollbacks=sum(r['phase']=='rollback' for r in rr),offset_change_intervals=sum(r['offset_delta']!=0 for r in ii),pending_backward_intervals=sum(r['pending_delta']<0 for r in ii),cache_backward_intervals=sum(r['cache_frame_delta'] is not None and r['cache_frame_delta']<0 for r in ii),cache_backward_with_offset_change=sum(r['cache_frame_delta'] is not None and r['cache_frame_delta']<0 and r['offset_delta']!=0 for r in ii),root_max_step_cm=maxstep('root_step_cm'),visual_max_step_cm=maxstep('visual_step_cm'),camera_max_step_cm=maxstep('camera_step_cm'),visual_root_horizontal_gap_max_cm=max(dist(vec(r,'root'),vec(r,'visual')) for r in ee),post_actor_to_end_frame_visual_max_cm=max(stages,default=None),post_actor_end_frame_matches=len(stages),visual_reverse_cm_raw=sum(max(0,-r['visual_signed_step_cm']) for r in ii),visual_lateral_cm_raw=sum(r['visual_lateral_step_cm'] for r in ii)))
    for m in metrics:
        i=m['trial']; sham='N0_'+m['condition'].split('_')[-1]; refs=[j for j,n in modes.items() if n==sham]
        # leave one out for sham to avoid comparing a trial to itself.
        refs=[j for j in refs if j!=i]
        for p in ('visual','camera'):
            d=[w[p+'_along']-median(wins[j][k][p+'_along'] for j in refs) for k,w in enumerate(wins[i])]
            l=[w[p+'_lateral']-median(wins[j][k][p+'_lateral'] for j in refs) for k,w in enumerate(wins[i])]
            m[p+'_100ms_forward_speed_excess_max_cms']=max(0,max(d));m[p+'_100ms_forward_speed_deficit_max_cms']=max(0,-min(d));m[p+'_100ms_lateral_speed_excess_max_cms']=max(map(abs,l))
            accel=[(b-a)/.1 for a,b in zip(d,d[1:])]
            m[p+'_100ms_excess_accel_max_cms2']=max(0,max(accel));m[p+'_100ms_excess_decel_max_cms2']=max(0,-min(accel))
        for k in ('visual_reverse_cm_raw','visual_lateral_cm_raw'):
            m[k+'_minus_sham_median']=m[k]-median(next(a[k] for a in metrics if a['trial']==j) for j in refs)
    save(folder/'diagnostic_trial_metrics.csv',metrics);save(folder/'diagnostic_intervals.csv',all_intervals)
    summary=[]
    for name in NAMES:
        mm=[m for m in metrics if m['condition']==name]; row=dict(group=cfg[0],condition=name,n=len(mm),fixed_rate=cfg[2],send_count=cfg[3],fault_limit=cfg[4]);
        for k in mm[0]:
            if k in ('group','condition','trial'):continue
            vals=[m[k] for m in mm if m[k] is not None];row[k+'_median']=median(vals) if vals else None
        summary.append(row)
    save(folder/'diagnostic_condition_metrics.csv',summary)
    if not any(m['pre_raw_resim'] or m['post_raw_resim'] for m in metrics) and any(m['rollbacks'] for m in metrics): print(f'WARNING {folder.name}: resim flags still all zero; use independent rollback/revisit evidence, not raw flags.')
    print(f'{folder.name}: {cfg[0]}, complete 18 trials, {len(phases)} phase rows')
    return cfg,summary

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('folders',type=Path,nargs='+');ap.add_argument('--out',type=Path,default=Path('diagnostic_comparison.csv'));args=ap.parse_args()
    results=[run(p) for p in args.folders];configs=[c for c,_ in results]
    if len(configs)>1:
        if len({c[0] for c in configs})!=len(configs) or len({c[2:] for c in configs})!=1: raise SystemExit('Groups duplicate or fixed rate/input settings differ; do not compare.')
        save(args.out,[r for _,rr in results for r in rr]);print('Comparison:',args.out)
if __name__=='__main__': main()
