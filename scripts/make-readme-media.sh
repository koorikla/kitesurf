#!/usr/bin/env bash
# Cuts the README media from the last menu-video take (scripts/render-menu-video.sh):
#
#   docs/media/hero.webp         an animated WebP of the loop's best seconds, 960 px wide, 20 fps,
#                                looping; kept out of Git LFS so GitHub always renders it
#   docs/media/<moment>.jpg      stills of the best moments, 1600 px wide (JPEG, in Git LFS)
#
# The hero clip is cut from Content/Movies/MenuLoop.webm. The stills come from their own takes, filmed
# with the Photo camera (render-menu-video.sh's still_* clips, 20 frames of 4K around each trick's
# peak in Saved/MenuVideo/still_<moment>/); the frame used from each burst is chosen by eye and
# recorded in STILLS. CONTACT=1 also writes a contact sheet of every burst to
# Saved/MenuVideo/contact_<clip>.jpg for choosing again (never committed). Metadata is stripped from
# every file. Needs ffmpeg (with libwebp) and ImageMagick 7.
#
#   scripts/make-readme-media.sh            # after a full-size scripts/render-menu-video.sh, which runs it
#   scripts/make-readme-media.sh --stills   # only the stills (render-menu-video.sh --stills runs this)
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

# Each still: the file name, the take and the frame of its 20-frame burst, and why that frame.
STILLS=(
    "carve still_carve 8"         # the carve in the loop transition: the widest spray fan, rider three-quarter
    "big-air still_air 2"         # the top of the 16 m send from below and in front: rider centred and
                                  # facing the lens, the printed base (KITESURF, chevrons) square on
    "megaloop still_kiteloop 7"   # the kite nose-down in its dive, below and in front of the rider in
                                  # the frame, the last frame before the lines go slack
    "superman still_superman 4"   # the board fully out, the canopy's arc and the lines over the rider
    "heli-loop still_heli 8"      # the kite on its side mid-spin with the lines straight down to the rider
)

STILLS_ONLY=""
[[ "${1:-}" == --stills ]] && STILLS_ONLY=1

mkdir -p "$MEDIA_DIR"

if [[ -z "$STILLS_ONLY" ]]; then
echo "=== Hero clip: ${HERO_SECONDS}s from ${HERO_START}s ==="
ffmpeg -y -hide_banner -loglevel warning -ss "$HERO_START" -t "$HERO_SECONDS" -i "$LOOP" \
    -vf "fps=20,scale=960:-2:flags=lanczos" -map_metadata -1 \
    -c:v libwebp_anim -lossless 0 -quality 60 -compression_level 6 -loop 0 -an \
    "$MEDIA_DIR/hero.webp"
fi

echo "=== Stills ==="
for entry in "${STILLS[@]}"; do
    read -r name clip frame <<<"$entry"
    src="$TAKE_DIR/$clip/frame_$(printf %05d "$frame").png"
    if [[ ! -f "$src" ]]; then
        echo "ERROR: $src is missing; film the stills first (scripts/render-menu-video.sh --stills)" >&2
        exit 1
    fi
    # -strip drops every PNG and EXIF chunk, so nothing from this machine goes into the file.
    magick "$src" -resize 1600x -strip -sampling-factor 4:2:0 -quality 85 "$MEDIA_DIR/$name.jpg"
    if [[ -n "${CONTACT:-}" ]]; then
        montage "$TAKE_DIR/$clip"/frame_*.png -resize 480x -set label '%t' -tile 5x -geometry +4+4 -strip "$TAKE_DIR/contact_$clip.jpg"
    fi
done

ls -la "$MEDIA_DIR"
