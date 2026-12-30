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
#undef NDEBUG
#include "movement.h"
#include "smooth_flight.h"
#include "gather.h"
#include "flight_planner.h"
#include "recovery_policy.h"
#include "corpse_run.h"
#include "movement_diag.h"
#include <iostream>
#define CHECK(x) do{ if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<" "<<#x<<std::endl;return 1;} }while(0)
int main(){
  using Pause=recovery_policy::FocusPause;
  Pause pause;
  for(uint64_t t=100;t<10300;t+=50) CHECK(pause.update(t,false)==Pause::Run);
  CHECK(!pause.since && !pause.until);
  CHECK(pause.update(10400,true)==Pause::Hold);
  CHECK(pause.update(60400,true)==Pause::Hold);
  CHECK(pause.update(60500,false)==Pause::Hold);
  CHECK(pause.update(60650,false)==Pause::Resume);
  pause.resumed();
  CHECK(pause.update(60700,false)==Pause::Run);
  std::cout<<"PASS uninterrupted visible window, minimize and restore\n";
  recovery_policy::Checkpoint saved{777,100,33,571,{5,6,7}};
  CHECK(saved.write("test-recovery9.txt"));
  auto saved2=recovery_policy::Checkpoint::read("test-recovery9.txt");
  CHECK(saved2.matches(777,33,571,500)&&saved2.position.z==7);
  CHECK(!saved2.matches(777,33,571,600101)&&!saved2.matches(778,33,571,500));
  CHECK(!saved2.matches(777,34,571,500)&&!saved2.matches(777,33,0,500));
  CorpseRun run;
  CHECK(run.tick(100,false,false,0)==CorpseRun::Wait);
  CHECK(run.tick(950,false,false,0)==CorpseRun::Release);
  CHECK(run.tick(3000,true,true,90)==CorpseRun::Walk);
  run={};run.active=run.released=true;run.started=5000;
  CHECK(run.tick(5100,true,true,80)==CorpseRun::Walk);
  CHECK(run.tick(8000,true,true,12)==CorpseRun::Wait);
  CHECK(run.tick(8600,true,true,12)==CorpseRun::Retrieve);
  CHECK(run.tick(9000,false,true,0)==CorpseRun::Wait);
  CHECK(run.tick(9800,false,true,0)==CorpseRun::Resume);
  RouteResult leg;leg.partial=true;leg.points={{0,0,0},{50,0,0}};
  CHECK(recovery_policy::advances(leg,{0,0,0},{120,0,0}));
  CHECK(!recovery_policy::advances(leg,{0,0,0},{-120,0,0}));
  std::cout<<"PASS death checkpoint checks, release, restarted ghost, partial walk and retrieval\n";
  MovementDiag diag;diag.reset("test",100);
  MovementTickSample sample{};sample.t=250;sample.state="CorpseWalk";diag.tick(sample);
  diag.route(251,"corpse",leg);diag.event(300,"stop","test stop");
  std::ofstream output("test-movement9.json");diag.writeRun(output,"test","keys9");output.close();
  CHECK(diag.hasMovement()&&output);diag.reset("test2",350);CHECK(!diag.hasMovement());
  GatherController rejoin;GatherObservation air{};
  air.player.valid=air.player.gatherValid=air.player.flying=air.flying=true;
  air.player.health=100;air.player.guid=7;air.player.position={0,40,0};
  rejoin.loop_.setPoints({{0,0,0},{200,0,0},{200,200,0}});
  rejoin.flyingRoute_=true;rejoin.enter(GatherPhase::Rejoin,100,"test");
  rejoin.hasRejoinGoal_=true;rejoin.rejoinS_=35;rejoin.rejoinGoal_={35,0,0};
  rejoin.step(air,100,{},{});
  rejoin.resumeInput(60000);
  CHECK(!rejoin.step(air,60500,{},{}).rejoinChanged);
  CHECK(rejoin.step(air,65600,{},{}).rejoinChanged&&rejoin.rejoinS_>35);
  air.player.position=rejoin.rejoinGoal_;
  CHECK(rejoin.step(air,66000,{},{}).phase==GatherPhase::Patrol);
  std::cout<<"PASS paused rejoin timer, alternate forward waypoint and patrol resume\n";
  using namespace spatial;
  FlightGrid grid;
  auto &chunk=grid.chunks_[flightChunkKey(0,0,0)];
  chunk.built=true;
  for(auto &cell:chunk.cells) cell={FlightFree,20};
  auto solid=[&](int x,int y,int z,bool blocked){
    chunk.cells[FlightGrid::localIndex(x,y,z,0,0,0)].state=blocked?FlightOccupied:FlightFree;
  };
  solid(1,0,0,true);
  CHECK(!grid.lineClear({2,2,2},{6,6,2}));
  CHECK(!grid.lineClear({6,6,2},{2,2,2}));
  CHECK(!grid.lineClear({2,2,2},{6,6,6}));
  CHECK(!grid.lineClear({2,2,2},{6,5.98f,2}));
  CHECK(!grid.lineClear({5,2,2},{5.01f,2,2}));
  CHECK(!grid.lineClear({2,2,2},{-1,2,2}));
  solid(1,0,0,false);
  CHECK(grid.lineClear({2,2,2},{6,6,6}));
  CHECK(grid.lineClear({12,12,12},{4,4,4}));
  std::cout<<"PASS grid edges, grazes, reverse traversal, unknown space\n";
  FlightPlan bypass{};
  const Position a{0,0,0},b{64,0,0};
  auto wall=[](Position u,Position v){
    if(u.x>32 || v.x<32) return true;
    const float t=(32-u.x)/(v.x-u.x);
    return std::abs(u.y+t*(v.y-u.y))>70 || u.z+t*(v.z-u.z)>40;
  };
  CHECK(flightBypass(a,b,bypass,wall)&&bypass.detour&&bypass.points[1].z==48);
  CHECK(flightBypass(a,b,bypass,[&](Position u,Position v){
     return u.z<10 && v.z<10 && wall(u,v);
  })&&std::abs(bypass.points[1].y)==80);
  CHECK(!flightBypass(a,b,bypass,[](Position,Position){return false;}));
  CHECK(!flightChordFits(bypass,a,b));
  CHECK(flightChordFits(bypass,a,bypass.points[1]));
  FlightPlan partial{};partial.valid=partial.partial=true;partial.goal=b;partial.points={a,{32,0,0}};
  CHECK(flightReject(partial,{28,0,0},b,false));
  CHECK(!flightReject(partial,a,b,false));
  std::cout<<"PASS tall wall, ceiling, sealed passage, pursuit and partial path gates\n";
  FlightPlanner planner;planner.bind(nullptr,&grid);
  auto open=planner.plan({6,6,6},{54,54,46},false,false);
  CHECK(open.valid&&!open.partial);
  for(int y=0;y<11;++y)for(int z=0;z<16;++z)solid(7,y,z,true);
  auto around=planner.plan({6,18,6},{54,18,6},false,false);
  CHECK(around.valid&&!around.partial&&around.points.size()>2);
  for(size_t i=1;i<around.points.size();++i)CHECK(grid.lineClear(around.points[i-1],around.points[i]));
  std::cout<<"PASS planner climb and wall detour, expanded "<<open.expanded<<" and "<<around.expanded<<" cells\n";

  ClientState s{};s.flying=true;
  FlightCommand cmd{};cmd.forward=true;cmd.state=FlightSubState::Cruise;
  cmd.aim={40,0,0};cmd.headingError=.8f;
  SmoothFlight f; f.reset(.006f);
  CHECK(!f.step(s,cmd,100,true).forward);
  cmd.wideTurn=true;
  CHECK(f.step(s,cmd,160,true).forward);
  f.reset(.006f);
  int retries=0;
  for(int t=100;t<10000;t+=60){
    f.step(s,cmd,t,true);
    if(f.failed()){
      if(!f.recover(t)){CHECK(retries==2);retries++;break;}
      ++retries;
      auto hold=f.step(s,cmd,t+100,true);CHECK(!hold.forward&&!hold.dx&&!hold.dy);
    }
  }
  CHECK(retries==3);
  f.reset(.006f);
  f.step(s,cmd,100,false);f.step(s,cmd,1400,false);
  CHECK(f.failed()&&f.recover(1400));
  float maxDelta=0;
  for(int t=2000;t<5000;t+=60){
    cmd.headingError=2.6f-s.facing;
    auto out=f.step(s,cmd,t,true);
    s.facing-=out.dx*.006f;
    maxDelta=std::max(maxDelta,std::abs(out.dx*.006f));
    CHECK(!f.failed()&&s.facing<2.62f);
  }
  CHECK(std::abs(s.facing-2.6f)<.02f && maxDelta>.15f);
  std::cout<<"PASS cruise turning, delayed recovery, bounded failure and queue recovery\n";
  std::vector<Position> route{{0,0,0},{24,0,0},{24,24,0}};
  spatial::roundFlightCorners(route,[](Position a,Position b){return !(a.x<24 && b.y>0);});
  CHECK(route.size()==3);
  spatial::roundFlightCorners(route,[](Position,Position){return true;});
  CHECK(route.size()==5&&route[2].x<24&&route[2].y>0&&route.back().y==24);
  CHECK(spatial::flightEstimate({0,0,0},{0,0,10})>spatial::flightEstimate({0,0,0},{10,0,0}));
  std::cout<<"PASS clear and obstructed corners, vertical cost\n";
  GatherController g;GatherObservation o{};
  o.player.valid=o.player.gatherValid=o.harvestStopped=true;
  o.player.health=100;o.player.guid=o.scan.playerGuid=1;
  g.loop_.setPoints({{0,0,0},{50,0,0},{50,50,0}});
  g.flyingRoute_=true;g.mountEnabled_=true;
  g.phase_=GatherPhase::Harvest;g.targetGuid_=123;
  g.target_.position=g.approach_={2,0,0};
  g.sawCast_=true;g.harvestAttempted_=true;g.interactAt_=100;
  CHECK(g.interruptNode(200)&&!g.sawCast()&&!g.harvestAttempted());
  CHECK(g.step(o,15000,{},{}).phase==GatherPhase::Combat);
  NearbyObject herb{};herb.guid=123;herb.type=5;herb.entry=190169;herb.positioned=true;
  herb.goType=3;herb.goState=1;herb.position={2,0,0};
  o.scan.valid=true;o.scan.timeMs=15400;o.scan.objects.push_back(herb);
  auto resumed=g.step(o,15400,{},{});
  CHECK(resumed.phase==GatherPhase::Harvest&&resumed.interact&&!resumed.mount&&g.targetGuid()==123);
  CHECK(g.interruptNode(16000));
  o.scan.objects.clear();o.scan.timeMs=18000;
  CHECK(g.step(o,18000,{},{}).phase==GatherPhase::Combat);
  o.scan.timeMs=20400;auto gone=g.step(o,20400,{},{});
  CHECK(!gone.interact&&g.targetGuid()==0&&g.completedHarvests()==0);
  std::cout<<"PASS interrupted harvest resumes on fresh scan and releases missing node\n";
}


