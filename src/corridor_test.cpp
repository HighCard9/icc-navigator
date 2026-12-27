#include "corridor.h"
#include <cassert>
#include <iostream>

int main() {
  spatial::Corridor c;
  const Position p{0,0,10}, goal{48,0,10};
  auto flat = [](float,float) { return 0.f; };
  auto sky = [](Position,Position) { return true; };
  auto result = c.step(p,goal,0,flat,sky);
  assert(result.valid && result.aim.x == 48 && result.sweeps == 1);
  result = c.step({2,0,10},goal,75,flat,sky);
  assert(result.valid && result.cached);
  result = c.step({28,0,10},goal,900,flat,sky);
  assert(result.valid && result.cached);
  auto wall = [](Position a,Position b) {
    for (int i = 0; i <= 100; ++i) {
      float t = i*.01f;
      float x = a.x + t*(b.x-a.x), y = a.y + t*(b.y-a.y);
      if (x >= 17 && x <= 25 && std::abs(y) < 4.f) return false;
    }
    return true;
  };
  result = c.step(p,goal,125,flat,wall);
  assert(result.valid && !result.cached && std::abs(result.aim.y) > 0);
  assert(wall(p,result.aim) && result.sweeps <= 48);
  assert(result.aim.z <= 12.f);
  c.reset();
  auto ridge = [](float x,float) { return x > 16 && x < 26 ? 15.f : 0.f; };
  result = c.step(p,goal,200,ridge,sky);
  assert(result.valid && result.aim.z >= 15 && result.expanded > 0);
  result = c.step({20,0,10},goal,300,ridge,sky);
  assert(result.valid && result.aim.x == 20 && result.aim.z > 15);
  auto blocked = [](Position,Position) { return false; };
  assert(!c.step({20,0,10},goal,400,ridge,blocked).valid);
  assert(!c.step(p,goal,500,flat,blocked).valid);
  auto missing = [](float,float) { return -1e9f; };
  result = c.step(p,{100,0,-20},600,missing,sky);
  assert(result.valid && result.unknownFloor && result.aim.x == 48);
  result = c.step(p,{0,0,-1},700,flat,sky);
  assert(result.valid && result.aim.z == 0 && !result.cached);
  assert(!c.step(p,{NAN,0,0},750,flat,sky).valid);
  std::cout << "PASS: flight horizon, cache invalidation, lateral bypass, ridge, vertical exit, unknown and blocked routes\n";
}
