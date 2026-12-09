"""The cartoon twin-tip kiteboard, SM_KiteBoard: the pilot asset of the Blender pipeline.

    blender -b --factory-startup -P scripts/blender/board/build_board.py -- --out art/board
    scripts/build-assets.sh board          # the above, then the Unreal import (import_board.py)

Writes into art/board/: SM_KiteBoard.fbx (LOD 0), SM_KiteBoard_LOD1.fbx, SM_KiteBoard_LOD2.fbx,
T_KiteBoard_BaseColor.png and T_KiteBoard_AO.png (1024 px Cycles bakes), SM_KiteBoard.blend and
board_stats.json (triangles and bounds, read by the import script).

The look is the coordinator's cartoon board: a cream deck with a coral wave band, turquoise tips, a
printed navy base, dark pads with pale heel bumps, yellow straps and navy foil fins. The deck and base
patterns are procedural shaders on object coordinates, baked to the texture.

The base is what the camera sees in every jump, lit only by the sky, so it carries a twin-tip's bold
graphic on a lighter navy: lime and teal chevrons pointing at each tip with white pinlines, and the
KITESURF wordmark (art/logo, the same round-capped strokes, rasterised here) in white with a navy
outline over a lime swoosh, reading the right way round from below.

The shape is the game's board, not a free one, because C++ mirrors it (Tricks/BoardGrabPoints.h, checked
by KiteSurf.Rider.GrabSocketsOnBoard): 140 cm tip to tip, half width 21 (1 - 0.3 s^2 - 0.1 s^4) cm and
rocker 4 s^2 cm with s = x / 70, 2.5 cm thick thinning to half at the rails, and the strap loops at
+-STRAP_HALF_SPACING_CM, where the rig puts the feet (RiderRig::StrapHalfSpacingCm). Change them together.
The test also takes everything more than 5.75 cm above the board's middle for a strap loop and wants it
within 3.1 cm of the strap line, so the pads stay below that and the straps are 5 cm wide at 3 degrees.
"""
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import kitesurf_blender as kb  # noqa: E402

# --- the game's board, in metres (mirrors Tricks/BoardGrabPoints.h) -------------------------------
HALF_LENGTH = 0.70
HALF_WIDTH = 0.21
THICKNESS_HALF = 0.0125
ROCKER = 0.04
STRAP_HALF_SPACING_CM = 30.0     # RiderRig::StrapHalfSpacingCm
STRAP_X = STRAP_HALF_SPACING_CM / 100.0
STANCE_DEG = 3.0                 # duck stance of the pads and straps
STRAP_HALF_WIDTH = 0.025

# --- palette ------------------------------------------------------------------------------------
DECK_CREAM, DECK_CORAL, DECK_TURQUOISE = kb.srgb('#FFF4E0'), kb.srgb('#FF7A59'), kb.srgb('#2EC4B6')
BASE_NAVY = kb.srgb('#1D3557')
BASE_FIELD = kb.srgb('#2D5F94')            # lighter than the deck's navy: from below it is in shadow
BASE_LIME, BASE_TEAL, BASE_WHITE = kb.srgb('#B6F000'), kb.srgb('#2EC4B6'), kb.srgb('#FFFFFF')
PAD, PAD_EDGE = kb.srgb('#264653'), kb.srgb('#E9F5F2')
STRAP_YELLOW = kb.srgb('#FFB703')
FIN_NAVY = kb.srgb('#24466E')

# LOD 1 and 2 as a share of LOD 0's triangles; the import script sets the screen sizes.
LOD_RATIOS = (0.35, 0.12)


def half_width(x):
    s = min(abs(x) / HALF_LENGTH, 1.0)
    return HALF_WIDTH * (1.0 - 0.3 * s * s - 0.1 * s ** 4)


def rocker(x):
    s = x / HALF_LENGTH
    return ROCKER * s * s


def thickness_half(v):
    """Half the board's thickness at v = y / half width: 1.25 cm in the middle, half that at the rails."""
    return THICKNESS_HALF * (1.0 - 0.5 * v * v)


def deck_top(x, y):
    return rocker(x) + thickness_half(y / half_width(x))


def deck_material():
    """Cream, a white-edged coral wave band across the middle, turquoise tips; object coordinates."""
    material = bpy.data.materials.new('BoardDeck')
    material.use_nodes = True
    tree = material.node_tree
    nodes, links = tree.nodes, tree.links
    bsdf = kb.principled(material)
    bsdf.inputs['Roughness'].default_value = 0.35
    coords = nodes.new('ShaderNodeTexCoord')
    split = nodes.new('ShaderNodeSeparateXYZ')
    links.new(coords.outputs['Object'], split.inputs[0])

    def maths(operation, source, b=None):
        node = nodes.new('ShaderNodeMath')
        node.operation = operation
        links.new(source, node.inputs[0])
        if b is not None:
            node.inputs[1].default_value = b
        return node.outputs[0]

    # The band: |x - 0.06 sin(1.5 pi y / half width)| < 0.085, with a white line to 0.105.
    wave = maths('MULTIPLY', maths('SINE', maths('MULTIPLY', split.outputs['Y'], math.pi * 1.5 / HALF_WIDTH)), 0.06)
    offset = nodes.new('ShaderNodeMath')
    offset.operation = 'SUBTRACT'
    links.new(split.outputs['X'], offset.inputs[0])
    links.new(wave, offset.inputs[1])
    distance = maths('ABSOLUTE', offset.outputs[0])
    band = maths('LESS_THAN', distance, 0.085)
    line = maths('LESS_THAN', distance, 0.105)
    tip = maths('GREATER_THAN', maths('ABSOLUTE', split.outputs['X']), 0.78 * HALF_LENGTH)

    def mix(factor, a, b):
        node = nodes.new('ShaderNodeMix')
        node.data_type = 'RGBA'
        links.new(factor, node.inputs['Factor'])
        if isinstance(a, tuple):
            node.inputs['A'].default_value = (*a, 1)
        else:
            links.new(a, node.inputs['A'])
        node.inputs['B'].default_value = (*b, 1)
        return node.outputs['Result']

    colour = mix(line, DECK_CREAM, kb.srgb('#FFFFFF'))
    colour = mix(band, colour, DECK_CORAL)
    colour = mix(tip, colour, DECK_TURQUOISE)
    links.new(colour, bsdf.inputs['Base Color'])
    return material


# --- the base graphic ---------------------------------------------------------------------------
# The wordmark's strokes, from art/logo/kitesurf-wordmark.svg (SVG units, y down, each letter at its
# own x): ('L', points) is a polyline, ('C', p0, p1, p2, p3) a cubic, ('A', centre, radius, a0, a1) an arc
# in degrees (0 = +x, 90 = +y, i.e. down).
WORDMARK_LETTERS = (
    (0, [('L', [(0, 0), (0, 160)]), ('L', [(92, 0), (6, 92)]), ('L', [(40, 58), (98, 160)])]),
    (160, [('L', [(0, 0), (0, 160)])]),
    (218, [('L', [(0, 0), (112, 0)]), ('L', [(56, 0), (56, 160)])]),
    (390, [('L', [(92, 0), (0, 0), (0, 160), (92, 160)]), ('L', [(0, 80), (74, 80)])]),
    (545, [('C', (94, 26), (76, -8), (4, -8), (4, 40)), ('C', (4, 40), (4, 84), (98, 74), (98, 122)),
           ('C', (98, 122), (98, 170), (22, 170), (0, 134))]),
    (710, [('L', [(0, 0), (0, 108)]), ('A', (52, 108), 52, 180, 0), ('L', [(104, 108), (104, 0)])]),
    (880, [('L', [(0, 160), (0, 0), (52, 0)]), ('A', (52, 43), 43, -90, 90), ('L', [(52, 86), (0, 86)]),
           ('L', [(54, 88), (100, 160)])]),
    (1045, [('L', [(92, 0), (0, 0), (0, 160)]), ('L', [(0, 80), (72, 80)])]),
)
WORDMARK_SKEW = math.tan(math.radians(-10.0))     # the logo's skewX(-10)
WORDMARK_SWOOSH = ((-40, 207), (270, 177), (750, 173), (1180, 197))   # under the word, in letter units
WORDMARK_OUTLINE, WORDMARK_FILL = 72.0, 44.0      # stroke widths: navy outline, white letters
SWOOSH_OUTLINE, SWOOSH_FILL = 34.0, 20.0
# Where the wordmark sits on the base (metres): centred, along the board, this long.
WORDMARK_LENGTH = 0.80
# The chevrons: bands of |x| + CHEVRON_SLOPE |y|, so each points at its tip.
CHEVRON_SLOPE = 0.55
CHEVRON_TEAL = (0.455, 0.495)
CHEVRON_LIME = (0.515, 0.585)
CHEVRON_TIP = 0.605                                # teal beyond this, out to the tip


def _stroke_points(stroke):
    kind = stroke[0]
    if kind == 'L':
        return list(stroke[1])
    if kind == 'C':
        p0, p1, p2, p3 = stroke[1:]
        points = []
        for k in range(25):
            t = k / 24
            a, b, c, d = (1 - t) ** 3, 3 * (1 - t) ** 2 * t, 3 * (1 - t) * t * t, t ** 3
            points.append((a * p0[0] + b * p1[0] + c * p2[0] + d * p3[0], a * p0[1] + b * p1[1] + c * p2[1] + d * p3[1]))
        return points
    centre, radius, a0, a1 = stroke[1:]
    return [(centre[0] + radius * math.cos(math.radians(a0 + (a1 - a0) * k / 24)),
             centre[1] + radius * math.sin(math.radians(a0 + (a1 - a0) * k / 24))) for k in range(25)]


def wordmark_image(width=2048):
    """The wordmark as a mask image: red = navy outline, green = white letters, blue = lime swoosh.
    Made in memory (no file, so no path goes anywhere) and sampled by the base shader."""
    import numpy as np
    letters = []
    for offset, strokes in WORDMARK_LETTERS:
        for stroke in strokes:
            points = [(offset + x + WORDMARK_SKEW * y, y)
                      for x, y in _stroke_points(stroke)]
            letters.append(points)
    swoosh = [_stroke_points(('C', *WORDMARK_SWOOSH))]
    # The canvas in letter units, y down: the strokes' extent plus the outline.
    pad = WORDMARK_OUTLINE / 2 + 4
    all_points = [p for line in letters + swoosh for p in line]
    x0, x1 = min(p[0] for p in all_points) - pad, max(p[0] for p in all_points) + pad
    y0, y1 = min(p[1] for p in all_points) - pad, max(p[1] for p in all_points) + pad
    scale = width / (x1 - x0)
    height = int(math.ceil((y1 - y0) * scale))
    xs = x0 + (np.arange(width) + 0.5) / scale
    ys = y0 + (np.arange(height) + 0.5) / scale
    px, py = np.meshgrid(xs, ys)

    def distance(lines):
        best = np.full(px.shape, 1e9)
        for line in lines:
            for (ax, ay), (bx, by) in zip(line[:-1], line[1:]):
                dx, dy = bx - ax, by - ay
                length2 = dx * dx + dy * dy or 1e-9
                t = np.clip(((px - ax) * dx + (py - ay) * dy) / length2, 0.0, 1.0)
                np.minimum(best, np.hypot(px - ax - t * dx, py - ay - t * dy), out=best)
        return best

    def coverage(d, stroke_width):
        return np.clip((stroke_width / 2 - d) * scale + 0.5, 0.0, 1.0)   # one pixel of antialiasing

    letter_distance, swoosh_distance = distance(letters), distance(swoosh)
    outline = np.maximum(coverage(letter_distance, WORDMARK_OUTLINE), coverage(swoosh_distance, SWOOSH_OUTLINE))
    fill = coverage(letter_distance, WORDMARK_FILL)
    # The letters sit over the swoosh: where a letter's outline is, the swoosh is hidden.
    lime = coverage(swoosh_distance, SWOOSH_FILL) * (1 - coverage(letter_distance, WORDMARK_OUTLINE))
    pixels = np.ones((height, width, 4), dtype=np.float32)
    pixels[..., 0], pixels[..., 1], pixels[..., 2] = outline, fill, lime
    image = bpy.data.images.new('BoardBaseWordmark', width, height, alpha=True, float_buffer=True)
    image.colorspace_settings.name = 'Non-Color'
    image.pixels.foreach_set(pixels[::-1].ravel())     # Blender's rows run bottom to top
    image.pack()
    return image, (x1 - x0) / (y1 - y0)


def base_material():
    """The printed base: a lighter navy field, lime and teal chevrons at the tips, the wordmark in the
    middle. Object coordinates; seen from below (+Z up), so the wordmark's top is towards -Y and it reads
    left to right towards +X."""
    material = bpy.data.materials.new('BoardBase')
    material.use_nodes = True
    tree = material.node_tree
    nodes, links = tree.nodes, tree.links
    bsdf = kb.principled(material)
    bsdf.inputs['Roughness'].default_value = 0.3
    coords = nodes.new('ShaderNodeTexCoord')
    split = nodes.new('ShaderNodeSeparateXYZ')
    links.new(coords.outputs['Object'], split.inputs[0])

    def maths(operation, a, b=None):
        node = nodes.new('ShaderNodeMath')
        node.operation = operation
        for index, value in enumerate((a, b)):
            if value is None:
                continue
            if isinstance(value, (int, float)):
                node.inputs[index].default_value = value
            else:
                links.new(value, node.inputs[index])
        return node.outputs[0]

    def mix(factor, a, b):
        node = nodes.new('ShaderNodeMix')
        node.data_type = 'RGBA'
        links.new(factor, node.inputs['Factor'])
        if isinstance(a, tuple):
            node.inputs['A'].default_value = (*a, 1)
        else:
            links.new(a, node.inputs['A'])
        node.inputs['B'].default_value = (*b, 1)
        return node.outputs['Result']

    def band(value, low, high):
        return maths('MULTIPLY', maths('GREATER_THAN', value, low), maths('LESS_THAN', value, high))

    chevron = maths('ADD', maths('ABSOLUTE', split.outputs['X']),
                    maths('MULTIPLY', maths('ABSOLUTE', split.outputs['Y']), CHEVRON_SLOPE))
    pin = 0.008   # the white pinline either side of each chevron
    colour = mix(band(chevron, CHEVRON_TEAL[0] - pin, CHEVRON_LIME[1] + pin), BASE_FIELD, BASE_WHITE)
    colour = mix(band(chevron, *CHEVRON_TEAL), colour, BASE_TEAL)
    colour = mix(band(chevron, CHEVRON_TEAL[1] + pin, CHEVRON_LIME[0] - pin), colour, BASE_FIELD)
    colour = mix(band(chevron, *CHEVRON_LIME), colour, BASE_LIME)
    colour = mix(maths('GREATER_THAN', chevron, CHEVRON_TIP - pin), colour, BASE_WHITE)
    colour = mix(maths('GREATER_THAN', chevron, CHEVRON_TIP), colour, BASE_TEAL)

    image, aspect = wordmark_image()
    mapping = nodes.new('ShaderNodeMapping')
    mapping.vector_type = 'POINT'
    links.new(coords.outputs['Object'], mapping.inputs['Vector'])
    # u along +X, v up the letters towards -Y (seen from below), the wordmark centred on the board.
    mapping.inputs['Scale'].default_value = (1.0 / WORDMARK_LENGTH, -aspect / WORDMARK_LENGTH, 1.0)
    mapping.inputs['Location'].default_value = (0.5, 0.5, 0.0)
    texture = nodes.new('ShaderNodeTexImage')
    texture.image = image
    texture.extension = 'CLIP'
    texture.interpolation = 'Cubic'
    links.new(mapping.outputs['Vector'], texture.inputs['Vector'])
    channels = nodes.new('ShaderNodeSeparateColor')
    links.new(texture.outputs['Color'], channels.inputs['Color'])
    colour = mix(channels.outputs['Blue'], colour, BASE_LIME)
    colour = mix(channels.outputs['Red'], colour, BASE_NAVY)
    colour = mix(channels.outputs['Green'], colour, BASE_WHITE)
    links.new(colour, bsdf.inputs['Base Color'])
    return material


def build_shell():
    """Deck, base and rails: a cage on the game's outline, rounded by two levels of subdivision, then
    scaled so the smoothed shell is 140 x 42 cm again (smoothing pulls a cage in by a few millimetres)."""
    # Cage rows along the board (s = x / half length) and across (v = y / half width): closer together at
    # the tips and rails, so the corners and rails round off over a couple of centimetres, not ten.
    s_half = [0.0, 0.14, 0.28, 0.42, 0.56, 0.70, 0.82, 0.91, 0.97, 1.0]
    s_rows = [-s for s in reversed(s_half[1:])] + s_half
    v_half = [0.0, 0.32, 0.62, 0.86, 1.0]
    v_rows = [-v for v in reversed(v_half[1:])] + v_half
    mesh = bmesh.new()
    top, bottom = {}, {}
    for i, s in enumerate(s_rows):
        x = s * HALF_LENGTH
        for j, v in enumerate(v_rows):
            y = v * half_width(x)
            t = thickness_half(v)
            top[i, j] = mesh.verts.new((x, y, rocker(x) + t))
            bottom[i, j] = mesh.verts.new((x, y, rocker(x) - t))
    rows, columns = len(s_rows), len(v_rows)
    deck_faces, base_faces = [], []
    for i in range(rows - 1):
        for j in range(columns - 1):
            deck_faces.append(mesh.faces.new((top[i, j], top[i + 1, j], top[i + 1, j + 1], top[i, j + 1])))
            base_faces.append(mesh.faces.new((bottom[i, j], bottom[i, j + 1], bottom[i + 1, j + 1], bottom[i + 1, j])))
    ring = [(i, 0) for i in range(rows)] + [(rows - 1, j) for j in range(1, columns)] + \
           [(i, columns - 1) for i in range(rows - 2, -1, -1)] + [(0, j) for j in range(columns - 2, 0, -1)]
    for k in range(len(ring)):
        a, b = ring[k], ring[(k + 1) % len(ring)]
        base_faces.append(mesh.faces.new((top[a], bottom[a], bottom[b], top[b])))
    for face in deck_faces:
        face.material_index = 0
    for face in base_faces:
        face.material_index = 1
    bmesh.ops.recalc_face_normals(mesh, faces=mesh.faces[:])
    data = bpy.data.meshes.new('BoardShell')
    mesh.to_mesh(data)
    mesh.free()
    shell = kb.link_object('BoardShell', data)
    data.materials.append(deck_material())
    data.materials.append(base_material())
    for polygon in data.polygons:
        polygon.use_smooth = True
    smooth = shell.modifiers.new('Smooth', 'SUBSURF')
    smooth.levels = smooth.render_levels = 2
    kb.apply_modifiers(shell)
    max_x = max(abs(v.co.x) for v in data.vertices)
    max_y = max(abs(v.co.y) for v in data.vertices)
    for vertex in data.vertices:
        vertex.co.x *= HALF_LENGTH / max_x
        vertex.co.y *= HALF_WIDTH / max_y
    return shell


def rounded_box(name, size, bevel, material):
    mesh = bmesh.new()
    bmesh.ops.create_cube(mesh, size=1.0)
    for vertex in mesh.verts:
        vertex.co.x *= size[0]
        vertex.co.y *= size[1]
        vertex.co.z *= size[2]
    data = bpy.data.meshes.new(name)
    mesh.to_mesh(data)
    mesh.free()
    obj = kb.link_object(name, data)
    modifier = obj.modifiers.new('Bevel', 'BEVEL')
    modifier.width = bevel
    modifier.segments = 3
    modifier.limit_method = 'NONE'
    for polygon in data.polygons:
        polygon.use_smooth = True
    data.materials.append(material)
    return obj


def build_strap(name, material):
    """A wide, flat ribbon arching over the forefoot, swept across the board (along Y)."""
    mesh = bmesh.new()
    segments, thickness = 14, 0.012
    rings = []
    for k in range(segments + 1):
        angle = math.pi * k / segments
        y = -0.105 * math.cos(angle)
        height = 0.062 * math.sin(angle) ** 0.8
        tangent_y, tangent_z = 0.105 * math.sin(angle), 0.062 * math.cos(angle)
        length = math.hypot(tangent_y, tangent_z) or 1.0
        out_y, out_z = -tangent_z / length, tangent_y / length
        rings.append([mesh.verts.new((x, y + out_y * out, height + out_z * out))
                      for x, out in ((-STRAP_HALF_WIDTH, 0), (STRAP_HALF_WIDTH, 0),
                                     (STRAP_HALF_WIDTH, thickness), (-STRAP_HALF_WIDTH, thickness))])
    for k in range(segments):
        a, b = rings[k], rings[k + 1]
        for q in range(4):
            mesh.faces.new((a[q], a[(q + 1) % 4], b[(q + 1) % 4], b[q]))
    mesh.faces.new(rings[0][::-1])
    mesh.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(mesh, faces=mesh.faces[:])
    data = bpy.data.meshes.new(name)
    mesh.to_mesh(data)
    mesh.free()
    for polygon in data.polygons:
        polygon.use_smooth = True
    data.materials.append(material)
    obj = kb.link_object(name, data)
    smooth = obj.modifiers.new('Smooth', 'SUBSURF')
    smooth.levels = smooth.render_levels = 1
    return obj


def build_fin(name, rake_sign, material):
    """A raked, tapered fin with a lens section, swept towards its tip of the board."""
    mesh = bmesh.new()
    stations_count, points = 5, 8
    height, chord_root, chord_tip, thickness, rake = 0.045, 0.075, 0.028, 0.008, 0.035
    stations = []
    for k in range(stations_count + 1):
        t = k / stations_count
        chord = chord_root + (chord_tip - chord_root) * t ** 0.9
        thick = thickness * (1 - 0.55 * t)
        lead = rake_sign * rake * t ** 1.4
        ring = []
        for q in range(points):
            a = 2 * math.pi * q / points
            ring.append(mesh.verts.new((lead + 0.5 * chord * math.cos(a),
                                        0.5 * thick * math.sin(a) * (1 - 0.35 * math.cos(a)), -height * t)))
        stations.append(ring)
    for k in range(stations_count):
        a, b = stations[k], stations[k + 1]
        for q in range(points):
            mesh.faces.new((a[q], a[(q + 1) % points], b[(q + 1) % points], b[q]))
    mesh.faces.new(stations[0][::-1])
    tip = mesh.verts.new((stations[-1][0].co.x - 0.5 * chord_tip + 0.004 * rake_sign, 0, -height - 0.003))
    for q in range(points):
        mesh.faces.new((stations[-1][q], stations[-1][(q + 1) % points], tip))
    bmesh.ops.recalc_face_normals(mesh, faces=mesh.faces[:])
    data = bpy.data.meshes.new(name)
    mesh.to_mesh(data)
    mesh.free()
    for polygon in data.polygons:
        polygon.use_smooth = True
    data.materials.append(material)
    obj = kb.link_object(name, data)
    smooth = obj.modifiers.new('Smooth', 'SUBSURF')
    smooth.levels = smooth.render_levels = 1
    return obj


def build_board():
    parts = [build_shell()]
    pad_material = kb.flat_material('BoardPad', PAD, 0.8)
    pad_edge_material = kb.flat_material('BoardPadEdge', PAD_EDGE, 0.7)
    strap_material = kb.flat_material('BoardStrap', STRAP_YELLOW, 0.6)
    fin_material = kb.flat_material('BoardFin', FIN_NAVY, 0.3)

    for side, label in ((-1, 'Back'), (1, 'Front')):
        x = side * STRAP_X
        z = deck_top(x, 0.0)
        turn = Matrix.Rotation(math.radians(side * STANCE_DEG), 4, 'Z')
        pad = rounded_box(f'Pad{label}', (0.13, 0.25, 0.024), 0.010, pad_material)
        pad.matrix_world = Matrix.Translation((x, 0, z + 0.010)) @ turn
        heel = rounded_box(f'PadHeel{label}', (0.13, 0.04, 0.030), 0.011, pad_edge_material)
        heel.matrix_world = Matrix.Translation((x, 0, z + 0.015)) @ turn @ Matrix.Translation((0, 0.105, 0))
        strap = build_strap(f'Strap{label}', strap_material)
        strap.matrix_world = Matrix.Translation((x, 0, z + 0.020)) @ turn
        parts += [pad, heel, strap]

    for side_x in (-1, 1):
        for side_y in (-1, 1):
            x = side_x * (HALF_LENGTH - 0.11)
            y = side_y * (half_width(x) - 0.045)
            z = rocker(x) - thickness_half(y / half_width(x))
            fin = build_fin('Fin', side_x, fin_material)
            slope = math.atan(2.0 * ROCKER * x / (HALF_LENGTH * HALF_LENGTH))
            fin.matrix_world = Matrix.Translation((x, y, z + 0.002)) @ Matrix.Rotation(-slope, 4, 'Y')
            parts.append(fin)
    return kb.join(parts, 'SM_KiteBoard')


def check_contracts(board):
    """The checks KiteSurf.Rider.GrabSocketsOnBoard makes on the imported mesh, made here first (cm)."""
    xs = [abs(v.co.x) * 100 for v in board.data.vertices]
    ys = [abs(v.co.y) * 100 for v in board.data.vertices]
    assert abs(max(xs) - 70.0) < 0.3, f'half length {max(xs):.2f} cm, expected 70'
    assert abs(max(ys) - 21.0) < 0.3, f'half width {max(ys):.2f} cm, expected 21'
    deck_highest = (ROCKER + THICKNESS_HALF) * 100
    loops = [abs(v.co.x) * 100 for v in board.data.vertices if v.co.z * 100 > deck_highest + 0.5]
    assert loops, 'no strap loops above the deck'
    assert min(loops) >= STRAP_HALF_SPACING_CM - 3.0 and max(loops) <= STRAP_HALF_SPACING_CM + 3.0, \
        f'geometry above the deck spans {min(loops):.2f}..{max(loops):.2f} cm, expected within 3 cm of {STRAP_HALF_SPACING_CM}'
    return {'strap_loop_min_cm': round(min(loops), 2), 'strap_loop_max_cm': round(max(loops), 2)}


def main():
    args = kb.parse_args('Builds the cartoon kiteboard SM_KiteBoard')
    kb.clean_scene()
    board = build_board()
    stats = check_contracts(board)
    kb.unwrap(board)

    base_colour_path = os.path.join(args.out, 'T_KiteBoard_BaseColor.png')
    ao_path = os.path.join(args.out, 'T_KiteBoard_AO.png')
    base_colour = kb.bake(board, 'BASE_COLOR', base_colour_path, samples=min(args.samples, 16))
    kb.bake(board, 'AO', ao_path, samples=args.samples)
    kb.use_baked_material(board, 'KiteBoard', base_colour)

    kb.export_fbx(board, os.path.join(args.out, 'SM_KiteBoard.fbx'))
    triangles = [kb.triangle_count(board)]
    for index, ratio in enumerate(LOD_RATIOS, start=1):
        lod = kb.make_lod(board, ratio, f'SM_KiteBoard_LOD{index}')
        kb.export_fbx(lod, os.path.join(args.out, f'SM_KiteBoard_LOD{index}.fbx'))
        triangles.append(kb.triangle_count(lod))
        lod.hide_render = True
        lod.hide_set(True)

    low = [min(v.co[axis] for v in board.data.vertices) * 100 for axis in range(3)]
    high = [max(v.co[axis] for v in board.data.vertices) * 100 for axis in range(3)]
    stats.update({'triangles': triangles, 'bounds_min_cm': [round(c, 2) for c in low],
                  'bounds_max_cm': [round(c, 2) for c in high]})
    with open(os.path.join(args.out, 'board_stats.json'), 'w') as handle:
        json.dump(stats, handle, indent=2)
        handle.write('\n')
    kb.save_blend(os.path.join(args.out, 'SM_KiteBoard.blend'))
    print(f'[kitesurf] board: {stats}')


if __name__ == '__main__':
    main()
