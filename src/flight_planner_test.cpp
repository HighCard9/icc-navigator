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
#include "flight_planner.h"
#include "vmap_collision.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

using namespace spatial;
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;
static constexpr float kHalf = 32.f * 533.33333333f;

static void put(Bytes &b, size_t i, uint32_t n) {
  for (unsigned j = 0; j < 4; ++j)
    b.at(i + j) = uint8_t(n >> (j * 8));
}
static void real(Bytes &b, size_t i, float z) {
  uint32_t bits;
  std::memcpy(&bits, &z, 4);
  put(b, i, bits);
}
static Bytes flatTile(float z) {
  const size_t values = 129 * 129 + 128 * 128;
  Bytes b(60 + 4 * values);
  std::memcpy(b.data(), "MAPS", 4);
  put(b, 4, 10);
  put(b, 20, 44);
  put(b, 24, uint32_t(b.size() - 44));
  std::memcpy(b.data() + 44, "MHGT", 4);
  put(b, 48, 0);
  real(b, 52, z);
  real(b, 56, z);
  for (size_t i = 0; i < values; ++i)
    real(b, 60 + i * 4, z);
  return b;
}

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
                           float z0, float x1, float y1, float z1) {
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
  float rot[3] = {0, 0, 0};
  float scale = 1;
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

static bool pathHits(World &world, const std::vector<Position> &path) {
  for (size_t i = 1; i < path.size(); ++i) {
    world.prewarm(path[i - 1]);
    world.prewarm(path[i]);
    if (world.vmapsReady() &&
        world.vmaps()->raycast(path[i - 1], path[i]).hit)
      return true;
    const auto hit = world.raycast(path[i - 1], path[i]);
    if (hit.state == QueryState::Hit && hit.source == HitSource::Terrain)
      return true;
  }
  return false;
}

static float maxAimJump(const std::vector<Position> &aims) {
  float worst = 0;
  for (size_t i = 1; i < aims.size(); ++i)
    worst = std::max(worst, flightPlanDist(aims[i - 1], aims[i]));
  return worst;
}

int main() {
  {
    World wg;
    wg.bind(nullptr,nullptr,571);
    Position stuck{4349.97f,2372.49f,393.204f},aim{4353.42f,2359.39f,393.421f};
    assert(!flightWorldClear(wg,stuck,aim));
    assert(flightWorldClear(wg,stuck,{stuck.x,stuck.y,440}));
    assert(flightWorldClear(wg,stuck,{4340,2380,394}));
    assert(workshopBarrier(530,stuck,aim)<-1e8f);
    for(auto w:workshops){
      auto p=w.base;
      assert(wg.cruiseAltitude(p.x,p.y,p.z)>=p.z+workshopHeight);
      assert(!flightWorldClear(wg,{p.x-60,p.y,p.z+20},{p.x+60,p.y,p.z+20}));
      assert(flightWorldClear(wg,{p.x-60,p.y,p.z+60},{p.x+60,p.y,p.z+60}));
      assert(!flightWorldClear(wg,{p.x,p.y,p.z+60},{p.x,p.y,p.z+10}));
    }
    ForwardStall watch;
    assert(!watch.update(stuck,aim,true,1000));
    assert(!watch.update(stuck,aim,true,1800));
    assert(watch.update(stuck,aim,true,1900));
    assert(watch.retrying(stuck,aim,1950));
    assert(!watch.retrying(stuck,{4340,2380,394},1950));
    assert(!watch.retrying(stuck,aim,5550));
    assert(!watch.update(stuck,aim,false,7000));
  }
  // Reproduce the stationary Sholazar approach. A repeated partial path
  // must not send the character straight back into the same branch.
  {
    const Position here{5459.6f,5142.56f,-121.395f};
    const Position aim{5461.15f,5156.45f,-121.824f};
    ForwardStall stall;
    PatrolEscape escape;
    ApproachProgress progress;
    assert(!progress.expired(7,28.f,100));
    assert(!stall.update(here,aim,true,100));
    assert(stall.update(here,aim,true,1000));
    escape.anchor=here;
    escape.blockedAt=680;
    auto clear=[&](Position a,Position b){return !stall.retrying(a,b,1000);};
    assert(escape.update(here,aim,1.46f,1000,true,clear));
    assert(!escape.vertical && clear(here,escape.target));
    assert(progress.expired(7,28.f,6600));
  }
  // Patrol stalled beside a palm after a successful harvest. A changing
  // route goal must not cancel the side exit halfway through the turn.
  {
    Position here{4811.47f, 5138.55f, -58.f}, goal{4803.56f, 5139.74f, -58.f};
    auto sideOnly = [](Position a, Position b) { return b.y < a.y - .1f; };
    PatrolEscape exit;
    assert(!exit.update(here, goal, 3.f, 100, true, sideOnly));
    assert(exit.update(here, goal, 3.f, 450, true, sideOnly));
    Position chosen = exit.target;
    assert(chosen.y < here.y && !exit.vertical);
    assert(exit.update(here, here, 1.f, 900, false, sideOnly));
    assert(flightPlanDist(chosen, exit.target) == 0.f);
    assert(!exit.update(chosen, goal, 1.f, 1350, false, sideOnly));
    auto sealed = [](Position, Position) { return false; };
    assert(!exit.update(here, goal, 0, 2000, true, sealed));
    assert(!exit.update(here, goal, 0, 2400, true, sealed));
    auto up = [](Position a, Position b) { return b.z > a.z; };
    assert(exit.update(here, goal, 0, 3000, true, up));
    assert(exit.vertical && exit.target.z > here.z);
    assert(!exit.update(here, goal, 0, 3050, true, sealed));
    assert(!exit.update(here, goal, 0, 3400, true, sideOnly));
    assert(exit.update(here, goal, 0, 3800, true, sideOnly));
    assert(!exit.update(here, goal, 0, 7100, true, sideOnly));
  }

  // A snapped endpoint was behind the player, 9 yd short of the herb.
  const Position herb{5222.45f, 5578.92f, -92.795f};
  const Position stuck{5221.77f, 5568.5f, -86.3366f};
  World empty;
  auto direct = nodeApproach(empty, stuck, herb);
  assert(direct.clear && !direct.centered);
  assert(flightPlanHoriz(direct.aim, herb) < .01f);
  assert(direct.aim.z < stuck.z);
  const Position over{herb.x + 1.f, herb.y, herb.z + 14.f};
  auto vertical = nodeApproach(empty, over, herb);
  assert(vertical.clear && vertical.centered && vertical.aim.x == over.x);
  auto side = nodeApproach(stuck, herb, [&](Position, Position end) {
    return end.y < herb.y - 2.f;
  });
  assert(side.clear && side.aim.y < herb.y - 2.f);
  assert(!nodeApproach(stuck, herb, [](Position, Position) { return false; }).clear);
  CorridorProgress rolling;
  assert(!rolling.stalled({0,0,0}, 100));
  assert(!rolling.stalled({10,0,0}, 900));
  assert(!rolling.stalled({10,0,0}, 1100));
  assert(rolling.stalled({10,0,0}, 1800));
  assert(!rolling.stalled({10,0,0}, 1850));
  ApproachProgress progress;
  assert(!progress.expired(1, 12.f, 100));
  assert(!progress.expired(1, 8.f, 5000));
  assert(!progress.expired(1, 10.f, 10000));
  assert(progress.expired(1, 9.f, 11500));
  assert(!progress.expired(2, 12.f, 11600));
  const fs::path root = fs::temp_directory_path() / "icc-flight-planner-test";
  fs::remove_all(root);
  fs::create_directories(root / "maps");
  {
    auto bytes = flatTile(0.f);
    for (int tx = 31; tx <= 32; ++tx)
      for (int ty = 31; ty <= 32; ++ty) {
        char name[32];
        std::snprintf(name, sizeof(name), "000%02d%02d.map", tx, ty);
        std::ofstream f(root / "maps" / name, std::ios::binary);
        f.write(reinterpret_cast<const char *>(bytes.data()),
                std::streamsize(bytes.size()));
      }
  }

  Terrain terrain;
  terrain.configure(root / "maps", 0);
  World openWorld;
  openWorld.bind(&terrain, nullptr);
  const float ox = (32.f - (32.f + 40.5f / 128.f)) * 1600.f / 3.f;
  const float oy = (32.f - (32.f + 20.5f / 128.f)) * 1600.f / 3.f;
  openWorld.ensure({ox, oy, 12.f}, 2000);

  FlightGrid openGrid;
  FlightPlanner openPlanner;
  openPlanner.bind(&openWorld, &openGrid);
  {
    FlightPathService fast;
    fast.bind(&openWorld);
    fast.startWorker();
    fast.request({ox,oy,12.f},{ox-60.f,oy,12.f});
    FlightPlan p;
    for (int i=0; i<2000 && !fast.takeLatest(p); ++i)
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    fast.stop();
    assert(p.valid && p.direct && p.points.size()==2 && p.expanded==0 && p.chunks<=2);
    Position here{ox-25.f,oy,12.f}, ahead{ox-85.f,oy,12.f};
    assert(!flightReject(p,here,ahead,false));
    assert(flightReject(p,here,ahead,true));
    assert(flightReject(p,here,{ox-60.f,oy+26.f,12.f},false));
    assert(flightReject(p,{ox-65.f,oy,12.f},{ox-75.f,oy,12.f},false));
    p.partial = true;
    assert(flightReject(p,here,ahead,false));
  }
  auto straight = openPlanner.plan({ox, oy, 12.f}, {ox - 70.f, oy, 12.f});
  assert(straight.valid);
  assert(straight.points.size() >= 2);
  assert(!pathHits(openWorld, straight.points));
  auto cached = openPlanner.plan({ox - 4.f, oy, 12.f}, {ox - 70.f, oy, 12.f});
  assert(cached.valid);
  assert(openGrid.builds() >= 1);

  const fs::path wmoDir = root / "wmo";
  writeBoxModel(wmoDir / "Grizzlemawtermiteden.vmo", 40.f, 0.f, 0.f, 20.f, -20.f,
                0.f, 60.f, 20.f, 30.f);
  writeSpawnTile(wmoDir, 0, "Grizzlemawtermiteden", 40.f, 0.f, 0.f, 20.f, -20.f,
                 0.f, 60.f, 20.f, 30.f);
  VmapCollision wmo;
  std::string error;
  assert(wmo.load(wmoDir, 0, error));
  World wmoWorld;
  wmoWorld.bind(&terrain, &wmo);
  wmoWorld.ensure({0.f, 0.f, 12.f}, 2000);
  wmo.prepare({40.f, 0.f, 12.f});
  assert(!wmoWorld.segmentClear({0.f, 0.f, 12.f}, {80.f, 0.f, 12.f}));

  FlightPathService service;
  service.bind(&wmoWorld);
  const auto buildStart = std::chrono::steady_clock::now();
  auto around = service.planNow({0.f, 0.f, 12.f}, {80.f, 0.f, 12.f});
  const auto buildMs = std::chrono::duration<double, std::milli>(
                           std::chrono::steady_clock::now() - buildStart)
                           .count();
  assert(around.valid);
  assert(!pathHits(wmoWorld, around.points));
  float maxAbsY = 0, maxZ = 0;
  for (const auto &p : around.points) {
    maxAbsY = std::max(maxAbsY, std::abs(p.y));
    maxZ = std::max(maxZ, p.z);
  }
  assert(maxAbsY > 18.f);
  assert(maxZ < 28.f);

  const auto queryStart = std::chrono::steady_clock::now();
  auto again = service.planNow({2.f, 0.f, 12.f}, {80.f, 0.f, 12.f});
  const auto queryMs = std::chrono::duration<double, std::milli>(
                           std::chrono::steady_clock::now() - queryStart)
                           .count();
  assert(again.valid);
  assert(queryMs < 40.0);
  assert(buildMs < 800.0);

  Position player{0.f, 0.f, 12.f};
  std::vector<Position> aims;
  int hits = 0;
  for (int step = 0; step < 80; ++step) {
    Position aim = flightSafePursuit(service.grid(), player, around.points, 18.f);
    aims.push_back(aim);
    Position next{player.x + (aim.x - player.x) * 0.18f,
                  player.y + (aim.y - player.y) * 0.18f,
                  player.z + (aim.z - player.z) * 0.18f};
    if (pathHits(wmoWorld, {player, next}))
      ++hits;
    player = next;
    if (flightPlanDist(player, {80.f, 0.f, 12.f}) < 4.f)
      break;
  }
  assert(hits == 0);
  assert(maxAimJump(aims) < 15.f);
  assert(flightPlanDist(player, {80.f, 0.f, 12.f}) < 8.f);

  const fs::path forestDir = root / "forest";
  for (int i = 0; i < 5; ++i) {
    const float x = 18.f + float(i) * 10.f;
    const float y = (i % 2) ? 3.5f : -3.5f;
    char name[32];
    std::snprintf(name, sizeof(name), "tree_%d.m2", i);
    writeBoxModel(forestDir / (std::string(name) + ".vmo"), x, y, 0.f, x - 1.4f,
                  y - 1.4f, 0.f, x + 1.4f, y + 1.4f, 26.f);
  }
  // One spawn tile holds a single model, so the forest case uses a wide
  // canopy slab that blocks the straight cruise lane without sealing the
  // lateral gaps.
  writeBoxModel(forestDir / "canopy.vmo", 38.f, 0.f, 0.f, 16.f, -8.f, 10.f, 60.f,
                8.f, 28.f);
  writeSpawnTile(forestDir, 0, "canopy", 38.f, 0.f, 0.f, 16.f, -8.f, 10.f, 60.f,
                 8.f, 28.f);
  VmapCollision forest;
  assert(forest.load(forestDir, 0, error));
  World forestWorld;
  forestWorld.bind(&terrain, &forest);
  forest.prepare({38.f, 0.f, 12.f});
  FlightPathService forestService;
  forestService.bind(&forestWorld);
  auto forestPlan =
      forestService.planNow({0.f, 0.f, 12.f}, {76.f, 0.f, 12.f});
  assert(forestPlan.valid);
  assert(!pathHits(forestWorld, forestPlan.points));
  float forestY = 0, forestZ = 0;
  for (const auto &p : forestPlan.points) {
    forestY = std::max(forestY, std::abs(p.y));
    forestZ = std::max(forestZ, p.z);
  }
  assert(forestY > 8.f);
  assert(forestZ < 24.f);

  Position trapped{40.f, 0.f, 8.f};
  Position escaped{};
  FlightGrid &wmoGrid = service.grid();
  wmoGrid.ensureRegion(trapped, {0.f, 0.f, 12.f}, kFlightPlanPadXy,
                       kFlightPlanPadZ, 96);
  assert(wmoGrid.snapFree(trapped, escaped));
  assert(flightPlanDist(trapped, escaped) > 1.f);
  auto escapePlan = service.planNow(escaped, {0.f, -36.f, 12.f});
  assert(escapePlan.valid);
  assert(!pathHits(wmoWorld, escapePlan.points));

  Position node{40.f, 28.f, 1.5f};
  auto descend = service.planNow({0.f, 28.f, 12.f}, node);
  assert(descend.valid);
  assert(!pathHits(wmoWorld, descend.points));
  Position land = descend.points.back();
  assert(flightPlanHoriz(land, node) < 6.f);

  service.startWorker();
  service.request({0.f, 0.f, 12.f}, {40.f, 28.f, 12.f});
  service.reset();
  assert(!service.latest().valid);
  assert(!flightWorldClear(wmoWorld, {0.f, 0.f, 12.f}, trapped));
  service.request({0.f, 0.f, 12.f}, {80.f, 0.f, 12.f});
  FlightPlan asyncPlan;
  for (int i = 0; i < 2000; ++i) {
    if (service.takeLatest(asyncPlan))
      break;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  assert(!service.takeLatest(asyncPlan));
  assert(asyncPlan.goal.x == 80.f);
  assert(service.grid().cachedChunks() == 0);
  service.stop();
  auto solid = service.planNow({0.f, 0.f, 12.f}, trapped);
  assert(!solid.valid || (solid.partial && flightPlanDist(solid.points.back(), trapped) > 1.f));
  assert(asyncPlan.valid && !asyncPlan.direct);
  assert(asyncPlan.points.size() >= 2);

  fs::remove_all(root);
  std::cout << "PASS: 3D Lazy Theta* WMO detour, forest lateral cruise, "
               "takeoff escape, node descent, pursuit aim stability, async "
               "plan. build_ms="
            << buildMs << " cached_ms=" << queryMs
            << " wmo_clearance_y=" << maxAbsY << " forest_y=" << forestY
            << "\n";
}
