# .p98map format, version 1

[reconstructed] This is the project's own text format, not a 1997-98 file format. One entity per line, `#` starts a comment, units are metres, Z is up. The loader rejects anything it does not understand and reports `file:line`.

| Entity | Fields |
|---|---|
| `version` | `1`, must come first |
| `sector` | name, theme (`green` `amber` `blue` `alien` `slate` `rust`), min xyz, max xyz |
| `portal` | name, from, to, center xyz, right xyz, up xyz, flags, size |
| `mirror_floor` | sector, x0 y0 z0 x1 y1, reflectivity 0-1. Must cover the whole floor |
| `light` | sector, position xyz, color rgb, radius |
| `spawn` | sector, eye xyz, optional yaw in degrees (0 = +X, 90 = +Y) |
| `trigger` | name, sector, min xyz, max xyz. Fires once |
| `destructible_wall` | sector, name, min xyz, max xyz. Takes three hits |
| `creature` | sector, position xyz, patrol radius |
| `guard` | sector, feet xyz, yaw in degrees. An enemy, see EVIDENCE.md |
| `rip` | name, target rip, sector, foot xyz (middle of the bottom edge), yaw in degrees, size (2 or more) |
| `rip_motion` | rip, slide xyz, period in seconds, spin in degrees per second |

`right` and `up` must each point along a world axis, and `right` x `up` must point out of the room, through the portal. Any wall, floor or ceiling works; apertures on one face may not overlap. Every portal needs a return portal of the same size. The nth portal X to Y links to the nth portal Y to X; portals from a sector to itself link in consecutive pairs.

## Rips

A rip is an upright free-standing portal. Both sides work: going in one side brings you out of the matching side of its partner. Rips come in pairs that name each other. With `rip_motion` one drifts from its foot to foot + slide and back, and spins about the room's up. The yaw is measured like the spawn yaw in rooms with ordinary gravity.

You pass when your eye does. If there is no standing room on the other side, the rip acts as a wall. Leave about half a metre free on both sides, because walls behind a rip still stop you. Baked light does not pass through rips, and creatures ignore them.

Portal mines open the same kind of rip, 2 m wide.

## Gravity

`gravity <sector> <x y z>` sets the direction things fall in a room, along one world axis. Rooms without it use `0 0 -1`. The spawn room must be ordinary.

A portal turns the view, so it also turns "down". The loader rejects a portal whose turn does not end at the next room's gravity. Per-room gravity is documented; this rule is our choice (see [EVIDENCE.md](EVIDENCE.md)).

`gravity_lab` has a doorway into a sideways room, a hole you fall through sideways, and an endless fall.

## Brushes

`brush <sector>` is followed by one or more groups of `nx ny nz distance material`: a plane whose normal points out of the solid. The planes must enclose a convex shape. Materials are `panel`, `floor`, `ceiling`, `organic`, `crate`, `trim`, or `auto` to follow the sector's theme. Brushes cast shadows, stop players and shots, and are clipped to the sector box when drawn.

Write these with TrenchBroom, not by hand: see [tools/trenchbroom/README.md](../tools/trenchbroom/README.md).

## Interpretations to confirm

The first two maps predate this document, and two fields had no written meaning.

- The last two portal numbers (`0 2`) are read as reserved flags and the side length of a square aperture. A 2 m opening centred at z=1 sits exactly on the floor. They could also have been meant as something and a recursion depth of 2.
- The last `mirror_floor` number (`0.35`, `0.25`) is read as reflectivity, not a height.

## Current limits

Sectors are axis-aligned boxes that brushes fill in, and portals are axis-aligned squares on the box. Creatures ignore portals and brushes and always use -Z as down. Walls broken by the player do not leave debris, and triggers only log an event.

## Building on the 1995 map

    base demo4

Must come right after `version`. Adds the room `demo4`, which is the original 1995 map in metres with z up, read from the player's own files. `rip`, `guard`, `light`, `trigger` and more rooms can follow. Without a `spawn` line the player starts where the 1995 program does. Lights added here only brighten the original walls after `relight`.

| Entity | Fields |
|---|---|
| `relight` | `demo4`, tint rgb. Draws the 1995 map in the manner of 1998: enlarged smooth textures, and light maps that start from the light of 1995 times the tint, then add lamps, sky light and bounces |
| `reskin` | 1995 texture, picture file, tiles across, tiles down, optional gain. Shows a BMP or TGA from the textures folder (`--textures=DIR`, `$PREY_TEXTURES98`, or `textures/` in the game's folder) in place of a 1995 texture, one picture over that many old tiles. Needs `relight`. Without the folder the old texture is used |
| `polished` | `demo4`, x0 y0 z x1 y1, reflectivity 0-1. Floor polygons of the 1995 map at that height reflect. Needs `relight` |

## Lamps, sky and rings

| Entity | Fields |
|---|---|
| `strip` | sector, end xyz, end xyz, facing xyz, width, color rgb, radius. A glowing tube on a wall, and the lamps for it |
| `sky` | sector, color overhead rgb, color at the horizon rgb, cloud rgb, light rgb. Clouds outside a room, visible where it has no walls: today only the 1995 map |
| `rip_rings` | rip name. Makes the opening round and puts three rings around it, two of them turning. Both rips of a pair need it |
