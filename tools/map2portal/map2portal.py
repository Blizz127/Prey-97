#!/usr/bin/env python3
"""Converts a TrenchBroom .map (Standard or Valve 220) to a .p98map.

Usage: map2portal.py level.map level.p98map
The entities are defined in tools/trenchbroom/PreyTech98.fgd. 32 units = 1 metre.
"""
import re
import sys
from itertools import combinations

SCALE = 32.0
FEET_BELOW_ORIGIN = 24 / SCALE  # player start box is 24 units deep, as in Quake
EYE = 1.7
MATERIALS = {'panel', 'floor', 'ceiling', 'organic', 'crate', 'trim'}
THEMES = {'green', 'amber', 'blue', 'alien', 'slate', 'rust'}
WORLD = {'worldspawn', 'func_group', 'func_detail'}
KNOWN = WORLD | {'prey_sector', 'prey_portal', 'prey_trigger', 'prey_breakable', 'prey_creature', 'prey_rip', 'prey_guard',
                 'info_player_start', 'light'}


class MapError(Exception):
    pass


def sub(a, b): return tuple(x - y for x, y in zip(a, b))
def dot(a, b): return sum(x * y for x, y in zip(a, b))
def cross(a, b): return (a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0])


def num(v):
    s = f'{v:.7f}'.rstrip('0').rstrip('.')
    return '0' if s in ('-0', '') else s


def vec(v): return ' '.join(num(x) for x in v)


class Brush:
    def __init__(self, line):
        self.line, self.faces = line, []  # (normal, distance in metres, material)

    def finish(self):
        points = []
        for (a, da, _), (b, db, _), (c, dc, _) in combinations(self.faces, 3):
            bc, ca, ab = cross(b, c), cross(c, a), cross(a, b)
            det = dot(a, bc)
            if abs(det) < 1e-6:
                continue
            p = tuple((da*bc[i] + db*ca[i] + dc*ab[i]) / det for i in range(3))
            if all(dot(n, p) <= d + 1e-4 for n, d, _ in self.faces):
                points.append(p)
        if len(points) < 4:
            raise MapError(f'line {self.line}: brush has no volume')
        self.min = tuple(min(p[i] for p in points) for i in range(3))
        self.max = tuple(max(p[i] for p in points) for i in range(3))
        self.center = tuple((a + b) / 2 for a, b in zip(self.min, self.max))
        self.box = all(max(map(abs, n)) > 0.99999 for n, _, _ in self.faces)


class Entity:
    def __init__(self, line):
        self.line, self.keys, self.brushes = line, {}, []

    def fail(self, why):
        raise MapError(f'line {self.line}: {self.keys.get("classname", "entity")}: {why}')

    def floats(self, key, count, default=None):
        text = self.keys.get(key, default)
        if text is None:
            self.fail(f'needs key "{key}"')
        try:
            v = tuple(float(x) for x in text.split())
        except ValueError:
            v = ()
        if len(v) != count:
            self.fail(f'key "{key}" needs {count} number(s), got "{text}"')
        return v if count > 1 else v[0]

    def origin(self):
        return tuple(x / SCALE for x in self.floats('origin', 3))

    def name_of(self, key):
        return re.sub(r'[\s#]+', '_', self.keys.get(key, '').strip())

    def name(self, fallback):
        return self.name_of('targetname') or fallback

    def block(self):
        if len(self.brushes) != 1 or not self.brushes[0].box:
            self.fail('must be exactly one axis-aligned box brush')
        return self.brushes[0]


FACE = re.compile(r'\(\s*(\S+)\s+(\S+)\s+(\S+)\s*\)\s*' * 3 + r'("[^"]*"|\S+)')


def parse(text):
    entities, entity, brush = [], None, None
    for number, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line or line.startswith('//'):
            continue
        if line == '{':
            if entity is None:
                entity = Entity(number)
            elif brush is None:
                brush = Brush(number)
            else:
                raise MapError(f'line {number}: patches and nested blocks are not supported')
        elif line == '}':
            if brush is not None:
                brush.finish()
                entity.brushes.append(brush)
                brush = None
            elif entity is not None:
                entities.append(entity)
                entity = None
            else:
                raise MapError(f'line {number}: unexpected }}')
        elif brush is not None:
            m = FACE.match(line)
            if not m:
                raise MapError(f'line {number}: cannot read brush face')
            v = [float(x) / SCALE for x in m.groups()[:9]]
            a, b, c = v[:3], v[3:6], v[6:]
            n = cross(sub(c, a), sub(b, a))
            size = dot(n, n) ** 0.5
            if size < 1e-12:
                raise MapError(f'line {number}: brush face has no direction')
            n = tuple(x / size for x in n)
            material = m.group(10).strip('"').lower().split('/')[-1]
            brush.faces.append((n, dot(n, a), material if material in MATERIALS else 'auto'))
        elif entity is not None and (m := re.match(r'"([^"]*)"\s+"([^"]*)"', line)):
            entity.keys[m.group(1)] = m.group(2)
        else:
            raise MapError(f'line {number}: cannot read "{line[:40]}"')
    if entity is not None:
        raise MapError('file ends inside an entity')
    return entities


def convert(text):
    entities = parse(text)
    of = lambda *names: [e for e in entities if e.keys.get('classname') in names]
    for e in entities:
        if e.keys.get('classname') not in KNOWN:
            e.fail('unknown entity class')

    ups, sectors, out, tail = {}, [], ['# Generated by tools/map2portal/map2portal.py. Edit the .map instead.', 'version 1'], []
    for e in of('prey_sector'):
        b, name, theme = e.block(), e.name(f'sector{len(sectors)}'), e.keys.get('theme', 'blue')
        if theme not in THEMES:
            e.fail(f'unknown theme "{theme}"')
        sectors.append((name, b))
        out.append(f'sector {name} {theme} {vec(b.min)} {vec(b.max)}')
        pull = e.floats('gravity', 3, '0 0 -1')
        ups[name] = tuple(0 - x for x in pull)
        if pull != (0, 0, -1):
            tail.insert(0, f'gravity {name} {vec(pull)}')
        mirror = e.floats('mirror', 1, '0')
        if mirror > 0:
            tail.append(f'mirror_floor {name} {vec(b.min)} {vec(b.max[:2])} {num(mirror)}')
    if not sectors:
        raise MapError('map has no prey_sector')

    def sector_at(e, p):
        for name, b in sectors:
            if all(lo - 1e-4 <= x <= hi + 1e-4 for lo, x, hi in zip(b.min, p, b.max)):
                return name
        e.fail('is not inside any prey_sector')

    # Portals. The engine pairs them by order, so linked portals are written together.
    portals = {}
    for e in of('prey_portal'):
        name = e.name('')
        if not name or name in portals:
            e.fail('needs a unique targetname')
        portals[name] = e

    def aperture(e):
        b = e.block()
        size = sub(b.max, b.min)
        axis = min(range(3), key=lambda i: size[i])
        u, v = [i for i in range(3) if i != axis]
        if abs(size[u] - size[v]) > 1e-3:
            e.fail('must be a square slab')
        for name, s in sectors:
            if not all(s.min[i] - 1e-3 <= b.min[i] and b.max[i] <= s.max[i] + 1e-3 for i in (u, v)):
                continue
            for face, sign in ((s.min[axis], -1), (s.max[axis], 1)):
                if b.min[axis] - 1e-3 <= face <= b.max[axis] + 1e-3:
                    center = list(b.center)
                    center[axis] = face
                    normal = [0, 0, 0]
                    normal[axis] = sign
                    up = ups[name]
                    if up[axis]:  # on the room's floor or ceiling, "up" is the mapper's choice
                        if axis != 2:
                            e.fail('floor and ceiling portals need a room with ordinary gravity')
                        directions = {0: (1, 0, 0), 90: (0, 1, 0), 180: (-1, 0, 0), 270: (0, -1, 0)}
                        angle = round(e.floats('angle', 1, '0')) % 360
                        if angle not in directions:
                            e.fail('floor and ceiling portals need angle 0, 90, 180 or 270')
                        up = directions[angle]
                    return name, f'{vec(center)} {vec(cross(up, normal))} {vec(up)} 0 {num(size[u])}'
        e.fail('must lie on a face of a prey_sector')

    done = set()
    for name, e in portals.items():
        if name in done:
            continue
        other = e.keys.get('target', '')
        if other not in portals or other == name:
            e.fail(f'target "{other}" is not another prey_portal')
        if portals[other].keys.get('target', name) != name or other in done:
            e.fail(f'portal "{other}" is linked to a different portal')
        done |= {name, other}
        (room_a, a), (room_b, b) = aperture(e), aperture(portals[other])
        out += [f'portal {name} {room_a} {room_b} {a}', f'portal {other} {room_b} {room_a} {b}']
    out += tail

    starts = of('info_player_start')
    if len(starts) != 1:
        raise MapError(f'map needs exactly one info_player_start, found {len(starts)}')
    x, y, z = starts[0].origin()
    eye = (x, y, z - FEET_BELOW_ORIGIN + EYE)
    out.append(f'spawn {sector_at(starts[0], eye)} {vec(eye)} {num(starts[0].floats("angle", 1, "0"))}')

    for e in of('light'):
        color = e.floats('_color', 3, '1 1 1')
        if max(color) > 1:
            color = tuple(c / 255 for c in color)
        power = e.floats('power', 1, '1')
        p = e.origin()
        out.append(f'light {sector_at(e, p)} {vec(p)} {vec(c * power for c in color)} {num(e.floats("light", 1, "300") / SCALE)}')
    rips = {}
    for e in of('prey_rip'):
        name = e.name('')
        if not name or name in rips:
            e.fail('needs a unique targetname')
        rips[name] = e
    for name, e in rips.items():
        other = rips.get(e.name_of('target'))
        if other is None or other is e or other.name_of('target') != name:
            e.fail('must target another prey_rip that targets it back')
        x, y, z = e.origin()
        foot = (x, y, z - FEET_BELOW_ORIGIN)
        out.append(f'rip {name} {e.name_of("target")} {sector_at(e, foot)} {vec(foot)} '
                   f'{num(e.floats("angle", 1, "0"))} {num(e.floats("size", 1, "64") / SCALE)}')
        slide, period, spin = e.floats('slide', 3, '0 0 0'), e.floats('period', 1, '8'), e.floats('spin', 1, '0')
        if any(slide) or spin:
            out.append(f'rip_motion {name} {vec(x / SCALE for x in slide)} {num(period)} {num(spin)}')
    for e in of('prey_guard'):
        x, y, z = e.origin()
        p = (x, y, z - FEET_BELOW_ORIGIN)
        out.append(f'guard {sector_at(e, p)} {vec(p)} {num(e.floats("angle", 1, "0"))}')
    for i, e in enumerate(of('prey_creature')):
        x, y, z = e.origin()
        p = (x, y, z - FEET_BELOW_ORIGIN)
        out.append(f'creature {sector_at(e, p)} {vec(p)} {num(e.floats("wander", 1, "48") / SCALE)}')
    for i, e in enumerate(of('prey_trigger')):
        b = e.block()
        out.append(f'trigger {e.name(f"trigger{i}")} {sector_at(e, b.center)} {vec(b.min)} {vec(b.max)}')
    for i, e in enumerate(of('prey_breakable')):
        b = e.block()
        out.append(f'destructible_wall {sector_at(e, b.center)} {e.name(f"breakable{i}")} {vec(b.min)} {vec(b.max)}')

    unused = 0
    for e in of(*WORLD):
        for b in e.brushes:
            rooms = [n for n, s in sectors
                     if all(b.min[i] < s.max[i] - 1e-3 and b.max[i] > s.min[i] + 1e-3 for i in range(3))]
            unused += not rooms
            faces = ' '.join(f'{vec(n)} {num(d)} {m}' for n, d, m in b.faces)
            out += [f'brush {room} {faces}' for room in rooms]
    return '\n'.join(out) + '\n', unused


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    try:
        with open(sys.argv[1], encoding='utf-8') as f:
            result, unused = convert(f.read())
    except (MapError, ValueError, OSError) as e:
        sys.exit(f'{sys.argv[1]}: {e}')
    with open(sys.argv[2], 'w', encoding='utf-8', newline='\n') as f:
        f.write(result)
    if unused:
        print(f'note: {unused} brush(es) outside every prey_sector were left out')


if __name__ == '__main__':
    main()
