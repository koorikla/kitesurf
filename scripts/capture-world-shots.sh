#!/usr/bin/env bash
# Captures the world look of every spot and the main menu, for comparing art changes.
#
#   scripts/capture-world-shots.sh <label> [desktop|phone|lumen ...]
#
# Each map runs once per preset, offscreen, and saves PNGs named
# <label>_<map>_<preset>_<shot>.png into Saved/WorldShots/:
#   desktop  1600x900, Lumen off (r.DynamicGlobalIlluminationMethod=0, r.ReflectionMethod=2),
#            scalability 1: the look without Lumen, as on lower-end desktops
#   phone    1311x603 (an iPhone in landscape), the same Lumen-off settings and the HUD's touch layout
#   lumen    1600x900 with the project's defaults (Lumen on, scalability as configured)
# With no presets it runs desktop and phone. Sound is muted. Runs queue on the GPU lock.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/common.sh"

LABEL="${1:?usage: capture-world-shots.sh <label> [desktop|phone|lumen ...]}"
shift
PRESETS=("$@")
if [[ ${#PRESETS[@]} -eq 0 ]]; then
    PRESETS=(desktop phone)
fi
MAPS=(${KITESURF_SHOT_MAPS:-L_OpenWater L_FlatWater L_StormWater L_MainMenu})

export SDL_AUDIO_DRIVER=dummy SDL_AUDIODRIVER=dummy
OUT="$PROJECT_ROOT/Saved/WorldShots"
mkdir -p "$OUT"
SHOT_DIR="$PROJECT_ROOT/Saved/Screenshots/$UE_HOST_PLATFORM"
if [[ "$UE_HOST_PLATFORM" == Linux ]]; then
    SHOT_DIR="$PROJECT_ROOT/Saved/Screenshots/LinuxEditor"
fi

LUMEN_OFF="-dpcvars=r.DynamicGlobalIlluminationMethod=0,r.ReflectionMethod=2"

for preset in "${PRESETS[@]}"; do
    case "$preset" in
        desktop) RES=(-ResX=1600 -ResY=900); EXTRA=("$LUMEN_OFF"); PRE="scalability 1, " ;;
        phone)   RES=(-ResX=1311 -ResY=603); EXTRA=("$LUMEN_OFF"); PRE="scalability 1, kitesurf.HUD.TouchLayout 1, " ;;
        lumen)   RES=(-ResX=1600 -ResY=900); EXTRA=(); PRE="" ;;
        *) echo "Unknown preset $preset" >&2; exit 2 ;;
    esac
    for map_arg in "${MAPS[@]}"; do
        # A bare name is a map in /Game/Maps; a path (/Game/Dev/L_X) is used as it is.
        map="${map_arg##*/}"
        map_path="/Game/Maps/$map"
        [[ "$map_arg" == */* ]] && map_path="$map_arg"
        tag="${LABEL}_${map}_${preset}"
        if [[ "$map" == L_MainMenu ]]; then
            cmds="${PRE}kitesurf.After 240 kitesurf.Screenshot ${tag}_menu, kitesurf.SmokeFrames 300"
        else
            # Chase camera on the ride, then a wide shot that takes in the spot, then a low one.
            cmds="${PRE}kitesurf.After 300 kitesurf.Screenshot ${tag}_chase, kitesurf.After 330 kitesurf.Shot Wide, kitesurf.After 450 kitesurf.Screenshot ${tag}_wide, kitesurf.After 470 kitesurf.Shot Low, kitesurf.After 560 kitesurf.Screenshot ${tag}_low, kitesurf.SmokeFrames 620"
        fi
        echo "=== $tag ==="
        "$SCRIPT_DIR/run-editor.sh" "$map_path" -game -RenderOffScreen -windowed -ForceRes "${RES[@]}" \
            -log -unattended -ini:Engine:[Audio]:UnfocusedVolumeMultiplier=0.0 \
            ${EXTRA[@]+"${EXTRA[@]}"} -ExecCmds="$cmds" > "$OUT/${tag}.log" 2>&1 || echo "WARNING: $tag exited with $?"
        for f in "$SHOT_DIR/${tag}"_*.png; do
            [[ -e "$f" ]] && mv "$f" "$OUT/"
        done
    done
done
ls -1 "$OUT"/"${LABEL}"_*.png
