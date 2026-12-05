import unittest
from analyze_mover_research import summarize, ORDER, check

class TestResearch(unittest.TestCase):
    def test_summary(self):
        rows=[]
        for i in range(4):
            r={'auto_trial_s':str(5.6+i*.01),'time_s':str(5.6+i*.01),'auto_input':'W','auto_start_yaw':'0','visual_offset_cm':'0','client_last_sim_frame':str(i),'server_last_sim_frame':str(i)}
            for p in ('root','visual','camera','server'):
                r.update({p+'_x':str(i*10),p+'_y':'0',p+'_z':'0'})
            rows.append(r)
        s=summarize(rows,[{'time_s':'5.615'}])
        self.assertAlmostEqual(s['visual_above_750_time_fraction'],1)
        self.assertEqual(s['same_frame_pairs'],4)
        self.assertEqual(s['same_frame_observed_gap_p95_cm'],0)
        self.assertEqual(s['rollback_sample_intervals'],1)
        self.assertEqual(s['visual_jump_max_cm'],10)
    def test_missing_run(self):
        self.assertTrue(check([],[],[]))
    def test_order(self):
        self.assertEqual(len(ORDER),27)
        self.assertTrue(all(ORDER.count(x)==3 for x in set(ORDER)))
