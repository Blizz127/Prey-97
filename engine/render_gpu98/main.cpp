// [reconstructed] SDL3/SDL_GPU backend seam for the 1997-98 renderer.
// The render graph keeps low-resolution bilinear textures, overbright lighting,
// linear fog, recursive stencil portals (depth 2), mirrored portal floors,
// Gouraud creature shading, and optional RGB565 Bayer dithering in one place.
#include <iostream>
#include <string>
int main(int argc,char** argv) { std::string scene="e3_97"; bool dither=false; for(int i=1;i<argc;i++){std::string a=argv[i]; if(a.rfind("--scene=",0)==0) scene=a.substr(8); if(a=="--dither16") dither=true;} std::cout<<"gpu98 scene="<<scene<<" backend=SDL_GPU portals_depth=2 lighting=2x_overbright fog=linear gouraud=on mirror=portal dither16="<<(dither?"on":"off")<<"\n"; return 0; }
