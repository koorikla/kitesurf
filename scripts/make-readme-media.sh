#!/usr/bin/env bash
# Cuts the README media from the last menu-video take (scripts/render-menu-video.sh):
#
#   docs/media/hero.webp         an animated WebP of the loop's best seconds, 960 px wide, 20 fps,
#                                looping; kept out of Git LFS so GitHub always renders it
#   docs/media/<moment>.jpg      stills of the best moments, 1600 px wide (JPEG, in Git LFS)
#
# The hero clip is cut from Content/Movies/MenuLoop.webm, the stills from the take's 4K frames in
# Saved/MenuVideo/<clip>/. Metadata is stripped from every file. Needs ffmpeg (with libwebp) and
# ImageMagick 7.
#
#   scripts/make-readme-media.sh        # after a full-size scripts/render-menu-video.sh, which runs it
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
TAKE_DIR="$PROJECT_ROOT/Saved/MenuVideo"
LOOP="$PROJECT_ROOT/Content/Movies/MenuLoop.webm"
MEDIA_DIR="$PROJECT_ROOT/docs/media"

# Where in MenuLoop.webm the hero clip starts and how long it runs: the send and pop, then the
# megaloop (the loop starts with the cruise, less the 1 s the loop's dissolve takes off its start).
HERO_START="${HERO_START:-8.0}"
HERO_SECONDS="${HERO_SECONDS:-9.0}"

# Each still: the file name, then the clip and frame it is taken from.
STILLS=(
    "carve looptransition 70"
    "megaloop megaloop 45"
    "superman superman 60"
    "heli-loop heliloop 30"
)

mkdir -p "$MEDIA_DIR"

echo "=== Hero clip: ${HERO_SECONDS}s from ${HERO_START}s ==="
ffmpeg -y -hide_banner -loglevel warning -ss "$HERO_START" -t "$HERO_SECONDS" -i "$LOOP" \
    -vf "fps=20,scale=960:-2:flags=lanczos" -map_metadata -1 \
    -c:v libwebp_anim -lossless 0 -quality 60 -compression_level 6 -loop 0 -an \
    "$MEDIA_DIR/hero.webp"

echo "=== Stills ==="
for entry in "${STILLS[@]}"; do
    read -r name clip frame <<<"$entry"
    src="$TAKE_DIR/$clip/frame_$(printf %05d "$frame").png"
    if [[ ! -f "$src" ]]; then
        echo "ERROR: $src is missing; film the take first (scripts/render-menu-video.sh)" >&2
        exit 1
    fi
    # -strip drops every PNG and EXIF chunk, so nothing from this machine goes into the file.
    magick "$src" -resize 1600x -strip -sampling-factor 4:2:0 -quality 86 "$MEDIA_DIR/$name.jpg"
done

ls -la "$MEDIA_DIR"
