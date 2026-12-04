"""Canopy graphics for each kite model and the gear palette, drawn in pure Python and written as PNG.

    python3 scripts/editor/kite_textures.py <out dir>      # to look at them before importing

import_geometry.py calls write_canopy() and write_palette() and imports the results. No ImageMagick or
other libraries: polygons are filled with 4x vertical supersampling and exact horizontal coverage.

Canopy texture space: u across the span (0 the left wingtip, 1 the right), v down the chord (0 the
leading edge at the top of the image, 1 the trailing edge). kite_meshes.py maps the canopy the same
way, so the struts are at u = (s + 1) / 2 for each strut's span position s. Designs are brand-free:
colour panels, chevrons and stripes, the panel seams, and the Dacron reinforcements real canopies have.
"""
import math
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kite_meshes  # noqa: E402

CANOPY_WIDTH, CANOPY_HEIGHT = 2048, 1024


def hex_rgb(code):
    code = code.lstrip('#')
    return tuple(int(code[i:i + 2], 16) for i in (0, 2, 4))


class Canvas:
    def __init__(self, width, height, background):
        self.width, self.height = width, height
        self.rows = [bytearray(bytes(background) * width) for _ in range(height)]

    def _spans(self, edges, y):
        xs = []
        for (x0, y0), (x1, y1) in edges:
            if (y0 <= y < y1) or (y1 <= y < y0):
                xs.append(x0 + (y - y0) * (x1 - x0) / (y1 - y0))
        xs.sort()
        return [(xs[i], xs[i + 1]) for i in range(0, len(xs) - 1, 2)]

    def polygon(self, points, colour, alpha=1.0):
        """Fills a polygon given in pixels (even-odd), blended at alpha, antialiased."""
        edges = list(zip(points, points[1:] + points[:1]))
        top = max(0, int(math.floor(min(p[1] for p in points))))
        bottom = min(self.height - 1, int(math.ceil(max(p[1] for p in points))))
        r, g, b = colour
        solid = bytes((r, g, b))
        subs = (0.125, 0.375, 0.625, 0.875)
        for row_index in range(top, bottom + 1):
            sub_spans = [self._spans(edges, row_index + o) for o in subs]
            if not any(sub_spans):
                continue
            row = self.rows[row_index]
            # Pixels every sub-row covers completely are filled in one go; the rest are blended by coverage.
            inner = None
            for spans in sub_spans:
                full = [(math.ceil(x0), math.floor(x1)) for x0, x1 in spans if math.floor(x1) > math.ceil(x0)]
                inner = full if inner is None else [(max(a0, b0), min(a1, b1)) for a0, a1 in inner for b0, b1 in full if min(a1, b1) > max(a0, b0)]
            inner = [(max(0, a), min(self.width, b)) for a, b in (inner or []) if min(self.width, b) > max(0, a)]
            if alpha >= 1.0:
                for a, b in inner:
                    row[a * 3:b * 3] = solid * (b - a)
            else:
                for a, b in inner:
                    for x in range(a, b):
                        self._blend(row, x, colour, alpha)
            # Partly covered pixels.
            lo = max(0, int(math.floor(min(x0 for spans in sub_spans for x0, _ in spans))))
            hi = min(self.width - 1, int(math.ceil(max(x1 for spans in sub_spans for _, x1 in spans))))
            x = lo
            while x <= hi:
                if any(a <= x < b for a, b in inner):
                    x = next(b for a, b in inner if a <= x < b)
                    continue
                cover = 0.0
                for spans in sub_spans:
                    for x0, x1 in spans:
                        cover += max(0.0, min(x1, x + 1) - max(x0, x))
                cover *= 0.25
                if cover > 0.0:
                    self._blend(row, x, colour, alpha * min(cover, 1.0))
                x += 1

    @staticmethod
    def _blend(row, x, colour, a):
        i = x * 3
        row[i] = int(row[i] + (colour[0] - row[i]) * a + 0.5)
        row[i + 1] = int(row[i + 1] + (colour[1] - row[i + 1]) * a + 0.5)
        row[i + 2] = int(row[i + 2] + (colour[2] - row[i + 2]) * a + 0.5)

    def write_png(self, path):
        raw = b''.join(b'\x00' + bytes(row) for row in self.rows)

        def chunk(tag, data):
            return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)

        with open(path, 'wb') as f:
            f.write(b'\x89PNG\r\n\x1a\n')
            f.write(chunk(b'IHDR', struct.pack('>IIBBBBB', self.width, self.height, 8, 2, 0, 0, 0)))
            f.write(chunk(b'IDAT', zlib.compress(raw, 6)))
            f.write(chunk(b'IEND', b''))


class CanopyPainter:
    """Draws in canopy (u, v) space, mirrored about the centre line where asked."""

    def __init__(self, design, background):
        self.design = design
        self.canvas = Canvas(CANOPY_WIDTH, CANOPY_HEIGHT, hex_rgb(background))
        self.struts = [(s + 1.0) * 0.5 for s in design.strut_positions()]
        self.ribs = [(s + 1.0) * 0.5 for s in design.ribs()]

    def px(self, uv):
        return (uv[0] * CANOPY_WIDTH, uv[1] * CANOPY_HEIGHT)

    def shape(self, uvs, colour, alpha=1.0, mirror=True):
        self.canvas.polygon([self.px(p) for p in uvs], hex_rgb(colour), alpha)
        if mirror:
            self.canvas.polygon([self.px((1.0 - u, v)) for u, v in reversed(uvs)], hex_rgb(colour), alpha)

    def band(self, u0, u1, v0, v1, colour, alpha=1.0, mirror=False):
        self.shape([(u0, v0), (u1, v0), (u1, v1), (u0, v1)], colour, alpha, mirror)

    def stripe(self, points, width, colour, alpha=1.0, mirror=True):
        """A ribbon of the given width in v units along a polyline of (u, v) points."""
        left, right = [], []
        for i, (u, v) in enumerate(points):
            a = points[max(i - 1, 0)]
            b = points[min(i + 1, len(points) - 1)]
            du, dv = (b[0] - a[0]) * CANOPY_WIDTH, (b[1] - a[1]) * CANOPY_HEIGHT
            length = math.hypot(du, dv) or 1.0
            nu, nv = -dv / length * width * 0.5 * CANOPY_HEIGHT / CANOPY_WIDTH, du / length * width * 0.5
            left.append((u + nu, v + nv))
            right.append((u - nu, v - nv))
        self.shape(left + list(reversed(right)), colour, alpha, mirror)

    def finish(self, seam='#000000', trailing_edge='#1a1a1a', patch='#f4f4ef'):
        """The details every canopy has: panel seams, strut sleeves showing through, the trailing edge
        binding and the Dacron patches where the struts end and the bridle pulls."""
        for u in self.struts:
            self.band(u - 0.0035, u + 0.0035, 0.0, 0.9, seam, 0.12)
            # Strut end patch.
            self.shape([(u - 0.012, 0.86), (u + 0.012, 0.86), (u + 0.008, 0.95), (u - 0.008, 0.95)], patch, 0.9, mirror=False)
        # Chordwise panel seams: a canopy is sewn from panels running across each section between struts.
        for lo, hi in zip(self.ribs, self.ribs[1:]):
            for v in (0.3, 0.58):
                self.stripe([(lo, v - 0.02), ((lo + hi) * 0.5, v), (hi, v - 0.02)], 0.0022, seam, 0.14, mirror=False)
        # Leading edge seam where the canopy meets the tube, and the trailing edge binding.
        self.band(0.0, 1.0, 0.035, 0.04, seam, 0.25)
        self.band(0.0, 1.0, 0.975, 1.0, trailing_edge, 1.0)
        # Wingtip reinforcement.
        self.band(0.0, 0.006, 0.0, 1.0, patch, 0.9)
        self.band(0.994, 1.0, 0.0, 1.0, patch, 0.9)


def paint_loop(p):
    """All-round: white canopy, navy wingtips, a lime chevron with a teal edge pointing at the leading edge."""
    p.shape([(0.0, 0.0), (0.16, 0.0), (0.21, 1.0), (0.0, 1.0)], '#13284a')
    p.shape([(0.16, 0.0), (0.185, 0.0), (0.235, 1.0), (0.21, 1.0)], '#12a5a0')
    # Chevron: from the trailing edge near the tips to a point at the centre near the leading edge.
    chevron = [(0.5, 0.18), (0.27, 1.0), (0.36, 1.0), (0.5, 0.48)]
    p.shape(chevron, '#b9e21c')
    p.shape([(0.5, 0.12), (0.255, 1.0), (0.27, 1.0), (0.5, 0.18)], '#12a5a0')
    p.band(0.43, 0.57, 0.62, 0.66, '#13284a')
    p.finish(trailing_edge='#13284a')


def paint_boost(p):
    """Big air: charcoal outer canopy, an orange-to-red flare sweeping out from a white centre."""
    stops = ['#ff6a13', '#ff5418', '#f9401d', '#ee2f22', '#dc2027']
    for i, colour in enumerate(stops):
        u0 = 0.2 + 0.055 * i
        p.shape([(u0, 0.0), (u0 + 0.06, 0.0), (u0 + 0.13, 1.0), (u0 + 0.07, 1.0)], colour)
    p.shape([(0.0, 0.0), (0.2, 0.0), (0.27, 1.0), (0.0, 1.0)], '#24262b')
    # The white centre with a sharp V into the leading edge.
    p.shape([(0.475, 0.0), (0.5, 0.0), (0.5, 1.0), (0.47, 1.0), (0.44, 0.55)], '#f2f2ee')
    p.stripe([(0.34, 0.0), (0.44, 0.55), (0.47, 1.0)], 0.012, '#24262b')
    p.stripe([(0.05, 0.62), (0.2, 0.7), (0.28, 0.82)], 0.03, '#ffb000')
    p.finish(trailing_edge='#24262b')


def paint_freestyle(p):
    """Freestyle C: bold red, white and black blocks with square, graphic tips."""
    p.band(0.0, 0.12, 0.0, 1.0, '#111214', mirror=True)
    p.band(0.12, 0.135, 0.0, 1.0, '#d62226', mirror=True)
    # Red centre panel with a black diagonal slash on each side.
    p.shape([(0.39, 0.0), (0.5, 0.0), (0.5, 1.0), (0.33, 1.0)], '#d62226')
    p.shape([(0.31, 0.0), (0.36, 0.0), (0.3, 1.0), (0.25, 1.0)], '#111214')
    p.shape([(0.2, 0.25), (0.28, 0.25), (0.26, 0.4), (0.18, 0.4)], '#d62226')
    p.band(0.42, 0.58, 0.42, 0.47, '#f4f4f0')
    p.finish(trailing_edge='#111214')


def paint_wave(p):
    """Wave: light aqua fading to white, a coral wave line running across the span."""
    stops = ['#2fc6dc', '#5ad2e2', '#86dde8', '#b1e8ef', '#dcf4f6']
    for i, colour in enumerate(stops):
        u0 = 0.06 * i
        p.shape([(u0, 0.0), (u0 + 0.075, 0.0), (u0 + 0.1, 1.0), (u0 + 0.025, 1.0)], colour)
    # One and a half waves from the tip to the centre line, level there so the two halves meet smoothly.
    curve = [(0.02 * i, 0.62 - 0.12 * math.sin(0.02 * i / 0.5 * math.pi * 1.5)) for i in range(26)]
    p.stripe(curve, 0.05, '#ff605c')
    p.stripe([(u, v + 0.07) for u, v in curve], 0.014, '#163a5a')
    p.band(0.47, 0.53, 0.18, 0.3, '#163a5a')
    p.finish(trailing_edge='#163a5a')


CANOPIES = {
    # texture asset: (kite mesh, background, painter)
    'loop': ('SM_Kite', '#f2f2ee', paint_loop),
    'boost': ('SM_KiteBoost', '#2b2d33', paint_boost),
    'freestyle': ('SM_KiteFreestyle', '#f4f4f0', paint_freestyle),
    'wave': ('SM_KiteWave', '#f2f8f8', paint_wave),
}


def write_canopy(path, scheme):
    asset, background, painter = CANOPIES[scheme]
    p = CanopyPainter(kite_meshes.DESIGNS[asset], background)
    painter(p)
    p.canvas.write_png(path)
    print(f'Wrote {path}')


def write_palette(path):
    """The gear palette: 16 x 16 pixel swatches on an 8 x 8 grid (kite_meshes.PALETTE)."""
    cell = 16
    size = cell * kite_meshes.PALETTE_GRID
    canvas = Canvas(size, size, (255, 0, 255))
    for index, colour in kite_meshes.PALETTE.values():
        column, row = index % kite_meshes.PALETTE_GRID, index // kite_meshes.PALETTE_GRID
        x0, y0 = column * cell, row * cell
        canvas.polygon([(x0, y0), (x0 + cell, y0), (x0 + cell, y0 + cell), (x0, y0 + cell)], colour)
    canvas.write_png(path)
    print(f'Wrote {path}')


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else '.'
    os.makedirs(out, exist_ok=True)
    for scheme in CANOPIES:
        write_canopy(os.path.join(out, f'kite_canopy_{scheme}.png'), scheme)
    write_palette(os.path.join(out, 'kite_gear_palette.png'))
