#!/usr/bin/env bash
# Downloads the game's music from where it was found and checks every file against its recorded
# sha256. The tracks, their sources and their licences are listed in art/music/tracks.json
# (and, for people, art/music/LICENSES.md).
#
#   scripts/fetch-music.sh            fetch whatever is missing, verify everything
#   scripts/fetch-music.sh --verify   verify only; downloads nothing
#
# The files are committed (Git LFS), so a normal checkout already has them and this only verifies.
# Import them with: scripts/run-python.sh scripts/editor/import_music.py
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MUSIC_DIR="$ROOT/art/music"
VERIFY_ONLY=0
[[ "${1:-}" == "--verify" ]] && VERIFY_ONLY=1

failed=0
while IFS=$'\t' read -r file url sha; do
    path="$MUSIC_DIR/$file"
    if [[ ! -s "$path" ]]; then
        if (( VERIFY_ONLY )); then
            echo "MISSING  $file"
            failed=1
            continue
        fi
        echo "fetching $file"
        curl --fail --location --silent --show-error --user-agent "fetch-music/1.0" --output "$path.part" "$url"
        mv "$path.part" "$path"
    fi
    actual="$(sha256sum "$path" | cut -d' ' -f1)"
    if [[ "$actual" == "$sha" ]]; then
        echo "ok       $file"
    else
        echo "MISMATCH $file: expected $sha, got $actual"
        failed=1
    fi
done < <(python3 -I -c '
import json, sys
for track in json.load(open(sys.argv[1])):
    print(track["file"], track["url"], track["sha256"], sep="\t")
' "$MUSIC_DIR/tracks.json")

if (( failed )); then
    echo "Some music files are missing or are not the files that were licensed. See art/music/LICENSES.md." >&2
    exit 1
fi
