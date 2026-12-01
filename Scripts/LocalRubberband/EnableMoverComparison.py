"""Run using ordinary Python with Unreal Editor closed; merge required plugins into .uproject."""
import json
from pathlib import Path
import shutil


def enable(root):
    project = root / 'GE_AIReplication.uproject'
    data = json.loads(project.read_text(encoding='utf-8-sig'))
    plugins = data.setdefault('Plugins', [])
    for name in ('Mover', 'MoverExamples', 'NetworkPrediction'):
        matches = [p for p in plugins if p.get('Name') == name]
        if len(matches) > 1:
            raise ValueError('Duplicate plugin entries: ' + name)
        if matches:
            matches[0]['Enabled'] = True
        else:
            plugins.append({'Name': name, 'Enabled': True})
    backup = project.with_suffix('.uproject.before_mover_compare.bak')
    if not backup.exists():
        shutil.copy2(project, backup)
    temp = project.with_suffix('.uproject.tmp')
    temp.write_text(json.dumps(data, ensure_ascii=False, indent=4) + '\n', encoding='utf-8')
    temp.replace(project)
    print('Enabled Mover, MoverExamples, NetworkPrediction. Backup: ' + str(backup))
    print('Set Network Prediction project settings as in 07_MoverComparison.md.')


if __name__ == '__main__':
    enable(Path(__file__).resolve().parents[2])
