"""Every shipped map must load in the engine, directly and after map2portal."""
import subprocess, sys, tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
exe = sys.argv[1]
check = lambda p: subprocess.run([exe, '--check', f'--map={p}'], capture_output=True, text=True)

maps = sorted((root / 'game/maps').glob('*.p98map'))
assert len(maps) >= 3
with tempfile.TemporaryDirectory() as d:
    for m in maps:
        direct = check(m)
        assert direct.returncode == 0, direct.stderr
        out = Path(d) / m.name
        subprocess.run([sys.executable, str(root / 'tools/map2portal/map2portal.py'), str(m), str(out)], check=True)
        converted = check(out)
        assert converted.returncode == 0, converted.stderr
        assert converted.stdout.split(': ', 1)[1] == direct.stdout.split(': ', 1)[1]
    bad = Path(d) / 'bad.p98map'
    bad.write_text('version 1\nsector a green 0 0 0 1 1\n')
    result = check(bad)
    assert result.returncode == 1 and 'bad.p98map:2:' in result.stderr
print('map pipeline: PASS')
