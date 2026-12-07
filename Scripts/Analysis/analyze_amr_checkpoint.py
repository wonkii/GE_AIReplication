#!/usr/bin/env python3
"""Checkpoint v1, independent paired Native/AMR runs; no frame-aligned ground truth."""
import argparse
from bisect import bisect_right
import math
from pathlib import Path
from analyze_amr_tests import evaluate, read, write, number, FIELDS, METRICS

PATTERNS = tuple(f'{p}{i:02d}' for p in ('S','M') for i in range(1,8))
PATTERN_INPUTS = (('NONE',), ('W',), ('W','D'), ('W','S'), ('W','D','S'), ('W','D','S','A'), ('W','NONE'))
VECTORS = {'NONE':(0.,0.), 'W':(1.,0.), 'D':(0.,1.), 'S':(-1.,0.), 'A':(0.,-1.)}
EXTRA = ('server_path_error_vs_normal_mean_cm','server_path_error_vs_normal_peak_cm','server_travel_cm','display_travel_cm','display_peak_speed_cm_s','camera_peak_speed_cm_s','display_pop_samples','display_opposed_input_cm','pre_loss_root_speed_cm_s','initial_server_x','initial_server_y')
MANUAL_FIELDS = ('suite','actual_end_s','end_reason')
PAIR_METRICS = METRICS + EXTRA[:-2] + ('actual_end_s',)


def expected_ids(repeats=3, pair=None):
    if repeats not in (1,3) or (pair is not None and not 0<=pair<42*repeats):
        raise ValueError('invalid checkpoint selection')
    return set(range(84*repeats)) if pair is None else {pair*2,pair*2+1}


def xy(row, key):
    return number(row,key+'_x'), number(row,key+'_y')


def dist(a,b):
    return math.hypot(a[0]-b[0], a[1]-b[1])


def validate_inputs(meta, inputs, server_inputs):
    """Require actual produced input for every segment, not only requested intent."""
    start, window, epoch = (number(meta,k) for k in ('loss_start','window_s','start_wall_time'))
    pattern = meta['pattern']; wanted = PATTERN_INPUTS[int(pattern[1:])-1]
    if not inputs or not server_inputs: raise ValueError('missing Mover input telemetry')
    points = [(number(r,'wall_time')-epoch, xy(r,'input')) for r in inputs]
    if any(b[0]<a[0] for a,b in zip(points,points[1:])): raise ValueError('unordered input wall time')
    def has(lo,hi,vector):
        return any(lo<=t<hi and dist(v,vector)<.01 for t,v in points)
    if not has(start-.5,start-.05,VECTORS['W' if pattern.startswith('M') else 'NONE']):
        raise ValueError('missing pre-loss input')
    for n,key in enumerate(wanted):
        lo=start+window*n/len(wanted); hi=start+window*(n+1)/len(wanted)
        if not has(lo,hi,VECTORS[key]): raise ValueError(f'actual input missing in slot {n}: {key}')
    stop=number(meta,'input_stop_s')
    if not has(start+window+.1,stop-.1,VECTORS[wanted[-1]]) or not has(stop-.25,stop,VECTORS[wanted[-1]]) or not has(stop+.1,stop+.5,VECTORS['NONE']):
        raise ValueError('missing post-loss hold or stop')
    for r in server_inputs:
        number(r,'wall_time'); xy(r,'input'); int(r['sequence']); int(r['server_frame'])


def evaluate_case(meta, samples, inputs, server_inputs):
    suite=meta.get('suite'); manual=suite=='checkpoint_manual_v13'
    if suite not in ('checkpoint_v1','checkpoint_manual_v13') or int(meta['record_requested']) not in (0,1) or (manual and int(meta['record_requested'])): raise ValueError('wrong checkpoint schema')
    stop=10. if manual else 4.5; finish=number(meta,'actual_end_s') if manual else 18.
    reason=meta.get('end_reason','fixed_window')
    if manual:
        if not 11.-1e-6<=finish<=18.25 or reason not in ('stable_sync','observation_limit') or (reason=='observation_limit' and finish<18.): raise ValueError('invalid manual end metadata')
        if not samples or abs(number(samples[-1],'time')-finish)>.001: raise ValueError('manual final sample mismatch')
        for r in samples:
            if int(r['manual_stable']) not in (0,1): raise ValueError('invalid manual stability flag')
            number(r,'server_speed_cm_s'); number(r,'display_speed_cm_s')
        if int(samples[-1]['manual_stable']) != int(reason=='stable_sync'): raise ValueError('manual end reason mismatch')
    loss = number(meta,'loss_s'); window = .25 if loss==.25 else 1.2
    if abs(number(meta,'window_s')-window)>1e-6 or number(meta,'input_stop_s')!=stop: raise ValueError('wrong input schedule')
    result=evaluate(meta,samples,checkpoint=True,checkpoint_stop=stop,checkpoint_finish=finish)
    result.update(suite=suite,actual_end_s=finish,end_reason=reason)
    validate_inputs(meta,inputs,server_inputs)
    mode=int(meta['amr_enabled']); start=number(meta,'loss_start'); speed=number(meta,'max_speed')
    if speed<=0: raise ValueError('invalid max speed')
    for r in samples:
        for key in ('root','native','display','server','camera','intent'): xy(r,key)
        if not mode and (int(r['isolated']) or int(r['fallback']) or int(r['amr_status']) or dist(xy(r,'native'),xy(r,'display'))>.1):
            raise ValueError('Native bypass failed')
    relevant=[r for r in samples if number(r,'time')>=0.]
    pre=min(relevant,key=lambda r:abs(number(r,'time')-(start-.1)))
    pre_speed=math.hypot(number(pre,'root_vx'),number(pre,'root_vy'))
    if (meta['pattern'][0]=='S' and pre_speed>5.) or (meta['pattern'][0]=='M' and pre_speed<speed*.5):
        raise ValueError('initial state not reached')
    result['pre_loss_root_speed_cm_s']=pre_speed
    initial=min(samples,key=lambda r:abs(number(r,'time')+.5))
    result['initial_server_x'],result['initial_server_y']=xy(initial,'server')
    result.update(server_travel_cm=0.,display_travel_cm=0.,display_peak_speed_cm_s=0.,camera_peak_speed_cm_s=0.,display_pop_samples=0,display_opposed_input_cm=0.)
    for a,b in zip(relevant,relevant[1:]):
        t=number(b,'time'); dt=t-number(a,'time')
        for k in ('server','display'):
            result[k+'_travel_cm']+=dist(xy(a,k),xy(b,k))
        if t<start: continue
        for k in ('display','camera'):
            v=dist(xy(a,k),xy(b,k))/dt
            result[k+'_peak_speed_cm_s']=max(result[k+'_peak_speed_cm_s'],v)
            if k=='display' and v>1.5*speed: result['display_pop_samples']+=1
        av,bv=xy(a,'display'),xy(b,'display'); ix,iy=xy(b,'intent')
        result['display_opposed_input_cm']+=max(0.,-(bv[0]-av[0])*ix-(bv[1]-av[1])*iy)
    # Opposed-input displacement includes normal braking/reversal, not just rubber banding.
    return result


def trajectory(samples):
    rows=[r for r in samples if number(r,'time')>=0.]
    origin=xy(rows[0],'server'); times=[number(r,'time') for r in rows]
    positions=[(xy(r,'server')[0]-origin[0],xy(r,'server')[1]-origin[1]) for r in rows]
    return times,positions


def interpolate(ts, ps, t):
    i=bisect_right(ts,t)-1
    if i<0: return ps[0]
    if i>=len(ts)-1: return ps[-1]
    u=(t-ts[i])/(ts[i+1]-ts[i]); return tuple(a+(b-a)*u for a,b in zip(ps[i],ps[i+1]))


def analyze(dirs,out,expected):
    results={}; traces={}; errors=[]
    for d in dirs:
        for p in sorted(d.glob('case_*_meta.csv')):
            try:
                rows=read(p)
                if len(rows)!=1: raise ValueError('expected one metadata row')
                m=rows[0]; i=int(m['id'])
                if i not in expected or i in results or p.name!=f'case_{i:03d}_meta.csv': raise ValueError('unexpected or duplicate case')
            except (OSError,ValueError,KeyError) as e:
                errors.append(f'{p}: {e}'); continue
            try:
                def data(suffix): return read(p.with_name(f'case_{i:03d}_{suffix}.csv'))
                samples=data('samples'); results[i]=evaluate_case(m,samples,data('client_inputs'),data('server_inputs'))
                traces[i]=trajectory(samples)
            except (OSError,ValueError,KeyError,TypeError,IndexError) as e:
                results[i]=dict(id=i,pair_id=i//2,amr_enabled=i%2,status=m.get('status','invalid'),verdict='INVALID',error=str(e)); errors.append(f'{p}: {e}')
    for i,r in results.items():
        if r['verdict']!='MEASURED': continue
        # Native normal reference shared by both modes; short loss has a different input schedule.
        if r['loss_s']==.25: continue
        ref=i-(i%6)
        if ref not in traces: continue
        q=results[ref]
        if r['suite']!=q['suite']:
            errors.append(f'case {i}: incompatible observation schedule'); continue
        if math.hypot(r['initial_server_x']-q['initial_server_x'],r['initial_server_y']-q['initial_server_y'])>5.:
            errors.append(f'case {i}: initial server position differs from normal reference by >5 cm'); continue
        r['server_endpoint_error_vs_normal_cm']=math.hypot(r['server_dx_cm']-q['server_dx_cm'],r['server_dy_cm']-q['server_dy_cm'])
        a,b=traces[i],traces[ref]; end=min(a[0][-1],b[0][-1]); start=max(a[0][0],b[0][0]); grid=[n/60 for n in range(math.ceil(start*60),math.floor(end*60)+1)]
        if grid:
            es=[dist(interpolate(*a,t),interpolate(*b,t)) for t in grid]
            r['server_path_error_vs_normal_mean_cm']=sum(es)/len(es); r['server_path_error_vs_normal_peak_cm']=max(es)
    pairs=[]
    for i in sorted({i//2 for i in expected}):
        a,b=results.get(2*i),results.get(2*i+1)
        if not a or not b or a['verdict']!='MEASURED' or b['verdict']!='MEASURED': continue
        initial_delta=math.hypot(a['initial_server_x']-b['initial_server_x'],a['initial_server_y']-b['initial_server_y'])
        if initial_delta>5.:
            errors.append(f'pair {i}: initial server position differs by >5 cm'); continue
        if a['suite']!=b['suite']:
            errors.append(f'pair {i}: incompatible observation schedule'); continue
        row={k:a[k] for k in ('pair_id','pattern','loss_s','repeat')}; row.update(suite=a['suite'],end_reason_off=a['end_reason'],end_reason_on=b['end_reason']); row['amr_on_status']=b['amr_final_status']; row['initial_server_delta_cm']=initial_delta
        for k in PAIR_METRICS:
            av,bv=a.get(k,''),b.get(k,''); row[k+'_off']=av; row[k+'_on']=bv; row[k+'_on_minus_off']=bv-av if av!='' and bv!='' and not (a['suite']=='checkpoint_manual_v13' and (k.endswith('_auc_cm_s') or k in ('server_travel_cm','display_travel_cm','display_pop_samples','server_path_error_vs_normal_mean_cm','server_path_error_vs_normal_peak_cm'))) else ''
        pairs.append(row)
    write(out,[results[i] for i in sorted(results)],FIELDS+list(EXTRA)+list(MANUAL_FIELDS))
    write(out.with_name(out.stem+'_pairs.csv'),pairs,['pair_id','pattern','loss_s','repeat','amr_on_status','initial_server_delta_cm','suite','end_reason_off','end_reason_on']+[k+s for k in PAIR_METRICS for s in ('_off','_on','_on_minus_off')])
    missing=sorted(expected-results.keys()); measured=len(traces)
    print(f'Measured {measured}/{len(expected)}; paired {len(pairs)}/{len(expected)//2}; missing {missing}',flush=True)
    for e in errors: print(e,flush=True)
    return dict(measured=measured,pairs=len(pairs),missing=missing,errors=errors,complete=not errors and not missing and measured==len(expected) and len(pairs)==len(expected)//2)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__); p.add_argument('dirs',nargs='+',type=Path); p.add_argument('--out',required=True,type=Path); p.add_argument('--repeats',type=int,choices=(1,3),default=3); p.add_argument('--pair',type=int); a=p.parse_args()
    raise SystemExit(0 if analyze(a.dirs,a.out,expected_ids(a.repeats,a.pair))['complete'] else 1)
