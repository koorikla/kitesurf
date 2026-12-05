#!/usr/bin/env bash
# Rebuilds an asset family from its Blender script and imports it into the game: one command, no
# manual step (docs/graphics-epic.md section 4, .agents/skills/kitesurf-blender-assets).
#
#   scripts/build-assets.sh <family> [--blender-only|--import-only]
#   scripts/build-assets.sh board
#
# Step 1, headless Blender: scripts/blender/<family>/build_<family>.py writes the .blend, the .fbx
# files and the baked textures into art/<family>/.
# Step 2, the Unreal import: scripts/editor/import_<family>.py imports them from art/<family>/ and
# builds the materials, with a renderer because materials need one to compile (it queues on the GPU lock).
# Commit the script, art/<family>/ and the changed Content/ assets together.
#
# BLENDER=/path/to/blender picks the Blender binary (default: blender on PATH, then
# /Applications/Blender.app on a Mac).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/common.sh"

FAMILY="${1:?usage: build-assets.sh <family> [--blender-only|--import-only]}"
STEP="${2:-all}"
BUILD_SCRIPT="$SCRIPT_DIR/blender/$FAMILY/build_$FAMILY.py"
IMPORT_SCRIPT="$SCRIPT_DIR/editor/import_$FAMILY.py"
ART_DIR="$PROJECT_ROOT/art/$FAMILY"

if [[ ! -f "$BUILD_SCRIPT" ]]; then
    echo "ERROR: no Blender script for '$FAMILY' ($BUILD_SCRIPT). Families:" >&2
    ls -1 "$SCRIPT_DIR/blender" | grep -v '\.py$' | grep -v __pycache__ | sed 's/^/    /' >&2
    exit 2
fi

if [[ "$STEP" != --import-only ]]; then
    BLENDER_BIN="${BLENDER:-}"
    if [[ -z "$BLENDER_BIN" ]]; then
        if command -v blender >/dev/null; then
            BLENDER_BIN="$(command -v blender)"
        elif [[ -x /Applications/Blender.app/Contents/MacOS/Blender ]]; then
            BLENDER_BIN=/Applications/Blender.app/Contents/MacOS/Blender
        else
            echo "ERROR: Blender not found; install it or set BLENDER=/path/to/blender" >&2
            exit 1
        fi
    fi
    echo "=== Blender: $BUILD_SCRIPT -> $ART_DIR ==="
    mkdir -p "$ART_DIR"
    # --factory-startup: no user preferences or add-ons, so every machine builds the same asset.
    "$BLENDER_BIN" -b --factory-startup --python-exit-code 1 -P "$BUILD_SCRIPT" -- --out "$ART_DIR"
fi

if [[ "$STEP" != --blender-only ]]; then
    if [[ ! -f "$IMPORT_SCRIPT" ]]; then
        echo "ERROR: no import script for '$FAMILY' ($IMPORT_SCRIPT)" >&2
        exit 2
    fi
    echo "=== Unreal import: $IMPORT_SCRIPT ==="
    LOG="$PROJECT_ROOT/Saved/Logs/build-assets-$FAMILY.log"
    mkdir -p "$(dirname "$LOG")"
    "$SCRIPT_DIR/run-python.sh" "$IMPORT_SCRIPT" -AllowCommandletRendering -vulkan -RenderOffScreen "$UE_NO_MCP_SERVER_ARG" > "$LOG" 2>&1 || true
    # The commandlet's exit code does not say whether the script worked: the log does.
    grep -E "LogPython: (Warning|Error)" "$LOG" | grep -v "LogInit" | sed -E 's/^\[[^]]*\]\[[^]]*\]//' || true
    if grep -qE "LogPython: Error|Traceback \(most recent call last\)" "$LOG"; then
        echo "ERROR: $IMPORT_SCRIPT failed; see $LOG" >&2
        exit 1
    fi
    # A material that fails to compile still saves, and the game then draws the grey default material.
    if grep -q "Failed to compile Material" "$LOG"; then
        grep -A2 "Failed to compile Material" "$LOG" | cut -c1-400 >&2
        echo "ERROR: a material made by $IMPORT_SCRIPT does not compile; see $LOG" >&2
        exit 1
    fi
    if ! grep -q "import finished ===" "$LOG"; then
        echo "ERROR: $IMPORT_SCRIPT did not reach its last line; see $LOG" >&2
        exit 1
    fi
fi
echo "=== $FAMILY done ==="
git -C "$PROJECT_ROOT" status --short -- art Content | head -n 40
