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
| `material` | name, picture file or `-`, metres across, metres down (0: fitted to every face), gain, stand-in, its color rgb. The stand-in (a built-in material) is used without the file |
| `look` | sector, materials of walls, floor and ceiling. `auto` follows the theme, `none` is not drawn |
| `box` | sector, min xyz, max xyz, material, then any of `x-` `x+` `y-` `y+` `z-` `z+` with a material for that side |
| `breakable` | sector, name, min xyz, max xyz, material, shots it takes, material of its pieces, then sides as for `box`, and optionally `blast` and a radius: it explodes. With the material `none` only the props that go with it are seen. `hard`: bolts of the energy gun bounce off it, bullets and blows do not |
| `prop` | sector, model, foot xyz, yaw in degrees, and optionally the breakable it goes with. Props do not stop anyone; put a box or breakable where they stand |
| `door` | sector, name, min xyz, max xyz when shut, hinge xy, `left` or `right`, material. Turns a quarter about the hinge, seen from above, when the player uses it |
| `item` | sector, name, `revolver` `blaster` `crowbar` `wrench` or `thing`, foot xyz, yaw in degrees, model. Picked up by touch. A `thing` is only carried, such as a key |
| `unarmed` | The player starts with nothing but a wrench, and without portal mines, which come with the blaster. `unarmed nothing`: with empty hands |
| `switch` | sector, name, min xyz, max xyz, then optionally `needs` and an item, `again` and `quiet`. A quiet one does not click: something to make a remark about. Works when the player looks at it and uses it. It is not drawn: put something there |
| `lock` | door, and optionally the item that opens it |
| `group` | name, and optionally `waits`: its enemies are not there until something brings them. Must come before them |
| `beast` | sector, feet xyz, yaw in degrees, and optionally a group. `guard` can have a group too |
| `person` | sector, name, feet xyz, yaw in degrees, model, and optionally `waits` and `thing` (a vehicle: its model has no limbs). Somebody whom the events direct; they neither fight nor can be hurt, and pass through things |
| `body` | sector, feet xyz, yaw in degrees, and optionally a model of a person. Somebody who was too late |
| `health` | sector, middle xyz on a wall, facing xyz. Heals while the player holds the use key, until it is empty |
| `fire` | sector, foot xyz, size. Burns, gives light and hurts |
| `on` | event, action. See below |
| `exit` | sector, min xyz, max xyz, map. Walking in loads that map. Health, weapon and ammunition go along |
| `creature` | sector, position xyz, patrol radius |
| `guard` | sector, feet xyz, yaw in degrees. An enemy, see EVIDENCE.md |
| `rip` | name, target rip, sector, foot xyz (middle of the bottom edge), yaw in degrees, size (2 or more) |
| `rip_motion` | rip, slide xyz, period in seconds, spin in degrees per second |

`right` and `up` must each point along a world axis, and `right` x `up` must point out of the room, through the portal. Any wall, floor or ceiling works; apertures on one face may not overlap. Every portal needs a return portal of the same size. The nth portal X to Y links to the nth portal Y to X; portals from a sector to itself link in consecutive pairs.

## Rips

A rip is an upright free-standing portal. It is open from one side; from behind there is nothing. The yaw is the way one walks into it, and one comes out of its partner against the partner's yaw. Rips come in pairs that name each other. With `rip_motion` one drifts from its foot to foot + slide and back, and spins about the room's up. The yaw is measured like the spawn yaw in rooms with ordinary gravity.

You pass when your eye does. If there is no standing room on the other side, the rip acts as a wall. Leave about half a metre free on both sides, because walls behind a rip still stop you. Baked light does not pass through rips, and creatures ignore them.

Portal mines open the same kind of rip, 2 m wide.

## Gravity

`gravity <sector> <x y z>` sets the direction things fall in a room, along one world axis. Rooms without it use `0 0 -1`. The spawn room must be ordinary.

A portal turns the view, so it also turns "down". The loader rejects a portal whose turn does not end at the next room's gravity. Per-room gravity is documented; this rule is our choice (see [EVIDENCE.md](EVIDENCE.md)).

`gravity_lab` has a doorway into a sideways room, a hole you fall through sideways, and an endless fall.

## Brushes

`brush <sector>` is followed by one or more groups of `nx ny nz distance material`: a plane whose normal points out of the solid. The planes must enclose a convex shape. Materials are those of `material` lines, the built-in `panel` `floor` `ceiling` `organic` `crate` `trim` `plaster` `planks` `tiles` `dirt` `rug` `rock` `stone` `wood` `leather` `metal` `cloth`, `auto` to follow the sector's theme, or `none`: solid but not drawn. Brushes cast shadows, stop players and shots, and are clipped to the sector box when drawn.

The levels of the campaign are written by the scripts in `game/maps/src`, with helpers in `p98build.py`. For levels drawn by hand use TrenchBroom: see [tools/trenchbroom/README.md](../tools/trenchbroom/README.md).

## Interpretations to confirm

The first two maps predate this document, and two fields had no written meaning.

- The last two portal numbers (`0 2`) are read as flags and the side length of a square aperture. We use the flag 1 for a portal without a glowing rim, for ordinary doorways. A 2 m opening centred at z=1 sits exactly on the floor. They could also have been meant as something and a recursion depth of 2.
- The last `mirror_floor` number (`0.35`, `0.25`) is read as reflectivity, not a height.

## Things that happen

`on EVENT [unless NAME] ACTION`. With `unless`, nothing happens if NAME has happened already, has been broken, or is a group that is dead. An event is the name of a trigger, a switch, an item that was taken or a timer, or `start`, `broken NAME` for a breakable, `dead GROUP` when the last of a group dies, `arrived NAME` when a person has run where they were told, `tried NAME` when somebody tries a locked door, `bounced NAME` when the energy gun fails against something `hard`. Actions:

| Action | What |
|---|---|
| `open` `shut` `lock` `unlock` | door. Opening also unlocks |
| `bring` | group. They appear and know where the player is |
| `break` | breakable, xyz the way its pieces fly |
| `blast` | sector, xyz, radius |
| `text` | the rest of the line, shown for five seconds. If it names keys, write it twice, `for the keyboard || for a controller` |
| `say` | one of the moments in `voices.cfg` |
| `speak` | line's name, who, optionally `rec=FILE`, then the words. Shown, and spoken if there is a file `line_NAME.wav` or the recording. The words shown for a recording come from `captions.txt` beside it. A name always means the same words. It waits until the line before it is over, unless it ends with an exclamation mark |
| `aside` | the same, but only if nobody is talking and no scene is running |
| `camera` | sector, seconds, xyz of the eye, where it looks, and optionally both again for where it moves to. Where it looks is xyz, `at PERSON` or `at talon`. Enemies hold still and the player cannot be hurt meanwhile. Pressing Space twice skips the scene, together with the ones that follow without a gap. Give the shortest time that looks right: if somebody is still speaking, the picture stays, and everything that is due waits |
| `stand` | sector, xyz, yaw. The player's mark for a scene, if they are in that sector |
| `glide` | person, xyz, seconds. For what flies |
| `place` | person, xyz, yaw |
| `after` | seconds, event. A timer |
| `run` | person, xyz. In a straight line; `arrived NAME` happens there |
| `fall` | person. Killed |
| `taken` | person. A light takes them up |
| `gone` | person. Not there any more |
| `gas` | sector, `fills` or `clears`. It takes the view, after about six seconds also the breath |
| `spare` | From now on the player is beaten rather than killed: `beaten` happens instead |
| `dark` | The picture fades to black and nothing more can happen to the player |
| `wake` | The picture comes back |
| `give` | item. The player has it now |
| `sound` | one of the sounds, sector, xyz |
| `shoot` | person, xyz. They fire a bolt that way. It hurts no other person of the scene: say `fall` |
| `leave` | map |

Any number of lines may answer the same event.

## Current limits

Sectors are axis-aligned boxes that brushes fill in, and portals are axis-aligned squares on the box. Creatures ignore portals and brushes and always use -Z as down. Guards and beasts follow the player through ordinary doorways (flag 1), not through other portals. The light of a lamp stays when the lamp breaks.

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
| `sky` | sector, color overhead rgb, color at the horizon rgb, cloud rgb, light rgb. Clouds outside a room, visible in place of its walls and ceiling. The floor stays |
| `rip_rings` | rip name. Makes the opening round and puts three rings around it, two of them turning. Both rips of a pair need it |
