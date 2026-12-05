#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/common.sh"

# Builds, cooks and signs KiteSurf for iOS, and with -device installs and launches it on a
# connected iPhone or iPad. Needs a Mac with Xcode and the engine's iOS target platform. Signing
# uses the team in Config/DefaultEngine.ini (XcodeProjectSettings, automatic signing).
#   scripts/package-ios.sh [Development|Shipping] [-device=<UDID>] [extra BuildCookRun args]
#   xcrun devicectl list devices    lists connected devices and their UDIDs
# The first launch of a build signed by a free personal team needs the developer trusted on the
# device: Settings > General > VPN & Device Management.
if [[ "$UE_HOST_PLATFORM" != Mac ]]; then
    echo "ERROR: iOS builds need a Mac with Xcode" >&2
    exit 1
fi

CONFIG="Development"
if [[ $# -gt 0 && "$1" != -* ]]; then
    CONFIG="$1"
    shift
fi

# UAT's own -deploy runs Epic's x86_64 libimobiledevice tools, which fail on Apple Silicon without
# Rosetta. Take -device here and install with Xcode's devicectl instead.
DEVICE=""
UAT_ARGS=()
for arg in "$@"; do
    case "$(lower "$arg")" in
        -device=*) DEVICE="${arg#*=}" ;;
        *) UAT_ARGS+=("$arg") ;;
    esac
done

BUILD_DIR="$PROJECT_ROOT/Build"
mkdir -p "$BUILD_DIR"

echo "=== Packaging KiteSurf for iOS $CONFIG ==="
"$UE_RUNUAT" BuildCookRun -project="$UPROJECT" -platform=IOS -clientconfig="$CONFIG" \
    -build -cook -stage -pak -package -archive -archivedirectory="$BUILD_DIR" \
    ${UAT_ARGS[@]+"${UAT_ARGS[@]}"}

APP="$BUILD_DIR/IOS/KiteSurf.app"
echo "Built: $APP"

if [[ -n "$DEVICE" ]]; then
    echo "=== Installing on $DEVICE ==="
    xcrun devicectl device install app --device "$DEVICE" "$APP"
    xcrun devicectl device process launch --device "$DEVICE" --terminate-existing com.koorikla.kitesurf
fi
