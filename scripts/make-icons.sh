#!/usr/bin/env bash
set -euo pipefail

# Renders every icon and logo bitmap from the SVG sources in art/. Run it after changing an SVG
# and commit the SVG and the regenerated files together.
#   scripts/make-icons.sh
# Needs rsvg-convert and ImageMagick:
#   macOS:  brew install librsvg imagemagick
#   Linux:  apt install librsvg2-bin imagemagick
# The .icns is written with macOS's iconutil; on Linux that one file is left as it is.
#
# What it writes, and who reads it:
#   Build/IOS/Resources/Assets.xcassets   iOS and iPadOS app icon (light, dark, tinted); Xcode's
#                                         actool compiles it into the .app's Assets.car
#   Build/Mac/Resources/Assets.xcassets   macOS app icon, same route
#   Build/Mac/Application.icns            macOS icon that UAT stages into Contents/Resources
#   Content/Splash/Icon.bmp, EdIcon.bmp   Linux window and taskbar icon (game, editor), loaded by
#                                         the engine's SDL window code
#   art/icon/png/, art/icon/concepts/     previews; KiteSurf.png in the Linux package
#   art/logo/kitesurf-logo.png            icon and wordmark, used by the README

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ICON="$ROOT/art/icon/kitesurf-icon.svg"
DARK_CSS="$ROOT/art/icon/dark.css"

command -v rsvg-convert >/dev/null || { echo "ERROR: rsvg-convert not found (librsvg)" >&2; exit 1; }
if command -v magick >/dev/null; then
    IM=(magick)
elif command -v convert >/dev/null; then
    IM=(convert)
else
    echo "ERROR: ImageMagick not found (magick or convert)" >&2
    exit 1
fi

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# svg <source.svg> <pixels> <out.png> [extra rsvg-convert arguments]
svg() {
    local src="$1" size="$2" out="$3"
    shift 3
    rsvg-convert -w "$size" -h "$size" "$@" "$src" -o "$out"
}

# Opaque RGB PNG without metadata, so the output is the same on every run. App Store icons must
# not have an alpha channel.
opaque() {
    "${IM[@]}" "$1" -background '#1A63C8' -alpha remove -alpha off -strip "PNG24:$2"
}

echo "=== Previews ==="
PNG="$ROOT/art/icon/png"
mkdir -p "$PNG"
for size in 1024 512 256 60; do
    svg "$ICON" "$size" "$TMP/icon-$size.png"
    opaque "$TMP/icon-$size.png" "$PNG/kitesurf-icon-$size.png"
done
svg "$ICON" 1024 "$TMP/dark.png" --stylesheet "$DARK_CSS"
opaque "$TMP/dark.png" "$PNG/kitesurf-icon-dark-1024.png"
# Tinted: iOS colours a greyscale image itself, so it wants bright art on a near-black ground.
"${IM[@]}" "$TMP/dark.png" -background black -alpha remove -alpha off -colorspace Gray \
    -level '6%,80%' -strip "PNG24:$PNG/kitesurf-icon-tinted-1024.png"

for concept in "$ROOT"/art/icon/concepts/*.svg; do
    name="$(basename "$concept" .svg)"
    for size in 1024 60; do
        svg "$concept" "$size" "$TMP/$name-$size.png"
        opaque "$TMP/$name-$size.png" "$ROOT/art/icon/concepts/$name-$size.png"
    done
done

echo "=== iOS and iPadOS ==="
IOS="$ROOT/Build/IOS/Resources/Assets.xcassets/AppIcon.appiconset"
mkdir -p "$IOS"
cp "$PNG/kitesurf-icon-1024.png" "$IOS/Icon1024.png"
cp "$PNG/kitesurf-icon-dark-1024.png" "$IOS/Icon1024-dark.png"
cp "$PNG/kitesurf-icon-tinted-1024.png" "$IOS/Icon1024-tinted.png"

echo "=== macOS ==="
# macOS icons carry their own shape: a rounded square of 824 px in a 1024 px canvas, with a soft
# shadow, as in Apple's template.
"${IM[@]}" -size 1024x1024 xc:none -fill white -draw 'roundrectangle 100,100 923,923 185,185' "$TMP/mask.png"
"${IM[@]}" "$TMP/icon-1024.png" -resize 824x824 -background none -gravity center -extent 1024x1024 \
    "$TMP/mask.png" -compose DstIn -composite "$TMP/mac-body.png"
"${IM[@]}" "$TMP/mac-body.png" \( +clone -background black -shadow 35x14+0+12 \) +swap \
    -background none -layers merge +repage -gravity center -extent 1024x1024 -strip "$TMP/mac-1024.png"

MAC="$ROOT/Build/Mac/Resources/Assets.xcassets"
mkdir -p "$MAC/AppIcon.appiconset" "$MAC/UProject.iconset" "$TMP/Application.iconset"
for spec in 16:16x16 32:16x16@2x 32:32x32 64:32x32@2x 128:128x128 256:128x128@2x 256:256x256 \
            512:256x256@2x 512:512x512 1024:512x512@2x; do
    pixels="${spec%%:*}"
    name="icon_${spec#*:}.png"
    "${IM[@]}" "$TMP/mac-1024.png" -resize "${pixels}x${pixels}" -strip "$MAC/AppIcon.appiconset/$name"
    cp "$MAC/AppIcon.appiconset/$name" "$MAC/UProject.iconset/$name"
    cp "$MAC/AppIcon.appiconset/$name" "$TMP/Application.iconset/$name"
done
if command -v iconutil >/dev/null; then
    iconutil -c icns "$TMP/Application.iconset" -o "$ROOT/Build/Mac/Application.icns"
else
    echo "iconutil not found: Build/Mac/Application.icns not regenerated (run this on a Mac)"
fi

echo "=== Linux ==="
# SDL_LoadBMP reads 32-bit BMPs with alpha; the engine's own default icons are 64 px.
mkdir -p "$ROOT/Content/Splash"
"${IM[@]}" "$TMP/mac-1024.png" -resize 256x256 -strip -define bmp:format=bmp4 "$ROOT/Content/Splash/Icon.bmp"
cp "$ROOT/Content/Splash/Icon.bmp" "$ROOT/Content/Splash/EdIcon.bmp"
"${IM[@]}" "$TMP/mac-1024.png" -resize 256x256 -strip "$PNG/kitesurf-icon-desktop-256.png"

echo "=== Logo ==="
LOGO="$ROOT/art/logo"
rsvg-convert -h 330 "$LOGO/kitesurf-wordmark.svg" -o "$TMP/wordmark.png"
"${IM[@]}" "$TMP/mac-1024.png" -resize 330x330 "$TMP/wordmark.png" -background none +append \
    -strip "$LOGO/kitesurf-logo.png"

echo "Done. Icon previews: $PNG"
