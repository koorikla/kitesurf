"""Keeps absolute local paths out of imported assets. A module, not a script: every importer calls it.

The repository is public, and an imported asset records where its source file was:
- the import data's source filename. Unreal stores it relative to the package when the file is
  inside the project (Saved/, art/), and otherwise relative to the engine's binaries directory,
  which climbs through the root into the user's home directory (../../../../../home/<user>/...);
- with Interchange (textures, in UE 5.9), a copy of the import's node graph whose factory node
  ids are "Factory_" plus the absolute source path;
- for a static mesh's LODs imported with import_lod, a filename relative to the binaries
  directory again (FStaticMeshSourceModel::SourceImportFilename, not reachable from Python).

So: import from inside the project, and call scrub(asset) or scrub_and_save(asset) after every import. scripts/check-no-local-paths.sh fails CI if a path gets in.
"""
import unreal


def scrub(asset):
    """Clears what the asset's import data records beyond a repository-relative source filename,
    and the same for a static mesh's LOD source files (UKiteSurfImportPaths::ScrubImportSourcePaths,
    in C++ because Python cannot write either). The asset is not saved here. Returns how many
    entries changed."""
    try:
        data = asset.get_editor_property('asset_import_data')
    except Exception:   # no import data on this class (a skeleton, a material)
        return 0
    if isinstance(data, unreal.InterchangeAssetImportData):
        # The stored node graph is only used to reimport with the same settings, which the importers
        # set themselves; its factory node ids embed the absolute source path.
        data.set_node_container(unreal.InterchangeBaseNodeContainer())
    return unreal.KiteSurfImportPaths.scrub_import_source_paths(asset)


def scrub_and_save(asset):
    """scrub(asset), then save it."""
    scrub(asset)
    unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False)
    return asset
