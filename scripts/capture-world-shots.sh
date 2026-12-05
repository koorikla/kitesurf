#!/usr/bin/env bash
# Captures the look of every spot and the main menu, and what it costs, for comparing art changes.
#
#   scripts/capture-world-shots.sh <label> [desktop|phone|lumen ...]           the basic set
#   scripts/capture-world-shots.sh --audit <label> [desktop|phone|lumen ...]   the audit set and the perf CSV
#   scripts/capture-world-shots.sh --perf <label>                              the perf CSV only
#   scripts/capture-world-shots.sh --compare <a> <b>                           side-by-side sheets of two sets
#
# Each run is offscreen and saves PNGs named <label>_<map>_<preset>_<shot>.png into Saved/WorldShots/:
#   desktop  1600x900, Lumen off (r.DynamicGlobalIlluminationMethod=0, r.ReflectionMethod=2),
#            scalability 1: the look without Lumen, as on lower-end desktops
#   phone    1311x603 (an iPhone in landscape), the same Lumen-off settings and the HUD's touch layout
#   lumen    1600x900 with the project's defaults (Lumen on, scalability as configured)
# With no presets it runs desktop and phone. Sound is muted. Runs queue on the GPU lock.
#
# The basic set is chase, wide and low for each spot, and the menu's attract screen.
#
# --audit is the set docs/graphics-epic.md's acceptance checks name. Per spot it adds a second, scripted
# ride (wind 30 kn, 45 in the storm, the recommended kite held at 50 degrees): close, kiteview, side,
# orbit, ride, a send with jump1, jump2, jump3side, jump4, land1, land2, then the gear screen over the
# pause menu (pausegear). The menu run adds menu_buttons and gear. Every audit run uses
# -benchmark -fps=30, a fixed time step, so the same commands film the same ride each time.
#
# --audit and --perf also measure each spot on the phone preset during that scripted ride:
# Saved/WorldShots/<label>_perf.csv has a row per spot (frame, game, draw, RHI and GPU time in ms, draw
# calls, triangles; kitesurf.PerfCapture, docs/graphics-budget.md) and <label>_<map>_perf_frames.csv a
# row per frame. KITESURF_STRESS=<n> adds n extra riders with kites (kitesurf.Stress) to the perf runs.
# The numbers are this machine's desktop renderer at the phone's resolution: they show relative cost,
# not an iPhone's frame time. scripts/ios-perf-capture.sh measures a device.
#
# --compare <a> <b> pairs the images of two sets by map, preset and shot and writes
# Saved/WorldShots/compare_<a>_vs_<b>/<map>_<preset>_<shot>.png (a on the left) and a contact sheet
# per map and preset. A set is a label in Saved/WorldShots, or a path with the label as its last part
# (/home/me/shots/audit-1bc6ab7/audit) for a set kept elsewhere.
#
# KITESURF_SHOT_MAPS="L_OpenWater /Game/Dev/L_X" limits or changes the maps.
# KITESURF_EXTRA_CMDS="kitesurf.WaterFx 0" runs extra console commands at the start of every run (here: the
# water effects off, to measure their cost against a run with them on).
# KITESURF_ONSCREEN=1 opens each run in a window on this machine's display, to watch it being filmed
# (same size and commands; the run does not queue on the GPU lock, so start one at a time).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/common.sh"

USAGE="usage: capture-world-shots.sh [--audit|--perf] <label> [desktop|phone|lumen ...] | --compare <a> <b>"
MODE=basic
case "${1:-}" in
    --audit) MODE=audit; shift ;;
    --perf) MODE=perf; shift ;;
    --compare) MODE=compare; shift ;;
esac

OUT="$PROJECT_ROOT/Saved/WorldShots"
mkdir -p "$OUT"

# --- compare ----------------------------------------------------------------------------------
if [[ "$MODE" == compare ]]; then
    A="${1:?$USAGE}"
    B="${2:?$USAGE}"
    command -v magick >/dev/null || { echo "ERROR: --compare needs ImageMagick (magick)" >&2; exit 1; }
    # A set is "<dir>/<label>" or a bare label in Saved/WorldShots.
    set_prefix() { if [[ "$1" == */* ]]; then echo "$1"; else echo "$OUT/$1"; fi; }
    PA="$(set_prefix "$A")"
    PB="$(set_prefix "$B")"
    LA="$(basename "$PA")"
    LB="$(basename "$PB")"
    DEST="$OUT/compare_${LA}_vs_${LB}"
    mkdir -p "$DEST"
    pairs=0
    missing=0
    for fa in "$PA"_*.png; do
        [[ -e "$fa" ]] || continue
        rest="${fa#"$PA"_}"
        fb="${PB}_${rest}"
        if [[ ! -e "$fb" ]]; then
            echo "  no ${LB}_${rest} to compare with"
            missing=$((missing + 1))
            continue
        fi
        # A label strip above each image, the two side by side; b is scaled to a's height if they differ.
        height="$(magick identify -format '%h' "$fa")"
        magick \
            \( "$fa" -background '#1b1f24' -fill white -gravity northwest -pointsize 26 -splice 0x40 -annotate +12+6 "$LA  ${rest%.png}" \) \
            \( "$fb" -resize "x${height}" -background '#1b1f24' -fill white -gravity northwest -pointsize 26 -splice 0x40 -annotate +12+6 "$LB  ${rest%.png}" \) \
            -background '#1b1f24' +append "$DEST/$rest"
        pairs=$((pairs + 1))
    done
    if [[ "$pairs" -eq 0 ]]; then
        echo "ERROR: no image of ${PA}_*.png has a partner in ${PB}_*.png" >&2
        exit 1
    fi
    # One contact sheet per map and preset: the pairs stacked, at half size.
    for group in $(cd "$DEST" && ls -1 | grep -v '^sheet_' | sed -E 's/^(.*_(desktop|phone|lumen))_.*$/\1/' | sort -u); do
        magick "$DEST/${group}"_*.png -resize 50% -background '#1b1f24' -append "$DEST/sheet_${group}.png"
    done
    echo "$pairs pairs ($missing without a partner) in $DEST"
    ls -1 "$DEST"/sheet_*.png
    exit 0
fi

# --- capture ----------------------------------------------------------------------------------
LABEL="${1:?$USAGE}"
shift
PRESETS=("$@")
if [[ ${#PRESETS[@]} -eq 0 ]]; then
    PRESETS=(desktop phone)
fi
MAPS=(${KITESURF_SHOT_MAPS:-L_OpenWater L_FlatWater L_StormWater L_MainMenu})

export SDL_AUDIO_DRIVER=dummy SDL_AUDIODRIVER=dummy
SHOT_DIR="$PROJECT_ROOT/Saved/Screenshots/$UE_HOST_PLATFORM"
if [[ "$UE_HOST_PLATFORM" == Linux ]]; then
    SHOT_DIR="$PROJECT_ROOT/Saved/Screenshots/LinuxEditor"
fi
PERF_DIR="$PROJECT_ROOT/Saved/Perf"

LUMEN_OFF="-dpcvars=r.DynamicGlobalIlluminationMethod=0,r.ReflectionMethod=2"

# preset_settings <preset>: sets RES, EXTRA and PRE for a preset.
preset_settings() {
    case "$1" in
        desktop) RES=(-ResX=1600 -ResY=900); EXTRA=("$LUMEN_OFF"); PRE="scalability 1, " ;;
        phone)   RES=(-ResX=1311 -ResY=603); EXTRA=("$LUMEN_OFF"); PRE="scalability 1, kitesurf.HUD.TouchLayout 1, " ;;
        lumen)   RES=(-ResX=1600 -ResY=900); EXTRA=(); PRE="" ;;
        *) echo "Unknown preset $1" >&2; exit 2 ;;
    esac
    [[ -n "${KITESURF_EXTRA_CMDS:-}" ]] && PRE+="${KITESURF_EXTRA_CMDS}, "
    return 0
}

# run_game <tag> <map path> <console commands> [engine args...]: one offscreen run, its PNGs moved to OUT.
run_game() {
    local tag="$1" map_path="$2" cmds="$3"
    shift 3
    echo "=== $tag ==="
    local offscreen=(-RenderOffScreen)
    [[ "${KITESURF_ONSCREEN:-0}" == 1 ]] && offscreen=()
    "$SCRIPT_DIR/run-editor.sh" "$map_path" -game ${offscreen[@]+"${offscreen[@]}"} -windowed -ForceRes "${RES[@]}" \
        -log -unattended -ini:Engine:[Audio]:UnfocusedVolumeMultiplier=0.0 \
        ${EXTRA[@]+"${EXTRA[@]}"} "$@" -ExecCmds="$cmds" > "$OUT/${tag}.log" 2>&1 || echo "WARNING: $tag exited with $?"
    # The scripted ride logs as <tag>_ride but names its shots <tag>_<shot>, like the basic run.
    local f shots="${tag%_ride}"
    for f in "$SHOT_DIR/${shots}"_*.png; do
        [[ -e "$f" ]] && mv "$f" "$OUT/"
    done
    return 0
}

# The audit's scripted ride: a steady reach with the kite held low, the same for the shots and the
# perf capture. Frames are 1/30 s (-benchmark -fps=30).
ride_cmds() {
    local map="$1" wind=30
    [[ "$map" == L_StormWater ]] && wind=45
    echo "kitesurf.After 10 kitesurf.Wind $wind, kitesurf.After 11 kitesurf.Kite 0, kitesurf.After 20 kitesurf.HoldKite 50"
}

BENCH=(-benchmark -fps=30)

for preset in "${PRESETS[@]}"; do
    [[ "$MODE" == perf ]] && break
    preset_settings "$preset"
    FIXED=()
    [[ "$MODE" == audit ]] && FIXED=("${BENCH[@]}")
    for map_arg in "${MAPS[@]}"; do
        # A bare name is a map in /Game/Maps; a path (/Game/Dev/L_X) is used as it is.
        map="${map_arg##*/}"
        map_path="/Game/Maps/$map"
        [[ "$map_arg" == */* ]] && map_path="$map_arg"
        tag="${LABEL}_${map}_${preset}"
        shot() { echo "kitesurf.After $1 kitesurf.Screenshot ${tag}_$2"; }
        if [[ "$map" == L_MainMenu ]]; then
            cmds="${PRE}$(shot 240 menu)"
            if [[ "$MODE" == audit ]]; then
                # Enter brings up the buttons; GEAR opens the gear screen with its preview.
                cmds+=", kitesurf.After 260 kitesurf.MenuKey Enter, $(shot 330 menu_buttons)"
                cmds+=", kitesurf.After 350 kitesurf.OpenGear, $(shot 500 gear), kitesurf.SmokeFrames 560"
            else
                cmds+=", kitesurf.SmokeFrames 300"
            fi
            run_game "$tag" "$map_path" "$cmds" ${FIXED[@]+"${FIXED[@]}"}
            continue
        fi
        # Chase camera on the ride, then a wide shot that takes in the spot, then a low one.
        cmds="${PRE}$(shot 300 chase), kitesurf.After 330 kitesurf.Shot Wide, $(shot 450 wide), kitesurf.After 470 kitesurf.Shot Low, $(shot 560 low), kitesurf.SmokeFrames 620"
        run_game "$tag" "$map_path" "$cmds" ${FIXED[@]+"${FIXED[@]}"}
        [[ "$MODE" == audit ]] || continue

        # The scripted ride: cameras round the rider, a send (load, pop, sheet in), the landing, the gear screen.
        cmds="${PRE}$(ride_cmds "$map")"
        cmds+=", kitesurf.After 150 kitesurf.Shot Close, $(shot 200 close)"
        cmds+=", kitesurf.After 210 kitesurf.Shot KiteView, $(shot 250 kiteview)"
        cmds+=", kitesurf.After 260 kitesurf.Shot Side, $(shot 300 side)"
        cmds+=", kitesurf.After 310 kitesurf.Shot Orbit, $(shot 350 orbit)"
        cmds+=", kitesurf.After 360 kitesurf.Shot Chase, $(shot 395 ride)"
        cmds+=", kitesurf.After 400 kitesurf.HoldKite off, kitesurf.After 400 kitesurf.Input -1 0 0 -1 0, kitesurf.After 400 kitesurf.Load 1"
        cmds+=", kitesurf.After 424 kitesurf.Input 0 1 0 -1 0, kitesurf.After 425 kitesurf.Load 0, kitesurf.After 430 kitesurf.Input 0 1 0 0 0, kitesurf.After 445 kitesurf.Input 0 0 0 0 0"
        cmds+=", $(shot 440 jump1), $(shot 470 jump2), kitesurf.After 475 kitesurf.Shot Side, $(shot 500 jump3side)"
        cmds+=", kitesurf.After 505 kitesurf.Shot Chase, $(shot 540 jump4), $(shot 600 land1), $(shot 640 land2)"
        for frame in 200 300 400 440 470 500 540 600 640; do
            cmds+=", kitesurf.After $frame kitesurf.State"
        done
        cmds+=", kitesurf.After 650 kitesurf.TogglePause, kitesurf.After 670 kitesurf.OpenGear, $(shot 790 pausegear), kitesurf.SmokeFrames 850"
        run_game "${tag}_ride" "$map_path" "$cmds" "${BENCH[@]}"
    done
done

# --- performance, on the phone preset ---------------------------------------------------------
if [[ "$MODE" == audit || "$MODE" == perf ]]; then
    preset_settings phone
    STRESS="${KITESURF_STRESS:-0}"
    perf_csv="$OUT/${LABEL}_perf.csv"
    rm -f "$perf_csv"
    for map_arg in "${MAPS[@]}"; do
        map="${map_arg##*/}"
        [[ "$map" == L_MainMenu ]] && continue
        map_path="/Game/Maps/$map"
        [[ "$map_arg" == */* ]] && map_path="$map_arg"
        tag="${LABEL}_${map}_phone_perf"
        rm -f "$PERF_DIR/${tag}.csv" "$PERF_DIR/${tag}_frames.csv"
        cmds="${PRE}$(ride_cmds "$map")"
        [[ "$STRESS" -gt 0 ]] && cmds+=", kitesurf.After 120 kitesurf.Stress $STRESS"
        # 300 frames (10 s of the ride) from frame 300, when the shaders are compiled and the rider is planing.
        cmds+=", kitesurf.After 240 kitesurf.PerfCapture ${tag} 300 60, kitesurf.SmokeFrames 640"
        run_game "$tag" "$map_path" "$cmds" "${BENCH[@]}"
        if [[ -f "$PERF_DIR/${tag}.csv" ]]; then
            [[ -f "$perf_csv" ]] || head -n 1 "$PERF_DIR/${tag}.csv" > "$perf_csv"
            tail -n +2 "$PERF_DIR/${tag}.csv" >> "$perf_csv"
            cp "$PERF_DIR/${tag}_frames.csv" "$OUT/${LABEL}_${map}_perf_frames.csv"
        else
            echo "WARNING: $tag wrote no perf capture; see $OUT/${tag}.log"
        fi
    done
    if [[ -f "$perf_csv" ]]; then
        echo "=== $perf_csv ==="
        column -s, -t "$perf_csv" 2>/dev/null || cat "$perf_csv"
    fi
fi

ls -1 "$OUT"/"${LABEL}"_*.png 2>/dev/null || true
