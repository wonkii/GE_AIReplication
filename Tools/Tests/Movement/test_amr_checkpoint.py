"""Engine-independent fixture/recording handshake tests. No UE/OBS session is launched."""
import json
from pathlib import Path
import tempfile
import unittest
import sys
from types import SimpleNamespace
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'Scripts' / 'Experiments' / 'B_OwnerRecovery'))
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'Tools' / 'Analysis' / 'B_OwnerRecovery'))
import run_amr_checkpoint as runner
import analyze_amr_checkpoint as a
from analyze_amr_tests import write, read


def fixture(i,manual=False,finish=18.,reason="observation_limit"):
    pair=i//2; mode=i%2; pattern=a.PATTERNS[pair//3%14]; loss=(0,.25,1.2)[pair%3]; window=.25 if loss==.25 else 1.2
    m=dict(id=i,pair_id=pair,amr_enabled=mode,pattern=pattern,loss_s=loss,repeat=pair//42,status='complete',loss_start=2,loss_end=2+loss,suite='checkpoint_v1',window_s=window,input_stop_s=4.5,record_requested=0,start_wall_time=1000,max_speed=500)
    if manual: m.update(suite='checkpoint_manual_v13',input_stop_s=10.,actual_end_s=finish,end_reason=reason)
    keys=a.PATTERN_INPUTS[int(pattern[1:])-1]; rows=[]; inputs=[]; server=[]; x=y=0
    for n in range(-60,round(finish*60)+1):
        t=n/60
        key='NONE' if t<0 or t>=m['input_stop_s'] else ('W' if pattern[0]=='M' else 'NONE') if t<2 else keys[min(len(keys)-1,int((t-2)/window*len(keys)))]
        vx,vy=a.VECTORS[key]; x+=vx*500/60; y+=vy*500/60
        r=dict(time=t,loss=int(loss>0 and 2<=t<2+loss),amr_enabled=mode,amr_status=0,amr_missing=0,amr_replaced=0,amr_remaining_cm=0,amr_delivered_cm=0,server_gap_travel_cm=0,root_server_error_cm=0,display_server_error_cm=0,server_debt_settled=0,root_synchronized=int(t>=5),display_synchronized=int(t>=5),fallback=0,isolated=0,root_vx=vx*500,root_vy=vy*500,intent_x=vx,intent_y=vy)
        for k in ('root','native','display','server','camera'):
            r[k+'_x']=x; r[k+'_y']=y
        if manual: r.update(server_speed_cm_s=(vx*vx+vy*vy)**.5*500,display_speed_cm_s=(vx*vx+vy*vy)**.5*500,manual_stable=int(t>=finish and reason=='stable_sync'))
        rows.append(r); inputs.append(dict(wall_time=1000+t,sim_time_ms=n*17,sequence=n+61,input_x=vx,input_y=vy)); server.append(dict(wall_time=1000+t,server_frame=n+61,sequence=n+61,input_x=vx,input_y=vy))
    return m,rows,inputs,server

class FakeOBS:
    def __init__(self,path,active=False): self.path=path; self.active=active; self.starts=0; self.stops=0
    def get_record_status(self): return SimpleNamespace(output_active=self.active,output_paused=False,output_duration=1230)
    def start_record(self): self.active=True; self.starts+=1
    def stop_record(self): self.active=False; self.stops+=1; self.path.write_bytes(b'synthetic, not video'); return SimpleNamespace(output_path=str(self.path))

class CheckpointTests(unittest.TestCase):
    def test_routing(self):
        for repeats in (1,3):
            expected=a.expected_ids(repeats)
            for n in range(1,5):
                groups=[runner.assigned(expected,i,n) for i in range(n)]
                self.assertEqual(set.union(*groups),expected); self.assertEqual(sum(map(len,groups)),len(expected)); self.assertTrue(all(i^1 in g for g in groups for i in g))
        self.assertEqual(a.expected_ids(1,35),{70,71})
        self.assertIn('-CheckpointRecord',runner.worker_command('ue',Path('x'),0,1,17800,'log',1,35,True))
    def test_manual_record_command(self):
        cmd=runner.worker_command('ue',Path('x'),0,1,17800,'log',1,None,False,manual_record=True)
        self.assertIn('-CheckpointManualRecord',cmd)
        self.assertIn('-CheckpointVisualize',cmd)
        self.assertNotIn('-CheckpointTechnicalView',cmd)
        self.assertIn('-CheckpointRepeats=1',cmd)
        self.assertNotIn('-CheckpointRecord',cmd)
        self.assertEqual(len(a.expected_ids(1)),84)
        self.assertEqual(len(a.expected_ids(1,35)),2)
    def test_all_patterns_and_missing_segment(self):
        for i in range(84):
            m,r,ci,si=fixture(i); result=a.evaluate_case(m,r,ci,si); self.assertEqual(result['verdict'],'MEASURED')
        m,r,ci,si=fixture(70)
        for point in ci:
            if point['input_y']==1.: point['input_y']=0
        with self.assertRaisesRegex(ValueError,'input missing'): a.evaluate_case(m,r,ci,si)
    def test_adaptive_manual(self):
        for i in range(84):
            m,r,ci,si=fixture(i,True,11.5,'stable_sync')
            result=a.evaluate_case(m,r,ci,si)
            self.assertEqual(result['end_reason'],'stable_sync'); self.assertEqual(result['actual_end_s'],11.5)
        m,r,ci,si=fixture(71,True,18.,'observation_limit')
        self.assertEqual(a.evaluate_case(m,r,ci,si)['verdict'],'MEASURED')
        m['end_reason']='stable_sync'
        with self.assertRaisesRegex(ValueError,'reason mismatch'): a.evaluate_case(m,r,ci,si)
    def test_native_bypass_and_pair_analysis(self):
        m,r,ci,si=fixture(70); r[300]['isolated']=1
        with self.assertRaisesRegex(ValueError,'Native bypass'): a.evaluate_case(m,r,ci,si)
        with tempfile.TemporaryDirectory() as d:
            p=Path(d); out=p/'summary.csv'; expected=set(range(66,72))
            for i in expected:
                m,r,ci,si=fixture(i)
                for name,records in (('meta',[m]),('samples',r),('client_inputs',ci),('server_inputs',si)):
                    write(p/f'case_{i:03d}_{name}.csv',records,list(records[0]))
            self.assertTrue(a.analyze([p],out,expected)['complete']); rows=read(out)
            self.assertEqual(rows[2]['server_endpoint_error_vs_normal_cm'],''); self.assertEqual(float(rows[-1]['server_endpoint_error_vs_normal_cm']),0.)
            (p/'case_071_client_inputs.csv').unlink(); self.assertFalse(a.analyze([p],out,expected)['complete'])
    def test_recording_protocol(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d); case=p/'run'; case.mkdir(); source=p/'obs.mkv'; fake=FakeOBS(source)
            rec=runner.Recorder(fake,p/'videos'); (case/'case_070_ready.flag').write_text('ready')
            rec.poll([case],{70,71}); self.assertTrue((case/'case_070_recording.flag').exists()); self.assertEqual(fake.starts,1)
            (case/'case_070_epoch.flag').write_text('.03'); rec.poll([case],{70,71}); self.assertAlmostEqual(rec.offset,1.2)
            (case/'case_070_meta.csv').write_text('finished'); rec.poll([case],{70,71}); self.assertEqual(fake.stops,1)
            self.assertTrue((p/'videos/case_070_raw.mkv').exists()); self.assertFalse(source.exists())
            rec.poll([case],{70,71}); self.assertEqual(fake.starts,1)
            (case/'case_071_ready.flag').write_text('ready'); rec.poll([case],{70,71}); rec.close()
            self.assertTrue(rec.entries[71]['interrupted']); self.assertEqual(fake.stops,2)
            with self.assertRaisesRegex(RuntimeError,'existing'): runner.Recorder(FakeOBS(source,True),p/'other')

if __name__=='__main__': unittest.main()
