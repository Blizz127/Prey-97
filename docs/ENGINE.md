# The engine, apart from Prey

The aim is an engine that other games can use too. This is where that stands.

## Running another game

    prey_gpu98 --game=path/to/mygame

A game is a folder:

| File | What |
|---|---|
| `game.cfg` | `title` (window title), `start` (first map), and optionally `start_without_1995` (first map if the original 1995 Prey files are missing) |
| `maps/*.p98map` | Levels, see [P98MAP.md](P98MAP.md). TrenchBroom can write them |
| `textures/` | Optional. Pictures that `reskin` lines in maps refer to |
| `models/*.p98model` | Guard, player, hand and energy gun, see [MODELS.md](MODELS.md) |
| `voices.cfg` | Optional. Which recorded line is spoken when, in one or more casts (`--voice-set`), and which recordings replace built-in sounds. `tools/generate_voices.py` makes lines in newly designed voices |
| `sounds/*.wav` | Optional. Missing ones use the built-in sounds |

## What is general already

Rooms and brushes, portals and moving portals, per-room gravity, mirrors, ray-traced coloured light maps with bounces and sky light, glowing strips, clouds, collision, sound that travels through portals, and 3D rendering with Vulkan. None of these know about Prey.

## What is still Prey, inside the engine

| Part | Where | What is needed |
|---|---|---|
| Weapon, guards, damage, mines | `engine/core/combat.cpp`, `world.cpp` | A game library of its own, called by the engine once per step |
| Revolver, creature | `engine/render_gpu98/scene.cpp` | Turning them into model files |
| Textures and room themes | `engine/render_gpu98/scene.cpp` | Loading pictures and a list of materials from the game's folder |
| Meters on screen | `engine/render_gpu98/shaders/post.frag` | Drawing given by the game |
| Player's size and speed | `engine/core/world.hpp` | Settings in `game.cfg` |

So a new game can have its own levels, light and sounds today, but still plays with Prey's gun, guards and textures. The order to do these in: textures and materials, models, then the game library.

The 1995 renderer (`engine/render_soft95`) stays separate. It exists to reproduce one program exactly.
