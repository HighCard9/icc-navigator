#include "corpse_run.h"
#include "flight_planner.h"
#include "ui_layout.h"
#include <cassert>
#include <cstring>
#include <iostream>

int main() {
  CorpseRun r;
  using A = CorpseRun;
  assert(r.tick(1,false,true,0)==A::Idle);
  assert(r.tick(100,false,false,0)==A::Wait);
  assert(r.tick(900,false,false,0)==A::Release);
  assert(r.tick(1200,false,false,0)==A::Wait);
  assert(r.tick(1500,true,true,800)==A::Walk); // ghosts can report 1 HP
  assert(r.tick(80000,true,true,12)==A::Wait);
  assert(r.tick(80500,true,true,12)==A::Retrieve);
  assert(r.tick(80600,true,true,12)==A::Wait);
  assert(r.tick(82500,true,true,12)==A::Retrieve);
  assert(r.tick(82800,false,true,12)==A::Wait);
  assert(r.tick(83500,false,true,12)==A::Resume);
  r = {};
  assert(r.tick(100,false,false,0)==A::Wait);
  assert(r.tick(21000,false,false,0)==A::Timeout);
  r = {};
  assert(r.tick(1,true,true,800)==A::Idle);
  std::vector<uint8_t> bytes(76);
  auto put = [&](int i, auto v){ std::memcpy(&bytes[i], &v, sizeof(v)); };
  std::memcpy(bytes.data(),"MAPS",4);
  put(4,10); put(20,44); put(24,16); put(28,60); put(32,16);
  std::memcpy(&bytes[44],"MHGT",4);
  put(48,1); put(52,-75.f); put(56,-75.f);
  std::memcpy(&bytes[60],"MLIQ",4);
  bytes[64]=3; bytes[65]=1; bytes[70]=bytes[71]=128;
  put(72,-8.f);
  auto tile=spatial::TerrainTile::decode(bytes);
  assert(tile);
  auto lake=tile->at(20,30);
  assert(lake.liquid && lake.z==-75.f && lake.flightSurface()==-8.f);
  bytes[65]=0;
  auto land=spatial::TerrainTile::decode(bytes)->at(20,30);
  assert(!land.liquid && land.flightSurface()==-75.f);
  GathererProfile p;
  p.valid=p.flying=true;
  p.waypoints={{{0,0,20}},{{120,0,20}},{{120,100,20}}};
  auto level=levelFlyingRoute(p,[&](Position q){
    return (q.x>10 && q.x<15 && q.y==0 ? lake : land).flightSurface()+kFlightCruiseClearYards;
  });
  for(int i=0;i<2;++i) assert(level.profile.waypoints[i].position.z>=0.f);
  for(int h:{720,900,1080}) for(int tab=0;tab<4;++tab){
    auto layout=ui::computeLayout(1280,h,tab);
    assert(layout.contentBottom<=layout.viewport.bottom());
    assert(ui::findItem(layout,ui::MOVEMENT)->visible);
    assert(ui::findItem(layout,ui::REVIVE)->visible==(tab==ui::TabGather));
    for(auto &a:layout.items) if(a.visible && a.sidebar) {
      assert(ui::contains(layout.sidebar,a.rect));
      for(auto &b:layout.items) if(&a!=&b && b.visible && b.sidebar)
        assert(!ui::overlaps(a.rect,b.rect));
    }
  }
  std::cout<<"Recovery, terrain tile, route and layout tests passed.\n";
}
