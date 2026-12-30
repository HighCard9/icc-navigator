#include "movement.h"
#include "gather.h"
#include "flight_grid.h"
#include <iostream>
#include <random>
using namespace spatial;
int main(){
  FlightGrid grid;
  auto &chunk=grid.chunks_[flightChunkKey(0,0,0)];
  chunk.built=true;
  for(auto &cell:chunk.cells) cell={FlightFree,20};
  chunk.cells[FlightGrid::localIndex(7,7,7,0,0,0)].state=FlightOccupied;
  std::mt19937 rng(771);
  std::uniform_real_distribution<float> coord(18.f,42.f);
  int hit=0,miss=0,extra=0;
  for(int i=0;i<20000;++i){
    Position a{2,coord(rng),coord(rng)},b{62,coord(rng),coord(rng)};
    double enter=26./60.,exit=30./60.;
    auto slab=[&](double x,double y){
      if(x==y){if(x<28||x>32)exit=-1; return;}
      double u=(28-x)/(y-x),v=(32-x)/(y-x);
      enter=std::max(enter,std::min(u,v));exit=std::min(exit,std::max(u,v));
    };
    slab(a.y,b.y);slab(a.z,b.z);
    bool blocked=enter<=exit, clear=grid.lineClear(a,b);
    hit+=blocked;miss+=blocked&&clear;extra+=!blocked&&!clear;
  }
  std::cout<<"20000 segments, actual intersections "<<hit<<", missed "<<miss<<", false blocks "<<extra<<"\n";
}
