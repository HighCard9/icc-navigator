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
#include "flight.h"
#include "world.h"
#include <cassert>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace spatial;
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

static void put(Bytes &b, size_t i, uint32_t n) {
  for (unsigned j = 0; j < 4; ++j)
    b.at(i + j) = uint8_t(n >> (j * 8));
}
static void real(Bytes &b, size_t i, float z) {
  uint32_t bits;
  std::memcpy(&bits, &z, 4);
  put(b, i, bits);
}
static Bytes ridgeTile() {
  const size_t values = 129 * 129 + 128 * 128;
  Bytes b(60 + 4 * values);
  std::memcpy(b.data(), "MAPS", 4);
  put(b, 4, 10);
  put(b, 20, 44);
  put(b, 24, uint32_t(b.size() - 44));
  std::memcpy(b.data() + 44, "MHGT", 4);
  put(b, 48, 0);
  real(b, 52, 0.f);
  real(b, 56, 28.f);
  for (int i = 0; i < 129; ++i)
    for (int j = 0; j < 129; ++j) {
      const float z = (i > 50 && i < 70) ? 28.f : 4.f;
      real(b, 60 + (i * 129 + j) * 4, z);
    }
  for (int i = 0; i < 128; ++i)
    for (int j = 0; j < 128; ++j) {
      const float z = (i > 50 && i < 70) ? 28.f : 4.f;
      real(b, 60 + (129 * 129 + i * 128 + j) * 4, z);
    }
  return b;
}

int main() {
  FlightController takeoff;
  FlightObservation obs;
  obs.valid = true;
  obs.canFly = true;
  obs.flying = false;
  obs.position = {0.f, 0.f, 8.f};
  auto first = takeoff.takeoff(obs, {40.f, 0.f, 30.f}, 10, true);
  assert(first.ascend);
  assert(!first.back);
  auto stalled = takeoff.takeoff(obs, {40.f, 0.f, 30.f}, 1300, true);
  assert(stalled.back);
  assert(stalled.ascend);
  assert(stalled.state == FlightSubState::StuckRecover);

  // A harvest in a basin, with the next waypoint nearly behind us.
  FlightController departure;
  obs.position = {5510.3f, 4877.19f, -198.23f};
  obs.facing = 5.26f;
  const Position route{5481.f, 4948.f, -174.f};
  auto lift = departure.takeoff(obs, route, 2000, true);
  assert(flightVerticalDeparture(lift.state) && lift.ascend && !lift.forward);
  obs.flying = true;
  obs.position.z = -194.69f;
  departure.setTakeoffClearZ(-188.23f);
  lift = departure.takeoff(obs, route, 2300, true);
  assert(lift.ascend && flightVerticalDeparture(lift.state));
  assert(std::abs(lift.headingError) > 2.8f);
  lift = departure.takeoff(obs, route, 3600, true);
  assert(lift.back && lift.state == FlightSubState::StuckRecover);
  obs.position.z = -184.f;
  lift = departure.takeoff(obs, route, 5300, true);
  assert(lift.state == FlightSubState::Cruise && !flightVerticalDeparture(lift.state));

  const Position origin{0, 0, 0};
  auto blended = flightBlendAim(origin, {12, 0, 0}, {8, 10, 0}, .06f);
  assert(std::abs(flightHeadingError(origin, blended, 0.f) - .24f) < .001f);
  assert(flightBlendAim(origin, {12, 0, 0}, {-8, 0, 0}, .06f).x == -8);

  auto dir = fs::temp_directory_path() /
             ("icc-flight-spatial-" +
              std::to_string(std::chrono::steady_clock::now()
                                 .time_since_epoch()
                                 .count()));
  fs::create_directory(dir);
  {
    std::ofstream f(dir / "0003232.map", std::ios::binary);
    auto bytes = ridgeTile();
    f.write(reinterpret_cast<const char *>(bytes.data()),
            std::streamsize(bytes.size()));
  }
  Terrain terrain;
  terrain.configure(dir, 0);
  World world;
  world.bind(&terrain, nullptr);
  const float x = (32.f - (32.f + 40.5f / 128.f)) * 1600.f / 3.f;
  const float y = (32.f - (32.f + 20.5f / 128.f)) * 1600.f / 3.f;
  world.ensure({x, y, 20.f}, 2000);
  Corridor corridor;
  auto floor = [&](float px, float py) {
    return world.flightFloor(px, py, 20.f);
  };
  auto sweep = [&](Position a, Position b) { return world.segmentClear(a, b); };
  Position start{x, y, 46.f};
  Position goal{x - 80.f, y, 46.f};
  auto planned = corridor.step(start, goal, 0, floor, sweep);
  assert(planned.valid);
  const float ridgeX = (32.f - (32.f + 60.5f / 128.f)) * 1600.f / 3.f;
  world.ensure({ridgeX, y, 20.f}, 2000);
  assert(world.columnTop(ridgeX, y, 20.f) > 20.f);
  auto blocked = world.raycast({x, y, 10.f}, {ridgeX, y, 10.f});
  assert(blocked.state == QueryState::Hit);
  assert(planned.aim.z + 0.1f >= 42.f);
  fs::remove_all(dir);
  std::cout << "PASS: takeoff stall escape before flying flag, terrain ridge "
               "floor and corridor plan\n";
}
