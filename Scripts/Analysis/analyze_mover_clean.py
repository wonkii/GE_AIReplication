"""Compare clean movement curves. Descriptive only; no automatic parity guarantee."""
import argparse
import math
import statistics as st
from pathlib import Path
from check_mover_auto_run import read, check


def metrics(rows):
    t = [float(r['auto_trial_s']) for r in rows]
    yaw = math.radians(float(rows[0]['auto_start_yaw']))
    x, y = math.cos(yaw), math.sin(yaw)
    pos = [float(r['root_x'])*x+float(r['root_y'])*y for r in rows]
    cross = [-float(r['root_x'])*y+float(r['root_y'])*x for r in rows]
    speeds = [float(r['reported_speed_xy']) for r in rows]
    result=[]
    for c in range(4):
        start=5*c
        forward=[i for i,ti in enumerate(t) if start+.8<=ti<start+1.9]
        if not forward: raise ValueError('Missing steady forward samples')
        steady=st.median(speeds[i] for i in forward)
        if steady<1: raise ValueError('No steady forward movement')
        accel=next((t[i]-start for i in range(len(t)) if start<=t[i]<start+2 and speeds[i]>=.9*steady),None)
        rev=next((t[i]-(start+2) for i in range(1,len(t)) if start+2<=t[i]<start+4 and (pos[i]-pos[i-1])/(t[i]-t[i-1])<=-.9*steady),None)
        rest=[i for i,ti in enumerate(t) if start+4<=ti<start+5]
        stop=next((t[i]-(start+4) for i in rest if speeds[i]<=5),None)
        stopdist=abs(pos[rest[-1]]-pos[rest[0]]) if rest else None
        result.append((steady,accel,rev,stop,stopdist))
    return {'steady_cm_s':st.mean(r[0] for r in result), 'accel_90_s':mean_optional(r[1] for r in result), 'reverse_90_s':mean_optional(r[2] for r in result), 'stop_5cm_s':mean_optional(r[3] for r in result), 'stop_dist_cm':mean_optional(r[4] for r in result), 'max_cross_track_cm':max(abs(v-cross[0]) for v in cross), 'camera_root_distance_cm':st.median(math.dist([float(r['root_'+a]) for a in 'xyz'],[float(r['camera_'+a]) for a in 'xyz']) for r in rows)}


def mean_optional(vals):
    vals=list(vals)
    return st.mean(vals) if vals and all(v is not None for v in vals) else None


def main(folder):
    events=read(folder/'auto_events.csv')
    if not events or events[0]['detail']!='ABC_20s_clean': raise ValueError('Use N-key clean observation folder, not O-key loss data')
    issues=check(folder)
    if issues: raise ValueError('; '.join(issues))
    rows=read(folder/'samples.csv')
    results=[metrics([r for r in rows if int(r['mode'])==m]) for m in (1,2,3)]
    print('metric,CMC baseline,CMC mitigation,Mover,Mover minus baseline')
    fmt=lambda v: 'NA' if v is None else f'{v:.4f}'
    for k in results[0]:
        vals=[r[k] for r in results]
        print(','.join([k,*map(fmt,vals),fmt(vals[2]-vals[0] if vals[2] is not None and vals[0] is not None else None)]))
    print('Descriptive results. Reversal uses signed world-projected sample velocity. Stop distance is net displacement in sampled rest interval. Four cycles are not independent runs.')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('folder',type=Path)
    try: main(p.parse_args().folder)
    except (OSError,ValueError,KeyError,IndexError) as e: p.exit(1,f'ERROR: {e}\n')
