#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export PROJECT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
export UPROJECT="$PROJECT_ROOT/KiteSurf.uproject"

# The host the engine runs on: Linux (the CI runner) or Mac. The scripts keep to bash 3.2, the
# bash macOS ships: no ${var,,}, no mapfile, and empty arrays expanded as ${a[@]+"${a[@]}"}.
case "$(uname -s)" in
    Darwin) export UE_HOST_PLATFORM=Mac ;;
    *)      export UE_HOST_PLATFORM=Linux ;;
esac

# The engine version the project is on, from KiteSurf.uproject ("EngineAssociation": "5.8").
UE_VERSION="$(sed -n 's/.*"EngineAssociation"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' "$UPROJECT")"
if [[ "$UE_HOST_PLATFORM" == Mac ]]; then
    # The Epic launcher installs each version side by side as UE_<version>.
    DEFAULT_UE_ROOT="/Users/Shared/Epic Games/UE_${UE_VERSION}"
else
    # Linux installs sit side by side as /opt/unreal-engine-<version>; /opt/unreal-engine is the
    # older unversioned install (5.8.3 on the CI runner), used when no versioned one exists.
    DEFAULT_UE_ROOT="/opt/unreal-engine-${UE_VERSION}"
    [[ -n "$UE_VERSION" && -d "$DEFAULT_UE_ROOT" ]] || DEFAULT_UE_ROOT="/opt/unreal-engine"
fi

# Resolve UE_ROOT: $UE_ROOT -> .engine-path -> the default install for the host
if [[ -n "${UE_ROOT:-}" && -d "${UE_ROOT:-}" ]]; then
    :
elif [[ -f "$PROJECT_ROOT/.engine-path" ]]; then
    export UE_ROOT="$(sed -e 's/^[[:space:]]*//' -e 's/[[:space:]]*$//' "$PROJECT_ROOT/.engine-path")"
elif [[ -d "$DEFAULT_UE_ROOT" ]]; then
    export UE_ROOT="$DEFAULT_UE_ROOT"
else
    echo "ERROR: Unreal Engine installation not found. Set UE_ROOT or create .engine-path" >&2
    exit 1
fi

if [[ ! -d "$UE_ROOT" ]]; then
    echo "ERROR: Resolved UE_ROOT does not exist: $UE_ROOT" >&2
    exit 1
fi

# "5.9" from an engine's Engine/Build/Build.version, empty if it cannot be read.
engine_version() {
    sed -n -e 's/.*"MajorVersion"[^0-9]*\([0-9]*\).*/\1/p' -e 's/.*"MinorVersion"[^0-9]*\([0-9]*\).*/\1/p' \
        "$1/Engine/Build/Build.version" 2>/dev/null | paste -s -d . -
}

# A UE_ROOT or .engine-path set for another engine version (the CI runner's service exports
# UE_ROOT=/opt/unreal-engine, which is 5.8.3) gives way to the default install when that one is
# the project's version, so 5.8 and 5.9 branches each build with their own engine.
if [[ -n "$UE_VERSION" && "$UE_ROOT" != "$DEFAULT_UE_ROOT" && -d "$DEFAULT_UE_ROOT" ]]; then
    UE_ROOT_VERSION="$(engine_version "$UE_ROOT")"
    if [[ -n "$UE_ROOT_VERSION" && "$UE_ROOT_VERSION" != "$UE_VERSION" \
          && "$(engine_version "$DEFAULT_UE_ROOT")" == "$UE_VERSION" ]]; then
        echo "=== $UE_ROOT is Unreal Engine $UE_ROOT_VERSION and the project is on $UE_VERSION: using $DEFAULT_UE_ROOT ===" >&2
        export UE_ROOT="$DEFAULT_UE_ROOT"
    fi
fi

export UE_BUILD="$UE_ROOT/Engine/Build/BatchFiles/$UE_HOST_PLATFORM/Build.sh"
export UE_RUNUAT="$UE_ROOT/Engine/Build/BatchFiles/RunUAT.sh"
if [[ "$UE_HOST_PLATFORM" == Mac ]]; then
    export UE_EDITOR="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
    export UE_EDITOR_CMD="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor-Cmd"
    [[ -x "$UE_EDITOR_CMD" ]] || UE_EDITOR_CMD="$UE_EDITOR"
else
    export UE_EDITOR="$UE_ROOT/Engine/Binaries/Linux/UnrealEditor"
    export UE_EDITOR_CMD="$UE_ROOT/Engine/Binaries/Linux/UnrealEditor-Cmd"
fi

# One GPU (8 GB) is shared by every worktree, agent and the CI runner on this machine, and two
# Vulkan runs at once can run it out of memory. with_gpu_lock runs a command while holding a
# machine-wide flock, so GPU runs queue instead of crashing. The lock lives outside any worktree
# and is held by flock itself (-o), so a leftover child of the command cannot keep it.
#   KITESURF_GPU_LOCK=0          run without the lock
#   KITESURF_GPU_LOCK_FILE=path  use another lock file
# Not every GPU user takes the lock: a branch from before it, a direct engine call or a windowed
# editor. So once the lock is held, the command also waits until the GPU has free VRAM.
#   KITESURF_GPU_MIN_FREE_MB=4096   free VRAM to wait for; 0 skips the wait
#   KITESURF_GPU_WAIT_SECONDS=900   stop waiting after this long and start anyway
gpu_lock_file() {
    local dir="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
    [[ -d "$dir" ]] || dir=/tmp
    echo "${KITESURF_GPU_LOCK_FILE:-$dir/kitesurf-gpu.lock}"
}

gpu_free_mb() {
    nvidia-smi --query-gpu=memory.free --format=csv,noheader,nounits 2>/dev/null | head -n 1 | tr -d ' '
}

# Engine processes that use the GPU, for the log of whoever is waiting on them.
gpu_engine_processes() {
    pgrep -a '^UnrealEditor' | grep -vi -- '-nullrhi' | cut -c1-240 || true
}

wait_for_free_vram() {
    local need="${KITESURF_GPU_MIN_FREE_MB:-4096}" limit="${KITESURF_GPU_WAIT_SECONDS:-900}"
    local start=$SECONDS free waited=""
    [[ "$need" -gt 0 ]] && command -v nvidia-smi >/dev/null || return 0
    while free="$(gpu_free_mb)" && [[ "$free" =~ ^[0-9]+$ ]] && ((free < need)); do
        if [[ -z "$waited" ]]; then
            waited=1
            echo "=== Waiting for ${need} MB of free VRAM, ${free} MB free. Engine processes: ==="
            gpu_engine_processes | sed 's/^/    /'
            echo "    (KITESURF_GPU_MIN_FREE_MB=0 skips the wait)"
        fi
        if ((SECONDS - start >= limit)); then
            echo "=== Still ${free} MB free after ${limit}s; starting anyway ==="
            return 0
        fi
        sleep 5
    done
    [[ -n "$waited" ]] && echo "=== ${free} MB of VRAM free after $((SECONDS - start))s ==="
    return 0
}

# The machine's RAM is shared too (the CI runner, other agents' editors). With
# KITESURF_MIN_FREE_RAM_GB=<n> set, a command under with_gpu_lock first waits until n GB are
# available (free -g), checking every 20 s for up to KITESURF_RAM_WAIT_SECONDS (3600). It waits
# before taking the GPU lock, so it does not hold up the queue.
wait_for_free_ram() {
    local need="${KITESURF_MIN_FREE_RAM_GB:-0}" limit="${KITESURF_RAM_WAIT_SECONDS:-3600}"
    local start=$SECONDS free waited=""
    [[ "$need" -gt 0 ]] && command -v free >/dev/null || return 0
    while free="$(free -g | awk 'NR==2 {print $7}')" && [[ "$free" =~ ^[0-9]+$ ]] && ((free < need)); do
        if [[ -z "$waited" ]]; then
            waited=1
            echo "=== Waiting for ${need} GB of available RAM, ${free} GB now (KITESURF_MIN_FREE_RAM_GB=0 skips the wait) ==="
        fi
        if ((SECONDS - start >= limit)); then
            echo "=== Still ${free} GB available after ${limit}s; starting anyway ==="
            return 0
        fi
        sleep 20
    done
    [[ -n "$waited" ]] && echo "=== ${free} GB of RAM available after $((SECONDS - start))s ==="
    return 0
}
export -f gpu_free_mb gpu_engine_processes wait_for_free_vram wait_for_free_ram

# macOS has no flock and no shared NVIDIA GPU to queue for, so there the command runs directly.
with_gpu_lock() {
    if [[ "${KITESURF_GPU_LOCK:-1}" == 0 ]] || ! command -v flock >/dev/null; then
        wait_for_free_ram
        "$@"
        return
    fi
    local lock start=""
    lock="$(gpu_lock_file)"
    wait_for_free_ram   # before the lock is taken: a wait for RAM must not hold up the GPU queue
    if ! flock -n "$lock" true; then
        start=$(date +%s)
        echo "=== Waiting for the GPU lock $lock, held by: $(cat "$lock" 2>/dev/null || echo unknown) ==="
        echo "    (KITESURF_GPU_LOCK=0 skips the lock)"
    fi
    flock -o "$lock" bash -c '
        lock="$1" project="$2" start="$3"; shift 3
        [[ -n "$start" ]] && echo "=== Got the GPU lock after $(($(date +%s) - start))s ==="
        echo "pid $$ $(basename "$1") from $project since $(date "+%F %T")" > "$lock"
        wait_for_free_vram
        exec "$@"' with_gpu_lock "$lock" "$PROJECT_ROOT" "${start:-}" "$@"
}

lower() {
    printf '%s' "$1" | tr '[:upper:]' '[:lower:]'
}

# True if an engine argument is present; engine arguments ignore case.
has_arg() {
    local want arg
    want="$(lower "$1")"
    shift
    for arg in "$@"; do
        [[ "$(lower "$arg")" == "$want" ]] && return 0
    done
    return 1
}

# UE 5.9's editor starts its MCP server (port 8000) in every run, tests and -game runs included,
# so two runs on one machine clash over the port. Scripted runs pass this to keep it off.
UE_NO_MCP_SERVER_ARG='-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False'
