# Making levels with TrenchBroom

The game configuration follows TrenchBroom's version 9 format but has not been opened in TrenchBroom yet.

1. In TrenchBroom, open the user data folder (Preferences > Games), create `games/PreyTech98` there and copy `GameConfig.cfg` and `PreyTech98.fgd` into it.
2. Set the game path of "PreyTech 98" to this folder, so that it finds `textures/prey`.
3. Make a new map in Valve or Standard format. 32 units are 1 metre; a player is 58 units tall.

A level needs:

- one or more `prey_sector` boxes: the space the player can be in. The engine draws their six sides itself.
- ordinary brushes inside them for walls, floors, ramps and stairs. Steps up to 14 units and slopes up to 45 degrees can be walked.
- one `info_player_start`, and some `light` entities.
- `prey_portal` slabs in linked pairs, lying on a side of a sector.

Walls between a bright and a dark room should be at least 16 units thick. Light samples are 8 units apart, so thinner walls let a faint line of light through at their foot.

Then convert and play it:

    python3 tools/map2portal/map2portal.py mylevel.map mylevel.p98map
    ./build/linux-clang/prey_gpu98 --map=mylevel.p98map

`game/maps/src/service_deck.map` is an example. Texture alignment set in the editor is ignored for now: textures follow the world grid at scale 1.
