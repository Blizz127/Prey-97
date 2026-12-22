// [1995-verified] DEMO4.BSP text and MACT.WAD loaders for the soft95 path.
#pragma once
#include <cctype>
#include <cstdint>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

struct V{double x{},y{},z{};}; struct Poly{std::vector<int> v; std::string tex; double tu=0,tv=0; V to{};}; struct Tex{int w=0,h=0; std::vector<unsigned char> px;};
struct Bsp { V camera,normal; double angle{}; std::vector<double>x,y,z; std::vector<Poly> polys; };
inline std::map<std::string,Tex> loadWad(const std::string&p){std::ifstream f(p,std::ios::binary);std::map<std::string,Tex> out;if(!f)return out;char id[4];f.read(id,4);uint32_t n,dir;f.read((char*)&n,4);f.read((char*)&dir,4);f.seekg(dir);for(uint32_t i=0;i<n;i++){uint32_t o,sz,tag;char name[9]{};f.read((char*)&o,4);f.read((char*)&sz,4);f.read((char*)&tag,4);f.read(name,8);std::string nm(name);if(nm=="COLORMAP"||sz<4)continue;f.seekg(o);uint16_t w,h;f.read((char*)&w,2);f.read((char*)&h,2);if(w&&h&&uint32_t(w)*h<=sz-4){Tex t;t.w=w;t.h=h;t.px.resize(size_t(w)*h);f.read((char*)t.px.data(),t.px.size());out[nm]=std::move(t);}f.seekg(dir+20*(i+1));}return out;}
inline Bsp load(const std::string&p){std::ifstream f(p); if(!f) throw std::runtime_error("cannot open "+p); Bsp b; std::string l; int mode=0; Poly cur;
 while(std::getline(f,l)){std::istringstream s(l); std::string k; if(!(s>>k))continue;
  if(k=="xcomponents"){size_t n;s>>n; b.x.reserve(n);mode=1;continue;} if(k=="ycomponents"){size_t n;s>>n;b.y.reserve(n);mode=2;continue;} if(k=="zcomponents"){size_t n;s>>n;b.z.reserve(n);mode=3;continue;}
  if(mode && (k[0]=='-'||std::isdigit((unsigned char)k[0]))){double q=std::stod(k);(mode==1?b.x:mode==2?b.y:b.z).push_back(q);continue;} mode=0;
  if(k=="viewpoint")s>>b.camera.x>>b.camera.y>>b.camera.z; else if(k=="viewnormal")s>>b.normal.x>>b.normal.y>>b.normal.z; else if(k=="viewangle")s>>b.angle;
  else if(k=="polygon"){if(!cur.v.empty())b.polys.push_back(cur);cur=Poly{};} else if(k=="verts"){int n;while(s>>n)cur.v.push_back(n);} else if(k=="tname")s>>cur.tex; else if(k=="tu")s>>cur.tu>>cur.tv>>cur.to.x; else if(k=="tv")s>>cur.tv>>cur.to.y>>cur.to.z; else if(k=="to")s>>cur.to.x>>cur.to.y>>cur.to.z; }
 if(!cur.v.empty())b.polys.push_back(cur); return b; }

struct Prototype95Assets { Bsp bsp; std::map<std::string,Tex> textures; std::vector<unsigned char> palette; std::vector<unsigned char> colormap; };
inline std::vector<unsigned char> readBytes(const std::string& path, size_t expected, const char* label) {
 std::ifstream f(path, std::ios::binary); if(!f) throw std::runtime_error(std::string("cannot open ")+label+": "+path);
 std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(f)), {});
 if(bytes.size()!=expected) throw std::runtime_error(std::string(label)+" has unexpected size "+std::to_string(bytes.size())+" (expected "+std::to_string(expected)+")");
 return bytes;
}
inline Prototype95Assets loadPrototype95(const std::string& root) {
 Prototype95Assets a; a.bsp=load(root+"/DEMO4.BSP"); a.textures=loadWad(root+"/MACT.WAD");
 if(a.bsp.polys.size()!=2352) throw std::runtime_error("[1995-verified] DEMO4.BSP polygon count is not 2352");
 if(a.textures.size()!=98) throw std::runtime_error("[1995-verified] MACT.WAD texture count is not 98");
 a.palette=readBytes(root+"/PAL",768,"[1995-verified] PAL"); a.colormap=readBytes(root+"/COLORMAP",8192,"[1995-verified] COLORMAP"); return a;
}
