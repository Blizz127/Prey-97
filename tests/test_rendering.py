"""Renders real frames offscreen and checks what they contain. Standard library only."""
import math, struct, subprocess, sys, tempfile
from pathlib import Path

EXE = sys.argv[1]
W, H = 320, 180
tmp = tempfile.TemporaryDirectory()


def render(scene, pose=None, *extra):
    out = Path(tmp.name) / 'frame.bmp'
    cmd = [EXE, '--no-dither16', f'--scene={scene}', f'--size={W}x{H}', f'--capture={out}', *extra]
    if pose:
        cmd.append('--pose=' + ','.join(map(str, pose)))
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
    data = out.read_bytes()
    offset, = struct.unpack_from('<I', data, 10)
    width, height = struct.unpack_from('<ii', data, 18)
    bpp, = struct.unpack_from('<H', data, 28)
    assert (width, abs(height)) == (W, H) and bpp in (24, 32), (width, height, bpp)
    step, stride = bpp // 8, (W * bpp // 8 + 3) & ~3
    rows = [data[offset + y * stride:offset + y * stride + W * step] for y in range(H)]
    if height > 0:
        rows.reverse()
    return [(r[x * step + 2], r[x * step + 1], r[x * step]) for r in rows for x in range(W)]


def changed(a, b, threshold=24):
    """Fraction of pixels in which any channel moved by more than threshold."""
    return sum(max(abs(p - q) for p, q in zip(m, n)) > threshold for m, n in zip(a, b)) / len(a)


def jumped(a, b, threshold=24):
    """Like changed(), but an edge that moved by one pixel does not count, and neither does a
    smoothed edge that now mixes the colours beside it in another proportion."""
    def close(p, q):
        return max(abs(m - n) for m, n in zip(p, q)) <= threshold

    def moved(i):
        x, y = i % W, i // W
        near = [b[v * W + u] for v in range(max(y - 1, 0), min(y + 2, H)) for u in range(max(x - 1, 0), min(x + 2, W)) if (u, v) != (x, y)]
        return not all(min(c) - 8 <= p <= max(c) + 8 for p, c in zip(a[i], zip(*near)))
    return sum(not close(a[i], b[i]) and moved(i) for i in range(len(a))) / len(a)


def mean(img, x0, y0, x1, y1):
    px = [img[y * W + x] for y in range(y0, y1) for x in range(x0, x1)]
    return [sum(c) / len(px) for c in zip(*px)]


# Crossing a portal must be invisible: just before and just after the plane give the
# same picture, whichever way the player looks. The gap is tiny and the angles are odd
# so that the wall around the aperture, seen edge-on, does not land on a pixel centre.
E = 0.0001
crossings = [
    ('e3_97', ('room_a', 10 - E, 4.3, 1.7), ('room_b', 12 + E, 4.3, 1.7), 0, 0),
    ('portal_lab', ('hall', 6.2, 6 - E, 1.7), ('vault', 20 + E, 3.8, 1.7), 90, -90),
    ('ch01_earth_opening', ('talon_opening', 14 - E, 6, 1.7), ('holding_chamber', 18 + E, 6, 1.7), 0, 0),
]
for scene, before, after, facing, turn in crossings:
    for yaw in (0, 50, -73, 180, 143):
        for pitch in (0, -40):
            a = render(scene, (*before, facing + yaw, pitch), '--portal-depth=5')
            b = render(scene, (*after, facing + yaw + turn, pitch), '--portal-depth=5')
            f = jumped(a, b)
            assert f < 0.001, f'{scene}: yaw {yaw} pitch {pitch}: {f:.3%} of pixels jump at the portal'

# The same through floors and ceilings, using the engine's own crossing code: the
# view must not jump even though gravity turns. (start, step through)
for start, step in ((('lobby', 3, 8, E), (0, 0, -2 * E)), (('lobby', 10 - E, 5, 1.7), (2 * E, 0, 0)),
                    (('shaft', 44, 4, E), (0, 0, -2 * E)), (('shaft', 44, 4, 8 - E), (0, 0, 2 * E))):
    for yaw in (0, 65, 200):
        for pitch in (-85, -30, 40):
            a = render('gravity_lab', (*start, yaw, pitch), '--portal-depth=5')
            b = render('gravity_lab', (*start, yaw, pitch), '--portal-depth=5', '--push=' + ','.join(map(str, step)))
            f = jumped(a, b)
            assert f < 0.001, f'{start}: yaw {yaw} pitch {pitch}: {f:.3%} of pixels jump at the portal'

# Brushes near a portal, and the same crossing with gravity turning.
for yaw in (90, 25, -60):
    pose = ('deck', 12.1, 14 - E, 4.2, yaw, -20)
    a = render('service_deck', pose, '--portal-depth=5')
    b = render('service_deck', pose, '--portal-depth=5', f'--push=0,{2 * E},0')
    assert jumped(a, b) < 0.001, f'service_deck: yaw {yaw}: {jumped(a, b):.3%} of pixels jump at the portal'

# Shadows: looking straight down, the floor under the balcony edge is darker than in the open.
light, dark = (render('service_deck', ('deck', 15.5, y, 2, 90, -85)) for y in (4.6, 7.6))
assert sum(mean(light, 140, 70, 180, 110)) > 1.3 * sum(mean(dark, 140, 70, 180, 110))

# Free-standing portals: seamless on the side where they are open. Without the vault's mirror floor,
# because the rim stands in both rooms but would be reflected in only one.
plain = Path(tmp.name) / 'plain.p98map'
lab = Path(__file__).resolve().parents[1] / 'game/maps/rip_lab.p98map'
plain.write_text(''.join(l for l in lab.read_text().splitlines(True) if not l.startswith('mirror_floor')))
for start, step in ((('hall', 9 - E, 6.3, 1.7), (2 * E, 0, 0)), (('vault', 34 + E, 5.8, 1.7), (-2 * E, 0, 0))):
    for yaw in (3, 77, 183, 250):
        for pitch in (-35, 5):
            a = render('rip_lab', (*start, yaw, pitch), '--portal-depth=5', f'--map={plain}')
            b = render('rip_lab', (*start, yaw, pitch), '--portal-depth=5', f'--map={plain}', '--push=' + ','.join(map(str, step)))
            assert jumped(a, b) < 0.001, f'rip {start}: yaw {yaw} pitch {pitch}: {jumped(a, b):.3%} of pixels jump'

# From behind it is not there at all: the same picture as without any portals.
bare = Path(tmp.name) / 'bare.p98map'
bare.write_text(''.join(l for l in plain.read_text().splitlines(True) if not l.startswith('rip')))
one = Path(tmp.name) / 'one.p98map'
one.write_text(''.join(l for l in plain.read_text().splitlines(True) if not l.startswith(('rip drift', 'rip_motion drift'))))
behind, front = ('hall', 13, 6, 1.7, 180, 0), ('hall', 5, 6, 1.7, 0, 0)
assert changed(render('rip_lab', behind, f'--map={bare}'), render('rip_lab', behind, f'--map={one}')) < 0.001
assert changed(render('rip_lab', front, f'--map={bare}'), render('rip_lab', front, f'--map={one}')) > 0.1

# Things on the near side of the exit must not block the view through it.
for pose, x in ((('hall', 3, 6, 1.7, 0, 0), 31),):
    post = Path(tmp.name) / 'post.p98map'
    post.write_text(plain.read_text() + f'destructible_wall vault post {x} 3 0 {x + 1} 9 4\n')
    clear, posted = render('rip_lab', pose, f'--map={plain}'), render('rip_lab', pose, f'--map={post}')
    assert changed(clear, posted) < 0.001, f'{changed(clear, posted):.3%} blocked by something behind the exit'

# Two mines, and the player looks into one: they see themselves from behind.
pose = ('hall', 5, 4, 1.7, -125, -3)
apart, paired = render('rip_lab', pose), render('rip_lab', pose, '--mines=-125,55')
assert changed(apart, paired) > 0.05
body = render('rip_lab', pose, '--mines=-125,55', '--portal-depth=1')
r, g, b = mean(body, 158, 90, 163, 98)  # a dark jacket in front of a lit wall
fr, fg, fb = mean(body, 148, 90, 153, 98)
assert r + g + b < 0.6 * (fr + fg + fb), (r, g, b, fr, fg, fb)

# The meters: a body at the bottom left, green when well and redder with every hit,
# and rounds at the bottom right.
def meters(pose, *extra):
    img = render('combat_lab', pose, '--hud', *extra)
    row = [img[(H - 12) * W + x] for x in range(W)]
    figure = [p for y in range(H * 3 // 4, H) for p in img[y * W:y * W + H // 7] if p[1] > 130 and p[1] > p[2] * 2]
    assert len(figure) > 100, 'no body meter'
    return sum(p[0] for p in figure) / sum(p[1] for p in figure), sum(p[0] > 180 for p in row[W - 55:W - 7])


well, rounds = meters(('block', 3, 3, 1.7, 180, 0))
assert well < 0.25 and rounds == 30, (well, rounds)
assert meters(('foundry', 38, 9.5, 1.7, 0, 0), '--wait=3')[0] > well + 0.1  # a guard has had time to hit
# Nothing of the sort without --hud, so that captures stay comparable.
assert changed(render('combat_lab'), render('combat_lab', None, '--hud')) > 0.005

# Spinning changes the picture.
assert changed(render('rip_lab'), render('rip_lab', None, '--wait=2')) > 0.01

# The Green Room portal shows the red room, and nothing when recursion is off.
pose = ('room_a', 7, 4, 1.7, 0, -10)
open_, shut = render('e3_97', pose), render('e3_97', pose, '--portal-depth=0')
r, g, b = mean(open_, 150, 80, 170, 100)
assert r > 2 * g and r > 40, (r, g, b)
assert max(mean(shut, 150, 80, 170, 100)) < 12

# The same switch turns the mirror floor from reflective to opaque.
assert changed(open_, shut) > 0.1

# The mirror shows the portal's glowing rim where geometry says it must: the rim's
# top edge (z = 2.06) seen 8 m away in a floor at z = 0, from an eye at z = 1.7.
pose = ('room_a', 2, 4, 1.7, 0, 0)
lit, flat = render('e3_97', pose), render('e3_97', pose, '--portal-depth=0')
row = int((0.5 + 0.5 * (2.06 + 1.7) / 8 / math.tan(1.22 / 2)) * H)
gain = lambda y0, y1: mean(lit, 150, y0, 170, y1)[1] - mean(flat, 150, y0, 170, y1)[1]
assert gain(row - 1, row + 1) > gain(row + 5, row + 8) + 15, (gain(row - 1, row + 1), gain(row + 5, row + 8))

# Facing portals recurse: each extra level reveals more of the hall.
hall = ('hall', 4, 3, 1, 0, 0)
levels = [render('portal_lab', hall, f'--portal-depth={d}') for d in (1, 2, 3)]
assert all(changed(a, b, 8) > 0 for a, b in zip(levels, levels[1:]))

# --dither16 emits only RGB565 levels, and uses more than one.
dithered = render('e3_97', None, '--dither16')
allowed = [{round(i * 255 / n) for i in range(n + 1)} for n in (31, 63, 31)]
assert all(c in ok for p in dithered for c, ok in zip(p, allowed))
assert render('e3_97') != dithered
print('rendering: PASS')

# The house: every surface that its level names can be drawn without the files of 1998, a door
# opens, and an explosion covers part of the view in fire and leaves less furniture behind.
kitchen = ('home', 20.9, 19, 1.9, -40, -6)
calm, fire, later = (render('talon_house', kitchen, *more) for more in ((), ('--nuke=660',), ('--nuke=4000',)))
hot = sum(r > 200 and 90 < g < r and b < 0.6 * r for r, g, b in fire) / len(fire)
assert hot > 0.02 + sum(r > 200 and 90 < g < r and b < 0.6 * r for r, g, b in calm) / len(calm), hot
assert changed(calm, later) > 0.05
front = ('home', 18.0, 13.2, 1.9, -95, 0)
assert changed(render('talon_house', front), render('talon_house', front, '--use'), 8) > 0.2

# Every level of the chapter can be drawn, and none is lit brighter than the screenshots it
# follows: their darker rooms average 28 to 55 out of 255.
for scene, pose in (('talon_house', ('home', 41.2, 10, 1.7, 30, -6)), ('gas_station', ('road', 33, 20, 1.75, 85, 6)),
                    ('missile_base', ('silo', 307, 8, 1.7, 90, 10)), ('missile_base', ('new_alien', 601, 4, 1.7, 0, 0)), ('canyon', ('canyon', 23, 24, 1.7, 90, 4)),
                    ('trocaran_shuttle', ('loading', 9, 1.8, 1.7, 75, 0)), ('trocaran_shuttle', ('cells', 501.5, 4.5, 1.7, 0, 0))):
    r, g, b = mean(render(scene, pose), 0, 0, W, H)
    assert 12 < 0.3 * r + 0.59 * g + 0.11 * b < 70, (scene, pose, r, g, b)

# The graphics of 1999 add to those of 1997, but do not make it brighter; a scene has black bars.
kitchen = ('home', 24.9, 17.4, 1.75, -35, -14)
plain, rich = (render('talon_house', kitchen, '--skip', '--wait=4', f'--graphics={y}') for y in (1997, 1999))
assert changed(plain, rich, 6) > 0.1
light = [sum(mean(p, 0, 0, W, H)) for p in (plain, rich)]
assert 0.85 < light[1] / light[0] < 1.15, light
film = render('talon_house', None, '--wait=2')
assert max(mean(film, 0, 0, W, 8)) < 2 and sum(mean(film, 0, 60, W, 120)) > 20
