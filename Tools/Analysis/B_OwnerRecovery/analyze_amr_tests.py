#!/usr/bin/env python3
"""Analyze paired AMR cases. Observational wall-time errors, not frame-aligned ground truth."""
import argparse
import csv
import math
from pathlib import Path

COUNT = 108
PATTERNS = ('STRAIGHT', 'START', 'STOP', 'TURN90', 'REVERSE', 'WALL')
STATUS = ('Idle','AwaitingHistory','NoChange','Queued','Applied','RejectedWindow','RejectedInput','RejectedSafety','RejectedModel','Expired','ApplyUnconfirmed')

def read(path):
    with path.open(encoding='utf-8-sig', newline='') as f:
        return list(csv.DictReader(f))

def number(row, key):
    n = float(row[key])
    if not math.isfinite(n):
        raise ValueError(f'nonfinite {key}')
    return n

def evaluate(meta, samples, checkpoint=False, checkpoint_stop=4.5, checkpoint_finish=18.):
    i = int(meta['id']); pair = i // 2; mode = i % 2
    patterns = tuple(f'{prefix}{n:02d}' for prefix in ('S','M') for n in range(1,8)) if checkpoint else PATTERNS
    pattern = patterns[(pair // 3) % len(patterns)]; loss = (0., .25, 1.2)[pair % 3]; repeat = pair // (3*len(patterns))
    if not 0 <= i < (252 if checkpoint else COUNT) or int(meta['pair_id']) != pair or int(meta['amr_enabled']) != mode or meta['pattern'] != pattern or abs(number(meta,'loss_s')-loss)>1e-6 or int(meta['repeat']) != repeat:
        raise ValueError('metadata condition mismatch')
    if meta['status'] != 'complete':
        raise ValueError('case infrastructure failure: '+meta['status'])
    start,end = number(meta,'loss_start'),number(meta,'loss_end')
    onset, stop, finish = (2.,checkpoint_stop,checkpoint_finish) if checkpoint else (1.,3.,16.5)
    if start<onset or start>onset+.15 or abs(end-start-loss)>.15:
        raise ValueError('loss timing outside tolerance')
    ts = [number(r,'time') for r in samples]
    if len(ts)<2 or ts[0]>0.1 or ts[-1]<finish-.2 or any(b<=a for a,b in zip(ts,ts[1:])):
        raise ValueError('incomplete or unordered sample times')
    if any(b-a>.25 for a,b in zip(ts,ts[1:])):
        raise ValueError('sample gap >250ms')
    for r,t in zip(samples,ts):
        if int(r['amr_enabled']) != mode or not 0 <= int(r['amr_status']) < len(STATUS):
            raise ValueError('mode/status mismatch')
        if int(r['loss']) != int(loss>0 and start<=t<end):
            # subsystem and post-tick timestamps differ by a render tick; tolerate only boundaries.
            if min(abs(t-start),abs(t-end))>.1:
                raise ValueError('loss flag mismatch')
        for k in ('root_server_error_cm','display_server_error_cm','amr_remaining_cm'):
            if number(r,k)<0: raise ValueError(f'negative {k}')
        number(r,'amr_delivered_cm') # signed net queue progress can be negative
        for k in ('server_debt_settled','root_synchronized','display_synchronized','fallback'):
            if int(r[k]) not in (0,1): raise ValueError(f'invalid {k}')
    post = [r for r in samples if number(r,'time')>=end]
    stopped = [r for r in post if number(r,'time')>=stop]
    # Final uninterrupted synchronized interval after input stop. A transient crossing is not completion.
    def settle(key):
        if not stopped or int(stopped[-1][key])!=1: return ''
        j=len(stopped)-1
        while j>0 and int(stopped[j-1][key])==1: j-=1
        return round(number(stopped[j],'time')-end,6)
    def peak(key): return max(number(r,key) for r in post)
    def auc(key): return sum((number(a,key)+number(b,key))*.5*(number(b,'time')-number(a,'time')) for a,b in zip(post,post[1:]))
    origin=min(samples,key=lambda r:abs(number(r,'time')))
    final=post[-1]; final_status=STATUS[int(final['amr_status'])]
    debt_times=[number(r,'time')-end for r in post if int(r['server_debt_settled'])]
    return dict(id=i,pair_id=pair,pattern=pattern,loss_s=loss,repeat=repeat,amr_enabled=mode,status='complete',verdict='MEASURED',amr_final_status=final_status,missing=int(final['amr_missing']),replaced=int(final['amr_replaced']),debt_settled_s=round(debt_times[0],6) if debt_times else '',remaining_cm=number(final,'amr_remaining_cm'),delivered_cm=number(final,'amr_delivered_cm'),root_sync_s=settle('root_synchronized'),display_sync_s=settle('display_synchronized'),root_final_cm=number(final,'root_server_error_cm'),display_final_cm=number(final,'display_server_error_cm'),root_peak_cm=peak('root_server_error_cm'),display_peak_cm=peak('display_server_error_cm'),root_error_auc_cm_s=auc('root_server_error_cm'),display_error_auc_cm_s=auc('display_server_error_cm'),fallback_samples=sum(int(r['fallback']) for r in post),server_gap_travel_cm=number(final,'server_gap_travel_cm'),server_dx_cm=number(final,'server_x')-number(origin,'server_x'),server_dy_cm=number(final,'server_y')-number(origin,'server_y'))

FIELDS = 'id pair_id pattern loss_s repeat amr_enabled status verdict amr_final_status missing replaced debt_settled_s remaining_cm delivered_cm root_sync_s display_sync_s root_final_cm display_final_cm root_peak_cm display_peak_cm root_error_auc_cm_s display_error_auc_cm_s fallback_samples server_gap_travel_cm server_dx_cm server_dy_cm server_endpoint_error_vs_normal_cm error'.split()
METRICS = ('root_sync_s','display_sync_s','root_final_cm','display_final_cm','root_peak_cm','display_peak_cm','root_error_auc_cm_s','display_error_auc_cm_s','server_endpoint_error_vs_normal_cm')
def write(path, rows, fields):
    path.parent.mkdir(parents=True,exist_ok=True)
    with path.open('w',encoding='utf-8-sig',newline='') as f:
        w=csv.DictWriter(f,fieldnames=fields); w.writeheader(); w.writerows(rows)

def analyze(dirs,out):
    results={}; errors=[]
    for d in dirs:
        for p in sorted(d.glob('case_*_meta.csv')):
            try:
                rows=read(p)
                if len(rows)!=1: raise ValueError('expected one metadata row')
                m=rows[0]; i=int(m['id'])
                if not 0<=i<COUNT or p.name!=f'case_{i:03d}_meta.csv' or i in results: raise ValueError('duplicate or invalid case ID')
            except (OSError,ValueError,KeyError) as e:
                errors.append(f'{p}: {e}'); continue
            try: results[i]=evaluate(m,read(p.with_name(f'case_{i:03d}_samples.csv')))
            except (OSError,ValueError,KeyError,TypeError,IndexError) as e:
                results[i]=dict(id=i,pair_id=i//2,amr_enabled=i%2,status=m.get('status','invalid'),verdict='INVALID',error=str(e))
                errors.append(f'{p}: {e}')
    for i,r in results.items():
        if r['verdict']!='MEASURED': continue
        ref=results.get(i-2*((i//2)%3))
        r['server_endpoint_error_vs_normal_cm']=(math.hypot(r['server_dx_cm']-ref['server_dx_cm'],r['server_dy_cm']-ref['server_dy_cm']) if ref and ref['verdict']=='MEASURED' else '')
    pairs=[]
    for i in range(54):
        a,b=results.get(2*i),results.get(2*i+1)
        if not a or not b or a['verdict']!='MEASURED' or b['verdict']!='MEASURED': continue
        row={k:a[k] for k in ('pair_id','pattern','loss_s','repeat')}; row['amr_on_status']=b['amr_final_status']
        for k in METRICS:
            row[k+'_off']=a[k]; row[k+'_on']=b[k]; row[k+'_on_minus_off']=b[k]-a[k] if a[k]!='' and b[k]!='' else ''
        pairs.append(row)
    write(out,[results[i] for i in sorted(results)],FIELDS)
    write(out.with_name(out.stem+'_pairs.csv'),pairs,['pair_id','pattern','loss_s','repeat','amr_on_status']+[k+s for k in METRICS for s in ('_off','_on','_on_minus_off')])
    missing=sorted(set(range(COUNT))-results.keys()); print(f'Measured {sum(r["verdict"]=="MEASURED" for r in results.values())}/{COUNT}; paired {len(pairs)}/54; missing {missing}')
    for e in errors: print(e)
    return not errors and not missing and len(pairs)==54

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__); p.add_argument('dirs',nargs='+',type=Path); p.add_argument('--out',required=True,type=Path); a=p.parse_args()
    raise SystemExit(0 if analyze(a.dirs,a.out) else 1)
