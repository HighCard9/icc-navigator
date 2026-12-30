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
#include "world.h"
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

using namespace spatial;
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

static void put(Bytes &b, size_t i, uint32_t n, unsigned width = 4) {
  for (unsigned j = 0; j < width; ++j)
    b.at(i + j) = uint8_t(n >> (j * 8));
}
static void real(Bytes &b, size_t i, float z) {
  uint32_t bits;
  std::memcpy(&bits, &z, 4);
  put(b, i, bits);
}
static void tag(Bytes &b, size_t i, const char *s) {
  std::copy_n(s, 4, b.begin() + i);
}
static Bytes makeTile(float z, bool hole = false, bool liquid = false) {
  const size_t values = 129 * 129 + 128 * 128;
  Bytes b(60 + 4 * values + (hole ? 512 : 0) + (liquid ? 16 + 768 : 0));
  tag(b, 0, "MAPS");
  put(b, 4, 10);
  put(b, 8, 12340);
  put(b, 20, 44);
  put(b, 24, 16 + 4 * values);
  tag(b, 44, "MHGT");
  put(b, 48, 0);
  real(b, 52, z);
  real(b, 56, z);
  for (size_t i = 0; i < values; ++i)
    real(b, 60 + i * 4, z);
  size_t next = 60 + 4 * values;
  if (liquid) {
    put(b, 28, uint32_t(next));
    put(b, 32, 16 + 768);
    tag(b, next, "MLIQ");
    b[next + 4] = 2;
    b[next + 8] = 0;
    b[next + 9] = 0;
    b[next + 10] = 129;
    b[next + 11] = 129;
    real(b, next + 12, z + 4.f);
    std::fill(b.begin() + next + 16 + 512, b.begin() + next + 16 + 768, 1);
    next += 16 + 768;
  }
  if (hole) {
    put(b, 36, uint32_t(next));
    put(b, 40, 512);
    for (size_t i = 0; i < 256; ++i)
      put(b, next + i * 2, 0xffff, 2);
  }
  return b;
}
static void writeFile(const fs::path &path, const Bytes &b) {
  std::ofstream f(path, std::ios::binary);
  f.write(reinterpret_cast<const char *>(b.data()), std::streamsize(b.size()));
  assert(f);
}
static Position worldAt(int tileX, int tileY, float row, float col) {
  return {(32.f - (tileX + row / 128.f)) * 1600.f / 3.f,
          (32.f - (tileY + col / 128.f)) * 1600.f / 3.f, 0.f};
}

int main() {
  auto dir = fs::temp_directory_path() /
             ("icc-world-" + std::to_string(
                                 std::chrono::steady_clock::now()
                                     .time_since_epoch()
                                     .count()));
  fs::create_directory(dir);
  writeFile(dir / "0003232.map", makeTile(12.f));
  writeFile(dir / "0003332.map", makeTile(12.f, true));
  writeFile(dir / "0003233.map", makeTile(8.f, false, true));

  Terrain terrain;
  World world;
  world.bind(&terrain, nullptr);
  const Position open = worldAt(32, 32, 10.5f, 20.5f);
  terrain.configure(dir, 0);
  auto missing = world.raycast({open.x, open.y, 40.f}, {open.x, open.y, 0.f});
  assert(missing.state == QueryState::Unknown);

  world.ensure(open, 2000);
  auto ground = world.groundAt(open.x, open.y);
  assert(ground.state == QueryState::Clear);
  assert(std::abs(ground.terrain.z - 12.f) < 0.05f);
  assert(std::abs(world.columnTop(open.x, open.y, 20.f) - 12.f) < 0.05f);
  assert(std::abs(world.flightFloor(open.x, open.y, 20.f) -
                  (12.f + kFlightSafeClearYards)) < 0.05f);
  assert(std::abs(world.cruiseAltitude(open.x, open.y, 20.f) -
                  (12.f + kFlightCruiseClearYards)) < 0.05f);

  auto down = world.raycast({open.x, open.y, 40.f}, {open.x, open.y, 0.f});
  assert(down.state == QueryState::Hit);
  assert(down.source == HitSource::Terrain);
  auto cruise = world.raycast({open.x, open.y, 30.f}, {open.x + 20.f, open.y, 30.f});
  assert(cruise.state == QueryState::Clear);
  auto scrape = world.raycast({open.x, open.y, 10.f}, {open.x + 8.f, open.y, 10.f});
  assert(scrape.state == QueryState::Hit);
  assert(world.landingColumnClear({open.x, open.y, 12.f}));
  assert(!world.isUnderCover({open.x, open.y, 12.f}));
  assert(world.isUnderCover({open.x, open.y, 2.f}));
  assert(world.groundSegmentClear({open.x, open.y, 12.f},
                                  {open.x + 6.f, open.y, 12.f}));

  const Position hole = worldAt(33, 32, 10.5f, 20.5f);
  world.ensure(hole, 2000);
  assert(world.groundAt(hole.x, hole.y).terrain.hole);
  assert(!world.landingColumnClear({hole.x, hole.y, 12.f}));
  assert(!world.groundSegmentClear({hole.x, hole.y, 12.f},
                                   {hole.x + 4.f, hole.y, 12.f}));

  const Position wet = worldAt(32, 33, 10.5f, 20.5f);
  world.ensure(wet, 2000);
  assert(world.groundAt(wet.x, wet.y).terrain.liquid);
  assert(std::abs(world.columnTop(wet.x, wet.y, 20.f) - 12.f) < 0.05f);
  assert(std::abs(world.groundAt(wet.x, wet.y).terrain.flightSurface() - 12.f) <
         0.05f);
  assert(std::abs(world.cruiseAltitude(wet.x, wet.y, 20.f) -
                  (12.f + kFlightCruiseClearYards)) < 0.05f);
  assert(!world.landingColumnClear({wet.x, wet.y, 8.f}));

  fs::remove_all(dir);
  std::cout << "PASS: unified terrain queries, unknown tiles, landing columns, "
               "holes, liquid and ground clearance\n";
}
