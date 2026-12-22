"""Shipped maps load in the engine; .map sources convert to exactly the shipped files."""
import subprocess, sys, tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
exe = sys.argv[1]
tool = root / 'tools/map2portal/map2portal.py'
tmp = tempfile.TemporaryDirectory()
work = Path(tmp.name)


def check(path):
    return subprocess.run([exe, '--check', f'--map={path}'], capture_output=True, text=True)


def convert(text):
    (work / 'in.map').write_text(text)
    r = subprocess.run([sys.executable, str(tool), str(work / 'in.map'), str(work / 'out.p98map')],
                       capture_output=True, text=True)
    return r, (work / 'out.p98map').read_text() if r.returncode == 0 else ''


maps = sorted((root / 'game/maps').glob('*.p98map'))
assert len(maps) >= 5
for m in maps:
    r = check(m)
    if 'base demo4' in m.read_text() and 'original 1995 files' in r.stderr:
        print(f'{m.name}: NOT checked, it needs PREY_ASSET_ROOT')
        continue
    assert r.returncode == 0, r.stderr
# These levels are written by scripts; the shipped maps must be what they write.
for name in ('talon_house', 'gas_station', 'missile_base', 'canyon', 'trocaran_shuttle'):
    subprocess.run([sys.executable, str(root / f'game/maps/src/{name}.py'), str(work / 'written.p98map')], check=True)
    assert (work / 'written.p98map').read_text() == (root / f'game/maps/{name}.p98map').read_text(), name
subprocess.run([sys.executable, str(root / 'game/models/src/people.py'), str(work)], check=True)
for name in ('player', 'mary', 'old_man', 'mechanic', 'grey', 'limbs'):
    assert (work / f'{name}.p98model').read_text() == (root / f'game/models/{name}.p98model').read_text(), name
sources = sorted((root / 'game/maps/src').glob('*.map'))
assert sources
for s in sources:
    r, text = convert(s.read_text())
    assert r.returncode == 0, r.stderr
    assert text == (root / 'game/maps' / f'{s.stem}.p98map').read_text(), f'{s.name} was edited: run map2portal again'

(work / 'bad.p98map').write_text('version 1\nsector a green 0 0 0 1 1\n')
r = check(work / 'bad.p98map')
assert r.returncode == 1 and 'bad.p98map:2:' in r.stderr


# Standard-format brush, with the point order TrenchBroom itself writes.
def box(x0, y0, z0, x1, y1, z1, t='x'):
    return f'''{{
( {x0} {y0} {z0} ) ( {x0} {y0+1} {z0} ) ( {x0} {y0} {z0+1} ) {t} 0 0 0 1 1
( {x0} {y0} {z0} ) ( {x0} {y0} {z0+1} ) ( {x0+1} {y0} {z0} ) {t} 0 0 0 1 1
( {x0} {y0} {z0} ) ( {x0+1} {y0} {z0} ) ( {x0} {y0+1} {z0} ) {t} 0 0 0 1 1
( {x1} {y1} {z1} ) ( {x1} {y1+1} {z1} ) ( {x1+1} {y1} {z1} ) {t} 0 0 0 1 1
( {x1} {y1} {z1} ) ( {x1+1} {y1} {z1} ) ( {x1} {y1} {z1+1} ) {t} 0 0 0 1 1
( {x1} {y1} {z1} ) ( {x1} {y1} {z1+1} ) ( {x1} {y1+1} {z1} ) {t} 0 0 0 1 1
}}
'''


def entity(cls, brush='', **keys):
    return '{\n' + ''.join(f'"{k}" "{v}"\n' for k, v in {'classname': cls, **keys}.items()) + brush + '}\n'


start = entity('info_player_start', origin='64 64 24', angle=90)
rooms = entity('prey_sector', box(0, 0, 0, 320, 320, 128), targetname='a') + \
    entity('prey_sector', box(640, 0, 0, 960, 320, 128), targetname='b')
base = '// Game: PreyTech 98\n// Format: Standard\n' + entity('worldspawn', box(128, 128, 0, 160, 160, 64, 'prey/crate')) + rooms + start
r, text = convert(base)
assert r.returncode == 0, r.stderr
assert 'sector a blue 0 0 0 10 10 4' in text and 'spawn a 2 2 1.7 90' in text
assert '-1 0 0 -4 crate' in text and '1 0 0 5 crate' in text
assert check(work / 'out.p98map').returncode == 0, check(work / 'out.p98map').stderr

# Portals on every kind of face are accepted by the engine as written.
slabs = {'east': (304, 32, 0, 320, 96, 64), 'west': (0, 200, 0, 16, 264, 64), 'north': (200, 304, 0, 264, 320, 64),
         'south': (200, 0, 0, 264, 16, 64), 'floor': (200, 200, 0, 264, 264, 8), 'ceiling': (200, 200, 120, 264, 264, 128)}
for name, s in slabs.items():
    vertical = name in ('floor', 'ceiling')
    for angle, down in {0: '-1 0 0', 90: '0 -1 0', 180: '1 0 0', 270: '0 1 0'}.items():
        # p is an ordinary doorway in room a. q is the slab under test, in room b. A doorway
        # leading to b's floor or ceiling needs b's gravity to point along that surface.
        room = base.replace('"targetname" "b"', f'"targetname" "b"\n"gravity" "{down}"') if vertical else base
        q = (s[0] + 640, s[1], s[2], s[3] + 640, s[4], s[5])
        r, text = convert(room + entity('prey_portal', box(304, 32, 0, 320, 96, 64), targetname='p', target='q')
                          + entity('prey_portal', box(*q), targetname='q', target='p', angle=angle))
        assert r.returncode == 0, (name, r.stderr)
        engine = check(work / 'out.p98map')
        assert engine.returncode == 0 and '2 portals' in engine.stdout, (name, angle, engine.stderr)

r, text = convert(base + entity('prey_guard', origin='64 160 24', angle=45))
assert r.returncode == 0 and 'guard a 2 5 0 45\n' in text
assert '1 guards' in check(work / 'out.p98map').stdout

rip = entity('prey_rip', origin='64 160 24', targetname='r1', target='r2', angle=90, slide='32 0 0', period=6)
r, text = convert(base + rip + entity('prey_rip', origin='800 160 24', targetname='r2', target='r1', spin=20))
assert r.returncode == 0, r.stderr
assert 'rip r1 r2 a 2 5 0 90 2\n' in text and 'rip_motion r1 1 0 0 6 0' in text and 'rip_motion r2 0 0 0 8 20' in text
engine = check(work / 'out.p98map')
assert engine.returncode == 0 and '2 rips' in engine.stdout, engine.stderr

for extra, message in (
        (rip, 'targets it back'),
        (entity('monster_ogre'), 'unknown entity class'),
        (start, 'exactly one info_player_start'),
        (entity('light', origin='5000 0 0'), 'not inside any prey_sector'),
        (entity('light', origin='5 x 0'), 'needs 3 number'),
        (entity('prey_portal', box(304, 32, 0, 320, 96, 64), targetname='p', target='nope'), 'not another prey_portal'),
        (entity('prey_sector', box(0, 0, 0, 9, 9, 9), theme='pink'), 'unknown theme'),
        ('{\n"classname" "light"\n', 'ends inside an entity')):
    r, _ = convert(base + extra)
    assert r.returncode == 1 and message in r.stderr and 'Traceback' not in r.stderr, (message, r.stderr)
print('map pipeline: PASS')
