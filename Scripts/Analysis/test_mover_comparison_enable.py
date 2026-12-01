import importlib.util, pathlib, tempfile, shutil, json, unittest, sys, types
root_dir=pathlib.Path(__file__).resolve().parents[2]
p=root_dir/'Scripts/LocalRubberband'
def load(name):
    spec=importlib.util.spec_from_file_location(name,p/(name+'.py')); m=importlib.util.module_from_spec(spec); spec.loader.exec_module(m); return m
class TestEnable(unittest.TestCase):
    def test_merge_and_idempotence(self):
        with tempfile.TemporaryDirectory() as d:
            root=pathlib.Path(d); project=root/'GE_AIReplication.uproject'; shutil.copy(root_dir/'GE_AIReplication.uproject',project)
            original=json.loads(project.read_text(encoding='utf-8-sig')); m=load('EnableMoverComparison'); m.enable(root); first=json.loads(project.read_text()); m.enable(root); self.assertEqual(first,json.loads(project.read_text())); self.assertEqual(original['Modules'],first['Modules']); self.assertEqual(original,json.loads(project.with_suffix('.uproject.before_mover_compare.bak').read_text())); self.assertTrue(all(any(e['Name']==name and e['Enabled'] for e in first['Plugins']) for name in ('Mover','MoverExamples','NetworkPrediction')))
    def test_disabled_existing_plugin(self):
        with tempfile.TemporaryDirectory() as d:
            root=pathlib.Path(d); project=root/'GE_AIReplication.uproject'; project.write_text(json.dumps({'Plugins':[{'Name':'Mover','Enabled':False,'Extra':'keep'}]})); load('EnableMoverComparison').enable(root); result=json.loads(project.read_text()); self.assertEqual(result['Plugins'][0],{'Name':'Mover','Enabled':True,'Extra':'keep'})
    def test_duplicates_no_write(self):
        with tempfile.TemporaryDirectory() as d:
            root=pathlib.Path(d); project=root/'GE_AIReplication.uproject'; raw='{"Plugins":[{"Name":"Mover"},{"Name":"Mover"}]}';project.write_text(raw)
            with self.assertRaises(ValueError):load('EnableMoverComparison').enable(root)
            self.assertEqual(raw,project.read_text())
if __name__=='__main__': unittest.main()
