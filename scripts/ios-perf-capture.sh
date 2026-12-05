#!/usr/bin/env bash
# Measures the game on a connected iPhone or iPad: launches each spot with a performance capture on
# its command line, waits, and copies the CSVs off the device. Run on the Mac, after a Development
# build is installed:
#
#   scripts/package-ios.sh Development -device=<udid>
#   scripts/ios-perf-capture.sh <udid> [label] [stress copies ...]
#
#   scripts/ios-perf-capture.sh 00008140-000A1B2C3D4E5F6A device         one pass, no extra load
#   scripts/ios-perf-capture.sh 00008140-000A1B2C3D4E5F6A device 0 20 50 100   find where the frame time breaks
#
# For each spot and each stress level the app starts on that map with
#   -KiteSurfPerf=<label>_<map>_s<copies> -KiteSurfStress=<copies> -KiteSurfPerfExit
# (Source/KiteSurf/Private/Capture/KiteSurfPerf.cpp): 300 frames into the ride it records 600 frames of
# frame, game, draw, RHI and GPU time, draw calls and triangles, and writes
# Saved/Perf/<name>.csv and <name>_frames.csv inside the app's container. The rider gets no input, so the
# ride is the hands-off start; the stress copies ride round the player.
#
# The CSVs land in Saved/DevicePerf/<label>/ in this checkout, with <label>_perf.csv as the table of all
# runs. docs/graphics-budget.md says how to read them.
#
# Not run by the agent that wrote it (it had no Mac or device): if a step fails, the commands below are
# the whole of it and can be run by hand.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/common.sh"

DEVICE="${1:?usage: ios-perf-capture.sh <udid> [label] [stress copies ...]   (xcrun devicectl list devices)}"
# A label already used on this device still has its files there, and they would be copied as this run's:
# the default label carries the time, and a label of your own should be new.
LABEL="${2:-device_$(date +%m%d_%H%M)}"
shift $(( $# < 2 ? $# : 2 ))
STRESS=("$@")
[[ ${#STRESS[@]} -eq 0 ]] && STRESS=(0)

BUNDLE="${KITESURF_BUNDLE_ID:-com.koorikla.kitesurf}"
MAPS=(${KITESURF_SHOT_MAPS:-L_OpenWater L_FlatWater L_StormWater})
# Seconds to wait for one run: the level load, 300 + 30 + 600 frames at as little as 20 fps, and a margin.
WAIT="${KITESURF_PERF_WAIT_SECONDS:-90}"
DEST="$PROJECT_ROOT/Saved/DevicePerf/$LABEL"
mkdir -p "$DEST"

# Unreal on iOS writes Saved under the app container's Library; older engines used Documents.
copy_from_device() {
    local name="$1" source
    for source in "Library/KiteSurf/Saved/Perf" "Documents/KiteSurf/Saved/Perf"; do
        if xcrun devicectl device copy from --device "$DEVICE" --domain-type appDataContainer \
            --domain-identifier "$BUNDLE" --source "$source/$name" --destination "$DEST/$name" >/dev/null 2>&1; then
            return 0
        fi
    done
    return 1
}

table="$DEST/${LABEL}_perf.csv"
rm -f "$table"
for copies in "${STRESS[@]}"; do
    for map in "${MAPS[@]}"; do
        name="${LABEL}_${map}_s${copies}"
        echo "=== $name ==="
        xcrun devicectl device process launch --device "$DEVICE" --terminate-existing "$BUNDLE" \
            "/Game/Maps/$map" "-KiteSurfPerf=$name" "-KiteSurfStress=$copies" -KiteSurfPerfExit
        waited=0
        until copy_from_device "$name.csv"; do
            if (( waited >= WAIT )); then
                echo "WARNING: no $name.csv on the device after ${WAIT}s (is it a Development build, and did the ride start?)"
                break
            fi
            sleep 5
            waited=$((waited + 5))
        done
        copy_from_device "${name}_frames.csv" || true
        if [[ -f "$DEST/$name.csv" ]]; then
            [[ -f "$table" ]] || head -n 1 "$DEST/$name.csv" > "$table"
            tail -n +2 "$DEST/$name.csv" >> "$table"
        fi
    done
done
if [[ -f "$table" ]]; then
    echo "=== $table ==="
    column -s, -t "$table" 2>/dev/null || cat "$table"
else
    echo "ERROR: nothing was copied from the device" >&2
    exit 1
fi
