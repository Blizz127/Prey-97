# PreyTech 1998 engine specification

The clean-room runtime has two explicit paths. `render_soft95` is the [1995-verified] compatibility loader. `render_gpu98` is the [reconstructed] SDL3 SDL_GPU path for Vulkan and Metal, with D3D12 pending DXIL shaders.

These rules are our working approximation; [EVIDENCE.md](EVIDENCE.md) lists where they differ from the sources. Textures are low resolution with bilinear sampling. Lighting is 2x overbright coloured light maps with linear fog, baked on the CPU when a map loads. Portals use a stencil-clipped recursive pass with depth at least 2 and oblique near-plane clipping. Mirror floors reuse the mirrored portal pass. Creatures use Gouraud-shaded animation. With `--graphics=1997`, that is all, in RGB565 with 4x4 Bayer dithering. `--graphics=1999` (the default; F3 switches) adds detail textures, embossing from the texture itself, shine on metal, 4x multisampling, projected shadows of figures, moving lights and lamp glows, in full colour. There is no PBR, no normal or roughness maps, and no modern HDR filmic tonemapping in either.

Input is WASD, mouse look, and AABB sliding collision. Portal crossings are seamless. `--scene=e3_97` selects the E3 1997 Green Room test scene.
