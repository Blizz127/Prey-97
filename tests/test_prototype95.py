"""Draws the 1995 map with the CPU and the GPU renderer and compares the pictures.
Needs PREY_ASSET_ROOT; skipped without it, because the original files are never in Git."""
import os, struct, subprocess, sys, tempfile
from pathlib import Path

soft, gpu = sys.argv[1:3]
root = os.environ.get('PREY_ASSET_ROOT')
if not root:
    print('PREY_ASSET_ROOT not set: the 1995 renderers were NOT compared')
    sys.exit(77)
W, H = 480, 300


def ppm(path):
    data = path.read_bytes()
    head = f'P6\n{W} {H}\n255\n'.encode()
    assert data.startswith(head)
    return data[len(head):]


def bmp(path):
    data = path.read_bytes()
    offset, = struct.unpack_from('<I', data, 10)
    w, h = struct.unpack_from('<ii', data, 18)
    step = struct.unpack_from('<H', data, 28)[0] // 8
    assert (w, abs(h)) == (W, H)
    stride = (W * step + 3) & ~3
    out = bytearray()
    for y in range(H) if h < 0 else reversed(range(H)):
        for x in range(W):
            p = offset + y * stride + x * step
            out += bytes((data[p + 2], data[p + 1], data[p]))
    return bytes(out)


with tempfile.TemporaryDirectory() as d:
    a, b = Path(d) / 'a.ppm', Path(d) / 'b.bmp'
    for view in [None, ('MARK2.DMO', 300), ('MARK2.DMO', 986), ('TEST.DMO', 328), ('MARK.DMO', 0)]:
        s, g = [], []
        if view:
            file = Path(root) / view[0]
            if not file.exists():
                continue
            s = [f'--demo={file}', f'--frame={view[1]}']
            g = [f'--demo95={file}', f'--demo95-frame={view[1]}']
        subprocess.run([soft, f'--asset-root={root}', f'--output={a}', f'--size={W}x{H}', *s], check=True, stdout=subprocess.DEVNULL)
        subprocess.run([gpu, f'--prototype95-root={root}', f'--capture={b}', f'--size={W}x{H}', *g], check=True, stdout=subprocess.DEVNULL)
        p, q = ppm(a), bmp(b)
        # The CPU copies the program's 8-pixel texture steps, the GPU does not.
        off = sum(max(abs(p[i + c] - q[i + c]) for c in range(3)) > 48 for i in range(0, len(p), 3)) / (W * H)
        same = sum(p[i:i + 3] == q[i:i + 3] for i in range(0, len(p), 3)) / (W * H)
        lit = sum(max(p[i:i + 3]) > 24 for i in range(0, len(p), 3)) / (W * H)
        assert lit > 0.05, (view, 'nearly black', lit)
        assert off < 0.01, (view, 'pictures differ', off)
        assert same > 0.75, (view, 'too few identical pixels', same)
        print(view or 'start', f'identical {same:.1%}, clearly different {off:.2%}, lit {lit:.0%}')
    # The 1997-98 game on the same map: the original walls behind a guard, a portal and the gun.
    cmd = [gpu, '--scene=demo4_97', f'--assets95={root}', '--no-dither16', f'--capture={b}', f'--size={W}x{H}']
    subprocess.run([*cmd, '--pose=demo4,26.4,30.2,4.77,65,-3'], check=True, stdout=subprocess.DEVNULL)
    plain = bmp(b)
    subprocess.run([*cmd, '--pose=demo4,26.4,30.2,4.77,65,-3', '--hud'], check=True, stdout=subprocess.DEVNULL)
    held = bmp(b)
    wad = (Path(root) / 'MACT.WAD').read_bytes()
    count, at = struct.unpack_from('<II', wad, 4)
    lumps = {wad[at + 20 * i + 12:at + 20 * i + 20].rstrip(b'\0'): struct.unpack_from('<I', wad, at + 20 * i)[0] for i in range(count)}
    pal = wad[lumps[b'PAL']:lumps[b'PAL'] + 768]
    original = {pal[i:i + 3] for i in range(0, 768, 3)}
    share = sum(plain[i:i + 3] in original for i in range(0, len(plain), 3)) / (W * H)
    assert 0.8 < share < 0.999, ('original colours', share)  # nearly all of it, except the guard
    corner = [i for i in range(0, len(held), 3) if (i // 3) % W > W * .55 and i // 3 // W > H * .65]
    gun = sum(held[i:i + 3] != plain[i:i + 3] for i in corner) / len(corner)
    assert gun > 0.1, ('no gun', gun)
    subprocess.run([*cmd, '--pose=demo4,26.2,21.9,4.77,20,-3'], check=True, stdout=subprocess.DEVNULL)
    picture = bmp(b)
    purple = sum(picture[i + 2] > 170 and picture[i + 1] < picture[i] < picture[i + 2] for i in range(0, len(picture), 3)) / (W * H)
    assert purple > 0.01, ('no portal', purple)
    print(f'merged game: {share:.0%} original colours, gun {gun:.0%} of its corner, portal rim {purple:.1%}')
print('prototype95: PASS')
