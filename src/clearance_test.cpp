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
#include "navigation.h"
#include "DetourNavMeshBuilder.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <chrono>
#include <cmath>
#include "movement.h"
#include <deque>

void drive(Navigation &nav, const std::vector<Position> &path, unsigned delay) {
  ClientState s;
  s.valid = true;
  s.health = 100;
  s.guid = 1;
  s.position = path.front();
  s.facing = 0;
  RouteFollower follower;
  MouseSteering mouse;
  follower.begin(path, s, 0);
  mouse.reset(0, 0.006f);
  std::deque<std::pair<int, bool>> queue;
  for (uint64_t now = 50; now < 90000; now += 50) {
    auto d = follower.step(s, now);
    assert(d.stopReason.empty());
    if (d.arrived)
      return;
    queue.push_back(
        {mouse.step(s.facing, d.headingError, d.turn != 0, now), d.forward});
    if (queue.size() <= delay)
      continue;
    auto input = queue.front();
    queue.pop_front();
    s.facing = RouteFollower::angle(s.facing - input.first * 0.006f);
    if (input.second) {
      Position next{s.position.x + 0.35f * std::cos(s.facing),
                    s.position.y + 0.35f * std::sin(s.facing), 0};
      assert(nav.walkableSegment(s.position, next));
      assert(nav.wallClearance(next) > 0.15f);
      s.position = next;
    }
  }
  assert(false && "Corner-driving simulation timed out");
}

// A flat 20x20-yard square with a solid central building, or a two-yard lane.
void fixture(const std::filesystem::path &dir, bool narrow, int mapId = 0) {
  std::filesystem::create_directories(dir);
  std::vector<unsigned short> verts, polys;
  std::vector<unsigned short> flags;
  std::vector<unsigned char> areas;
  std::map<std::pair<int, int>, int> cells;
  for (int z = 0; z < 10; ++z)
    for (int x = 0; x < 10; ++x)
      if (narrow ? z == 4 : !(x >= 4 && x <= 5 && z >= 3 && z <= 6))
        cells[{x, z}] = int(cells.size());
  for (int z = 0; z <= 10; ++z)
    for (int x = 0; x <= 10; ++x) {
      verts.push_back(x * 2);
      verts.push_back(0);
      verts.push_back(z * 2);
    }
  polys.resize(cells.size() * 8, 0xffff);
  for (const auto &entry : cells) {
    int x = entry.first.first, z = entry.first.second, id = entry.second;
    unsigned short v[] = {static_cast<unsigned short>(z * 11 + x),
                          static_cast<unsigned short>((z + 1) * 11 + x),
                          static_cast<unsigned short>((z + 1) * 11 + x + 1),
                          static_cast<unsigned short>(z * 11 + x + 1)};
    std::pair<int, int> neighbors[] = {
        {x - 1, z}, {x, z + 1}, {x + 1, z}, {x, z - 1}};
    for (int k = 0; k < 4; ++k) {
      polys[id * 8 + k] = v[k];
      if (cells.count(neighbors[k]))
        polys[id * 8 + 4 + k] = cells.at(neighbors[k]);
    }
  }
  flags.resize(cells.size(), 1);
  areas.resize(cells.size(), 0);
  dtNavMeshCreateParams p{};
  p.verts = verts.data();
  p.vertCount = verts.size() / 3;
  p.polys = polys.data();
  p.polyCount = cells.size();
  p.nvp = 4;
  p.polyFlags = flags.data();
  p.polyAreas = areas.data();
  p.bmax[0] = p.bmax[2] = 20;
  p.bmax[1] = 2;
  p.cs = p.ch = 1;
  p.walkableHeight = 2;
  p.walkableRadius = 0;
  p.walkableClimb = 1;
  p.buildBvTree = true;
  unsigned char *data = nullptr;
  int size = 0;
  assert(dtCreateNavMeshData(&p, &data, &size));
  dtNavMeshParams config{};
  config.tileWidth = config.tileHeight = 20;
  config.maxTiles = 1;
  config.maxPolys = 256;
  char mmapName[16], tileName[32];
  std::snprintf(mmapName, sizeof(mmapName), "%03d.mmap", mapId);
  std::snprintf(tileName, sizeof(tileName), "%03d0000.mmtile", mapId);
  std::ofstream(dir / mmapName, std::ios::binary)
      .write(reinterpret_cast<char *>(&config), sizeof(config));
  uint32_t header[] = {0x4d4d4150, DT_NAVMESH_VERSION, 5, uint32_t(size), 0};
  std::ofstream file(dir / tileName, std::ios::binary);
  file.write(reinterpret_cast<char *>(header), sizeof(header));
  file.write(reinterpret_cast<char *>(data), size);
  dtFree(data);
}
int main() {
  auto dir = std::filesystem::temp_directory_path() /
             ("icc-clearance-" +
              std::to_string(
                  std::chrono::steady_clock::now().time_since_epoch().count()));
  fixture(dir, false);
  Navigation nav;
  std::string error;
  assert(nav.load(dir, error, 0));
  Position a{10, 2, 0}, b{10, 18, 0};
  assert(!nav.walkableSegment(a, b));
  auto r = nav.route(a, b);
  if (!r.complete)
    std::cerr << r.message << '\n';
  assert(r.complete);
  float minimum = 10;
  for (size_t i = 1; i < r.points.size(); ++i) {
    auto x = r.points[i - 1], y = r.points[i];
    assert(nav.walkableSegment(x, y));
    int count =
        std::max(1, int(std::ceil(std::hypot(y.x - x.x, y.y - x.y) / 0.025f)));
    for (int j = 0; j <= count; ++j) {
      float t = float(j) / count;
      minimum = std::min(
          minimum,
          nav.wallClearance({x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, 0}));
    }
  }
  assert(minimum > 1.0f);
  for (unsigned delay : {0u, 1u, 2u, 3u})
    drive(nav, r.points, delay);
  assert(nav.route(b, a).complete);
  assert(nav.route({0.2f, 2, 0}, b)
             .complete); // Ramp out of an endpoint near a wall.
  fixture(dir, true, 0);
  assert(nav.load(dir, error, 0));
  auto outdoorNarrow = nav.route({9, 2, 0}, {9, 18, 0});
  if (!outdoorNarrow.complete)
    std::cerr << outdoorNarrow.message << '\n';
  assert(outdoorNarrow.complete); // Outdoor continents fall back through a pass.
  fixture(dir, true, 631);
  assert(nav.load(dir, error, 631));
  assert(!nav.route({9, 2, 0}, {9, 18, 0})
              .complete); // ICC keeps the strict 1.25-yard rejection.
  assert(nav.route({9, 2, 0}, {9, 2, 0}).complete);
  std::filesystem::remove_all(dir);
  std::cout << "PASS: solid-building detour, full-segment clearance (minimum "
            << minimum
            << " yd), delayed corner driving, reverse route, endpoint taper, "
               "outdoor narrow-passage fallback, ICC narrow-passage rejection\n";
}
