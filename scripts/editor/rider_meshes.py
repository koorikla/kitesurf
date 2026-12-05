"""Procedural riders: one skinned mesh per outfit, which the ride poses every frame, and the
one-piece mesh the gear screen's preview shows, the same skin posed in a riding stance.

Pure Python (no Unreal imports), so it runs under the editor's Python and a plain interpreter:

    python3 scripts/editor/rider_meshes.py [out_dir]

scripts/editor/import_rider_parts.py calls generate_riders() and imports the results.

The surfaces are lofted from cross-sections (superellipses with a radius per quadrant) with
smooth normals. Each leg and each arm is one loft through its knee or elbow, the torso and hips
overlap round the waist, and every vertex is weighted to the bones near it, blending across each
joint, so the body bends as one soft surface with no seams. Colour comes from a small palette
texture (T_RiderPalette): every vertex's UV points at one swatch, and the swatch's alpha is its
roughness, so one material per kind of surface (skin, cloth, gloss, glow) covers every colour of
every outfit.

Frames, in centimetres (all mirror Source/KiteSurf/Public/RiderRig.h; change them together):
  Torso and hips: origin at the pelvis, X forwards (the chest), Y right, Z up.
  Limbs: origin at the upper joint, the bone along +X, +Z the way the joint bends (the knee's
         front, the elbow's point). One mesh serves the left and the right limb.
  Foot:  origin at the ankle, X towards the toes, Z up from the sole, which is AnkleHeightCm below.
  Skinned rider: built in the bind pose (bind_frames), X forwards, Y right, Z up, origin on the
         ground under the pelvis; one bone per part frame (BONES).
  Preview rider: X the way the rider faces, Y right, Z up, origin on the deck between the straps.
"""
import math
import os
import struct
import zlib

# ----------------------------------------------------------------------------------------------
# The rig contract (RiderRig.h, AKiteRiderPawn::HarnessHookOffsetCm).
# ----------------------------------------------------------------------------------------------

THIGH_LENGTH = 45.0
SHIN_LENGTH = 42.0
UPPER_ARM_LENGTH = 26.5
FOREARM_LENGTH = 27.0
HIP_HALF_WIDTH = 13.0
SHOULDER = (4.0, 23.0, 52.0)
ANKLE_HEIGHT = 7.0
STRAP_HALF_SPACING = 30.0
HARNESS_HOOK = (22.0, 0.0, 16.0)
STANDING_PELVIS_HEIGHT = 80.0

VARIANTS = (('santa', 'Santa'), ('wetsuit', 'Wetsuit'), ('robot', 'Robot'))

# Material slots: each is /Game/Materials/M_<slot>, made by import_rider_parts.py.
SKIN = 'RiderSkin'     # pre-integrated skin
CLOTH = 'RiderCloth'   # fabric, neoprene, rubber and plastic: the palette's alpha is the roughness
GLOSS = 'RiderGloss'   # metal: buckles, the hook, lenses, robot plating
GLOW = 'RiderGlow'     # emissive: the robot's visor and lights

# ----------------------------------------------------------------------------------------------
# Palette: one row of 4 px swatches, sRGB colour and roughness (alpha). One row, so the UV's V is
# always the middle and no importer's V flip can move a swatch.
# ----------------------------------------------------------------------------------------------

SWATCH_PX = 4
PALETTE_SWATCHES = 64
PALETTE = [
    # skin
    ('skin', (232, 176, 142), 0.52),
    ('skin_tan', (198, 134, 96), 0.50),
    ('skin_rosy', (236, 138, 120), 0.50),
    ('lips', (178, 92, 82), 0.40),
    ('eye', (34, 26, 24), 0.15),
    ('eye_white', (250, 250, 246), 0.30),
    ('mouth', (112, 42, 46), 0.60),
    # santa
    ('santa_red', (214, 44, 48), 0.80),
    ('santa_red_dark', (150, 26, 32), 0.80),
    ('fur_white', (246, 244, 238), 0.95),
    ('beard', (240, 238, 232), 0.92),
    ('glove_white', (236, 236, 232), 0.70),
    ('boot_black', (40, 36, 38), 0.36),
    ('gold', (232, 176, 56), 0.28),
    # harness and hardware
    ('harness_black', (44, 48, 58), 0.50),
    ('webbing_grey', (120, 126, 138), 0.75),
    ('chrome', (214, 216, 220), 0.18),
    ('sole', (38, 38, 40), 0.85),
    # wetsuit rider
    ('neoprene', (40, 52, 76), 0.58),
    ('neoprene_grey', (88, 106, 138), 0.70),
    ('lime', (186, 226, 70), 0.50),
    ('vest_coral', (240, 120, 92), 0.62),
    ('helmet_white', (238, 240, 242), 0.30),
    ('frame_black', (16, 16, 18), 0.35),
    ('lens_mirror', (70, 150, 230), 0.06),
    ('hair_brown', (96, 62, 40), 0.80),
    ('shorts_teal', (60, 178, 176), 0.75),
    ('shorts_white', (244, 246, 240), 0.75),
    ('seam', (64, 80, 110), 0.60),
    # robot
    ('robot_white', (232, 236, 240), 0.30),
    ('robot_dark', (58, 66, 82), 0.40),
    ('robot_metal', (168, 174, 184), 0.30),
    ('robot_orange', (255, 116, 18), 0.40),
    ('robot_glow', (40, 210, 255), 0.50),
    ('bar_black', (30, 30, 34), 0.40),
    ('bar_red', (200, 30, 30), 0.40),
    ('bar_blue', (30, 90, 200), 0.40),
    ('bar_grip', (58, 62, 70), 0.85),
    ('robot_visor', (22, 26, 36), 0.12),
]
SWATCH_INDEX = {name: index for index, (name, _, _) in enumerate(PALETTE)}
assert len(PALETTE) <= PALETTE_SWATCHES


def swatch_uv(name):
    return ((SWATCH_INDEX[name] + 0.5) / PALETTE_SWATCHES, 0.5)


def write_palette_png(path):
    """The palette as an 8-bit RGBA PNG, PALETTE_SWATCHES * SWATCH_PX wide and SWATCH_PX high."""
    width, height = PALETTE_SWATCHES * SWATCH_PX, SWATCH_PX
    row = bytearray()
    for index in range(PALETTE_SWATCHES):
        if index < len(PALETTE):
            _, (r, g, b), roughness = PALETTE[index]
        else:
            r, g, b, roughness = 255, 0, 255, 1.0
        row.extend(bytes((r, g, b, int(round(roughness * 255)))) * SWATCH_PX)
    raw = b''.join(b'\x00' + bytes(row) for _ in range(height))

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)

    os.makedirs(os.path.dirname(path) or '.', exist_ok=True)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n')
        f.write(chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0)))
        f.write(chunk(b'IDAT', zlib.compress(raw, 9)))
        f.write(chunk(b'IEND', b''))
    return path


# ----------------------------------------------------------------------------------------------
# Vector helpers. A rotation is three column vectors (X, Y, Z).
# ----------------------------------------------------------------------------------------------

def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def scale(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def length(a):
    return math.sqrt(dot(a, a))


def normalize(a):
    size = length(a)
    return (a[0] / size, a[1] / size, a[2] / size) if size > 1e-9 else (0.0, 0.0, 0.0)


def lerp(a, b, t):
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)


def smoothstep(e0, e1, x):
    t = min(max((x - e0) / (e1 - e0), 0.0), 1.0)
    return t * t * (3.0 - 2.0 * t)


IDENTITY = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0))


def rotate(m, p):
    return (m[0][0] * p[0] + m[1][0] * p[1] + m[2][0] * p[2],
            m[0][1] * p[0] + m[1][1] * p[1] + m[2][1] * p[2],
            m[0][2] * p[0] + m[1][2] * p[1] + m[2][2] * p[2])


def matmul(a, b):
    """a * b: b's axes expressed through a."""
    return (rotate(a, b[0]), rotate(a, b[1]), rotate(a, b[2]))


def make_from_xz(x, z):
    """FRotationMatrix::MakeFromXZ: X exactly along x, Z as near z as that allows."""
    nx = normalize(x)
    ny = normalize(cross(z, nx))
    if length(ny) < 1e-6:
        ny = normalize(cross((0.0, 0.0, 1.0) if abs(nx[2]) < 0.9 else (1.0, 0.0, 0.0), nx))
    return (nx, ny, cross(nx, ny))


def make_from_zx(z, x):
    """FRotationMatrix::MakeFromZX: Z exactly along z, X as near x as that allows."""
    nz = normalize(z)
    ny = normalize(cross(nz, x))
    return (cross(ny, nz), ny, nz)


def axis_rotation(axis, degrees):
    axis = normalize(axis)
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))

    def turn(v):
        return add(add(scale(v, c), scale(cross(axis, v), s)), scale(axis, dot(axis, v) * (1.0 - c)))
    return (turn((1.0, 0.0, 0.0)), turn((0.0, 1.0, 0.0)), turn((0.0, 0.0, 1.0)))


# ----------------------------------------------------------------------------------------------
# Mesh with explicit normals and one material per triangle; writes OBJ + MTL.
# ----------------------------------------------------------------------------------------------

class RiderMesh:
    def __init__(self):
        self.positions = []
        self.normals = []
        self.uvs = []
        self.triangles = {}   # material -> [(a, b, c)]

    def add_vertex(self, position, normal, uv):
        self.positions.append(position)
        self.normals.append(normal)
        self.uvs.append(uv)
        return len(self.positions) - 1

    def add_triangle(self, material, a, b, c):
        self.triangles.setdefault(material, []).append((a, b, c))

    def extend(self, other, rotation=IDENTITY, origin=(0.0, 0.0, 0.0)):
        """Appends other, turned by rotation and moved to origin."""
        base = len(self.positions)
        for p, n, uv in zip(other.positions, other.normals, other.uvs):
            self.add_vertex(add(origin, rotate(rotation, p)), rotate(rotation, n), uv)
        for material, triangles in other.triangles.items():
            self.triangles.setdefault(material, []).extend((a + base, b + base, c + base) for a, b, c in triangles)

    def triangle_count(self):
        return sum(len(t) for t in self.triangles.values())

    def bounds(self):
        return (tuple(min(p[i] for p in self.positions) for i in range(3)),
                tuple(max(p[i] for p in self.positions) for i in range(3)))

    def write(self, obj_path):
        mtl_path = os.path.splitext(obj_path)[0] + '.mtl'
        with open(mtl_path, 'w') as f:
            for material in self.triangles:
                f.write(f'newmtl {material}\nKd 0.800 0.800 0.800\n\n')
        with open(obj_path, 'w') as f:
            f.write(f'mtllib {os.path.basename(mtl_path)}\n')
            for v in self.positions:
                f.write(f'v {v[0]:.4f} {v[1]:.4f} {v[2]:.4f}\n')
            for vt in self.uvs:
                f.write(f'vt {vt[0]:.5f} {vt[1]:.5f}\n')
            for vn in self.normals:
                f.write(f'vn {vn[0]:.4f} {vn[1]:.4f} {vn[2]:.4f}\n')
            for material, triangles in self.triangles.items():
                f.write(f'usemtl {material}\n')
                for a, b, c in triangles:
                    f.write(f'f {a + 1}/{a + 1}/{a + 1} {b + 1}/{b + 1}/{b + 1} {c + 1}/{c + 1}/{c + 1}\n')


def solid(material, swatch):
    """A paint that gives every face the same material and swatch."""
    return lambda point, theta: (material, swatch)


def add_grid(mesh, rings, paint, start_pole=None, end_pole=None, wrap_rings=False):
    """A surface through rows of points: quads between consecutive rings (each ring closed round),
    fans to the poles. Normals are smoothed over the whole surface, then each face is coloured by
    paint(face centre, angle round the ring) -> (material, swatch); a vertex shared by faces of
    different colours is split, so colour edges are crisp and the shading stays smooth across them.
    The winding is chosen so the faces point away from the rings' centres."""
    count = len(rings[0])
    points = [p for ring in rings for p in ring]
    centres = [scale(ring_sum(ring), 1.0 / count) for ring in rings]

    def gid(i, j):
        return (i % len(rings)) * count + (j % count)

    quads = []
    ring_pairs = len(rings) if wrap_rings else len(rings) - 1
    for i in range(ring_pairs):
        for j in range(count):
            quads.append((i, j, gid(i, j), gid(i, j + 1), gid(i + 1, j + 1), gid(i + 1, j)))
    faces = []   # ((a, b, c), material, swatch)

    def vote(tris_with_hint):
        total = 0.0
        for (a, b, c), hint in tris_with_hint:
            total += dot(cross(sub(points[b], points[a]), sub(points[c], points[a])), hint)
        return total >= 0.0

    side = []
    for i, j, a, b, c, d in quads:
        hint = sub(scale(add(add(points[a], points[b]), add(points[c], points[d])), 0.25),
                   scale(add(centres[i % len(rings)], centres[(i + 1) % len(rings)]), 0.5))
        side.append(((a, b, c), hint))
    keep = vote(side)
    for (i, j, a, b, c, d) in quads:
        centre = scale(add(add(points[a], points[b]), add(points[c], points[d])), 0.25)
        material, swatch = paint(centre, 2.0 * math.pi * (j + 0.5) / count)
        if keep:
            faces.append(((a, b, c), material, swatch))
            faces.append(((a, c, d), material, swatch))
        else:
            faces.append(((a, c, b), material, swatch))
            faces.append(((a, d, c), material, swatch))

    for pole, ring_index, neighbour in ((start_pole, 0, 1), (end_pole, len(rings) - 1, len(rings) - 2)):
        if pole is None:
            continue
        p = len(points)
        points.append(pole)
        hint = sub(pole, centres[ring_index])
        if length(hint) < 1e-6:
            hint = sub(centres[ring_index], centres[neighbour])
        fan = [((p, gid(ring_index, j), gid(ring_index, j + 1)), hint) for j in range(count)]
        keep_fan = vote(fan)
        for j in range(count):
            a, b = gid(ring_index, j), gid(ring_index, j + 1)
            centre = scale(add(add(points[a], points[b]), pole), 1.0 / 3.0)
            material, swatch = paint(centre, 2.0 * math.pi * (j + 0.5) / count)
            faces.append(((p, a, b) if keep_fan else (p, b, a), material, swatch))

    normals = [(0.0, 0.0, 0.0)] * len(points)
    for (a, b, c), _, _ in faces:
        n = cross(sub(points[b], points[a]), sub(points[c], points[a]))
        for index in (a, b, c):
            normals[index] = add(normals[index], n)
    remap = {}
    for (a, b, c), material, swatch in faces:
        uv = swatch_uv(swatch)
        ids = []
        for index in (a, b, c):
            key = (index, material, swatch)
            if key not in remap:
                remap[key] = mesh.add_vertex(points[index], normalize(normals[index]), uv)
            ids.append(remap[key])
        mesh.add_triangle(material, *ids)


def ring_sum(ring):
    total = (0.0, 0.0, 0.0)
    for p in ring:
        total = add(total, p)
    return total


def section_offset(theta, ap, an, bp, bn, n):
    """The point of a superellipse cross-section at angle theta: (along u, along v). ap/an are the
    radii on the +u/-u side, bp/bn on the +v/-v side; n is 2 for an ellipse, more for squarer."""
    c, s = math.cos(theta), math.sin(theta)
    e = 2.0 / n
    cu = math.copysign(abs(c) ** e, c)
    sv = math.copysign(abs(s) ** e, s)
    return (cu * (ap if c >= 0.0 else an), sv * (bp if s >= 0.0 else bn))


class Section:
    """A cross-section of a loft: its centre and radii (see section_offset)."""

    def __init__(self, centre, ap, an=None, bp=None, bn=None, n=2.0):
        self.centre = centre
        self.ap = ap
        self.an = ap if an is None else an
        self.bp = ap if bp is None else bp
        self.bn = self.bp if bn is None else bn
        self.n = n

    def scaled(self, s, centre):
        return Section(centre, self.ap * s, self.an * s, self.bp * s, self.bn * s, self.n)

    def grown(self, extra):
        return Section(self.centre, self.ap + extra, self.an + extra, self.bp + extra, self.bn + extra, self.n)

    def point(self, theta, u, v, extra=0.0):
        a, b = section_offset(theta, self.ap + extra, self.an + extra, self.bp + extra, self.bn + extra, self.n)
        return add(self.centre, add(scale(u, a), scale(v, b)))


def blend_sections(sections, key, value):
    """The section at value along the loft axis (key(section) gives each one's position), blended linearly."""
    if value <= key(sections[0]):
        return sections[0]
    for s0, s1 in zip(sections, sections[1:]):
        k0, k1 = key(s0), key(s1)
        if value <= k1:
            t = (value - k0) / (k1 - k0) if k1 > k0 else 0.0
            return Section(lerp(s0.centre, s1.centre, t), s0.ap + (s1.ap - s0.ap) * t, s0.an + (s1.an - s0.an) * t,
                           s0.bp + (s1.bp - s0.bp) * t, s0.bn + (s1.bn - s0.bn) * t, s0.n + (s1.n - s0.n) * t)
    return sections[-1]


def loft(mesh, sections, axes, count, paint, cap_start=None, cap_end=None, cap_rings=3):
    """A surface through cross-sections. axes = (w, u, v): w along the loft (for the caps), u and v
    the sections' axes. cap_start/cap_end: None leaves that end open, 0 closes it flat, a length
    rounds it off (a hemisphere when the length is the end section's radius)."""
    w, u, v = axes
    sections = list(sections)
    start_pole = end_pole = None
    if cap_start is not None and cap_start > 0.0:
        first = sections[0]
        extra = []
        for k in range(cap_rings, 0, -1):
            angle = 0.5 * math.pi * k / (cap_rings + 1)
            extra.append(first.scaled(math.cos(angle), add(first.centre, scale(w, -math.sin(angle) * cap_start))))
        sections = extra + sections
        start_pole = add(first.centre, scale(w, -cap_start))
    elif cap_start == 0.0:
        start_pole = sections[0].centre
    if cap_end is not None and cap_end > 0.0:
        last = sections[-1]
        for k in range(1, cap_rings + 1):
            angle = 0.5 * math.pi * k / (cap_rings + 1)
            sections.append(last.scaled(math.cos(angle), add(last.centre, scale(w, math.sin(angle) * cap_end))))
        end_pole = add(last.centre, scale(w, cap_end))
    elif cap_end == 0.0:
        end_pole = sections[-1].centre
    rings = [[s.point(2.0 * math.pi * j / count, u, v) for j in range(count)] for s in sections]
    add_grid(mesh, rings, paint, start_pole, end_pole)


AXES_Z = ((0.0, 0.0, 1.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0))   # up the body: u forwards, v right
AXES_X = ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (0.0, 1.0, 0.0))   # along a limb: u the bend side, v across
AXES_Y = ((0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (1.0, 0.0, 0.0))   # sideways: u up, v forwards


def sphere_like(mesh, centre, radii, paint, rings=8, count=12, axes=AXES_Z, n=2.0):
    """A closed ellipsoid (or superellipsoid with n > 2) with radii along (w, u, v)."""
    w, u, v = axes
    sections = []
    e = 2.0 / n
    for i in range(1, rings):
        phi = math.pi * i / rings
        cz = -math.copysign(abs(math.cos(phi)) ** e, math.cos(phi))
        sz = abs(math.sin(phi)) ** e
        sections.append(Section(add(centre, scale(w, cz * radii[0])), sz * radii[1], None, sz * radii[2], None, n))
    rings_points = [[s.point(2.0 * math.pi * j / count, u, v) for j in range(count)] for s in sections]
    add_grid(mesh, rings_points, paint, add(centre, scale(w, -radii[0])), add(centre, scale(w, radii[0])))


def tube(mesh, path, radii, count, paint, cap_start=True, cap_end=True, closed_path=False, squash=1.0):
    """A tube along path with a radius at each point, framed by parallel transport. Caps are flat
    fans. closed_path joins the last point back to the first (a ring). squash flattens the section
    along the transported normal."""
    n_points = len(path)
    tangents = []
    for i in range(n_points):
        if closed_path:
            prev_p, next_p = path[(i - 1) % n_points], path[(i + 1) % n_points]
        else:
            prev_p, next_p = path[max(i - 1, 0)], path[min(i + 1, n_points - 1)]
        tangents.append(normalize(sub(next_p, prev_p)))
    helper = (0.0, 0.0, 1.0) if abs(tangents[0][2]) < 0.9 else (1.0, 0.0, 0.0)
    normal = normalize(cross(cross(tangents[0], helper), tangents[0]))
    rings = []
    for i, (point, tangent) in enumerate(zip(path, tangents)):
        normal = normalize(sub(normal, scale(tangent, dot(normal, tangent))))
        binormal = cross(tangent, normal)
        ring = []
        for j in range(count):
            angle = 2.0 * math.pi * j / count
            ring.append(add(point, add(scale(normal, math.cos(angle) * radii[i] * squash), scale(binormal, math.sin(angle) * radii[i]))))
        rings.append(ring)
    if closed_path:
        add_grid(mesh, rings, paint, wrap_rings=True)
    else:
        add_grid(mesh, rings, paint, path[0] if cap_start else None, path[-1] if cap_end else None)


def torus_path(section, theta_count, u, v, extra):
    return [section.point(2.0 * math.pi * k / theta_count, u, v, extra) for k in range(theta_count)]


def theta_near(theta, target, half_width):
    d = (theta - target + math.pi) % (2.0 * math.pi) - math.pi
    return abs(d) <= half_width


# ----------------------------------------------------------------------------------------------
# Outfits: which swatch goes where.
# ----------------------------------------------------------------------------------------------

OUTFITS = {
    'santa': {
        'skin': 'skin', 'torso': (SKIN, 'skin'), 'hips': (CLOTH, 'santa_red'),
        'harness': 'harness_black', 'harness_trim': 'harness_black', 'spreader': (GLOSS, 'gold'),
        'arm': (SKIN, 'skin'), 'hand': (CLOTH, 'glove_white'), 'leg': (SKIN, 'skin'),
        'foot': 'boot_black', 'sole': 'sole',
    },
    'wetsuit': {
        'skin': 'skin_tan', 'torso': (CLOTH, 'neoprene'), 'hips': (CLOTH, 'shorts_teal'),
        'harness': 'harness_black', 'harness_trim': 'lime', 'spreader': (CLOTH, 'harness_black'),
        'arm': (CLOTH, 'neoprene'), 'hand': (SKIN, 'skin_tan'), 'leg': (CLOTH, 'neoprene'),
        'foot': 'skin_tan', 'sole': 'skin_tan',
    },
    'robot': {
        'skin': None, 'torso': (CLOTH, 'robot_white'), 'hips': (CLOTH, 'robot_dark'),
        'harness': 'robot_orange', 'harness_trim': 'robot_dark', 'spreader': (GLOSS, 'robot_metal'),
        'arm': (CLOTH, 'robot_white'), 'hand': (GLOSS, 'robot_metal'), 'leg': (CLOTH, 'robot_white'),
        'foot': 'robot_dark', 'sole': 'robot_orange',
    },
}

# ----------------------------------------------------------------------------------------------
# Torso: chest, harness, neck and head. Origin at the pelvis; it turns with FRiderRigPose::Torso.
# ----------------------------------------------------------------------------------------------

# (height, centre forwards, front radius, back radius, half width, squareness)
TORSO_ATHLETE = [
    (0.0, 1.0, 8.5, 8.5, 10.0, 2.0),
    (7.0, 1.5, 10.6, 9.8, 12.4, 2.2),
    (15.0, 2.0, 12.2, 10.8, 14.0, 2.2),
    (23.0, 2.5, 12.8, 11.0, 14.8, 2.3),
    (31.0, 3.0, 14.0, 11.5, 16.2, 2.3),
    (38.0, 3.5, 15.0, 12.0, 17.3, 2.4),
    (44.0, 3.5, 14.6, 12.0, 17.6, 2.4),
    (49.0, 3.0, 12.6, 11.2, 16.6, 2.4),
    (53.5, 3.0, 9.8, 9.6, 13.0, 2.2),
    (57.0, 3.5, 7.0, 7.0, 8.2, 2.0),
]
TORSO_SANTA = [
    (0.0, 1.0, 8.5, 8.5, 10.0, 2.0),
    (7.0, 1.5, 10.8, 9.8, 12.6, 2.1),
    (15.0, 2.5, 13.4, 11.0, 14.6, 2.1),
    (22.0, 4.5, 17.5, 11.2, 16.6, 2.0),
    (29.0, 6.5, 19.5, 11.5, 17.8, 2.0),
    (36.0, 5.5, 17.5, 12.0, 17.8, 2.1),
    (43.0, 4.0, 14.8, 12.0, 17.6, 2.2),
    (49.0, 3.0, 12.6, 11.2, 16.6, 2.3),
    (53.5, 3.0, 9.8, 9.6, 13.0, 2.2),
    (57.0, 3.5, 7.0, 7.0, 8.2, 2.0),
]


def make_sections_z(table, origin=(0.0, 0.0, 0.0)):
    return [Section((origin[0] + xc, origin[1], origin[2] + z), ap, an, b, b, n) for z, xc, ap, an, b, n in table]


def torso_section_at(sections, z):
    return blend_sections(sections, lambda s: s.centre[2], z)


HEAD_CENTRE = (7.5, 0.0, 74.0)
HEAD_SCALE = 1.22               # the head grows by this about HEAD_PIVOT, the top of the neck: a cartoon's big head
HEAD_PIVOT = (6.4, 0.0, 64.0)
# (height above the head's centre, centre forwards, face radius, back radius, half width, squareness).
# Rounder than life, with full cheeks.
HEAD = [
    (-12.0, 2.6, 3.2, 3.6, 4.2, 2.0),
    (-9.5, 1.8, 6.5, 6.8, 7.0, 2.0),
    (-6.0, 0.8, 8.5, 8.6, 8.4, 2.1),
    (-2.0, 0.2, 9.3, 9.5, 9.0, 2.2),
    (2.0, -0.2, 9.5, 9.9, 9.2, 2.2),
    (5.5, -0.6, 8.9, 9.8, 9.0, 2.2),
    (8.5, -1.0, 7.2, 8.8, 7.9, 2.1),
    (10.8, -1.4, 4.5, 5.8, 5.1, 2.0),
]
HEAD_SECTIONS = make_sections_z(HEAD, HEAD_CENTRE)


def head_point(z, theta, extra=0.0):
    """A point on the head's surface (or extra cm out from it) at height z above the head's centre."""
    return torso_section_at(HEAD_SECTIONS, HEAD_CENTRE[2] + z).point(theta, AXES_Z[1], AXES_Z[2], extra)


def head_front(z, y):
    """How far forwards the face is at height z and y across (torso frame)."""
    section = torso_section_at(HEAD_SECTIONS, HEAD_CENTRE[2] + z)
    t = min(abs(y) / section.bp, 0.999)
    return section.centre[0] + section.ap * (1.0 - t ** section.n) ** (1.0 / section.n)


def face_point(z, y, out=0.0):
    """A point on the face at height z above the head's centre and y across, out cm proud of the skin."""
    return (head_front(z, y) + out, y, HEAD_CENTRE[2] + z)


def surface_axes(point_at, z, y):
    """(normal, up, across) of a face surface z -> point_at(z, y) at that point: the axes to lay a
    feature flat on it (sphere_like's w, u, v)."""
    e = 0.3
    dy = sub(point_at(z, y + e), point_at(z, y - e))
    dz = sub(point_at(z + e, y), point_at(z - e, y))
    n = normalize(cross(dy, dz))
    up = normalize(sub(dz, scale(n, dot(dz, n))))
    return (n, up, cross(n, up))


def build_eye(mesh, side, z=1.7, y=3.9, height=2.5, width=2.0, pupil=1.3):
    """A cartoon eye lying on the face: the white, a big dark pupil and a catchlight. Big enough to read from the chase camera."""
    centre = face_point(z, side * y, -0.35)
    axes = surface_axes(face_point, z, side * y)
    n, up, across = axes
    sphere_like(mesh, centre, (0.9, height, width), solid(CLOTH, 'eye_white'), rings=5, count=10, axes=axes)
    pupil_centre = add(add(centre, scale(n, 0.55)), scale(up, -0.2))
    sphere_like(mesh, pupil_centre, (0.5, pupil * 1.1, pupil), solid(CLOTH, 'eye'), rings=4, count=8, axes=axes)
    light = add(add(pupil_centre, scale(n, 0.4)), add(scale(across, 0.45), scale(up, 0.5)))
    sphere_like(mesh, light, (0.2, 0.42, 0.42), solid(CLOTH, 'eye_white'), rings=3, count=6, axes=axes)


def build_smile(mesh, point_at, z, half_width, rise, radius, paint, points=7, sides=6):
    """A smile: a line along the surface, its corners turned up by rise."""
    path, radii = [], []
    for k in range(points):
        t = -1.0 + 2.0 * k / (points - 1)
        path.append(point_at(z + rise * t * t, half_width * t))
        radii.append(radius * (0.55 if abs(t) > 0.99 else 1.0))
    tube(mesh, path, radii, sides, paint)


def build_head(mesh, variant):
    outfit = OUTFITS[variant]
    if variant == 'robot':
        build_robot_head(mesh)
        return
    skin = outfit['skin']
    loft(mesh, HEAD_SECTIONS, AXES_Z, 22, solid(SKIN, skin), cap_start=1.0, cap_end=1.6, cap_rings=2)
    hz = HEAD_CENTRE[2]
    hx = HEAD_CENTRE[0]
    # A round button nose and the ears.
    nose_swatch = 'skin_rosy' if variant == 'santa' else skin
    nose_r = 2.3 if variant == 'santa' else 1.9
    sphere_like(mesh, (head_front(-1.6, 0.0) + 0.5, 0.0, hz - 1.6), (nose_r * 0.95, nose_r, nose_r), solid(SKIN, nose_swatch), rings=6, count=10)
    for side in (-1.0, 1.0):
        sphere_like(mesh, (hx - 1.4, side * 8.9, hz + 0.3), (3.4, 2.4, 1.2), solid(SKIN, skin), rings=5, count=8)
    if variant == 'santa':
        build_santa_head(mesh)
    else:
        build_wetsuit_head(mesh)


def build_santa_head(mesh):
    hx, hz = HEAD_CENTRE[0], HEAD_CENTRE[2]
    for side in (-1.0, 1.0):
        build_eye(mesh, side)
        # Bushy brows, lifted at the outer ends: a kind face.
        tube(mesh, [face_point(4.7, side * 1.6, 0.2), face_point(5.4, side * 3.9, 0.4), face_point(4.9, side * 6.2, 0.0)],
             [0.8, 1.05, 0.7], 6, solid(CLOTH, 'beard'))
        # Apple cheeks.
        sphere_like(mesh, face_point(-2.6, side * 5.3, -1.3), (1.9, 2.1, 2.2), solid(SKIN, 'skin_rosy'), rings=5, count=8)
    # Beard: a full chin and jaw, a point below, and the moustache over a smiling mouth.
    sphere_like(mesh, (hx + 3.2, 0.0, hz - 9.4), (9.0, 7.4, 9.9), solid(CLOTH, 'beard'), rings=7, count=12)
    sphere_like(mesh, (hx + 5.0, 0.0, hz - 15.5), (6.5, 5.6, 6.8), solid(CLOTH, 'beard'), rings=6, count=10)
    sphere_like(mesh, (hx + 10.1, 0.0, hz - 6.9), (1.5, 1.0, 2.5), solid(CLOTH, 'mouth'), rings=4, count=8)
    for side in (-1.0, 1.0):
        mx = head_front(-4.0, 2.0)
        tube(mesh, [(mx + 1.2, side * 0.4, hz - 4.0), (mx + 1.3, side * 2.8, hz - 4.5), (mx + 0.2, side * 5.2, hz - 5.4), (mx - 1.6, side * 6.9, hz - 5.0)],
             [1.4, 1.9, 1.4, 0.7], 7, solid(CLOTH, 'beard'))
    # White hair at the back under the hat.
    sphere_like(mesh, (hx - 4.6, 0.0, hz + 0.5), (6.0, 6.8, 9.5), solid(CLOTH, 'beard'), rings=6, count=10)
    # The hat: a band of fur, the crown, and the tip flopping back with its pom-pom.
    band = torso_section_at(HEAD_SECTIONS, hz + 5.9)
    tube(mesh, torus_path(band, 18, AXES_Z[1], AXES_Z[2], 1.2), [2.1] * 18, 7, solid(CLOTH, 'fur_white'), closed_path=True)
    crown = [band.grown(0.6)]
    for z, grow in ((8.0, 1.0), (10.5, 1.2), (12.5, 0.4)):
        s = torso_section_at(HEAD_SECTIONS, hz + min(z, 10.8)).grown(grow)
        crown.append(Section((s.centre[0], 0.0, hz + z), s.ap, s.an, s.bp, s.bn, 2.0))
    loft(mesh, crown, AXES_Z, 16, solid(CLOTH, 'santa_red'), cap_end=2.5, cap_rings=2)
    tip = [(hx - 2.0, 0.0, hz + 12.0), (hx - 4.0, 1.0, hz + 15.5), (hx - 8.5, 2.6, hz + 17.8), (hx - 14.0, 4.4, hz + 17.0),
           (hx - 18.0, 5.6, hz + 13.8), (hx - 19.5, 6.0, hz + 11.0)]
    tube(mesh, tip, [6.6, 5.0, 3.8, 2.6, 1.7, 1.1], 10, solid(CLOTH, 'santa_red'))
    sphere_like(mesh, (hx - 19.8, 6.1, hz + 9.7), (3.0, 3.0, 3.0), solid(CLOTH, 'fur_white'), rings=6, count=10)


def build_wetsuit_head(mesh):
    hx, hz = HEAD_CENTRE[0], HEAD_CENTRE[2]
    # A wide grin: the teeth, and the lip's line curling up round them.
    sphere_like(mesh, face_point(-5.6, 0.0, -0.45), (0.8, 1.25, 3.0), solid(CLOTH, 'eye_white'), rings=4, count=10, axes=AXES_X)
    build_smile(mesh, lambda z, y: face_point(z, y, 0.1), -7.0, 4.0, 2.2, 0.5, solid(CLOTH, 'mouth'))
    # Hair showing under the helmet at the nape.
    sphere_like(mesh, (hx - 5.2, 0.0, hz - 4.6), (5.4, 5.6, 8.8), solid(CLOTH, 'hair_brown'), rings=6, count=10)
    # Helmet: a dome over the head down to the brow at the front and over the ears at the sides.
    centre = (hx - 0.8, 0.0, hz + 2.0)
    radii_front, radii_back, radii_side, radii_up = 11.0, 11.8, 10.9, 12.4
    count = 24
    rows = 8

    def rim_z(theta):
        return 5.6 - 9.5 * smoothstep(0.15 * math.pi, 0.48 * math.pi, abs((theta + math.pi) % (2.0 * math.pi) - math.pi))

    rings = []
    for r in range(1, rows + 1):
        ring = []
        for j in range(count):
            theta = 2.0 * math.pi * j / count
            phi_rim = math.acos(max(-1.0, min(1.0, (rim_z(theta) - 2.0) / radii_up)))
            phi = phi_rim * r / rows
            c = math.cos(theta)
            radial = math.sin(phi) * (radii_front if c >= 0.0 else radii_back)
            ring.append((centre[0] + radial * c, centre[1] + math.sin(phi) * radii_side * math.sin(theta), centre[2] + math.cos(phi) * radii_up))
        rings.append(ring)
    # The rim turns in.
    rings.append([lerp(p, (centre[0], 0.0, p[2]), 0.12) for p in rings[-1]])

    def helmet_paint(point, theta):
        if theta_near(theta, 0.0, 0.22) or theta_near(theta, math.pi, 0.22):
            return (CLOTH, 'lime')
        return (CLOTH, 'helmet_white')
    add_grid(mesh, rings, helmet_paint, start_pole=(centre[0], 0.0, centre[2] + radii_up))
    # Sport sunglasses: a wrap-round lens over the eyes and arms back to the ears.
    lens_rows = []
    thetas = [math.radians(-78.0 + 156.0 * k / 16) for k in range(17)]
    for z, extra in ((-0.6, 0.6), (-0.6, 1.3), (3.3, 1.4), (3.3, 0.7)):
        lens_rows.append([head_point(z, theta, extra) for theta in thetas])
    # add_grid closes rings round; build the strip as quads by hand with an open ring.
    add_strip(mesh, lens_rows, lambda point, theta: (GLOSS, 'lens_mirror') if abs(point[1]) < 7.2 and abs(point[1]) > 0.7 else (CLOTH, 'frame_black'))
    for side in (-1.0, 1.0):
        start = head_point(1.4, side * math.radians(76.0), 0.9)
        tube(mesh, [start, (hx - 1.0, side * 10.0, hz + 1.6)], [0.45, 0.4], 5, solid(CLOTH, 'frame_black'))


def add_strip(mesh, rows, paint):
    """An open surface through rows of points (no wrap round): quads between consecutive rows and points."""
    positions = []
    count = len(rows[0])
    for row in rows:
        positions.extend(row)
    faces = []
    centre = scale(ring_sum(positions), 1.0 / len(positions))
    for i in range(len(rows) - 1):
        for j in range(count - 1):
            a, b, c, d = i * count + j, i * count + j + 1, (i + 1) * count + j + 1, (i + 1) * count + j
            faces.append((a, b, c, d))
    # Wind each face to point away from the strip's middle (it wraps round the face, so that is out).
    total = 0.0
    for a, b, c, d in faces:
        n = cross(sub(positions[b], positions[a]), sub(positions[c], positions[a]))
        total += dot(n, sub(positions[a], centre))
    flip = total < 0.0
    normals = [(0.0, 0.0, 0.0)] * len(positions)
    tris = []
    for a, b, c, d in faces:
        quad_centre = scale(add(add(positions[a], positions[b]), add(positions[c], positions[d])), 0.25)
        material, swatch = paint(quad_centre, 0.0)
        for t in ((a, b, c), (a, c, d)):
            t = (t[0], t[2], t[1]) if flip else t
            n = cross(sub(positions[t[1]], positions[t[0]]), sub(positions[t[2]], positions[t[0]]))
            for index in t:
                normals[index] = add(normals[index], n)
            tris.append((t, material, swatch))
    remap = {}
    for t, material, swatch in tris:
        ids = []
        for index in t:
            key = (index, material, swatch)
            if key not in remap:
                remap[key] = mesh.add_vertex(positions[index], normalize(normals[index]), swatch_uv(swatch))
            ids.append(remap[key])
        mesh.add_triangle(material, *ids)


ROBOT_HEAD_RADII = (11.0, 9.6, 8.8)   # up, forwards, across
ROBOT_HEAD_N = 3.0


def robot_head_centre():
    return (HEAD_CENTRE[0] - 0.5, 0.0, HEAD_CENTRE[2] + 0.5)


def robot_face_point(z, y, out=0.0):
    """A point on the front of the robot's head, z above its centre and y across."""
    centre = robot_head_centre()
    up, forwards, across = ROBOT_HEAD_RADII
    t = max(1.0 - abs(y / across) ** ROBOT_HEAD_N - abs(z / up) ** ROBOT_HEAD_N, 0.0)
    return (centre[0] + forwards * t ** (1.0 / ROBOT_HEAD_N) + out, y, centre[2] + z)


def build_robot_head(mesh):
    hx, hz = HEAD_CENTRE[0], HEAD_CENTRE[2]
    centre = robot_head_centre()

    def paint(point, theta):
        z = point[2] - centre[2]
        if theta_near(theta, 0.0, 1.2) and -5.6 <= z <= 5.6:
            return (GLOSS, 'robot_visor')
        if z < -7.0:
            return (GLOSS, 'robot_metal')
        return (CLOTH, 'robot_white')
    sphere_like(mesh, centre, ROBOT_HEAD_RADII, paint, rings=12, count=24, n=ROBOT_HEAD_N)
    # The face on the visor: two glowing eyes and a smile.
    for side in (-1.0, 1.0):
        axes = surface_axes(robot_face_point, 1.6, side * 3.5)
        sphere_like(mesh, robot_face_point(1.6, side * 3.5, -0.1), (0.5, 2.2, 1.5), solid(GLOW, 'robot_glow'), rings=5, count=10, axes=axes)
    build_smile(mesh, lambda z, y: robot_face_point(z, y, 0.05), -3.4, 3.2, 1.3, 0.42, solid(GLOW, 'robot_glow'))
    for side in (-1.0, 1.0):
        tube(mesh, [(hx - 1.0, side * 8.2, hz + 0.5), (hx - 1.0, side * 10.4, hz + 0.5)], [3.4, 3.0], 12, solid(GLOSS, 'robot_metal'))
        sphere_like(mesh, (hx - 1.0, side * 10.5, hz + 0.5), (0.8, 2.0, 2.0), solid(GLOW, 'robot_glow'), rings=4, count=12, axes=AXES_Y)
    tube(mesh, [(hx - 4.0, 3.5, hz + 9.5), (hx - 5.0, 4.5, hz + 16.0)], [0.6, 0.4], 6, solid(GLOSS, 'robot_metal'))
    sphere_like(mesh, (hx - 5.0, 4.5, hz + 16.6), (1.2, 1.2, 1.2), solid(GLOW, 'robot_orange'), rings=4, count=8)


def build_harness(mesh, variant, sections):
    """A waist harness round the body below the chest, its spreader bar and the hook the lines pull on."""
    outfit = OUTFITS[variant]
    count = 32

    def z_bottom(theta):
        return 12.0 - 4.0 * (1.0 - math.cos(theta)) * 0.5

    def z_top(theta):
        return 20.0 + 6.0 * (1.0 - math.cos(theta)) * 0.5

    rows = []
    for z_of, extra, inset in ((z_bottom, 0.1, 0.0), (z_bottom, 1.9, 0.4), (z_top, 1.9, -0.4), (z_top, 0.1, 0.0)):
        row = []
        for j in range(count):
            theta = 2.0 * math.pi * j / count
            z = z_of(theta) + inset
            row.append(torso_section_at(sections, z).point(theta, AXES_Z[1], AXES_Z[2], extra))
        rows.append(row)

    def harness_paint(point, theta):
        # A lighter back plate, where the harness is tallest.
        if theta_near(theta, math.pi, 0.6) and 13.0 < point[2] < 24.0:
            return (CLOTH, 'webbing_grey')
        return (CLOTH, outfit['harness'])
    add_grid(mesh, rows, harness_paint)
    # Trim stripes along the top and bottom edges of the outer face.
    for z_of, sign in ((z_bottom, 1.0), (z_top, -1.0)):
        path = []
        for j in range(count):
            theta = 2.0 * math.pi * j / count
            z = z_of(theta) + sign * 1.1
            path.append(torso_section_at(sections, z).point(theta, AXES_Z[1], AXES_Z[2], 2.0))
        tube(mesh, path, [0.55] * count, 5, solid(CLOTH, outfit['harness_trim']), closed_path=True)
    # Spreader bar across the front, and the hook.
    front = torso_section_at(sections, 16.0)
    bar_x = front.centre[0] + front.ap + 2.6
    material, swatch = outfit['spreader']
    tube(mesh, [(bar_x - 3.0, -11.5, 16.0), (bar_x, -7.0, 16.0), (bar_x + 0.4, 0.0, 16.0), (bar_x, 7.0, 16.0), (bar_x - 3.0, 11.5, 16.0)],
         [1.5, 1.8, 1.8, 1.8, 1.5], 10, solid(material, swatch))
    # Webbing from each end of the spreader bar back round the sides, and the grab handle on the back.
    for side in (-1.0, 1.0):
        anchor = torso_section_at(sections, 16.5).point(side * math.radians(96.0), AXES_Z[1], AXES_Z[2], 2.3)
        tube(mesh, [(bar_x - 3.2, side * 11.2, 16.0), lerp((bar_x - 3.2, side * 11.2, 16.0), anchor, 0.5), anchor], [1.5, 1.6, 1.6], 6,
             solid(CLOTH, 'webbing_grey'), cap_start=False, squash=0.35)
        sphere_like(mesh, (bar_x - 2.6, side * 11.6, 16.0), (2.0, 1.2, 1.5), solid(GLOSS, 'chrome'), rings=4, count=6)
    back = [torso_section_at(sections, z).point(math.pi, AXES_Z[1], AXES_Z[2], extra) for z, extra in ((15.0, 1.6), (16.5, 4.2), (20.5, 4.2), (22.0, 1.6))]
    tube(mesh, back, [0.75] * 4, 5, solid(CLOTH, outfit['harness_trim'] if variant != 'santa' else 'santa_red'))
    hx, _, hz = HARNESS_HOOK
    hook = [(bar_x, 0.0, hz - 1.0), (hx - 0.5, 0.0, hz - 2.4), (hx + 1.0, 0.0, hz - 2.2), (hx + 1.9, 0.0, hz - 0.4),
            (hx + 1.8, 0.0, hz + 1.8), (hx + 1.0, 0.0, hz + 3.2)]
    tube(mesh, hook, [1.2, 1.1, 1.0, 1.0, 0.9, 0.8], 8, solid(GLOSS, 'chrome'))


def build_torso(variant):
    """The chest, harness, neck and head: everything above the hips that is not an arm."""
    mesh = RiderMesh()
    outfit = OUTFITS[variant]
    table = TORSO_SANTA if variant == 'santa' else TORSO_ATHLETE
    sections = make_sections_z(table)
    material, swatch = outfit['torso']

    if variant == 'santa':
        def paint(point, theta):
            return (SKIN, 'skin')
    elif variant == 'wetsuit':
        def paint(point, theta):
            # Side panels in a lighter neoprene, and the back zip's line.
            if sides_stripe(theta, 0.4):
                return (CLOTH, 'neoprene_grey')
            if theta_near(theta, math.pi, 0.14) and point[2] > 26.0:
                return (CLOTH, 'seam')
            return (CLOTH, 'neoprene')
    else:
        def paint(point, theta):
            z = point[2]
            if theta_near(theta, 0.5 * math.pi, 0.45) or theta_near(theta, -0.5 * math.pi, 0.45):
                return (CLOTH, 'robot_dark')
            if 6.0 < z < 30.0 and int(z / 4.0) % 2 == 1:
                return (CLOTH, 'robot_dark')
            return (CLOTH, 'robot_white')
    hips_colour = OUTFITS[variant]['hips']
    chest_paint = paint
    loft(mesh, sections, AXES_Z, 24, lambda point, theta: hips_colour if point[2] < 12.5 else chest_paint(point, theta),
         cap_start=6.0, cap_end=2.0, cap_rings=3)

    # Shoulders: a deltoid over each arm's joint, so the arm's own round end tucks under it.
    sx, sy, sz = SHOULDER
    for side in (-1.0, 1.0):
        delt_paint = paint if variant != 'wetsuit' else solid(CLOTH, 'neoprene_grey')
        if variant == 'robot':
            delt_paint = solid(GLOSS, 'robot_metal')
        sphere_like(mesh, (sx - 0.5, side * (sy - 2.4), sz - 1.0), (7.6, 6.6, 6.6), delt_paint, rings=8, count=12)
        # Trapezius slope from the neck to the shoulder.
        tube(mesh, [(sx - 1.0, side * 5.0, sz + 4.0), (sx - 1.5, side * 12.0, sz + 2.0), (sx - 1.0, side * (sy - 3.0), sz)],
             [4.5, 4.2, 4.6], 10, delt_paint if variant == 'robot' else (solid(CLOTH, 'neoprene') if variant == 'wetsuit' else paint), cap_start=False)
    # Pecs and the six-pack for the athletes; Santa has his belly.
    if variant == 'wetsuit':
        build_vest(mesh, sections)
    if variant == 'robot':
        front = torso_section_at(sections, 40.0)
        fx = front.centre[0] + front.ap
        sphere_like(mesh, (fx - 0.2, 0.0, 40.0), (3.4, 0.9, 3.4), solid(GLOW, 'robot_glow'), rings=6, count=12, axes=AXES_X)
        tube(mesh, [(fx - 0.3, 3.9 * math.sin(a), 40.0 + 3.9 * math.cos(a)) for a in [2.0 * math.pi * k / 16 for k in range(16)]],
             [0.7] * 16, 6, solid(GLOSS, 'robot_metal'), closed_path=True)

    # Neck.
    neck_material = (CLOTH, 'robot_dark') if variant == 'robot' else (SKIN, outfit['skin'])
    loft(mesh, [Section((4.0, 0.0, 54.0), 5.2, 5.2, 5.0, 5.0), Section((5.2, 0.0, 62.0), 4.4, 4.6, 4.3, 4.3), Section((6.4, 0.0, 68.0), 4.3, 4.5, 4.3, 4.3)],
          AXES_Z, 14, solid(*neck_material))
    if variant == 'wetsuit':
        # The suit's collar.
        loft(mesh, [Section((4.2, 0.0, 55.5), 6.2, 6.2, 6.0, 6.0), Section((4.6, 0.0, 58.5), 5.4, 5.6, 5.2, 5.2)], AXES_Z, 14, solid(CLOTH, 'neoprene'))
        # The back zip's pull cord.
        tube(mesh, [(-7.4, 0.0, 53.0), (-9.6, 0.4, 47.0), (-10.4, 0.8, 40.0)], [0.45, 0.45, 0.45], 5, solid(CLOTH, 'lime'))
    # The head, a touch big for the body (a cartoon's proportions), grown from the top of the neck.
    head = RiderMesh()
    build_head(head, variant)
    head.positions = [add(HEAD_PIVOT, scale(sub(p, HEAD_PIVOT), HEAD_SCALE)) for p in head.positions]
    mesh.extend(head)
    build_harness(mesh, variant, sections)
    return mesh


def build_vest(mesh, sections):
    """The wetsuit rider's impact vest: a padded coral shell over the chest with darker sides and a zip."""
    rings = []
    heights = [22.5, 23.5, 30.0, 37.0, 44.0, 48.5, 49.5]
    count = 24
    for z in heights:
        extra = 0.3 if z in (heights[0], heights[-1]) else 1.6
        s = torso_section_at(sections, z)
        rings.append([s.point(2.0 * math.pi * j / count, AXES_Z[1], AXES_Z[2], extra) for j in range(count)])

    def paint(point, theta):
        if theta_near(theta, 0.5 * math.pi, 0.4) or theta_near(theta, -0.5 * math.pi, 0.4):
            return (CLOTH, 'neoprene_grey')
        return (CLOTH, 'vest_coral')
    add_grid(mesh, rings, paint)
    # The zip down the front, with its puller at the top.
    zip_line = [torso_section_at(sections, z).point(0.0, AXES_Z[1], AXES_Z[2], 1.75) for z in (24.0, 30.0, 37.0, 44.0, 48.0)]
    tube(mesh, zip_line, [0.5] * 5, 5, solid(CLOTH, 'shorts_white'))
    sphere_like(mesh, add(zip_line[-1], (0.5, 0.0, -1.0)), (1.4, 0.6, 0.8), solid(GLOSS, 'chrome'), rings=4, count=6)


# ----------------------------------------------------------------------------------------------
# Hips: the pelvis and the shorts' seat. Origin at the pelvis; it turns with FRiderRigPose::Hips,
# which the legs hang off, so the hips stay square to the thighs when the torso twists or folds.
# ----------------------------------------------------------------------------------------------

PELVIS = [
    (-11.0, -1.0, 9.0, 10.0, 11.0, 2.0),
    (-6.0, -1.0, 11.2, 12.8, 15.6, 2.2),
    (0.0, -0.5, 11.8, 12.8, 17.0, 2.3),
    (6.0, 0.0, 11.6, 11.6, 15.8, 2.3),
    (11.0, 0.5, 10.6, 10.2, 13.2, 2.2),
]


def build_hips(variant):
    mesh = RiderMesh()
    sections = make_sections_z(PELVIS)
    material, swatch = OUTFITS[variant]['hips']
    if variant == 'robot':
        def paint(point, theta):
            if theta_near(theta, 0.0, 0.8) and point[2] > -7.0:
                return (CLOTH, 'robot_white')
            return (CLOTH, 'robot_dark')
    else:
        paint = solid(material, swatch)
    loft(mesh, sections, AXES_Z, 22, paint, cap_start=4.0, cap_end=3.0, cap_rings=3)
    return mesh


# ----------------------------------------------------------------------------------------------
# Limbs: each leg and each arm is one loft from the hip (shoulder) through the knee (elbow), so
# the skin bends at the joint instead of two parts meeting there. Built in the upper bone's frame:
# the bone along +X, +Z the way the joint bends (the knee's front, the elbow's point); the lower
# bone starts at the upper's length along X. Profiles: (along the limb, bend-side radius,
# other-side radius, half width).
# ----------------------------------------------------------------------------------------------

THIGH = [(0.0, 8.6, 8.6, 8.6), (6.0, 9.0, 8.4, 8.4), (14.0, 8.8, 8.2, 7.9), (24.0, 8.0, 7.4, 7.1),
         (34.0, 6.9, 6.4, 6.3), (41.0, 6.0, 5.8, 5.8), (45.0, 5.7, 5.7, 5.7)]
SHIN = [(0.0, 5.7, 5.7, 5.7), (5.0, 5.4, 6.2, 5.5), (11.0, 5.0, 7.0, 5.6), (18.0, 4.6, 6.4, 5.1),
        (26.0, 4.1, 4.8, 4.3), (34.0, 3.7, 3.9, 3.8), (39.0, 3.6, 3.7, 3.6), (42.0, 3.6, 3.6, 3.6)]
UPPER_ARM = [(0.0, 5.6, 5.6, 5.6), (5.0, 5.5, 5.6, 5.6), (12.0, 5.3, 5.8, 5.1), (19.0, 4.8, 5.0, 4.6),
             (24.0, 4.4, 4.4, 4.3), (26.5, 4.3, 4.3, 4.3)]
FOREARM = [(0.0, 4.3, 4.3, 4.3), (4.0, 4.6, 4.4, 4.7), (10.0, 4.3, 4.0, 4.4), (16.0, 3.6, 3.3, 3.8),
           (21.0, 2.9, 2.8, 3.4), (23.5, 2.9, 2.8, 3.3)]
LEG_LENGTH = THIGH_LENGTH + SHIN_LENGTH
ARM_LENGTH = UPPER_ARM_LENGTH + FOREARM_LENGTH
LIMB_THICKNESS = 1.08   # cartoon limbs: a little fuller than the profiles, softer to look at
LEG = [(x, a * LIMB_THICKNESS, b * LIMB_THICKNESS, c * LIMB_THICKNESS)
       for x, a, b, c in THIGH + [(x + THIGH_LENGTH, a, b, c) for x, a, b, c in SHIN[1:]]]
ARM = [(x, a * LIMB_THICKNESS, b * LIMB_THICKNESS, c * LIMB_THICKNESS)
       for x, a, b, c in UPPER_ARM + [(x + UPPER_ARM_LENGTH, a, b, c) for x, a, b, c in FOREARM[1:]]]
HAND_SCALE = 1.2    # cartoon hands and feet: a touch bigger than life
FOOT_SCALE = 1.12


def limb_sections(profile, grow=0.0, n=2.0):
    return [Section((x, 0.0, 0.0), ap + grow, an + grow, b + grow, b + grow, n) for x, ap, an, b in profile]


def limb_section_at(profile, x):
    return blend_sections(limb_sections(profile), lambda s: s.centre[0], x)


def jointed_sections(profile, joint, half_width=7.0, step=1.75):
    """The profile's sections plus close rings either side of the joint, so the skin bends smoothly."""
    xs = {x for x, _, _, _ in profile}
    k = int(half_width / step)
    xs.update(joint + i * step for i in range(-k, k + 1))
    return [limb_section_at(profile, x) for x in sorted(xs) if profile[0][0] <= x <= profile[-1][0]]


def sides_stripe(theta, half_width):
    return theta_near(theta, 0.5 * math.pi, half_width) or theta_near(theta, -0.5 * math.pi, half_width)


def leg_paint(variant):
    knee = THIGH_LENGTH
    if variant == 'santa':
        def santa(point, theta):
            x = point[0]
            if x > knee + 27.0:
                return (CLOTH, 'boot_black')
            # Under the shorts the leg is the shorts' colour, so no skin shows where they meet the seat.
            return (CLOTH, 'santa_red') if x < 20.0 else (SKIN, 'skin')
        return santa
    if variant == 'wetsuit':
        def paint(point, theta):
            x = point[0]
            if x < 20.0:
                return (CLOTH, 'shorts_teal')   # under the board shorts, so no suit shows where they meet the seat
            if x > knee + 38.0:
                return (SKIN, 'skin_tan')       # bare ankles and feet
            if x > knee + 34.0:
                return (CLOTH, 'lime')          # the ankle cuff
            if knee - 8.0 < x < knee + 7.0 and theta_near(theta, 0.0, 1.0):
                return (CLOTH, 'neoprene_grey')  # knee pads
            if x > knee + 8.0 and theta_near(theta, math.pi, 1.0):
                return (CLOTH, 'neoprene_grey')  # calf panels
            if sides_stripe(theta, 0.14) and x < knee - 9.0:
                return (CLOTH, 'seam')
            return (CLOTH, 'neoprene')
        return paint

    def robot(point, theta):
        x = point[0]
        if 21.0 < x < 24.0 or knee + 15.0 < x < knee + 18.0:
            return (GLOW, 'robot_glow')
        if 6.0 < x < knee - 7.0 or knee + 5.0 < x < knee + 34.0:
            return (CLOTH, 'robot_white')
        return (GLOSS, 'robot_metal')
    return robot


def build_leg(variant):
    """A whole leg from the hip to the ankle, in the thigh's frame."""
    mesh = RiderMesh()
    knee = THIGH_LENGTH
    loft(mesh, jointed_sections(LEG, knee), AXES_X, 16, leg_paint(variant), cap_start=8.6, cap_end=3.6, cap_rings=3)
    if variant in ('santa', 'wetsuit'):
        # Board shorts: a looser leg over the thigh, down to a fur hem on Santa and a white band on the wetsuit rider.
        hem = 27.0 if variant == 'santa' else 30.0
        colour = 'santa_red' if variant == 'santa' else 'shorts_teal'
        shell = [s.grown(1.5) for s in limb_sections(LEG) if s.centre[0] < hem]
        last = limb_section_at(LEG, hem).grown(2.0 if variant == 'santa' else 2.6)
        shell = [Section((-7.0, 0.0, 0.0), 6.8, 6.8, 6.8, 6.8), Section((-3.5, 0.0, 0.0), 9.2, 9.2, 9.2, 9.2)] + shell + [last]
        if variant == 'wetsuit':
            shell.insert(-1, limb_section_at(LEG, hem - 3.0).grown(2.3))
        loft(mesh, shell, AXES_X, 16, lambda point, theta: (CLOTH, 'shorts_white') if variant == 'wetsuit' and point[0] > hem - 3.0 else (CLOTH, colour))
    if variant == 'santa':
        ring = limb_section_at(LEG, hem)
        tube(mesh, torus_path(ring, 14, AXES_X[1], AXES_X[2], 1.9), [1.7] * 14, 6, solid(CLOTH, 'fur_white'), closed_path=True)
        # The boot's leg, wider than the shin, with a fur cuff on top.
        boot = [Section((knee + 27.0, 0.0, 0.0), 5.4, 5.6, 5.0), Section((knee + 34.0, 0.0, 0.0), 4.9, 5.0, 4.7),
                Section((knee + 42.0, 0.0, 0.0), 4.8, 4.8, 4.8)]
        loft(mesh, boot, AXES_X, 14, solid(CLOTH, 'boot_black'))
        tube(mesh, torus_path(boot[0], 14, AXES_X[1], AXES_X[2], 0.9), [2.0] * 14, 6, solid(CLOTH, 'fur_white'), closed_path=True)
    return mesh


def arm_paint(variant):
    elbow = UPPER_ARM_LENGTH
    if variant == 'santa':
        return lambda point, theta: (CLOTH, 'glove_white') if point[0] > elbow + 19.0 else (SKIN, 'skin')
    if variant == 'wetsuit':
        def paint(point, theta):
            x = point[0]
            if x > elbow + 21.5:
                return (SKIN, 'skin_tan')
            if x > elbow + 18.5:
                return (CLOTH, 'lime')
            if x > elbow + 5.0 and theta_near(theta, math.pi, 1.0):
                return (CLOTH, 'neoprene_grey')   # forearm panels
            if sides_stripe(theta, 0.14) and x < elbow - 3.0:
                return (CLOTH, 'seam')
            return (CLOTH, 'neoprene')
        return paint

    def robot(point, theta):
        x = point[0]
        if 12.0 < x < 14.5 or elbow + 8.0 < x < elbow + 10.5:
            return (GLOW, 'robot_glow')
        if 5.0 < x < elbow - 4.5 or elbow + 3.0 < x < elbow + 18.0:
            return (CLOTH, 'robot_white')
        return (GLOSS, 'robot_metal')
    return robot


# Where the right hand holds the bar when riding, from the pelvis in the torso's frame: half a metre up the
# lines from the harness hook, the hands AKiteRiderPawn's HandSpacingCm either side of the bar's middle.
RIDING_BAR = (50.0, 14.0, 46.0)
GRIP_RADIUS = 2.0   # the bar's grip (kite_meshes.py build_bar): the hand closes round it


def curl(mesh, axis_x, y, radius, start_deg, end_deg, thickness, half_width, paint, count=6, steps=6, n=2.4):
    """A finger wrapped round the bar: a rounded strip swept round the bar's axis, which runs along
    local Y through (axis_x, 0, 0). Angles are from +X towards +Z."""
    rings, centres, radials = [], [], []
    for k in range(steps + 1):
        a = math.radians(start_deg + (end_deg - start_deg) * k / steps)
        radial = (math.cos(a), 0.0, math.sin(a))
        taper = 0.75 if k == steps else 1.0
        centre = add((axis_x, y, 0.0), scale(radial, radius))
        section = Section(centre, thickness * taper, None, half_width * taper, None, n)
        rings.append([section.point(2.0 * math.pi * j / count, radial, (0.0, 1.0, 0.0)) for j in range(count)])
        centres.append(centre)
    tip = add(centres[-1], scale(normalize(sub(centres[-1], centres[-2])), 0.7 * thickness))
    add_grid(mesh, rings, paint, centres[0], tip)


def hand_on_bar_rotation(side):
    """The hand's frame in its forearm's, so that its grip lies along the bar when riding. The
    rider has no hand bones: the hand is part of the forearm, and the forearm's frame rolls with
    the elbow, so the grip is set for the riding stance (pose_rider, the bar where
    AKiteRiderPawn holds it) and stays within a few degrees of the bar as it sheets in and out."""
    pose, _, torso = pose_rider()
    forearm = pose['forearm_' + ('r' if side > 0.0 else 'l')][0]
    left = scale(inverse_rotate(forearm, torso[1]), -1.0)
    x = normalize(sub((1.0, 0.0, 0.0), scale(left, left[0])))
    return (x, left, cross(x, left))


def build_arm(variant, side=1.0):
    """A whole arm from the shoulder to the hand, in the upper arm's frame. The hand grips the bar,
    which runs across it (local Y) through the arm's end point, where the rig puts the hand: the
    palm behind it, the fingers over the top and round the far side, the thumb under it. side is
    +1 for the right arm, -1 for the left: the thumb is on the side of the other hand."""
    mesh = RiderMesh()
    outfit = OUTFITS[variant]
    elbow = UPPER_ARM_LENGTH
    loft(mesh, jointed_sections(ARM, elbow, half_width=6.0), AXES_X, 14, arm_paint(variant), cap_start=5.6, cap_end=None, cap_rings=3)
    material, swatch = outfit['hand']
    paint = solid(material, swatch)
    end = ARM_LENGTH
    h = HAND_SCALE
    finger = 1.25 * h                       # half a finger's thickness
    wrap = GRIP_RADIUS + finger + 0.05      # the fingers' centre line round the bar
    # Built round the grip point: X on from the wrist, Y along the bar towards the rider's left, Z
    # to the underside of the bar.
    hand = RiderMesh()
    tube(hand, [(-4.4 * h, 0.0, 0.0), (-2.2 * h, 0.0, -0.5)], [3.2, 3.5 * h], 10, paint, cap_start=False, cap_end=False)
    sphere_like(hand, (-2.5 * h, 0.0, -1.3 * h), (3.1 * h, 2.5 * h, 4.1 * h), paint, rings=6, count=10, axes=AXES_X, n=2.6)
    if variant == 'santa':
        # A mitten: the four fingers as one.
        curl(hand, 0.0, -0.4 * side, wrap, 205.0, 425.0, finger, 3.4 * h, paint, count=10, steps=7, n=3.0)
    else:
        for k in range(4):
            y = (-3.15 + 2.1 * k) * h - 0.4 * side
            reach = 425.0 - 12.0 * abs(k - 1.5)
            curl(hand, 0.0, y, wrap, 205.0, reach, finger * (0.95 if k in (0, 3) else 1.0), 0.98 * h, paint)
    # The thumb, under the bar on the side of the other hand.
    curl(hand, 0.0, side * 4.3 * h, wrap + 0.1, 158.0, 48.0, finger * 1.05, 1.15 * h, paint, steps=5)
    mesh.extend(hand, hand_on_bar_rotation(side), (end, 0.0, 0.0))
    if variant == 'santa':
        cuff = limb_section_at(ARM, elbow + 19.5)
        tube(mesh, torus_path(cuff, 12, AXES_X[1], AXES_X[2], 0.7), [1.3] * 12, 6, solid(CLOTH, 'fur_white'), closed_path=True)
    if variant == 'robot':
        # A wrist joint ring.
        ring = limb_section_at(ARM, elbow + 22.0)
        tube(mesh, torus_path(ring, 10, AXES_X[1], AXES_X[2], 0.4), [0.8] * 10, 5, solid(CLOTH, 'robot_orange'), closed_path=True)
    return mesh


# Foot: (along the foot, centre height, top radius, bottom radius, half width, squareness). The
# bottom of every section is on the sole, ANKLE_HEIGHT below the ankle.
FOOT = [(-6.0, -3.6, 3.0, 3.4, 3.4, 2.4), (-4.0, -2.4, 4.6, 4.6, 4.0, 2.6), (0.0, -1.8, 4.4, 5.2, 4.4, 2.6),
        (5.0, -2.8, 3.4, 4.2, 4.6, 2.8), (10.0, -3.7, 2.3, 3.3, 4.9, 3.0), (15.0, -4.4, 1.7, 2.6, 5.1, 3.0),
        (19.0, -4.9, 1.4, 2.1, 4.6, 2.6)]


def build_foot(variant, side=1.0):
    """A foot standing in its strap: flat on the deck, the toes across the board. Origin at the
    ankle. side is +1 for the right foot, -1 for the left: the big toe is on the other foot's side."""
    mesh = RiderMesh()
    outfit = OUTFITS[variant]
    grow = 0.6 if variant == 'santa' else 0.0
    f = FOOT_SCALE
    sections = [Section((x * f, 0.0, zc + grow * 0.5), top + grow * 0.5, bottom + grow * 0.5, (b + grow) * f, (b + grow) * f, n)
                for x, zc, top, bottom, b, n in FOOT]
    sole_z = -ANKLE_HEIGHT + 0.9
    material = SKIN if variant == 'wetsuit' else CLOTH

    def paint(point, theta):
        if point[2] < sole_z:
            return (material, outfit['sole'])
        if variant == 'robot' and point[2] > -3.0 and point[0] > 2.0:
            return (CLOTH, 'robot_white')
        return (material, outfit['foot'])
    axes = ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (0.0, 1.0, 0.0))
    loft(mesh, sections, axes, 16, paint, cap_start=1.8, cap_end=2.2, cap_rings=2)
    if variant == 'santa':
        # The boot's ankle, up into the boot leg on the shin.
        loft(mesh, [Section((-0.6, 0.0, -3.0), 5.0, 5.2, 4.8), Section((-0.4, 0.0, 4.0), 4.9, 5.1, 4.8)], AXES_Z, 14, solid(CLOTH, 'boot_black'), cap_end=0.0)
    if variant == 'wetsuit':
        # Bare feet: five toes, the big one on the inside.
        for k, radius in enumerate((1.75, 1.35, 1.25, 1.15, 1.05)):
            y = -side * (3.6 - 1.85 * k) * f
            x = (20.3 - 0.55 * k * k * 0.5) * f
            sphere_like(mesh, (x, y, -ANKLE_HEIGHT + radius * 0.95), (radius * 0.9, radius * 1.25, radius), solid(SKIN, 'skin_tan'),
                        rings=4, count=6, axes=AXES_Z)
    return mesh


# ----------------------------------------------------------------------------------------------
# The skeleton. One bone per frame the rig poses (FRiderRigPose), parents before children, named
# as RiderRig::BoneName gives them. The skin is bound in a fixed pose, the bind pose, which
# RiderRig::BindPartTransforms gives too: change the two together.
# ----------------------------------------------------------------------------------------------

BONES = (
    ('root', None), ('pelvis', 'root'), ('spine', 'pelvis'),
    ('thigh_l', 'pelvis'), ('shin_l', 'thigh_l'), ('foot_l', 'shin_l'),
    ('thigh_r', 'pelvis'), ('shin_r', 'thigh_r'), ('foot_r', 'shin_r'),
    ('upperarm_l', 'spine'), ('forearm_l', 'upperarm_l'),
    ('upperarm_r', 'spine'), ('forearm_r', 'upperarm_r'),
)
BONE_INDEX = {name: index for index, (name, _) in enumerate(BONES)}
SIDES = (('l', -1.0), ('r', 1.0))   # the rig's index 0 is the rider's left, on -Y

BIND_PELVIS_HEIGHT = 94.0                 # legs straight down, so the ankles are AnkleHeightCm up
BIND_ARM_DIRECTION = (0.5, 0.25, -0.83)   # forwards, out (times the side) and down
BIND_ELBOW_POLE = (0.0, 0.6, -1.0)        # the elbow's point down and out, as on the bar


def bind_frames():
    """{bone: (rotation, origin)}: each bone's part frame in the bind pose (RiderRig::BindPartTransforms)."""
    pelvis = (0.0, 0.0, BIND_PELVIS_HEIGHT)
    frames = {'root': (IDENTITY, (0.0, 0.0, 0.0)), 'pelvis': (IDENTITY, pelvis), 'spine': (IDENTITY, pelvis)}
    leg = make_from_xz((0.0, 0.0, -1.0), (1.0, 0.0, 0.0))
    for side, s in SIDES:
        hip = (0.0, HIP_HALF_WIDTH * s, BIND_PELVIS_HEIGHT)
        frames['thigh_' + side] = (leg, hip)
        frames['shin_' + side] = (leg, add(hip, (0.0, 0.0, -THIGH_LENGTH)))
        frames['foot_' + side] = (IDENTITY, add(hip, (0.0, 0.0, -LEG_LENGTH)))
        shoulder = add(pelvis, (SHOULDER[0], SHOULDER[1] * s, SHOULDER[2]))
        direction = normalize((BIND_ARM_DIRECTION[0], BIND_ARM_DIRECTION[1] * s, BIND_ARM_DIRECTION[2]))
        arm = make_from_xz(direction, (BIND_ELBOW_POLE[0], BIND_ELBOW_POLE[1] * s, BIND_ELBOW_POLE[2]))
        frames['upperarm_' + side] = (arm, shoulder)
        frames['forearm_' + side] = (arm, add(shoulder, scale(direction, UPPER_ARM_LENGTH)))
    return frames


def blend(weights, take, bone):
    """Moves the fraction take of every other weight onto bone."""
    out = {b: w * (1.0 - take) for b, w in weights.items()}
    out[bone] = out.get(bone, 0.0) + take
    return out


def trunk_weights(z):
    """Above the waist the spine, below it the pelvis, blended across the belly so a twist or a
    fold over the hips turns the waist gradually."""
    spine = smoothstep(3.0, 15.0, z)
    return {'spine': spine, 'pelvis': 1.0 - spine}


def torso_weights(p):
    weights = trunk_weights(p[2])
    for side, s in SIDES:
        # The deltoid goes part of the way with its arm.
        d = length(sub(p, (SHOULDER[0], SHOULDER[1] * s, SHOULDER[2])))
        if p[2] > 38.0 and p[1] * s > 8.0:
            weights = blend(weights, 0.45 * (1.0 - smoothstep(3.0, 10.0, d)), 'upperarm_' + side)
    return weights


def hips_weights(p):
    weights = trunk_weights(p[2])
    side = 'l' if p[1] < 0.0 else 'r'
    # The seat and the tops of the legs follow the thighs some of the way as they swing.
    return blend(weights, 0.45 * smoothstep(3.0, 13.0, -p[2]) * smoothstep(2.0, 9.0, abs(p[1])), 'thigh_' + side)


def leg_weights(side):
    def weights(p):
        x = p[0]
        shin = smoothstep(THIGH_LENGTH - 6.0, THIGH_LENGTH + 6.0, x)
        w = {'thigh_' + side: 1.0 - shin, 'shin_' + side: shin}
        w = blend(w, 0.6 * smoothstep(LEG_LENGTH - 5.0, LEG_LENGTH + 2.0, x), 'foot_' + side)
        return blend(w, 0.5 * (1.0 - smoothstep(-3.0, 9.0, x)), 'pelvis')
    return weights


def foot_weights(side):
    def weights(p):
        return blend({'foot_' + side: 1.0}, 0.7 * smoothstep(-1.0, 5.0, p[2]), 'shin_' + side)
    return weights


def arm_weights(side):
    def weights(p):
        x = p[0]
        fore = smoothstep(UPPER_ARM_LENGTH - 5.0, UPPER_ARM_LENGTH + 5.0, x)
        w = {'upperarm_' + side: 1.0 - fore, 'forearm_' + side: fore}
        return blend(w, 0.5 * (1.0 - smoothstep(-3.0, 8.0, x)), 'spine')
    return weights


class SkinnedRider:
    """The rider as one mesh in the bind pose, with each vertex's bone weights."""

    def __init__(self):
        self.mesh = RiderMesh()
        self.weights = []   # per vertex: ((bone index, weight), ...) summing to 1, at most 4

    def add(self, piece, bone, weight_fn):
        rotation, origin = bind_frames()[bone]
        self.mesh.extend(piece, rotation, origin)
        for p in piece.positions:
            w = sorted(((BONE_INDEX[b], v) for b, v in weight_fn(p).items() if v > 1e-4), key=lambda bw: -bw[1])[:4]
            total = sum(v for _, v in w)
            self.weights.append(tuple((b, v / total) for b, v in w))


def build_skinned_rider(variant):
    rider = SkinnedRider()
    rider.add(build_torso(variant), 'spine', torso_weights)
    rider.add(build_hips(variant), 'pelvis', hips_weights)
    leg = build_leg(variant)
    for side, s in SIDES:
        rider.add(leg, 'thigh_' + side, leg_weights(side))
        rider.add(build_arm(variant, s), 'upperarm_' + side, arm_weights(side))
        rider.add(build_foot(variant, s), 'foot_' + side, foot_weights(side))
    return rider


def inverse_rotate(m, v):
    return (dot(v, m[0]), dot(v, m[1]), dot(v, m[2]))


def skin_to_pose(rider, frames):
    """The rider's mesh posed: frames {bone: (rotation, origin)} are the part frames to put each
    bone's skin on (linear blend skinning, as the GPU does it)."""
    bind = bind_frames()
    out = RiderMesh()
    out.uvs = list(rider.mesh.uvs)
    out.triangles = {m: list(t) for m, t in rider.mesh.triangles.items()}
    names = [name for name, _ in BONES]
    for p, n, weights in zip(rider.mesh.positions, rider.mesh.normals, rider.weights):
        position = (0.0, 0.0, 0.0)
        normal = (0.0, 0.0, 0.0)
        for bone, w in weights:
            name = names[bone]
            r0, o0 = bind[name]
            r1, o1 = frames[name]
            local = inverse_rotate(r0, sub(p, o0))
            position = add(position, scale(add(o1, rotate(r1, local)), w))
            normal = add(normal, scale(rotate(r1, inverse_rotate(r0, n)), w))
        out.positions.append(position)
        out.normals.append(normalize(normal))
    return out


# ----------------------------------------------------------------------------------------------
# The rig, as RiderRig.cpp solves it, to pose the gear screen's preview.
# ----------------------------------------------------------------------------------------------

def solve_two_bone(root, target, pole, upper, lower):
    to_target = sub(target, root)
    distance = length(to_target)
    direction = scale(to_target, 1.0 / distance) if distance > 1e-6 else (0.0, 0.0, -1.0)
    distance = min(max(distance, abs(upper - lower) + 1.0), (upper + lower) * 0.995)
    end = add(root, scale(direction, distance))
    along = (upper * upper - lower * lower + distance * distance) / (2.0 * distance)
    out = math.sqrt(max(upper * upper - along * along, 0.0))
    bend = normalize(sub(pole, scale(direction, dot(pole, direction))))
    return add(add(root, scale(direction, along)), scale(bend, out)), end


def pose_rider(lean_deg=10.0, crouch=0.25, bar=None):
    """Each bone's part frame in a riding stance: ({bone: (rotation, origin)}, pelvis, torso)."""
    bar = bar or RIDING_BAR
    torso = axis_rotation((0.0, 1.0, 0.0), -lean_deg)   # leaning back against the kite
    facing, right, up = torso
    height = STANDING_PELVIS_HEIGHT * (1.0 - 0.4 * crouch)
    pelvis = add((0.0, 0.0, ANKLE_HEIGHT), scale(up, height))
    pose = {'pelvis': (torso, pelvis), 'spine': (torso, pelvis),
            'root': (torso, sub(pelvis, scale(up, BIND_PELVIS_HEIGHT)))}
    for side, s in SIDES:
        hip = add(pelvis, scale(right, HIP_HALF_WIDTH * s))
        ankle = (0.0, STRAP_HALF_SPACING * s, ANKLE_HEIGHT)
        pole = add(facing, scale(right, 0.35 * s))
        knee, end = solve_two_bone(hip, ankle, pole, THIGH_LENGTH, SHIN_LENGTH)
        pose['thigh_' + side] = (make_from_xz(sub(knee, hip), pole), hip)
        pose['shin_' + side] = (make_from_xz(sub(end, knee), pole), knee)
        pose['foot_' + side] = (make_from_zx((0.0, 0.0, 1.0), (1.0, 0.0, 0.0)), end)
        shoulder = add(pelvis, rotate(torso, (SHOULDER[0], SHOULDER[1] * s, SHOULDER[2])))
        hand = add(pelvis, rotate(torso, (bar[0], bar[1] * s, bar[2])))
        elbow_pole = add(scale(up, -1.0), scale(right, 0.6 * s))
        elbow, wrist = solve_two_bone(shoulder, hand, elbow_pole, UPPER_ARM_LENGTH, FOREARM_LENGTH)
        pose['upperarm_' + side] = (make_from_xz(sub(elbow, shoulder), elbow_pole), shoulder)
        pose['forearm_' + side] = (make_from_xz(sub(wrist, elbow), elbow_pole), elbow)
    return pose, pelvis, torso


def build_bar(mesh, pelvis, torso, bar):
    """A control bar in the preview rider's hands, like SM_ControlBar (kite_meshes.py): grips, end
    floats (red on the left), and the chicken loop from the bar down to the harness hook."""
    centre = add(pelvis, rotate(torso, (bar[0], 0.0, bar[2])))
    right = torso[1]

    def at(y):
        return add(centre, scale(right, y))
    tube(mesh, [at(-23.6), at(23.6)], [GRIP_RADIUS - 0.1] * 2, 10, solid(CLOTH, 'bar_grip'), cap_start=False, cap_end=False)
    tube(mesh, [at(-4.6), at(4.6)], [2.3, 2.3], 10, solid(CLOTH, 'bar_black'))
    for side, colour in ((-1.0, 'bar_red'), (1.0, 'bar_blue')):
        tube(mesh, [at(side * y) for y in (23.4, 24.4, 26.2, 28.2, 29.3)], [1.9, 2.8, 3.0, 2.7, 1.9], 10, solid(CLOTH, colour))
    hook = add(pelvis, rotate(torso, HARNESS_HOOK))
    along = normalize(sub(centre, hook))
    # The chicken loop round the hook, its red release, and the depower line up through the bar.
    across = normalize(cross(along, right))
    loop = [add(hook, add(scale(along, 4.0 + 5.5 * math.cos(a)), scale(across, 3.2 * math.sin(a)))) for a in [2.0 * math.pi * k / 12 for k in range(12)]]
    tube(mesh, loop, [0.85] * 12, 5, solid(CLOTH, 'bar_black'), closed_path=True)
    tube(mesh, [add(hook, scale(along, 9.5)), add(hook, scale(along, 15.5))], [2.1, 1.4], 8, solid(CLOTH, 'bar_red'))
    tube(mesh, [add(hook, scale(along, 15.5)), add(centre, scale(along, 26.0))], [0.5, 0.5], 5, solid(CLOTH, 'webbing_grey'))
    tube(mesh, [add(centre, scale(along, 14.0)), add(centre, scale(along, 19.0))], [2.4, 2.4], 8, solid(CLOTH, 'bar_black'))


def build_preview(variant, rider=None):
    """The one-piece rider for the gear screen's preview: the skinned rider posed in a riding
    stance, with a bar in the hands."""
    rider = rider or build_skinned_rider(variant)
    bar = RIDING_BAR
    pose, pelvis, torso = pose_rider(bar=bar)
    mesh = skin_to_pose(rider, pose)
    build_bar(mesh, pelvis, torso, bar)
    return mesh


# ----------------------------------------------------------------------------------------------
# glTF 2.0 out: the skinned rider for Interchange. glTF is metres, Y up, right-handed; Unreal is
# centimetres, Z up, left-handed. Interchange turns (x, y, z) into (x, z, y) and scales by 100, so
# this writes the inverse. In the bind pose the bones only translate.
# ----------------------------------------------------------------------------------------------

def to_gltf(v, s=0.01):
    return (v[0] * s, v[2] * s, v[1] * s)


def write_skinned_gltf(rider, path, name):
    import json
    mesh = rider.mesh
    frames = bind_frames()
    blob = bytearray()
    views, accessors = [], []

    def push(data, target=None):
        while len(blob) % 4:
            blob.append(0)
        view = {'buffer': 0, 'byteOffset': len(blob), 'byteLength': len(data)}
        if target:
            view['target'] = target
        blob.extend(data)
        views.append(view)
        return len(views) - 1

    def accessor(view, component, count, kind, extra=None):
        a = {'bufferView': view, 'componentType': component, 'count': count, 'type': kind}
        a.update(extra or {})
        accessors.append(a)
        return len(accessors) - 1

    positions = [to_gltf(p) for p in mesh.positions]
    normals = [to_gltf(n, 1.0) for n in mesh.normals]
    count = len(positions)
    lo = [min(p[i] for p in positions) for i in range(3)]
    hi = [max(p[i] for p in positions) for i in range(3)]
    pos = accessor(push(b''.join(struct.pack('<3f', *p) for p in positions), 34962), 5126, count, 'VEC3', {'min': lo, 'max': hi})
    nrm = accessor(push(b''.join(struct.pack('<3f', *n) for n in normals), 34962), 5126, count, 'VEC3')
    uvs = accessor(push(b''.join(struct.pack('<2f', *uv) for uv in mesh.uvs), 34962), 5126, count, 'VEC2')
    joints_data, weights_data = bytearray(), bytearray()
    for w in rider.weights:
        padded = list(w) + [(0, 0.0)] * (4 - len(w))
        joints_data += struct.pack('<4H', *(b for b, _ in padded))
        weights_data += struct.pack('<4f', *(v for _, v in padded))
    jnt = accessor(push(bytes(joints_data), 34962), 5123, count, 'VEC4')
    wgt = accessor(push(bytes(weights_data), 34962), 5126, count, 'VEC4')

    materials, primitives = [], []
    for material, triangles in mesh.triangles.items():
        indices = bytearray()
        for a, b, c in triangles:
            # glTF's front faces wind counter-clockwise (right-handed) round their outward normal.
            n = add(add(normals[a], normals[b]), normals[c])
            face = cross(sub(positions[b], positions[a]), sub(positions[c], positions[a]))
            indices += struct.pack('<3I', *((a, b, c) if dot(face, n) >= 0.0 else (a, c, b)))
        idx = accessor(push(bytes(indices), 34963), 5125, 3 * len(triangles), 'SCALAR')
        materials.append({'name': material, 'pbrMetallicRoughness': {'baseColorFactor': [0.8, 0.8, 0.8, 1.0]}})
        primitives.append({'attributes': {'POSITION': pos, 'NORMAL': nrm, 'TEXCOORD_0': uvs, 'JOINTS_0': jnt, 'WEIGHTS_0': wgt},
                           'indices': idx, 'material': len(materials) - 1})

    nodes = []
    for bone, parent in BONES:
        origin = frames[bone][1]
        local = sub(origin, frames[parent][1]) if parent else origin
        nodes.append({'name': bone, 'translation': list(to_gltf(local))})
    for index, (bone, parent) in enumerate(BONES):
        if parent:
            nodes[BONE_INDEX[parent]].setdefault('children', []).append(index)
    inverse_bind = bytearray()
    for bone, _ in BONES:
        t = to_gltf(frames[bone][1])
        inverse_bind += struct.pack('<16f', 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -t[0], -t[1], -t[2], 1)
    ibm = accessor(push(bytes(inverse_bind)), 5126, len(BONES), 'MAT4')
    nodes.append({'name': name, 'mesh': 0, 'skin': 0})

    bin_path = os.path.splitext(path)[0] + '.bin'
    with open(bin_path, 'wb') as f:
        f.write(blob)
    document = {
        'asset': {'version': '2.0', 'generator': 'KiteSurf rider_meshes.py'},
        'scene': 0,
        'scenes': [{'nodes': [0, len(nodes) - 1]}],
        'nodes': nodes,
        'meshes': [{'name': name, 'primitives': primitives}],
        'skins': [{'name': name, 'joints': list(range(len(BONES))), 'inverseBindMatrices': ibm, 'skeleton': 0}],
        'materials': materials,
        'accessors': accessors,
        'bufferViews': views,
        'buffers': [{'uri': os.path.basename(bin_path), 'byteLength': len(blob)}],
    }
    with open(path, 'w') as f:
        json.dump(document, f)
    return path


def generate_riders(output_dir):
    """Writes every rider's skinned glTF, preview OBJ and the palette PNG. Returns
    ({asset name: glTF path}, {asset name: OBJ path}, palette path, {variant: triangles})."""
    os.makedirs(output_dir, exist_ok=True)
    skinned, previews, triangles = {}, {}, {}
    for variant, label in VARIANTS:
        rider = build_skinned_rider(variant)
        triangles[variant] = rider.mesh.triangle_count()
        skinned[f'SK_Rider{label}'] = write_skinned_gltf(rider, os.path.join(output_dir, f'SK_Rider{label}.gltf'), f'SK_Rider{label}')
        path = os.path.join(output_dir, f'rider_{variant}.obj')
        build_preview(variant, rider).write(path)
        previews[f'SM_Rider{label}'] = path
    palette = write_palette_png(os.path.join(output_dir, 'T_RiderPalette.png'))
    return skinned, previews, palette, triangles


if __name__ == '__main__':
    import sys
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Saved', 'Geometry')
    skinned_paths, preview_paths, palette_path, counts = generate_riders(out)
    for asset, path in list(skinned_paths.items()) + list(preview_paths.items()):
        print(f'{asset}: {path}')
    print(f'T_RiderPalette: {palette_path}')
    for variant, label in VARIANTS:
        print(f'{label}: {counts[variant]} triangles')
