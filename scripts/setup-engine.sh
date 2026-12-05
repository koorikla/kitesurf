#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
# The engine version the project is on, from KiteSurf.uproject ("EngineAssociation": "5.9").
UE_VERSION="$(sed -n 's/.*"EngineAssociation"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' "$PROJECT_ROOT/KiteSurf.uproject")"

if [[ $# -lt 1 ]]; then
    echo "Usage: $0 <path-to-engine-zip> [dest-dir=/opt/unreal-engine-$UE_VERSION]" >&2
    exit 1
fi

ZIP_PATH="$(realpath "$1")"
# scripts/common.sh finds /opt/unreal-engine-<version> on Linux without an .engine-path.
DEST_DIR="${2:-/opt/unreal-engine-$UE_VERSION}"

if [[ ! -f "$ZIP_PATH" ]]; then
    echo "ERROR: Engine zip file not found: $ZIP_PATH" >&2
    exit 1
fi

echo "=== Installing Unreal Engine $UE_VERSION runtime dependencies via pacman ==="
sudo pacman -S --needed --noconfirm     vulkan-icd-loader     vulkan-tools     lib32-vulkan-icd-loader     sdl3     libxcursor     libxrandr     libxi     libxinerama     libxss     alsa-lib     dotnet-sdk     xdg-user-dirs

echo "=== Extracting engine archive to $DEST_DIR ==="
sudo mkdir -p "$DEST_DIR"
# Extract next to the destination so the files are moved, not copied: an engine is ~75 GB.
TMP_EXTRACT="$(sudo mktemp -d -p "$(dirname "$DEST_DIR")" .tmp_extract_XXXXXX)"
trap 'sudo rm -rf "$TMP_EXTRACT"' EXIT

sudo unzip -q "$ZIP_PATH" -d "$TMP_EXTRACT"

# Check if there is a single top-level directory and flatten if so
TOP_LEVEL_COUNT="$(sudo find "$TMP_EXTRACT" -mindepth 1 -maxdepth 1 | wc -l)"
if [[ "$TOP_LEVEL_COUNT" -eq 1 && -d "$(sudo find "$TMP_EXTRACT" -mindepth 1 -maxdepth 1)" ]]; then
    SINGLE_DIR="$(sudo find "$TMP_EXTRACT" -mindepth 1 -maxdepth 1)"
    echo "Flattening top-level directory: $SINGLE_DIR"
else
    SINGLE_DIR="$TMP_EXTRACT"
fi
sudo find "$SINGLE_DIR" -mindepth 1 -maxdepth 1 -exec mv -t "$DEST_DIR/" {} +

echo "=== Adjusting permissions on Engine directory ==="
sudo chmod -R a+rwX "$DEST_DIR/Engine"

# A non-default destination goes in .engine-path; the default needs none, and a stale
# .engine-path would pin the engine past the next version bump.
if [[ "$DEST_DIR" != "/opt/unreal-engine-$UE_VERSION" ]]; then
    echo "$DEST_DIR" > "$PROJECT_ROOT/.engine-path"
    echo "Saved engine path to $PROJECT_ROOT/.engine-path"
fi

echo "=== GPU Summary ==="
vulkaninfo --summary 2>/dev/null | grep -E "GPU[0-9]|deviceName|driverVersion" || true
