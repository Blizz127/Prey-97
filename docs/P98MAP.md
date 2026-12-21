# .p98map format, version 1

[reconstructed] This is the project's own text format, not a 1997-98 file format. One entity per line, `#` starts a comment, units are metres, Z is up. The loader rejects anything it does not understand and reports `file:line`.

| Entity | Fields |
|---|---|
| `version` | `1`, must come first |
| `sector` | name, theme (`green` `amber` `blue` `alien`), min xyz, max xyz |
| `portal` | name, from, to, center xyz, right xyz, up xyz, flags, size |
| `mirror_floor` | sector, x0 y0 z0 x1 y1, reflectivity 0-1. Must cover the whole floor |
| `light` | sector, position xyz, color rgb, radius |
| `spawn` | sector, eye xyz, optional yaw in degrees (0 = +X, 90 = +Y) |
| `trigger` | name, sector, min xyz, max xyz. Fires once |
| `destructible_wall` | sector, name, min xyz, max xyz. Takes three hits |
| `creature` | sector, position xyz, patrol radius |

`right` and `up` must each point along a world axis, and `right` x `up` must point out of the room, through the portal. Any wall, floor or ceiling works; apertures on one face may not overlap. Every portal needs a return portal of the same size. The nth portal X to Y links to the nth portal Y to X; portals from a sector to itself link in consecutive pairs.

## Gravity

[reconstructed] Gravity belongs to the player, starts as -Z and is rotated by every portal crossed. The view therefore never jumps, and a level designer turns gravity by choosing the two apertures. The `up` of one side becomes the `up` of the other, so:

- A wall portal linked to a floor portal puts the player on the wall next to that floor. Place the floor portal against the wall that lies opposite its `up`, or the player will drop the remaining distance.
- A floor portal linked to a wall portal makes the player fall sideways across the room.
- A floor portal linked to a ceiling portal with the same `up` keeps gravity unchanged.

The same portal pair in reverse undoes the turn. How the 1997-98 engine handled this is not documented in our notes, so this rule is our design choice.

`gravity_lab` contains one of each.

## Interpretations to confirm

The first two maps predate this document, and two fields had no written meaning.

- The last two portal numbers (`0 2`) are read as reserved flags and the side length of a square aperture. A 2 m opening centred at z=1 sits exactly on the floor. They could also have been meant as something and a recursion depth of 2.
- The last `mirror_floor` number (`0.35`, `0.25`) is read as reflectivity, not a height.

## Current limits

Sectors are axis-aligned boxes and portals are axis-aligned squares. Creatures ignore portals and always use -Z as down. Walls broken by the player do not leave debris, and triggers only log an event.
