"""Repair v3.1 manifest and CoreRedirects for four approved reclassifications.
Run with system Python from project root, editor closed. Preview by default.
Does not modify Content packages or bypass the editor verification receipt.
"""
import argparse
import csv
import io
import json
import re
from datetime import datetime
from pathlib import Path

MOVES = {
    'Research/StateSync/Blueprints/BP_ImpulseVolume.uasset': 'Research/SharpMovement/Blueprints/Scenario/BP_ImpulseVolume.uasset',
    'Research/StateSync/Blueprints/Path/BP_Curve_Path.uasset': 'Research/SharpMovement/Blueprints/Scenario/Path/BP_Curve_Path.uasset',
    'Research/StateSync/Blueprints/Path/BP_Linear_Path.uasset': 'Research/SharpMovement/Blueprints/Scenario/Path/BP_Linear_Path.uasset',
    'Gameplay/Framework/Materials/MI_ThirdPersonColWay.uasset': 'Shared/LevelPrototyping/Materials/MI_ThirdPersonColWay.uasset',
}
ORIGINAL = {
    'Research/StateSync/Blueprints/BP_ImpulseVolume.uasset': 'JWJ/BP_ImpulseVolume.uasset',
    'Research/StateSync/Blueprints/Path/BP_Curve_Path.uasset': 'JWJ/Path/BP_Curve_Path.uasset',
    'Research/StateSync/Blueprints/Path/BP_Linear_Path.uasset': 'JWJ/Path/BP_Linear_Path.uasset',
    'Gameplay/Framework/Materials/MI_ThirdPersonColWay.uasset': 'ThirdPerson/MI_ThirdPersonColWay.uasset',
}

def pkg(rel): return '/Game/' + rel.rsplit('.', 1)[0]

RULE = re.compile(r'^\s*\+PackageRedirects\s*=\s*\(\s*OldName\s*=\s*"([^"]+)"\s*,\s*NewName\s*=\s*"([^"]+)"\s*\)\s*$', re.I)

def revise_ini(text):
    wanted = {pkg(ORIGINAL[mid]): (pkg(mid), pkg(final)) for mid,final in MOVES.items()}
    wanted.update({pkg(mid): (pkg(final),pkg(final)) for mid,final in MOVES.items()})
    seen = set(); core = False; core_end = None
    lines = text.splitlines(keepends=True)
    for i,line in enumerate(lines):
        s = re.match(r'^\s*\[([^\]]+)\]',line.lstrip('\ufeff'))
        if s:
            if core: core_end = i
            core = s.group(1).strip().casefold() == 'coreredirects'
            if core: core_end = None
        if not core: continue
        if line.lstrip().startswith((';','#')): continue
        m = RULE.fullmatch(line.rstrip('\r\n'))
        if not m:
            if 'PackageRedirects' in line and any('"'+k+'"' in line for k in wanted):
                raise RuntimeError('Unsupported redirect syntax; review manually: '+line)
            continue
        old,new=m.groups()
        if old not in wanted: continue
        if old in seen: raise RuntimeError('Duplicate redirect: '+old)
        seen.add(old)
        if new not in wanted[old]: raise RuntimeError('Unexpected redirect target: '+line)
        final=wanted[old][1]
        if new != final: lines[i] = line.replace('"'+new+'"','"'+final+'"',1)
    if core: core_end = len(lines)
    if core_end is None: raise RuntimeError('CoreRedirects section not found')
    if any(pkg(v) not in seen for v in ORIGINAL.values()): raise RuntimeError('Original recovery redirects missing; inspect DefaultEngine.ini')
    nl='\r\n' if '\r\n' in text else '\n'
    add=[f'+PackageRedirects=(OldName="{old}",NewName="{pair[1]}"){nl}' for old,pair in wanted.items() if old not in seen]
    if add:
        if core_end and not lines[core_end-1].endswith(('\n','\r')): lines[core_end-1]+=nl
        lines[core_end:core_end]=add
    return ''.join(lines)

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--apply',action='store_true'); ap.add_argument('--editor-closed',action='store_true')
    args=ap.parse_args()
    if args.apply and not args.editor_closed: ap.error('Close editor and pass --editor-closed')
    root=Path.cwd().resolve(); content=root/'Content'
    if not (root/'GE_AIReplication.uproject').is_file(): raise RuntimeError('Run from project root')
    manifest=root/'Scripts/Editor/ContentMigration/manifest.json'; ini=root/'Config/DefaultEngine.ini'
    original=manifest.read_bytes(); plan=json.loads(original.decode('utf-8-sig'))
    for mid,final in MOVES.items():
        old=ORIGINAL[mid]; matches=[r for r in plan['rows'] if r['old']==old]
        if len(matches)!=1 or matches[0]['new'] not in (mid,final): raise RuntimeError('Unexpected manifest row: '+old)
        p=content/final
        if not p.is_file() or not p.stat().st_size:
            found=[x.relative_to(content).as_posix() for x in content.rglob(Path(final).name)]
            raise RuntimeError(f'Expected destination missing or empty: {final}; found: {found}')
        print(f'{mid} -> {final} [file present]')
        matches[0]['new']=final
        matches[0]['group']=final.split('/')[0]
        for key in (pkg(old),pkg(mid)):
            prior=plan['replacements'].get(key)
            if prior not in (None,pkg(mid),pkg(final)): raise RuntimeError('Unexpected replacement: '+key)
            plan['replacements'][key]=pkg(final)
    rows=[r for r in plan['rows'] if r['new']]
    if len(rows)!=285 or len({r['new'].casefold() for r in rows})!=285: raise RuntimeError('Unexpected destination count or collision')
    missing=[r['new'] for r in rows if not (content/r['new']).is_file() or not (content/r['new']).stat().st_size]
    if missing: raise RuntimeError('Missing/empty destinations: '+str(missing))
    old_ini=ini.read_bytes(); text=old_ini.decode('utf-8'); new_ini=revise_ini(text).encode('utf-8')
    items=[(manifest,original,(json.dumps(plan,indent=2,ensure_ascii=False)+'\n').encode('utf-8')),(ini,old_ini,new_ini)]
    csvpath=root/'docs/Migration/v3_Content_PathMap.csv'
    if csvpath.is_file():
        raw=csvpath.read_bytes(); reader=csv.DictReader(io.StringIO(raw.decode('utf-8-sig'))); data=list(reader)
        for r in data:
            if r['old'] in ORIGINAL.values():
                mid=next(k for k,v in ORIGINAL.items() if v==r['old']); r['new']=MOVES[mid]; r['group']=r['new'].split('/')[0]
        stream=io.StringIO(newline=''); w=csv.DictWriter(stream,fieldnames=reader.fieldnames); w.writeheader(); w.writerows(data)
        items.append((csvpath,raw,stream.getvalue().encode('utf-8-sig')))
    items=[x for x in items if x[1]!=x[2]]
    print('285/285 destination files present and nonempty. Registry/reference validation still required.')
    print('Files to update:', [p.relative_to(root).as_posix() for p,_,_ in items])
    if not args.apply: print('Preview only; no files changed.'); return
    if not items: print('Already reconciled.'); return
    backup=root/'Saved/ContentMigration'/('reconcile_backup_'+datetime.now().strftime('%Y%m%d_%H%M%S_%f'))
    for p,old,new in items:
        b=backup/p.relative_to(root); b.parent.mkdir(parents=True,exist_ok=True); b.write_bytes(old)
    for p,old,new in items:
        if p.read_bytes()!=old: raise RuntimeError('File changed during check: '+str(p))
    for p,old,new in items: p.write_bytes(new)
    print('Updated. Backup:',backup)
    print('Restart editor and run verify_destinations() again with the new manifest. Keep CoreRedirects.')

if __name__=='__main__': main()
