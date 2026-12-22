# Prey 1997-98 Restoration

Native reimplementation. The protected prototype is never copied into Git. How the 1995 rules were found, and where that stops being strictly clean-room, is in [docs/PROTOTYPE95.md](docs/PROTOTYPE95.md).

- **The game** is the November 1995 prototype upgraded with the features of the 1997-98 version. With the original 1995 files (`--assets95=DIR` or `PREY_ASSET_ROOT`) it plays Chapter 1 of the campaign: Talon's house, the gas station, the missile base and the canyon, then the shuttle that begins Chapter 2. `--scene=demo4_97` is the real 1995 level as a demonstration, with portals, mines, guards, the revolver and sound added, lit and textured in the manner of the 1998 screenshots. `docs/ENGINE.md` says how to run another game on the engine.
- `prey_gpu98` is the 1998-style runtime: brush levels with ramps and stairs, seamless recursive portals on walls, floors and ceilings, per-room gravity, mirror floors, light maps with bounced light, fog and, with the graphics of 1997, 16-bit dithered output. Textures and the creature are original procedural stand-ins, not recovered assets.
- `prey_soft95` draws the 1995 prototype map on the CPU: `prey_soft95 --asset-root=/path/to/assets/1995_original --output=frame.ppm`.
- `prey_gpu98 --prototype95-root=/path/to/assets/1995_original` walks through the same map on the GPU, with its original textures, light and movement (G turns gravity on, V goes through walls). Add `--demo95=/path/to/MARK2.DMO` to watch a flight recorded in 1995. At 320x200 about 9 in 10 pixels match the original program exactly; `tools/compare_prey95.py` repeats that check in DOSBox.

## Build and run

Needs CMake 3.24, Ninja, a C++20 compiler and SDL3 3.2 or newer. Add `-DPREY_FETCH_DEPS=ON` to download and build SDL3 instead.

    cmake --preset linux-clang
    cmake --build --preset linux-clang
    ./build/linux-clang/prey_gpu98 --assets95=DIR       # the game, in the 1995 level
    ./build/linux-clang/prey_gpu98 --scene=e3_97        # E3 Green Room
    ./build/linux-clang/prey_gpu98 --scene=portal_lab   # recursion and turning portals
    ./build/linux-clang/prey_gpu98 --scene=gravity_lab  # rooms with different gravity
    ./build/linux-clang/prey_gpu98 --scene=service_deck # built from a TrenchBroom map
    ./build/linux-clang/prey_gpu98 --scene=rip_lab      # drifting and spinning portals
    ./build/linux-clang/prey_gpu98 --scene=combat_lab   # three guards who shoot back
    ./build/linux-clang/prey_gpu98 --help

WASD runs, Shift sprints (you cannot fire), Alt walks, the mouse looks, Space jumps, left mouse fires (and restarts after a death), right mouse throws a portal mine, then a second, then switches them on, 1, 2, 3 or the wheel change weapons, middle mouse or F fires the energy gun's nuke, E uses doors, switches and health stations, F5 saves and F9 loads, F1 toggles dithering, F3 changes between the graphics of 1997 and 1999, Q (held) aims along the gun, V hits out with the wrench without putting the gun away, Space twice skips a scene, Esc opens the menu: save, load, look speeds, quit. `--bob=0` stops the bobbing, `--voice-speed=0.9` makes the voices slower.

A controller works as well, before or while the game runs (Xbox, PlayStation, Switch and most others), laid out like the console shooters that everybody knows:

| Control | Does |
|---|---|
| Left stick; pressed | walks; sprints until the stick is let go |
| Right stick; pressed | looks; quick blow with the wrench |
| Left / right trigger | aims along the gun / fires (held: the energy gun goes on; dead: restarts) |
| Left / right shoulder | the energy gun's nuke / portal mines |
| Bottom button (A, cross) | jumps; twice: skips a scene; picks in the menu |
| Left button (X, square) | uses doors, switches and, held, health stations |
| Top button (Y, triangle) | next weapon |
| Right button (B, circle) | quick blow with the wrench |
| D-pad left, right, up, down | revolver, energy gun, wrench, save |
| Start | the menu, with look speed, inverted look, help with aiming and vibration |

## Sound

The game has simple built-in sounds. For better ones, make them with your own ElevenLabs account. Python is all it needs:

    python3 tools/generate_sounds.py --list    # see the prompts, make nothing
    python3 tools/generate_sounds.py           # asks for the API key without showing it

The files go to `sounds/`, and the game uses any it finds there. Edit a prompt in `tools/sounds.json` and run it again to remake just that sound. You can also put your own `NAME.wav` there.

Every line of the story and about eighty remarks can be spoken too:

    python3 tools/generate_voices.py           # with ElevenLabs, in voices designed for the game
    python3 tools/standin_voices.py --help     # with a free model on this computer, until then

`sounds/` and `voices/` are ignored by Git on purpose. The ElevenLabs terms allow the sounds inside a game but not as loose files, and this repository is public.

## Test

    ctest --test-dir build/linux-clang --output-on-failure

Configure with `-DPREY_GPU_TESTS=ON` to also render frames and check them; a software Vulkan driver is enough. Set `PREY_GPU_DEBUG=1` for the GPU validation layers and `PREY_ASSET_ROOT` to check the loaders against the original 1995 files.

After editing a shader, run `tools/compile_shaders.py`.

## Platform status

| Platform | State |
|---|---|
| Linux, Vulkan | Tested on a software driver (llvmpipe). Not yet run on a real GPU |
| Windows | Should run through Vulkan, untested. No D3D12: DXIL shaders are not built yet |
| macOS, Metal | Shaders are translated but have never been compiled or run |

What is known about the original, and how closely we follow it: [docs/EVIDENCE.md](docs/EVIDENCE.md). Making levels: [tools/trenchbroom/README.md](tools/trenchbroom/README.md). Map format: [docs/P98MAP.md](docs/P98MAP.md). Research notes stay in the originating archive's `outputs/` directory and are summarized in `docs/`.
