"""Execute in UE 5.8 Editor after compiling the project. Never overwrites maps."""
import unreal

ROOT = '/Game/SCB/LocalRubberband/'
SOURCE = ROOT + 'Lv_LocalRubberband'
TARGET = ROOT + 'Lv_LocalRubberbandManual'


def require(ok, message):
    if not ok:
        raise RuntimeError('[LRB Manual] ' + message)


def main():
    level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    util = unreal.EditorLoadingAndSavingUtils
    require(not level.is_in_play_in_editor(), 'Stop PIE first.')
    require(not util.get_dirty_map_packages() and not util.get_dirty_content_packages(), 'Save All first.')
    assets = unreal.EditorAssetLibrary
    require(assets.does_asset_exist(SOURCE), 'Baseline map missing: ' + SOURCE)
    gm = assets.load_blueprint_class(ROOT + 'BP_LocalRubberbandGameMode')
    pawn = assets.load_blueprint_class(ROOT + 'BP_LocalRubberbandCharacter_Clean')
    require(gm and pawn, 'Missing existing GameMode or Clean character.')
    require(unreal.get_default_object(gm).get_editor_property('default_pawn_class') == pawn,
            'Baseline GameMode must use Clean character. Do not alter it for the manual lab.')
    cdo = unreal.get_default_object(pawn)
    require(isinstance(cdo, unreal.LocalRubberbandCharacter), 'Wrong Clean character parent.')
    require(isinstance(cdo.get_editor_property('character_movement'), unreal.LocalRubberbandMovementComponent), 'Wrong CMC.')
    require(isinstance(cdo.get_editor_property('input_script'), unreal.LocalRubberbandInputScriptComponent), 'Wrong input script.')
    if assets.does_asset_exist(TARGET):
        require(level.load_level(TARGET), 'Cannot open existing manual level.')
        unreal.log('[LRB Manual] Existing target opened; not overwritten.')
    else:
        require(level.new_level_from_template(TARGET, SOURCE), 'Template creation failed; see README for manual Save As.')
    world = editor.get_editor_world()
    require(world and world.get_path_name().split('.')[0] == TARGET, 'Unexpected active world; no edits made.')
    ws = world.get_world_settings()
    require(ws.get_editor_property('default_game_mode') == gm,
            'Manual map needs BP_LocalRubberbandGameMode override; set only in the new map and save.')
    unreal.log('[LRB Manual] Ready: ' + TARGET + ' | Play As Client, one player, one process, network emulation off.')


if __name__ == '__main__':
    main()
