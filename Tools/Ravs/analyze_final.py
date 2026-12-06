"""Analyze completed RAVS PIE run; paired by condition and within-mode occurrence.
Requires numpy/pandas. Uses measured camera positions, not offline camera approximation.
"""
import argparse,pathlib
import pandas as pd
import numpy as np
p=argparse.ArgumentParser();p.add_argument('run',type=pathlib.Path);p.add_argument('--out',type=pathlib.Path);a=p.parse_args();root=a.run; a.run=(root/'RAVS') if (root/'RAVS'/'samples.csv').exists() else root;out=a.out or root/'analysis_final';out.mkdir(parents=True,exist_ok=True)
run_root=root
e=pd.read_csv(a.run/'auto_events.csv');d=pd.read_csv(a.run/'samples.csv');done=e[e.event=='trial_complete'].research_trial.unique();d=d[d.research_trial.isin(done)].copy();rows=[];peak_rows=[]
for trial,x in d.groupby('research_trial'):
 x=x.sort_values('auto_trial_s');t=x.auto_trial_s.to_numpy();dt=np.diff(t,prepend=t[0]);mask=(t>=2.4)&(t<=5.5)&(dt>0)&(dt<.05);am=mask&np.roll(mask,1);jm=am&np.roll(am,1)
 if mask.sum()<30 or am.sum()<20: continue
 label=x.condition.iloc[0];mode,cond=label.split('_',1);mode=int(mode[1:]);root=x[['root_x','root_y']].to_numpy();visual=x[['visual_x','visual_y']].to_numpy();cam=x[['camera_x','camera_y']].to_numpy();native=x[['native_x','native_y']].to_numpy();intent=x[['script_intent_x','script_intent_y']].to_numpy();safe=np.maximum(dt[:,None],1e-6)
 def diff(v):return np.diff(v,axis=0,prepend=v[:1]);
 def norms(v):return np.linalg.norm(v,axis=1)
 v=diff(visual)/safe;c=diff(cam)/safe;ac=diff(c)/safe;jerk=diff(ac)/safe;before=(t>=.5)&(t<2.4)&(dt>0)&(dt<.05)
 off=norms(visual-native);rootgap=norms(visual-root);post=np.flatnonzero((t>=5.5)&(off>.5));settle=max(0.,t[post[-1]]-5.5) if len(post) else 0.
 rows.append(dict(trial=trial,mode=mode,condition=cond,n_samples=len(x),median_dt_ms=1000*np.median(dt[dt>0]),valid_fraction=mask.sum()/max(1,((t>=2.4)&(t<=5.5)).sum()),visual_peak_cm=norms(diff(visual))[mask].max(),camera_peak_cm=norms(diff(cam))[mask].max(),camera_p99_speed=np.quantile(norms(c)[mask],.99),camera_p99_accel=np.quantile(norms(ac)[am],.99),camera_p99_jerk=np.quantile(norms(jerk)[jm],.99) if jm.any() else np.nan,root_peak_cm=norms(diff(root))[mask].max(),reverse_cm=(np.maximum(0,-np.sum(v*intent,axis=1))*dt)[mask].sum(),max_extra_cm=off.max(),max_root_gap_cm=rootgap.max(),final_extra_cm=off[-1],post_release_last_unsettled_s=settle,pre_fault_camera_speed=np.median(norms(c)[before]) if before.any() else np.nan,rollback_count=x.mover_rollbacks.max(),accepted=x.ravs_accepted.sum(),limited=x.ravs_limited.sum(),deadline=x.ravs_deadline.sum(),blocked=x.ravs_blocked.sum(),min_effective_threshold_cm=x.get('ravs_effective_threshold_cm',pd.Series(dtype=float)).min(),max_episode_budget_cm=x.get('ravs_episode_budget_cm',pd.Series(dtype=float)).max()))
 # Explicitly distinguish recorded base camera, final manager camera, and character geometry.
 def xy(prefix):return x[[prefix+'_x',prefix+'_y']].to_numpy() if {prefix+'_x',prefix+'_y'}<=set(x.columns) else np.full_like(cam,np.nan)
 def peak(v):
  a=norms(v);return float(np.nanmax(a[mask])) if np.isfinite(a[mask]).any() else np.nan
 co=xy('camera_ravs_offset');bc=xy('base_camera');projection=xy('safety_projection');char_off=xy('ravs_offset')
 geom_min=np.maximum(0,norms(np.vstack([visual[:1],visual[:-1]])-root)-np.maximum(220.,norms(native-root)))
 camstep=norms(diff(cam));peakidx=np.flatnonzero(mask)[np.argmax(camstep[mask])]
 camera_frame=x.get('camera_calc_frame',pd.Series(np.nan,index=x.index)).to_numpy();sample_frame=x.get('sample_engine_frame',pd.Series(np.nan,index=x.index)).to_numpy();age=sample_frame-camera_frame
 err=norms(cam-bc-co);valid_compare=mask&np.isfinite(err)
 # Geometry uses logged consecutive samples and default maxGap 220, not an authoritative correction vector.
 rows[-1].update(base_camera_peak_cm=peak(diff(bc)),camera_extra_peak_cm=peak(co),camera_extra_final_cm=norms(co)[-1],camera_offset_delta_peak_cm=peak(diff(co)),native_delta_peak_cm=peak(diff(native)),character_offset_delta_peak_cm=peak(diff(char_off)),safety_projection_peak_cm=peak(projection),min_required_visual_peak_cm=float(np.max(geom_min[mask])),camera_accepted_samples=x.get('camera_ravs_accepted',pd.Series(np.nan,index=x.index)).sum(min_count=1),camera_limited_samples=x.get('camera_ravs_limited',pd.Series(np.nan,index=x.index)).sum(min_count=1),camera_blocked_samples=x.get('camera_ravs_blocked',pd.Series(np.nan,index=x.index)).sum(min_count=1),camera_calc_frame_age_median=float(np.nanmedian(age[mask])) if np.isfinite(age[mask]).any() else np.nan,camera_base_plus_offset_error_p95=float(np.quantile(err[valid_compare],.95)) if valid_compare.any() else np.nan)
 bv=diff(bc)/safe;ba=diff(bv)/safe;bj=diff(ba)/safe
 rows[-1].update(base_camera_p99_speed=np.quantile(norms(bv)[mask],.99),base_camera_p99_accel=np.quantile(norms(ba)[am],.99),base_camera_p99_jerk=np.quantile(norms(bj)[jm],.99),camera_offset_active_s=float(dt[norms(co)>.25].sum()),camera_offset_mean_cm=float(np.sum(norms(co)*dt)/max(t[-1]-t[0],1e-6)),camera_recovery_rate_peak_cm_s=float(np.nanmax(norms(x[['camera_recovery_rate_x','camera_recovery_rate_y']].to_numpy()))) if 'camera_recovery_rate_x' in x and x.camera_recovery_rate_x.notna().any() else np.nan)
 if 'camera_budget_limited' in x:
  limited=x.camera_budget_limited.fillna(0).astype(bool).to_numpy();accepted=x.camera_ravs_accepted.fillna(0).astype(bool).to_numpy();blocked=x.camera_ravs_blocked.fillna(0).astype(bool).to_numpy();budget=x.camera_final_budget_cm_s.to_numpy();valid=mask&np.isfinite(budget)&(budget>0)&~accepted&~blocked
  # Restrict to same-frame samples; log dt and CalcCamera dt can differ slightly.
  valid=valid&(age==0)
  rows[-1].update(camera_budget_limited_samples=int(limited.sum()),camera_budget_eligible_samples=int(valid.sum()),camera_budget_excess_peak_cm_s=float(np.maximum(0,norms(c)[valid]-budget[valid]).max()) if valid.any() else np.nan)
 peak_rows.append(dict(trial=trial,mode=mode,condition=cond,peak_time_s=t[peakidx],camera_step_cm=camstep[peakidx],base_camera_step_cm=norms(diff(bc))[peakidx],visual_step_cm=norms(diff(visual))[peakidx],native_step_cm=norms(diff(native))[peakidx],character_offset_step_cm=norms(diff(char_off))[peakidx],camera_offset_step_cm=norms(diff(co))[peakidx],safety_projection_cm=norms(projection)[peakidx],min_required_visual_cm=geom_min[peakidx],camera_calc_frame_age=age[peakidx],camera_base_plus_offset_error_cm=err[peakidx]))
pd.DataFrame(peak_rows).to_csv(out/'peak_frame_diagnostics.csv',index=False)
if not rows:raise SystemExit('No usable completed trials.')
r=pd.DataFrame(rows).sort_values('trial');r['repeat']=r.groupby(['mode','condition']).cumcount()+1;r.to_csv(out/'live_trials.csv',index=False);r.groupby(['mode','condition']).median(numeric_only=True).to_csv(out/'live_medians.csv');r.groupby(['mode','condition']).size().rename('n').to_csv(out/'coverage.csv');base=r[r['mode']==(0 if 0 in set(r['mode']) else 13 if 14 in set(r['mode']) else 12 if 13 in set(r['mode']) else 10)];pair=r.merge(base,on=['condition','repeat'],suffixes=('','_base'));pair['camera_peak_reduction_pct']=100*(1-pair.camera_peak_cm/pair.camera_peak_cm_base.replace(0,np.nan));pair['camera_accel_reduction_pct']=100*(1-pair.camera_p99_accel/pair.camera_p99_accel_base.replace(0,np.nan));pair.to_csv(out/'live_paired.csv',index=False)

start=e.loc[e.event=='run_start','detail'].astype(str).tolist()
profile=start[0] if start else ''
expected_modes={'RAVS_V2_54x7.5s':([0,6,10],3,6),'RAVS_V2_180x7.5s':([0,6,7,8,9,10],5,6),'RAVS_560x7.5s':(list(range(7)),5,16),'RAVS_V21_24x7.5s':([10,11],3,4),'RAVS_V21_54x7.5s':([0,10,11],3,6),'RAVS_V22_24x7.5s':([10,12],3,4),'RAVS_V22_54x7.5s':([0,10,12],3,6),'RAVS_V23_12x7.5s':([12,13],3,2),'RAVS_V23_24x7.5s':([12,13],3,4),'RAVS_V23_54x7.5s':([0,12,13],3,6),'RAVS_V24_12x7.5s':([13,14],3,2),'RAVS_V24_24x7.5s':([13,14],3,4),'RAVS_V24_72x7.5s':([0,10,12,14],3,6),'RAVS_FINAL_90x7.5s':([0,10,12,13,14],3,6)}
mode_set, repeats, conditions=expected_modes.get(profile,([],0,0))
expected=len(mode_set)*repeats*conditions
counts=r.groupby(['mode','condition']).size()
complete=expected>0 and (e.event=='run_complete').any() and len(r)==expected and set(r['mode'])==set(mode_set) and len(counts)==len(mode_set)*conditions and counts.eq(repeats).all() and r.groupby('mode').condition.nunique().eq(conditions).all()
if profile=='RAVS_FINAL_90x7.5s':
 final_conditions=['N0_A180','TX0250_A180','TX0500_A090','BOTH0500_A180','TX1000_A180','TX1200_A180']
 schedule=[]
 for trial in range(90):
  block=trial//5; rep=block//6; ci=(block%6+rep)%6
  mode=mode_set[(trial%5+ci+2*rep)%5]
  schedule.append((trial+1,mode,final_conditions[ci]))
 actual=list(r[['trial','mode','condition']].itertuples(index=False,name=None))
 completed=e[e.event=='trial_complete']
 expected_labels={i:f'R{m}_{c}' for i,m,c in schedule}
 complete=bool(complete and actual==schedule and len(completed)==90 and len(start)==1 and (e.event=='run_complete').sum()==1 and not (e.event=='run_abort').any() and completed.research_trial.is_unique and all(expected_labels.get(i)==label for i,label in zip(completed.research_trial,completed.condition)) and d.condition.eq(d.research_trial.map(expected_labels)).all())
 status_path=run_root/'status.txt' if (run_root/'status.txt').exists() else a.run.parent/'status.txt'
 complete=bool(complete and status_path.exists() and 'status=complete' in status_path.read_text(encoding='utf-8-sig').splitlines())
 # Report per-mode dispersion and the actual sample-coverage gate separately.
 metrics=['camera_peak_cm','camera_p99_speed','camera_p99_accel','camera_p99_jerk','max_root_gap_cm','max_extra_cm','camera_extra_peak_cm','camera_offset_active_s','camera_offset_mean_cm']
 r.groupby(['mode','condition'])[metrics].agg(['count','min','median','max']).to_csv(out/'dispersion.csv')
 pd.DataFrame(schedule,columns=['trial','mode','condition']).to_csv(out/'expected_schedule.csv',index=False)
 (out/'coverage_status.txt').write_text(f'complete={complete}\nusable={len(r)}/90\n',encoding='utf-8')
med=r.groupby(['mode','condition']).median(numeric_only=True).reset_index()
refmode=0 if 0 in set(r['mode']) else 13 if 14 in set(r['mode']) else 12 if 13 in set(r['mode']) else 10 if {11,12}&set(r['mode']) else 6
reference=med[med['mode']==refmode].drop(columns=['mode']);suffix=f'_R{refmode}';comp=med.merge(reference,on='condition',suffixes=('',suffix))
for metric in ['camera_peak_cm','camera_p99_speed','camera_p99_accel','camera_p99_jerk','max_root_gap_cm','max_extra_cm']:
 comp[metric+'_reduction_vs'+suffix+'_pct']=100*(1-comp[metric]/comp[metric+suffix].replace(0,np.nan))
comp.to_csv(out/f'comparison_vs_R{refmode}.csv',index=False)
if profile=='RAVS_FINAL_90x7.5s':
 ref13=med[med['mode']==13].drop(columns=['mode'])
 direct=med[med['mode']==14].merge(ref13,on='condition',suffixes=('','_R13'))
 for metric in ['camera_peak_cm','camera_p99_speed','camera_p99_accel','camera_p99_jerk','max_root_gap_cm','max_extra_cm','camera_extra_peak_cm','camera_offset_active_s','camera_offset_mean_cm']:
  direct[metric+'_reduction_vs_R13_pct']=100*(1-direct[metric]/direct[metric+'_R13'].replace(0,np.nan))
 direct.to_csv(out/'R14_vs_R13.csv',index=False)

print(f'Profile {profile}; usable {len(r)}/{expected}; coverage valid: {complete}; median sampling dt range: {r.median_dt_ms.min():.2f}-{r.median_dt_ms.max():.2f} ms')
print(med.pivot(index='mode',columns='condition',values='camera_peak_cm').round(2).to_string())
print('Review status, settings, sampling, all safety metrics and within-condition dispersion. Fast is screening, not final validation.')

if profile=='RAVS_FINAL_90x7.5s' and not complete:raise SystemExit("Incomplete or unexpected final matrix; partial diagnostics only.")
