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
#include "map_profiles.h"
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <vector>

void writeTile(const std::filesystem::path &dir, int mapId, int tileX, int tileY,
               float originX, float originY) {
  std::vector<unsigned short> verts, polys, flags;
  std::vector<unsigned char> areas;
  std::map<std::pair<int, int>, int> cells;
  for (int z = 0; z < 10; ++z)
    for (int x = 0; x < 10; ++x)
      cells[{x, z}] = int(cells.size());
  for (int z = 0; z <= 10; ++z)
    for (int x = 0; x <= 10; ++x) {
      verts.push_back(static_cast<unsigned short>(x * 2));
      verts.push_back(0);
      verts.push_back(static_cast<unsigned short>(z * 2));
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
      else if (k == 0 && x == 0)
        polys[id * 8 + 4 + k] = 0x8000 | 0; // Portal x-
      else if (k == 1 && z == 9)
        polys[id * 8 + 4 + k] = 0x8000 | 1; // Portal z+
      else if (k == 2 && x == 9)
        polys[id * 8 + 4 + k] = 0x8000 | 2; // Portal x+
      else if (k == 3 && z == 0)
        polys[id * 8 + 4 + k] = 0x8000 | 3; // Portal z-
    }
  }
  flags.resize(cells.size(), 1);
  areas.resize(cells.size(), 0);
  dtNavMeshCreateParams p{};
  p.verts = verts.data();
  p.vertCount = int(verts.size() / 3);
  p.polys = polys.data();
  p.polyCount = int(cells.size());
  p.nvp = 4;
  p.polyFlags = flags.data();
  p.polyAreas = areas.data();
  p.bmin[0] = originY;
  p.bmin[2] = originX;
  p.bmax[0] = originY + 20;
  p.bmax[1] = 2;
  p.bmax[2] = originX + 20;
  p.cs = p.ch = 1;
  p.walkableHeight = 2;
  p.walkableRadius = 0;
  p.walkableClimb = 1;
  p.buildBvTree = true;
  p.tileX = tileX;
  p.tileY = tileY;
  unsigned char *data = nullptr;
  int size = 0;
  assert(dtCreateNavMeshData(&p, &data, &size));
  char name[32];
  std::snprintf(name, sizeof(name), "%03d%02d%02d.mmtile", mapId, tileY, tileX);
  uint32_t header[] = {0x4d4d4150, DT_NAVMESH_VERSION, 5, uint32_t(size), 0};
  std::ofstream file(dir / name, std::ios::binary);
  file.write(reinterpret_cast<char *>(header), sizeof(header));
  file.write(reinterpret_cast<char *>(data), size);
  dtFree(data);
}

void writeMap(const std::filesystem::path &dir, int mapId) {
  std::filesystem::create_directories(dir);
  dtNavMeshParams config{};
  config.orig[0] = 0;
  config.orig[2] = 0;
  config.tileWidth = config.tileHeight = 20;
  config.maxTiles = 16;
  config.maxPolys = 256;
  char mmap[16];
  std::snprintf(mmap, sizeof(mmap), "%03d.mmap", mapId);
  std::ofstream(dir / mmap, std::ios::binary)
      .write(reinterpret_cast<char *>(&config), sizeof(config));
  // Four tiles in a row along world +X / nav Z, plus one distant unused tile.
  writeTile(dir, mapId, 0, 0, 0, 0);
  writeTile(dir, mapId, 0, 1, 20, 0);
  writeTile(dir, mapId, 0, 2, 40, 0);
  writeTile(dir, mapId, 0, 3, 60, 0);
  writeTile(dir, mapId, 2, 2, 40, 40);
}

int main() {
  auto root = std::filesystem::temp_directory_path() /
              ("icc-outdoor-" +
               std::to_string(std::chrono::steady_clock::now()
                                  .time_since_epoch()
                                  .count()));
  for (int mapId : {0, 1, 530, 571, 631}) {
    auto dir = root / mapFilePrefix(mapId);
    writeMap(dir, mapId);
    Navigation nav;
    std::string error;
    if (!nav.load(dir, error, mapId)) {
      std::cerr << error << "\n";
      return 1;
    }
    assert(nav.indexedTileCount() == 5);
    if (mapId == 1 || mapId == 530 || mapId == 571)
      assert(nav.lazy() && nav.tileCount() == 0);
    Position start{4, 4, 0}, end{70, 10, 0};
    auto route = nav.route(start, end);
    if (!route.complete)
      std::cerr << mapId << " " << route.message << "\n";
    assert(route.complete);
    assert(route.distance > 50);
    assert(nav.tileCount() >= 4);
    Position hit;
    assert(nav.pick(12, 8, 0, hit));
    assert(std::abs(hit.z) < 0.2f);
    if (mapId == 0 || mapId == 1 || mapId == 530 || mapId == 571) {
      Position snapped;
      assert(nav.snapDestination(86.f, 10.f, 0.f, snapped));
      assert(snapped.x <= 80.2f && snapped.x >= 78.f);
      auto farClick = nav.route(start, {86.f, 10.f, 40.f});
      if (!farClick.complete)
        std::cerr << mapId << " far click " << farClick.message << "\n";
      assert(farClick.complete);
    }
    auto reverse = nav.route(end, start);
    assert(reverse.complete);
    std::cout << "PASS: map " << mapId << " lazy/eager load, corridor route and "
              << "click pick\n";
  }
  Navigation nav;
  std::string error;
  assert(!nav.load(root / "001", error, 999));
  std::filesystem::remove_all(root);
  std::cout << "PASS: outdoor continent tile loading and pathfinding\n";
}
