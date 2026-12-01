"""Run in Unreal Editor once, after enabling Mover and Network Prediction and rebuilding."""
import unreal

ROOT = '/Game/SCB/LocalRubberband/'
SOURCE = ROOT + 'Lv_LocalRubberbandManual'
FALLBACK = ROOT + 'Lv_LocalRubberband'
TARGET = ROOT + 'Lv_LocalRubberbandCompare'
MOVER = '/Script/GE_AIReplication.LocalRubberbandMoverPawn'


def require(ok, message):
    if not ok:
        raise RuntimeError('[LRB Compare] ' + message)


def main():
    level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    util = unreal.EditorLoadingAndSavingUtils
    assets = unreal.EditorAssetLibrary
    require(not level.is_in_play_in_editor(), 'Stop PIE first.')
    require(not util.get_dirty_map_packages() and not util.get_dirty_content_packages(), 'Save All first.')
    # Native class registration is independent of Python wrapper exposure.
    comparison_path = '/Script/GE_AIReplication.LocalRubberbandComparisonSubsystem'
    comparison_class = unreal.load_class(None, comparison_path)
    require(comparison_class is not None,
            'Native class not found: ' + comparison_path +
            '. Close Editor, build Development Editor, then reopen the same project.')
    unreal.log('[LRB Compare] Native comparison class found: ' + comparison_class.get_path_name())
    mover_path = '/Script/Mover.MoverComponent'
    mover_class = unreal.load_class(None, mover_path)
    require(mover_class is not None,
            'Native class not found: ' + mover_path +
            '. Enable Mover and restart Editor.')
    unreal.log('[LRB Compare] Native Mover class found: ' + mover_class.get_path_name())
    mover = unreal.load_class(None, MOVER)
    require(mover, 'Rebuild and restart. Expected native class: ' + MOVER)
    require(isinstance(unreal.get_default_object(mover), unreal.Pawn), 'Comparison Mover class is not a Pawn.')
    gm = assets.load_blueprint_class(ROOT + 'BP_LocalRubberbandGameMode')
    pawn = assets.load_blueprint_class(ROOT + 'BP_LocalRubberbandCharacter_Clean')
    require(gm and pawn, 'Missing existing CMC GameMode or pawn.')
    require(unreal.get_default_object(gm).get_editor_property('default_pawn_class') == pawn, 'Baseline GameMode must use Clean CMC pawn.')
    require(isinstance(unreal.get_default_object(pawn), unreal.LocalRubberbandCharacter), 'Wrong CMC parent.')
    if assets.does_asset_exist(TARGET):
        require(level.load_level(TARGET), 'Could not open comparison map.')
    else:
        source = SOURCE if assets.does_asset_exist(SOURCE) else FALLBACK
        require(assets.does_asset_exist(source), 'Source map not found.')
        require(level.new_level_from_template(TARGET, source), 'Could not duplicate level. See guide for Save As.')
    world = editor.get_editor_world()
    require(world and world.get_path_name().split('.')[0] == TARGET, 'Wrong active map.')
    require(world.get_world_settings().get_editor_property('default_game_mode') == gm, 'Set new map World Settings GameMode Override to BP_LocalRubberbandGameMode, then Save All.')
    unreal.log('[LRB Compare] Ready: ' + TARGET + ' | Play As Client, 1 player, one process, network emulation OFF. 1/2/3/R/N/O.')


if __name__ == '__main__':
    main()
