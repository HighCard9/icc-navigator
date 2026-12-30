// SPDX-License-Identifier: CPAL-1.0
// The contents of this file are subject to the Common Public Attribution License Version 1.0
// (the "License"); you may not use this file except in compliance with the License. You may
// obtain a copy of the License at https://github.com/HighCard9/icc-navigator/blob/main/LICENSE.
// The License is based on the Mozilla Public License Version 1.1 but Sections 14 and 15 have
// been added to cover use of software over a computer network and provide for limited
// attribution for the Original Developer. In addition, Exhibit A has been modified to be
// consistent with Exhibit B.
// Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF
// ANY KIND, either express or implied. See the License for the specific language governing
// rights and limitations under the License.
// The Original Code is ICC Navigator and RouteForge, including their original build scripts and
// tests.
// The Initial Developer and Original Developer is HighCard9.
// All portions written by HighCard9 are Copyright (c) 2026 HighCard9. All Rights Reserved.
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
