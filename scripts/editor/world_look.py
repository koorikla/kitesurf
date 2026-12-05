"""The world's art direction: the light, sky, clouds, fog, colour grade and ocean look of each spot.

Imported by the level scripts (make_open_water_level.py, make_flat_water_level.py,
make_storm_water_level.py, make_main_menu_level.py), which call spawn_environment() after
clearing the level and style_ocean() once the ocean exists. make_world_materials.py builds the
materials it uses (the ocean instances and the cloud material) from the same PRESETS.

Look: a stylised but natural cartoon. A saturated, harmonious tropical palette; a warm sun with
soft shadows and a sea-coloured fill from below; a clear, deep blue sky with puffy mesh clouds
(no volumetric clouds: they cost too much on the iPhone and look photographic); a mild grade.
Everything here also has to look right without Lumen (r.DynamicGlobalIlluminationMethod=0,
r.ReflectionMethod=2), which is how the iPhone renders: the sky light and the materials' own
rim and ambient lift carry the shadows, not bounce light.
"""
import math
import random

import unreal

MATERIAL_DIR = '/Game/Materials'


def _c(r, g, b, a=1.0):
    return unreal.LinearColor(r, g, b, a)


# One entry per spot. Sun angles: pitch below the horizon is negative (the light points down);
# yaw is the way the light travels. The ride starts heading across a wind that blows along +X.
PRESETS = {
    # Tropical midday: turquoise sea, deep blue sky, white cumulus.
    'open': dict(
        sun_pitch=-42.0, sun_yaw=-30.0, sun_intensity=10.0, sun_color=_c(1.0, 0.97, 0.92), sun_angle=2.0,
        sky_intensity=1.25, sky_lower_color=_c(0.05, 0.22, 0.24),
        rayleigh_scale=0.0331, mie_scale=0.0030, aerial_distance_scale=0.25, rayleigh_color=_c(0.13, 0.37, 1.0),
        fog_density=0.002, fog_falloff=0.3, fog_color=_c(0.40, 0.62, 1.0),
        clouds=dict(count=30, radius=(5000.0, 16000.0), height=(1100.0, 2200.0), scale=(18.0, 34.0),
                    top=_c(1.0, 1.0, 1.0), shadow=_c(0.42, 0.52, 0.80), sun_tint=_c(1.0, 0.93, 0.80),
                    brightness=1.05, seed=3),
        ocean=dict(scattering=_c(0.42, 1.0, 0.92, 0.5), absorption=_c(9.0, 150.0, 340.0, 8.0),
                   roughness=0.07, specular=0.20, near_normal=0.14, far_normal=0.12, foam_boost=1.2, foam_contrast=2.0),
        grade=dict(saturation=1.14, contrast=1.06, tint=_c(1.0, 0.99, 0.97), bloom=0.55, vignette=0.32,
                   exposure_bias=1.0),
    ),
    # A calm lagoon in the late afternoon: pale clear water, golden light, long soft shadows.
    'flat': dict(
        sun_pitch=-36.0, sun_yaw=-40.0, sun_intensity=9.5, sun_color=_c(1.0, 0.95, 0.88), sun_angle=2.5,
        sky_intensity=1.15, sky_lower_color=_c(0.08, 0.24, 0.24),
        rayleigh_scale=0.0331, mie_scale=0.0040, aerial_distance_scale=0.25, rayleigh_color=_c(0.16, 0.40, 1.0),
        fog_density=0.0025, fog_falloff=0.3, fog_color=_c(0.62, 0.66, 0.85),
        clouds=dict(count=20, radius=(5000.0, 16000.0), height=(1100.0, 2000.0), scale=(16.0, 30.0),
                    top=_c(1.0, 0.97, 0.93), shadow=_c(0.55, 0.52, 0.78), sun_tint=_c(1.0, 0.82, 0.62),
                    brightness=1.05, seed=8),
        ocean=dict(scattering=_c(0.50, 1.0, 1.0, 0.5), absorption=_c(12.0, 190.0, 400.0, 8.0),
                   roughness=0.06, specular=0.22, near_normal=0.08, far_normal=0.08, foam_boost=1.1, foam_contrast=2.0),
        grade=dict(saturation=1.15, contrast=1.05, tint=_c(1.02, 0.99, 0.95), bloom=0.65, vignette=0.35,
                   exposure_bias=1.0),
    ),
    # A cartoon storm: slate clouds, a low cold sun breaking through, deep teal swell. Still readable.
    # Exposure sits lower than the other spots: auto exposure would otherwise lift the dark sea
    # until the clouds burn out to white.
    'storm': dict(
        sun_pitch=-16.0, sun_yaw=-110.0, sun_intensity=7.0, sun_color=_c(0.92, 0.93, 1.0), sun_angle=3.0,
        sky_intensity=1.0, sky_lower_color=_c(0.04, 0.12, 0.14),
        rayleigh_scale=0.030, mie_scale=0.0060, aerial_distance_scale=0.12, rayleigh_color=_c(0.175, 0.41, 1.0),
        fog_density=0.03, fog_falloff=1.2, fog_color=_c(0.36, 0.44, 0.52),
        clouds=dict(count=52, radius=(3000.0, 12000.0), height=(700.0, 1400.0), scale=(26.0, 50.0),
                    top=_c(0.70, 0.74, 0.82), shadow=_c(0.24, 0.28, 0.38), sun_tint=_c(1.0, 0.92, 0.80),
                    brightness=0.34, seed=21),
        ocean=dict(scattering=_c(0.22, 0.55, 0.60, 0.5), absorption=_c(6.0, 70.0, 120.0, 8.0),
                   roughness=0.09, specular=0.22, near_normal=0.18, far_normal=0.14, foam_boost=2.0, foam_contrast=3.0),
        grade=dict(saturation=0.92, contrast=1.10, tint=_c(0.93, 0.98, 1.04), bloom=0.45, vignette=0.45,
                   exposure_bias=0.2),
    ),
}
# The main menu's scene (behind the menu video) wears the open-water look.
PRESETS['menu'] = PRESETS['open']


def sun_direction(preset):
    """Unit vector from the scene towards the sun, for materials that fake sun shading."""
    p = PRESETS[preset]
    pitch, yaw = math.radians(p['sun_pitch']), math.radians(p['sun_yaw'])
    travel = (math.cos(pitch) * math.cos(yaw), math.cos(pitch) * math.sin(yaw), math.sin(pitch))
    return (-travel[0], -travel[1], -travel[2])


def _spawn(cls, location, rotation=None, label=None):
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actors.spawn_actor_from_class(cls, location, rotation or unreal.Rotator(0.0, 0.0, 0.0))
    if not actor:
        raise RuntimeError(f'Could not spawn {cls}')
    if label:
        actor.set_actor_label(label)
    return actor


def spawn_environment(preset, with_clouds=True, with_post=True):
    """Spawns the sun, sky, sky light, fog, clouds and colour grade for a spot. Returns the actors by role."""
    p = PRESETS[preset]
    spawned = {}

    sun = _spawn(unreal.DirectionalLight, unreal.Vector(0, 0, 1000),
                 unreal.Rotator(roll=0.0, pitch=p['sun_pitch'], yaw=p['sun_yaw']), 'DirectionalLight_Sun')
    light = sun.get_component_by_class(unreal.DirectionalLightComponent)
    light.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
    light.set_editor_property('atmosphere_sun_light', True)
    light.set_editor_property('intensity', p['sun_intensity'])
    sun_color = p['sun_color']
    light.set_editor_property('light_color', unreal.Color(
        r=int(sun_color.r * 255), g=int(sun_color.g * 255), b=int(sun_color.b * 255), a=255))
    # A larger sun disc gives softer, friendlier shadow edges.
    light.set_editor_property('light_source_angle', p['sun_angle'])
    spawned['sun'] = sun

    sky = _spawn(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0), label='SkyAtmosphere')
    atmosphere = sky.get_component_by_class(unreal.SkyAtmosphereComponent)
    # The sun's colour tints the whole sky, so the sun stays near white and the sky's own colour
    # (Rayleigh, a touch bluer than the engine's) carries the saturated blue.
    atmosphere.set_editor_property('rayleigh_scattering', p['rayleigh_color'])
    atmosphere.set_editor_property('rayleigh_scattering_scale', p['rayleigh_scale'])
    atmosphere.set_editor_property('mie_scattering_scale', p['mie_scale'])
    # Far scenery (islands, clouds) keeps its colour instead of fading into the blue.
    atmosphere.set_editor_property('aerial_pespective_view_distance_scale', p['aerial_distance_scale'])
    spawned['sky'] = sky

    skylight = _spawn(unreal.SkyLight, unreal.Vector(0, 0, 500), label='SkyLight')
    sky_comp = skylight.get_component_by_class(unreal.SkyLightComponent)
    sky_comp.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
    sky_comp.set_editor_property('real_time_capture', True)
    sky_comp.set_editor_property('intensity', p['sky_intensity'])
    # Fill from below in the colour of the sea, as if the water bounced the light back up.
    sky_comp.set_editor_property('lower_hemisphere_is_black', True)
    sky_comp.set_editor_property('lower_hemisphere_color', p['sky_lower_color'])
    spawned['skylight'] = skylight

    fog = _spawn(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0), label='ExponentialHeightFog')
    fog_comp = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    fog_comp.set_editor_property('fog_density', p['fog_density'])
    fog_comp.set_editor_property('fog_height_falloff', p['fog_falloff'])
    fog_comp.set_editor_property('fog_inscattering_luminance', p['fog_color'])
    # Volumetric fog adds a dense near-field haze over open water and costs GPU time.
    fog_comp.set_editor_property('enable_volumetric_fog', False)
    spawned['fog'] = fog

    if with_clouds:
        spawned['clouds'] = spawn_clouds(preset)
    if with_post:
        spawned['post'] = spawn_post_process(preset)
    print(f'world_look: spawned the {preset} environment')
    return spawned


def spawn_clouds(preset):
    """A ring of puffy mesh clouds far round the spot: cheap, readable and the same on every platform.

    They sit 5 to 26 km out and a kilometre or two up, so a session's ride (a few km) barely moves
    them against the horizon. Placed with a fixed seed: the same level every run.
    """
    c = PRESETS[preset]['clouds']
    rng = random.Random(c['seed'])
    meshes = [unreal.EditorAssetLibrary.load_asset(f'/Game/Meshes/SM_Cloud{k}') for k in range(3)]
    if not all(meshes):
        raise RuntimeError('SM_Cloud0..2 are missing: run import_spot_assets.py first')
    material = unreal.EditorAssetLibrary.load_asset(f'{MATERIAL_DIR}/MI_Cloud_{_material_preset(preset)}')
    if not material:
        raise RuntimeError('The cloud material is missing: run make_world_materials.py first')
    clouds = []
    for k in range(c['count']):
        # Spread round the whole sky, a little denser downwind (+X) where the camera mostly looks.
        angle = (k + rng.uniform(-0.35, 0.35)) / c['count'] * 2.0 * math.pi
        radius = rng.uniform(*c['radius']) * 100.0
        x, y = math.cos(angle) * radius, math.sin(angle) * radius
        z = rng.uniform(*c['height']) * 100.0
        scale = rng.uniform(*c['scale'])
        actor = _spawn(unreal.StaticMeshActor, unreal.Vector(x, y, z),
                       unreal.Rotator(0.0, 0.0, math.degrees(angle) + 90.0 + rng.uniform(-30.0, 30.0)), f'Cloud{k:02d}')
        comp = actor.static_mesh_component
        comp.set_editor_property('mobility', unreal.ComponentMobility.STATIC)
        comp.set_static_mesh(meshes[k % len(meshes)])
        comp.set_material(0, material)
        comp.set_editor_property('cast_shadow', False)
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        actor.set_actor_scale3d(unreal.Vector(scale, scale * rng.uniform(0.8, 1.1), scale * rng.uniform(0.7, 1.0)))
        clouds.append(actor)
    return clouds


def spawn_post_process(preset):
    """An unbound post-process volume with a mild grade; cheap on mobile (a LUT, bloom and vignette)."""
    g = PRESETS[preset]['grade']
    ppv = _spawn(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), label='PostProcess_WorldLook')
    ppv.set_editor_property('unbound', True)
    s = ppv.settings

    def put(name, value):
        s.set_editor_property(f'override_{name}', True)
        s.set_editor_property(name, value)

    put('color_saturation', unreal.Vector4(g['saturation'], g['saturation'], g['saturation'], 1.0))
    put('color_contrast', unreal.Vector4(g['contrast'], g['contrast'], g['contrast'], 1.0))
    put('scene_color_tint', g['tint'])
    put('bloom_intensity', g['bloom'])
    put('vignette_intensity', g['vignette'])
    # UE5's default exposure compensation is 1.0, not 0: the bias is relative to that.
    put('auto_exposure_bias', g['exposure_bias'])
    ppv.settings = s
    return ppv


def _material_preset(preset):
    return 'open' if preset == 'menu' else preset


def ocean_material_paths(preset):
    name = _material_preset(preset).capitalize()
    return (f'{MATERIAL_DIR}/MI_Ocean_{name}', f'{MATERIAL_DIR}/MI_OceanLOD_{name}', f'{MATERIAL_DIR}/MI_OceanFar_{name}')


def style_ocean(ocean, water_zone, preset):
    """Puts the spot's stylised ocean materials on the ocean body and the zone's far mesh."""
    near_path, lod_path, far_path = ocean_material_paths(preset)
    near, lod, far = (unreal.EditorAssetLibrary.load_asset(p) for p in (near_path, lod_path, far_path))
    if not (near and lod and far):
        raise RuntimeError(f'Ocean materials for {preset} are missing: run make_world_materials.py first')
    body = ocean.get_water_body_component()
    body.set_editor_property('water_material', near)
    body.set_editor_property('water_static_mesh_material', lod)
    for mesh in water_zone.get_components_by_class(unreal.WaterMeshComponent):
        mesh.set_editor_property('far_distance_material', far)
    print(f'world_look: ocean wears {near_path}')
