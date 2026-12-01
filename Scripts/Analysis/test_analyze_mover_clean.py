import unittest
from analyze_mover_clean import metrics

class MetricsTest(unittest.TestCase):
    def test_world_yaw(self):
        rows=[]
        p=0.
        for i in range(400):
            t=i*.05; phase=t%5
            v=500 if phase<2 else -500 if phase<4 else 0
            p+=v*.05
            rows.append(dict(auto_trial_s=t,auto_start_yaw=90,root_x=0,root_y=p,root_z=0,camera_x=-400,camera_y=p,camera_z=0,reported_speed_xy=abs(v)))
        m=metrics(rows)
        self.assertAlmostEqual(m['steady_cm_s'],500)
        self.assertAlmostEqual(m['max_cross_track_cm'],0)
        self.assertAlmostEqual(m['camera_root_distance_cm'],400)
        self.assertLess(m['reverse_90_s'],.06)
        self.assertLess(m['stop_5cm_s'],.06)

if __name__=='__main__': unittest.main()
