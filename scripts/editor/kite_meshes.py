"""Procedural kites, control bar and chicken loop: modern leading-edge inflatable (LEI) kitesurfing gear.

Pure Python (no Unreal imports). generate_mesh_objs.generate_all() calls generate() to write the OBJs;
import_geometry.py imports them, adds the line sockets from mesh_sockets(), and kite_textures.py draws
the canopy graphics and the gear palette to match.

Kite frame, in centimetres: X towards the leading edge, Y along the span (+ the right wingtip),
Z out along the lines, away from the rider. The origin is the middle of the leading edge.

Each model is drawn at UKiteComponent::ReferenceAreaM2 (12 m2) of canopy cloth (its flat area), so the C++ scale
sqrt(area / 12) shows the size the simulation flies. The models differ the way the real categories do:
the aspect ratio (flat span squared over area), the arc, the sweep and shape of the wingtips, and the
number of struts. The simulation itself only knows the area and KiteGear::GetTraits.

The look is stylised but natural, for a cartoon game read on a phone: smooth normals throughout, a chunky
leading edge and struts, gentle billow between the struts and bold colour blocks on the canopy.

Material slots on each kite: the canopy (its own texture, KiteCanopy*), the Dacron tubes and hardware
(KiteGear, the shared palette texture) and the bridle (KiteBridle, thin lines thickened with distance).
"""
import math
import os

from generate_mesh_objs import Mesh

KITE_AREA_M2 = 12.0   # UKiteComponent::ReferenceAreaM2

# ----------------------------------------------------------------------------------------------
# The gear palette: an 8 x 8 grid of flat colour swatches in one small texture (kite_textures.py),
# shared by the tubes, the hardware, the bar and the chicken loop, so all of them draw with one material.
# ----------------------------------------------------------------------------------------------

PALETTE_GRID = 8
PALETTE = {
    # name: (index, sRGB 0-255)
    'dacron_white': (0, (236, 236, 230)),
    'dacron_grey': (1, (150, 154, 158)),
    'dacron_dark': (2, (44, 47, 52)),
    'black': (3, (16, 16, 18)),
    'grip': (4, (34, 36, 40)),
    'red': (5, (214, 34, 38)),
    'blue': (6, (40, 92, 190)),
    'line': (7, (222, 222, 216)),
    'navy': (8, (18, 36, 72)),
    'lime': (9, (178, 222, 30)),
    'orange': (10, (255, 106, 20)),
    'teal': (11, (16, 160, 160)),
    'aqua': (12, (40, 200, 220)),
    'coral': (13, (255, 96, 92)),
    'yellow': (14, (255, 206, 30)),
    'steel': (15, (190, 194, 198)),
    'charcoal': (16, (62, 64, 70)),
    'purple': (17, (104, 60, 170)),
}


def palette_uv(name):
    """OBJ texture coordinate of a swatch's centre. The importer flips V: OBJ v = 1 is the top of the image."""
    index = PALETTE[name][0]
    column, row = index % PALETTE_GRID, index // PALETTE_GRID
    return ((column + 0.5) / PALETTE_GRID, 1.0 - (row + 0.5) / PALETTE_GRID)


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def _scale(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def _dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _length(a):
    return math.sqrt(_dot(a, a))


def _normalize(a):
    length = _length(a) or 1.0
    return (a[0] / length, a[1] / length, a[2] / length)


def _lerp(a, b, t):
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)


def _perpendicular(direction):
    helper = (0.0, 0.0, 1.0) if abs(direction[2]) < 0.9 else (1.0, 0.0, 0.0)
    return _normalize(_cross(direction, helper))


def add_tube(mesh, material, swatch, centres, radii, references=None, sides=10, cap_start=True, cap_end=True):
    """A tube through centres with a radius at each, in one palette colour, with rounded ends.

    references gives a direction per point that the rings keep their orientation to (the kite's surface
    normal for the leading edge and the struts), so the tube does not twist where it turns steeply."""
    count = len(centres)
    uv = palette_uv(swatch)
    rings = []   # (centre, radius, side, up, tangent)
    for i in range(count):
        tangent = _normalize(_sub(centres[min(i + 1, count - 1)], centres[max(i - 1, 0)]))
        reference = references[i] if references else _perpendicular(tangent)
        side = _cross(tangent, reference)
        if _length(side) < 1e-4:
            side = _perpendicular(tangent)
        side = _normalize(side)
        up = _cross(side, tangent)
        rings.append((centres[i], radii[i], side, up, tangent))

    def cap_rings(ring, direction):
        centre, radius, side, up, tangent = ring
        out = []
        for k in (1, 2):
            angle = math.radians(32.0 * k)
            out.append((_add(centre, _scale(tangent, direction * radius * math.sin(angle))), radius * math.cos(angle), side, up, tangent))
        pole = _add(centre, _scale(tangent, direction * radius))
        return out, pole

    start_pole = end_pole = None
    if cap_start:
        extra, start_pole = cap_rings(rings[0], -1.0)
        rings = list(reversed(extra)) + rings
    if cap_end:
        extra, end_pole = cap_rings(rings[-1], 1.0)
        rings = rings + extra

    positions, uvs, triangles = [], [], []
    for centre, radius, side, up, _ in rings:
        for j in range(sides):
            angle = 2.0 * math.pi * j / sides
            positions.append(_add(centre, _add(_scale(side, math.cos(angle) * radius), _scale(up, math.sin(angle) * radius))))
            uvs.append(uv)
    for i in range(len(rings) - 1):
        for j in range(sides):
            a = i * sides + j
            b = i * sides + (j + 1) % sides
            c = (i + 1) * sides + (j + 1) % sides
            d = (i + 1) * sides + j
            triangles.append((a, b, c))
            triangles.append((a, c, d))
    for pole, ring_start, flip in ((start_pole, 0, True), (end_pole, (len(rings) - 1) * sides, False)):
        if pole is None:
            continue
        centre_index = len(positions)
        positions.append(pole)
        uvs.append(uv)
        for j in range(sides):
            a = ring_start + j
            b = ring_start + (j + 1) % sides
            triangles.append((centre_index, b, a) if flip else (centre_index, a, b))
    mesh.add_part(material, PALETTE[swatch][1], positions, uvs, triangles)


def add_line(mesh, material, swatch, start, end, radius):
    """A thin straight line: a three-sided prism, thickened on screen at a distance by its material."""
    add_tube(mesh, material, swatch, [start, end], [radius, radius], sides=3, cap_start=False, cap_end=False)


def add_bead(mesh, material, swatch, centre, radius):
    """A small knot, pulley or ring: a low-poly ball."""
    add_tube(mesh, material, swatch, [_add(centre, (radius * 0.5, 0.0, 0.0)), _add(centre, (-radius * 0.5, 0.0, 0.0))],
             [radius * 0.85, radius * 0.85], sides=6)


# ----------------------------------------------------------------------------------------------
# Kite designs
# ----------------------------------------------------------------------------------------------

class KiteDesign:
    """One kite model's shape. Lengths that scale with the kite are fractions of the centre chord."""

    def __init__(self, asset, canopy_material, **kw):
        self.asset = asset
        self.canopy_material = canopy_material
        self.aspect_ratio = kw.get('aspect_ratio', 4.8)          # flat span^2 / flat area
        self.struts = kw.get('struts', (0.0, 0.5))               # span positions of the struts, one side (0 = the centre strut)
        self.tip_chord = kw.get('tip_chord', 0.42)               # chord at the tip, before the tip rounds off, over the centre chord
        self.chord_power = kw.get('chord_power', 1.6)            # how late along the span the chord narrows
        self.sweep = kw.get('sweep', 0.32)                       # leading edge sweep back at the tip, over the centre chord
        self.sweep_power = kw.get('sweep_power', 1.8)
        self.tip_curl = kw.get('tip_curl', 0.18)                 # how far the leading edge curls back round the tip
        self.tip_curl_start = kw.get('tip_curl_start', 0.84)
        self.arc_tip_deg = kw.get('arc_tip_deg', 82.0)           # the canopy's angle from flat at the wingtip
        self.arc_linear = kw.get('arc_linear', 0.7)              # 1: a round arc; less: flatter middle, tighter tips
        self.camber = kw.get('camber', 0.085)
        self.billow = kw.get('billow', 0.035)                    # canopy bulge between struts, over the panel's width
        self.scallop = kw.get('scallop', 0.035)                  # trailing edge cut in between struts, over the chord
        self.le_radius = kw.get('le_radius', 13.0)               # cm at 12 m2
        self.le_tip_radius = kw.get('le_tip_radius', 5.0)
        self.strut_radius = kw.get('strut_radius', 7.0)
        self.strut_end = kw.get('strut_end', 0.88)               # chord fraction where a strut stops
        self.back_line_v = kw.get('back_line_v', 0.9)            # where on the tip chord the steering line's pigtail is
        self.bridle_drop = kw.get('bridle_drop', 180.0)          # cm from the bridle points down to the front line knot
        self.bridle_attach = kw.get('bridle_attach', (0.08, 0.3, 0.52))   # leading edge bridle points, one side
        self.bridle_pulleys = kw.get('bridle_pulleys', True)
        self.le_colours = kw.get('le_colours', ((0.0, 1.0, 'dacron_white'),))   # (from |s|, to |s|, swatch)
        self.strut_colour = kw.get('strut_colour', 'dacron_white')
        self.hardware_colour = kw.get('hardware_colour', 'black')
        self.texture = kw.get('texture', 'loop')                 # kite_textures.py design

    # The ribs are where the canopy is held: the struts and the wingtips. Panels lie between them.
    def ribs(self):
        positive = sorted(s for s in self.struts if s > 0.0)
        ribs = [-1.0] + [-s for s in reversed(positive)] + ([0.0] if 0.0 in self.struts else []) + positive + [1.0]
        return ribs

    def strut_positions(self):
        positive = sorted(s for s in self.struts if s > 0.0)
        return [-s for s in reversed(positive)] + ([0.0] if 0.0 in self.struts else []) + positive


DESIGNS = {
    # All-round three-strut delta-hybrid: the reference kite, quick in loops. Rounded, moderately swept tips.
    'SM_Kite': KiteDesign(
        'SM_Kite', 'KiteCanopy', aspect_ratio=4.6, struts=(0.0, 0.52), tip_chord=0.4, chord_power=1.6,
        sweep=0.3, sweep_power=1.8, tip_curl=0.16, tip_curl_start=0.82, arc_tip_deg=84.0, arc_linear=0.72,
        camber=0.085, billow=0.04, scallop=0.04, le_radius=15.6, le_tip_radius=6.0, strut_radius=9.1,
        bridle_drop=180.0, bridle_attach=(0.08, 0.3, 0.52), back_line_v=0.88,
        le_colours=((0.0, 0.12, 'dacron_dark'), (0.12, 0.78, 'dacron_white'), (0.78, 1.0, 'navy')),
        strut_colour='dacron_white', texture='loop'),
    # Big air: five struts, high aspect ratio, a flat middle and long swept tips for glide and hangtime.
    'SM_KiteBoost': KiteDesign(
        'SM_KiteBoost', 'KiteCanopyBoost', aspect_ratio=5.6, struts=(0.0, 0.32, 0.62), tip_chord=0.3, chord_power=1.35,
        sweep=0.42, sweep_power=2.2, tip_curl=0.13, tip_curl_start=0.86, arc_tip_deg=88.0, arc_linear=0.55,
        camber=0.09, billow=0.035, scallop=0.035, le_radius=15.0, le_tip_radius=5.0, strut_radius=8.5,
        bridle_drop=240.0, bridle_attach=(0.06, 0.24, 0.44, 0.64), back_line_v=0.9,
        le_colours=((0.0, 0.62, 'charcoal'), (0.62, 1.0, 'orange')),
        strut_colour='charcoal', hardware_colour='black', texture='boost'),
    # Freestyle C: five struts, a deep round arc with square tips; a short bridle so the lines go slack after the pop.
    'SM_KiteFreestyle': KiteDesign(
        'SM_KiteFreestyle', 'KiteCanopyFreestyle', aspect_ratio=5.0, struts=(0.0, 0.34, 0.66), tip_chord=0.68, chord_power=2.6,
        sweep=0.1, sweep_power=2.0, tip_curl=0.0, tip_curl_start=1.0, arc_tip_deg=102.0, arc_linear=0.95,
        camber=0.08, billow=0.03, scallop=0.03, le_radius=16.2, le_tip_radius=9.0, strut_radius=9.1,
        bridle_drop=95.0, bridle_attach=(0.14, 0.4), bridle_pulleys=False, back_line_v=0.82,
        le_colours=((0.0, 0.18, 'red'), (0.18, 1.0, 'dacron_white')),
        strut_colour='dacron_white', texture='freestyle'),
    # Wave: two struts and no centre strut, light, low aspect, strongly swept back to drift and turn on low power.
    'SM_KiteWave': KiteDesign(
        'SM_KiteWave', 'KiteCanopyWave', aspect_ratio=4.1, struts=(0.38,), tip_chord=0.32, chord_power=1.2,
        sweep=0.55, sweep_power=1.6, tip_curl=0.14, tip_curl_start=0.82, arc_tip_deg=90.0, arc_linear=0.62,
        camber=0.08, billow=0.05, scallop=0.05, le_radius=13.8, le_tip_radius=5.4, strut_radius=7.8,
        bridle_drop=190.0, bridle_attach=(0.1, 0.38, 0.6), back_line_v=0.9,
        le_colours=((0.0, 0.85, 'dacron_grey'), (0.85, 1.0, 'aqua')),
        strut_colour='dacron_grey', texture='wave'),
}


class KiteShape:
    """The canopy surface of a design at 12 m2: leading edge, arc, chord and the point at any (s, v)."""

    def __init__(self, design):
        self.d = design
        self._arc_table = self._build_arc_table()
        # Fit the span and the chord to the aspect ratio and the area (see the module notes).
        area_cm2 = KITE_AREA_M2 * 1.0e4
        integral = self._chord_integral()
        self.half_span = math.sqrt(design.aspect_ratio * area_cm2) * 0.5      # half the flat span, along the arc
        self.centre_chord = area_cm2 / (self.half_span * integral)
        # A kite's flat area is its cloth laid flat: the canopy's surface, camber and billow included. Scale
        # the whole kite so that is exactly the reference area, keeping its aspect ratio.
        fit = math.sqrt(area_cm2 / self.surface_area_cm2())
        self.half_span *= fit
        self.centre_chord *= fit

    # Shape functions of |s|, in units of the centre chord.
    def _base_chord(self, a):
        return 1.0 - (1.0 - self.d.tip_chord) * a ** self.d.chord_power

    def _curl(self, a):
        if a <= self.d.tip_curl_start:
            return 0.0
        r = (a - self.d.tip_curl_start) / (1.0 - self.d.tip_curl_start)
        return self.d.tip_curl * r * r

    def _panel(self, s):
        """(t, width in s) of the panel s lies in, t from 0 at one rib to 1 at the next."""
        ribs = self.d.ribs()
        for lo, hi in zip(ribs, ribs[1:]):
            if lo <= s <= hi:
                return (s - lo) / (hi - lo), hi - lo
        return 0.0, 0.0

    def _scallop_factor(self, s):
        t, _ = self._panel(s)
        return 1.0 - self.d.scallop * math.sin(math.pi * t)

    def _chord_unit(self, s):
        a = abs(s)
        return (self._base_chord(a) - self._curl(a)) * self._scallop_factor(s)

    def _chord_integral(self):
        steps = 2000
        total = 0.0
        for i in range(steps):
            s = -1.0 + (i + 0.5) * 2.0 / steps
            total += self._chord_unit(s) * 2.0 / steps
        return total

    def _theta(self, s):
        lin = self.d.arc_linear
        return math.radians(self.d.arc_tip_deg) * (lin * s + (1.0 - lin) * s ** 3)

    def _build_arc_table(self, steps=400):
        """Unit-span arc: (y, z) at |s| = i / steps for a half span of 1."""
        table = [(0.0, 0.0)]
        y = z = 0.0
        for i in range(steps):
            s_mid = (i + 0.5) / steps
            theta = self._theta(s_mid)
            y += math.cos(theta) / steps
            z -= math.sin(theta) / steps
            table.append((y, z))
        return table

    def _arc(self, s):
        steps = len(self._arc_table) - 1
        a = min(abs(s), 1.0) * steps
        i = min(int(a), steps - 1)
        f = a - i
        y = self._arc_table[i][0] + (self._arc_table[i + 1][0] - self._arc_table[i][0]) * f
        z = self._arc_table[i][1] + (self._arc_table[i + 1][1] - self._arc_table[i][1]) * f
        return (math.copysign(y, s) * self.half_span, z * self.half_span)

    def surface_area_cm2(self, span_steps=240, chord_steps=48):
        total = 0.0
        for i in range(span_steps):
            s0, s1 = -1.0 + 2.0 * i / span_steps, -1.0 + 2.0 * (i + 1) / span_steps
            row0 = [self.point(s0, j / chord_steps) for j in range(chord_steps + 1)]
            row1 = [self.point(s1, j / chord_steps) for j in range(chord_steps + 1)]
            for j in range(chord_steps):
                a, b, c, d = row0[j], row1[j], row1[j + 1], row0[j + 1]
                total += 0.5 * _length(_cross(_sub(c, a), _sub(d, b)))
        return total

    def normal(self, s):
        """Out of the canopy, away from the rider, in the span plane."""
        theta = self._theta(s)
        return (0.0, math.sin(theta), math.cos(theta))

    def leading_edge(self, s):
        a = abs(s)
        y, z = self._arc(s)
        x = -self.centre_chord * (self.d.sweep * a ** self.d.sweep_power + self._curl(a))
        return (x, y, z)

    def chord(self, s):
        return self.centre_chord * self._chord_unit(s)

    def le_radius(self, s):
        a = abs(s)
        return self.d.le_tip_radius + (self.d.le_radius - self.d.le_tip_radius) * (1.0 - a ** 1.5)

    def point(self, s, v, lift=0.0):
        """Canopy point at span s and chord fraction v (0 the leading edge, 1 the trailing edge)."""
        le = self.leading_edge(s)
        n = self.normal(s)
        chord = self.chord(s)
        camber = self.d.camber * chord * math.sin(math.pi * min(max(v, 0.0), 1.0) ** 0.8)
        t, width = self._panel(s)
        bulge = self.d.billow * width * self.half_span * math.sin(math.pi * t) * (math.sin(math.pi * min(v, 1.0)) ** 0.6 + 0.25 * v)
        h = camber + bulge + lift
        return (le[0] - v * chord, le[1] + n[1] * h, le[2] + n[2] * h)

    def span_samples(self, per_panel=14):
        """Span positions for the canopy and leading edge: every rib and leading edge colour change exactly,
        denser towards the wingtips where the outline turns."""
        ribs = self.d.ribs()
        breaks = set(ribs)
        for lo, hi, _ in self.d.le_colours:
            for b in (lo, hi):
                if 0.0 < b < 1.0:
                    breaks.add(b)
                    breaks.add(-b)
        breaks = sorted(breaks)
        samples = []
        for lo, hi in zip(breaks, breaks[1:]):
            width = hi - lo
            count = max(3, int(round(per_panel * width / 0.5)))
            tip_lo, tip_hi = abs(lo) >= 0.999, abs(hi) >= 0.999
            for i in range(count):
                f = i / count
                if tip_hi and not tip_lo:
                    f = math.sin(f * math.pi * 0.5)          # denser towards the right tip
                elif tip_lo and not tip_hi:
                    f = 1.0 - math.cos(f * math.pi * 0.5)    # denser towards the left tip
                samples.append(lo + width * f)
        samples.append(breaks[-1])
        return samples


CHORD_SAMPLES = [0.0, 0.02, 0.05, 0.09, 0.14, 0.2, 0.27, 0.35, 0.44, 0.53, 0.62, 0.71, 0.8, 0.88, 0.95, 1.0]


def build_kite(design):
    """Returns (mesh, sockets) for a design: sockets are the line attachment points by name."""
    shape = KiteShape(design)
    mesh = Mesh()
    gear = 'KiteGear'

    # Canopy: u along the span, v along the chord; the texture carries the panel colours (kite_textures.py).
    spans = shape.span_samples()
    positions, uvs, triangles = [], [], []
    columns = len(CHORD_SAMPLES)
    for s in spans:
        for v in CHORD_SAMPLES:
            positions.append(shape.point(s, v))
            uvs.append(((s + 1.0) * 0.5, 1.0 - v))
    for i in range(len(spans) - 1):
        for j in range(columns - 1):
            a = i * columns + j
            b = (i + 1) * columns + j
            c = b + 1
            d = a + 1
            triangles.append((a, d, c))
            triangles.append((a, c, b))
    mesh.add_part(design.canopy_material, (0.8, 0.8, 0.8), positions, uvs, triangles)

    # Leading edge tube: thick in the middle, tapering to the tips, in its Dacron colour panels.
    for lo, hi, swatch in design.le_colours:
        for side in (-1.0, 1.0):
            segment = [s for s in spans if lo - 1e-6 <= side * s <= hi + 1e-6]
            if side < 0.0:
                segment.reverse()
            if len(segment) < 2:
                continue
            centres = [shape.leading_edge(s) for s in segment]
            radii = [shape.le_radius(s) for s in segment]
            references = [shape.normal(s) for s in segment]
            add_tube(mesh, gear, swatch, centres, radii, references, sides=14,
                     cap_start=False, cap_end=hi >= 1.0)

    # Struts: on the rider's side of the canopy, from the leading edge to just short of the trailing edge.
    for s in design.strut_positions():
        steps = 10
        centres, radii, references = [], [], []
        n = shape.normal(s)
        for k in range(steps + 1):
            v = 0.03 + (design.strut_end - 0.03) * k / steps
            radius = design.strut_radius * (1.0 - 0.62 * v / design.strut_end)
            centres.append(_add(shape.point(s, v), _scale(n, -radius * 0.8)))
            radii.append(radius)
            references.append(n)
        add_tube(mesh, gear, design.strut_colour, centres, radii, references, sides=10, cap_start=False)
        # The one-pump hose from the strut's valve into the leading edge.
        top = _add(shape.point(s, 0.07), _scale(n, -design.strut_radius * 0.2))
        add_tube(mesh, gear, design.hardware_colour, [top, _add(top, (14.0, 0.0, 0.0))], [1.6, 1.6], sides=6)

    # The inflate valve on top of the leading edge, just off the middle.
    s_valve = 0.06
    n = shape.normal(s_valve)
    base = _add(shape.leading_edge(s_valve), _scale(n, shape.le_radius(s_valve) * 0.92))
    add_tube(mesh, gear, design.hardware_colour, [base, _add(base, _scale(n, 3.5))], [3.4, 3.0], sides=10, cap_start=False)

    sockets = {}
    for side, name in ((-1.0, 'Left'), (1.0, 'Right')):
        # Front lines: a bridle from the leading edge down to the front line's pigtail.
        attaches = []
        for s_abs in design.bridle_attach:
            s = side * s_abs
            n = shape.normal(s)
            down_front = _normalize(_add(_scale(n, -0.75), (0.65, 0.0, 0.0)))
            attaches.append(_add(shape.leading_edge(s), _scale(down_front, shape.le_radius(s) * 0.95)))
        mean = _scale(sum_vectors(attaches), 1.0 / len(attaches))
        knot = (mean[0] + 15.0, mean[1] * 0.55, mean[2] - design.bridle_drop)
        pigtail = _add(knot, (0.0, 0.0, -14.0))
        if design.bridle_pulleys and len(attaches) >= 3:
            split = (len(attaches) + 1) // 2
            groups = [attaches[:split], attaches[split:]]
            for group in groups:
                centre = _scale(sum_vectors(group), 1.0 / len(group))
                pulley = _lerp(knot, centre, 0.5)
                add_line(mesh, 'KiteBridle', 'line', knot, pulley, 0.45)
                add_bead(mesh, gear, 'black', pulley, 2.2)
                for point in group:
                    add_line(mesh, 'KiteBridle', 'line', pulley, point, 0.35)
        else:
            for point in attaches:
                add_line(mesh, 'KiteBridle', 'line', knot, point, 0.4)
        add_line(mesh, 'KiteBridle', 'line', knot, pigtail, 0.6)
        add_bead(mesh, gear, 'black', knot, 1.4)
        sockets[f'LineFront{name}'] = pigtail

        # Back lines: a short pigtail from the wingtip's trailing corner.
        tip = shape.point(side, design.back_line_v)
        towing = _add(tip, _scale(shape.normal(side), -6.0))
        back = _add(towing, (0.0, -side * 4.0, -20.0))
        add_line(mesh, 'KiteBridle', 'line', towing, back, 0.6)
        add_bead(mesh, gear, design.hardware_colour, towing, 2.6)
        sockets[f'LineBack{name}'] = back
    return mesh, sockets


def sum_vectors(points):
    total = (0.0, 0.0, 0.0)
    for p in points:
        total = _add(total, p)
    return total


def flat_area_m2(design):
    """The canopy's cloth area (m2): what a kite's size means, and what UKiteComponent's area flies."""
    return KiteShape(design).surface_area_cm2() / 1.0e4


# ----------------------------------------------------------------------------------------------
# Control bar and chicken loop
# ----------------------------------------------------------------------------------------------

BAR_HALF_WIDTH_CM = 25.0   # where the steering lines leave the bar ends: AKiteRiderPawn's BarHalfWidthCm


def build_bar():
    """The control bar. Frame: X up the lines towards the kite, Y along the bar (+ the right hand), origin at its middle."""
    mesh = Mesh()
    gear = 'KiteGear'
    axis = lambda y: (0.0, y, 0.0)
    up = [(1.0, 0.0, 0.0)]
    # Centre piece where the depower line runs through.
    add_tube(mesh, gear, 'charcoal', [axis(-4.6), axis(4.6)], [2.15, 2.15], up * 2, sides=12)
    add_tube(mesh, gear, 'red', [axis(-1.2), axis(1.2)], [2.3, 2.3], up * 2, sides=12, cap_start=False, cap_end=False)
    for side in (-1.0, 1.0):
        # EVA grip with ridges.
        ys, radii = [], []
        y = 4.6
        ridge = 0
        while y <= 22.4:
            ys.append(side * y)
            radii.append(1.95 if ridge % 2 == 0 else 1.78)
            y += 1.4
            ridge += 1
        add_tube(mesh, gear, 'grip', [axis(v) for v in ys], radii, up * len(ys), sides=12)
        # Bare bar core between the grip and the float.
        add_tube(mesh, gear, 'charcoal', [axis(side * 22.2), axis(side * 23.6)], [1.5, 1.5], up * 2, sides=10, cap_start=False, cap_end=False)
        # Bar end float: red on the left, as on real bars, so the left line is known by its colour.
        colour = 'red' if side < 0.0 else 'blue'
        ys = [23.4, 24.2, 25.4, 27.0, 28.4, 29.3]
        radii = [1.9, 2.6, 2.95, 2.95, 2.6, 1.9]
        add_tube(mesh, gear, colour, [axis(side * v) for v in ys], radii, up * len(ys), sides=12, cap_start=False)
    # Depower line through the centre, with its foam stopper ball above the bar and the trim cleat below.
    add_tube(mesh, gear, 'line', [(-6.0, 0.0, 0.0), (30.0, 0.0, 0.0)], [0.45, 0.45], [(0.0, 0.0, 1.0)] * 2, sides=6)
    add_tube(mesh, gear, 'black', [(14.0, 0.0, 0.0), (19.0, 0.0, 0.0)], [2.4, 2.4], [(0.0, 0.0, 1.0)] * 2, sides=10)
    return mesh


CHICKEN_LOOP_LENGTH_CM = 20.0   # from the harness hook to where the power lines leave it: UKiteComponent::ChickenLoopLengthCm


def build_chicken_loop():
    """The chicken loop and quick release. Frame: X up the lines, Z across the hook, origin where it hangs on the hook."""
    mesh = Mesh()
    gear = 'KiteGear'
    # The loop: a stiff rubber-covered ring round the hook, in the X-Z plane.
    points, references = [], []
    for k in range(20):
        angle = 2.0 * math.pi * k / 20
        x = 4.0 + 5.5 * math.cos(angle)
        z = 3.2 * math.sin(angle)
        points.append((x, 0.0, z))
        references.append((0.0, 1.0, 0.0))
    points.append(points[0])
    references.append(references[0])
    add_tube(mesh, gear, 'black', points, [0.85] * len(points), references, sides=6, cap_start=False, cap_end=False)
    y_up = [(0.0, 1.0, 0.0)] * 2
    add_tube(mesh, gear, 'charcoal', [(9.0, 0.0, 0.0), (11.0, 0.0, 0.0)], [1.4, 1.4], y_up, sides=10)
    # Quick release: the red push-away sleeve.
    add_tube(mesh, gear, 'red', [(11.0, 0.0, 0.0), (16.5, 0.0, 0.0)], [2.1, 1.3], y_up, sides=12)
    add_tube(mesh, gear, 'steel', [(16.5, 0.0, 0.0), (CHICKEN_LOOP_LENGTH_CM, 0.0, 0.0)], [0.9, 0.9], y_up, sides=8)
    return mesh


# ----------------------------------------------------------------------------------------------
# Output
# ----------------------------------------------------------------------------------------------

ASSETS = list(DESIGNS) + ['SM_ControlBar', 'SM_ChickenLoop']


def mesh_sockets():
    """{asset: {socket name: (x, y, z) cm}} for the kites: the four line attachment points."""
    return {asset: build_kite(design)[1] for asset, design in DESIGNS.items()}


def generate(output_dir):
    """Writes the kite, bar and chicken loop OBJs and returns {asset name: path}."""
    os.makedirs(output_dir, exist_ok=True)
    paths = {}
    for asset, design in DESIGNS.items():
        path = os.path.join(output_dir, asset[3:].lower() + '.obj')
        build_kite(design)[0].write(path)
        paths[asset] = path
    paths['SM_ControlBar'] = os.path.join(output_dir, 'control_bar.obj')
    build_bar().write(paths['SM_ControlBar'])
    paths['SM_ChickenLoop'] = os.path.join(output_dir, 'chicken_loop.obj')
    build_chicken_loop().write(paths['SM_ChickenLoop'])
    return paths


def triangle_count(mesh):
    return sum(len(t) for t in mesh.triangles.values())


if __name__ == '__main__':
    for asset, design in DESIGNS.items():
        mesh, sockets = build_kite(design)
        shape = KiteShape(design)
        ys = [v[1] for v in mesh.vertices]
        zs = [v[2] for v in mesh.vertices]
        print(f'{asset}: {triangle_count(mesh)} triangles, flat area {flat_area_m2(design):.2f} m2, flat span {2 * shape.half_span / 100:.2f} m, '
              f'projected span {(max(ys) - min(ys)) / 100:.2f} m, depth {(max(zs) - min(zs)) / 100:.2f} m, centre chord {shape.centre_chord / 100:.2f} m, '
              f'slots {sorted(mesh.triangles)}')
        for name, p in sockets.items():
            print(f'    {name}: ({p[0]:.1f}, {p[1]:.1f}, {p[2]:.1f})')
    print(f'SM_ControlBar: {triangle_count(build_bar())} triangles')
    print(f'SM_ChickenLoop: {triangle_count(build_chicken_loop())} triangles')
