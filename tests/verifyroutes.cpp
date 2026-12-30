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
