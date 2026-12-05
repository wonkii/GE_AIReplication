import unittest
from collections import Counter
from analyze_mover_diagnostic import *

def row(phase,t=0,x=0,visual=None,cam=None,pending=1,offset=0,cache=1,rollback=0,role='client',resim='0',input_x=1):
    r=dict(phase=phase,role=role,time_s=str(t),step_frame=str(cache),base_ms=str(cache*16),step_ms='16',cache_frame=str(cache),cache_base_ms=str(cache*16),resim=resim,np_pending=str(pending),np_offset=str(offset),rollback_serial=str(rollback),input_x=str(input_x),input_y='0',input_z='0')
    for p,z in [('root',x),('visual',x if visual is None else visual),('camera',x if cam is None else cam),('sync',x)]:
        r.update({p+'_x':str(z),p+'_y':'0',p+'_z':'0'})
    return r
class DiagTests(unittest.TestCase):
    def test_order(self):
        self.assertEqual(Counter(ORDER),dict.fromkeys(NAMES,3)); self.assertEqual(len(ORDER),18)
    def test_settings(self):
        self.assertEqual(settings({'detail':'smooth=1_camera=visual_client_rate=60_server_rate=60_send_count=6_fault_limit=8_disable_cvar=0'})[0],'M2')
        with self.assertRaises(ValueError):settings({'detail':'smooth=0_camera=visual_client_rate=60_server_rate=60_send_count=6_fault_limit=8_disable_cvar=0'})
    def test_flags_unreliable(self):
        rr=[row('pre_sim',input_x=1),row('pre_sim',role='server',input_x=-1),row('pre_sim',input_x=1,rollback=1),row('post_sim',x=4),row('post_sim',x=40,rollback=1)]
        e=tick_evidence(rr);self.assertEqual(e['pre_raw_resim'],0);self.assertEqual(e['client_pre_key_revisits'],1);self.assertEqual(e['observed_post_revision_max_cm'],36);self.assertEqual(e['matched_first_observed_input_mismatch_fraction'],1)
    def test_finalize_matching(self):
        rr=[row('finalize',x=10),row('finalize',x=20,rollback=1),row('finalize',x=90,pending=2,rollback=2),row('finalize',x=100,offset=-1,rollback=3)]
        e=finalized_revisions(rr);self.assertEqual(e['same_target_finalize_revision_count'],1);self.assertEqual(e['same_target_finalize_revision_max_cm'],10)
    def test_interval_separation(self):
        rr=[row('end_frame',t=0,x=0),row('end_frame',t=.01,x=100,visual=10,cam=20,pending=2,offset=-3,cache=0,rollback=1)]
        a=intervals(rr,0,0)[0];self.assertEqual(a['pending_delta'],1);self.assertEqual(a['offset_delta'],-3);self.assertEqual(a['cache_frame_delta'],-1);self.assertEqual(a['visual_offset_delta_cm'],90);self.assertEqual(a['visual_signed_speed_cms'],1000)
    def test_100ms(self):
        rr=[row('end_frame',t=i*.01,x=i*5) for i in range(251)];w=speed_windows(rr,0,0);self.assertEqual(len(w),24);self.assertAlmostEqual(w[0]['visual_along'],500)
if __name__=='__main__':unittest.main()
