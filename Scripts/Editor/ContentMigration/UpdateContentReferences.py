"""System Python CLI. Preview by default; apply only after editor destination receipt."""
import argparse
import difflib
import hashlib
import json
from pathlib import Path
import re
from datetime import datetime

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
MANIFEST = HERE / 'manifest.json'
PLAN = json.loads(MANIFEST.read_text(encoding='utf-8'))
OUT = ROOT / 'Saved/ContentMigration'
REPL = PLAN['replacements']
PAT = re.compile('(?:' + '|'.join(re.escape(x) for x in sorted(REPL, key=len, reverse=True)) + r')(?=$|[^A-Za-z0-9_])')
# Package paths in text and /Game/ roots used by asset generators; object names stay intact.


def files():
    for folder in ('Config','Source','Scripts','Tools','docs'):
        for p in sorted((ROOT/folder).rglob('*')):
            if not p.is_file() or HERE in p.parents: continue
            if p.suffix.lower() not in ('.ini','.cpp','.h','.hpp','.cs','.py','.ps1','.cmd','.bat','.md','.json','.txt'): continue
            if folder == 'docs' and p.relative_to(ROOT).parts[1] in ('Archive','Migration'): continue
            yield p
    if (ROOT/'README.md').is_file(): yield ROOT/'README.md'


def rewrite_text(path, text):
    # Core Redirects intentionally contain legacy paths; never rewrite them.
    if path.suffix.lower() != '.ini':
        return PAT.sub(lambda m: REPL[m.group()], text)
    protected = False
    lines = []
    for line in text.splitlines(keepends=True):
        section = re.match(r'^\s*\[([^\]]+)\]\s*(?:[;#].*)?$', line.lstrip('\ufeff').rstrip('\r\n'))
        if section:
            protected = section.group(1).strip().casefold() == 'coreredirects'
        # Also preserve redirect declarations even outside the expected section.
        redirect = re.match(r'^\s*[+!.-]?\s*\w*Redirects\s*=', line, re.IGNORECASE)
        lines.append(line if protected or redirect else PAT.sub(lambda m: REPL[m.group()], line))
    return ''.join(lines)


def changes():
    for p in files():
        raw=p.read_bytes()
        try: old=raw.decode('utf-8')
        except UnicodeDecodeError: raise RuntimeError('Unexpected encoding; inspect ' + str(p))
        new=rewrite_text(p, old)
        if new != old: yield p,raw,new.encode('utf-8')


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--apply',action='store_true')
    ap.add_argument('--editor-closed',action='store_true',help='Confirm all Unreal Editor processes for this project are closed')
    args=ap.parse_args()
    if not (ROOT/'GE_AIReplication.uproject').is_file(): raise RuntimeError('Copy kit to v3 project root first')
    items=list(changes())
    OUT.mkdir(parents=True,exist_ok=True)
    diff=OUT/'text_reference_changes.diff'
    with diff.open('w',encoding='utf-8',newline='') as f:
        for p,old,new in items:
            rel=p.relative_to(ROOT).as_posix()
            for line in difflib.unified_diff(old.decode('utf-8').splitlines(),new.decode('utf-8').splitlines(),'old/'+rel,'new/'+rel,lineterm=''):
                f.write(line+'\n')
    print(f'{len(items)} text files would change; diff: {diff}')
    if not args.apply: return
    if not args.editor_closed: ap.error('--apply requires --editor-closed')
    receipt_path=OUT/'verified_destinations.json'
    if not receipt_path.is_file(): raise RuntimeError('Run verify_destinations() in Unreal Editor before applying paths')
    receipt=json.loads(receipt_path.read_text(encoding='utf-8'))
    expected=[r for r in PLAN['rows'] if r['new']]
    if (receipt['manifest_sha256'] != hashlib.sha256(MANIFEST.read_bytes()).hexdigest() or Path(receipt['project']).resolve() != ROOT or receipt['count'] != len(expected)):
        raise RuntimeError('Invalid or stale verification receipt')
    missing=[r['new'] for r in expected if not (ROOT/'Content'/r['new']).is_file()]
    if missing: raise RuntimeError('Missing destinations: '+str(missing))
    if not items: return
    backup=OUT/('text_backup_'+datetime.now().strftime('%Y%m%d_%H%M%S_%f'))
    for p,old,new in items:
        target=backup/p.relative_to(ROOT);target.parent.mkdir(parents=True,exist_ok=True);target.write_bytes(old)
    for p,old,new in items:
        if p.read_bytes()!=old: raise RuntimeError('File changed since preview: '+str(p))
    for p,old,new in items: p.write_bytes(new)
    print(f'Updated {len(items)} text files. Originals: {backup}. Rebuild before running demos.')

if __name__=='__main__': main()
