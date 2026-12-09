#!/usr/bin/env bash
# Fails if a committed file records a developer's home directory: /home/<name> or /Users/<name>
# (/Users/Shared, the Epic launcher's default, is generic). The repository is public, and importers
# and exporters like to store where a source file was (Unreal's import data, Interchange node ids,
# LOD source files, FBX texture and document paths); scripts/editor/import_paths.py and
# scripts/blender/kitesurf_blender.py keep them out, and this checks that they did.
#
#   scripts/check-no-local-paths.sh            # binary and text files under Content/ and art/,
#                                              # and the tracked text files (docs/qa excepted)
# Run in CI before the build. Needs the LFS files checked out, not their pointers.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR/.."

PATTERN='/home/[a-z]|/Users/[A-Za-z]'
ALLOWED='/Users/Shared'
status=0

# Binary assets: -a reads them as text; a match counts unless every hit is /Users/Shared.
binary_hits=$(grep -rlaE "$PATTERN" Content art 2>/dev/null || true)
for file in $binary_hits; do
    if grep -aoE "($PATTERN)[A-Za-z]*" "$file" | grep -vq "^$ALLOWED"; then
        # Only the file's name: CI logs are public too.
        echo "local path in $file"
        status=1
    fi
done

# Tracked text files. docs/qa holds dated QA notes and stays as written.
text_hits=$(git grep -nIE "/home/[a-z]+|/Users/[A-Za-z]+" -- . ':!docs/qa' ':!scripts/check-no-local-paths.sh' | grep -v "$ALLOWED" || true)
if [[ -n "$text_hits" ]]; then
    echo "local path in text files:"
    echo "$text_hits" | sed 's/^/    /'
    status=1
fi

if [[ $status -ne 0 ]]; then
    echo "ERROR: committed files record local paths (see scripts/editor/import_paths.py)" >&2
    exit 1
fi
echo "No local paths in Content/, art/ or the tracked text files"
