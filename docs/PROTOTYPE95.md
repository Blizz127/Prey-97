# The 1995 prototype: file formats and how it draws

Everything here was read on 2026-12-21 from the original files, which are never stored in Git, and from how `PREY.EXE` (which still has its symbol names) uses them. "Files" means the data proves it alone. "Program" means it comes from reading or emulating the named routine.

No code was copied from the program. But the drawing rules did come from reading its machine code, so this part of the project is not clean-room in the strict sense, where one person reads and another writes.

| Fact | Source |
|---|---|
| `DEMO4.BSP` vertices are index triples into three coordinate tables: 3,285 vertices, 2,352 polygons | Files |
| +Y is up. Gravity is (0, -1, 0), and levelling rolls the view until +Y is up | Program: `_UnitGravityVector`, `CorrectCamera_` |
| Polygons run counter-clockwise seen from the front | Files: true of all 2,352 against their stored plane |
| Texture position is `(point - to) . tu / 4096` and the same with `tv`, in texels: one texel per 64 map units | Program: `UVatXYZ_`, `LoadMap_` |
| `to` is then moved to the light map's corner, which shifts the texture too | Program: `ReadBSPPolygon_`, run after `InitPolygonShademaps_` |
| Texture lump: width, height, number of sizes, a flag (a byte each), a 16-bit offset per size, pixels. 18 bytes of header for a 64x64 texture, not 19 or 4 | Files, and `TexturePrep_` |
| The flag is 2 in `SKY1` and `COOL1`, otherwise 0 | Files. Meaning unknown |
| `COLORMAP`: 6-byte header, 32 rows of 256, 2 spare bytes. Row 0 is darkest, row 16 leaves colours alone, row 31 is brightest | Program: `SURFACE_Startup_`. Files |
| `DEMO4.BIN`: visibility data, then one light map per polygon with a sample every 16 texels | Program: `InitVolumeData_`, `InitPolygonShademaps_`. Parses to the last byte |
| Light: keep the top 4 bits of each sample, blend between samples, use the top 5 bits as the `COLORMAP` row | Program: `SURFACE_MungeShadeMap_`, `SURFACE_PreCalculateBlock_`, `DrawShadeSpan_` |
| View is 320x200, 90 degrees across | Program: `InitCamera_`, `PerspectiveProject_` |
| `*.DMO`: one 152-byte camera per drawn frame | Program: `UpdateDemo_`. MARK has 1,453, MARK2 1,973, TEST 657 |

## How close we are

`prey_soft95` and `prey_gpu98 --prototype95-root` follow all of the above and are compared with each other by `tests/test_prototype95.py`. **Neither has been compared with a picture from the running program.** Known differences:

- The sky is missing. Uncovered pixels are black; the program draws the texture `PREY22` there.
- The CPU renderer always uses the full-size texture. The GPU one uses the smaller sizes, but the graphics card picks when, not the program's own distances.
- The program's light blending steps in fixed point, so single pixels can land one brightness row away.
- No actors and no collision. You fly through walls.
- The recording rate is not in the files. We play 30 frames a second.
