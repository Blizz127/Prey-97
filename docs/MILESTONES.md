# Milestones

- [1995-verified] Preserve the loader facts: DEMO4.BSP has 2,352 polygons. MACT.WAD uses 20-byte directory entries, 98 textures, an 18-byte header for a 64x64 texture and its smaller sizes. PAL is 768 bytes. COLORMAP is 32x256. Details: PROTOTYPE95.md.
- [1997-98-documented] Capture the E3 Green Room scene and Chapter 1–7 arc from the research notes.
- [reconstructed] Cross-platform SDL3/SDL_GPU renderer, portal traversal, controls, lighting, and dither toggle.
- Verification gates are compile, parser tests, then a brief `--scene=e3_97` launch/frame check.

## Order of work

1. Single-player campaign, chapter by chapter. Done: the house (`talon_house`), which leads to the 1995 level.
2. Next in Chapter 1: gas station and garage, for which most of the surviving pictures were made. Then what every level needs: saving, health stations, switches and scripted moments.
3. Walls that break and structures that topple.
4. Multiplayer comes last.

Gaps are filled in this order: 1995, then 1997-98, then ideas of the 2006 game, marked [2006] in EVIDENCE.md.
