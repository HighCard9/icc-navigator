#include "DetourNavMeshBuilder.h"
#include "forward_guard.h"
#include "movement.h"
#include "navigation.h"
#include "outdoor_lookahead.h"
#include "outdoor_recovery.h"
#include "wasd_steering.h"
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <vector>

ClientState character(Position p = {}) {
  ClientState s;
  s.valid = true;
  s.health = s.maxHealth = 100;
  s.guid = 77;
  s.position = p;
  s.facing = 0;
  return s;
}

bool chordHitsDisk(Position a, Position b, Position center, float radius) {
  const int samples =
      std::max(1, int(std::ceil(outdoorHorizontal(a, b) / 0.15f)));
  for (int i = 0; i <= samples; ++i) {
    const float t = float(i) / samples;
    Position p{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, 0};
    if (outdoorHorizontal(p, center) < radius)
      return true;
  }
  return false;
}

void writeTrunkMesh(const std::filesystem::path &dir, int mapId, float cell,
                    int cells, const std::vector<std::pair<int, int>> &holes) {
  std::filesystem::create_directories(dir);
  std::map<std::pair<int, int>, int> blocked;
  for (auto hole : holes)
    blocked[hole] = 1;
  std::vector<unsigned short> verts, polys, flags;
  std::vector<unsigned char> areas;
  std::map<std::pair<int, int>, int> open;
  for (int z = 0; z < cells; ++z)
    for (int x = 0; x < cells; ++x)
      if (!blocked.count({x, z}))
        open[{x, z}] = int(open.size());
  const int stride = cells + 1;
  for (int z = 0; z <= cells; ++z)
    for (int x = 0; x <= cells; ++x) {
      verts.push_back(static_cast<unsigned short>(x));
      verts.push_back(0);
      verts.push_back(static_cast<unsigned short>(z));
    }
  polys.resize(open.size() * 8, 0xffff);
  for (const auto &entry : open) {
    int x = entry.first.first, z = entry.first.second, id = entry.second;
    unsigned short v[] = {static_cast<unsigned short>(z * stride + x),
                          static_cast<unsigned short>((z + 1) * stride + x),
                          static_cast<unsigned short>((z + 1) * stride + x + 1),
                          static_cast<unsigned short>(z * stride + x + 1)};
    std::pair<int, int> neighbors[] = {
        {x - 1, z}, {x, z + 1}, {x + 1, z}, {x, z - 1}};
    for (int k = 0; k < 4; ++k) {
      polys[id * 8 + k] = v[k];
      if (open.count(neighbors[k]))
        polys[id * 8 + 4 + k] = static_cast<unsigned short>(open.at(neighbors[k]));
    }
  }
  flags.resize(open.size(), 1);
  areas.resize(open.size(), 0);
  dtNavMeshCreateParams p{};
  p.verts = verts.data();
  p.vertCount = int(verts.size() / 3);
  p.polys = polys.data();
  p.polyCount = int(open.size());
  p.nvp = 4;
  p.polyFlags = flags.data();
  p.polyAreas = areas.data();
  p.bmin[0] = 0;
  p.bmin[1] = 0;
  p.bmin[2] = 0;
  p.bmax[0] = cells * cell;
  p.bmax[1] = 2;
  p.bmax[2] = cells * cell;
  p.cs = p.ch = cell;
  p.walkableHeight = 2;
  p.walkableRadius = 0;
  p.walkableClimb = 1;
  p.buildBvTree = true;
  unsigned char *data = nullptr;
  int size = 0;
  assert(dtCreateNavMeshData(&p, &data, &size));
  dtNavMeshParams config{};
  config.tileWidth = config.tileHeight = cells * cell;
  config.maxTiles = 1;
  config.maxPolys = 4096;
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
  const Position trunk{3.1f, 1.55f, 0};
  const float trunkRadius = 1.15f;
  auto trunkClear = [&](Position a, Position b) {
    return !chordHitsDisk(a, b, trunk, trunkRadius);
  };

  // 1. Bend-shortening + mesh-clamped lookahead does not cut a chord across a
  // tree-trunk cutout. The unclamped 5-yard carrot would.
  {
    const std::vector<Position> detour{{0, 2, 0},
                                       {1.6f, 0, 0},
                                       {6.4f, 0, 0},
                                       {8.0f, 2, 0},
                                       {12.0f, 2, 0}};
    Position from{0.2f, 2.0f, 0};
    Position longCarrot = outdoorPointAlongRoute(from, detour, 1, 5.2f);
    assert(chordHitsDisk(from, longCarrot, trunk, trunkRadius));

    RouteFollower follower;
    auto s = character(from);
    s.facing = 0;
    follower.setLiveReplan(true);
    follower.setChordClear(trunkClear);
    follower.begin(detour, s, 0);
    auto pursuit = follower.pursuitTarget(from);
    assert(!chordHitsDisk(from, pursuit, trunk, trunkRadius));
    assert(pursuit.y < 1.25f);
    assert(outdoorHorizontal(from, pursuit) < 4.2f);

    auto straight = character({0.2f, 0, 0});
    RouteFollower gentle;
    gentle.setLiveReplan(true);
    gentle.begin({{0, 0, 0}, {4, 0.05f, 0}, {8, -0.04f, 0}, {16, 0, 0}},
                 straight, 0);
    auto far = gentle.pursuitTarget(straight.position);
    assert(far.x > 4.4f && far.x < 6.3f);
    auto step = gentle.step(straight, 50);
    assert(step.stopReason.empty() && step.forward);
    assert(std::abs(step.headingError) < 0.20f);
  }

  // 2. advancePastPassed keeps a <4 yd avoidance corner when the shortcut
  // chord fails clearance, and skips it when the chord is clear.
  {
    auto s = character({0, 0, 0});
    s.facing = 0;
    const std::vector<Position> corner{{0, 0, 0}, {2.2f, 1.8f, 0}, {7.0f, 0, 0}};
    assert(RouteFollower::horizontal(s.position, corner[1]) < 4.0f);
    assert(chordHitsDisk(s.position, corner[2], {3.4f, 0.9f, 0}, 1.2f));

    RouteFollower blocked;
    blocked.setLiveReplan(true);
    blocked.setChordClear([&](Position a, Position b) {
      return !chordHitsDisk(a, b, {3.4f, 0.9f, 0}, 1.2f);
    });
    blocked.replace(corner, s, 0);
    assert(blocked.waypoint() == 1);

    RouteFollower open;
    open.setLiveReplan(true);
    open.setChordClear([](Position, Position) { return true; });
    open.replace(corner, s, 0);
    assert(open.waypoint() >= 2);

    RouteFollower legacy;
    legacy.setLiveReplan(true);
    legacy.replace(corner, s, 0);
    assert(legacy.waypoint() >= 2);
  }

  auto root = std::filesystem::temp_directory_path() /
              ("icc-outdoor-trunk-" +
               std::to_string(std::chrono::steady_clock::now()
                                  .time_since_epoch()
                                  .count()));

  // 3. 0.35-yard clearance tier and lowClearance centerline flag.
  {
    // Mesh axes follow the existing fixtures: cell x is world Y, cell z is
    // world X. A full-width wall with a slit forces the corridor tiers.
    std::vector<std::pair<int, int>> gapHoles;
    for (int x = 16; x <= 23; ++x)
      for (int z = 0; z < 40; ++z)
        if (z < 18 || z > 19)
          gapHoles.push_back({x, z});
    writeTrunkMesh(root / "gap", 0, 0.5f, 40, gapHoles);
    Navigation nav;
    std::string error;
    assert(nav.load(root / "gap", error, 0));
    auto tight = nav.route({9.25f, 4.0f, 0}, {9.25f, 16.0f, 0});
    if (!tight.complete)
      std::cerr << tight.message << '\n';
    assert(tight.complete);
    assert(!tight.lowClearance);
    assert(tight.message.find("0.35-yard") != std::string::npos);

    // A 0.25-yard slit cannot hold even 0.35 yd offset, so the checked
    // centerline fallback sets lowClearance.
    std::vector<std::pair<int, int>> slitHoles;
    for (int x = 32; x <= 47; ++x)
      for (int z = 0; z < 80; ++z)
        if (z != 39)
          slitHoles.push_back({x, z});
    writeTrunkMesh(root / "slit", 0, 0.25f, 80, slitHoles);
    assert(nav.load(root / "slit", error, 0));
    auto slit = nav.route({9.875f, 4.0f, 0}, {9.875f, 16.0f, 0});
    if (!slit.complete)
      std::cerr << slit.message << '\n';
    assert(slit.complete);
    if (!slit.lowClearance)
      std::cerr << "slit route: " << slit.message << '\n';
    assert(slit.lowClearance);
    assert(!slit.points.empty());
    // Centerline fallback keeps Detour's string-pulled waypoints. A seam
    // graze must not wipe the route and freeze Patrol in open grass.
    assert(slit.points.size() >= 2);

    // Open outdoor ground still prefers the wider corridor and is not flagged.
    writeTrunkMesh(root / "open", 0, 1.0f, 20, {});
    assert(nav.load(root / "open", error, 0));
    auto open = nav.route({3, 3, 0}, {16, 16, 0});
    assert(open.complete && !open.lowClearance);
  }

  // 4. Background WASD keeps W on gentle turns and respects braking on sharp
  // or blocked obstacle turns.
  {
    RouteFollower follower;
    auto s = character({0, 0, 0});
    s.facing = 0.18f;
    follower.setLiveReplan(true);
    follower.begin({{0, 0, 0}, {8, 0.4f, 0}, {16, 1.0f, 0}}, s, 0);
    MotionDecision gentle = follower.step(s, 50);
    assert(gentle.stopReason.empty());
    assert(std::abs(gentle.headingError) < 0.45f);
    assert(gentle.forward);
    assert(backgroundWasdForward(gentle.forward, false));
    auto keys = WasdSteering();
    keys.reset(s.facing, 0);
    auto held = keys.step(s.facing, gentle.headingError,
                          backgroundWasdForward(gentle.forward, false), false,
                          50);
    assert(held.w);

    RouteFollower sharp;
    auto turn = character({4.0f, 0, 0});
    turn.facing = 0;
    sharp.setLiveReplan(true);
    sharp.begin({{0, 0, 0}, {4, 0, 0}, {4, 8, 0}, {4, 16, 0}}, turn, 0);
    MotionDecision brake{};
    for (uint64_t t = 50; t <= 200; t += 50)
      brake = sharp.step(turn, t);
    assert(brake.stopReason.empty());
    assert(std::abs(brake.headingError) > 0.72f);
    assert(!brake.forward);
    assert(!backgroundWasdForward(brake.forward, false));
    keys.reset(turn.facing, 0);
    auto pivoted = keys.step(turn.facing, brake.headingError,
                             backgroundWasdForward(brake.forward, false), false,
                             50);
    assert(!pivoted.w);

    assert(!backgroundWasdForward(true, true));
  }

  // 5. Aim-directed forward probe catches cutouts while turning and does not
  // block outdoorUnstick.
  {
    Position from{0.4f, 2.0f, 0};
    Position aim{4.2f, 0.2f, 0};
    const float facing = 0; // raw facing still points +X, along the old 1.1 yd probe
    Position oldAhead{from.x + 1.1f * std::cos(facing),
                      from.y + 1.1f * std::sin(facing), from.z};
    Position directed = aimDirectedProbe(from, aim, facing, 3.0f);
    assert(!chordHitsDisk(from, oldAhead, trunk, trunkRadius));
    assert(chordHitsDisk(from, directed, trunk, trunkRadius));
    assert(outdoorHorizontal(from, directed) > 2.6f);

    ForwardGuard guard;
    const float turningError = 0.85f;
    assert(!guard.shouldStop(true, turningError, true));
    assert(!guard.shouldStop(true, turningError, true));
    assert(!guard.shouldStop(true, turningError, true));
    assert(!guard.shouldStop(true, turningError, true));
    assert(guard.shouldStop(true, turningError, true));

    OutdoorUnstick unstick;
    unstick.kick(1000);
    assert(unstick.active());
    bool forward = true;
    const bool blocked = true;
    if (blocked && !outdoorUnstickClearsForwardBlock(unstick.active()))
      forward = false;
    assert(forward);
    float error = 0;
    bool unstickForward = true;
    assert(unstick.step(from, facing, true, 1100, error, unstickForward));
    assert(unstickForward);
  }

  std::filesystem::remove_all(root);
  std::cout << "PASS: trunk chord clamp, clearance-checked waypoint skip, "
               "0.35-yard tier/lowClearance, Background WASD braking, "
               "aim-directed probe with unstick bypass\n";
}
