"""Rewrites the import data of every asset under /Game so none records an absolute local path
(see import_paths.py), and saves the assets it changed. Pixels and mesh data are not touched.

    scripts/run-python.sh scripts/editor/scrub_import_paths.py

Run it after an importer that does not call import_paths.scrub yet; scripts/check-no-local-paths.sh
then confirms the result.
"""
import os
import re
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import import_paths  # noqa: E402

LOCAL = re.compile(r'/home/[a-z]|/Users/(?!Shared)[A-Za-z]')
CONTENT_DIR = os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()))
log = unreal.log_warning

changed = 0
for path in unreal.EditorAssetLibrary.list_assets('/Game', recursive=True, include_folder=False):
    package = path.split('.')[0]
    filename = os.path.join(CONTENT_DIR, package[len('/Game/'):])
    found = None
    for ext in ('.uasset', '.umap'):
        try:
            with open(filename + ext, 'rb') as handle:
                found = LOCAL.search(handle.read().decode('latin-1'))
            break
        except FileNotFoundError:
            continue
    if not found:
        continue
    asset = unreal.EditorAssetLibrary.load_asset(package)
    entries = import_paths.scrub(asset) if asset else 0
    if entries:
        unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False)
        changed += 1
        log(f'Scrubbed {package}: {entries} entries')
    else:
        log(f'Nothing to scrub in {package}: find the path by hand and fix its importer')
log(f'=== scrub_import_paths finished: {changed} assets ===')
