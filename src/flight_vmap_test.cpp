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
// Synthetic Sholazar-style canopy boxes. Flight probes must see the tree
// before impact, climb or steer around it, and pick a clear drop-in point.
#include "flight.h"
#include "vmap_collision.h"
#include "world.h"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;
static constexpr float kHalf = 32.f * 533.33333333f;

static void writeBoxModel(const fs::path &path, float sx, float sy, float sz,
                          float x0, float y0, float z0, float x1, float y1,
                          float z1) {
  float verts[] = {
      sx - x0, sy - y0, z0 - sz, sx - x1, sy - y0, z0 - sz,
      sx - x1, sy - y1, z0 - sz, sx - x0, sy - y1, z0 - sz,
      sx - x0, sy - y0, z1 - sz, sx - x1, sy - y0, z1 - sz,
      sx - x1, sy - y1, z1 - sz, sx - x0, sy - y1, z1 - sz};
  uint32_t idx[] = {0, 1, 2, 0, 2, 3, 4, 6, 5, 4, 7, 6, 0, 4, 5, 0, 5, 1,
                    1, 5, 6, 1, 6, 2, 2, 6, 7, 2, 7, 3, 3, 7, 4, 3, 4, 0};
  fs::create_directories(path.parent_path());
  std::ofstream f(path, std::ios::binary);
  auto w = [&](const void *p, size_t n) {
    f.write(reinterpret_cast<const char *>(p), std::streamsize(n));
  };
  w("VMAP_4.8", 8);
  w("WMOD", 4);
  uint32_t chunk = 8, root = 0, groups = 1;
  w(&chunk, 4);
  w(&root, 4);
  w("GMOD", 4);
  w(&groups, 4);
  float bound[6] = {sx - x1, sy - y1, z0 - sz, sx - x0, sy - y0, z1 - sz};
  uint32_t mogp = 0, wmo = 0, nvert = 8, ntri = 12, bytes = 0;
  w(bound, sizeof(bound));
  w(&mogp, 4);
  w(&wmo, 4);
  w("VERT", 4);
  bytes = 4 + nvert * 12;
  w(&bytes, 4);
  w(&nvert, 4);
  w(verts, sizeof(verts));
  w("TRIM", 4);
  bytes = 4 + ntri * 12;
  w(&bytes, 4);
  w(&ntri, 4);
  w(idx, sizeof(idx));
  w("MBIH", 4);
  w(bound, sizeof(bound));
  uint32_t treeSize = 3, leaf = (3u << 30), nobj = 1, zero = 0;
  w(&treeSize, 4);
  w(&leaf, 4);
  w(&ntri, 4);
  w(&zero, 4);
  w(&nobj, 4);
  w(&zero, 4);
  w("LIQU", 4);
  w(&zero, 4);
  w("GBIH", 4);
  w(bound, sizeof(bound));
  w(&treeSize, 4);
  w(&leaf, 4);
  w(&nobj, 4);
  w(&zero, 4);
  w(&nobj, 4);
  w(&zero, 4);
}

static void writeSpawnTile(const fs::path &dir, int mapId, const char *model,
                           float x, float y, float z, float x0, float y0,
                           float z0, float x1, float y1, float z1,
                           float yaw = 0, float scale = 1) {
  fs::create_directories(dir);
  char tree[32], tile[40];
  std::snprintf(tree, sizeof(tree), "%03d.vmtree", mapId);
  int gx = int(32.0f - x / 533.33333333f);
  int gy = int(32.0f - y / 533.33333333f);
  int tx = gy, ty = gx;
  std::snprintf(tile, sizeof(tile), "%03d_%02d_%02d.vmtile", mapId, tx, ty);
  {
    std::ofstream f(dir / tree, std::ios::binary);
    f.write("VMAP_4.8", 8);
    char tiled = 1;
    f.write(&tiled, 1);
  }
  std::ofstream f(dir / tile, std::ios::binary);
  f.write("VMAP_4.8", 8);
  uint32_t n = 1, flags = 1 | 4, id = 7, nameLen = uint32_t(std::strlen(model)),
           node = 0;
  uint16_t adt = 0;
  float pos[3] = {kHalf - x, kHalf - y, z};
  float rot[3] = {0, yaw, 0};
  float bmin[3] = {kHalf - x1, kHalf - y1, z0};
  float bmax[3] = {kHalf - x0, kHalf - y0, z1};
  f.write(reinterpret_cast<char *>(&n), 4);
  f.write(reinterpret_cast<char *>(&flags), 4);
  f.write(reinterpret_cast<char *>(&adt), 2);
  f.write(reinterpret_cast<char *>(&id), 4);
  f.write(reinterpret_cast<char *>(pos), 12);
  f.write(reinterpret_cast<char *>(rot), 12);
  f.write(reinterpret_cast<char *>(&scale), 4);
  f.write(reinterpret_cast<char *>(bmin), 12);
  f.write(reinterpret_cast<char *>(bmax), 12);
  f.write(reinterpret_cast<char *>(&nameLen), 4);
  f.write(model, nameLen);
  f.write(reinterpret_cast<char *>(&node), 4);
}

static int fillProbes(VmapCollision &vmaps, Position player, float yaw,
                      FlightProbeHit *probes) {
  const float laterals[] = {0.f, 0.50f, -0.50f};
  const float heights[] = {2.0f, 8.0f, 14.0f};
  int count = 0;
  for (float lateral : laterals) {
    for (float height : heights) {
      Position from = player;
      from.z += height;
      Position ahead{from.x + 34.f * std::cos(yaw + lateral),
                     from.y + 34.f * std::sin(yaw + lateral), from.z};
      auto hit = vmaps.raycast(from, ahead);
      FlightProbeHit probe;
      probe.hit = hit.hit;
      probe.distance = hit.hit ? hit.distance : 1e9f;
      probe.obstacleTop = hit.obstacleTop;
      probe.lateral = lateral;
      probe.vertical = height;
      if (hit.hit) {
        Position sample = flightCanopySample(hit.point, from);
        Position sky{sample.x, sample.y, hit.point.z + 70.f};
        Position low{sample.x, sample.y, hit.point.z - 4.f};
        auto top = vmaps.raycast(sky, low);
        if (top.hit)
          probe.obstacleTop = std::max(probe.obstacleTop, top.point.z);
      }
      probes[count++] = probe;
    }
  }
  return count;
}

int main() {
  const fs::path root = fs::temp_directory_path() / "icc-flight-vmap-test";
  fs::remove_all(root);
  const fs::path vdir = root / "vmaps";
  writeBoxModel(vdir / "canopy_tree.vmo", 20.f, 0.f, 0.f, 18.2f, -1.6f, 0.f,
                21.8f, 1.6f, 42.f);
  writeSpawnTile(vdir, 0, "canopy_tree", 20.f, 0.f, 0.f, 18.2f, -1.6f, 0.f, 21.8f,
                 1.6f, 42.f);
  VmapCollision vmaps;
  std::string error;
  assert(vmaps.load(vdir, 0, error));
  Position player{0.f, 0.f, 18.f};
  vmaps.prepare(player);

  auto trunk = vmaps.raycast({0.f, 0.f, 20.f}, {34.f, 0.f, 20.f});
  assert(trunk.hit);
  assert(trunk.distance > 10.f && trunk.distance < 20.f);
  auto canopy = vmaps.raycast({20.f, 0.f, 70.f}, {20.f, 0.f, 6.f});
  assert(canopy.hit);
  assert(canopy.point.z > 38.f);

  FlightProbeHit probes[9]{};
  int count = fillProbes(vmaps, player, 0.f, probes);
  auto avoid =
      chooseFlightClearance(player, {55.f, 0.f, 18.f}, 0.f, probes, count);
  assert(avoid.blocked);
  assert(avoid.hitDistance < kFlightObstacleLookYards);
  assert(avoid.obstacleTop > 38.f);
  FlightCommand approach;
  approach.aim = {55.f, 0.f, 18.f};
  applyFlightAvoidance(approach, player, avoid);
  assert(!avoid.climb);
  assert(std::abs(avoid.yawBias) > 0.1f);
  assert(!approach.ascend);
  assert(std::abs(approach.aim.y) > 1.f);
  assert(approach.aim.z < 30.f);

  Position cruisePlayer{0.f, 0.f, 20.f};
  FlightProbeHit cruiseProbes[9]{};
  int cruiseCount = fillProbes(vmaps, cruisePlayer, 0.f, cruiseProbes);
  auto cruiseAvoid = chooseFlightClearance(cruisePlayer, {60.f, 0.f, 20.f}, 0.f,
                                           cruiseProbes, cruiseCount);
  assert(cruiseAvoid.blocked);
  FlightCommand cruise;
  cruise.aim = {60.f, 0.f, 20.f};
  applyFlightAvoidance(cruise, cruisePlayer, cruiseAvoid);
  assert(!cruiseAvoid.climb);
  assert(std::abs(cruise.aim.y) > 1.f);
  assert(cruise.aim.z < 32.f);

  Position node{20.f, 0.f, 0.f};
  Position ring[9];
  bool clear[9];
  ring[0] = node;
  clear[0] = !vmaps.raycast({node.x, node.y, node.z + 80.f},
                            {node.x, node.y, node.z + 2.f})
                  .hit;
  assert(!clear[0]);
  for (int i = 0; i < 8; ++i) {
    const float a = float(i) * 0.78539816f;
    ring[i + 1] = {node.x + 3.0f * std::cos(a), node.y + 3.0f * std::sin(a),
                   node.z};
    clear[i + 1] = !vmaps.raycast({ring[i + 1].x, ring[i + 1].y, 80.f},
                                  {ring[i + 1].x, ring[i + 1].y, 2.f})
                        .hit;
  }
  Position drop = flightClearDropPoint(node, ring, clear, 9);
  assert(gatherHorizontal(drop, node) > 0.4f);
  assert(!vmaps.raycast({drop.x, drop.y, 80.f}, {drop.x, drop.y, 2.f}).hit);
  spatial::World canopyWorld;
  canopyWorld.bind(nullptr, &vmaps);
  assert(canopyWorld.columnTop(node.x, node.y, node.z) > 30.f);
  assert(!canopyWorld.landingColumnClear(node));
  assert(canopyWorld.cruiseAltitude(node.x, node.y, node.z) > 40.f);
  assert(std::abs(canopyWorld.lowCruiseAltitude(node.x, node.y, node.z) -
                  kFlightCruiseClearYards) < 0.2f);
  assert(!canopyWorld.cruiseSegmentClear({0.f, 0.f, 8.f}, {40.f, 0.f, 8.f}));
  assert(!flightCanCommitLand(2.f, 97.f));
  assert(flightCanCommitLand(2.f, 6.f));
  assert(flightCanCommitLand(1.4f, 9.5f));

  fs::remove_all(root);
  const fs::path sideDir = root / "side";
  writeBoxModel(sideDir / "left_tree.vmo", 20.f, 5.f, 0.f, 16.f, 1.5f, 0.f, 24.f,
                9.f, 28.f);
  writeSpawnTile(sideDir, 0, "left_tree", 20.f, 5.f, 0.f, 16.f, 1.5f, 0.f, 24.f,
                 9.f, 28.f);
  VmapCollision side;
  assert(side.load(sideDir, 0, error));
  side.prepare(player);
  FlightProbeHit sideProbes[9]{};
  int sideCount = fillProbes(side, player, 0.f, sideProbes);
  auto sideAvoid =
      chooseFlightClearance(player, {55.f, 0.f, 18.f}, 0.f, sideProbes, sideCount);
  assert(sideAvoid.blocked);
  assert(sideAvoid.yawBias < -0.1f);
  FlightCommand steered;
  steered.aim = {55.f, 0.f, 18.f};
  applyFlightAvoidance(steered, player, sideAvoid);
  assert(steered.aim.y < -1.f);

  // Off-diagonal Northrend tile. Test axis order, rotation and scale.
  const fs::path ridge = root / "ridge";
  writeBoxModel(ridge / "stone.vmo", 0,0,0,-1,-3,0,1,3,4);
  writeSpawnTile(ridge,571,"stone",4900,4100,-90,0,0,0,0,0,0,90,2);
  VmapCollision rotated;
  assert(rotated.load(ridge,571,error));
  Position center{4900,4100,-86};
  rotated.prepare(center);
  assert(rotated.covered(center));
  auto face = rotated.raycast({4880,4100,-86},center);
  assert(face.hit && std::abs(face.distance - 14.f) < .01f);
  for (int i=0; i<25; ++i) rotated.prepare({float(-9000+i*550),200,0});
  assert(rotated.loadedTiles() <= 25 && !rotated.covered(center));
  rotated.prepare(center);
  assert(rotated.raycast({4880,4100,-86},center).hit);
  fs::remove_all(root);
  std::cout << "PASS: VMap tree/canopy avoidance on node approach and cruise, "
               "lateral steer, and clear-sky drop-in\n";
  return 0;
}
