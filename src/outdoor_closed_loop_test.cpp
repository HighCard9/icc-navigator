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
// Closed-loop outdoor driving test. 50 ms ticks, delayed input, 7 yd/s, 3.14 rad/s.
// Mesh: 90-degree corridor bends, circular trunk cutouts, and a ~1 yd pinch.
#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"
#include "motion_controller.h"
#include "movement.h"
#include "navigation.h"
#include "wasd_steering.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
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

struct Trunk {
  float x, y, r;
};

static bool inTrunk(float x, float y, const std::vector<Trunk> &trunks,
                    float pad = 0.05f) {
  for (auto t : trunks)
    if (std::hypot(x - t.x, y - t.y) < t.r + pad)
      return true;
  return false;
}

static ClientState character(Position p = {}) {
  ClientState s;
  s.valid = true;
  s.health = s.maxHealth = 100;
  s.guid = 77;
  s.position = p;
  s.facing = 0;
  return s;
}

static void writeCourse(const fs::path &dir, const std::vector<Trunk> &trunks) {
  fs::create_directories(dir);
  const int nx = 52, ny = 40;
  std::vector<unsigned short> verts, polys, flags;
  std::vector<unsigned char> areas;
  std::map<std::pair<int, int>, int> cells;
  auto walkable = [&](int x, int z) {
    float cx = x + 0.5f, cy = z + 0.5f;
    if (inTrunk(cx, cy, trunks, 0.f))
      return false;
    // East hall, north hall, east hall. Width ~6 yd except a 1 yd pinch.
    bool h1 = cx >= 2 && cx <= 30 && cy >= 6 && cy <= 12;
    bool v = cx >= 24 && cx <= 30 && cy >= 6 && cy <= 34;
    bool h2 = cx >= 24 && cx <= 50 && cy >= 28 && cy <= 34;
    if (h2 && cx >= 36 && cx <= 40)
      h2 = cy >= 30.5f && cy <= 31.5f; // ~1 yd pinch
    return h1 || v || h2;
  };
  for (int z = 0; z < ny; ++z)
    for (int x = 0; x < nx; ++x)
      if (walkable(x, z))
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
  if (!dtCreateNavMeshData(&p, &data, &size)) {
    std::cerr << "dtCreateNavMeshData failed\n";
    std::abort();
  }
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

enum class Mode { Wasd, Mouse };

struct SimOut {
  bool arrived = false, clipped = false;
  int replans = 0, offRoute = 0, reversals = 0, jumps = 0, unstickStarts = 0;
  int corners = 4; // two 90-degree hall bends plus pinch entry/exit
  Position end{};
  std::string stop;
};

static SimOut simulateController(Navigation &nav, Position start, Position goal,
                                 Mode mode, const std::vector<Trunk> &trunks,
                                 float startFacing, int blockUntilMs,
                                 int secondBlockAtMs) {
  SimOut out;
  auto route = nav.route(start, goal);
  if (!route.complete) {
    out.stop = route.message;
    return out;
  }
  auto s = character(route.points.front());
  s.facing = startFacing;
  MotionController motion;
  motion.setOutdoor(true);
  motion.setKeyboardTurns(mode == Mode::Wasd);
  motion.begin(route.points, s, 0);
  WasdSteering wasd;
  wasd.reset(s.facing, 0);
  MouseSteering mouse;
  mouse.reset(s.facing, 0.006f, true);
  struct Pending {
    bool w = false, a = false, d = false;
    int px = 0;
    bool fwd = false;
  };
  std::deque<Pending> delay;
  int lastTurn = 0;
  const int tick = 50;
  const float speed = 7.f, turnRate = 3.14159265f;
  uint64_t lastReplan = 0;
  for (uint64_t now = tick; now < 50000; now += tick) {
    auto d = motion.step(s, now, &nav);
    if (d.replan) {
      if (d.replanReason.find("left the planned") != std::string::npos)
        ++out.offRoute;
      if (now - lastReplan >= 400) {
        auto next = nav.route(s.position, goal);
        if (next.complete) {
          motion.replace(next.points, s, now);
          ++out.replans;
          lastReplan = now;
          d = motion.step(s, now, &nav);
        }
      }
    }
    if (!d.stopReason.empty()) {
      out.stop = d.stopReason;
      out.end = s.position;
      return out;
    }
    if (d.arrived) {
      out.arrived = true;
      out.end = s.position;
      return out;
    }
    if (d.jump)
      ++out.jumps;
    if (d.jump || d.forwardGate == "unstick sidestep" ||
        d.replanReason.find("Unstick: no safe") != std::string::npos)
      ++out.unstickStarts;
    bool forward = d.forward;
    float herr = d.headingError;
    int px = 0;
    if (mode == Mode::Mouse) {
      px = mouse.step(s.facing, herr, d.turn != 0, now);
      if (mouse.blocksForward())
        forward = false;
    }
    Pending cmd;
    if (mode == Mode::Wasd) {
      auto keys = wasd.step(s.facing, herr, forward, false, now);
      cmd.w = keys.w;
      cmd.a = keys.a;
      cmd.d = keys.d;
      int dir = keys.a ? 1 : keys.d ? -1 : 0;
      if (dir && lastTurn && dir != lastTurn)
        ++out.reversals;
      if (dir)
        lastTurn = dir;
    } else {
      cmd.px = px;
      cmd.fwd = forward;
    }
    delay.push_back(cmd);
    Pending ap{};
    if (delay.size() > 1) {
      ap = delay.front();
      delay.pop_front();
    }
    const bool injected =
        (blockUntilMs > 0 && int(now) < blockUntilMs) ||
        (secondBlockAtMs > 0 && int(now) >= secondBlockAtMs &&
         int(now) < secondBlockAtMs + 1800);
    auto tryMove = [&](Position next) {
      if (injected)
        return;
      if (nav.walkableSegment(s.position, next) && nav.onGround(next) &&
          !inTrunk(next.x, next.y, trunks, 0.f))
        s.position = next;
    };
    if (mode == Mode::Wasd) {
      if (ap.a)
        s.facing = RouteFollower::angle(s.facing + turnRate * 0.05f);
      if (ap.d)
        s.facing = RouteFollower::angle(s.facing - turnRate * 0.05f);
      if (ap.w)
        tryMove({s.position.x + speed * 0.05f * std::cos(s.facing),
                 s.position.y + speed * 0.05f * std::sin(s.facing), 0});
    } else {
      s.facing = RouteFollower::angle(s.facing - ap.px * 0.006f);
      if (ap.fwd)
        tryMove({s.position.x + speed * 0.05f * std::cos(s.facing),
                 s.position.y + speed * 0.05f * std::sin(s.facing), 0});
    }
    if (!nav.onGround(s.position) || inTrunk(s.position.x, s.position.y, trunks))
      out.clipped = true;
  }
  out.end = s.position;
  out.stop = "sim timeout";
  return out;
}

int main() {
  auto root = fs::temp_directory_path() /
              ("icc-closed-loop-" +
               std::to_string(std::chrono::steady_clock::now()
                                  .time_since_epoch()
                                  .count()));
  std::vector<Trunk> trunks{{27.2f, 10.6f, 1.15f}, {27.2f, 29.4f, 1.15f},
                            {16.f, 8.2f, 1.05f}};
  writeCourse(root, trunks);
  Navigation nav;
  std::string error;
  if (!nav.load(root, error, 0)) {
    std::cerr << error << "\n";
    return 1;
  }
  Position start{4.5f, 9.f, 0}, goal{47.f, 31.f, 0};
  auto planned = nav.route(start, goal);
  expect(planned.complete, "synthetic outdoor route exists: " + planned.message);

  for (Mode mode : {Mode::Wasd, Mode::Mouse}) {
    auto r = simulateController(nav, start, goal, mode, trunks, 0.f, 0, 0);
    const char *name = mode == Mode::Wasd ? "WASD" : "mouse";
    expect(r.arrived, std::string(name) + " completes the outdoor route");
    expect(!r.clipped, std::string(name) + " does not clip trunk cutouts");
    expect(r.jumps == 0, std::string(name) +
                             " does not jump on a clean route with corners (got " +
                             std::to_string(r.jumps) + ")");
    expect(r.offRoute == 0,
           std::string(name) + " has no spurious off-route replans (got " +
               std::to_string(r.offRoute) + ")");
    if (mode == Mode::Wasd)
      expect(r.reversals <= r.corners,
             "WASD A/D reversals <= 1 per corner (got " +
                 std::to_string(r.reversals) + ")");
    std::cout << name << " arrived=" << r.arrived << " clipped=" << r.clipped
              << " replans=" << r.replans << " off=" << r.offRoute
              << " rev=" << r.reversals << " end=" << r.end.x << "," << r.end.y
              << " stop=" << r.stop << "\n";
  }

  // Replan while facing 180 degrees away must keep the upcoming corner.
  {
    MotionController motion;
    auto s = character({10.2f, 9.f, 0});
    s.facing = 3.14159265f;
    motion.setOutdoor(true);
    motion.begin({{10.2f, 9.f, 0}, {18.f, 9.f, 0}, {27.f, 9.f, 0},
                  {27.f, 20.f, 0}, {27.f, 31.f, 0}},
                 s, 0);
    motion.replace({{10.2f, 9.f, 0}, {18.f, 9.f, 0}, {27.f, 9.f, 0},
                    {27.f, 20.f, 0}, {27.f, 31.f, 0}},
                   s, 50);
    expect(motion.waypoint() <= 2,
           "180-degree replan does not skip the upcoming corner (waypoint " +
               std::to_string(motion.waypoint()) + ")");
  }

  // Separate snags without a confirmed obstacle must use ground recovery.
  {
    auto r = simulateController(nav, start, goal, Mode::Wasd, trunks, 0.f, 2200,
                                9000);
    expect(r.jumps == 0, "no blind jumps on two separate snags (got " +
                             std::to_string(r.jumps) + ")");
    expect(r.unstickStarts >= 2,
           "unstick starts on two separate snags (got " +
               std::to_string(r.unstickStarts) + ")");
    expect(r.arrived, "route still completes after repeated unstick");
    std::cout << "snags jumps=" << r.jumps << " unstickStarts=" << r.unstickStarts
              << " arrived=" << r.arrived << " stop=" << r.stop << "\n";
  }

  // Turning in place must not jump, even if the start heading is reversed.
  {
    auto r = simulateController(nav, start, goal, Mode::Wasd, trunks, 3.14159265f,
                                0, 0);
    expect(r.jumps == 0, "no jumps while turning in place (got " +
                             std::to_string(r.jumps) + ")");
    expect(r.arrived, "route still completes after the initial in-place turn");
  }

  // A slow-to-turn corner withholds W; that is not a jump stall.
  {
    MotionController motion;
    auto s = character({26.2f, 9.4f, 0});
    s.facing = 0.f;
    motion.setOutdoor(true);
    motion.setKeyboardTurns(true);
    auto plannedCorner = nav.route({26.2f, 9.4f, 0}, {27.f, 31.f, 0});
    expect(plannedCorner.complete, "corner route exists for slow-turn check");
    motion.begin(plannedCorner.points, s, 0);
    int jumps = 0;
    for (uint64_t now = 50; now <= 1600; now += 50) {
      auto d = motion.step(s, now, &nav);
      if (d.jump)
        ++jumps;
      // Slow turn: facing barely changes, W stays withheld by heading error.
      s.facing = RouteFollower::angle(s.facing + 0.01f);
    }
    expect(jumps == 0, "no jumps at a slow-to-turn corner (got " +
                           std::to_string(jumps) + ")");
  }

  // A frozen position alone does not establish a jumpable obstacle.
  {
    MotionController motion;
    auto s = character({8.f, 9.f, 0});
    s.facing = 0.f;
    motion.setOutdoor(true);
    motion.setKeyboardTurns(true);
    motion.begin({{8.f, 9.f, 0}, {22.f, 9.f, 0}}, s, 0);
    int jumps = 0;
    bool sawForward = false;
    for (uint64_t now = 50; now <= 2200; now += 50) {
      auto d = motion.step(s, now, &nav);
      if (d.forward)
        sawForward = true;
      if (d.jump)
        ++jumps;
    }
    expect(sawForward, "blocked character was allowed to hold W");
    expect(jumps == 0, "no jump without a confirmed obstacle (got " +
                           std::to_string(jumps) + ")");
  }

  // A blocked shortcut can still follow the visible part of a route. A
  // fully blocked corridor must withhold movement and request a new path.
  {
    MotionController motion;
    auto s = character({8.f, 9.f, 0});
    motion.setOutdoor(true);
    motion.begin({s.position, {22.f, 9.f, 0}}, s, 0);
    motion.setTerrainClear([](Position, Position b) { return b.x <= 9.2f; });
    auto shortStep = motion.step(s, 50, &nav);
    expect(shortStep.aimSet && shortStep.aim.x <= 9.2f && shortStep.forward,
           "terrain veto shortens the ground lookahead");
    motion.setTerrainClear([](Position, Position) { return false; });
    auto blocked = motion.step(s, 100, &nav);
    expect(blocked.replan && blocked.corridorBlocked && !blocked.forward && !blocked.jump &&
               blocked.forwardGate == "blocked ground corridor",
           "no ground chord holds W and requests a replan");
  }

  // Wide sections keep ~1.25 yd clearance even though a ~1 yd pinch exists.
  {
    float wideMin = 99.f, pinchMin = 99.f;
    for (size_t i = 1; i < planned.points.size(); ++i) {
      auto a = planned.points[i - 1], b = planned.points[i];
      int n = std::max(
          1, int(std::ceil(RouteFollower::horizontal(a, b) / 0.25f)));
      for (int j = 0; j <= n; ++j) {
        float t = float(j) / n;
        Position p{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, 0};
        float c = nav.wallClearance(p);
        if (p.x >= 36.f && p.x <= 40.f)
          pinchMin = std::min(pinchMin, c);
        else if (p.x < 22.f || p.x > 42.f)
          wideMin = std::min(wideMin, c);
      }
    }
    expect(wideMin >= 1.0f,
           "wide sections keep clearance despite a pinch (min " +
               std::to_string(wideMin) + ")");
    expect(pinchMin < wideMin,
           "pinch is allowed to narrow locally (pinch " +
               std::to_string(pinchMin) + ", wide " + std::to_string(wideMin) +
               ")");
    std::cout << "clearance wideMin=" << wideMin << " pinchMin=" << pinchMin
              << " msg=" << planned.message << "\n";
  }

  fs::remove_all(root);

  // Alternating 80 / 900 yd prepare must not evict active corridor tiles.
  {
    auto tiles = fs::temp_directory_path() /
                 ("icc-closed-loop-tiles-" +
                  std::to_string(std::chrono::steady_clock::now()
                                     .time_since_epoch()
                                     .count()));
    fs::create_directories(tiles);
    dtNavMeshParams config{};
    config.tileWidth = config.tileHeight = 20;
    config.maxTiles = 300;
    config.maxPolys = 256;
    std::ofstream(tiles / "001.mmap", std::ios::binary)
        .write(reinterpret_cast<char *>(&config), sizeof(config));
    for (int tileX = 0; tileX < 16; ++tileX)
      for (int tileY = 0; tileY < 16; ++tileY) {
        const float originX = float(tileY * 20);
        const float originY = float(tileX * 20);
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
          unsigned short v[] = {
              static_cast<unsigned short>(z * 11 + x),
              static_cast<unsigned short>((z + 1) * 11 + x),
              static_cast<unsigned short>((z + 1) * 11 + x + 1),
              static_cast<unsigned short>(z * 11 + x + 1)};
          std::pair<int, int> neighbors[] = {
              {x - 1, z}, {x, z + 1}, {x + 1, z}, {x, z - 1}};
          for (int k = 0; k < 4; ++k) {
            polys[id * 8 + k] = v[k];
            if (cells.count(neighbors[k]))
              polys[id * 8 + 4 + k] = cells.at(neighbors[k]);
            else if (k == 0 && x == 0 && tileX > 0)
              polys[id * 8 + 4 + k] = 0x8000 | 0;
            else if (k == 1 && z == 9 && tileY + 1 < 16)
              polys[id * 8 + 4 + k] = 0x8000 | 1;
            else if (k == 2 && x == 9 && tileX + 1 < 16)
              polys[id * 8 + 4 + k] = 0x8000 | 2;
            else if (k == 3 && z == 0 && tileY > 0)
              polys[id * 8 + 4 + k] = 0x8000 | 3;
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
        p.walkableClimb = 1;
        p.buildBvTree = true;
        p.tileX = tileX;
        p.tileY = tileY;
        unsigned char *data = nullptr;
        int size = 0;
        if (!dtCreateNavMeshData(&p, &data, &size))
          std::abort();
        char name[32];
        std::snprintf(name, sizeof(name), "001%02d%02d.mmtile", tileY, tileX);
        uint32_t header[] = {0x4d4d4150, DT_NAVMESH_VERSION, 5, uint32_t(size),
                             0};
        std::ofstream file(tiles / name, std::ios::binary);
        file.write(reinterpret_cast<char *>(header), sizeof(header));
        file.write(reinterpret_cast<char *>(data), size);
        dtFree(data);
      }
    Navigation grid;
    if (!grid.load(tiles, error, 1)) {
      expect(false, "tile grid loads: " + error);
    } else {
      Position a{10, 10, 0}, b{300, 10, 0};
      grid.prepareCorridor(a, b, 40.f);
      grid.prepare(a, 900.f);
      int afterRoute = grid.tileCount();
      Position farBefore = b;
      const bool farLoadedBefore =
          grid.walkableSegment({298.f, 10.f, 0.f}, {300.f, 10.f, 0.f});
      grid.prepare(a, 80.f);
      int afterPrepare = grid.tileCount();
      expect(afterRoute > 192, "lazy grid loaded enough tiles to enable trim");
      expect(farLoadedBefore, "far corridor is walkable after the corridor load");
      expect(grid.walkableSegment({298.f, 10.f, 0.f}, {300.f, 10.f, 0.f}),
             "far corridor tile remains loaded after prepare(80)");
      expect(afterPrepare >= 120,
             "prepare(80) keeps the active corridor tiles (loaded " +
                 std::to_string(afterPrepare) + ")");
      std::cout << "tiles after corridor=" << afterRoute
                << " after prepare80=" << afterPrepare << "\n";
    }
    fs::remove_all(tiles);
  }

  // Hill crest: densified offsets must snap to ground instead of failing the
  // clearance pass because linear Z missed the mesh.
  {
    auto hill = fs::temp_directory_path() /
                ("icc-closed-loop-hill-" +
                 std::to_string(std::chrono::steady_clock::now()
                                    .time_since_epoch()
                                    .count()));
    fs::create_directories(hill);
    std::vector<unsigned short> verts, polys, flags;
    std::vector<unsigned char> areas;
    std::map<std::pair<int, int>, int> cells;
    for (int z = 0; z < 10; ++z)
      for (int x = 0; x < 10; ++x)
        cells[{x, z}] = int(cells.size());
    for (int z = 0; z <= 10; ++z)
      for (int x = 0; x <= 10; ++x) {
        verts.push_back(static_cast<unsigned short>(x * 2));
        verts.push_back(static_cast<unsigned short>(x * 2));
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
    p.bmax[0] = 20;
    p.bmax[1] = 22;
    p.bmax[2] = 20;
    p.cs = p.ch = 1;
    p.walkableHeight = 2;
    p.walkableClimb = 4;
    p.buildBvTree = true;
    unsigned char *data = nullptr;
    int size = 0;
    if (!dtCreateNavMeshData(&p, &data, &size))
      std::abort();
    dtNavMeshParams config{};
    config.tileWidth = config.tileHeight = 20;
    config.maxTiles = 1;
    config.maxPolys = 256;
    std::ofstream(hill / "000.mmap", std::ios::binary)
        .write(reinterpret_cast<char *>(&config), sizeof(config));
    uint32_t header[] = {0x4d4d4150, DT_NAVMESH_VERSION, 5, uint32_t(size), 0};
    std::ofstream file(hill / "0000000.mmtile", std::ios::binary);
    file.write(reinterpret_cast<char *>(header), sizeof(header));
    file.write(reinterpret_cast<char *>(data), size);
    dtFree(data);
    Navigation ramp;
    if (!ramp.load(hill, error, 0)) {
      expect(false, "hill mesh loads: " + error);
    } else {
      auto uphill = ramp.route({8.f, 4.f, 4.f}, {8.f, 16.f, 16.f});
      expect(uphill.complete, "hill-crest route stays complete: " + uphill.message);
      expect(uphill.message.find("1.25-yard") != std::string::npos,
             "hill-crest route keeps the 1.25-yard clearance pass");
    }
    fs::remove_all(hill);
  }

  if (gFails) {
    std::cerr << gFails << " closed-loop checks failed\n";
    return 1;
  }
  std::cout << "PASS: outdoor closed-loop 50 ms driving, both steering modes\n";
  return 0;
}
