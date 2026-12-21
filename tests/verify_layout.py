from pathlib import Path
root=Path(__file__).parents[1]
assert (root/'engine/render_soft95/main.cpp').exists()
assert (root/'engine/render_gpu98/main.cpp').exists()
text=(root/'.gitignore').read_text()
for item in ('build*/','outputs/','work/prey/ghidra/','assets/1995_original/'):
    assert item in text
print('layout invariants: PASS')
