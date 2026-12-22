"""Helpers for the scripts that write levels. Units are metres; x is east, y is north.

[reconstructed] Our own tools. The lines they write are described in docs/P98MAP.md.
"""
import math
import random
import sys
from pathlib import Path

out = []
say = out.append
R = 'home'      # the room that things go into; set_room changes it
FLOOR = 0.2     # height of the floor indoors
TRIM = 'dark_wood'


def set_room(name, floor):
    global R, FLOOR
    R, FLOOR = name, floor


def f(*v):
    return ' '.join(f'{x:.3f}'.rstrip('0').rstrip('.') if isinstance(x, (int, float)) else str(x) for x in v)


def write(name):
    """Writes the level next to this folder, or to the file named on the command line."""
    target = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1] / f'{name}.p98map'
    target.write_text('\n'.join(out) + '\n')


def box(x0, y0, z0, x1, y1, z1, mat, **sides):
    names = {'w': 'x-', 'e': 'x+', 's': 'y-', 'n': 'y+', 'b': 'z-', 't': 'z+'}
    say(f'box {R} {f(x0, y0, z0, x1, y1, z1)} {mat}' + ''.join(f' {names[k]} {m}' for k, m in sides.items()))


def brush(planes):
    fine = lambda v: f'{v:.6f}'.rstrip('0').rstrip('.')  # a small error in a normal is a large one far away
    say(f'brush {R} ' + '  '.join(f"{' '.join(map(fine, n))} {fine(d)} {m}" for n, d, m in planes))


def wall_x(y0, y1, x0, x1, top, south, north, holes=()):
    """A wall that runs east, with holes (x0, x1, z0, z1) in it."""
    ends = dict(w=TRIM, e=TRIM, t=TRIM, b=TRIM)
    at = x0
    for a, b, lo, hi in sorted(holes):
        if a > at:
            box(at, y0, 0, a, y1, top, south, n=north, **ends)
        if lo > FLOOR:
            box(a, y0, 0, b, y1, lo, south, n=north, **ends)
        box(a, y0, hi, b, y1, top, south, n=north, **ends)
        at = b
    if at < x1:
        box(at, y0, 0, x1, y1, top, south, n=north, **ends)


def window(axis, wall0, wall1, a, b, inside, lo=1.05, hi=2.05):
    """Green frame, a cross bar, and a blind that is half down. inside: +1 or -1."""
    w = 0.06

    def part(u0, z0, u1, z1, d0, d1, mat):
        if axis == 'x':
            box(u0, d0, z0, u1, d1, z1, mat)
        else:
            box(d0, u0, z0, d1, u1, z1, mat)

    face = wall1 if inside > 0 else wall0
    d0, d1 = sorted((face + 0.025 * inside, face - 0.09 * inside))
    part(a, lo, a + w, hi, d0, d1, 'frame')
    part(b - w, lo, b, hi, d0, d1, 'frame')
    part(a + w, lo, b - w, lo + w, d0, d1, 'frame')
    part(a + w, hi - w, b - w, hi, d0, d1, 'frame')
    mid = (a + b) / 2
    e0, e1 = sorted((face - 0.05 * inside, face - 0.08 * inside))
    part(mid - 0.02, lo + w, mid + 0.02, hi - w, e0, e1, 'frame')
    e0, e1 = sorted((face + 0.0 * inside, face - 0.02 * inside))
    part(a + w, hi - w - 0.48, b - w, hi - w, e0, e1, 'blind')


def prop(model, x, y, z, yaw, breaks=''):
    say(f'prop {R} {model} {f(x, y, z, yaw)} {breaks}'.rstrip())


def breakable(name, x0, y0, z0, x1, y1, z1, mat, shots, pieces, **extra):
    names = {'w': 'x-', 'e': 'x+', 's': 'y-', 'n': 'y+', 'b': 'z-', 't': 'z+', 'blast': 'blast', 'hard': 'hard'}
    say(f'breakable {R} {name} {f(x0, y0, z0, x1, y1, z1)} {mat} {shots} {pieces}' + ''.join(f' {names[k]} {v}'.rstrip() for k, v in extra.items()))


def light(x, y, z, r, g, b, radius):
    say(f'light {R} {f(x, y, z, r, g, b, radius)}')


def lamp(name, x, y, z, bright=1.0):
    breakable(name, x - 0.14, y - 0.14, z, x + 0.14, y + 0.14, z + 0.6, 'none', 1, 'lamp_pot')
    prop('table_lamp', x, y, z, 0, name)
    light(x, y, z + 0.78, 0.72 * bright, 0.53 * bright, 0.32 * bright, 6.0)
    light(x + 0.02, y, z + 0.24, 0.42 * bright, 0.32 * bright, 0.2 * bright, 2.2)


def table(name, x0, y0, x1, y1, top, leg=0.09, mat='dark_wood', shots=3, thick=0.07):
    """Legs that stay, and a top that breaks."""
    breakable(name, x0, y0, top - thick, x1, y1, top, mat, shots, mat)
    i = 0
    for x in (x0 + 0.05, x1 - 0.05 - leg):
        for y in (y0 + 0.05, y1 - 0.05 - leg):
            i += 1
            breakable(f'{name}_leg{i}', x, y, FLOOR, x + leg, y + leg, top - thick, mat, 1, mat)


def panel_lamp(x, y, z, bright=0.62):
    box(x - 0.17, y - 0.17, z - 0.06, x + 0.17, y + 0.17, z, 'white_trim')
    say(f'strip {R} {f(x - 0.13, y, z - 0.062, x + 0.13, y, z - 0.062)}  0 0 -1  0.24  {f(0.95 * bright, 0.92 * bright, 0.8 * bright)}  5')


def cabinets(axis, at, depth, a, b, z0, z1, face, name):
    """A row of doors, each about half a metre wide. face: which way they look."""
    n = max(1, round((b - a) / 0.48))
    for i in range(n):
        u0, u1 = a + (b - a) * i / n, a + (b - a) * (i + 1) / n
        if axis == 'x':
            breakable(f'{name}{i}', u0, at, z0, u1, at + depth, z1, 'dark_wood', 3, 'dark_wood', **{face: 'cabinet'})
        else:
            breakable(f'{name}{i}', at, u0, z0, at + depth, u1, z1, 'dark_wood', 3, 'dark_wood', **{face: 'cabinet'})


# A leaning block. axis: the way its face looks, into the yard.
def cliff(x, y, wide, deep, high, lean, axis):
    lean = min(lean, math.degrees(math.atan((deep if axis in 'ns' else wide) * 0.85 / high)))  # still flat on top
    a = math.radians(lean)
    c, s = round(math.cos(a), 6), round(math.sin(a), 6)
    x0, x1, y0, y1 = x - wide / 2, x + wide / 2, y - deep / 2, y + deep / 2
    n = {'n': (0, c, s), 's': (0, -c, s), 'e': (c, 0, s), 'w': (-c, 0, s)}[axis]
    foot = {'n': (x, y1, 0), 's': (x, y0, 0), 'e': (x1, y, 0), 'w': (x0, y, 0)}[axis]
    planes = [((1, 0, 0), x1), ((-1, 0, 0), -x0), ((0, 1, 0), y1), ((0, -1, 0), -y0), ((0, 0, 1), high), ((0, 0, -1), 0)]
    flat = {'n': 2, 's': 3, 'e': 0, 'w': 1}[axis]
    planes[flat] = (n, sum(p * q for p, q in zip(n, foot)))
    brush([(p, d, 'cliff') for p, d in planes])


def materials(text):
    for line in text.strip().splitlines():
        say('material ' + line)


def ground(x0, y0, x1, y1, low, mat, holes=()):
    """Ground from `low` up to 0 with rectangular pits (x0, y0, x1, y1) in it."""
    xs = sorted({x0, x1, *(v for h in holes for v in (h[0], h[2]))})
    for a, b in zip(xs, xs[1:]):
        at = y0
        for h in sorted((h for h in holes if h[0] <= a and h[2] >= b), key=lambda h: h[1]):
            box(a, at, low, b, h[1], 0, mat)
            at = h[3]
        box(a, at, low, b, y1, 0, mat)


def cliffs(x1, y1, seed, high=(3.5, 9), gaps=()):
    """Leaning rock all around a yard that starts at 0 0. gaps: (side, from, to) left open."""
    random.seed(seed)
    for side, length in (('n', x1), ('s', x1), ('e', y1), ('w', y1)):
        at = 0.0
        while at < length:
            w = min(random.uniform(3.2, 6.2), length - at)
            if length - at - w < 2:
                w = length - at
            m, deep, h, lean = at + w / 2, random.uniform(2.0, 3.4), random.uniform(*high), random.uniform(8, 24)
            at += w
            if any(g[0] == side and g[1] < m < g[2] for g in gaps):
                continue
            x, y, wide, d = {'n': (m, deep / 2, w, deep), 's': (m, y1 - deep / 2, w, deep), 'e': (deep / 2, m, deep, w), 'w': (x1 - deep / 2, m, deep, w)}[side]
            cliff(round(x, 3), round(y, 3), round(wide, 3), round(d, 3), round(h, 3), lean, side)


def wall(axis, at0, at1, a, b, low, top, one, other, holes=(), trim=None):
    """A straight wall with holes (from, to, low, high). axis 'x' runs east, 'y' north. `one` is
    the surface on the south or west side, `other` on the opposite one."""

    def piece(u0, u1, z0, z1):
        if u1 - u0 < 1e-6 or z1 - z0 < 1e-6:
            return
        t = trim or TRIM
        if axis == 'x':
            box(u0, at0, z0, u1, at1, z1, one, n=other, w=t, e=t, t=t, b=t)
        else:
            box(at0, u0, z0, at1, u1, z1, one, e=other, s=t, n=t, t=t, b=t)

    u = a
    for h0, h1, z0, z1 in sorted(holes):
        piece(u, h0, low, top)
        piece(h0, h1, low, z0)
        piece(h0, h1, z1, top)
        u = h1
    piece(u, b, low, top)


def wheel(x, y, z, r, wide, name=''):
    """Eight-sided, its axle along y. Solid."""
    planes = []
    for i in range(8):
        a = math.radians(45 * i + 22.5)
        n = (round(math.cos(a), 6), 0, round(math.sin(a), 6))
        planes.append((n, n[0] * x + n[2] * z + r, 'tyre'))
    planes += [((0, 1, 0), y + wide / 2, 'tyre'), ((0, -1, 0), -(y - wide / 2), 'tyre')]
    brush(planes)


VEHICLES = """tyre - .6 .6 1 leather .16 .16 .17
bus_paint - 1.6 1.6 1 plaster 1.05 .66 .10
bus_dark - 1 1 1 metal .16 .16 .18
bus_glass - 2 2 1 plaster .10 .14 .20
truck_paint - 1.4 1.4 1 plaster .55 .12 .10
chrome - .8 .8 1 metal .95 .95 1.0
head_lamp - 0 0 1 plaster 1.5 1.45 1.2
tail_lamp - 0 0 1 plaster .9 .08 .06"""


def bus(x, y, z=0.0, way=1):
    """An old school bus, 11 m long, its nose at x + 11 (way 1) or x (way -1). y is its middle."""
    def part(x0, y0, z0, x1, y1, z1, mat, **sides):
        a, b = (x + x0, x + x1) if way > 0 else (x + 11 - x1, x + 11 - x0)
        if way < 0:
            sides = {{'e': 'w', 'w': 'e'}.get(k, k): v for k, v in sides.items()}
        box(a, y + y0, z + z0, b, y + y1, z + z1, mat, **sides)

    part(0, -1.2, .48, 9.2, 1.2, 1.45, 'bus_paint')
    part(0, -1.17, 1.45, 9.2, 1.17, 2.25, 'bus_glass')
    for i in range(9):
        for side in (-1, 1):
            part(.02 + i * 1.13, side * 1.185 - .02, 1.45, .14 + i * 1.13, side * 1.185 + .02, 2.25, 'bus_paint')
    part(0, -1.2, 2.25, 9.2, 1.2, 2.62, 'bus_paint')
    part(.1, -1.05, 2.62, 9.0, 1.05, 2.74, 'bus_paint')
    for z0 in (.80, 1.18):
        for side in (-1, 1):
            part(0, side * 1.21 - .012, z0, 9.2, side * 1.21 + .012, z0 + .05, 'bus_dark')
    part(9.2, -.85, .5, 10.8, .85, 1.42, 'bus_paint', e='bus_dark')
    part(10.8, -1.1, .45, 10.95, 1.1, .68, 'bus_dark')
    part(-.12, -1.1, .45, 0, 1.1, .68, 'bus_dark')
    for side in (-1, 1):
        part(10.8, side * .62 - .13, .95, 10.84, side * .62 + .13, 1.21, 'head_lamp')
        part(-.03, side * .95 - .12, 1.05, 0, side * .95 + .12, 1.25, 'tail_lamp')
        for wx in (2.0, 9.4):
            wheel(x + (wx if way > 0 else 11 - wx), y + side * 1.02, z + .5, .5, .34)
    part(1.0, -1.0, .3, 9.6, 1.0, .5, 'bus_dark')


def pickup(x, y, z=0.0, way=1, paint='truck_paint'):
    """A pickup truck, 5 m long, its nose at x + 5 (way 1) or x (way -1)."""
    def part(x0, y0, z0, x1, y1, z1, mat, **sides):
        a, b = (x + x0, x + x1) if way > 0 else (x + 5 - x1, x + 5 - x0)
        if way < 0:
            sides = {{'e': 'w', 'w': 'e'}.get(k, k): v for k, v in sides.items()}
        box(a, y + y0, z + z0, b, y + y1, z + z1, mat, **sides)

    part(0, -.9, .5, 5, .9, .72, paint)
    part(0, -.9, .72, 1.95, -.82, 1.12, paint)
    part(0, .82, .72, 1.95, .9, 1.12, paint)
    part(0, -.82, .72, .08, .82, 1.12, paint)
    part(1.95, -.9, .72, 3.4, .9, 1.15, paint)
    part(2.0, -.82, 1.15, 3.2, .82, 1.62, 'bus_glass')
    for side in (-1, 1):
        for a, b in ((1.98, 2.08), (2.62, 2.70), (3.12, 3.24)):
            part(a, side * .82 - .02, 1.15, b, side * .82 + .02, 1.62, paint)
    part(1.98, -.84, 1.62, 3.24, .84, 1.70, paint)
    part(3.4, -.88, .72, 4.9, .88, 1.08, paint, e='bus_dark')
    part(4.9, -.92, .5, 5.06, .92, .68, 'chrome')
    part(-.1, -.92, .5, 0, .92, .66, 'chrome')
    for side in (-1, 1):
        part(4.9, side * .66 - .11, .78, 4.94, side * .66 + .11, .98, 'head_lamp')
        part(-.03, side * .8 - .06, .8, 0, side * .8 + .06, 1.02, 'tail_lamp')
        for wx in (.95, 4.1):
            wheel(x + (wx if way > 0 else 5 - wx), y + side * .82, z + .36, .36, .24)


def drum(name, x, y, z=0.0, blast=0):
    """An oil drum. Shot often enough, a full one blows up."""
    extra = {'blast': blast} if blast else {}
    breakable(name, x - .29, y - .29, z, x + .29, y + .29, z + .88, 'none', 2, 'drum_paint', **extra)
    prop('oil_drum', x, y, z, (x * 37 + y * 53) % 360, name)


def room(name, theme, x0, y0, z0, x1, y1, z1, walls='auto', floor='auto', ceiling='auto'):
    say(f'sector {name} {theme} {f(x0, y0, z0, x1, y1, z1)}')
    ROOMS[name] = (x0, y0, z0, x1, y1, z1)
    say(f'look {name} {walls} {floor} {ceiling}')


ROOMS = {}


def join(a, side_a, at_a, z_a, b, side_b, at_b, z_b, size=2.4, glowing=False):
    """A square opening between two rooms, by portals. side: n s e w; at: the middle along the
    wall; z: its lower edge. The rooms may lie anywhere."""
    def place(name, side, at, z):
        x0, y0, z0, x1, y1, z1 = ROOMS[name]
        x, y = {'n': (at, y1), 's': (at, y0), 'e': (x1, at), 'w': (x0, at)}[side]
        right = {'n': (-1, 0, 0), 's': (1, 0, 0), 'e': (0, 1, 0), 'w': (0, -1, 0)}[side]
        return f(x, y, z + size / 2, *right, 0, 0, 1, 0 if glowing else 1, size)

    say(f'portal {a}_{b} {a} {b} {place(a, side_a, at_a, z_a)}')
    say(f'portal {b}_{a} {b} {a} {place(b, side_b, at_b, z_b)}')


def pillar(x, y, z0, z1, r, mat, sides=8, lean=(0.0, 0.0), taper=0.0):
    """An upright prism; lean: metres it moves in x and y over its height; taper: how much thinner on top."""
    planes, h = [], z1 - z0
    for i in range(sides):
        a = 2 * math.pi * (i + .5) / sides
        nx, ny = math.cos(a), math.sin(a)
        nz = -(nx * lean[0] + ny * lean[1] - taper) / h
        n = math.sqrt(1 + nz * nz)
        n = (round(nx / n, 6), round(ny / n, 6), round(nz / n, 6))
        planes.append((n, n[0] * (x + r * math.cos(a)) + n[1] * (y + r * math.sin(a)) + n[2] * z0, mat))
    planes += [((0, 0, 1), z1, mat), ((0, 0, -1), -z0, mat)]
    brush(planes)


def pipe(axis, a0, a1, u, z, r, mat, sides=8):
    """A pipe along x or y. u: its other coordinate."""
    planes = []
    for i in range(sides):
        a = 2 * math.pi * (i + .5) / sides
        c, s = round(math.cos(a), 6), round(math.sin(a), 6)
        planes.append(((0, c, s) if axis == 'x' else (c, 0, s), c * u + s * z + r, mat))
    e = (1, 0, 0) if axis == 'x' else (0, 1, 0)
    planes += [(e, a1, mat), (tuple(-v for v in e), -a0, mat)]
    brush(planes)


def flight(x, y, z, way, steps, rise, run, wide, mat, thick=.18):
    """Stairs that go down from z. way: 'n' 's' 'e' 'w'; x, y: the middle of their upper edge."""
    for i in range(steps):
        top, a, b = z - rise * (i + 1), run * i, run * (i + 1)
        x0, y0, x1, y1 = {'n': (x - wide / 2, y + a, x + wide / 2, y + b), 's': (x - wide / 2, y - b, x + wide / 2, y - a),
                          'e': (x + a, y - wide / 2, x + b, y + wide / 2), 'w': (x - b, y - wide / 2, x - a, y + wide / 2)}[way]
        box(x0, y0, top - thick, x1, y1, top, mat)
