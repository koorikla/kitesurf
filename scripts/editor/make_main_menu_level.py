#!/usr/bin/env python3
"""
make_main_menu_level.py
Creates Content/Maps/L_MainMenu.umap configured with AKiteSurfMainMenuGameMode
and an atmospheric backdrop for the menu UI.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import world_look  # noqa: E402

def create_main_menu_level():
    subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    package_path = "/Game/Maps"
    map_name = "L_MainMenu"

    map_path = f"{package_path}/{map_name}"

    editor_actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    # Create or load existing world
    if unreal.EditorAssetLibrary.does_asset_exist(map_path):
        print(f"Level exists, loading {map_path}...")
        subsystem.load_level(map_path)
        for actor in editor_actor_subsystem.get_all_level_actors():
            if actor.get_class().get_name() not in ['WorldSettings']:
                editor_actor_subsystem.destroy_actor(actor)
    else:
        world = subsystem.new_level(map_path)
        if not world:
            print(f"ERROR: Failed to create level at {map_path}")
            return False

    # Sun, sky, fog, clouds and grade: the open-water look (scripts/editor/world_look.py), seen
    # behind the menu when its video is not playing.
    world_look.spawn_environment('menu')

    # Post Process
    ppv = editor_actor_subsystem.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    if ppv:
        ppv.set_editor_property("unbound", True)
        pp_settings = ppv.settings
        pp_settings.set_editor_property("dynamic_global_illumination_method", unreal.DynamicGlobalIlluminationMethod.LUMEN)
        pp_settings.set_editor_property("reflection_method", unreal.ReflectionMethod.LUMEN)

    # Set WorldSettings DefaultGameMode override to KiteSurfMainMenuGameMode
    ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    world = ues.get_editor_world()
    world_settings = world.get_world_settings()
    gm_class = unreal.load_class(None, "/Script/KiteSurf.KiteSurfMainMenuGameMode")
    if gm_class:
        world_settings.set_editor_property("default_game_mode", gm_class)
        print("Configured WorldSettings DefaultGameMode -> KiteSurfMainMenuGameMode")
    else:
        print("WARNING: Could not load /Script/KiteSurf.KiteSurfMainMenuGameMode")

    saved = subsystem.save_current_level()
    unreal.EditorAssetLibrary.save_loaded_asset(unreal.EditorAssetLibrary.load_asset(f"{package_path}/{map_name}"), only_if_is_dirty=False)
    print(f"Level saved: {saved}")
    return saved

if __name__ == "__main__":
    success = create_main_menu_level()
    if not success:
        sys.exit(1)
    print("SUCCESS: L_MainMenu created")
    sys.exit(0)
