"""Screen 720 camera recovery presets using recorded BASE camera and character trajectory.
Usage: python replay_v23.py samples.csv compiled_replay output_dir
Eligibility approximated from rollback count and character flags; no collision simulation.
"""
import sys, pathlib, subprocess, io
import numpy as np
import pandas as pd
src, exe, dest=sys.argv[1:];dest=pathlib.Path(dest);dest.mkdir(parents=True,exist_ok=True)
x=pd.read_csv(src).sort_values(['research_trial','auto_trial_s']);blocks=[];meta=[]
for trial,g in x.groupby('research_trial'):
 g=g.copy();t=g.auto_trial_s.to_numpy();dt=np.diff(t,prepend=t[0]);rb=g.mover_rollbacks.fillna(0).to_numpy();last=-100.;elig=[]
 for k in range(len(g)):
  if k and rb[k]>rb[k-1]:last=t[k]
  elig.append(t[k]-last<=.12 or bool(g.ravs_limited.iloc[k]) or bool(g.ravs_deadline.iloc[k]) or bool(g.ravs_blocked.iloc[k]))
 g['dt']=dt;g['eligible']=np.array(elig,dtype=int);
 if 'camera_correction_eligible' in g: g['eligible']=g.camera_correction_eligible.fillna(g.eligible).astype(int)
 blocks.append(g);meta.append((trial,int(g.ravs_mode.iloc[0]),g.condition.iloc[0].split('_',1)[1]))
x=pd.concat(blocks);m=pd.DataFrame(meta,columns=['trial','mode','condition']);m['repeat']=m.groupby(['mode','condition']).cumcount()+1
cols=['research_trial','auto_trial_s','dt','visual_x','visual_y','base_camera_x','base_camera_y','reported_vx','reported_vy','eligible'];payload=x[cols].to_csv(index=False,header=False,sep=' ')
r=pd.read_csv(io.StringIO(subprocess.run([exe,'grid'],input=payload,text=True,capture_output=True,check=True).stdout)).merge(m,on='trial');keys=['recovery','threshold','cap','settle','max_speed'];base=r[(r.recovery==0)&(r.threshold==24)&(r.cap==150)&(r.settle==.4)&(r.max_speed==1200)].copy();metrics=['peak','speed','accel','jerk','offset','mean_offset','active_s'];ref=base[['trial']+metrics].rename(columns={k:k+'_base' for k in metrics});r=r.merge(ref,on='trial');r.to_csv(dest/'grid_trials.csv',index=False)
# Fit only repeats 1–2 on both R10/R12 base trajectories. Repeat 3 is held out.
# Severe samples carry objective; all normal/small samples serve no-intervention gate.
r['score']=sum(w*r[k]/r[k+'_base'].clip(lower=1e-8) for k,w in [('peak',.30),('jerk',.20),('speed',.20),('accel',.15),('mean_offset',.075),('active_s',.075)])
severe=r.condition=='TX1200_A180';train=r[severe&(r.repeat<=2)];ranking=train.groupby(keys).agg(score=('score','mean'),worst_score=('score','max'),peak_ratio=('peak',lambda a:0.)).drop(columns='peak_ratio');train=train.copy();train['peak_ratio']=train.peak/train.peak_base;train['speed_ratio']=train.speed/train.speed_base;ratios=train.groupby(keys)[['peak_ratio','speed_ratio']].max();ranking=ranking.join(ratios);safe=r.groupby(keys).agg(final=('final_offset','max'),maxoff=('offset','max'));quiet=r[~severe].groupby(keys).accepted.max().rename('quiet_accept');ranking=ranking.join(safe).join(quiet);ranking['pass']=(ranking.final<=.25)&(ranking.maxoff<=180.00001)&(ranking.quiet_accept==0)&(ranking.peak_ratio<=1.15)&(ranking.speed_ratio<=1.10);ranking=ranking.sort_values('score');ranking.to_csv(dest/'ranking.csv');print(ranking.groupby(level=0).head(5).to_string());print('eligible per recovery',ranking.groupby(level=0)['pass'].sum());
# Rank by training score, subject to all-run safety/quiet gates. Holdout severe metrics not ranked.
valid=ranking[ranking['pass'] & (ranking.index.get_level_values('recovery')>0)];print('valid new',len(valid));
if valid.empty: raise SystemExit('No new recovery preset passed screening')
selected=valid.index[0]; selected_rows=r[(r[keys]==pd.Series(dict(zip(keys,selected)))).all(axis=1)];selected_rows.to_csv(dest/'selected_trials.csv',index=False)
print(valid.head(12).to_string());
for key in [ranking.index[0],*valid.head(5).index]:
 z=r[(r[keys]==pd.Series(dict(zip(keys,key)))).all(axis=1)&severe];print(key);print(z[['trial','mode','repeat','peak','peak_base','speed','speed_base','accel','accel_base','jerk','jerk_base','offset','active_s','score']].round(2).to_string(index=False))
