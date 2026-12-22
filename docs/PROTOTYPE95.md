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
| Light: each 16x16 block of texels has one `COLORMAP` row, the mean of its four corners divided by 8 | Program: `SURFACE_MungeShadeMap_`, `RASTER_DrawBlockLine_`. This is `blockshading = 1`, as in the shipped `PREY.CFG`. The other setting looks garbled in the program itself |
| Smaller textures start at a depth of 20,454 units and again at every doubling | Program: `SetMipdists_`, `MipmapSubdivide_` |
| Sky: texture `PREY22` on a dome, wherever nothing else is drawn | Program: `RenderSky_`, `SkyTextureSpan_` |
| A pixel is sampled at its top left corner. Perspective is worked out every 8 pixels, for the sky every 64 | Program: `TextureSpan_`. Pictures: any other sampling point matches far worse |
| View is 320x200 with a focal length of 159.8, just over 90 degrees across | Program: `InitCamera_`, `PerspectiveProject_` |
| Solid space: a BSP node with no `back` child. Its `outid` picks a list of walls stored in `DEMO4.BIN` after the visibility data | Program: `CollectBlockingCandidates_`, `InsertBlockWalls_`. All 676 fit |
| Movement: 100 updates a second. A key adds 300 units an update, 600 when running, never more than 600 in all | Program: `KeyboardControl_`, `PlayerTryMove_`, `StartUp_` |
| The body is two balls: 1,800 around the eye, 200 around the feet 10,000 below. On contact it slides along the nearest wall that frees it and keeps 70% of its step | Program: `PlayerTryMove_`, `ProcessBlockingCandidates_` |
| Gravity is off at first and toggled by a key. Then 120 a step pulls down, a jump adds 1,000, and you can jump in mid-air | Program: `_gravity`, `_GravityVector`, `KeyboardControl_` |
| `*.DMO`: one 152-byte camera per drawn frame | Program: `UpdateDemo_`. MARK has 1,453, MARK2 1,973, TEST 657 |

## How close we are

Compared with the running program: `PREY.EXE` in DOSBox, nine cameras from the 1995 recordings, 320x200. Repeat it with `tools/compare_prey95.py`.

| Renderer | Pixels with exactly the program's colour |
|---|---|
| `prey_soft95` (CPU) | 94.1% on average, 89.5% to 99.4% by view |
| `prey_gpu98 --prototype95-root` (GPU) | 90.2% on average, 82.3% to 99.4% by view |

Most of the other pixels are off by one texel or a single step in brightness. Known reasons:

- The GPU works out perspective at every pixel, not every 8th. That is deliberate: it avoids the program's texture wobble.
- The program rounds in fixed point, and its polygon edges can land a pixel away.
- The program sometimes leaves out walls it should draw, because of its visibility data. At TEST.DMO frame 600 sky shows through a wall. With `cellvis = 0` in `PREY.CFG` the program draws that wall, as we always do.

Movement was checked separately:

- `PlayerTryMove_` was run in an emulator beside ours: 4,300 single updates without gravity and 6,450 with it, all the same to within 0.1 units. `tests/test_blocks95.cpp` keeps eleven of its walks.
- In the running program the walk key was held for 9 seconds from four recorded cameras. Three walks came to rest, at the same place as ours to the unit. The fourth was still moving when the key was let go, and ended 0.5% of its length away.
- One known difference: the program measures its distance to each wall when it draws a frame, so on a slow machine it can use values a few updates old. We always use current ones.

Not done:

- Actors: the program sets up three moving blocks (`InitActorList_`).
- Holding a turn key. We turn with the mouse only. Automatic levelling is not needed, since our view cannot roll.
- The program starts with outlines only and the view rolled a quarter turn. We start textured and level.
- The recording rate is not in the files. We play 30 frames a second.

## The 1995 map as the ground for the 1997-98 game

`game/maps/demo4_97.p98map` starts with `base demo4`. That line loads the original map from the player's own files. The rest of the file adds 1997-98 content on top. This is the default level when the original files are found.

What stays original: the shape of every wall and floor, which texture is where, and where you start. The level is drawn in the manner of 1998: the textures are enlarged and smoothed, the light of 1995 is blended and joined by coloured lamps, and the sky is new. `--prototype95-root` still shows the 1995 look exactly. The solid space is the same too: 40,000 random points are compared in `tests/test_blocks95.cpp`.

What the newer game brings: its own walking, running, jumping and gravity, portals, mines, guards, the revolver and sound.

Our own decisions, since nothing documents how the two were to fit together:

- **Scale.** 6,000 map units are a metre. The program's eye is 10,200 units above the ground, ours 1.7 m, so the player is exactly as tall in both.
- **Holes.** Some floors and walls are drawn but compiled as open space, so in the 1995 program you fall through them. The newer game backs 41 such places with plates 10 cm thick. The exact 1995 mode leaves them alone.
- **Doubled surfaces.** 24 pairs of polygons lie exactly on each other. Where the larger covers the smaller completely, only the larger is drawn. The exact 1995 mode draws both.
- **Falling off.** The level floats in open sky. Reaching the bottom of it is death.
- Where the guards and the portals are.

This is not a level 3D Realms made. Nothing found says the 1997-98 team kept this map, and their team and lead had changed since 1995.
