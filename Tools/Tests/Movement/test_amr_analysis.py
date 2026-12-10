"""Synthetic measurement and launcher routing tests; does not launch UE."""
import csv
from pathlib import Path
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[3]/'Tools'/'Analysis'/'B_OwnerRecovery'))
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'Scripts' / 'Experiments' / 'B_OwnerRecovery'))
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'Tools' / 'Analysis' / 'B_OwnerRecovery'))
import analyze_amr_tests as a
import run_tx_parallel as launcher

def fixture(i):
    pair=i//2; mode=i%2; loss=(0,.25,1.2)[pair%3]
    m=dict(id=i,pair_id=pair,amr_enabled=mode,pattern=a.PATTERNS[(pair//3)%6],loss_s=loss,repeat=pair//18,status='complete',loss_start=1,loss_end=1+loss)
    rows=[]
    for n in range(166):
        t=n/10; near=int(t>=4)
        rows.append(dict(time=t,loss=int(loss>0 and 1<=t<1+loss),amr_enabled=mode,amr_status=4 if mode and t>=4 else 0,amr_missing=54 if mode else 0,amr_replaced=54 if mode else 0,amr_remaining_cm=0,amr_delivered_cm=0,server_gap_travel_cm=50,root_server_error_cm=0 if near else 20,display_server_error_cm=0 if near else 30,server_debt_settled=mode*near,root_synchronized=near,display_synchronized=near,fallback=0,server_x=100*t,server_y=0))
    return m,rows

class Test(unittest.TestCase):
    def test_measure(self):
        m,r=fixture(5); result=a.evaluate(m,r); self.assertEqual(result['root_sync_s'],1.8); self.assertEqual(result['debt_settled_s'],1.8)
        r[-1]['display_synchronized']=0; self.assertEqual(a.evaluate(m,r)['display_sync_s'],'')
        r[0]['amr_enabled']=0
        with self.assertRaises(ValueError): a.evaluate(m,r)
    def test_full_and_incomplete(self):
        with tempfile.TemporaryDirectory() as d:
            d=Path(d); out=d/'out.csv'
            for i in range(108):
                m,r=fixture(i); a.write(d/f'case_{i:03d}_meta.csv',[m],list(m)); a.write(d/f'case_{i:03d}_samples.csv',r,list(r[0]))
            self.assertTrue(a.analyze([d],out)); self.assertEqual(len(a.read(out.with_name('out_pairs.csv'))),54)
            (d/'case_107_samples.csv').unlink(); self.assertFalse(a.analyze([d],out))
    def test_workers(self):
        for mode,count in ((False,54),(True,108)):
            for n in range(1,5):
                groups=[launcher.assigned(w,n,mode) for w in range(n)]
                self.assertEqual(set.union(*groups),set(range(count))); self.assertEqual(sum(map(len,groups)),count)
                if mode:
                    self.assertTrue(all((i^1) in g for g in groups for i in g))
        args=launcher.worker_args('editor',Path('clone'),'p.uproject',0,2,17800,'log',True)
        self.assertIn('-AmrAutoSuite',args)

if __name__=='__main__': unittest.main()
