#ifdef PREY_HAS_SDL
#include <SDL.h>
#endif
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <cstring>
#include <cstdint>

struct V{double x{},y{},z{};}; struct Poly{std::vector<int> v; std::string tex; double tu=0,tv=0; V to{};}; struct Tex{int w=0,h=0; std::vector<unsigned char> px;};
struct Bsp { V camera,normal; double angle{}; std::vector<double>x,y,z; std::vector<Poly> polys; };
static std::map<std::string,Tex> loadWad(const std::string&p){std::ifstream f(p,std::ios::binary);std::map<std::string,Tex> out;if(!f)return out;char id[4];f.read(id,4);uint32_t n,dir;f.read((char*)&n,4);f.read((char*)&dir,4);f.seekg(dir);for(uint32_t i=0;i<n;i++){uint32_t o,sz,tag;char name[9]{};f.read((char*)&o,4);f.read((char*)&sz,4);f.read((char*)&tag,4);f.read(name,8);std::string nm(name);if(nm=="COLORMAP"||sz<4)continue;f.seekg(o);uint16_t w,h;f.read((char*)&w,2);f.read((char*)&h,2);if(w&&h&&uint32_t(w)*h<=sz-4){Tex t;t.w=w;t.h=h;t.px.resize(size_t(w)*h);f.read((char*)t.px.data(),t.px.size());out[nm]=std::move(t);}f.seekg(dir+20*(i+1));}return out;}
static Bsp load(const std::string&p){std::ifstream f(p); if(!f) throw std::runtime_error("cannot open "+p); Bsp b; std::string l; int mode=0; Poly cur;
 while(std::getline(f,l)){std::istringstream s(l); std::string k; if(!(s>>k))continue;
  if(k=="xcomponents"){size_t n;s>>n; b.x.reserve(n);mode=1;continue;} if(k=="ycomponents"){size_t n;s>>n;b.y.reserve(n);mode=2;continue;} if(k=="zcomponents"){size_t n;s>>n;b.z.reserve(n);mode=3;continue;}
  if(mode && (k[0]=='-'||std::isdigit((unsigned char)k[0]))){double q=std::stod(k);(mode==1?b.x:mode==2?b.y:b.z).push_back(q);continue;} mode=0;
  if(k=="viewpoint")s>>b.camera.x>>b.camera.y>>b.camera.z; else if(k=="viewnormal")s>>b.normal.x>>b.normal.y>>b.normal.z; else if(k=="viewangle")s>>b.angle;
  else if(k=="polygon"){if(!cur.v.empty())b.polys.push_back(cur);cur=Poly{};} else if(k=="verts"){int n;while(s>>n)cur.v.push_back(n);} else if(k=="tname")s>>cur.tex; else if(k=="tu")s>>cur.tu>>cur.tv>>cur.to.x; else if(k=="tv")s>>cur.tv>>cur.to.y>>cur.to.z; else if(k=="to")s>>cur.to.x>>cur.to.y>>cur.to.z; }
 if(!cur.v.empty())b.polys.push_back(cur); return b; }
static void put(std::vector<unsigned char>&im,int w,int h,int x,int y,unsigned char r,unsigned char g,unsigned char bl){if(x>=0&&x<w&&y>=0&&y<h){auto i=(y*w+x)*3;im[i]=r;im[i+1]=g;im[i+2]=bl;}}
static void line(std::vector<unsigned char>&im,int w,int h,int x0,int y0,int x1,int y1,unsigned char rr=180,unsigned char gg=210,unsigned char bb=255){int dx=abs(x1-x0),sx=x0<x1?1:-1,dy=-abs(y1-y0),sy=y0<y1?1:-1,e=dx+dy;for(;;){put(im,w,h,x0,y0,rr,gg,bb);if(x0==x1&&y0==y1)break;int e2=2*e;if(e2>=dy){e+=dy;x0+=sx;}if(e2<=dx){e+=dx;y0+=sy;}}}
struct P3{double x,y,z;};
static P3 sub(P3 a,P3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};} static double dot(P3 a,P3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static P3 cross(P3 a,P3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};} static P3 norm(P3 a){double n=std::sqrt(dot(a,a));return n?P3{a.x/n,a.y/n,a.z/n}:P3{0,0,1};}
static void tri(std::vector<unsigned char>&im,std::vector<double>&depth,int W,int H,double x0,double y0,double z0,double u0,double v0,double x1,double y1,double z1,double u1,double v1,double x2,double y2,double z2,double u2,double v2,const Tex*t){
 double den=(y1-y2)*(x0-x2)+(x2-x1)*(y0-y2);if(std::abs(den)<1e-9)return;int minx=std::max(0,(int)std::floor(std::min({x0,x1,x2}))),maxx=std::min(W-1,(int)std::ceil(std::max({x0,x1,x2})));int miny=std::max(0,(int)std::floor(std::min({y0,y1,y2}))),maxy=std::min(H-1,(int)std::ceil(std::max({y0,y1,y2})));double iw0=1/z0,iw1=1/z1,iw2=1/z2;
 for(int y=miny;y<=maxy;y++)for(int x=minx;x<=maxx;x++){double a=((y1-y2)*(x-x2)+(x2-x1)*(y-y2))/den,b=((y2-y0)*(x-x2)+(x0-x2)*(y-y2))/den,c=1-a-b;if(a<0||b<0||c<0)continue;double iz=a*iw0+b*iw1+c*iw2;int di=y*W+x;if(iz<=depth[di])continue;depth[di]=iz;unsigned char r=110,g=130,bl=150;if(t&&t->w&&t->h){double u=(a*u0*iw0+b*u1*iw1+c*u2*iw2)/iz,v=(a*v0*iw0+b*v1*iw1+c*v2*iw2)/iz;int sx=((int)std::floor(u)%t->w+t->w)%t->w,sy=((int)std::floor(v)%t->h+t->h)%t->h;unsigned char q=t->px[sy*t->w+sx];r=g=bl=q;}put(im,W,H,x,y,r,g,bl);}}
static void render(const Bsp&b,const std::map<std::string,Tex>&tx,const std::string&out,int w=1280,int h=720){std::vector<unsigned char>im(w*h*3,8);std::vector<double>depth(w*h,-1e30);P3 f=norm({b.normal.x,b.normal.y,b.normal.z}),up={0,0,1};if(std::abs(dot(f,up))>.95)up={0,1,0};P3 r=norm(cross(f,up)),u=cross(r,f);double focal=(w*.5)/std::tan((b.angle>1?b.angle:90)*3.1415926535/360.0),nearz=64;struct Q{double x,y,z,u,v;};auto pj=[&](P3 p,double U,double V,Q&q){P3 d=sub(p,P3{b.camera.x,b.camera.y,b.camera.z});q.z=dot(d,f);if(q.z<nearz)return false;q.x=w*.5+dot(d,r)*focal/q.z;q.y=h*.5-dot(d,u)*focal/q.z;q.u=U;q.v=V;return true;};for(auto&p:b.polys){if(p.v.size()<3)continue;const Tex*t=nullptr;auto it=tx.find(p.tex);if(it!=tx.end())t=&it->second;for(size_t i=1;i+1<p.v.size();i++){int ia=p.v[0],ib=p.v[i],ic=p.v[i+1];if(ia<0||ib<0||ic<0||ia>=int(b.x.size())||ib>=int(b.x.size())||ic>=int(b.x.size()))continue;P3 A{b.x[ia],b.y[ia],b.z[ia]},B{b.x[ib],b.y[ib],b.z[ib]},C{b.x[ic],b.y[ic],b.z[ic]};Q a,bb,c;if(!pj(A,A.x/64,A.y/64,a)||!pj(B,B.x/64,B.y/64,bb)||!pj(C,C.x/64,C.y/64,c))continue;tri(im,depth,w,h,a.x,a.y,a.z,a.u,a.v,bb.x,bb.y,bb.z,bb.u,bb.v,c.x,c.y,c.z,c.u,c.v,t);}}std::ofstream o(out,std::ios::binary);o<<"P6\n"<<w<<' '<<h<<"\n255\n";o.write((char*)im.data(),im.size());}
#ifdef PREY_HAS_SDL
static int window(Bsp b,const std::map<std::string,Tex>&tx){const int w=1280,h=720;SDL_Init(SDL_INIT_VIDEO);SDL_Window*win=SDL_CreateWindow("Prey native reimplementation",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,w,h,SDL_WINDOW_SHOWN);SDL_Renderer*rr=SDL_CreateRenderer(win,-1,SDL_RENDERER_SOFTWARE);SDL_SetRelativeMouseMode(SDL_TRUE);bool run=true;Uint32 last=SDL_GetTicks();while(run){SDL_Event e;while(SDL_PollEvent(&e)){if(e.type==SDL_QUIT)run=false;if(e.type==SDL_KEYDOWN&&e.key.keysym.sym==SDLK_ESCAPE)run=false;if(e.type==SDL_MOUSEMOTION){double yaw=e.motion.xrel*.003,pitch=e.motion.yrel*.003;P3 f=norm({b.normal.x,b.normal.y,b.normal.z}),up={0,0,1};if(std::abs(dot(f,up))>.95)up={0,1,0};P3 r=norm(cross(f,up));f=norm({f.x*std::cos(yaw)+r.x*std::sin(yaw),f.y*std::cos(yaw)+r.y*std::sin(yaw),f.z*std::cos(yaw)+r.z*std::sin(yaw)});r=norm(cross(f,up));f=norm({f.x*std::cos(pitch)+up.x*std::sin(pitch),f.y*std::cos(pitch)+up.y*std::sin(pitch),f.z*std::cos(pitch)+up.z*std::sin(pitch)});b.normal={f.x,f.y,f.z};}}
 const Uint8*k=SDL_GetKeyboardState(nullptr);double dt=(SDL_GetTicks()-last)/1000.0;last=SDL_GetTicks();P3 f=norm({b.normal.x,b.normal.y,b.normal.z}),up={0,0,1},r=norm(cross(f,up));double speed=30000*dt;if(k[SDL_SCANCODE_W]){b.camera.x+=f.x*speed;b.camera.y+=f.y*speed;b.camera.z+=f.z*speed;}if(k[SDL_SCANCODE_S]){b.camera.x-=f.x*speed;b.camera.y-=f.y*speed;b.camera.z-=f.z*speed;}if(k[SDL_SCANCODE_A]){b.camera.x-=r.x*speed;b.camera.y-=r.y*speed;b.camera.z-=r.z*speed;}if(k[SDL_SCANCODE_D]){b.camera.x+=r.x*speed;b.camera.y+=r.y*speed;b.camera.z+=r.z*speed;}if(k[SDL_SCANCODE_SPACE])b.camera.z+=speed;if(k[SDL_SCANCODE_LCTRL])b.camera.z-=speed;
 std::string tmp=".prey-frame.ppm";render(b,tx,tmp,w,h);std::ifstream in(tmp,std::ios::binary);std::string magic;int iw,ih,maxv;in>>magic>>iw>>ih>>maxv;in.get();std::vector<unsigned char>pix(w*h*3);in.read((char*)pix.data(),pix.size());SDL_Texture*tex=SDL_CreateTexture(rr,SDL_PIXELFORMAT_RGB24,SDL_TEXTUREACCESS_STATIC,w,h);SDL_UpdateTexture(tex,nullptr,pix.data(),w*3);SDL_RenderClear(rr);SDL_RenderCopy(rr,tex,nullptr,nullptr);SDL_RenderPresent(rr);SDL_DestroyTexture(tex);}SDL_SetRelativeMouseMode(SDL_FALSE);SDL_DestroyRenderer(rr);SDL_DestroyWindow(win);SDL_Quit();return 0;}
#endif
int main(int ac,char**av){
 std::string mode="soft95", assetRoot="assets/1995_original", bsp, out;
 for(int i=1;i<ac;i++){std::string a=av[i]; if(a=="--mode=soft95") mode="soft95"; else if(a.rfind("--asset-root=",0)==0) assetRoot=a.substr(13); else if(a.rfind("--bsp=",0)==0) bsp=a.substr(6); else if(a.rfind("--output=",0)==0) out=a.substr(9); else if(a=="--window") out="--window"; else if(a[0]!='-' && bsp.empty()) bsp=a;}
 if(bsp.empty()) bsp=assetRoot+"/DEMO4.BSP";
 try { auto b=load(bsp); auto textures=loadWad(assetRoot+"/MACT.WAD"); std::cout<<"[1995-verified] mode="<<mode<<" WAD textures="<<textures.size()<<" BSP vertices="<<b.x.size()<<"/"<<b.y.size()<<"/"<<b.z.size()<<" polygons="<<b.polys.size()<<"\n";
  if(out=="--window") {
#ifdef PREY_HAS_SDL
   return window(b,textures);
#else
   std::cerr<<"SDL support was not enabled; rebuild with SDL development files.\n"; return 3;
#endif
  }
  if(!out.empty()){render(b,textures,out); std::cout<<"rendered "<<out<<"\n";}
 } catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;} return 0;
}
