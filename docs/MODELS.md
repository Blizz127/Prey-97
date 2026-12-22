# .p98model files

[reconstructed] The project's own text format for low-polygon models, not a 1998 one. `#` starts a comment.

| Line | Fields |
|---|---|
| `tiles` | Texture repeats per metre |
| `point` | name, x y z. A named place, such as `muzzle_a` |
| `part` | bone, material, color rgb, then options |
| `both` | The same for a right-hand bone (`..._r`), and mirrored for the left. On other bones: mirrored across the middle |
| `ring` | center xyz, half width, half depth, optional squareness (2: ellipse, 3 and more: rounded box) |

A part is a skin over its rings, in order along z, or along x with the option `x`. Options: `sides N` (default 8), `hard` (flat faces), `x`, `lit` (needs no light), `turn DEGREES` (about z), `wrap N M` (N pictures around, M along).

The people (`player` `mary` `old_man` `mechanic`) are written by `game/models/src/people.py`; change them there. With the graphics of 1999, parts that are not `hard` are drawn with more rings and sides within 7 m.

Materials: `hair`, the painted faces `face_talon` `face_man` `face_mary` `face_old` (for the head, wrapped once around it), `armor` `cloth` `leather` `metal` `skin` `wood` `glow` `grown`. `china` is glazed. A prop can also use the materials of its map by name, which are wrapped once around it. `glow` needs no light. Metal and armour shine.

Bones: `root` for things. For people `pelvis` `chest` `head` `arm` `forearm` `hand` `thigh` `shin` `foot` (all with `_r` and `_l` from `arm` on) and `weapon`. A limb's z runs from its joint to the next one, x points forward. `engine/render_gpu98/model.cpp` moves the bones: walking, aiming, being hit and falling are worked out, not recorded.

A prop is lit as seen from the point `light`, or from just above its top. The engine loads `guard`, `player`, `hand` and `blaster` from the game's `models/`, and those that `prop` lines name. The revolver is still built in code.
