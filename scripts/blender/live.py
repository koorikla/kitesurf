#!/usr/bin/env python3
"""Client for a shared, visible Blender: the GUI Blender with the MCP-for-Blender add-on listening on
127.0.0.1:9876. Agents take turns on it, one at a time, so the owner can watch look-dev on the monitor.

    scripts/blender/live.py ping
    scripts/blender/live.py run scripts/blender/board/build_board.py -- --out /tmp/board-live
    scripts/blender/live.py frame [object name]      material preview, overlays off, view on the object
    scripts/blender/live.py shot /tmp/board.png [max size]
    scripts/blender/live.py code snippet.py          run Blender Python as it is, print what it printed
    scripts/blender/live.py session -- <command...>  hold the turn for a whole command (a shell script
                                                     that calls live.py several times)

Turn-taking: every call takes an exclusive flock on /tmp/kitesurf-blender-live.lock (LOCK_PATH) and
waits up to KITESURF_BLENDER_LIVE_TIMEOUT seconds (600) for it, then gives up with "Blender busy" and
who holds it. `session` holds it across a whole command; in Python use `with live_session():`.

Rules of a turn (.agents/skills/kitesurf-blender-assets):
- Start by clearing the scene or loading your own .blend: `run` of an asset script clears it
  (kitesurf_blender.clean_scene). Never edit the scene another agent left.
- The live session never holds work that is not in a committed script. The reproducible build is the
  headless one: scripts/build-assets.sh <family>.

KITESURF_BLENDER_HOST / KITESURF_BLENDER_PORT point at another Blender (default 127.0.0.1:9876; on the
Mac it is the Mac's own Blender on the same port).
"""
import contextlib
import fcntl
import json
import os
import socket
import subprocess
import sys
import time

HOST = os.environ.get('KITESURF_BLENDER_HOST', '127.0.0.1')
PORT = int(os.environ.get('KITESURF_BLENDER_PORT', '9876'))
LOCK_PATH = os.environ.get('KITESURF_BLENDER_LIVE_LOCK', '/tmp/kitesurf-blender-live.lock')
LOCK_TIMEOUT = float(os.environ.get('KITESURF_BLENDER_LIVE_TIMEOUT', '600'))
# Set for the children of `session` and inside live_session(), so nested calls do not wait on their own lock.
HELD_ENV = 'KITESURF_BLENDER_LIVE_HELD'


class BlenderBusy(RuntimeError):
    pass


class BlenderError(RuntimeError):
    pass


@contextlib.contextmanager
def live_session(timeout=None, who=None):
    """Holds the shared Blender for the block. Re-entrant through HELD_ENV: inside a session, and in
    the commands `session` runs, it is a no-op."""
    if os.environ.get(HELD_ENV):
        yield
        return
    timeout = LOCK_TIMEOUT if timeout is None else timeout
    who = who or f'pid {os.getpid()} in {os.getcwd()}'
    handle = open(LOCK_PATH, 'a+')
    try:
        os.chmod(LOCK_PATH, 0o666)   # other users' agents take turns too
    except OSError:
        pass
    deadline = time.monotonic() + timeout
    announced = False
    while True:
        try:
            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
            break
        except BlockingIOError:
            handle.seek(0)
            holder = handle.read().strip() or 'unknown'
            if time.monotonic() >= deadline:
                handle.close()
                raise BlenderBusy(f'Blender busy: {LOCK_PATH} has been held for {timeout:.0f} s by {holder}. '
                                  'Try again later or raise KITESURF_BLENDER_LIVE_TIMEOUT.')
            if not announced:
                print(f'Blender busy, waiting up to {timeout:.0f} s for a turn (held by {holder})', file=sys.stderr)
                announced = True
            time.sleep(1.0)
    try:
        handle.seek(0)
        handle.truncate()
        handle.write(f'{who} since {time.strftime("%F %T")}\n')
        handle.flush()
        os.environ[HELD_ENV] = '1'
        yield
    finally:
        os.environ.pop(HELD_ENV, None)
        handle.seek(0)
        handle.truncate()
        fcntl.flock(handle, fcntl.LOCK_UN)
        handle.close()


def call(command, params=None, timeout=600):
    """One request to the add-on: a JSON object out, a JSON object back. Takes a turn if none is held."""
    with live_session():
        try:
            connection = socket.create_connection((HOST, PORT), timeout=timeout)
        except OSError as error:
            raise BlenderError(f'No Blender listening on {HOST}:{PORT} ({error}). Open Blender with the '
                               'MCP-for-Blender add-on started, or use the headless build.') from error
        with connection:
            connection.sendall(json.dumps({'type': command, 'params': params or {}}).encode())
            buffer = b''
            while True:
                chunk = connection.recv(65536)
                if not chunk:
                    break
                buffer += chunk
                try:
                    return json.loads(buffer.decode())
                except ValueError:
                    continue
        raise BlenderError(f'Blender closed the connection after {len(buffer)} bytes')


def execute(code):
    """Runs Blender Python in the live session and returns what it printed. Raises on a script error."""
    reply = call('execute_code', {'code': code})
    if reply.get('status') != 'success':
        raise BlenderError(json.dumps(reply, indent=1)[:4000])
    result = reply.get('result')
    return result.get('result', '') if isinstance(result, dict) else str(result or '')


def run_script(path, args=()):
    """Runs a script file as `blender -P path -- args` would: __main__, with sys.argv after the '--'."""
    path = os.path.abspath(path)
    code = (
        'import sys, runpy\n'
        f'sys.argv = ["blender", "--"] + {list(args)!r}\n'
        f'runpy.run_path({path!r}, run_name="__main__")\n'
    )
    return execute(code)


FRAME_CODE = '''
import bpy
target = bpy.data.objects.get({name!r}) if {name!r} else None
for window in bpy.context.window_manager.windows:
    for area in window.screen.areas:
        if area.type != 'VIEW_3D':
            continue
        space = area.spaces.active
        space.shading.type = 'MATERIAL'
        space.overlay.show_overlays = False
        region = next(r for r in area.regions if r.type == 'WINDOW')
        with bpy.context.temp_override(window=window, area=area, region=region):
            for obj in bpy.context.view_layer.objects:
                obj.select_set(obj == target if target else obj.type == 'MESH' and not obj.hide_get())
            if target:
                bpy.context.view_layer.objects.active = target
            if space.region_3d.view_perspective == 'CAMERA':
                space.region_3d.view_perspective = 'PERSP'
            bpy.ops.view3d.view_selected()
            space.region_3d.view_distance *= {zoom}   # view_selected leaves a wide margin
print('framed', target.name if target else 'all meshes')
'''


def frame(name='', zoom=0.6):
    """Material preview, overlays off, the viewport on the named object (or every visible mesh)."""
    return execute(FRAME_CODE.format(name=name, zoom=zoom))


def screenshot(path, max_size=1000):
    reply = call('get_viewport_screenshot', {'max_size': max_size, 'filepath': os.path.abspath(path), 'format': 'png'})
    if reply.get('status') != 'success':
        raise BlenderError(json.dumps(reply, indent=1)[:2000])
    return os.path.abspath(path)


def main(argv):
    if not argv:
        print(__doc__)
        return 2
    command, rest = argv[0], argv[1:]
    try:
        if command == 'ping':
            print(call('ping', timeout=10))
        elif command == 'code':
            print(execute(open(rest[0]).read()))
        elif command == 'run':
            split = rest.index('--') if '--' in rest else len(rest)
            with live_session():
                print(run_script(rest[0], rest[split + 1:]))
        elif command == 'frame':
            print(frame(rest[0] if rest else ''))
        elif command == 'shot':
            print(screenshot(rest[0], int(rest[1]) if len(rest) > 1 else 1000))
        elif command == 'session':
            if rest and rest[0] == '--':
                rest = rest[1:]
            if not rest:
                print('usage: live.py session -- <command...>', file=sys.stderr)
                return 2
            with live_session():
                return subprocess.call(rest)
        else:
            print(__doc__)
            return 2
    except BlenderBusy as error:
        print(error, file=sys.stderr)
        return 75   # EX_TEMPFAIL: try again later
    except BlenderError as error:
        print(f'ERROR: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
