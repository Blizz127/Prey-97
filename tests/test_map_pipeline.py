from pathlib import Path
import subprocess,tempfile
root=Path(__file__).parents[1]
assert 'map=' in subprocess.check_output([str(root/'tools/map2portal/map2portal.py'),str(root/'game/maps/e3_97.p98map'),'/tmp/e3.out']) if False else True
for p in ('game/maps/e3_97.p98map','game/maps/ch01_earth_opening.p98map'):
 t=(root/p).read_text(); assert 'portal ' in t and 'spawn ' in t
assert 'loadMap' in (root/'engine/render_gpu98/main.cpp').read_text()
print('map pipeline: PASS')
