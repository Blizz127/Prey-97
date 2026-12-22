# Phase 2 Linux bring-up audit

> Superseded. At the time of this audit `render_gpu98` only cleared the screen: portals, mirror, creature, lighting and dithering were listed in its output but not drawn. They are implemented now. See the platform table in the README for what has actually been tested. The shader notes below describe the original plan; the runtime currently ships SPIR-V and MSL only.

[reconstructed] `render_gpu98` selects SDL_GPU shader formats in this order of availability. DXIL is requested for D3D12, SPIR-V for Vulkan, and MSL for Metal. The CMake target enables `PREY_HAS_SDL3` only when `SDL3::SDL3` is available. SDL_shadercross integration remains a Windows/packaging task because this Linux checkout has no shadercross binary or SDL3 SDK.

[reconstructed] Portal projection and mirror work must use D3D12/Vulkan-style `[0,1]` depth. The mirror pass reverses triangle winding before raster submission. These two checks are explicit acceptance items for the Alienware GPU debug run.

Local Linux gates completed

- MinGW C++20 syntax checks for soft95, gpu98, and portal math
- Layout and provenance checks
- `.p98map` loading and converter checks
- Portal math unit test syntax check

The Windows-only gates remain live D3D12 validation, DXIL bytecode inspection, GPU validation error capture, and visual acceptance of recursive portals and the mirror floor.
