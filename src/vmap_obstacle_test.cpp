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
// Synthetic vmap fences/posts on an open navmesh. Tall fences must be steered
// around; low fences may be hopped only after a real stall. Zero clipping.
#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"
#include "motion_controller.h"
#include "navigation.h"
#include "routed_patrol.h"
#include "vmap_collision.h"
#include "wasd_steering.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;
static int gFails = 0;
static void expect(bool ok, const std::string &msg) {
  if (!ok) {
    std::cerr << "FAIL: " << msg << "\n";
    ++gFails;
  } else {
    std::cout << "OK: " << msg << "\n";
  }
}

static constexpr float kHalf = 32.f * 533.33333333f;

static void writeBoxModel(const fs::path &path, float sx, float sy, float sz,
                          float x0, float y0, float z0, float x1, float y1,
                          float z1) {
  // TrinityCore stores model-space vertices; the spawn supplies the world pose.
  // Internal axes are mirrored, so a world corner maps to spawn - corner.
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
  // Match VmapCollision::worldToTile for this spawn.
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
  float rot[3] = {0, 0, 0}, scale = 1;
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

static void writeOpenField(const fs::path &dir) {
  fs::create_directories(dir);
  const int nx = 60, ny = 40;
  std::vector<unsigned short> verts, polys, flags;
  std::vector<unsigned char> areas;
  std::map<std::pair<int, int>, int> cells;
  for (int z = 0; z < ny; ++z)
    for (int x = 0; x < nx; ++x)
      cells[{x, z}] = int(cells.size());
  for (int z = 0; z <= ny; ++z)
    for (int x = 0; x <= nx; ++x) {
      verts.push_back(static_cast<unsigned short>(z));
      verts.push_back(0);
      verts.push_back(static_cast<unsigned short>(x));
    }
  polys.resize(cells.size() * 8, 0xffff);
  const int stride = nx + 1;
  for (const auto &e : cells) {
    int x = e.first.first, z = e.first.second, id = e.second;
    unsigned short v[] = {static_cast<unsigned short>(z * stride + x),
                          static_cast<unsigned short>(z * stride + x + 1),
                          static_cast<unsigned short>((z + 1) * stride + x + 1),
                          static_cast<unsigned short>((z + 1) * stride + x)};
    std::pair<int, int> nb[] = {{x, z - 1}, {x + 1, z}, {x, z + 1}, {x - 1, z}};
    for (int k = 0; k < 4; ++k) {
      polys[id * 8 + k] = v[k];
      if (cells.count(nb[k]))
        polys[id * 8 + 4 + k] = cells.at(nb[k]);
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
  p.bmax[0] = float(ny);
  p.bmax[1] = 2;
  p.bmax[2] = float(nx);
  p.cs = p.ch = 1;
  p.walkableHeight = 2;
  p.walkableClimb = 1;
  p.buildBvTree = true;
  unsigned char *data = nullptr;
  int size = 0;
  dtCreateNavMeshData(&p, &data, &size);
  dtNavMeshParams config{};
  config.tileWidth = config.tileHeight = 64;
  config.maxTiles = 1;
  config.maxPolys = p.polyCount + 8;
  std::ofstream(dir / "000.mmap", std::ios::binary)
      .write(reinterpret_cast<char *>(&config), sizeof(config));
  uint32_t header[] = {0x4d4d4150, DT_NAVMESH_VERSION, 5, uint32_t(size), 0};
  std::ofstream file(dir / "0000000.mmtile", std::ios::binary);
  file.write(reinterpret_cast<char *>(header), sizeof(header));
  file.write(reinterpret_cast<char *>(data), size);
  dtFree(data);
}

struct Box {
  float x0, y0, x1, y1, z1;
};
static bool inside(Position p, const Box &b) {
  return p.x > b.x0 && p.x < b.x1 && p.y > b.y0 && p.y < b.y1;
}

static ClientState character(Position p) {
  ClientState s;
  s.valid = true;
  s.health = s.maxHealth = 100;
  s.guid = 3;
  s.position = p;
  s.facing = 0;
  return s;
}

struct DriveOut {
  bool arrived = false, clipped = false;
  int jumps = 0;
  Position end{};
};

static DriveOut drive(Navigation &nav, VmapCollision &vmaps, Position start,
                      Position goal, const Box &fence, bool allowJumpPass) {
  DriveOut out;
  nav.setVmaps(&vmaps);
  auto route = nav.route(start, goal);
  if (!route.complete)
    route.points = {start, goal};
  auto s = character(start);
  MotionController motion;
  motion.setOutdoor(true);
  motion.setKeyboardTurns(true);
  motion.begin(route.points, s, 0);
  WasdSteering wasd;
  wasd.reset(0, 0);
  uint64_t jumpUntil = 0;
  const float speed = 7.f, turn = 3.14159265f;
  for (uint64_t now = 50; now < 40000; now += 50) {
    auto d = motion.step(s, now, &nav, &vmaps);
    if (d.replan) {
      auto next = nav.route(s.position, goal);
      if (next.complete)
        motion.replace(next.points, s, now);
      d = motion.step(s, now, &nav, &vmaps);
    }
    if (d.jump) {
      ++out.jumps;
      jumpUntil = now + 500;
    }
    if (d.arrived) {
      out.arrived = true;
      out.end = s.position;
      return out;
    }
    auto keys = wasd.step(s.facing, d.headingError, d.forward, false, now);
    if (keys.a)
      s.facing = RouteFollower::angle(s.facing + turn * 0.05f);
    if (keys.d)
      s.facing = RouteFollower::angle(s.facing - turn * 0.05f);
    if (keys.w || now < jumpUntil) {
      Position next{s.position.x + speed * 0.05f * std::cos(s.facing),
                    s.position.y + speed * 0.05f * std::sin(s.facing), 0};
      const bool hopping = allowJumpPass && now < jumpUntil;
      if (!inside(next, fence) || hopping)
        s.position = next;
    }
    if (inside(s.position, fence) && !(allowJumpPass && now < jumpUntil))
      out.clipped = true;
  }
  out.end = s.position;
  return out;
}

int main() {
  auto root = fs::temp_directory_path() / "icc-vmap-obstacle";
  fs::remove_all(root);
  auto maps = root / "maps";
  auto vdir = root / "vmaps";
  writeOpenField(maps);
  Navigation nav;
  std::string error;
  if (!nav.load(maps, error, 0)) {
    std::cerr << error << "\n";
    return 1;
  }

  VmapCollision missing;
  expect(!missing.load(root / "no-vmaps", 0, error),
         "missing vmaps fail cleanly");
  expect(missing.status().find("VMaps missing") != std::string::npos,
         "missing vmaps report a clear status");

  // Tall fence across the direct route, with open ground around the ends.
  writeBoxModel(vdir / "tall_fence.vmo", 24.f, 20.f, 0.f, 23.4f, 10.f, 0.f, 24.6f,
                30.f, 2.6f);
  writeSpawnTile(vdir, 0, "tall_fence", 24.f, 20.f, 0.f, 23.4f, 10.f, 0.f, 24.6f,
                 30.f, 2.6f);
  VmapCollision vmaps;
  expect(vmaps.load(vdir, 0, error),
         "synthetic tall fence vmaps load" +
             (error.empty() ? std::string() : ": " + error));
  vmaps.prepare({8.f, 20.f, 0.f});
  auto hit = vmaps.raycast({20.f, 20.f, 1.05f}, {26.f, 20.f, 1.05f});
  expect(hit.hit, "waist ray hits the tall fence");
  nav.setVmaps(&vmaps);
  expect(!nav.walkableSegment({20.f, 20.f, 0.f}, {28.f, 20.f, 0.f}),
         "route segment validation rejects a path through the fence");

  Box tall{23.4f, 10.f, 24.6f, 30.f, 2.6f};
  auto around = drive(nav, vmaps, {6.f, 20.f, 0.f}, {42.f, 20.f, 0.f}, tall, false);
  expect(!around.clipped, "tall fence is never clipped");
  expect(around.jumps == 0, "tall fence is not jumped (got " +
                                std::to_string(around.jumps) + ")");
  expect(around.arrived || around.end.x > 30.f,
         "character routes or steers around the tall fence");
  std::cout << "tall arrived=" << around.arrived << " jumps=" << around.jumps
            << " end=" << around.end.x << "," << around.end.y << "\n";

  fs::remove_all(vdir);
  writeBoxModel(vdir / "low_fence.vmo", 24.f, 20.f, 0.f, 23.4f, 16.f, 0.f, 24.6f,
                24.f, 0.85f);
  writeSpawnTile(vdir, 0, "low_fence", 24.f, 20.f, 0.f, 23.4f, 16.f, 0.f, 24.6f,
                 24.f, 0.85f);
  VmapCollision low;
  expect(low.load(vdir, 0, error), "synthetic low fence vmaps load");
  low.prepare({8.f, 20.f, 0.f});
  auto knee = low.raycast({20.f, 20.f, 0.45f}, {26.f, 20.f, 0.45f});
  auto waist = low.raycast({20.f, 20.f, 1.05f}, {26.f, 20.f, 1.05f});
  expect(knee.hit && !waist.hit, "low fence hits the knee ray and clears the waist");
  Box lowBox{23.4f, 16.f, 24.6f, 24.f, 0.85f};
  nav.setVmaps(&low);
  auto lowRoute = nav.route({6.f, 20.f, 0.f}, {42.f, 20.f, 0.f});
  expect(lowRoute.complete, "low fence route stays complete");
  expect(lowRoute.fenceCrossingsFound >= 1,
         "knee raycast finds the low fence crossing");
  expect(lowRoute.fenceCrossingsAvoided >= 1,
         "planner detours around the low fence when the way around is short");
  expect(lowRoute.message.find("fence_crossings_found=") != std::string::npos,
         "route log records fence crossings found and avoided");
  bool crossed = false;
  for (size_t i = 1; i < lowRoute.points.size(); ++i) {
    const Position &a = lowRoute.points[i - 1];
    const Position &b = lowRoute.points[i];
    if ((a.x - 24.f) * (b.x - 24.f) <= 0.f) {
      const float dy = b.y - a.y;
      const float y = std::fabs(b.x - a.x) < 1e-3f
                          ? a.y
                          : a.y + dy * (24.f - a.x) / (b.x - a.x);
      if (y > 16.f && y < 24.f)
        crossed = true;
    }
  }
  expect(!crossed, "accepted low-fence route does not cross the fence span");
  auto aroundLow =
      drive(nav, low, {6.f, 20.f, 0.f}, {42.f, 20.f, 0.f}, lowBox, false);
  expect(!aroundLow.clipped, "low fence detour does not clip");
  expect(aroundLow.jumps == 0, "low fence with a short detour is not jumped (got " +
                                   std::to_string(aroundLow.jumps) + ")");
  expect(aroundLow.arrived || aroundLow.end.x > 30.f,
         "character routes around the low fence");
  std::cout << "low detour arrived=" << aroundLow.arrived
            << " jumps=" << aroundLow.jumps << " found="
            << lowRoute.fenceCrossingsFound
            << " avoided=" << lowRoute.fenceCrossingsAvoided
            << " end=" << aroundLow.end.x << "," << aroundLow.end.y << "\n";

  PatrolLoop drawn;
  drawn.setPoints({{8.f, 20.f, 0.f},
                   {40.f, 20.f, 0.f},
                   {40.f, 32.f, 0.f},
                   {8.f, 32.f, 0.f}});
  auto loop = planRoutedPatrol(nav, drawn);
  int loopAvoided = 0;
  for (const auto &leg : loop.legs)
    loopAvoided += leg.fenceCrossingsAvoided;
  expect(loop.complete, "loop legs route across the low-fence field: " + loop.message);
  expect(loopAvoided >= 1, "loop leg routing avoids the low fence crossing");
  expect(loop.message.find("fence_crossings_avoided=") != std::string::npos,
         "loop plan logs fence crossings found and avoided");

  fs::remove_all(vdir);
  writeBoxModel(vdir / "span_fence.vmo", 24.f, 20.f, 0.f, 23.4f, 0.f, 0.f, 24.6f,
                40.f, 0.85f);
  writeSpawnTile(vdir, 0, "span_fence", 24.f, 20.f, 0.f, 23.4f, 0.f, 0.f, 24.6f,
                 40.f, 0.85f);
  VmapCollision span;
  expect(span.load(vdir, 0, error), "synthetic spanning low fence vmaps load");
  span.prepare({8.f, 20.f, 0.f});
  nav.setVmaps(&span);
  auto spanRoute = nav.route({6.f, 20.f, 0.f}, {42.f, 20.f, 0.f});
  expect(spanRoute.fenceCrossingsFound >= 1,
         "spanning low fence is still detected");
  expect(spanRoute.fenceCrossingsAvoided == 0,
         "spanning low fence stays on the route when no short detour exists");
  Box spanBox{23.4f, 0.f, 24.6f, 40.f, 0.85f};
  auto hop = drive(nav, span, {6.f, 20.f, 0.f}, {42.f, 20.f, 0.f}, spanBox, true);
  expect(hop.jumps >= 1, "low fence is hopped after a stall (jumps " +
                             std::to_string(hop.jumps) + ")");
  expect(!hop.clipped, "low fence hop does not clip");
  expect(hop.arrived || hop.end.x > 30.f, "character gets past the low fence");
  std::cout << "low arrived=" << hop.arrived << " jumps=" << hop.jumps
            << " end=" << hop.end.x << "," << hop.end.y << "\n";

  fs::remove_all(root);
  if (gFails) {
    std::cerr << gFails << " vmap obstacle checks failed\n";
    return 1;
  }
  std::cout << "PASS: vmap fence raycast, detour, and spanning low hop\n";
  return 0;
}
