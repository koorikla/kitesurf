"""Materials for the kites, the control bar, the chicken loop and the flying lines (run from create_materials.py).

Kept cheap for phones (SM5 deferred, no translucency):
  M_KiteCanopyBase   the canopy cloth: two-sided, the two-sided foliage shading model so the canopy glows
                     through when the sun is behind it, and the model's texture as a parameter.
  M_KiteCanopy*      one instance per kite model with its canopy texture (kite_textures.py).
  M_KiteGear         the Dacron tubes, valves, pulleys, bar and chicken loop: one palette texture (T_KiteGearPalette).
  M_KiteLines        the flying lines (UKiteLinesComponent): 2 mm tubes pushed out along their normals by the
                     distance to the camera so they stay MinPixels wide however far away, instead of breaking up
                     into dots. Their colour is the mesh's vertex colour: a quiet grey, with the steering lines'
                     red and blue ends. No light of their own, so they do not bloom.
  M_KiteBridle       an instance of M_KiteLines for the bridle on the kite: finer, and the grey as a parameter,
                     since the kite meshes carry no vertex colours.

update_kite_line_materials.py rebuilds just these two in place.
"""
import unreal

mel = unreal.MaterialEditingLibrary
MATERIAL_DIR = '/Game/Materials'
TEXTURE_DIR = '/Game/Textures'


def _load_texture(name):
    texture = unreal.EditorAssetLibrary.load_asset(f'{TEXTURE_DIR}/{name}')
    if not texture:
        raise RuntimeError(f'{name} is missing: run import_geometry.py first')
    return texture


def _constant(material, value, x, y):
    node = mel.create_material_expression(material, unreal.MaterialExpressionConstant, x, y)
    node.set_editor_property('r', value)
    return node


def _scalar_parameter(material, name, value, x, y):
    node = mel.create_material_expression(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property('parameter_name', name)
    node.set_editor_property('default_value', value)
    return node


def _rim(material, colour, strength):
    """colour * Fresnel * strength: a soft glow along the edges the surface turns away from the camera."""
    fresnel = mel.create_material_expression(material, unreal.MaterialExpressionFresnel, -700, 500)
    fresnel.set_editor_property('exponent', 3.0)
    fresnel.set_editor_property('base_reflect_fraction', 0.0)
    tinted = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -500, 500)
    mel.connect_material_expressions(colour, 'RGB', tinted, 'A')
    mel.connect_material_expressions(fresnel, '', tinted, 'B')
    rim = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, 500)
    mel.connect_material_expressions(tinted, '', rim, 'A')
    mel.connect_material_expressions(_constant(material, strength, -500, 620), '', rim, 'B')
    return rim


def _save(asset, name):
    unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False)
    print(f'Created {name}')


def make_canopy_base(recreate):
    material = recreate('M_KiteCanopyBase', unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property('two_sided', True)
    material.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    sample = mel.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -700, 0)
    sample.set_editor_property('parameter_name', 'Canopy')
    sample.set_editor_property('texture', _load_texture('T_KiteCanopy'))
    mel.connect_material_property(sample, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR)
    # Light through the cloth: the canopy's own colours, darker, as ripstop lets part of the sun through.
    transmission = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -350, 300)
    mel.connect_material_expressions(sample, 'RGB', transmission, 'A')
    mel.connect_material_expressions(_constant(material, 0.55, -550, 400), '', transmission, 'B')
    mel.connect_material_property(transmission, '', unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    # Soft cloth, and a light rim of its own colour round the silhouette, for the game's cartoon look.
    mel.connect_material_property(_constant(material, 0.62, -300, 150), '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(_constant(material, 0.3, -300, 220), '', unreal.MaterialProperty.MP_SPECULAR)
    mel.connect_material_property(_rim(material, sample, 0.3), '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(material)
    _save(material, 'M_KiteCanopyBase')
    return material


def make_canopy(recreate, base, name, texture_name):
    instance = recreate(name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    instance.set_editor_property('parent', base)
    mel.set_material_instance_texture_parameter_value(instance, 'Canopy', _load_texture(texture_name))
    _save(instance, name)
    return instance


def make_gear(recreate):
    material = recreate('M_KiteGear', unreal.Material, unreal.MaterialFactoryNew())
    sample = mel.create_material_expression(material, unreal.MaterialExpressionTextureSample, -500, 0)
    sample.set_editor_property('texture', _load_texture('T_KiteGearPalette'))
    mel.connect_material_property(sample, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR)
    # Dacron and rubber: a soft sheen and the same light rim as the canopy.
    mel.connect_material_property(_constant(material, 0.55, -300, 200), '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(_constant(material, 0.35, -300, 280), '', unreal.MaterialProperty.MP_SPECULAR)
    mel.connect_material_property(_rim(material, sample, 0.25), '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(material)
    _save(material, 'M_KiteGear')
    return material


# The line grey (linear), the same as UKiteLinesComponent's LineColour: darker than the sky, lighter than deep water.
LINE_COLOUR = unreal.LinearColor(0.20, 0.21, 0.23, 1.0)
# The least width of a flying line on screen (pixels) and a line's own radius (cm, UKiteLinesComponent::LineRadiusCm).
LINE_MIN_PIXELS = 1.5
LINE_RADIUS_CM = 0.1


def make_lines(recreate):
    """Base colour = lerp(Colour, vertex colour, VertexColour);
    world position offset = normal * max(MinPixels * tan(fov / 2) * distance / view width - Radius, 0)."""
    material = recreate('M_KiteLines', unreal.Material, unreal.MaterialFactoryNew())
    colour = mel.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -700, -300)
    colour.set_editor_property('parameter_name', 'Colour')
    colour.set_editor_property('default_value', LINE_COLOUR)
    vertex_colour = mel.create_material_expression(material, unreal.MaterialExpressionVertexColor, -700, -100)
    base = mel.create_material_expression(material, unreal.MaterialExpressionLinearInterpolate, -400, -200)
    mel.connect_material_expressions(colour, '', base, 'A')
    mel.connect_material_expressions(vertex_colour, '', base, 'B')
    mel.connect_material_expressions(_scalar_parameter(material, 'VertexColour', 1.0, -700, 60), '', base, 'Alpha')
    mel.connect_material_property(base, '', unreal.MaterialProperty.MP_BASE_COLOR)
    # Matt cord: no emissive and little specular, so a line is never brighter than what lights it.
    mel.connect_material_property(_constant(material, 0.85, -200, 0), '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(_constant(material, 0.2, -200, 80), '', unreal.MaterialProperty.MP_SPECULAR)

    world = mel.create_material_expression(material, unreal.MaterialExpressionWorldPosition, -1400, 300)
    camera = mel.create_material_expression(material, unreal.MaterialExpressionCameraPositionWS, -1400, 400)
    distance = mel.create_material_expression(material, unreal.MaterialExpressionDistance, -1200, 340)
    mel.connect_material_expressions(world, '', distance, 'A')
    mel.connect_material_expressions(camera, '', distance, 'B')

    def view_component(prop, y):
        view = mel.create_material_expression(material, unreal.MaterialExpressionViewProperty, -1400, y)
        view.set_editor_property('property', prop)
        mask = mel.create_material_expression(material, unreal.MaterialExpressionComponentMask, -1200, y)
        mask.set_editor_property('r', True)
        mask.set_editor_property('g', False)
        mask.set_editor_property('b', False)
        mask.set_editor_property('a', False)
        mel.connect_material_expressions(view, '', mask, '')
        return mask

    tan_half_fov = view_component(unreal.MaterialExposedViewProperty.MEVP_TAN_HALF_FIELD_OF_VIEW, 520)
    view_width = view_component(unreal.MaterialExposedViewProperty.MEVP_VIEW_SIZE, 640)
    per_pixel = mel.create_material_expression(material, unreal.MaterialExpressionDivide, -1000, 560)
    mel.connect_material_expressions(tan_half_fov, '', per_pixel, 'A')
    mel.connect_material_expressions(view_width, '', per_pixel, 'B')
    radius_at_distance = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -850, 420)
    mel.connect_material_expressions(distance, '', radius_at_distance, 'A')
    mel.connect_material_expressions(per_pixel, '', radius_at_distance, 'B')
    target = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -700, 420)
    mel.connect_material_expressions(radius_at_distance, '', target, 'A')
    mel.connect_material_expressions(_scalar_parameter(material, 'MinPixels', LINE_MIN_PIXELS, -900, 300), '', target, 'B')
    extra = mel.create_material_expression(material, unreal.MaterialExpressionSubtract, -550, 420)
    mel.connect_material_expressions(target, '', extra, 'A')
    mel.connect_material_expressions(_scalar_parameter(material, 'Radius', LINE_RADIUS_CM, -750, 560), '', extra, 'B')
    clamped = mel.create_material_expression(material, unreal.MaterialExpressionMax, -400, 420)
    mel.connect_material_expressions(extra, '', clamped, 'A')
    mel.connect_material_expressions(_constant(material, 0.0, -550, 560), '', clamped, 'B')
    normal = mel.create_material_expression(material, unreal.MaterialExpressionVertexNormalWS, -400, 600)
    offset = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -200, 480)
    mel.connect_material_expressions(normal, '', offset, 'A')
    mel.connect_material_expressions(clamped, '', offset, 'B')
    mel.connect_material_property(offset, '', unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    mel.recompile_material(material)
    _save(material, 'M_KiteLines')
    return material


def make_bridle(recreate, lines):
    instance = recreate('M_KiteBridle', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    instance.set_editor_property('parent', lines)
    mel.set_material_instance_scalar_parameter_value(instance, 'MinPixels', 0.9)
    mel.set_material_instance_scalar_parameter_value(instance, 'VertexColour', 0.0)
    mel.set_material_instance_vector_parameter_value(instance, 'Colour', LINE_COLOUR)
    mel.set_material_instance_scalar_parameter_value(instance, 'Radius', 0.4)
    _save(instance, 'M_KiteBridle')
    return instance


def create(recreate):
    """Builds the kite materials and returns {mesh slot name: material} for the slots kite_meshes.py writes."""
    base = make_canopy_base(recreate)
    lines = make_lines(recreate)
    materials = {
        'KiteCanopy': make_canopy(recreate, base, 'M_KiteCanopy', 'T_KiteCanopy'),
        'KiteCanopyBoost': make_canopy(recreate, base, 'M_KiteCanopyBoost', 'T_KiteCanopyBoost'),
        'KiteCanopyWave': make_canopy(recreate, base, 'M_KiteCanopyWave', 'T_KiteCanopyWave'),
        'KiteCanopyFreestyle': make_canopy(recreate, base, 'M_KiteCanopyFreestyle', 'T_KiteCanopyFreestyle'),
        'KiteGear': make_gear(recreate),
        'KiteBridle': make_bridle(recreate, lines),
    }
    # Replaced by M_KiteGear.
    for stale in ('M_KiteTube', 'M_ControlBar'):
        path = f'{MATERIAL_DIR}/{stale}'
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            unreal.EditorAssetLibrary.delete_asset(path)
            print(f'Removed {path}')
    return materials


# The meshes kite_meshes.py writes, whose slots are all named after the materials above.
MESHES = ['SM_Kite', 'SM_KiteBoost', 'SM_KiteWave', 'SM_KiteFreestyle', 'SM_ControlBar', 'SM_ChickenLoop']
