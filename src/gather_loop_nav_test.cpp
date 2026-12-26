// Gather patrol must follow a Detour-routed closed loop, not straight hops
// between hand-drawn points. Also checks unloaded multi-tile legs.
#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"
#include "gather.h"
#include "motion_controller.h"
#include "navigation.h"
#include "routed_patrol.h"
#include "wasd_steering.h"
#include <chrono>
#include <cmath>
#include <cstdio>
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

static void writeTile(const fs::path &dir, int mapId, int tileX, int tileY,
                      float originX, float originY,
                      const std::vector<Trunk> &trunks, int tilesX,
                      int tilesY) {
  const int n = 10;
  std::vector<unsigned short> verts, polys, flags;
  std::vector<unsigned char> areas;
  std::map<std::pair<int, int>, int> cells;
  for (int z = 0; z < n; ++z)
    for (int x = 0; x < n; ++x) {
      float wx = originX + (x + 0.5f) * 2.f;
      float wy = originY + (z + 0.5f) * 2.f;
      if (!inTrunk(wx, wy, trunks, 4.4f))
        cells[{x, z}] = int(cells.size());
    }
  for (int z = 0; z <= n; ++z)
    for (int x = 0; x <= n; ++x) {
      verts.push_back(static_cast<unsigned short>(x * 2));
      verts.push_back(0);
      verts.push_back(static_cast<unsigned short>(z * 2));
    }
  polys.resize(cells.size() * 8, 0xffff);
  for (const auto &entry : cells) {
    int x = entry.first.first, z = entry.first.second, id = entry.second;
    unsigned short v[] = {static_cast<unsigned short>(z * (n + 1) + x),
                          static_cast<unsigned short>((z + 1) * (n + 1) + x),
                          static_cast<unsigned short>((z + 1) * (n + 1) + x + 1),
                          static_cast<unsigned short>(z * (n + 1) + x + 1)};
    std::pair<int, int> neighbors[] = {
        {x - 1, z}, {x, z + 1}, {x + 1, z}, {x, z - 1}};
    for (int k = 0; k < 4; ++k) {
      polys[id * 8 + k] = v[k];
      if (cells.count(neighbors[k]))
        polys[id * 8 + 4 + k] = cells.at(neighbors[k]);
      else if (k == 0 && x == 0 && tileX > 0)
        polys[id * 8 + 4 + k] = 0x8000 | 0;
      else if (k == 1 && z == n - 1 && tileY + 1 < tilesY)
        polys[id * 8 + 4 + k] = 0x8000 | 1;
      else if (k == 2 && x == n - 1 && tileX + 1 < tilesX)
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
  std::snprintf(name, sizeof(name), "%03d%02d%02d.mmtile", mapId, tileY, tileX);
  uint32_t header[] = {0x4d4d4150, DT_NAVMESH_VERSION, 5, uint32_t(size), 0};
  std::ofstream file(dir / name, std::ios::binary);
  file.write(reinterpret_cast<char *>(header), sizeof(header));
  file.write(reinterpret_cast<char *>(data), size);
  dtFree(data);
}

static void writeGrid(const fs::path &dir, int mapId, int tilesX, int tilesY,
                      const std::vector<Trunk> &trunks) {
  fs::create_directories(dir);
  dtNavMeshParams config{};
  config.tileWidth = config.tileHeight = 20;
  config.maxTiles = tilesX * tilesY + 4;
  config.maxPolys = 256;
  char mmap[16];
  std::snprintf(mmap, sizeof(mmap), "%03d.mmap", mapId);
  std::ofstream(dir / mmap, std::ios::binary)
      .write(reinterpret_cast<char *>(&config), sizeof(config));
  for (int tileX = 0; tileX < tilesX; ++tileX)
    for (int tileY = 0; tileY < tilesY; ++tileY)
      writeTile(dir, mapId, tileX, tileY, float(tileY * 20), float(tileX * 20),
                trunks, tilesX, tilesY);
}

static ClientState character(Position p) {
  ClientState s;
  s.valid = true;
  s.health = s.maxHealth = 100;
  s.guid = 9;
  s.position = p;
  s.facing = 0;
  return s;
}

static bool pathHitsTrunk(const std::vector<Position> &pts,
                          const std::vector<Trunk> &trunks) {
  for (size_t i = 1; i < pts.size(); ++i) {
    auto a = pts[i - 1], b = pts[i];
    int n = std::max(1, int(std::ceil(std::hypot(b.x - a.x, b.y - a.y) / 0.4f)));
    for (int k = 0; k <= n; ++k) {
      float t = float(k) / n;
      if (inTrunk(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, trunks, 0.f))
        return true;
    }
  }
  return false;
}

int main() {
  auto root = fs::temp_directory_path() /
              ("icc-gather-loop-" +
               std::to_string(std::chrono::steady_clock::now()
                                  .time_since_epoch()
                                  .count()));

  // Unloaded multi-tile gather leg must plan the full route.
  {
    auto dir = root / "tiles";
    writeGrid(dir, 1, 2, 8, {});
    Navigation nav;
    std::string error;
    if (!nav.load(dir, error, 1)) {
      expect(false, "lazy multi-tile map loads: " + error);
    } else {
      expect(nav.lazy() && nav.tileCount() == 0,
             "tiles start unloaded on the lazy continent map");
      Position start{4, 6, 0}, goal{140, 10, 0};
      auto leg = nav.route(start, goal);
      expect(leg.complete && !leg.partial,
             "unloaded multi-tile leg plans a complete route: " + leg.message);
      expect(leg.distance > 120.f,
             "full-length route is planned rather than a short partial (got " +
                 std::to_string(leg.distance) + ")");
      expect(leg.endToGoal < 8.f, "route ends near the requested goal");
      expect(leg.tilesNeeded >= 6, "corridor spans several tiles");
      expect(leg.tilesLoadedAlongCorridor >= 6,
             "needed corridor tiles were loaded before planning");
      std::cout << "multitile dist=" << leg.distance
                << " verts=" << leg.vertexCount
                << " tiles=" << leg.tilesLoadedAlongCorridor << "/"
                << leg.tilesNeeded << " partial=" << leg.partial << "\n";
    }
  }

  std::vector<Trunk> trunks{{60.f, 24.f, 3.2f}, {96.f, 40.f, 3.2f},
                            {60.f, 56.f, 3.2f}, {24.f, 40.f, 3.2f}};
  auto field = root / "field";
  writeGrid(field, 1, 8, 6, trunks);
  Navigation nav;
  std::string error;
  if (!nav.load(field, error, 1)) {
    std::cerr << error << "\n";
    return 1;
  }

  PatrolLoop drawn;
  drawn.setPoints({{24.f, 24.f, 0.f},
                   {96.f, 24.f, 0.f},
                   {96.f, 56.f, 0.f},
                   {24.f, 56.f, 0.f}});
  expect(drawn.closed(), "hand-drawn patrol loop is closed");
  std::vector<Position> drawnLine;
  for (int i = 0; i <= 80; ++i)
    drawnLine.push_back(drawn.pointAt(drawn.length() * float(i) / 80.f));
  expect(pathHitsTrunk(drawnLine, trunks),
         "straight segments between drawn points cross tree cutouts");

  auto planned = planRoutedPatrol(nav, drawn);
  expect(planned.complete, "routed patrol loop plans: " + planned.message);
  expect(planned.legs.size() == 4, "every drawn leg is routed");
  for (size_t i = 0; i < planned.legs.size(); ++i) {
    expect(planned.legs[i].complete && !planned.legs[i].partial,
           "leg " + std::to_string(i + 1) + " is a complete Detour path");
    expect(planned.legs[i].pathLength + 0.5f >= planned.legs[i].straight * 0.9f,
           "leg " + std::to_string(i + 1) + " is not a short partial hop");
  }
  expect(!pathHitsTrunk(planned.routed.points(), trunks),
         "routed loop avoids tree cutouts");
  expect(planned.routedLength > 180.f, "routed loop keeps a full lap length");

  auto slice = sliceLoopForward(planned.routed, {24.f, 26.f, 0.f});
  expect(slice.size() > 8, "patrol slice uses the routed polyline");
  expect(!pathHitsTrunk(slice, trunks), "patrol slice stays off tree cutouts");

  // Drive several laps, with one node detour and a full rejoin route.
  auto s = character(slice.front());
  MotionController motion;
  motion.setOutdoor(true);
  motion.setKeyboardTurns(true);
  motion.begin(slice, s, 0);
  WasdSteering wasd;
  wasd.reset(s.facing, 0);
  int laps = 0, jumps = 0, clips = 0;
  bool detoured = false, rejoined = false;
  Position node{60.f, 40.f, 0.f};
  const float speed = 7.f, turnRate = 3.14159265f;
  uint64_t now = 0;
  for (int step = 0; step < 12000 && laps < 3; ++step) {
    now += 50;
    if (!detoured && s.position.x > 86.f && s.position.y > 32.f &&
        s.position.y < 48.f) {
      auto toNode = nav.route(s.position, node);
      expect(toNode.complete && !pathHitsTrunk(toNode.points, trunks),
             "node detour is a full Detour route around trees");
      if (toNode.complete) {
        motion.begin(toNode.points, s, now);
        detoured = true;
      }
    }
    auto d = motion.step(s, now, &nav);
    if (d.jump)
      ++jumps;
    const bool onPatrol = !detoured || rejoined;
    if (onPatrol && d.replan) {
      Position back =
          nearestForwardLoopPoint(planned.routed, s.position, 0.f, 6.f);
      auto recover = nav.route(s.position, back);
      if (recover.complete && recover.points.size() >= 2)
        motion.begin(recover.points, s, now);
      d = motion.step(s, now, &nav);
    }
    if (d.arrived) {
      if (detoured && !rejoined) {
        Position back = nearestForwardLoopPoint(planned.routed, s.position, 0.f);
        auto rejoin = nav.route(s.position, back);
        expect(rejoin.complete && !pathHitsTrunk(rejoin.points, trunks),
               "rejoin uses a full Detour route onto the routed loop");
        if (rejoin.complete) {
          motion.begin(rejoin.points, s, now);
          rejoined = true;
        }
      } else {
        auto next = sliceLoopForward(planned.routed, s.position);
        motion.begin(next, s, now);
        ++laps;
      }
      continue;
    }
    auto keys = wasd.step(s.facing, d.headingError, d.forward, false, now);
    if (keys.a)
      s.facing = RouteFollower::angle(s.facing + turnRate * 0.05f);
    if (keys.d)
      s.facing = RouteFollower::angle(s.facing - turnRate * 0.05f);
    if (keys.w) {
      Position next{s.position.x + speed * 0.05f * std::cos(s.facing),
                    s.position.y + speed * 0.05f * std::sin(s.facing), 0};
      if (nav.walkableSegment(s.position, next) && nav.onGround(next) &&
          !inTrunk(next.x, next.y, trunks, 0.f))
        s.position = next;
    }
    if (inTrunk(s.position.x, s.position.y, trunks, 0.f) ||
        !nav.onGround(s.position))
      ++clips;
  }
  expect(laps >= 3, "character completes several routed laps (got " +
                        std::to_string(laps) + ")");
  expect(detoured && rejoined, "node detour and rejoin both ran");
  expect(clips == 0, "routed gather laps never clip trees or leave the mesh");
  expect(jumps == 0, "clean routed laps do not jump (got " +
                         std::to_string(jumps) + ")");
  std::cout << "laps=" << laps << " detour=" << detoured
            << " rejoin=" << rejoined << " clips=" << clips
            << " jumps=" << jumps << " end=" << s.position.x << ","
            << s.position.y << "\n";

  PatrolLoop farLoop;
  farLoop.setPoints({{-9546.f, 254.f, 0.f},
                     {-9500.f, 254.f, 0.f},
                     {-9500.f, 300.f, 0.f},
                     {-9546.f, 300.f, 0.f}});
  Position farPlayer{-8865.2f, 591.9f, 0.f};
  auto rawFar = sliceLoopForward(farLoop, farPlayer, 0.f);
  expect(!rawFar.empty() &&
             std::hypot(rawFar.front().x - farPlayer.x,
                        rawFar.front().y - farPlayer.y) > 100.f,
         "raw loop slice starts on the far-away loop");
  auto joinedFar = joinPatrolFromPlayer(farLoop, farPlayer, 0.f);
  expect(joinedFar.size() >= 2, "joined patrol route has an approach");
  expect(std::hypot(joinedFar.front().x - farPlayer.x,
                    joinedFar.front().y - farPlayer.y) < 0.2f,
         "joined patrol route starts at the player");
  auto farChar = character(farPlayer);
  farChar.facing = std::atan2(joinedFar[1].y - farPlayer.y,
                              joinedFar[1].x - farPlayer.x);
  MotionController farMotion;
  farMotion.setOutdoor(true);
  farMotion.setKeyboardTurns(true);
  farMotion.begin(joinedFar, farChar, 0);
  int leftRoute = 0;
  uint64_t farNow = 0;
  for (int i = 0; i < 40; ++i) {
    farNow += 50;
    auto step = farMotion.step(farChar, farNow, nullptr);
    if (step.replan &&
        step.replanReason.find("left the planned ground route") !=
            std::string::npos)
      ++leftRoute;
    if (!step.aimSet)
      expect(false, "patrol tick keeps a valid aim");
    farChar.position.x += 0.35f * std::cos(farChar.facing);
    farChar.position.y += 0.35f * std::sin(farChar.facing);
  }
  expect(true, "patrol ticks keep a valid aim");
  expect(leftRoute == 0,
         "far join does not fire false left-route replans (got " +
             std::to_string(leftRoute) + ")");

  auto pruned = prunePathZigzags({{0.f, 0.f, 0.f},
                                  {0.2f, 0.f, 0.f},
                                  {1.2f, 0.1f, 0.f},
                                  {1.3f, 1.4f, 0.f},
                                  {1.1f, 0.2f, 0.f},
                                  {4.f, 0.f, 0.f}});
  expect(pruned.size() >= 2 && pruned.size() < 6,
         "node approach zigzags and near-duplicates are pruned");

  fs::remove_all(root);
  if (gFails) {
    std::cerr << gFails << " gather-loop checks failed\n";
    return 1;
  }
  std::cout << "PASS: routed gather loop, multi-tile legs, node detours\n";
  return 0;
}
