#pragma once
#include "navigation.h"
#include <algorithm>
#include <cmath>

namespace spatial {
// AzerothCore gameobject anchors, corroborated at the SE factory by the
// live scan. These conservative flight buffers are not model dimensions.
struct Workshop { int entry; Position base; };
inline constexpr Workshop workshops[] = {
  {192028,{5389.64f,2978.28f,409.677f}}, {192029,{5387.97f,2710.79f,409.505f}},
  {192030,{4961.61f,3380.94f,377.364f}}, {192031,{4942.26f,2392.65f,320.607f}},
  {192032,{4357.52f,3309.53f,372.5f}}, {192033,{4360.98f,2355.47f,376.46f}}
};
inline constexpr float workshopRadius=36.f, workshopHeight=46.f;
inline float workshopTop(int map,float x,float y,float pad=0){
  if(map==571) for(auto w:workshops){
    float dx=x-w.base.x,dy=y-w.base.y,r=workshopRadius+pad;
    if(dx*dx+dy*dy<=r*r)return w.base.z+workshopHeight;
  }
  return -1e9f;
}
// Test only the portion below the roof. A player already inside the
// conservative margin must still be able to climb or move outward.
inline float workshopBarrier(int map,Position a,Position b){
  if(map!=571)return -1e9f;
  for(auto w:workshops){
    const float top=w.base.z+workshopHeight;
    if(std::min(a.z,b.z)>=top)continue;
    float x=a.x-w.base.x,y=a.y-w.base.y,dx=b.x-a.x,dy=b.y-a.y;
    float dot=x*dx+y*dy, d2=dx*dx+dy*dy;
    if(x*x+y*y<=workshopRadius*workshopRadius && a.z<top &&
       b.z>=a.z && dot>=0 && (dot>0 || b.z>a.z))continue;
    float lo=0,hi=1;
    if(a.z>=top)lo=(a.z-top)/(a.z-b.z);
    if(b.z>=top)hi=(top-a.z)/(b.z-a.z);
    float t=std::clamp(-dot/std::max(d2,1e-8f),lo,hi);
    if((x+t*dx)*(x+t*dx)+(y+t*dy)*(y+t*dy)<=workshopRadius*workshopRadius)
      return top;
  }
  return -1e9f;
}
}
