"""Rebuild the range's original opaque shader from Unreal Editor Python."""

import unreal


path = "/Game/Rendering/M_RangeFlat"
material = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
if not material:
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_RangeFlat", "/Game/Rendering", unreal.Material, unreal.MaterialFactoryNew()
    )
if not material:
    raise RuntimeError(f"Could not create {path}")

edit = unreal.MaterialEditingLibrary
edit.delete_all_material_expressions(material)
material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)


def node(expression, x, y):
    return edit.create_material_expression(material, expression, x, y)


tint = node(unreal.MaterialExpressionVectorParameter, -650, -150)
tint.set_editor_property("parameter_name", "Color")
tint.set_editor_property("default_value", unreal.LinearColor(0.35, 0.41, 0.48, 1))
normal = node(unreal.MaterialExpressionPixelNormalWS, -850, 90)
light = node(unreal.MaterialExpressionConstant3Vector, -850, 245)
light.set_editor_property("constant", unreal.LinearColor(-0.49, -0.42, 0.76, 1))
dot = node(unreal.MaterialExpressionDotProduct, -620, 120)
edit.connect_material_expressions(normal, "", dot, "A")
edit.connect_material_expressions(light, "", dot, "B")
clamp = node(unreal.MaterialExpressionSaturate, -460, 120)
edit.connect_material_expressions(dot, "", clamp, "Input")
contrast = node(unreal.MaterialExpressionMultiply, -290, 120)
contrast.set_editor_property("const_b", 0.38)
edit.connect_material_expressions(clamp, "", contrast, "A")
ambient = node(unreal.MaterialExpressionAdd, -130, 120)
ambient.set_editor_property("const_b", 0.62)
edit.connect_material_expressions(contrast, "", ambient, "A")
color = node(unreal.MaterialExpressionMultiply, 50, -45)
edit.connect_material_expressions(tint, "RGB", color, "A")
edit.connect_material_expressions(ambient, "", color, "B")
if not edit.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
    raise RuntimeError("Could not connect the range material output")
if not unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False):
    raise RuntimeError(f"Could not save {path}")
