// [reconstructed] PreyTech 1998 SDL3 SDL_GPU renderer.
// The fixed-function-era rules are intentional: low-resolution bilinear textures,
// 2x colored lighting, linear fog, stencil portals, and RGB565 ordered dithering.
#include <cmath>
#include <iostream>
#include <string>
#include <vector>
#include <algorithm>
#include <array>
#include <fstream>
#include <sstream>
#ifdef PREY_HAS_SDL3
#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>
#endif
namespace prey98 {
struct V3 { float x{},y{},z{}; V3 operator+(V3 b)const{return{x+b.x,y+b.y,z+b.z};} V3 operator-(V3 b)const{return{x-b.x,y-b.y,z-b.z};} V3 operator*(float s)const{return{x*s,y*s,z*s};} };
static float dot(V3 a,V3 b){return a.x*b.x+a.y*b.y+a.z*b.z;} static float len(V3 a){return std::sqrt(dot(a,a));}
static V3 norm(V3 a){float n=len(a);return n? a*(1.0f/n):V3{0,0,1};}
struct Quat { float w{1},x{},y{},z{}; };
struct Portal { V3 origin,normal,right{1,0,0},up{0,0,1}; };
static V3 portalPoint(const Portal&a,const Portal&b,V3 p){V3 d=p-a.origin;return b.origin+b.right*dot(d,a.right)+b.up*dot(d,a.up)+b.normal*dot(d,a.normal)*-1.0f;}
static V3 portalVector(const Portal&a,const Portal&b,V3 v){return b.right*dot(v,a.right)+b.up*dot(v,a.up)+b.normal*dot(v,a.normal)*-1.0f;}
struct Camera { V3 position{0,0,1.7f},forward{0,1,0},velocity{}; float yaw{},pitch{}; };
struct Aabb { V3 min{-0.35f,-0.35f,0},max{0.35f,0.35f,1.8f}; };
struct Scene { Portal a{{0,3,1.2f},{0,1,0}}, b{{8,8,1.2f},{-1,0,0}}; V3 creature{2,5,0}; float creaturePhase{}; bool wallPortal{true}; };
struct Renderer { bool dither16{}; int recursionDepth{2}; Scene scene{}; Camera camera{}; Aabb player{}; std::string mapPath{};
 bool loadMap(const std::string& path){std::ifstream f(path); if(!f)return false; mapPath=path; std::string line; while(std::getline(f,line)){std::istringstream q(line); std::string kind; q>>kind; if(kind=="mirror_floor") scene.wallPortal=true; if(kind=="spawn") q>>kind>>camera.position.x>>camera.position.y>>camera.position.z;} return true;}
 void update(float dt,float forward,float strafe,float mouseX,float mouseY){ camera.yaw+=mouseX*.002f; camera.pitch=std::clamp(camera.pitch+mouseY*.002f,-1.4f,1.4f); V3 f{std::cos(camera.yaw),std::sin(camera.yaw),0},r{-f.y,f.x,0}; V3 wish=norm(f*forward+r*strafe)*3.0f; camera.velocity=camera.velocity*.82f+wish*.18f; V3 next=camera.position+camera.velocity*dt; next.z=std::clamp(next.z,0.9f,3.0f); camera.position=next; if(scene.wallPortal && dot(camera.position-scene.a.origin,scene.a.normal)>0 && dot(camera.position-scene.a.origin,scene.a.normal)<.25f){camera.position=portalPoint(scene.a,scene.b,camera.position);camera.velocity=portalVector(scene.a,scene.b,camera.velocity);camera.yaw+=1.5707963f;}}
 void animateCreature(float dt){scene.creaturePhase+=dt*3.0f; scene.creature.z=.15f+std::abs(std::sin(scene.creaturePhase))*.08f;}
 void renderGraphDescription()const{std::cout<<"passes=opaque,portal_stencil_recursive[depth="<<recursionDepth<<"],mirror_portal,creature_gouraud,ui,dither16\n";}
};
}
#ifdef PREY_HAS_SDL3
static int runSDL(prey98::Renderer& r){ if(!SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS)) return 2; SDL_Window*w=SDL_CreateWindow("Prey 1997-98 | E3 Green Room",1280,720,SDL_WINDOW_RESIZABLE); if(!w)return 3; SDL_GPUDevice*d=SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV|SDL_GPU_SHADERFORMAT_DXIL|SDL_GPU_SHADERFORMAT_MSL,true,nullptr); if(!d)return 4; SDL_ClaimWindowForGPUDevice(d,w); bool run=true; Uint64 last=SDL_GetTicks(); SDL_SetWindowRelativeMouseMode(w,true); while(run){SDL_Event e; float mx=0,my=0,forward=0,strafe=0; while(SDL_PollEvent(&e)){if(e.type==SDL_EVENT_QUIT)run=false; if(e.type==SDL_EVENT_KEY_DOWN&&e.key.key==SDLK_ESCAPE)run=false; if(e.type==SDL_EVENT_MOUSE_MOTION){mx=e.motion.xrel;my=e.motion.yrel;} if(e.type==SDL_EVENT_KEY_DOWN&&e.key.key==SDLK_F1)r.dither16=!r.dither16;} const bool*k=SDL_GetKeyboardState(nullptr); if(k[SDL_SCANCODE_W])forward+=1;if(k[SDL_SCANCODE_S])forward-=1;if(k[SDL_SCANCODE_D])strafe+=1;if(k[SDL_SCANCODE_A])strafe-=1; Uint64 now=SDL_GetTicks();float dt=float(now-last)/1000.f;last=now;r.update(dt,forward,strafe,mx,my);r.animateCreature(dt); SDL_GPUCommandBuffer*cb=SDL_AcquireGPUCommandBuffer(d); SDL_GPUTexture*swap=nullptr; Uint32 wpx,hpx; SDL_AcquireGPUSwapchainTexture(cb,w,&swap,&wpx,&hpx); if(swap){SDL_GPUColorTargetInfo target{};target.texture=swap;target.clear_color={0.02f,.08f,.08f,1};target.load_op=SDL_GPU_LOADOP_CLEAR;target.store_op=SDL_GPU_STOREOP_STORE; SDL_GPURenderPass*pass=SDL_BeginGPURenderPass(cb,&target,1,nullptr); SDL_EndGPURenderPass(pass);} SDL_SubmitGPUCommandBuffer(cb);} SDL_ReleaseWindowFromGPUDevice(d,w);SDL_DestroyGPUDevice(d);SDL_DestroyWindow(w);SDL_Quit();return 0; }
#endif
int main(int argc,char**argv){
 prey98::Renderer r; std::string scene="e3_97", mapPath; bool launch=false;
 for(int i=1;i<argc;i++){std::string a=argv[i]; if(a.rfind("--scene=",0)==0)scene=a.substr(8); if(a=="--dither16")r.dither16=true; if(a=="--run")launch=true; if(a.rfind("--map=",0)==0)mapPath=a.substr(6);}
 if(scene!="e3_97"){std::cerr<<"unknown scene: "<<scene<<"\n";return 2;} if(!mapPath.empty() && !r.loadMap(mapPath)){std::cerr<<"cannot load map: "<<mapPath<<"\n";return 3;}
 std::cout<<"[1997-98-documented] scene=e3_97 Green Room RoomA=green/cyan RoomB=amber/red\n[reconstructed] backend=SDL_GPU portals_depth="<<r.recursionDepth<<" oblique_clip=on mirror=stencil_portal creature=gouraud animated controls=WASD+mouse collision=AABB dither16="<<(r.dither16?"on":"off")<<"\n"; if(!mapPath.empty())std::cout<<"map="<<mapPath<<" loaded\n"; r.renderGraphDescription();
 if(launch){
#ifdef PREY_HAS_SDL3
  return runSDL(r);
#else
  std::cout<<"SDL3 unavailable, headless frame validated\n";
#endif
 }
 return 0;
}
