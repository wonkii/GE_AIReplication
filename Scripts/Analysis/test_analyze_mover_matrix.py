import unittest
from collections import Counter
from analyze_mover_matrix import ORDER,NAMES,summarize_ticks

def tick(role, frame, x, resim=0, cache=None):
    return dict(role=role,frame=str(frame),base_ms=str(frame*16),step_ms='16',cache_frame=str(frame if cache is None else cache),cache_base_ms=str(frame*16),resim=str(resim),root_x=str(x),root_y='0',root_z='0',input_x='1',input_y='0',input_z='0',vx='500',vy='0',vz='0')
class MatrixTests(unittest.TestCase):
    def test_plan(self):
        self.assertEqual(Counter(ORDER),dict.fromkeys(NAMES,5))
        for i in range(0,80,16): self.assertEqual(set(ORDER[i:i+16]),set(NAMES))
    def test_revision(self):
        out=summarize_ticks([tick('client',1,100),tick('server',1,60),tick('client',1,65,1)])
        self.assertEqual(out['observed_first_prediction_gap_max_cm'],40)
        self.assertEqual(out['observed_replay_revision_max_cm'],35)
    def test_reject_stale_cache(self):
        out=summarize_ticks([tick('client',1,100,cache=0),tick('server',1,60)])
        self.assertEqual(out['matched_frames'],0); self.assertIsNone(out['observed_first_prediction_gap_max_cm'])
    def test_resim_not_original(self):
        out=summarize_ticks([tick('client',1,100,1),tick('server',1,60)])
        self.assertEqual(out['matched_frames'],0)
if __name__=='__main__': unittest.main()
