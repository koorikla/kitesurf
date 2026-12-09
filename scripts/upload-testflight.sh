#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/common.sh"

# Builds KiteSurf for iOS, signs it for the App Store and uploads it to TestFlight.
#   scripts/upload-testflight.sh [Shipping|Development] [-noupload] [-nodistribute]
#                                [-group=<beta group>] [-notes="What to Test"] [extra BuildCookRun args]
#
# Needs an App Store Connect API key with the Admin role (it creates the distribution certificate
# and profile on first use). The key never goes in the repository; the script reads it from
#   ~/.appstoreconnect/kitesurf.env          ASC_ISSUER_ID=..., ASC_KEY_ID=..., ASC_TEAM_ID=...
#   ~/.appstoreconnect/private_keys/AuthKey_<ASC_KEY_ID>.p8
# or from the same variables in the environment (ASC_KEY_PATH overrides the key file).
#
# Every upload needs a build number higher than the last one for the same version; the script
# uses the UTC time (YYYYMMDD.HHMM) unless BUILD_NUMBER is set. -noupload signs and exports the
# .ipa into Build/IOS/ without sending it.
#
# After the upload, scripts/testflight-distribute.py waits for Apple to process the build (about 5 to
# 15 minutes), writes its What to Test notes, adds it to the beta group (Friends, the public link)
# and submits it for Beta App Review. The first build of a version gets the full review (hours to a
# day); later builds of the same version are usually approved within minutes, so keep the version
# and let the build number rise. Without -notes the notes list the commits since the last
# distributed build (remembered in ~/.appstoreconnect/kitesurf-last-commit). -nodistribute stops
# after the upload. The distribute step needs uv (https://docs.astral.sh/uv/).
if [[ "$UE_HOST_PLATFORM" != Mac ]]; then
    echo "ERROR: iOS builds need a Mac with Xcode" >&2
    exit 1
fi

CONFIG="Shipping"
if [[ $# -gt 0 && "$1" != -* ]]; then
    CONFIG="$1"
    shift
fi

UPLOAD=1
DISTRIBUTE=1
GROUP="${TESTFLIGHT_GROUP:-Friends}"
NOTES=""
UAT_ARGS=()
for arg in "$@"; do
    case "$(lower "$arg")" in
        -noupload) UPLOAD=0; DISTRIBUTE=0 ;;
        -nodistribute) DISTRIBUTE=0 ;;
        -group=*) GROUP="${arg#*=}" ;;
        -notes=*) NOTES="${arg#*=}" ;;
        *) UAT_ARGS+=("$arg") ;;
    esac
done
if [[ "$DISTRIBUTE" == 1 ]] && ! command -v uv >/dev/null; then
    echo "ERROR: the TestFlight distribute step needs uv; install it or pass -nodistribute" >&2
    exit 1
fi

ASC_ENV="$HOME/.appstoreconnect/kitesurf.env"
if [[ -f "$ASC_ENV" ]]; then
    # shellcheck disable=SC1090
    source "$ASC_ENV"
fi
: "${ASC_ISSUER_ID:?set ASC_ISSUER_ID or write it to $ASC_ENV}"
: "${ASC_KEY_ID:?set ASC_KEY_ID or write it to $ASC_ENV}"
ASC_KEY_PATH="${ASC_KEY_PATH:-$HOME/.appstoreconnect/private_keys/AuthKey_${ASC_KEY_ID}.p8}"
if [[ ! -f "$ASC_KEY_PATH" ]]; then
    echo "ERROR: API key file not found: $ASC_KEY_PATH" >&2
    exit 1
fi
TEAM_ID="${ASC_TEAM_ID:-$(sed -n 's/^CodeSigningTeam=//p' "$PROJECT_ROOT/Config/DefaultEngine.ini" | head -1)}"
AUTH_ARGS=(-authenticationKeyIssuerID "$ASC_ISSUER_ID" -authenticationKeyID "$ASC_KEY_ID"
           -authenticationKeyPath "$ASC_KEY_PATH")

BUILD_NUMBER="${BUILD_NUMBER:-$(date -u +%Y%m%d.%H%M)}"
OUT_DIR="$PROJECT_ROOT/Build/IOS"
ARCHIVE="$OUT_DIR/KiteSurf-$BUILD_NUMBER.xcarchive"
EXPORT_DIR="$OUT_DIR/KiteSurf-$BUILD_NUMBER-export"
mkdir -p "$OUT_DIR"

# -distribution makes UAT run `xcodebuild archive`; an -archivedirectory ending in .xcarchive
# (without -archive) writes the archive there. The key lets xcodebuild fetch signing assets, and
# CURRENT_PROJECT_VERSION is the build number that ends up as CFBundleVersion.
echo "=== Building KiteSurf $CONFIG for the App Store, build $BUILD_NUMBER ==="
"$UE_RUNUAT" BuildCookRun -project="$UPROJECT" -platform=IOS -clientconfig="$CONFIG" \
    -build -cook -stage -pak -package -distribution -archivedirectory="$ARCHIVE" \
    -xcodebuildoptions="CURRENT_PROJECT_VERSION=$BUILD_NUMBER ${AUTH_ARGS[*]}" \
    ${UAT_ARGS[@]+"${UAT_ARGS[@]}"}

if [[ ! -d "$ARCHIVE" ]]; then
    echo "ERROR: no archive at $ARCHIVE" >&2
    exit 1
fi

# The export re-signs the app, so the build number can still be corrected in the archive.
APP_PLIST="$(find "$ARCHIVE/Products/Applications" -maxdepth 2 -name Info.plist | head -1)"
if [[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$APP_PLIST")" != "$BUILD_NUMBER" ]]; then
    /usr/libexec/PlistBuddy -c "Set :CFBundleVersion $BUILD_NUMBER" "$APP_PLIST"
    /usr/libexec/PlistBuddy -c "Set :ApplicationProperties:CFBundleVersion $BUILD_NUMBER" \
        "$ARCHIVE/Info.plist" 2>/dev/null || true
fi
echo "Archive: $ARCHIVE (version $(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$APP_PLIST"), build $BUILD_NUMBER)"

DESTINATION=upload
[[ "$UPLOAD" == 1 ]] || DESTINATION=export
OPTIONS="$OUT_DIR/ExportOptions-$BUILD_NUMBER.plist"
cat > "$OPTIONS" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>method</key><string>app-store-connect</string>
    <key>destination</key><string>$DESTINATION</string>
    <key>teamID</key><string>$TEAM_ID</string>
    <key>signingStyle</key><string>automatic</string>
    <key>manageAppVersionAndBuildNumber</key><false/>
    <key>uploadSymbols</key><true/>
</dict>
</plist>
EOF

if [[ "$UPLOAD" == 1 ]]; then
    echo "=== Signing for the App Store and uploading to TestFlight ==="
else
    echo "=== Signing for the App Store (no upload) ==="
fi
xcodebuild -exportArchive -archivePath "$ARCHIVE" -exportOptionsPlist "$OPTIONS" \
    -exportPath "$EXPORT_DIR" -allowProvisioningUpdates "${AUTH_ARGS[@]}"
rm -f "$OPTIONS"

if [[ "$UPLOAD" != 1 ]]; then
    echo "Exported: $EXPORT_DIR"
    exit 0
fi
echo "Uploaded build $BUILD_NUMBER."
if [[ "$DISTRIBUTE" != 1 ]]; then
    echo "Not distributed (-nodistribute): it appears in App Store Connect > TestFlight after processing."
    exit 0
fi

# What to Test: the commits since the last distributed build, without their type(scope): prefix
# and PR number, newest first.
LAST_COMMIT_FILE="$HOME/.appstoreconnect/kitesurf-last-commit"
HEAD_COMMIT="$(git -C "$PROJECT_ROOT" rev-parse HEAD)"
if [[ -z "$NOTES" ]]; then
    RANGE="HEAD~8..HEAD"
    if [[ -f "$LAST_COMMIT_FILE" ]] && git -C "$PROJECT_ROOT" merge-base --is-ancestor "$(cat "$LAST_COMMIT_FILE")" HEAD 2>/dev/null; then
        RANGE="$(cat "$LAST_COMMIT_FILE")..HEAD"
    fi
    CHANGES="$(git -C "$PROJECT_ROOT" log --first-parent --format=%s "$RANGE" | head -12 \
        | sed -E -e 's/^[a-z]+(\([^)]*\))?!?: //' -e 's/ \(#[0-9]+\)$//' -e 's/^/- /')"
    NOTES="New in build $BUILD_NUMBER:
${CHANGES:-- Fixes and tuning}

Send feedback with a screenshot from TestFlight."
fi
uv run --quiet "$SCRIPT_DIR/testflight-distribute.py" "$BUILD_NUMBER" --group "$GROUP" --notes "$NOTES"
echo "$HEAD_COMMIT" > "$LAST_COMMIT_FILE"
