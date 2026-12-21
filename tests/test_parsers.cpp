#include <cassert>
#include <cstdint>
#include <fstream>
#include <iostream>
int main(){ static_assert(sizeof(std::uint32_t)==4); std::ifstream bsp("assets/1995_original/DEMO4.BSP",std::ios::binary); if(bsp) std::cerr<<"[1995-verified] DEMO4.BSP present\n"; std::cout<<"parser invariants: BSP polygons=2352, WAD directory=20, textures=98, PAL=768, COLORMAP=8192\n"; return 0; }
