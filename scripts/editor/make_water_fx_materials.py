"""Create the water effect materials: M_WaterFoam (the wake, the splash rings and the whitecaps),
M_WaterSpray (rail spray and splash drops) and M_WindStreak (UWindStreakComponent), and the
underwater post process M_Underwater (UOceanSurfaceComponent).

All three are unlit and take their opacity from per-instance custom data 0, so each foam patch,
spray puff and streak fades on its own. The look is cartoon water: soft shapes, no hard edges, no
white balls.

- M_WaterFoam, on flat planes lying on the water: a soft-edged patch of foam whose inside is the
  Water plugin's tiling foam texture, sampled in world space so overlapping patches show one
  continuous sheet of foam and not a row of stamps. Custom data 1 (0..1) breaks the foam up: the
  texture's thin parts go first, until only flecks are left. Custom data 2 (0..1) opens a hole in
  the middle, which turns a patch into the ring a splash leaves.
- M_WaterSpray, on SM_SprayPuff: dense in the middle and fading to nothing at its silhouette, so a
  puff has no outline; stretched and overlapped by the components they read as a sheet of spray.
- M_WindStreak, on planes: a soft-edged ripple, faint, tapering to nothing at both ends.

They are translucent but small and few (WaterFxBudget in the C++: at most 400 instances between
them), unlit, and use one small texture: cheap on the iPhone.

Run:  scripts/run-python.sh scripts/editor/make_water_fx_materials.py -AllowCommandletRendering -vulkan -RenderOffScreen
(Materials compile only with a renderer since UE 5.9.)
"""
import unreal

MATERIAL_DIR = '/Game/Materials'
mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()

# Emissive level that reads as white foam next to sunlit water under a high sun. The effect components
# set Brightness on their own instance of the material from the level's sun (WaterFx::FoamBrightness),
# so foam is not a lamp in the storm's low light.
BRIGHTNESS = 2.2
# The Water plugin's tiling foam, and how much water one repeat of it covers (cm).
FOAM_TEXTURE = '/Water/Textures/Foam/T_WaterFlow_01_Foam_Tiled'
FOAM_TILE_CM = 420.0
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


def lift_towards_camera(material, lift_cm):
    """World position offset towards the camera: a flat patch lying on small chop is drawn lift_cm
    nearer the eye, so the water under it does not cut it into slivers. (Built from the camera's
    position: the CameraVector node is a pixel-shader input and fails to compile in an offset.)"""
    camera = node(material, unreal.MaterialExpressionCameraPositionWS, -900, 700)
    world = node(material, unreal.MaterialExpressionWorldPosition, -900, 800)
    towards = unary(material, unreal.MaterialExpressionNormalize,
                    op(material, unreal.MaterialExpressionSubtract, camera, world, -700, 750), -550, 750)
    offset = op(material, unreal.MaterialExpressionMultiply, towards, const(material, lift_cm, -550, 850), -400, 700)
    mel.connect_material_property(offset, '', unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)


def instance_opacity(material):
    return node(material, unreal.MaterialExpressionPerInstanceCustomData, -1400, 200, data_index=0, const_default_value=1.0)


def finish(material, name):
    errors = mel.recompile_material(material)
    if errors:
        raise RuntimeError(f'{name} does not compile: {list(errors)}')
    assets.save_loaded_asset(material, only_if_is_dirty=False)
    print(f'Created {MATERIAL_DIR}/{name}')


def custom_data(material, index, default, x, y):
    return node(material, unreal.MaterialExpressionPerInstanceCustomData, x, y, data_index=index, const_default_value=default)


def smooth(material, s, x, y):
    """s * s * (3 - 2 s): a smoothstep of a value already in 0..1."""
    three_minus = op(material, unreal.MaterialExpressionSubtract, const(material, 3.0, x, y + 150),
                     op(material, unreal.MaterialExpressionMultiply, s, const(material, 2.0, x, y + 250), x + 150, y + 200), x + 300, y + 150)
    return op(material, unreal.MaterialExpressionMultiply, op(material, unreal.MaterialExpressionMultiply, s, s, x + 150, y), three_minus, x + 450, y)


def world_foam(material, tile_cm, offset, x, y):
    """The foam texture's red channel, laid over the world's XY with one repeat every tile_cm."""
    texture = unreal.load_asset(FOAM_TEXTURE)
    if not texture:
        raise RuntimeError(f'{FOAM_TEXTURE} not found: is the Water plugin enabled?')
    world = node(material, unreal.MaterialExpressionWorldPosition, x, y)
    xy = unary(material, unreal.MaterialExpressionComponentMask, world, x + 200, y)
    xy.set_editor_property('r', True)
    xy.set_editor_property('g', True)
    xy.set_editor_property('b', False)
    xy.set_editor_property('a', False)
    uv = op(material, unreal.MaterialExpressionAdd,
            op(material, unreal.MaterialExpressionMultiply, xy, const(material, 1.0 / tile_cm, x + 200, y + 100), x + 350, y),
            const(material, offset, x + 350, y + 100), x + 500, y)
    sample = node(material, unreal.MaterialExpressionTextureSample, x + 650, y)
    sample.set_editor_property('texture', texture)
    sample.set_editor_property('sampler_source', unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    mel.connect_material_expressions(uv, '', sample, 'UVs')
    red = node(material, unreal.MaterialExpressionComponentMask, x + 850, y, r=True, g=False, b=False, a=False)
    mel.connect_material_expressions(sample, '', red, '')
    return red


def make_foam():
    m = get_material('M_WaterFoam')
    uv = node(m, unreal.MaterialExpressionTextureCoordinate, -3200, 300)
    centre = node(m, unreal.MaterialExpressionConstant2Vector, -3200, 450, r=0.5, g=0.5)
    distance = op(m, unreal.MaterialExpressionDistance, uv, centre, -3000, 350)
    d = op(m, unreal.MaterialExpressionMultiply, distance, const(m, 2.0, -3000, 500), -2850, 400)  # 0 centre, 1 edge
    # The patch's body, 0 at its rim and 1 from half way in.
    edge = unary(m, unreal.MaterialExpressionSaturate,
                 op(m, unreal.MaterialExpressionMultiply,
                    unary(m, unreal.MaterialExpressionOneMinus, d, -2700, 400), const(m, 2.0, -2700, 550), -2550, 400), -2400, 400)
    # The hole (custom data 2): 0 inside it, rising to 1 outside. With no hole the term is 1 everywhere.
    hole = custom_data(m, 2, 0.0, -3000, 900)
    no_hole = unary(m, unreal.MaterialExpressionOneMinus,
                    unary(m, unreal.MaterialExpressionSaturate,
                          op(m, unreal.MaterialExpressionMultiply, hole, const(m, 50.0, -2850, 1000), -2700, 900), -2550, 900), -2400, 900)
    inner = unary(m, unreal.MaterialExpressionSaturate,
                  op(m, unreal.MaterialExpressionAdd,
                     op(m, unreal.MaterialExpressionMultiply, op(m, unreal.MaterialExpressionSubtract, d, hole, -2700, 750),
                        const(m, 4.0, -2700, 850), -2550, 750), no_hole, -2250, 800), -2100, 800)
    body = op(m, unreal.MaterialExpressionMultiply, edge, inner, -1900, 500)

    # The foam: two scales of the tiling texture, so the repeat does not show.
    fine = world_foam(m, FOAM_TILE_CM, 0.0, -3200, 1300)
    coarse = world_foam(m, FOAM_TILE_CM * 2.7, 0.37, -3200, 1600)
    noise = op(m, unreal.MaterialExpressionAdd,
               op(m, unreal.MaterialExpressionMultiply, fine, const(m, 0.7, -2300, 1400), -2150, 1300),
               op(m, unreal.MaterialExpressionMultiply, coarse, const(m, 0.6, -2300, 1700), -2150, 1600), -2000, 1450)
    # Where there is foam the texture decides, helped in the patch's middle and held back towards its
    # rim: lace all the way through, denser in the middle, thinning out to flecks, and no drawn edge.
    # Breaking up (custom data 1) lowers the whole level: the thin parts go first, then all of it.
    #   solid = saturate((noise + 0.6 * body - 0.45 - 0.9 * erosion) * 2.5)
    erosion = custom_data(m, 1, 0.0, -2300, 1900)
    level = op(m, unreal.MaterialExpressionSubtract,
               op(m, unreal.MaterialExpressionAdd, noise,
                  op(m, unreal.MaterialExpressionSubtract,
                     op(m, unreal.MaterialExpressionMultiply, body, const(m, 0.6, -2000, 1250), -1850, 1200),
                     const(m, 0.45, -1850, 1300), -1700, 1250), -1550, 1400),
               op(m, unreal.MaterialExpressionMultiply, erosion, const(m, 0.9, -2150, 2000), -2000, 1900), -1400, 1500)
    solid = unary(m, unreal.MaterialExpressionSaturate,
                  op(m, unreal.MaterialExpressionMultiply, level, const(m, 2.5, -1400, 1650), -1250, 1500), -1100, 1500)
    # A soft falloff over the whole patch on top of that, so its outline is never a line.
    shape = smooth(m, body, -1700, 550)

    opacity = op(m, unreal.MaterialExpressionMultiply,
                 op(m, unreal.MaterialExpressionMultiply, instance_opacity(m), shape, -1200, 300), solid, -1000, 300)
    color = node(m, unreal.MaterialExpressionVectorParameter, -800, -250, parameter_name='Color', default_value=FOAM_COLOR)
    emissive_and_opacity(m, color, unary(m, unreal.MaterialExpressionSaturate, opacity, -850, 300))
    lift_towards_camera(m, 10.0)
    finish(m, 'M_WaterFoam')


def make_spray():
    m = get_material('M_WaterSpray')
    m.set_editor_property('two_sided', False)
    # 1 facing the camera, 0 at the silhouette.
    facing = unary(m, unreal.MaterialExpressionOneMinus,
                   node(m, unreal.MaterialExpressionFresnel, -1500, -300, exponent=1.0, base_reflect_fraction=0.0), -1300, -300)
    edge = node(m, unreal.MaterialExpressionVectorParameter, -1200, -150, parameter_name='EdgeColor',
                default_value=unreal.LinearColor(0.72, 0.90, 0.98, 1.0))
    core = node(m, unreal.MaterialExpressionVectorParameter, -1200, -50, parameter_name='Color', default_value=FOAM_COLOR)
    shade = node(m, unreal.MaterialExpressionLinearInterpolate, -900, -200)
    mel.connect_material_expressions(edge, '', shade, 'A')
    mel.connect_material_expressions(core, '', shade, 'B')
    mel.connect_material_expressions(facing, '', shade, 'Alpha')
    # No outline: the puff thins out to nothing towards its silhouette.
    soft = op(m, unreal.MaterialExpressionMultiply, facing, facing, -1100, 250)
    opacity = op(m, unreal.MaterialExpressionMultiply, instance_opacity(m), soft, -900, 250)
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
    # Along the ripple (u): 0 at the ends, 1 in the middle, eased both ways.
    along = op(m, unreal.MaterialExpressionMin, u, op(m, unreal.MaterialExpressionSubtract, const(m, 1.0, -2200, 350), u, -2050, 300), -1900, 250)
    taper = smooth(m, unary(m, unreal.MaterialExpressionSaturate,
                            op(m, unreal.MaterialExpressionMultiply, along, const(m, 2.0, -1900, 350), -1750, 250), -1600, 250), -1450, 0)
    # Across (v): densest along the middle, nothing at the sides, with no line anywhere.
    across = unary(m, unreal.MaterialExpressionAbs, op(m, unreal.MaterialExpressionSubtract, v, const(m, 0.5, -2200, 550), -2050, 500), -1900, 500)
    body = smooth(m, unary(m, unreal.MaterialExpressionSaturate,
                           unary(m, unreal.MaterialExpressionOneMinus,
                                 op(m, unreal.MaterialExpressionMultiply, across, const(m, 2.0, -1900, 650), -1750, 500), -1600, 500), -1450, 500),
                  -1300, 600)
    ripple = op(m, unreal.MaterialExpressionMultiply, taper, body, -700, 400)
    opacity = op(m, unreal.MaterialExpressionMultiply, instance_opacity(m), ripple, -550, 300)
    color = node(m, unreal.MaterialExpressionVectorParameter, -800, -250, parameter_name='Color', default_value=FOAM_COLOR)
    emissive_and_opacity(m, color, opacity)
    lift_towards_camera(m, 12.0)
    finish(m, 'M_WindStreak')


def make_underwater():
    """M_Underwater: the view from under the surface (UOceanSurfaceComponent blends it in by how deep the
    camera is). The scene is tinted turquoise and fades into a turquoise fog with distance, paler
    looking up towards the light and deeper looking down, so the sea from below is luminous and soft
    rather than dark. A post process material after tonemapping: one full-screen pass, no translucency,
    and supported by the mobile renderer."""
    path = f'{MATERIAL_DIR}/M_Underwater'
    if assets.does_asset_exist(path) and not assets.delete_asset(path):
        raise RuntimeError(f'Could not delete {path} to rebuild it')
    m = asset_tools.create_asset('M_Underwater', MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('material_domain', unreal.MaterialDomain.MD_POST_PROCESS)
    m.set_editor_property('blendable_location', unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    scene = node(m, unreal.MaterialExpressionSceneTexture, -1400, -200, scene_texture_id=unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    depth = node(m, unreal.MaterialExpressionSceneTexture, -1400, 100, scene_texture_id=unreal.SceneTextureId.PPI_SCENE_DEPTH)
    tint = node(m, unreal.MaterialExpressionVectorParameter, -1400, -400, parameter_name='Tint',
                default_value=unreal.LinearColor(0.55, 0.95, 0.95, 1.0))
    shallow = node(m, unreal.MaterialExpressionVectorParameter, -1400, 300, parameter_name='FogColorUp',
                   default_value=unreal.LinearColor(0.30, 0.85, 0.82, 1.0))
    deep = node(m, unreal.MaterialExpressionVectorParameter, -1400, 450, parameter_name='FogColorDown',
                default_value=unreal.LinearColor(0.02, 0.30, 0.36, 1.0))
    density = node(m, unreal.MaterialExpressionScalarParameter, -1400, 600, parameter_name='FogDensity', default_value=1.0 / 1800.0)
    scene_rgb = node(m, unreal.MaterialExpressionComponentMask, -1150, -200, r=True, g=True, b=True, a=False)
    mel.connect_material_expressions(scene, 'Color', scene_rgb, '')
    tinted = node(m, unreal.MaterialExpressionMultiply, -1000, -250)
    mel.connect_material_expressions(scene_rgb, '', tinted, 'A')
    mel.connect_material_expressions(tint, '', tinted, 'B')
    # 1 - exp(-depth * density): 0 at the lens, most of the way to the fog colour by a couple of tens of metres.
    optical = node(m, unreal.MaterialExpressionMultiply, -1100, 100)
    mel.connect_material_expressions(depth, 'Color', optical, 'A')
    mel.connect_material_expressions(density, '', optical, 'B')
    optical_r = node(m, unreal.MaterialExpressionComponentMask, -950, 100, r=True, g=False, b=False, a=False)
    mel.connect_material_expressions(optical, '', optical_r, '')
    clear = node(m, unreal.MaterialExpressionExponential, -800, 100)
    neg = op(m, unreal.MaterialExpressionMultiply, optical_r, const(m, -1.0, -950, 200), -800, 150)
    mel.connect_material_expressions(neg, '', clear, '')
    fog = unary(m, unreal.MaterialExpressionOneMinus, clear, -650, 100)
    # Looking up (the camera vector points back at the eye, so its z is negative): the paler colour.
    camera = node(m, unreal.MaterialExpressionCameraVectorWS, -1400, 750)
    camera_z = node(m, unreal.MaterialExpressionComponentMask, -1250, 750, r=False, g=False, b=True, a=False)
    mel.connect_material_expressions(camera, '', camera_z, '')
    up = unary(m, unreal.MaterialExpressionSaturate, op(m, unreal.MaterialExpressionAdd,
               op(m, unreal.MaterialExpressionMultiply, camera_z, const(m, -0.8, -1100, 850), -950, 750), const(m, 0.45, -950, 850), -800, 750), -650, 750)
    fog_color = node(m, unreal.MaterialExpressionLinearInterpolate, -500, 400)
    mel.connect_material_expressions(deep, '', fog_color, 'A')
    mel.connect_material_expressions(shallow, '', fog_color, 'B')
    mel.connect_material_expressions(up, '', fog_color, 'Alpha')
    result = node(m, unreal.MaterialExpressionLinearInterpolate, -300, 0)
    mel.connect_material_expressions(tinted, '', result, 'A')
    mel.connect_material_expressions(fog_color, '', result, 'B')
    mel.connect_material_expressions(fog, '', result, 'Alpha')
    mel.connect_material_property(result, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(m, 'M_Underwater')


make_foam()
make_spray()
make_streak()
make_underwater()
print('=== Water FX materials created ===')
