"""Renders real frames offscreen and checks what they contain. Standard library only."""
import math, struct, subprocess, sys, tempfile
from pathlib import Path

EXE = sys.argv[1]
W, H = 320, 180
tmp = tempfile.TemporaryDirectory()


def render(scene, pose=None, *extra):
    out = Path(tmp.name) / 'frame.bmp'
    cmd = [EXE, f'--scene={scene}', f'--size={W}x{H}', f'--capture={out}', *extra]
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


def mean(img, x0, y0, x1, y1):
    px = [img[y * W + x] for y in range(y0, y1) for x in range(x0, x1)]
    return [sum(c) / len(px) for c in zip(*px)]


# Crossing a portal must be invisible: 1 mm before and 1 mm after the plane give
# the same picture, whichever way the player looks. (name, turn added by portal)
E = 0.001
crossings = [
    ('e3_97', ('room_a', 10 - E, 4.3, 1.7), ('room_b', 12 + E, 4.3, 1.7), 0, 0),
    ('portal_lab', ('hall', 6.2, 6 - E, 1.7), ('vault', 20 + E, 3.8, 1.7), 90, -90),
    ('ch01_earth_opening', ('talon_opening', 14 - E, 6, 1.7), ('holding_chamber', 18 + E, 6, 1.7), 0, 0),
]
for scene, before, after, facing, turn in crossings:
    for yaw in (0, 50, -75, 180, 140):
        for pitch in (0, -40):
            a = render(scene, (*before, facing + yaw, pitch), '--portal-depth=5')
            b = render(scene, (*after, facing + yaw + turn, pitch), '--portal-depth=5')
            f = changed(a, b)
            assert f < 0.005, f'{scene}: yaw {yaw} pitch {pitch}: {f:.2%} of pixels jump at the portal'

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
