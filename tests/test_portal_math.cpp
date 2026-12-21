#include <cassert>
#include <cmath>
struct V{float x,y,z;}; static float d(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;} static V p(V x,V o){return{x.x-o.x,x.y-o.y,x.z-o.z};}
int main(){V a{0,3,1},b{8,8,1},n{0,1,0},m{-1,0,0}; V q{0,4,1}; V out{8,8-(q.y-a.y),1}; assert(std::abs(out.x-8)<.01f); assert(d(p(q,a),n)>0); (void)m; return 0;}
