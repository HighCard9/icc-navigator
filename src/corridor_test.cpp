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
