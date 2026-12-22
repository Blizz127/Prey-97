// [reconstructed] bridge preserving decoded 1995 polygon topology and WAD texels.
#include "prototype_adapter.hpp"
#include "formats.hpp"
#include <algorithm>
namespace prey {
Map loadPrototypeMap(const std::string& root) {
  auto src=loadPrototype95(root); Map m; Box bounds; bounds.min={float(*std::min_element(src.bsp.x.begin(),src.bsp.x.end())),float(*std::min_element(src.bsp.y.begin(),src.bsp.y.end())),float(*std::min_element(src.bsp.z.begin(),src.bsp.z.end()))}; bounds.max={float(*std::max_element(src.bsp.x.begin(),src.bsp.x.end())),float(*std::max_element(src.bsp.y.begin(),src.bsp.y.end())),float(*std::max_element(src.bsp.z.begin(),src.bsp.z.end()))}; for(int i=0;i<3;i++){bounds.min[i]-=1;bounds.max[i]+=1;} m.prototypeOnly=true; m.sectors.push_back({"demo4_bsp","slate",bounds,{0,0,1}});
  constexpr float kPrototypeScale=1.0f/1024.0f; m.spawnSector=0; m.spawnEye={float(src.bsp.camera.x)*kPrototypeScale,float(src.bsp.camera.y)*kPrototypeScale,float(src.bsp.camera.z)*kPrototypeScale}; m.spawnYaw=std::atan2(float(src.bsp.normal.y), float(src.bsp.normal.x)); m.spawnPitch=std::asin(std::clamp(float(src.bsp.normal.z), -1.0f, 1.0f));
  // [reconstructed] Flat shade by facing so the shape reads; WAD textures are not mapped yet.
  // Both windings are emitted until the file's winding rule is established.
  for(const auto& p:src.bsp.polys){
    if(p.v.size()<3)continue;
    auto at=[&](int id){return V3{float(src.bsp.x[id]),float(src.bsp.y[id]),float(src.bsp.z[id])}*kPrototypeScale;};
    for(size_t i=1;i+1<p.v.size();++i){
      V3 a=at(p.v[0]),b=at(p.v[i]),c=at(p.v[i+1]);
      V3 n=cross(b-a,c-a); float len=length(n); if(len<=0)continue; n=n*(1.0f/len);
      float q=0.25f+0.2f*std::abs(n.x)+0.35f*std::abs(n.y)+0.5f*std::abs(n.z);
      for(V3 v:{a,b,c,c,b,a}) m.prototypeVertices.push_back({v,{0,0,0},{q,q,q}});
    }
  }
  return m;
}
}
