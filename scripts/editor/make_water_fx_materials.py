"""Create the water effect materials: M_WaterFoam, M_WaterSpray (UBoardWakeComponent) and M_WindStreak
(UWindStreakComponent).

All three are unlit and take their opacity from per-instance custom data 0, so each foam patch,
spray puff and streak fades on its own. The look is cartoon: clean shapes, soft where the foam is.

- M_WaterFoam, on flat planes: a filled disc with a soft smoothstep edge, so the overlapping
  patches of a wake merge into one soft, continuous foam trail.
- M_WaterSpray, on SM_SprayPuff: a puffy white ball, shaded bluish towards its silhouette so each
  puff reads as a little round cloud of water.
- M_WindStreak, on long thin planes: a crisp line across, tapering to points at both ends.

They are translucent but small and few (a wake has at most 200 patches, 320 puffs and 170
streaks), unlit, and need no textures: cheap on the iPhone.

Run:  scripts/run-python.sh scripts/editor/make_water_fx_materials.py -AllowCommandletRendering -vulkan -RenderOffScreen
(Materials compile only with a renderer since UE 5.9.)
"""
import unreal

MATERIAL_DIR = '/Game/Materials'
mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()

# Emissive level that reads as white foam next to sunlit water under the levels' sun.
BRIGHTNESS = 2.2
FOAM_COLOR = unreal.LinearColor(0.93, 0.98, 1.0, 1.0)


def get_material(name):
    """Makes the material afresh (the wake and streak components find these by path; clearing a graph
    in place with delete_all_material_expressions trips an engine assertion in the commandlet)."""
    path = f'{MATERIAL_DIR}/{name}'
    if assets.does_asset_exist(path) and not assets.delete_asset(path):
        raise RuntimeError(f'Could not delete {path} to rebuild it')
    material = asset_tools.create_asset(name, MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property('two_sided', True)
    material.set_editor_property('used_with_instanced_static_meshes', True)
    return material


def node(material, cls, x, y, **props):
    n = mel.create_material_expression(material, cls, x, y)
    for key, value in props.items():
        n.set_editor_property(key, value)
    return n


def const(material, value, x, y):
    return node(material, unreal.MaterialExpressionConstant, x, y, r=value)


def op(material, cls, a, b, x, y):
    n = node(material, cls, x, y)
    mel.connect_material_expressions(a, '', n, 'A')
    mel.connect_material_expressions(b, '', n, 'B')
    return n


def unary(material, cls, a, x, y):
    n = node(material, cls, x, y)
    mel.connect_material_expressions(a, '', n, '')
    return n


def crisp(material, value, edge, sharpness, x, y):
    """saturate((edge - value) * sharpness): 1 inside, 0 outside, with a narrow soft band."""
    diff = op(material, unreal.MaterialExpressionSubtract, const(material, edge, x - 200, y + 60), value, x, y)
    return unary(material, unreal.MaterialExpressionSaturate,
                 op(material, unreal.MaterialExpressionMultiply, diff, const(material, sharpness, x, y + 120), x + 150, y), x + 300, y)


def emissive_and_opacity(material, color_node, opacity_node):
    brightness = node(material, unreal.MaterialExpressionScalarParameter, -600, -50, parameter_name='Brightness', default_value=BRIGHTNESS)
    mel.connect_material_property(op(material, unreal.MaterialExpressionMultiply, color_node, brightness, -350, -150), '',
                                  unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(opacity_node, '', unreal.MaterialProperty.MP_OPACITY)


def instance_opacity(material):
    return node(material, unreal.MaterialExpressionPerInstanceCustomData, -1400, 200, data_index=0, const_default_value=1.0)


def finish(material, name):
    mel.recompile_material(material)
    assets.save_loaded_asset(material, only_if_is_dirty=False)
    print(f'Created {MATERIAL_DIR}/{name}')


def make_foam():
    m = get_material('M_WaterFoam')
    uv = node(m, unreal.MaterialExpressionTextureCoordinate, -2200, 300)
    centre = node(m, unreal.MaterialExpressionConstant2Vector, -2200, 450, r=0.5, g=0.5)
    distance = op(m, unreal.MaterialExpressionDistance, uv, centre, -2000, 350)
    d = op(m, unreal.MaterialExpressionMultiply, distance, const(m, 2.0, -2000, 500), -1850, 400)  # 0 centre, 1 edge
    # A filled disc: solid over its inner half, then a smoothstep to nothing at the edge. Overlapping
    # patches merge into one soft, continuous trail with no visible circles.
    s = unary(m, unreal.MaterialExpressionSaturate,
              op(m, unreal.MaterialExpressionMultiply,
                 unary(m, unreal.MaterialExpressionOneMinus, d, -1700, 400), const(m, 1.8, -1700, 550), -1550, 400), -1400, 400)
    three_minus = op(m, unreal.MaterialExpressionSubtract, const(m, 3.0, -1400, 550),
                     op(m, unreal.MaterialExpressionMultiply, s, const(m, 2.0, -1400, 650), -1250, 600), -1100, 550)
    shape = op(m, unreal.MaterialExpressionMultiply, op(m, unreal.MaterialExpressionMultiply, s, s, -1250, 400), three_minus, -950, 400)
    opacity = op(m, unreal.MaterialExpressionMultiply, instance_opacity(m), shape, -800, 300)
    color = node(m, unreal.MaterialExpressionVectorParameter, -800, -250, parameter_name='Color', default_value=FOAM_COLOR)
    emissive_and_opacity(m, color, opacity)
    finish(m, 'M_WaterFoam')


def make_spray():
    m = get_material('M_WaterSpray')
    fresnel = node(m, unreal.MaterialExpressionFresnel, -1200, -300, exponent=2.0, base_reflect_fraction=0.0)
    edge = node(m, unreal.MaterialExpressionVectorParameter, -1200, -150, parameter_name='EdgeColor',
                default_value=unreal.LinearColor(0.62, 0.82, 0.95, 1.0))
    core = node(m, unreal.MaterialExpressionVectorParameter, -1200, -50, parameter_name='Color', default_value=FOAM_COLOR)
    shade = node(m, unreal.MaterialExpressionLinearInterpolate, -900, -200)
    mel.connect_material_expressions(core, '', shade, 'A')
    mel.connect_material_expressions(edge, '', shade, 'B')
    mel.connect_material_expressions(fresnel, '', shade, 'Alpha')
    # Nearly opaque while it lives: punchy, readable puffs; the wake fades them out with age.
    opacity = op(m, unreal.MaterialExpressionMultiply, instance_opacity(m), const(m, 1.5, -1200, 350), -900, 250)
    emissive_and_opacity(m, shade, unary(m, unreal.MaterialExpressionSaturate, opacity, -700, 250))
    finish(m, 'M_WaterSpray')


def make_streak():
    m = get_material('M_WindStreak')
    uv = node(m, unreal.MaterialExpressionTextureCoordinate, -2400, 300)
    u = unary(m, unreal.MaterialExpressionComponentMask, uv, -2200, 250)
    u.set_editor_property('r', True)
    u.set_editor_property('g', False)
    v = unary(m, unreal.MaterialExpressionComponentMask, uv, -2200, 450)
    v.set_editor_property('r', False)
    v.set_editor_property('g', True)
    # Along the streak (u): 0 at the ends, 1 in the middle, tapering over the outer 40%.
    along = op(m, unreal.MaterialExpressionMin, u, op(m, unreal.MaterialExpressionSubtract, const(m, 1.0, -2200, 350), u, -2050, 300), -1900, 250)
    taper = unary(m, unreal.MaterialExpressionSaturate, op(m, unreal.MaterialExpressionMultiply, along, const(m, 2.5, -1900, 350), -1750, 250), -1600, 250)
    # Across (v): a line whose half-width shrinks with the taper, so the ends come to points.
    across = unary(m, unreal.MaterialExpressionAbs, op(m, unreal.MaterialExpressionSubtract, v, const(m, 0.5, -2200, 550), -2050, 500), -1900, 500)
    half_width = op(m, unreal.MaterialExpressionMultiply, taper, const(m, 0.42, -1600, 600), -1450, 550)
    line = unary(m, unreal.MaterialExpressionSaturate,
                 op(m, unreal.MaterialExpressionMultiply, op(m, unreal.MaterialExpressionSubtract, half_width, across, -1300, 500),
                    const(m, 14.0, -1300, 650), -1150, 500), -1000, 500)
    opacity = op(m, unreal.MaterialExpressionMultiply, instance_opacity(m), line, -800, 300)
    color = node(m, unreal.MaterialExpressionVectorParameter, -800, -250, parameter_name='Color', default_value=FOAM_COLOR)
    emissive_and_opacity(m, color, opacity)
    finish(m, 'M_WindStreak')


make_foam()
make_spray()
make_streak()
print('=== Water FX materials created ===')
