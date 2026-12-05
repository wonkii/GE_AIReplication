"""Offline paired replay of native visual trace. Requires Python numpy/pandas and C++17 compiler.
Not UE simulation; no collision, camera model assumes additive XY translation.
"""
import argparse, pathlib, subprocess, tempfile, io, itertools
import numpy as np
import pandas as pd
P=argparse.ArgumentParser();P.add_argument('samples',type=pathlib.Path);P.add_argument('output',type=pathlib.Path);P.add_argument('--cxx',default='g++');a=P.parse_args();a.output.mkdir(parents=True,exist_ok=True)
d=pd.read_csv(a.samples).sort_values(['research_trial','auto_trial_s']).reset_index(drop=True)
d=d[d.research_trial>0].copy().reset_index(drop=True)
g=d.groupby('research_trial');d['rb_delta']=g.mover_rollbacks.diff().fillna(0).clip(lower=0).astype(int);d['dt']=g.auto_trial_s.diff().fillna(0);d['repeat']=d.groupby('condition').research_trial.transform(lambda s: pd.factorize(s)[0]+1)
cols=['research_trial','dt','visual_x','visual_y','root_x','root_y','reported_vx','reported_vy','script_intent_x','script_intent_y','rb_delta']
assert not d[cols].isna().any().any()
stream=d[cols].to_csv(index=False,header=False,sep=' ')
with tempfile.TemporaryDirectory() as tmp:
 exe=pathlib.Path(tmp)/'replay';subprocess.run([a.cxx,'-std=c++17','-O2',str(pathlib.Path(__file__).with_name('replay.cpp')),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
 def run(mode,cap=180,scale=1,threshold=12,accel=12000):
  raw=subprocess.run([str(exe),str(mode),str(cap),str(scale),str(threshold),str(accel)],input=stream,text=True,capture_output=True,check=True).stdout
  o=pd.read_csv(io.StringIO(raw),sep=' ',header=None,names=['ox','oy','accepted','limited','deadline','age','target']);return o
 def metrics(o, label):
  rows=[]
  for trial,idx in d.groupby('research_trial').groups.items():
   x=d.loc[idx];z=o.loc[idx];dt=x.dt.to_numpy();t=x.auto_trial_s.to_numpy();mask=(t>=2.4)&(t<=5.5)&(dt>0)&(dt<.05)
   offset=z[['ox','oy']].to_numpy();native=x[['visual_x','visual_y']].to_numpy();root=x[['root_x','root_y']].to_numpy();cam=x[['camera_x','camera_y']].to_numpy();visual=native+offset;camera=cam+offset
   def vel(p):return np.diff(p,axis=0,prepend=p[:1])/np.maximum(dt[:,None],1e-6)
   v=vel(visual);c=vel(camera);speed=np.linalg.norm(v,axis=1);cs=np.linalg.norm(c,axis=1);acc=np.linalg.norm(np.diff(c,axis=0,prepend=c[:1])/np.maximum(dt[:,None],1e-6),axis=1);am=mask&np.roll(mask,1);intent=x[['script_intent_x','script_intent_y']].to_numpy();back=np.maximum(0,-np.sum(v*intent,axis=1))*dt
   rows.append(dict(config=label,trial=trial,condition=x.condition.iloc[0],repeat=x.repeat.iloc[0],visual_peak_cm=np.max((speed*dt)[mask]),camera_peak_cm=np.max((cs*dt)[mask]),camera_p99_speed=np.quantile(cs[mask],.99),camera_p99_accel=np.quantile(acc[am],.99),reverse_cm=back[mask].sum(),max_offset_cm=np.linalg.norm(offset,axis=1).max(),max_gap_cm=np.linalg.norm(visual-root,axis=1).max(),accepted=z.accepted.sum(),limited=z.limited.sum(),deadline=z.deadline.sum(),final_offset_cm=np.linalg.norm(offset[-1])))
  return pd.DataFrame(rows)
 results=pd.concat([metrics(run(m),f'R{m}') for m in range(6)],ignore_index=True);results.to_csv(a.output/'ablation_trials.csv',index=False)
 results.groupby(['config','condition']).median(numeric_only=True).to_csv(a.output/'ablation_medians.csv')
 base=results[results.config=='R0'].set_index('trial');sweep=[];all_sweep=[]
 # Fit repeats 1/2; hold out repeat 3. Penalize normal false positives and added offset.
 for cap,scale,th,accel in itertools.product([120,180,240],[.75,1,1.25],[10,12,18],[6000,12000,24000]):
  label=f'{cap}/{scale}/{th}/{accel}';r=metrics(run(5,cap,scale,th,accel),label);all_sweep.append(r);f=r[(r.repeat<=2)&~r.condition.str.startswith('N0')];b=base.loc[f.trial];normal=r[(r.repeat<=2)&r.condition.str.startswith('N0')];score=np.mean(f.camera_peak_cm.to_numpy()/b.camera_peak_cm.to_numpy())+.35*np.mean(f.camera_p99_accel.to_numpy()/b.camera_p99_accel.to_numpy())+.12*f.max_offset_cm.mean()/180+2*(normal.accepted>0).mean();sweep.append(dict(config=label,cap=cap,scale=scale,threshold=th,accel=accel,train_score=score))
 ranking=pd.DataFrame(sweep).sort_values('train_score');ranking.to_csv(a.output/'sweep_rank.csv',index=False);best=ranking.iloc[0].config;all_r=pd.concat(all_sweep,ignore_index=True);all_r.to_csv(a.output/'sweep_trials.csv',index=False);all_r[all_r.config==best].to_csv(a.output/'best_trials.csv',index=False);print(ranking.head());print(results.groupby(['config','condition']).camera_peak_cm.median().unstack().round(2));print(all_r[(all_r.config==best)&(all_r.repeat==3)].to_string(index=False))
