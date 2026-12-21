#include <SDL.h>
#include <cmath>
#include <vector>
struct Portal{SDL_FRect r;int target;}; struct Creature{float x,y,t;};
int main(){SDL_Init(SDL_INIT_VIDEO);SDL_Window*w=SDL_CreateWindow("Prey 1997-98 reconstruction",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,1280,720,0);SDL_Renderer*r=SDL_CreateRenderer(w,-1,SDL_RENDERER_ACCELERATED);std::vector<Portal>p={{{80,100,360,420},1},{{840,100,360,420},0}};Creature c{0,0,0};bool run=true;Uint32 last=SDL_GetTicks();while(run){SDL_Event e;while(SDL_PollEvent(&e))if(e.type==SDL_QUIT||e.type==SDL_KEYDOWN&&e.key.keysym.sym==SDLK_ESCAPE)run=false;float dt=(SDL_GetTicks()-last)/1000.f;last=SDL_GetTicks();c.t+=dt;c.x=640+std::sin(c.t*2)*180;c.y=330+std::sin(c.t*4)*35;SDL_SetRenderDrawColor(r,5,7,15,255);SDL_RenderClear(r);
 // colored portal rooms and portal graph links
 SDL_SetRenderDrawColor(r,24,45,85,255);SDL_RenderFillRectF(r,&p[0].r);SDL_SetRenderDrawColor(r,75,35,90,255);SDL_RenderFillRectF(r,&p[1].r);SDL_SetRenderDrawColor(r,80,150,220,255);SDL_RenderDrawLineF(r,440,310,840,310);SDL_RenderDrawLineF(r,440,330,840,330);
 // emissive colored light pools
 for(int i=0;i<8;i++){float q=(float)i/8;SDL_SetRenderDrawColor(r,20,(Uint8)(80+q*100),180,255);SDL_FRect a{150+q*180,260-q*30,120,180+q*60};SDL_RenderFillRectF(r,&a);}for(int i=0;i<8;i++){float q=(float)i/8;SDL_SetRenderDrawColor(r,(Uint8)(80+q*150),25,100,255);SDL_FRect a{880+q*30,260-q*30,140,180+q*60};SDL_RenderFillRectF(r,&a);}
 // reflective floor
 SDL_SetRenderDrawColor(r,45,55,70,255);SDL_FRect floor{0,520,1280,200};SDL_RenderFillRectF(r,&floor);for(int i=0;i<16;i++){float x=i*90.f;SDL_SetRenderDrawColor(r,70,100,130,180);SDL_RenderDrawLineF(r,640,520,x,720);}SDL_SetRenderDrawColor(r,120,160,190,180);SDL_RenderDrawLineF(r,0,520,1280,520);
 // animated creature and reflected silhouette
 float bob=std::sin(c.t*5)*8;SDL_SetRenderDrawColor(r,190,210,220,255);SDL_FRect body{c.x-28,c.y-70+bob,56,100};SDL_RenderFillRectF(r,&body);SDL_SetRenderDrawColor(r,230,120,80,255);SDL_FRect head{c.x-20,c.y-105+bob,40,35};SDL_RenderFillRectF(r,&head);SDL_SetRenderDrawColor(r,80,100,120,130);SDL_FRect refl{c.x-28,520+(520-(c.y+30)),56,100};SDL_RenderFillRectF(r,&refl);SDL_RenderPresent(r);}SDL_DestroyRenderer(r);SDL_DestroyWindow(w);SDL_Quit();}
