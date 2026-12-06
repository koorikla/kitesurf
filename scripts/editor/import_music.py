"""Imports the game's music: recorded tracks under free licences, listed in art/music/tracks.json.

    scripts/fetch-music.sh                                  # the files are there and are the licensed ones
    scripts/run-python.sh scripts/editor/import_music.py

For each track: ffmpeg decodes the committed source file (art/music/<file>), applies the track's
edits (its "filter": a trim, fades, a level trim so the tracks sit at about the same loudness) and
writes a 44.1 kHz 16-bit stereo WAV to Saved/GeneratedAudio/Music, which is imported as
/Game/Audio/<asset>. The menu track loops; the ride tracks play once and the playlist
(UMusicPlaylistComponent) cross-fades to the next.

Size: the .uasset holds the uncompressed source, but the cooked game holds the platform's
compressed format at COMPRESSION_QUALITY (1..100), streamed. At 40 the tracks come to roughly
1 MB a minute; KiteSurf.Audio.MusicPlaylistSelection keeps the quality at or under 50 and the
total under 20 minutes.

The synthesised loops this replaced (MU_RideBase, MU_RideAir, from make_music_wavs.py) are deleted.
"""
import hashlib
import json
import os
import shutil
import subprocess

import unreal

COMPRESSION_QUALITY = 40
DESTINATION = '/Game/Audio'
RETIRED = ['MU_RideBase', 'MU_RideAir']

project_dir = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
music_dir = os.path.join(project_dir, 'art', 'music')
output_dir = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'GeneratedAudio', 'Music')
os.makedirs(output_dir, exist_ok=True)

ffmpeg = shutil.which('ffmpeg')
if not ffmpeg:
    raise RuntimeError('ffmpeg is needed to prepare the music (pacman -S ffmpeg, brew install ffmpeg)')

with open(os.path.join(music_dir, 'tracks.json')) as handle:
    tracks = json.load(handle)

print('=== Importing music ===')
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
editor_assets = unreal.EditorAssetLibrary

total_seconds = 0.0
for track in tracks:
    source = os.path.join(music_dir, track['file'])
    with open(source, 'rb') as handle:
        digest = hashlib.sha256(handle.read()).hexdigest()
    if digest != track['sha256']:
        raise RuntimeError(f'{source} is not the licensed file (sha256 {digest}); run scripts/fetch-music.sh')

    wav_path = os.path.join(output_dir, track['asset'] + '.wav')
    command = [ffmpeg, '-hide_banner', '-loglevel', 'error', '-nostdin', '-y', '-i', source, '-vn', '-map_metadata', '-1']
    if track.get('filter'):
        command += ['-af', track['filter']]
    command += ['-ar', '44100', '-ac', '2', '-c:a', 'pcm_s16le', '-bitexact', wav_path]
    subprocess.run(command, check=True)

    task = unreal.AssetImportTask()
    task.set_editor_property('filename', wav_path)
    task.set_editor_property('destination_path', DESTINATION)
    task.set_editor_property('destination_name', track['asset'])
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('automated', True)
    task.set_editor_property('save', True)
    asset_tools.import_asset_tasks([task])

    wave = editor_assets.load_asset(f'{DESTINATION}/{track["asset"]}')
    if not wave:
        raise RuntimeError(f'Import of {wav_path} did not produce {DESTINATION}/{track["asset"]}')
    wave.set_editor_property('looping', bool(track.get('loop')))
    # Music volume at zero must not end the track: it has to be there when the volume comes back.
    wave.set_editor_property('virtualization_mode', unreal.VirtualizationMode.PLAY_WHEN_SILENT)
    wave.set_editor_property('compression_quality', COMPRESSION_QUALITY)
    editor_assets.save_loaded_asset(wave, only_if_is_dirty=False)
    seconds = wave.get_editor_property('duration')
    total_seconds += seconds
    print(f'Imported {track["asset"]}: "{track["title"]}" by {track["artist"]}, {seconds:.1f} s, looping {bool(track.get("loop"))}')

for stale in RETIRED:
    path = f'{DESTINATION}/{stale}'
    if editor_assets.does_asset_exist(path):
        editor_assets.delete_asset(path)
    # In a commandlet delete_asset can leave the package file behind: nothing refers to it any more.
    stale_file = os.path.join(project_dir, 'Content', 'Audio', stale + '.uasset')
    if os.path.exists(stale_file):
        os.remove(stale_file)
    print(f'Deleted {path}')

print(f'=== Finished music: {len(tracks)} tracks, {total_seconds / 60.0:.1f} minutes ===')
