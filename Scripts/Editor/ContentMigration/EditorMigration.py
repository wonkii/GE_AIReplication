"""Run inside Unreal Editor Python, never with system Python. Preview by default."""
import hashlib
import json
from collections import Counter
from pathlib import Path
import unreal

ROOT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).resolve()
HERE = ROOT / 'Scripts/Editor/ContentMigration'
MANIFEST = HERE / 'manifest.json'
PLAN = json.loads(MANIFEST.read_text(encoding='utf-8'))
OUT = ROOT / 'Saved/ContentMigration'
REG = unreal.AssetRegistryHelpers.get_asset_registry()
LIB = unreal.EditorAssetLibrary
SAVE = unreal.EditorLoadingAndSavingUtils
GROUPS = ('Research', 'Gameplay', 'Shared', 'Templates')


def package(rel):
    return '/Game/' + Path(rel).with_suffix('').as_posix()


def data_at(rel):
    # Exact package lookup, not load_asset: redirectors must not count as assets.
    path = package(rel)
    return [x for x in (REG.get_assets_by_package_name(unreal.Name(path)) or [])
            if x.is_valid() and str(x.package_name) == path]


def state(rel):
    data = data_at(rel)
    real = [x for x in data if not x.is_redirector()]
    if len(real) > 1:
        return 'ambiguous'
    if real:
        if str(real[0].asset_name) != Path(rel).stem:
            return 'ambiguous'
        return 'real'
    if data:
        return 'redirector'
    if (ROOT / 'Content' / rel).exists():
        return 'unindexed'
    return 'missing'


def inspect(rows):
    results = []
    for r in rows:
        old, new = state(r['old']), state(r['new'])
        if old == 'real' and new == 'missing': status = 'pending'
        elif old in ('missing', 'redirector') and new == 'real' and (ROOT / 'Content' / r['new']).is_file(): status = 'moved'
        else: status = 'blocked'
        results.append(dict(r, old_state=old, new_state=new, status=status))
    return results


def report(name, results):
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / (name + '.json')).write_text(json.dumps(results, indent=2, ensure_ascii=False), encoding='utf-8')
    unreal.log('[ContentMigration] ' + name + ': ' + str(dict(Counter(x['status'] for x in results))))
    for x in results:
        if x['status'] == 'blocked': unreal.log_warning(str(x))


def preflight():
    if not (ROOT / 'GE_AIReplication.uproject').is_file(): raise RuntimeError('Wrong project')
    if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world() is not None:
        raise RuntimeError('Stop PIE first')
    REG.wait_for_completion()
    if SAVE.get_dirty_map_packages() or SAVE.get_dirty_content_packages():
        raise RuntimeError('Save all or discard unrelated changes before migration')


def preview():
    preflight()
    results = inspect([r for r in PLAN['rows'] if r['new']])
    report('preview', results)
    return results


def move_group(group, apply=False):
    if group not in GROUPS: raise ValueError(GROUPS)
    preflight()
    rows = [r for r in PLAN['rows'] if r['kind'] == 'asset' and r['group'] == group]
    results = inspect(rows)
    report('before_' + group, results)
    if any(r['status'] == 'blocked' for r in results): raise RuntimeError('Blocked: inspect report before retry')
    if not apply: return results
    # Save after each successful move, and stop at first failure. No automatic rollback/deletion.
    receipt = OUT / 'verified_destinations.json'
    if receipt.exists(): receipt.unlink()
    for r in results:
        if r['status'] == 'moved': continue
        old, new = package(r['old']), package(r['new'])
        data = data_at(r['old'])
        if len(data) != 1 or str(data[0].asset_class_path.asset_name) in ('World', 'ObjectRedirector'):
            raise RuntimeError('Unexpected asset type: ' + old)
        folder = new.rsplit('/', 1)[0]
        if not LIB.does_directory_exist(folder) and not LIB.make_directory(folder):
            raise RuntimeError('Cannot create destination: ' + folder)
        if not LIB.rename_asset(old, new): raise RuntimeError('Move failed: ' + old)
        if not SAVE.save_dirty_packages(True, True): raise RuntimeError('Save failed: ' + new)
        if not LIB.save_asset(new, only_if_is_dirty=False): raise RuntimeError('Destination save failed: ' + new)
        if state(r['new']) != 'real': raise RuntimeError('Destination not registered: ' + new)
        unreal.log('[ContentMigration] moved ' + old + ' -> ' + new)
    results = inspect(rows)
    report('after_' + group, results)
    if any(x['status'] != 'moved' for x in results): raise RuntimeError('Group incomplete; inspect report')
    return results


def verify_destinations():
    # This is existence/registry validation, not reference graph or gameplay validation.
    preflight()
    receipt = OUT / 'verified_destinations.json'
    if receipt.exists(): receipt.unlink()
    results = inspect([r for r in PLAN['rows'] if r['new']])
    report('verify', results)
    if any(x['status'] != 'moved' for x in results): raise RuntimeError('Migration incomplete or duplicate sources')
    receipt.write_text(json.dumps({'manifest_sha256':hashlib.sha256(MANIFEST.read_bytes()).hexdigest(),
                                   'project':str(ROOT), 'count':len(results)}, indent=2), encoding='utf-8')
    unreal.log('[ContentMigration] Destination verification passed. Close editor before text path update.')

if __name__ == '__main__':
    preview()
