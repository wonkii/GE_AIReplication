"""Replay R12/R13 ablations and 144 R14 presets on measured base-camera trajectories.
Usage: python replay_v24.py samples.csv compiled_replay output_dir
Requires pandas/numpy; camera collision is not re-simulated; use measured eligibility.
"""
import sys, pathlib, subprocess, io
import pandas as pd
src, exe, dest=sys.argv[1:]; dest=pathlib.Path(dest); dest.mkdir(parents=True,exist_ok=True)
x=pd.read_csv(src).sort_values(['research_trial','auto_trial_s']); x['dt']=x.groupby('research_trial').auto_trial_s.diff().fillna(0)
if x.camera_correction_eligible.isna().any(): raise SystemExit('Missing measured camera eligibility')
x['eligible']=x.camera_correction_eligible.astype(int)
m=x.groupby('research_trial').first().reset_index();m['condition']=m.condition.str.split('_',n=1).str[1];m['repeat']=m.groupby(['ravs_mode','condition']).cumcount()+1
cols=['research_trial','auto_trial_s','dt','visual_x','visual_y','base_camera_x','base_camera_y','reported_vx','reported_vy','eligible']
payload=x[cols].to_csv(index=False,header=False,sep=' ')
r=pd.read_csv(io.StringIO(subprocess.run([exe,'grid'],input=payload,text=True,capture_output=True,check=True).stdout)).merge(m[['research_trial','ravs_mode','condition','repeat']],left_on='trial',right_on='research_trial')
keys=['recovery','threshold','cap','settle','max_speed','budget','replan_accel'];metrics=['peak','speed','accel','jerk','mean_offset','active_s'];b=r[(r.recovery==2)&(r.cap==180)]
r=r.merge(b[['trial']+metrics],on='trial',suffixes=('','_base'));r['score']=sum(w*r[k]/r[k+'_base'].clip(lower=1e-6) for k,w in zip(metrics,[.30,.20,.15,.20,.075,.075]))
for k in ['peak','speed','jerk','accel']:r[k+'_ratio']=r[k]/r[k+'_base']
rank=r[r.repeat<=2].groupby(keys).agg(score=('score','mean'),peak_ratio=('peak_ratio','max'),speed_ratio=('speed_ratio','max'),jerk_ratio=('jerk_ratio','max'),accel_ratio=('accel_ratio','max'))
rank=rank.join(r.groupby(keys).agg(final=('final_offset','max'),offset=('offset','max')))
rank['pass']=(rank.final<=.25)&(rank.offset<=180.00001)&(rank.peak_ratio<=1.15)&(rank.speed_ratio<=1.10)&(rank.jerk_ratio<=1.20)&(rank.accel_ratio<=1.20)
rank=rank.sort_values('score');valid=rank[rank['pass']&(rank.index.get_level_values('recovery')==3)]
if valid.empty: raise SystemExit('No passing R14 candidate')
selected=valid.index[0];s=r[(r[keys]==pd.Series(dict(zip(keys,selected)))).all(axis=1)]
r.to_csv(dest/'grid_trials.csv',index=False);rank.to_csv(dest/'ranking.csv');s.to_csv(dest/'selected_trials.csv',index=False)
abl=r[(r.recovery!=3)|((r[keys]==pd.Series(dict(zip(keys,selected)))).all(axis=1))]
abl[abl.repeat==3].groupby(['recovery','cap','condition'])[metrics+['offset','budget_limited']].median().to_csv(dest/'holdout_comparison.csv')
print('Selected',selected,'score',valid.iloc[0].score,'passing R14',len(valid)); print(s[s.repeat==3].groupby('condition')[metrics+[k+'_base' for k in metrics]].median().to_string())
