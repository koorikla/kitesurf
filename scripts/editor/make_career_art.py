"""Draws and imports the career's placeholder portraits and postcard pictures (docs/story.md CR5).

    scripts/run-python.sh scripts/editor/make_career_art.py

draw_career_art.py (system python3 with Pillow) draws them into Saved/CareerArt; they are imported as
/Game/Textures/Career/T_Portrait_<Character> (256 x 256, round, transparent outside the ring) and
T_Postcard_<Stop> (1024 x 576). CareerCards.cpp names the same ids, and KiteSurf.Career.Cards* checks
that every character and postcard has its texture.
"""
import glob
import os
import subprocess
import sys

import unreal

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, SCRIPT_DIR)
import import_paths  # noqa: E402

DEST = '/Game/Textures/Career'

print('=== Drawing and importing career art ===')

art_dir = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'CareerArt')
# The editor's own interpreter has no Pillow, and its environment would mislead the system one.
env = {k: v for k, v in os.environ.items() if not k.startswith('PYTHON')}
subprocess.run(['/usr/bin/env', 'python3', os.path.join(SCRIPT_DIR, 'draw_career_art.py'), art_dir], check=True, env=env)

files = sorted(glob.glob(os.path.join(art_dir, 'T_*.png')))
if not files:
    raise RuntimeError(f'No career art was drawn into {art_dir}')

tasks = []
for path in files:
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', path)
    task.set_editor_property('destination_path', DEST)
    task.set_editor_property('destination_name', os.path.splitext(os.path.basename(path))[0])
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('automated', True)
    task.set_editor_property('save', True)
    tasks.append(task)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

for path in files:
    name = os.path.splitext(os.path.basename(path))[0]
    texture = unreal.EditorAssetLibrary.load_asset(f'{DEST}/{name}')
    if not texture:
        raise RuntimeError(f'Import did not produce {DEST}/{name}')
    # Drawn by the UI near their own size: sRGB, not block-compressed, no mips, never streamed.
    texture.set_editor_property('srgb', True)
    texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property('never_stream', True)
    import_paths.scrub_and_save(texture)
    print(f'Imported {name}: {texture.blueprint_get_size_x()} x {texture.blueprint_get_size_y()}')
print(f'=== Finished career art: {len(files)} textures ===')
