"""Procedural geometry helpers (the Mesh class, tubes, ellipsoids) and the gear preview's backdrop.
The board is built in Blender (scripts/blender/board/build_board.py).
The kites, control bar and chicken loop are in kite_meshes.py; the riders are in rider_meshes.py.

Pure Python (no Unreal imports), so it runs under the editor's Python and under a plain
interpreter. scripts/editor/import_geometry.py calls generate_all() and imports the results.

Positions are in centimetres.
"""
import math
import os


class Mesh:
    """Triangle soup with one material name per triangle; writes OBJ + MTL with smooth normals per part."""

    def __init__(self):
        self.vertices = []   # (x, y, z)
        self.uvs = []        # (u, v)
        self.normals = []    # (x, y, z)
        self.triangles = {}  # material -> [(i0, i1, i2)] zero-based
        self.colors = {}     # material -> (r, g, b) for the MTL preview colour

    def add_part(self, material, color, positions, uvs, triangles, double_sided=False):
        """Adds a part with its own vertices; normals are averaged over the part's triangles."""
        self.colors[material] = color
        sides = [1.0, -1.0] if double_sided else [1.0]
        for side in sides:
            base = len(self.vertices)
            normals = [[0.0, 0.0, 0.0] for _ in positions]
            ordered = [(a, b, c) if side > 0 else (a, c, b) for a, b, c in triangles]
            for a, b, c in ordered:
                pa, pb, pc = positions[a], positions[b], positions[c]
                ux, uy, uz = pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]
                vx, vy, vz = pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2]
                nx, ny, nz = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
                for index in (a, b, c):
                    normals[index][0] += nx
                    normals[index][1] += ny
                    normals[index][2] += nz
            for position, uv, normal in zip(positions, uvs, normals):
                length = math.sqrt(sum(n * n for n in normal)) or 1.0
                self.vertices.append(position)
                self.uvs.append(uv)
                self.normals.append((normal[0] / length, normal[1] / length, normal[2] / length))
            self.triangles.setdefault(material, []).extend((a + base, b + base, c + base) for a, b, c in ordered)

    def write(self, obj_path):
        mtl_path = os.path.splitext(obj_path)[0] + '.mtl'
        with open(mtl_path, 'w') as f:
            for material, color in self.colors.items():
                f.write(f'newmtl {material}\nKd {color[0]:.3f} {color[1]:.3f} {color[2]:.3f}\n\n')
        with open(obj_path, 'w') as f:
            f.write(f'mtllib {os.path.basename(mtl_path)}\n')
            for v in self.vertices:
                f.write(f'v {v[0]:.4f} {v[1]:.4f} {v[2]:.4f}\n')
            for vt in self.uvs:
                f.write(f'vt {vt[0]:.4f} {vt[1]:.4f}\n')
            for vn in self.normals:
                f.write(f'vn {vn[0]:.4f} {vn[1]:.4f} {vn[2]:.4f}\n')
            for material, triangles in self.triangles.items():
                f.write(f'usemtl {material}\n')
                for a, b, c in triangles:
                    f.write(f'f {a + 1}/{a + 1}/{a + 1} {b + 1}/{b + 1}/{b + 1} {c + 1}/{c + 1}/{c + 1}\n')


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def _scale(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _normalize(a):
    length = math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]) or 1.0
    return (a[0] / length, a[1] / length, a[2] / length)


def _frame(direction):
    """Two unit vectors perpendicular to direction and to each other."""
    direction = _normalize(direction)
    helper = (0.0, 0.0, 1.0) if abs(direction[2]) < 0.9 else (1.0, 0.0, 0.0)
    side = _normalize(_cross(helper, direction))
    up = _cross(direction, side)
    return side, up


def add_tube(mesh, material, color, path, radii, segments=24, capped=True):
    """A tube through the points of path with a radius at each point."""
    positions, uvs, triangles = [], [], []
    count = len(path)
    for i, point in enumerate(path):
        tangent = _sub(path[min(i + 1, count - 1)], path[max(i - 1, 0)])
        side, up = _frame(tangent)
        for j in range(segments):
            angle = 2.0 * math.pi * j / segments
            offset = _add(_scale(side, math.cos(angle) * radii[i]), _scale(up, math.sin(angle) * radii[i]))
            positions.append(_add(point, offset))
            uvs.append((i / max(count - 1, 1), j / segments))
    for i in range(count - 1):
        for j in range(segments):
            a = i * segments + j
            b = i * segments + (j + 1) % segments
            c = (i + 1) * segments + (j + 1) % segments
            d = (i + 1) * segments + j
            triangles.append((a, c, b))
            triangles.append((a, d, c))
    if capped:
        for end, ring_start, flip in ((0, 0, False), (count - 1, (count - 1) * segments, True)):
            centre = len(positions)
            positions.append(path[end])
            uvs.append((0.5, 0.5))
            for j in range(segments):
                a = ring_start + j
                b = ring_start + (j + 1) % segments
                triangles.append((centre, a, b) if flip else (centre, b, a))
    mesh.add_part(material, color, positions, uvs, triangles)


def add_ellipsoid(mesh, material, color, centre, radii, rings=16, segments=24):
    positions, uvs, triangles = [], [], []
    for i in range(rings + 1):
        phi = math.pi * i / rings
        for j in range(segments):
            theta = 2.0 * math.pi * j / segments
            positions.append((
                centre[0] + radii[0] * math.sin(phi) * math.cos(theta),
                centre[1] + radii[1] * math.sin(phi) * math.sin(theta),
                centre[2] + radii[2] * math.cos(phi)))
            uvs.append((j / segments, i / rings))
    for i in range(rings):
        for j in range(segments):
            a = i * segments + j
            b = i * segments + (j + 1) % segments
            c = (i + 1) * segments + (j + 1) % segments
            d = (i + 1) * segments + j
            triangles.append((a, c, b))
            triangles.append((a, d, c))
    mesh.add_part(material, color, positions, uvs, triangles)


# The kites, the control bar and the chicken loop are in kite_meshes.py.


# The board is built in Blender: scripts/blender/board/build_board.py, imported by import_board.py.


# The spot scenery (islands, sandbars, sea life, boat, clouds) is built by world_props.py.


def build_preview_backdrop():
    """A 1 m square card facing +X: the sky behind the gear preview, scaled in C++. The importer flips V,
    so v = 1 here is the top of the card, v = 0 in the material."""
    mesh = Mesh()
    positions = [(0.0, -50.0, 50.0), (0.0, 50.0, 50.0), (0.0, 50.0, -50.0), (0.0, -50.0, -50.0)]
    uvs = [(0.0, 1.0), (1.0, 1.0), (1.0, 0.0), (0.0, 0.0)]
    mesh.add_part('PreviewBackdrop', (0.5, 0.75, 0.9), positions, uvs, [(0, 2, 1), (0, 3, 2)], double_sided=True)
    return mesh


def generate_preview(output_dir):
    """Writes the gear preview's OBJs and returns {asset name: path}."""
    os.makedirs(output_dir, exist_ok=True)
    paths = {'SM_PreviewBackdrop': os.path.join(output_dir, 'preview_backdrop.obj')}
    build_preview_backdrop().write(paths['SM_PreviewBackdrop'])
    return paths


def generate_all(output_dir):
    """Writes every OBJ and returns {asset name: path}."""
    os.makedirs(output_dir, exist_ok=True)
    import kite_meshes  # the kites, bar and chicken loop; imported here as it uses this module's Mesh
    return kite_meshes.generate(output_dir)


if __name__ == '__main__':
    import sys
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Saved', 'Geometry')
    for name, path in {**generate_all(out), **generate_preview(out)}.items():
        print(f'{name}: {path}')
