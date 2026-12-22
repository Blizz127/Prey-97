// [reconstructed] bridge preserving decoded 1995 polygon topology and WAD texels.
#include "prototype_adapter.hpp"
#include "formats.hpp"
#include <algorithm>
namespace prey {
Map loadPrototypeMap(const std::string& root) {
  auto src=loadPrototype95(root); Map m; Box bounds; bounds.min={float(*std::min_element(src.bsp.x.begin(),src.bsp.x.end())),float(*std::min_element(src.bsp.y.begin(),src.bsp.y.end())),float(*std::min_element(src.bsp.z.begin(),src.bsp.z.end()))}; bounds.max={float(*std::max_element(src.bsp.x.begin(),src.bsp.x.end())),float(*std::max_element(src.bsp.y.begin(),src.bsp.y.end())),float(*std::max_element(src.bsp.z.begin(),src.bsp.z.end()))}; for(int i=0;i<3;i++){bounds.min[i]-=1;bounds.max[i]+=1;} m.prototypeOnly=true; m.sectors.push_back({"demo4_bsp","slate",bounds,{0,0,1}});
  m.spawnSector=0; m.spawnEye={float(src.bsp.camera.x),float(src.bsp.camera.y),float(src.bsp.camera.z)}; m.spawnYaw=std::atan2(float(src.bsp.normal.y), float(src.bsp.normal.x));
  for(const auto& p:src.bsp.polys){if(p.v.size()<3)continue; V3 tint{1,1,1}; auto ti=src.textures.find(p.tex); if(ti!=src.textures.end()&&!ti->second.px.empty()){float q=ti->second.px.front()/255.0f; tint={q,q,q};} for(size_t i=1;i+1<p.v.size();++i){int ids[3]={p.v[0],p.v[i],p.v[i+1]};for(int id:ids)if(id>=0&&id<int(src.bsp.x.size())){V3 pos{float(src.bsp.x[id]),float(src.bsp.y[id]),float(src.bsp.z[id])};m.prototypeVertices.push_back({pos,{float(pos.x/64),float(pos.y/64),0},tint});}}}
  return m;
}
}
