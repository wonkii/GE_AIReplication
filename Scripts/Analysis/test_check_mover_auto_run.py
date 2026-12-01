import csv
import tempfile
import unittest
from pathlib import Path
from check_mover_auto_run import check


class CoverageTest(unittest.TestCase):
    def create(self, folder, complete=True, clean=False):
        events=[]; rows=[]
        def event(mode,time,name,detail=''):
            events.append({'trial_mode':mode,'trial_time_s':time,'event':name,'detail':detail})
        event(0,'NA','run_start','ABC_20s_clean' if clean else 'ABC_20s_3bursts')
        for mode in (1,2,3):
            event(mode,0,'trial_start')
            for i in range(4):
                for dt,key in ((0,'W'),(2,'S'),(4,'release')):
                    event(mode,5*i+dt,'input',key)
                if i and not clean:
                    event(mode,5*i+1.5,'burst_start')
                    event(mode,5*i+2.7,'burst_end')
            event(mode,20,'trial_complete')
            for i in range(200):
                t=i/10; cycle=int(t/5); phase=t-5*cycle
                rows.append(dict(mode=mode,segment=mode,auto_trial_s=t,auto_input='W' if phase<2 else 'S' if phase<4 else 'REST',burst_active=int(not clean and cycle>0 and 1.5<=phase<2.7),burst_count=0 if clean else max(0,cycle-1)+(1 if cycle>0 and phase>=1.5 else 0),visual_offset_cm=0,server_now_gap_cm=0,reported_speed_xy=600))
        event(3,20,'run_complete' if complete else 'run_abort')
        for name,data in [('auto_events.csv',events),('samples.csv',rows)]:
            with (folder/name).open('w',newline='') as f:
                w=csv.DictWriter(f,fieldnames=data[0]);w.writeheader();w.writerows(data)
        (folder/'mover_rollbacks.csv').write_text('time_s,segment,rollback_count,to_server_frame,from_server_frame\n')

    def test_complete(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp); self.create(folder); self.assertEqual(check(folder),[])

    def test_clean(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp); self.create(folder,clean=True); self.assertEqual(check(folder),[])

    def test_clean_rejects_burst(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp); self.create(folder)
            p=folder/"auto_events.csv"; p.write_text(p.read_text().replace("ABC_20s_3bursts","ABC_20s_clean"))
            self.assertTrue(any("unexpected burst" in x for x in check(folder)))

    def test_abort(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp); self.create(folder,False); self.assertIn('Aborted run',check(folder))

    def test_missing_burst(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp); self.create(folder)
            p=folder/'auto_events.csv'; data=p.read_text().splitlines(); p.write_text('\n'.join(x for x in data if not x.startswith('2,11.5,burst_start'))+'\n')
            self.assertTrue(any('Mode 2: missing burst' in x for x in check(folder)))


if __name__=='__main__': unittest.main()
