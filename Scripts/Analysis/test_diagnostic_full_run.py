import csv,tempfile,unittest
from pathlib import Path
from analyze_mover_diagnostic import ORDER,run,validate,settings
from test_analyze_mover_diagnostic import row

class FullRunTest(unittest.TestCase):
    def test_complete_synthetic_session(self):
        events=[];phases=[];samples=[]
        def ev(i,n,t,k,detail=''):
            events.append(dict(research_trial=str(i),condition=n,auto_time_s=str(t),event=k,detail=detail))
        ev(1,ORDER[0],0,'run_start')
        seq=0
        for i,n in enumerate(ORDER,1):
            t0=(i-1)*10+1
            ev(i,n,t0,'diag_settings','smooth=1_camera=root_client_rate=60_server_rate=60_send_count=6_fault_limit=8_disable_cvar=0');ev(i,n,t0,'trial_start');ev(i,n,t0+2.5,'sham_start' if n.startswith('N0') else 'burst_start');ev(i,n,t0+2.55,'turn')
            if not n.startswith('N0'):ev(i,n,t0+2.5+int(n.split('_')[0][-4:])/1000,'burst_end')
            ev(i,n,t0+5.5,'release');ev(i,n,t0+7.5,'trial_complete')
            for j in range(150):
                t=t0+j*.05
                for stage,role in [('pre_sim','server'),('post_sim','server'),('pre_sim','client'),('post_sim','client'),('finalize','client'),('post_actor','client'),('end_frame','client')]:
                    seq+=1;r=row(stage,t=t,x=5*j,role=role,pending=j,cache=j)
                    r.update(trial=str(i),condition=n,seq=str(seq),engine_frame=str(i*1000+j),np_smoothing='1',np_step_ms='16',np_disable_smoothing='0');phases.append(r)
                samples.append(dict(research_trial=str(i),condition=n,mode='3',segment=str(i),auto_start_yaw='0'))
        ev(18,ORDER[-1],181,'run_complete','all_diagnostic_trials')
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)
            for name,rr in [('auto_events.csv',events),('diagnostic_phases.csv',phases),('samples.csv',samples)]:
                with (p/name).open('w',newline='') as f:
                    w=csv.DictWriter(f,fieldnames=list(rr[0]));w.writeheader();w.writerows(rr)
            cfg,summary=run(p);self.assertEqual(cfg[0],'M1');self.assertEqual(len(summary),6);self.assertTrue((p/'diagnostic_intervals.csv').is_file())
        with self.assertRaises(ValueError):validate(events[:-1],phases,samples)
if __name__=='__main__':unittest.main()
