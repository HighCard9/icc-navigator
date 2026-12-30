#include "flight_planner.h"
#include <iostream>
int main(int argc,char**argv){
 spatial::Terrain t;VmapCollision vm;spatial::World w;std::string why;
 if(!vm.load("data/vmaps",571,why))return 2;
 t.configure("data/maps",571);w.bind(&t,&vm,571);
 for(int k=1;k<argc;k++){
  auto profile=loadGathererProfileFile(argv[k]);PatrolLoop loop;
  if(!profile.valid||!profile.flying||profile.notLoop||!applyGathererProfile(profile,loop)||!loop.closed())return 3;
  auto a=loop.points().back();
  for(auto b:loop.points()){
   w.ensure(a,3000);w.ensure(b,3000);
   if(!spatial::flightWorldClear(w,a,b))return 4;
   float d=spatial::flightPlanHoriz(a,b);if(d<.5f)return 5;
   for(float side:{-2.f,0.f,2.f}){
    auto u=a,v=b;u.x-=side*(b.y-a.y)/d;u.y+=side*(b.x-a.x)/d;v.x+=u.x-a.x;v.y+=u.y-a.y;
    for(float z:{-2.f,0.f,2.f}){
     auto start=u,end=v;start.z+=z;end.z+=z;
     if(w.raycast(start,end).state!=spatial::QueryState::Clear)return 6;
    }
    int n=std::ceil(d);
    for(int i=0;i<=n;i++){
     float s=float(i)/n;
     Position p{u.x+s*(v.x-u.x),u.y+s*(v.y-u.y),u.z+s*(v.z-u.z)};
     auto g=t.sample(p.x,p.y);
     if(!vm.covered(p)||!g.hasFlightSurface()||p.z<g.flightSurface()+2.f){std::cerr<<"Check "<<argv[k]<<" at "<<p.x<<","<<p.y<<"\n";return 7;}
    }
   }
   a=b;
  }
  std::cout<<"PASS "<<argv[k]<<" "<<loop.points().size()<<" legs\n";
 }
}
