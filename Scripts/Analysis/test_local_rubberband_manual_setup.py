"""Offline mock tests for map-generation orchestration; not an Unreal runtime test."""
import importlib.util
from pathlib import Path
import sys
import types
import unittest
from unittest.mock import Mock, patch

script = Path(__file__).resolve().parents[1] / 'LocalRubberband' / 'SetupManualLevel.py'


class ManualSetupTests(unittest.TestCase):
    def setUp(self):
        class Pawn: pass
        class CMC: pass
        class InputScript: pass
        cdo = Pawn()
        cdo.get_editor_property = lambda k: {'character_movement': CMC(), 'input_script': InputScript()}[k]
        pawn_cls, gm_cls = object(), object()
        gm = types.SimpleNamespace(get_editor_property=lambda k: pawn_cls)
        self.level = Mock()
        self.level.is_in_play_in_editor.return_value = False
        self.level.new_level_from_template.return_value = True
        self.level.load_level.return_value = True
        self.util = Mock()
        self.util.get_dirty_map_packages.return_value = []
        self.util.get_dirty_content_packages.return_value = []
        world = Mock()
        world.get_path_name.return_value = '/Game/SCB/LocalRubberband/Lv_LocalRubberbandManual.Lv_LocalRubberbandManual'
        world.get_world_settings.return_value.get_editor_property.return_value = gm_cls
        editor = Mock()
        editor.get_editor_world.return_value = world
        self.assets = Mock()
        self.exists = False
        self.assets.does_asset_exist.side_effect = lambda path: self.exists if path.endswith('Manual') else True
        self.assets.load_blueprint_class.side_effect = lambda p: gm_cls if p.endswith('GameMode') else pawn_cls
        ue = types.SimpleNamespace(LevelEditorSubsystem='level', UnrealEditorSubsystem='editor',
            get_editor_subsystem=lambda k: self.level if k=='level' else editor,
            EditorLoadingAndSavingUtils=self.util, EditorAssetLibrary=self.assets,
            get_default_object=lambda cls: gm if cls is gm_cls else cdo,
            LocalRubberbandCharacter=Pawn, LocalRubberbandMovementComponent=CMC,
            LocalRubberbandInputScriptComponent=InputScript, log=Mock())
        spec = importlib.util.spec_from_file_location('manual_setup_test', script)
        self.mod = importlib.util.module_from_spec(spec)
        with patch.dict(sys.modules, {'unreal': ue}):
            spec.loader.exec_module(self.mod)

    def test_create_new_from_original(self):
        self.mod.main()
        self.level.new_level_from_template.assert_called_once_with(self.mod.TARGET, self.mod.SOURCE)
        self.level.load_level.assert_not_called()

    def test_existing_never_overwritten(self):
        self.exists = True
        self.mod.main()
        self.level.load_level.assert_called_once_with(self.mod.TARGET)
        self.level.new_level_from_template.assert_not_called()

    def test_dirty_packages_abort(self):
        self.util.get_dirty_content_packages.return_value = ['unsaved']
        with self.assertRaisesRegex(RuntimeError, 'Save All'):
            self.mod.main()
        self.level.new_level_from_template.assert_not_called()

    def test_pie_abort(self):
        self.level.is_in_play_in_editor.return_value = True
        with self.assertRaisesRegex(RuntimeError, 'Stop PIE'):
            self.mod.main()
        self.level.new_level_from_template.assert_not_called()

if __name__ == '__main__':
    unittest.main()
