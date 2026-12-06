"""Procedural geometry for the world's props: islands, sandbars, sea life, rocks, coral, a boat, spray.

Pure Python (no Unreal imports), so it runs under the editor's Python and under a plain
interpreter (`python3 scripts/editor/world_props.py [out_dir]` writes the OBJs to look at).
scripts/editor/import_spot_assets.py imports them and gives them their materials.

Art direction: soft, rounded, organic cartoon shapes with smooth normals. Every surface is a
smooth parametric sheet (a lumpy sphere, a loft along a curve, a leaf blade), finely enough
divided that no facets show at gameplay distances, and each shape is gently irregular so that
nothing looks like a stamped block. Colours live in the materials (import_spot_assets.py);
the MTL colours here are only previews.

Frames, in centimetres, origin at the water surface, +Z up, +X forwards for animals and the boat.
The island and the sandbar are the tops of flattened ellipsoids sunk a little below the water:
KiteSurfSpot.cpp has the same radii and depths (IslandRadii, SandbarRadii) to know where the
sand is. Change them together. Their sand is built exactly to that ellipsoid so what the rider
sees is what they run aground on; the decoration on top stays inside its footprint.
"""
import math
import os
import random


class Mesh:
    """Shared-vertex triangle mesh with a material per triangle; writes OBJ + MTL with smooth normals."""

    def __init__(self):
        self.vertices = []
        self.uvs = []
        self.normals = []
        self.triangles = {}  # material -> [(i0, i1, i2)]
        self.colors = {}     # material -> preview colour

    def add_surface(self, positions, uvs, triangles, material, color, tri_materials=None):
        """Adds a sheet whose vertices are shared by its triangles, so its normals are smooth across it.

        tri_materials optionally gives each triangle its own (material, colour); the normals still
        run smoothly across the material boundary because the vertices are shared.
        """
        base = len(self.vertices)
        normals = [[0.0, 0.0, 0.0] for _ in positions]
        for a, b, c in triangles:
            pa, pb, pc = positions[a], positions[b], positions[c]
            ux, uy, uz = pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]
            vx, vy, vz = pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2]
            n = (uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx)
            for index in (a, b, c):
                normals[index][0] += n[0]
                normals[index][1] += n[1]
                normals[index][2] += n[2]
        for position, uv, normal in zip(positions, uvs, normals):
            length = math.sqrt(sum(v * v for v in normal)) or 1.0
            self.vertices.append(tuple(position))
            self.uvs.append(tuple(uv))
            self.normals.append((normal[0] / length, normal[1] / length, normal[2] / length))
        for index, (a, b, c) in enumerate(triangles):
            mat, col = (material, color) if tri_materials is None else tri_materials[index]
            self.colors.setdefault(mat, col)
            self.triangles.setdefault(mat, []).append((a + base, b + base, c + base))

    def triangle_count(self):
        return sum(len(t) for t in self.triangles.values())

    def write(self, obj_path):
        mtl_path = os.path.splitext(obj_path)[0] + '.mtl'
        with open(mtl_path, 'w') as f:
            for material, color in self.colors.items():
                f.write(f'newmtl {material}\nKd {color[0]:.3f} {color[1]:.3f} {color[2]:.3f}\n\n')
        with open(obj_path, 'w') as f:
            f.write(f'mtllib {os.path.basename(mtl_path)}\n')
            for v in self.vertices:
                f.write(f'v {v[0]:.3f} {v[1]:.3f} {v[2]:.3f}\n')
            for vt in self.uvs:
                f.write(f'vt {vt[0]:.4f} {vt[1]:.4f}\n')
            for vn in self.normals:
                f.write(f'vn {vn[0]:.4f} {vn[1]:.4f} {vn[2]:.4f}\n')
            for material, triangles in self.triangles.items():
                f.write(f'usemtl {material}\n')
                for a, b, c in triangles:
                    f.write(f'f {a + 1}/{a + 1}/{a + 1} {b + 1}/{b + 1}/{b + 1} {c + 1}/{c + 1}/{c + 1}\n')


# ----------------------------------------------------------------------------------------------
# Vector helpers and a small smooth noise, so shapes are irregular but reproducible.
# ----------------------------------------------------------------------------------------------

def _add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _scale(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _normalize(a):
    length = math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]) or 1.0
    return (a[0] / length, a[1] / length, a[2] / length)


def _lerp(a, b, t):
    return a + (b - a) * t


def _hash3(ix, iy, iz, seed):
    h = (ix * 374761393 + iy * 668265263 + iz * 2147483647 + seed * 144665) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0 * 2.0 - 1.0


def noise3(x, y, z, seed=0):
    """Smooth value noise in [-1, 1]."""
    ix, iy, iz = math.floor(x), math.floor(y), math.floor(z)
    fx, fy, fz = x - ix, y - iy, z - iz
    sx, sy, sz = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy), fz * fz * (3 - 2 * fz)
    result = 0.0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (sx if dx else 1 - sx) * (sy if dy else 1 - sy) * (sz if dz else 1 - sz)
                result += w * _hash3(ix + dx, iy + dy, iz + dz, seed)
    return result


def fbm(p, seed=0, octaves=3):
    total, amplitude, frequency, norm = 0.0, 1.0, 1.0, 0.0
    for o in range(octaves):
        total += amplitude * noise3(p[0] * frequency, p[1] * frequency, p[2] * frequency, seed + o * 31)
        norm += amplitude
        amplitude *= 0.5
        frequency *= 2.0
    return total / norm


def _frame(direction, helper=(0.0, 0.0, 1.0)):
    direction = _normalize(direction)
    if abs(sum(d * h for d, h in zip(direction, helper))) > 0.95:
        helper = (1.0, 0.0, 0.0) if abs(direction[0]) < 0.9 else (0.0, 1.0, 0.0)
    side = _normalize(_cross(helper, direction))
    up = _cross(direction, side)
    return side, up


# ----------------------------------------------------------------------------------------------
# Primitive sheets.
# ----------------------------------------------------------------------------------------------

def add_blob(mesh, material, color, centre, radii, rings=18, segments=32, lump=0.0, lump_freq=1.6,
             seed=0, floor_z=None, yaw_deg=0.0, tri_material=None):
    """A smooth, gently lumpy ellipsoid with one vertex at each pole (no pinched seams).

    lump is the relative amplitude of the noise on the radius; floor_z flattens anything below that
    height (in mesh space) into a soft base, as for a rock sitting in sand.
    tri_material(centroid) may return a (material, colour) per triangle.
    """
    cos_y, sin_y = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))

    def point(phi, theta):
        d = (math.sin(phi) * math.cos(theta), math.sin(phi) * math.sin(theta), math.cos(phi))
        r = 1.0 + lump * fbm((d[0] * lump_freq + seed * 1.7, d[1] * lump_freq, d[2] * lump_freq), seed)
        local = (radii[0] * d[0] * r, radii[1] * d[1] * r, radii[2] * d[2] * r)
        x, y = local[0] * cos_y - local[1] * sin_y, local[0] * sin_y + local[1] * cos_y
        z = local[2]
        if floor_z is not None and centre[2] + z < floor_z:
            # Squash smoothly into the floor instead of cutting, so the edge stays rounded.
            depth = floor_z - (centre[2] + z)
            z += depth * 0.85
        return (centre[0] + x, centre[1] + y, centre[2] + z)

    positions, uvs, triangles = [point(0.0, 0.0)], [(0.5, 0.0)], []
    for i in range(1, rings):
        phi = math.pi * i / rings
        for j in range(segments):
            positions.append(point(phi, 2.0 * math.pi * j / segments))
            uvs.append((j / segments, i / rings))
    positions.append(point(math.pi, 0.0))
    uvs.append((0.5, 1.0))
    bottom = len(positions) - 1

    def ring(i, j):
        return 1 + (i - 1) * segments + (j % segments)

    # Wound so that the face normals point out of the shape (as the OBJ importer expects).
    for j in range(segments):
        triangles.append((0, ring(1, j), ring(1, j + 1)))
    for i in range(1, rings - 1):
        for j in range(segments):
            a, b, c, d = ring(i, j), ring(i, j + 1), ring(i + 1, j + 1), ring(i + 1, j)
            triangles.append((a, c, b))
            triangles.append((a, d, c))
    for j in range(segments):
        triangles.append((bottom, ring(rings - 1, j + 1), ring(rings - 1, j)))
    _emit(mesh, positions, uvs, triangles, material, color, tri_material)


def add_loft(mesh, material, color, path, radii_side, radii_up, segments=20, helper=(0.0, 0.0, 1.0),
             tri_material=None, end_caps=True, squash=None):
    """A smooth body swept along path with an elliptical cross-section at each point.

    radii_side/radii_up give the half-width and half-height per point. With end_caps the ends close
    in a single vertex, so tapering the radii to zero gives a rounded tip. squash(i, angle) may
    return a factor on the radius per point and angle, to flatten a belly or sharpen a keel.
    """
    count = len(path)
    positions, uvs, triangles = [], [], []
    for i, point in enumerate(path):
        tangent = _sub(path[min(i + 1, count - 1)], path[max(i - 1, 0)])
        side, up = _frame(tangent, helper)
        for j in range(segments):
            angle = 2.0 * math.pi * j / segments
            f = squash(i, angle) if squash else 1.0
            offset = _add(_scale(side, math.cos(angle) * radii_side[i] * f), _scale(up, math.sin(angle) * radii_up[i] * f))
            positions.append(_add(point, offset))
            uvs.append((i / max(count - 1, 1), j / segments))
    for i in range(count - 1):
        for j in range(segments):
            a = i * segments + j
            b = i * segments + (j + 1) % segments
            c = (i + 1) * segments + (j + 1) % segments
            d = (i + 1) * segments + j
            triangles.append((a, b, c))
            triangles.append((a, c, d))
    if end_caps:
        for end, start, flip in ((0, 0, False), (count - 1, (count - 1) * segments, True)):
            tip = len(positions)
            direction = _normalize(_sub(path[end], path[1 if end == 0 else count - 2]))
            # Push the cap's centre out a little past the ring so the end is domed, not flat.
            dome = min(radii_side[end], radii_up[end]) * 0.6
            positions.append(_add(path[end], _scale(direction, dome)))
            uvs.append((0.0 if end == 0 else 1.0, 0.5))
            for j in range(segments):
                a = start + j
                b = start + (j + 1) % segments
                triangles.append((tip, b, a) if flip else (tip, a, b))
    _emit(mesh, positions, uvs, triangles, material, color, tri_material)


def add_leaf(mesh, material, color, path, widths, side_hint, crease=0.25, droop_curl=0.0, steps_across=3):
    """A double-sided leaf blade along path: width per point, folded up along its midrib by crease."""
    count = len(path)
    positions, uvs, triangles = [], [], []
    cols = 2 * steps_across + 1
    for i, point in enumerate(path):
        tangent = _normalize(_sub(path[min(i + 1, count - 1)], path[max(i - 1, 0)]))
        side = _normalize(_cross((0.0, 0.0, 1.0), tangent))
        if sum(s * h for s, h in zip(side, side_hint)) < 0:
            side = _scale(side, -1.0)
        up = _cross(tangent, side)
        for k in range(cols):
            s = (k - steps_across) / steps_across  # -1 .. 1 across the blade
            lift = crease * widths[i] * abs(s) - droop_curl * widths[i] * s * s
            positions.append(_add(_add(point, _scale(side, s * widths[i])), _scale(up, lift)))
            uvs.append(((s + 1.0) * 0.5, i / max(count - 1, 1)))
    tris = []
    for i in range(count - 1):
        for k in range(cols - 1):
            a, b = i * cols + k, i * cols + k + 1
            c, d = (i + 1) * cols + k + 1, (i + 1) * cols + k
            tris.append((a, b, c))
            tris.append((a, c, d))
    _emit(mesh, positions, uvs, tris, material, color, None)
    # The back face: its own copy of the vertices so the normals face the other way.
    _emit(mesh, positions, uvs, [(a, c, b) for a, b, c in tris], material, color, None)


def add_fin(mesh, material, color, root_front, root_back, tip, thickness, bend=(0.0, 0.0, 0.0), rows=8, cols=8):
    """A rounded fin: a thick, smoothly tapering sail between a root edge and a tip.

    The surface is a quad patch from the root (front to back) to the tip, blown up on both sides
    by thickness * a dome profile, so the fin has a soft rounded edge all the way round.
    """
    positions, uvs = [], []
    normal = _normalize(_cross(_sub(root_back, root_front), _sub(tip, root_front)))
    for side in (1.0, -1.0):
        for r in range(rows + 1):
            v = r / rows
            # A swept curve: the leading edge bows out, like a real fin.
            for c in range(cols + 1):
                u = c / cols
                root = _add(_scale(root_front, 1.0 - u), _scale(root_back, u))
                p = _add(_scale(root, 1.0 - v), _scale(tip, v))
                bow = math.sin(math.pi * v) * (0.5 - u) * 0.35
                p = _add(p, _scale(_sub(root_front, root_back), bow))
                p = _add(p, _scale(bend, v * v))
                dome = math.sqrt(max(math.sin(math.pi * u), 0.0)) * (1.0 - v) ** 0.7
                p = _add(p, _scale(normal, side * thickness * dome))
                positions.append(p)
                uvs.append((u, v))
    tris = []
    stride = cols + 1
    for side_index in (0, 1):
        base = side_index * (rows + 1) * stride
        for r in range(rows):
            for c in range(cols):
                a = base + r * stride + c
                b, cc, d = a + 1, a + stride + 1, a + stride
                if side_index == 0:
                    tris.extend([(a, b, cc), (a, cc, d)])
                else:
                    tris.extend([(a, cc, b), (a, d, cc)])
    # Front and back of the fin meet at the dome's zero thickness edges; share by welding.
    _emit(mesh, positions, uvs, tris, material, color, None, weld=True)


def _emit(mesh, positions, uvs, triangles, material, color, tri_material, weld=False):
    if weld:
        index_of, new_pos, new_uv, remap = {}, [], [], []
        for p, uv in zip(positions, uvs):
            key = (round(p[0], 2), round(p[1], 2), round(p[2], 2))
            if key not in index_of:
                index_of[key] = len(new_pos)
                new_pos.append(p)
                new_uv.append(uv)
            remap.append(index_of[key])
        positions, uvs = new_pos, new_uv
        triangles = [(remap[a], remap[b], remap[c]) for a, b, c in triangles]
        triangles = [t for t in triangles if len(set(t)) == 3]
    per_tri = None
    if tri_material:
        per_tri = []
        for a, b, c in triangles:
            centroid = _scale(_add(_add(positions[a], positions[b]), positions[c]), 1.0 / 3.0)
            per_tri.append(tri_material(centroid))
    mesh.add_surface(positions, uvs, triangles, material, color, per_tri)


# ----------------------------------------------------------------------------------------------
# Spot scenery.
# ----------------------------------------------------------------------------------------------

SAND = (0.95, 0.82, 0.55)
GRASS = (0.35, 0.68, 0.22)
BUSH = (0.16, 0.52, 0.22)
PALM_TRUNK = (0.55, 0.38, 0.22)
PALM_LEAF = (0.22, 0.62, 0.18)
COCONUT = (0.42, 0.26, 0.12)
ROCK = (0.55, 0.50, 0.46)
CORAL = (0.98, 0.45, 0.42)
CORAL_PURPLE = (0.62, 0.38, 0.85)
SHARK = (0.38, 0.47, 0.58)
BELLY = (0.94, 0.94, 0.90)
DOLPHIN = (0.45, 0.60, 0.76)
SEAGULL = (0.97, 0.97, 0.95)
SEAGULL_WING = (0.62, 0.66, 0.72)
BEAK = (0.98, 0.70, 0.15)
EYE = (0.05, 0.05, 0.07)
HULL = (0.97, 0.96, 0.92)
TRIM = (0.15, 0.45, 0.85)
WOOD = (0.70, 0.48, 0.28)
SAIL = (0.98, 0.94, 0.86)

ISLAND_RADII = (2000.0, 1500.0, 350.0)
ISLAND_CENTRE_Z = -80.0
SANDBAR_RADII = (3000.0, 400.0, 90.0)
SANDBAR_CENTRE_Z = -40.0


def sand_height(radii, centre_z, x, y):
    inside = 1.0 - (x / radii[0]) ** 2 - (y / radii[1]) ** 2
    return centre_z + radii[2] * math.sqrt(max(inside, 0.0))


def add_sand_dome(mesh, radii, centre_z, rings, segments):
    """The exact ellipsoid KiteSurfSpot.cpp collides with, finely divided; only its top half is built
    (the rest is under the sea floor's worth of water and never seen)."""
    positions, uvs, triangles = [(0.0, 0.0, centre_z + radii[2])], [(0.5, 0.5)], []
    # Rings down to a little below the centre so the shore meets the water smoothly at any wave.
    max_phi = math.pi * 0.62
    for i in range(1, rings + 1):
        phi = max_phi * i / rings
        for j in range(segments):
            theta = 2.0 * math.pi * j / segments
            positions.append((radii[0] * math.sin(phi) * math.cos(theta),
                              radii[1] * math.sin(phi) * math.sin(theta),
                              centre_z + radii[2] * math.cos(phi)))
            uvs.append((0.5 + 0.5 * math.sin(phi) * math.cos(theta), 0.5 + 0.5 * math.sin(phi) * math.sin(theta)))

    def ring(i, j):
        return 1 + (i - 1) * segments + (j % segments)

    for j in range(segments):
        triangles.append((0, ring(1, j), ring(1, j + 1)))
    for i in range(1, rings):
        for j in range(segments):
            a, b, c, d = ring(i, j), ring(i, j + 1), ring(i + 1, j + 1), ring(i + 1, j)
            triangles.append((a, c, b))
            triangles.append((a, d, c))
    mesh.add_surface(positions, uvs, triangles, 'Sand', SAND)


SHALLOWS = (0.98, 0.90, 0.66)


def build_shallows(radii, centre_z, reach, floor_z, seed, rings=7, segments=48):
    """The shelf of pale sand under the water round a sand dome: it starts just inside and under the dome's
    waterline and runs out about `reach` cm (uneven, so the shallows are not an ellipse drawn on the sea),
    gently at first and then down to floor_z, where the water's own colour has taken over. The sea's
    absorption turns it into the colour bands of a lagoon: pale sand, then turquoise, then deep. Looks
    only: KiteSurfSpot collides with the dome, and the shelf is deeper than a board draws."""
    mesh = Mesh()
    positions, uvs, triangles = [], [], []
    top_z = centre_z - 6.0
    for i in range(rings + 1):
        t = i / rings
        for j in range(segments):
            theta = 2.0 * math.pi * j / segments
            c, s = math.cos(theta), math.sin(theta)
            wobble = 0.72 + 0.56 * fbm((c * 1.7 + 3.0, s * 1.7 + 5.0, seed * 1.3), seed=seed)
            out = -0.06 * min(radii[0], radii[1]) + (reach * wobble + 0.06 * min(radii[0], radii[1])) * t
            # Nearly level near the beach, falling away faster further out.
            z = top_z + (floor_z - top_z) * (0.25 * t + 0.75 * t ** 2.6)
            positions.append(((radii[0] + out) * c, (radii[1] + out) * s, z))
            uvs.append((0.5 + 0.5 * t * c, 0.5 + 0.5 * t * s))

    def ring(i, j):
        return i * segments + (j % segments)

    for i in range(rings):
        for j in range(segments):
            a, b, c, d = ring(i, j), ring(i, j + 1), ring(i + 1, j + 1), ring(i + 1, j)
            triangles.append((a, c, b))
            triangles.append((a, d, c))
    mesh.add_surface(positions, uvs, triangles, 'Shallows', SHALLOWS)
    return mesh


def build_island_shallows():
    return build_shallows(ISLAND_RADII, ISLAND_CENTRE_Z, reach=3000.0, floor_z=-1500.0, seed=3)


def build_sandbar_shallows():
    return build_shallows(SANDBAR_RADII, SANDBAR_CENTRE_Z, reach=1600.0, floor_z=-1300.0, seed=8)


def add_palm(mesh, base, lean, height, seed):
    """A cartoon palm: a curved, ringed trunk, a crown of broad drooping leaves and coconuts."""
    rng = random.Random(seed)
    steps = 10
    trunk, radii = [], []
    for i in range(steps + 1):
        t = i / steps
        trunk.append((base[0] + lean[0] * t * t, base[1] + lean[1] * t * t, base[2] + height * t))
        ring_bulge = 1.0 + 0.10 * max(math.sin(t * math.pi * 9.0), 0.0)
        radii.append((26.0 - 12.0 * t) * ring_bulge)
    add_loft(mesh, 'PalmTrunk', PALM_TRUNK, trunk, radii, radii, segments=8)
    top = trunk[-1]
    # Crown: a soft knob that hides where the leaves meet.
    add_blob(mesh, 'PalmLeaf', PALM_LEAF, _add(top, (0.0, 0.0, 6.0)), (34.0, 34.0, 26.0), rings=5, segments=8)
    for k in range(2):
        a = math.pi * k + rng.random()
        add_blob(mesh, 'Coconut', COCONUT, _add(top, (math.cos(a) * 26.0, math.sin(a) * 26.0, -20.0)), (15.0, 15.0, 16.0), rings=4, segments=6)
    leaves = 7
    for f in range(leaves):
        angle = 2.0 * math.pi * f / leaves + rng.uniform(-0.2, 0.2)
        reach_total = rng.uniform(330.0, 400.0)
        rise = rng.uniform(40.0, 90.0)
        fall = rng.uniform(210.0, 280.0)
        path, widths = [], []
        n = 6
        for i in range(n + 1):
            t = i / n
            reach = reach_total * t
            droop = rise * t * 2.0 - fall * t * t
            path.append((top[0] + math.cos(angle) * reach, top[1] + math.sin(angle) * reach, top[2] + 10.0 + droop))
            widths.append(70.0 * math.sin(math.pi * min(t * 1.15, 1.0)) ** 0.8 + 3.0)
        side_hint = (-math.sin(angle), math.cos(angle), 0.0)
        add_leaf(mesh, 'PalmLeaf', PALM_LEAF, path, widths, side_hint, crease=0.35, droop_curl=0.25, steps_across=1)


def _rock_cluster(mesh, centre, size, seed, floor_z):
    rng = random.Random(seed)
    for k in range(3):
        offset = (rng.uniform(-0.7, 0.7) * size, rng.uniform(-0.7, 0.7) * size, 0.0)
        s = size * rng.uniform(0.45, 1.0)
        add_blob(mesh, 'Rock', ROCK, _add(centre, offset), (s, s * rng.uniform(0.7, 0.95), s * rng.uniform(0.55, 0.8)),
                 rings=6, segments=10, lump=0.22, lump_freq=1.3, seed=seed * 7 + k, floor_z=floor_z,
                 yaw_deg=rng.uniform(0, 360))


def _coral_head(mesh, centre, size, seed):
    """A rounded brain-coral dome with a few stubby finger branches; under the water by the shore."""
    rng = random.Random(seed)
    material, color = ('Coral', CORAL) if seed % 2 == 0 else ('CoralPurple', CORAL_PURPLE)
    add_blob(mesh, material, color, centre, (size, size * 0.9, size * 0.6), rings=6, segments=11,
             lump=0.18, lump_freq=2.2, seed=seed)
    for k in range(2):
        a = rng.uniform(0, 2 * math.pi)
        r = rng.uniform(0.2, 0.6) * size
        start = (centre[0] + math.cos(a) * r, centre[1] + math.sin(a) * r, centre[2] + size * 0.3)
        tip = _add(start, (math.cos(a) * size * 0.3, math.sin(a) * size * 0.3, size * rng.uniform(0.6, 1.0)))
        mid = _add(_scale(_add(start, tip), 0.5), (0.0, 0.0, size * 0.1))
        rad = size * 0.16
        add_loft(mesh, material, color, [start, mid, tip], [rad, rad * 0.9, rad * 0.75], [rad, rad * 0.9, rad * 0.75], segments=7)


def build_island():
    mesh = Mesh()
    rx, ry, rz = ISLAND_RADII
    add_sand_dome(mesh, ISLAND_RADII, ISLAND_CENTRE_Z, rings=12, segments=64)

    def on_sand(x, y, sink=0.0):
        return (x, y, sand_height(ISLAND_RADII, ISLAND_CENTRE_Z, x, y) - sink)

    # A green heart: low grassy mounds and rounded bushes, inside the dry sand.
    rng = random.Random(11)
    for k, (fx, fy, s) in enumerate(((0.0, 0.0, 1.0), (-0.25, 0.18, 0.8), (0.22, -0.12, 0.75), (0.05, 0.3, 0.6),
                                     (-0.1, -0.3, 0.65), (0.35, 0.2, 0.5), (-0.38, -0.08, 0.55))):
        x, y = fx * rx, fy * ry
        base = on_sand(x, y, 40.0)
        add_blob(mesh, 'Grass', GRASS, base, (520.0 * s, 430.0 * s, 120.0 * s), rings=6, segments=14,
                 lump=0.12, seed=40 + k, floor_z=base[2] - 10.0, yaw_deg=rng.uniform(0, 360))
    for k in range(7):
        a = 2.0 * math.pi * k / 7.0 + rng.uniform(-0.3, 0.3)
        r = rng.uniform(0.12, 0.38)
        x, y = math.cos(a) * r * rx, math.sin(a) * r * ry
        s = rng.uniform(110.0, 190.0)
        base = on_sand(x, y, 10.0)
        add_blob(mesh, 'Bush', BUSH, _add(base, (0.0, 0.0, s * 0.45)), (s, s * 0.9, s * 0.75), rings=7, segments=12,
                 lump=0.2, lump_freq=2.0, seed=70 + k, floor_z=base[2])

    for k, ((fx, fy), lean, height) in enumerate((((0.12, -0.10), (160.0, -50.0), 760.0),
                                                   ((-0.21, 0.17), (-170.0, 110.0), 680.0),
                                                   ((-0.04, -0.25), (60.0, -190.0), 600.0),
                                                   ((0.05, 0.17), (70.0, 120.0), 640.0),
                                                   ((-0.10, -0.13), (-100.0, -90.0), 720.0),
                                                   ((0.30, 0.10), (200.0, 40.0), 560.0),
                                                   ((-0.33, -0.05), (-210.0, -20.0), 590.0))):
        x, y = fx * rx, fy * ry
        add_palm(mesh, on_sand(x, y, 20.0), lean, height, seed=k)

    # Rocks on the shore, half in the water, inside the sand's footprint.
    for k, (fx, fy, size) in enumerate(((0.80, 0.30, 170.0), (-0.72, -0.48, 140.0), (0.18, -0.86, 190.0))):
        x, y = fx * rx, fy * ry
        base = on_sand(x, y, 40.0)
        _rock_cluster(mesh, base, size, seed=k + 1, floor_z=base[2] - 20.0)

    # Coral heads just off the beach, under the surface. The whole island stays under the phone budget of
    # 10,000 triangles (KiteSurf.Assets.NoNaniteOnMobileMeshes).
    for k in range(5):
        a = 2.0 * math.pi * k / 5.0 + 0.4
        x, y = math.cos(a) * rx * 1.08, math.sin(a) * ry * 1.10
        _coral_head(mesh, (x, y, -95.0), 70.0 + 25.0 * (k % 3), seed=k)
    return mesh


def build_sandbar():
    mesh = Mesh()
    add_sand_dome(mesh, SANDBAR_RADII, SANDBAR_CENTRE_Z, rings=8, segments=72)
    rx, ry, _ = SANDBAR_RADII
    # A few pebbles and a bleached log on the crest, inside the sand.
    for k, fx in enumerate((-0.55, 0.1, 0.62)):
        x = fx * rx
        z = sand_height(SANDBAR_RADII, SANDBAR_CENTRE_Z, x, 0.0)
        _rock_cluster(mesh, (x, ry * 0.15 * (1 if k % 2 else -1), z - 12.0), 45.0, seed=20 + k, floor_z=z - 15.0)
    log_x = -0.2 * rx
    z = sand_height(SANDBAR_RADII, SANDBAR_CENTRE_Z, log_x, 0.0)
    path = [(log_x - 120.0, -40.0, z + 6.0), (log_x, -10.0, z + 9.0), (log_x + 130.0, 30.0, z + 5.0)]
    add_loft(mesh, 'Wood', (0.8, 0.72, 0.6), path, [14.0, 16.0, 11.0], [14.0, 16.0, 11.0], segments=12)
    return mesh


def _body_path(length, nose_x, sag, count):
    """Points along +X from the tail to the nose, sagging by sag (cm) mid-body."""
    return [(nose_x - length + length * i / (count - 1), 0.0, -sag * math.sin(math.pi * i / (count - 1))) for i in range(count)]


def _two_tone(top_mat, top_col, centre_z):
    def pick(c):
        return (top_mat, top_col) if c[2] > centre_z else ('Belly', BELLY)
    return pick


def build_shark():
    """Swims along +X just under the surface with its dorsal fin out of the water."""
    mesh = Mesh()
    count = 16
    length, nose = 360.0, 175.0
    path = [(p[0], 0.0, p[2] - 55.0) for p in _body_path(length, nose, 6.0, count)]
    # Thick, friendly torpedo: widest a third back from the nose, tapering to a slim tail stock.
    profile = []
    for i in range(count):
        t = i / (count - 1)  # 0 at the tail, 1 at the nose
        profile.append(math.sin(math.pi * min(t ** 0.75, 1.0)) ** 0.8)
    side = [4.0 + 42.0 * p for p in profile]
    up = [4.0 + 46.0 * p for p in profile]
    add_loft(mesh, 'Shark', SHARK, path, side, up, segments=18, tri_material=_two_tone('Shark', SHARK, -62.0))
    add_fin(mesh, 'Shark', SHARK, (40.0, 0.0, -20.0), (-55.0, 0.0, -22.0), (-48.0, 0.0, 62.0), 8.0, bend=(-25.0, 0.0, 0.0))
    # Tail: a crescent of two lobes.
    add_fin(mesh, 'Shark', SHARK, (-160.0, 0.0, -52.0), (-190.0, 0.0, -56.0), (-245.0, 0.0, 15.0), 5.0, bend=(-10.0, 0.0, 0.0))
    add_fin(mesh, 'Shark', SHARK, (-160.0, 0.0, -58.0), (-190.0, 0.0, -56.0), (-235.0, 0.0, -110.0), 5.0)
    for s in (-1.0, 1.0):
        add_fin(mesh, 'Shark', SHARK, (65.0, s * 30.0, -78.0), (20.0, s * 30.0, -80.0), (0.0, s * 105.0, -100.0), 5.0)
    for s in (-1.0, 1.0):
        add_blob(mesh, 'Eye', EYE, (128.0, s * 31.0, -44.0), (6.0, 4.0, 6.0), rings=4, segments=7)
    return mesh


def build_dolphin():
    """Leaps along +X; its origin is the body's centre so it can be pitched through an arc."""
    mesh = Mesh()
    count = 22
    path = [(p[0], 0.0, p[2]) for p in _body_path(300.0, 150.0, -8.0, count)]
    profile = [math.sin(math.pi * min((i / (count - 1)) ** 0.8, 1.0)) ** 0.75 for i in range(count)]
    side = [3.0 + 30.0 * p for p in profile]
    up = [3.0 + 36.0 * p for p in profile]
    add_loft(mesh, 'Dolphin', DOLPHIN, path, side, up, segments=22, tri_material=_two_tone('Dolphin', DOLPHIN, -8.0))
    # The beak: a short rounded snout in front of the melon.
    add_loft(mesh, 'Dolphin', DOLPHIN, [(140.0, 0.0, -6.0), (165.0, 0.0, -9.0), (185.0, 0.0, -10.0)], [12.0, 9.0, 5.0], [9.0, 7.0, 4.0],
             segments=14, tri_material=_two_tone('Dolphin', DOLPHIN, -9.0))
    add_fin(mesh, 'Dolphin', DOLPHIN, (10.0, 0.0, 28.0), (-50.0, 0.0, 26.0), (-55.0, 0.0, 72.0), 6.0, bend=(-15.0, 0.0, 0.0))
    for s in (-1.0, 1.0):
        add_fin(mesh, 'Dolphin', DOLPHIN, (-125.0, 0.0, 0.0), (-150.0, 0.0, 0.0), (-185.0, s * 55.0, 6.0), 4.0)
        add_fin(mesh, 'Dolphin', DOLPHIN, (70.0, s * 22.0, -18.0), (40.0, s * 22.0, -20.0), (25.0, s * 60.0, -40.0), 4.0)
        add_blob(mesh, 'Eye', EYE, (118.0, s * 24.0, 2.0), (4.5, 3.0, 4.5), rings=6, segments=10)
    return mesh


def build_seagull():
    """Glides along +X, wings out; about 1.3 m wingspan."""
    mesh = Mesh()
    path = [(-30.0, 0.0, 2.0), (-15.0, 0.0, 0.0), (0.0, 0.0, 0.0), (15.0, 0.0, 1.0), (24.0, 0.0, 4.0), (30.0, 0.0, 6.0)]
    add_loft(mesh, 'Seagull', SEAGULL, path, [2.0, 7.0, 9.0, 8.0, 6.0, 3.0], [2.0, 7.0, 9.5, 8.5, 6.5, 3.0], segments=16)
    add_loft(mesh, 'Beak', BEAK, [(30.0, 0.0, 6.0), (36.0, 0.0, 5.0), (41.0, 0.0, 3.5)], [2.5, 1.8, 0.8], [2.0, 1.5, 0.6], segments=10)
    for s in (-1.0, 1.0):
        # A gull's M-shaped wing: up from the body to the wrist, then down and back to the tip.
        add_fin(mesh, 'SeagullWing', SEAGULL_WING, (8.0, s * 5.0, 3.0), (-8.0, s * 5.0, 3.0), (-6.0, s * 38.0, 14.0), 2.5)
        add_fin(mesh, 'SeagullWing', SEAGULL_WING, (2.0, s * 36.0, 13.0), (-10.0, s * 36.0, 13.0), (-22.0, s * 66.0, 4.0), 1.8)
        add_blob(mesh, 'Eye', EYE, (26.0, s * 4.5, 7.0), (1.4, 1.0, 1.4), rings=5, segments=8)
    add_fin(mesh, 'Seagull', SEAGULL, (-24.0, 0.0, 2.0), (-32.0, 0.0, 2.0), (-44.0, 0.0, 3.0), 1.5)
    return mesh


def build_rock():
    mesh = Mesh()
    _rock_cluster(mesh, (0.0, 0.0, -40.0), 160.0, seed=5, floor_z=-80.0)
    return mesh


def build_coral():
    mesh = Mesh()
    _coral_head(mesh, (0.0, 0.0, 0.0), 80.0, seed=2)
    return mesh


def build_boat():
    """A little cartoon sailing boat at anchor, sail furled on its boom; about 7 m long, bow along +X."""
    mesh = Mesh()
    count = 18
    path, side, up = [], [], []
    for i in range(count):
        t = i / (count - 1)
        x = -340.0 + 690.0 * t
        # A sheer that rises to a jaunty bow.
        path.append((x, 0.0, 20.0 + 35.0 * t ** 3))
        width = 145.0 * math.sin(math.pi * (0.12 + 0.86 * t)) ** 0.6 + 6.0
        side.append(width)
        up.append(70.0 * (1.0 - 0.45 * t ** 4) + 6.0)

    def hull_squash(i, angle):
        # Flatten the deck (top of the section) and keep a round bilge underneath.
        s = math.sin(angle)
        return 1.0 if s < 0 else 1.0 - 0.75 * s ** 2

    def hull_paint(c):
        return ('BoatTrim', TRIM) if c[2] > 26.0 and c[2] < 44.0 else ('BoatHull', HULL)
    add_loft(mesh, 'BoatHull', HULL, path, side, up, segments=28, tri_material=hull_paint, squash=hull_squash)
    # Cabin, mast, boom with a furled sail.
    add_blob(mesh, 'Wood', WOOD, (-40.0, 0.0, 70.0), (140.0, 85.0, 45.0), rings=10, segments=20, floor_z=48.0)
    add_loft(mesh, 'Wood', WOOD, [(60.0, 0.0, 50.0), (60.0, 0.0, 450.0), (60.0, 0.0, 900.0)], [7.0, 6.0, 4.0], [7.0, 6.0, 4.0], segments=10, helper=(1.0, 0.0, 0.0))
    add_loft(mesh, 'Wood', WOOD, [(60.0, 0.0, 170.0), (-120.0, 0.0, 175.0), (-300.0, 0.0, 180.0)], [5.0, 5.0, 4.0], [5.0, 5.0, 4.0], segments=10)
    add_loft(mesh, 'Sail', SAIL, [(50.0, 0.0, 186.0), (-100.0, 0.0, 192.0), (-280.0, 0.0, 192.0)], [16.0, 20.0, 9.0], [18.0, 22.0, 10.0], segments=14)
    add_blob(mesh, 'BoatTrim', TRIM, (60.0, 0.0, 905.0), (10.0, 10.0, 10.0), rings=6, segments=10)
    return mesh


def build_spray_puff():
    """A 1 m smooth ball for the wake's spray puffs (UBoardWakeComponent scales it to a few cm):
    about 100 triangles instead of the engine sphere's thousands, as there can be 320 at once."""
    mesh = Mesh()
    add_blob(mesh, 'Spray', (1.0, 1.0, 1.0), (0.0, 0.0, 0.0), (50.0, 50.0, 50.0), rings=6, segments=10)
    return mesh


def generate_spot(output_dir):
    """Writes the scenery OBJs and returns {asset name: path}."""
    os.makedirs(output_dir, exist_ok=True)
    builders = {
        'SM_Island': build_island,
        'SM_Sandbar': build_sandbar,
        'SM_IslandShallows': build_island_shallows,
        'SM_SandbarShallows': build_sandbar_shallows,
        'SM_Shark': build_shark,
        'SM_Dolphin': build_dolphin,
        'SM_Seagull': build_seagull,
        'SM_Rock': build_rock,
        'SM_Coral': build_coral,
        'SM_Boat': build_boat,
        'SM_SprayPuff': build_spray_puff,
    }
    paths = {}
    for name, builder in builders.items():
        path = os.path.join(output_dir, name[3:].lower() + '.obj')
        mesh = builder()
        mesh.write(path)
        paths[name] = path
        print(f'{name}: {mesh.triangle_count()} triangles, materials {sorted(mesh.colors)}')
    return paths


if __name__ == '__main__':
    import sys
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Saved', 'Geometry')
    for name, path in generate_spot(out).items():
        print(f'{name}: {path}')
