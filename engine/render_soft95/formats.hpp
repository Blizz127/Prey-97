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
inline std::map<std::string,Tex> loadWad(const std::string&p){std::ifstream f(p,std::ios::binary);std::map<std::string,Tex> out;if(!f)return out;char id[4];f.read(id,4);uint32_t n,dir;f.read((char*)&n,4);f.read((char*)&dir,4);f.seekg(dir);for(uint32_t i=0;i<n;i++){uint32_t o,sz,tag;char name[9]{};f.read((char*)&o,4);f.read((char*)&sz,4);f.read((char*)&tag,4);f.read(name,8);std::string nm(name);if(nm=="COLORMAP"||nm=="PAL"||nm=="FONT"||sz<4)continue;f.seekg(o);uint16_t w,h;f.read((char*)&w,2);f.read((char*)&h,2);if(w&&h&&uint32_t(w)*h<=sz-4){Tex t;t.w=w;t.h=h;t.px.resize(size_t(w)*h);f.read((char*)t.px.data(),t.px.size());out[nm]=std::move(t);} else if(sz>=19u+64u*64u){Tex t;t.w=64;t.h=64;t.px.resize(64u*64u);f.seekg(o+19);f.read((char*)t.px.data(),t.px.size());out[nm]=std::move(t);} f.seekg(dir+20*(i+1));}return out;}
inline Bsp load(const std::string&p){std::ifstream f(p); if(!f) throw std::runtime_error("cannot open "+p); Bsp b; std::string l; int mode=0; Poly cur; std::vector<V> verts; size_t expected=0;
 while(std::getline(f,l)){std::istringstream s(l); std::string k; if(!(s>>k))continue;
  if(k=="xcomponents"){size_t n;s>>n; b.x.reserve(n);mode=1;continue;} if(k=="ycomponents"){size_t n;s>>n;b.y.reserve(n);mode=2;continue;} if(k=="zcomponents"){size_t n;s>>n;b.z.reserve(n);mode=3;continue;}
  if(k=="numverts"){s>>expected;verts.reserve(expected);mode=4;continue;}
  // Each vertex is a triple of indices into the three component tables.
  if(mode==4 && std::isdigit((unsigned char)k[0])){size_t i=std::stoul(k),j=0,n=0; if(!(s>>j>>n)||i>=b.x.size()||j>=b.y.size()||n>=b.z.size()) throw std::runtime_error("bad vertex in "+p); verts.push_back({b.x[i],b.y[j],b.z[n]});continue;}
  if(mode && mode<4 && (k[0]=='-'||std::isdigit((unsigned char)k[0]))){double q=std::stod(k);(mode==1?b.x:mode==2?b.y:b.z).push_back(q);continue;} mode=0;
  if(k=="viewpoint")s>>b.camera.x>>b.camera.y>>b.camera.z; else if(k=="viewnormal")s>>b.normal.x>>b.normal.y>>b.normal.z; else if(k=="viewangle")s>>b.angle;
  else if(k=="polygon"){if(!cur.v.empty())b.polys.push_back(cur);cur=Poly{};} else if(k=="verts"){int n;while(s>>n)cur.v.push_back(n);} else if(k=="tname")s>>cur.tex; else if(k=="tu")s>>cur.tu>>cur.tv>>cur.to.x; else if(k=="tv")s>>cur.tv>>cur.to.y>>cur.to.z; else if(k=="to")s>>cur.to.x>>cur.to.y>>cur.to.z; }
 if(!cur.v.empty())b.polys.push_back(cur);
 if(verts.empty()||verts.size()!=expected) throw std::runtime_error("vertex list missing or short in "+p);
 // The file is Y-up; everything downstream is Z-up. A rotation, so nothing is mirrored.
 // [assumption] +Y rather than -Y is up.
 auto zUp=[](V v){return V{v.x,-v.z,v.y};};
 b.x.clear();b.y.clear();b.z.clear(); for(V v:verts){v=zUp(v);b.x.push_back(v.x);b.y.push_back(v.y);b.z.push_back(v.z);}
 b.camera=zUp(b.camera); b.normal=zUp(b.normal); for(auto& q:b.polys)q.to=zUp(q.to);
 for(const auto& q:b.polys) for(int id:q.v) if(id<0||id>=int(verts.size())) throw std::runtime_error("polygon vertex out of range in "+p);
 return b; }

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
 // PAL and COLORMAP are named IWAD lumps in MACT.WAD, not loose files.
 std::ifstream wad(root+"/MACT.WAD", std::ios::binary); char magic[4]; uint32_t n{}, dir{}; wad.read(magic,4).read(reinterpret_cast<char*>(&n),4).read(reinterpret_cast<char*>(&dir),4); wad.seekg(dir);
 for(uint32_t i=0;i<n;i++){uint32_t off{},size{},tag{};char name[9]{};wad.read(reinterpret_cast<char*>(&off),4).read(reinterpret_cast<char*>(&size),4).read(reinterpret_cast<char*>(&tag),4).read(name,8);std::string key(name);if(key=="PAL"||key=="COLORMAP"){auto pos=wad.tellg();wad.seekg(off);auto& dst=key=="PAL"?a.palette:a.colormap; std::vector<unsigned char> raw(size); wad.read(reinterpret_cast<char*>(raw.data()),size); if(key=="COLORMAP" && size==8200) dst.assign(raw.begin()+8,raw.end()); else dst=std::move(raw); wad.seekg(pos);}}
 if(a.palette.size()!=768) throw std::runtime_error("[1995-verified] PAL lump is not 768 bytes"); if(a.colormap.size()!=8192) throw std::runtime_error("[1995-verified] COLORMAP lump is not 8192 bytes"); return a;
}
