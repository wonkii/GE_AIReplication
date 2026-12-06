"""Replay independent camera correction against recorded R10 display and camera samples.
No UE collision, camera update ordering, or rotation simulation. Screening only.
Usage: python replay_v22.py <samples.csv> <compiled replay_v22 executable> <output dir>
"""
import sys, subprocess, pathlib, io, itertools
import numpy as np
import pandas as pd
src,exe,dest=sys.argv[1:]; dest=pathlib.Path(dest);dest.mkdir(parents=True,exist_ok=True)
x=pd.read_csv(src);x=x[x.ravs_mode==10].sort_values(['research_trial','auto_trial_s']).copy()
blocks=[]
for trial,g in x.groupby('research_trial'):
 g=g.copy();t=g.auto_trial_s.to_numpy();dt=np.diff(t,prepend=t[0]);rb=g.mover_rollbacks.fillna(0).to_numpy();last=-100.;elig=[]
 for k in range(len(g)):
  if k>0 and rb[k]>rb[k-1]:last=t[k]
  elig.append(t[k]-last<=.12 or bool(g.ravs_limited.iloc[k]) or bool(g.ravs_deadline.iloc[k]) or bool(g.ravs_blocked.iloc[k]))
 g['dt']=dt;g['eligible']=np.array(elig,dtype=int);blocks.append(g)
x=pd.concat(blocks);cols=['research_trial','dt','visual_x','visual_y','camera_x','camera_y','reported_vx','reported_vy','eligible'];payload=x[cols].fillna(0).to_csv(index=False,header=False,sep=' ')
def metrics(g,camera,offset):
 t=g.auto_trial_s.to_numpy();dt=g.dt.to_numpy();valid=(t>=2.4)&(t<=5.5)&(dt>0)&(dt<.05);safe=np.maximum(dt[:,None],1e-6)
 def diff(v):return np.diff(v,axis=0,prepend=v[:1])
 def norm(v):return np.linalg.norm(v,axis=1)
 v=diff(camera)/safe;a=diff(v)/safe;j=diff(a)/safe;am=valid&np.roll(valid,1);jm=am&np.roll(am,1)
 return [norm(diff(camera))[valid].max(),np.quantile(norm(a)[am],.99),np.quantile(norm(j)[jm],.99),norm(offset).max(),norm(offset)[-1]]
rows=[]
for th,cap,settle in itertools.product([24,36,60],[100,150,180],[.3,.4,.5]):
 res=subprocess.run([exe,str(th),str(cap),str(settle)],input=payload,text=True,capture_output=True,check=True);y=np.loadtxt(io.StringIO(res.stdout));assert len(y)==len(x);x[['ox','oy','accept','limit']]=y
 for trial,g in x.groupby('research_trial'):
  base=g[['camera_x','camera_y']].to_numpy();off=g[['ox','oy']].to_numpy();b=metrics(g,base,np.zeros_like(off));r=metrics(g,base+off,off)
  rows.append([th,cap,settle,trial,g.condition.iloc[0][4:],*b[:3],*r,int(g.accept.sum())])
r=pd.DataFrame(rows,columns=['threshold','cap','settle','trial','condition','base_peak','base_accel','base_jerk','peak','accel','jerk','offset','final_offset','accept']);r.to_csv(dest/'replay_trials.csv',index=False)
sel=r[(r.threshold==24)&(r.cap==150)&(r.settle==.4)];sel.to_csv(dest/'preset_trials.csv',index=False);print(sel.groupby('condition').median(numeric_only=True)[['base_peak','peak','base_accel','accel','base_jerk','jerk','offset','accept']].round(3).to_string());print('Worst severe:',sel[sel.condition=='TX1200_A180'][['base_peak','peak','offset','accept']].to_string(index=False))
