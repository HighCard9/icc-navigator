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
#include "DetourNavMeshBuilder.h"
#include "forward_guard.h"
#include "map_profiles.h"
#include "navigation.h"
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <vector>

void writeRamp(const std::filesystem::path &dir, int mapId) {
  std::filesystem::create_directories(dir);
  std::vector<unsigned short> verts, polys, flags;
  std::vector<unsigned char> areas;
  std::map<std::pair<int, int>, int> cells;
  for (int z = 0; z < 10; ++z)
    for (int x = 0; x < 10; ++x)
      cells[{x, z}] = int(cells.size());
  // Nav (Y, Z, X) with world Z rising along +X so the tile is a hill.
  for (int z = 0; z <= 10; ++z)
    for (int x = 0; x <= 10; ++x) {
      verts.push_back(static_cast<unsigned short>(x * 2));
      verts.push_back(static_cast<unsigned short>(x * 2)); // 0..20 yards of rise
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
  p.bmin[0] = 0;
  p.bmin[1] = 0;
  p.bmin[2] = 0;
  p.bmax[0] = 20;
  p.bmax[1] = 22;
  p.bmax[2] = 20;
  p.cs = p.ch = 1;
  p.walkableHeight = 2;
  p.walkableRadius = 0;
  p.walkableClimb = 4;
  p.buildBvTree = true;
  unsigned char *data = nullptr;
  int size = 0;
  assert(dtCreateNavMeshData(&p, &data, &size));
  dtNavMeshParams config{};
  config.tileWidth = config.tileHeight = 20;
  config.maxTiles = 1;
  config.maxPolys = 256;
  char mmap[16], tile[32];
  std::snprintf(mmap, sizeof(mmap), "%03d.mmap", mapId);
  std::snprintf(tile, sizeof(tile), "%03d0000.mmtile", mapId);
  std::ofstream(dir / mmap, std::ios::binary)
      .write(reinterpret_cast<char *>(&config), sizeof(config));
  uint32_t header[] = {0x4d4d4150, DT_NAVMESH_VERSION, 5, uint32_t(size), 0};
  std::ofstream file(dir / tile, std::ios::binary);
  file.write(reinterpret_cast<char *>(header), sizeof(header));
  file.write(reinterpret_cast<char *>(data), size);
  dtFree(data);
}

int main() {
  auto root = std::filesystem::temp_directory_path() /
              ("icc-outdoor-fix-" +
               std::to_string(std::chrono::steady_clock::now()
                                  .time_since_epoch()
                                  .count()));
  writeRamp(root / "000", 0);
  Navigation outdoor;
  std::string error;
  assert(outdoor.load(root / "000", error, 0));
  Position hill;
  // GUI floor slice at Z=0 would miss a hill 12 yards up with a tight snap.
  assert(outdoor.pick(10.f, 12.f, 0.f, hill));
  assert(hill.z > 10.f);
  Position preferred;
  assert(outdoor.pick(10.f, 12.f, 12.f, preferred));
  assert(std::abs(preferred.z - hill.z) < 0.3f);

  Position start{10.f, 6.f, 6.f};
  Position flatAhead{10.f, 7.1f, 6.f}; // old lookahead kept the start Z
  assert(outdoor.walkableSegment(start, flatAhead));
  auto uphill = outdoor.route({8.f, 4.f, 4.f}, {8.f, 16.f, 16.f});
  if (!uphill.complete)
    std::cerr << uphill.message << "\n";
  assert(uphill.complete);

  Position offMesh;
  assert(outdoor.snapDestination(-8.f, 10.f, 0.f, offMesh));
  assert(offMesh.x >= -0.2f && offMesh.x < 1.5f);
  auto snappedRoute = outdoor.route({8.f, 4.f, 4.f}, {-8.f, 10.f, 0.f});
  if (!snappedRoute.complete)
    std::cerr << snappedRoute.message << "\n";
  assert(snappedRoute.complete);
  assert(!outdoor.snapDestination(-30.f, 10.f, 0.f, offMesh));

  writeRamp(root / "631", 631);
  Navigation icc;
  assert(icc.load(root / "631", error, 631));
  Position iccHit;
  assert(!icc.pick(10.f, 12.f, 0.f, iccHit)); // ICC keeps the tight floor slice.
  assert(!icc.snapDestination(-8.f, 10.f, 42.f, iccHit));

  ForwardGuard guard;
  assert(!guard.shouldStop(true, 0.8f, true));  // turning: never abort
  assert(!guard.shouldStop(true, 0.8f, true));
  guard.reset();
  assert(!guard.shouldStop(true, 0.05f, true)); // first aligned block
  assert(!guard.shouldStop(true, 0.05f, true));
  assert(!guard.shouldStop(true, 0.05f, true));
  assert(guard.shouldStop(true, 0.05f, true)); // fourth consecutive aligned tick
  guard.reset();
  assert(!guard.shouldStop(true, 0.05f, true));
  assert(!guard.shouldStop(false, 0.05f, true)); // recovered
  assert(!guard.shouldStop(true, 0.05f, false));
  assert(!guard.shouldStop(true, 0.05f, false));
  assert(guard.shouldStop(true, 0.05f, false));

  std::filesystem::remove_all(root);
  std::cout << "PASS: outdoor hill pick, slope lookahead, destination snap, "
               "ICC tight pick, forward-guard turn/transient handling\n";
}
