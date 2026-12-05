"""Analyze completed RAVS PIE run; paired by condition and within-mode occurrence.
Requires numpy/pandas. Uses measured camera positions, not offline camera approximation.
"""
import argparse,pathlib
import pandas as pd
import numpy as np
p=argparse.ArgumentParser();p.add_argument('run',type=pathlib.Path);p.add_argument('--out',type=pathlib.Path);a=p.parse_args();out=a.out or a.run/'analysis';out.mkdir(parents=True,exist_ok=True)
e=pd.read_csv(a.run/'auto_events.csv');d=pd.read_csv(a.run/'samples.csv');done=e[e.event=='trial_complete'].research_trial.unique();d=d[d.research_trial.isin(done)].copy();rows=[]
for trial,x in d.groupby('research_trial'):
 x=x.sort_values('auto_trial_s');t=x.auto_trial_s.to_numpy();dt=np.diff(t,prepend=t[0]);mask=(t>=2.4)&(t<=5.5)&(dt>0)&(dt<.05);am=mask&np.roll(mask,1);jm=am&np.roll(am,1)
 if mask.sum()<30 or am.sum()<20: continue
 label=x.condition.iloc[0];mode,cond=label.split('_',1);mode=int(mode[1:]);root=x[['root_x','root_y']].to_numpy();visual=x[['visual_x','visual_y']].to_numpy();cam=x[['camera_x','camera_y']].to_numpy();native=x[['native_x','native_y']].to_numpy();intent=x[['script_intent_x','script_intent_y']].to_numpy();safe=np.maximum(dt[:,None],1e-6)
 def diff(v):return np.diff(v,axis=0,prepend=v[:1]);
 def norms(v):return np.linalg.norm(v,axis=1)
 v=diff(visual)/safe;c=diff(cam)/safe;ac=diff(c)/safe;jerk=diff(ac)/safe;before=(t>=.5)&(t<2.4)&(dt>0)&(dt<.05)
 off=norms(visual-native);rootgap=norms(visual-root);post=np.flatnonzero((t>=5.5)&(off>.5));settle=max(0.,t[post[-1]]-5.5) if len(post) else 0.
 rows.append(dict(trial=trial,mode=mode,condition=cond,n_samples=len(x),median_dt_ms=1000*np.median(dt[dt>0]),valid_fraction=mask.sum()/max(1,((t>=2.4)&(t<=5.5)).sum()),visual_peak_cm=norms(diff(visual))[mask].max(),camera_peak_cm=norms(diff(cam))[mask].max(),camera_p99_speed=np.quantile(norms(c)[mask],.99),camera_p99_accel=np.quantile(norms(ac)[am],.99),camera_p99_jerk=np.quantile(norms(jerk)[jm],.99) if jm.any() else np.nan,root_peak_cm=norms(diff(root))[mask].max(),reverse_cm=(np.maximum(0,-np.sum(v*intent,axis=1))*dt)[mask].sum(),max_extra_cm=off.max(),max_root_gap_cm=rootgap.max(),final_extra_cm=off[-1],post_release_last_unsettled_s=settle,pre_fault_camera_speed=np.median(norms(c)[before]) if before.any() else np.nan,rollback_count=x.mover_rollbacks.max(),accepted=x.ravs_accepted.sum(),limited=x.ravs_limited.sum(),deadline=x.ravs_deadline.sum(),blocked=x.ravs_blocked.sum()))
if not rows:raise SystemExit('No usable completed trials.')
r=pd.DataFrame(rows).sort_values('trial');r['repeat']=r.groupby(['mode','condition']).cumcount()+1;r.to_csv(out/'live_trials.csv',index=False);r.groupby(['mode','condition']).median(numeric_only=True).to_csv(out/'live_medians.csv');r.groupby(['mode','condition']).size().rename('n').to_csv(out/'coverage.csv');base=r[r['mode']==0];pair=r.merge(base,on=['condition','repeat'],suffixes=('','_base'));pair['camera_peak_reduction_pct']=100*(1-pair.camera_peak_cm/pair.camera_peak_cm_base.replace(0,np.nan));pair['camera_accel_reduction_pct']=100*(1-pair.camera_p99_accel/pair.camera_p99_accel_base.replace(0,np.nan));pair.to_csv(out/'live_paired.csv',index=False)
complete=(e.event=='run_complete').any() and len(r)==560 and r.groupby(['mode','condition']).size().eq(5).all() and len(r.groupby(['mode','condition']))==112
print(f'Usable {len(r)}/560; full matrix valid: {complete}; median sampling dt range: {r.median_dt_ms.min():.2f}-{r.median_dt_ms.max():.2f} ms');print(r.groupby(['mode','condition']).camera_peak_cm.median().unstack().round(2).to_string());print('Inspect coverage, valid_fraction, timing, collision and run settings before comparing.');
