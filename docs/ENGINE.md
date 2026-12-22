# The engine, apart from Prey

The aim is an engine that other games can use too. This is where that stands.

## Running another game

    prey_gpu98 --game=path/to/mygame

A game is a folder:

| File | What |
|---|---|
| `game.cfg` | `title` (window title), `start` (first map), and optionally `on_1995_map` (a level that needs the original 1995 Prey files) and `without_1995` (the one to use in its place) |
| `maps/*.p98map` | Levels, see [P98MAP.md](P98MAP.md). TrenchBroom can write them |
| `textures/` | Optional. Pictures that `material` and `reskin` lines in maps refer to |
| `models/*.p98model` | Guard, player, hand and energy gun, see [MODELS.md](MODELS.md) |
| `voices.cfg` | Optional. Which recorded line is spoken when, in one or more casts (`--voice-set`), and which recordings replace built-in sounds. `tools/generate_voices.py` makes lines in newly designed voices. Until then `tools/standin_voices.py` can speak all of them with a free model on this computer. Files are looked for in `$PREY_AUDIO98`, `$PREY_VOICES`, then `voices/` in the game's folder |
| `sounds/*.wav` | Optional. Missing ones use the built-in sounds |

## What is general already

Rooms and brushes, portals and moving portals, per-room gravity, mirrors, ray-traced coloured light maps with bounces and sky light, glowing strips, clouds, materials from pictures, furniture from model files, doors, level changes, saved games, items, switches, scripted events, text on screen, health stations, fires, breakable things with flying pieces, explosions, stains, collision, sound that travels through portals, and 3D rendering with Vulkan. None of these know about Prey.

## What is still Prey, inside the engine

| Part | Where | What is needed |
|---|---|---|
| Weapon, guards, damage, mines | `engine/core/combat.cpp`, `world.cpp` | A game library of its own, called by the engine once per step |
| Revolver, creature | `engine/render_gpu98/scene.cpp` | Turning them into model files |
| Room themes | `engine/render_gpu98/scene.cpp` | Nothing needs them any more: a level can give its own materials |
| Meters on screen | `engine/render_gpu98/shaders/post.frag` | Drawing given by the game |
| Player's size and speed | `engine/core/world.hpp` | Settings in `game.cfg` |

So a new game can have its own levels, surfaces, furniture, light and sounds today, but still plays with Prey's guns and guards. Next: the game library.

The 1995 renderer (`engine/render_soft95`) stays separate. It exists to reproduce one program exactly.

## Is a level fair?

`prey_playthrough 40 average` (also `poor`, `good`) plays the campaign with a stand-in for a person and prints where it dies, how much health each level costs and whether the end can be reached. A new level needs a route in `tests/playthrough.cpp`.
