#!/usr/bin/env python3
"""Compares our 1995 renderers with pictures from the real PREY.EXE, run in DOSBox.

    tools/compare_prey95.py ORIGINAL_FILES BUILD_DIR OUTPUT_DIR [NAME=FILE.DMO:FRAME ...]

Needs dosbox, Xvfb and xdotool. Nothing original is changed; the program runs in a
temporary copy. OUTPUT_DIR gets one .ppm per view with three pictures side by side: program, CPU, GPU.
Those pictures show original artwork, so keep them out of Git.
"""
import os, re, shutil, struct, subprocess, sys, tempfile, time
from pathlib import Path

VIEWS = ['mark_700=MARK.DMO:700', 'mark_1100=MARK.DMO:1100', 'mark2_300=MARK2.DMO:300', 'mark2_986=MARK2.DMO:986',
         'mark2_1500=MARK2.DMO:1500', 'mark2_1800=MARK2.DMO:1800', 'test_328=TEST.DMO:328', 'test_600=TEST.DMO:600',
         'sky=MARK.DMO:0']
W, H, CAMERA = 320, 200, 152


def lbm(path):
    """An uncompressed or ByteRun1 LBM as RGB bytes."""
    d, i = path.read_bytes(), 12
    while i < len(d):
        kind, (n,) = d[i:i + 4], struct.unpack('>I', d[i + 4:i + 8])
        body = d[i + 8:i + 8 + n]
        if kind == b'BMHD':
            size, packed = struct.unpack('>HH', body[:4]), body[10]
        elif kind == b'CMAP':
            palette = body
        elif kind == b'BODY':
            pixels = body
        i += 8 + n + (n & 1)
    assert size == (W, H), size
    if packed:
        out, i = bytearray(), 0
        while len(out) < W * H:
            c = pixels[i]
            if c < 128:
                out += pixels[i + 1:i + 2 + c]
                i += c + 2
            else:
                out += pixels[i + 1:i + 2] * (257 - c)
                i += 2
        pixels = bytes(out)
    return b''.join(palette[3 * p:3 * p + 3] for p in pixels[:W * H])


def bmp(path):
    d = path.read_bytes()
    offset, = struct.unpack_from('<I', d, 10)
    w, h = struct.unpack_from('<ii', d, 18)
    step = struct.unpack_from('<H', d, 28)[0] // 8
    assert (w, abs(h)) == (W, H)
    stride = (W * step + 3) & ~3
    rows = range(H) if h < 0 else reversed(range(H))
    return b''.join(bytes((d[p + 2], d[p + 1], d[p])) for y in rows for p in range(offset + y * stride, offset + y * stride + W * step, step))


class Prey:
    """The running program, driven by key presses."""
    def __init__(self, original, folder):
        self.dir, self.env = folder / 'prey', dict(os.environ, SDL_AUDIODRIVER='dummy')
        shutil.copytree(original, self.dir)
        for p in self.dir.iterdir():
            p.chmod(0o644)
            if re.fullmatch(r'(?i)cam\.dmp|prey\d+\.lbm', p.name):
                p.unlink()
        read, write = os.pipe()
        self.screen = subprocess.Popen(['Xvfb', '-displayfd', str(write), '-screen', '0', '800x600x24'], pass_fds=[write], stderr=subprocess.DEVNULL)
        os.close(write)
        self.env['DISPLAY'] = ':' + os.read(read, 16).decode().strip()
        (folder / 'conf').write_text('[sdl]\noutput=surface\n[cpu]\ncore=dynamic\ncycles=60000\n[mixer]\nnosound=true\n'
                                     f'[autoexec]\nmount c "{self.dir}"\nc:\nprey demo4\n')
        self.dos = subprocess.Popen(['dosbox', '-conf', str(folder / 'conf')], env=self.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def keys(self, *args):
        subprocess.run(['xdotool', *args], env=self.env, stderr=subprocess.DEVNULL)

    def tap(self, key, alt=False, after=1.0):
        if alt:
            self.keys('keydown', 'alt'); time.sleep(.2)
        self.keys('keydown', key); time.sleep(.25); self.keys('keyup', key)
        if alt:
            time.sleep(.2); self.keys('keyup', 'alt')
        time.sleep(after)

    def files(self, pattern):
        return {p for p in self.dir.iterdir() if re.fullmatch('(?i)' + pattern, p.name)}

    def picture(self):
        before = self.files(r'prey\d+\.lbm')
        self.tap('BackSpace', after=1.5)
        new = self.files(r'prey\d+\.lbm') - before
        return lbm(new.pop()) if new else None

    def start(self):
        """Waits for the map, then steps from outlines through flat colours to textures."""
        deadline, seen = time.time() + 120, []
        while time.time() < deadline:
            p = self.picture()
            if p is None:
                continue
            colours = len({p[i:i + 3] for i in range(0, len(p), 3)})
            if colours > 20:
                self.tap('w')
                return
            self.tap('w')
        raise SystemExit('PREY.EXE did not get as far as drawing the map')

    def look(self, camera):
        """Loads a camera, lets the program level it, and returns its picture and its own camera."""
        where = struct.unpack('<3f', camera[0x60:0x6c])
        for _ in range(4):
            for p in self.files(r'cam\.dmp'):
                p.unlink()
            (self.dir / 'CAM.DMP').write_bytes(camera)
            self.tap('l', alt=True, after=.3)
            self.keys('keydown', 'alt'); time.sleep(2.5); self.keys('keyup', 'alt'); time.sleep(.5)
            picture = self.picture()
            for p in self.files(r'cam\.dmp'):
                p.unlink()
            self.tap('d', alt=True)
            saved = self.files(r'cam\.dmp')
            if picture and saved:
                now = saved.pop().read_bytes()
                # Collision may nudge it off a wall, but no further.
                if len(now) == CAMERA and max(abs(a - b) for a, b in zip(where, struct.unpack('<3f', now[0x60:0x6c]))) < 4000:
                    return picture, now
        raise SystemExit('PREY.EXE did not accept the camera')

    def stop(self):
        for p in (self.dos, self.screen):
            p.kill()
            p.wait()


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    original, build, out = map(Path, sys.argv[1:4])
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        prey = Prey(original, t)
        try:
            prey.start()
            totals = [0, 0]
            views = sys.argv[4:] or VIEWS
            for view in views:
                name, file, frame = re.fullmatch(r'([^=]+)=([^:]+):(\d+)', view).groups()
                at = int(frame) * CAMERA
                real, camera = prey.look((original / file).read_bytes()[at:at + CAMERA])
                (t / 'view.dmo').write_bytes(camera)
                quiet = dict(check=True, stdout=subprocess.DEVNULL)
                subprocess.run([build / 'prey_soft95', f'--asset-root={original}', f'--output={t}/a.ppm', f'--size={W}x{H}', f'--demo={t}/view.dmo'], **quiet)
                subprocess.run([build / 'prey_gpu98', f'--prototype95-root={original}', f'--capture={t}/b.bmp', f'--size={W}x{H}', f'--demo95={t}/view.dmo'], **quiet)
                ours = [(t / 'a.ppm').read_bytes()[-W * H * 3:], bmp(t / 'b.bmp')]
                same = [sum(real[i:i + 3] == o[i:i + 3] for i in range(0, len(real), 3)) / (W * H) for o in ours]
                totals = [a + b for a, b in zip(totals, same)]
                print(f'{name:12} identical pixels: CPU {same[0]:.1%}, GPU {same[1]:.1%}', flush=True)
                line = W * 3
                (out / f'{name}.ppm').write_bytes(b'P6\n%d %d\n255\n' % (W * 3, H) + b''.join(
                    p[y * line:(y + 1) * line] for y in range(H) for p in (real, *ours)))
            print(f'{"average":12} identical pixels: CPU {totals[0] / len(views):.1%}, GPU {totals[1] / len(views):.1%}')
        finally:
            prey.stop()


main()
