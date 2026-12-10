"""Creates /Game/Research/ObserverSmoothing/Materials/M_RbGhost for the video overlay (rb.Ghost.Draw 2).

Translucent, unlit, no depth test (the red ghost body shows through the real mesh), parameters Color and Opacity.
Run once inside the editor: Output Log > Cmd > Python, then
    py "Scripts/Editor/AssetSetup/CreateRubberbandGhostMaterial.py"
(path relative to the project folder; use the full path if it is not found). Saves the asset; commit it with the code.
"""
import unreal

FOLDER, NAME = "/Game/Research/ObserverSmoothing/Materials", "M_RbGhost"
path = f"{FOLDER}/{NAME}"

if unreal.EditorAssetLibrary.does_asset_exist(path):
    unreal.log(f"{path} already exists, nothing to do")
else:
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("disable_depth_test", True)
    mat.set_editor_property("two_sided", True)
    lib = unreal.MaterialEditingLibrary
    color = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -500, 0)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(1.0, 0.12, 0.12, 1.0))
    lib.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    opacity = lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -500, 250)
    opacity.set_editor_property("parameter_name", "Opacity")
    opacity.set_editor_property("default_value", 0.35)
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    unreal.log(f"created {path}")
