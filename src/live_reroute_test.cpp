#include "DetourNavMeshBuilder.h"
#include "forward_guard.h"
#include "live_reroute.h"
#include "motion_controller.h"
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

ClientState character(Position p = {}) {
  ClientState s;
  s.valid = true;
  s.health = s.maxHealth = 100;
  s.guid = 77;
  s.position = p;
  s.facing = 0;
  return s;
}

void writeRamp(const std::filesystem::path &dir, int mapId) {
  std::filesystem::create_directories(dir);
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
  // Off-route recovery requests a live replan instead of hard-stopping.
  {
    RouteFollower follower;
    auto s = character({0, 0, 0});
    follower.setLiveReplan(true);
    follower.begin({{0, 0, 0}, {20, 0, 0}}, s, 0);
    s.position.x = 1.2f;
    auto moving = follower.step(s, 50);
    assert(moving.stopReason.empty() && moving.forward);
    s.position = {2.0f, 6.0f, 0};
    auto slipped = follower.step(s, 100);
    assert(slipped.replan && slipped.stopReason.empty() && follower.active());
    follower.replace({{2.0f, 6.0f, 0}, {20, 0, 0}}, s, 150);
    auto resumed = follower.step(s, 200);
    assert(resumed.stopReason.empty() && !resumed.replan);
  }

  // Hill/ledge Z-drop also requests a live replan.
  {
    RouteFollower follower;
    auto s = character({4, 0, 8});
    follower.setLiveReplan(true);
    follower.begin({{4, 0, 8}, {16, 0, 8}}, s, 0);
    s.position.x = 5.2f;
    assert(follower.step(s, 50).stopReason.empty());
    s.position.z = 5.2f;
    auto dropped = follower.step(s, 100);
    assert(dropped.replan && dropped.replanReason.find("Height") != std::string::npos);
    assert(follower.active());
  }

  // Without live replan, the same slip still hard-stops.
  {
    RouteFollower follower;
    auto s = character({0, 0, 0});
    follower.begin({{0, 0, 0}, {20, 0, 0}}, s, 0);
    s.position = {1.2f, 0, 0};
    assert(follower.step(s, 50).stopReason.empty());
    s.position = {2.0f, 6.0f, 0};
    auto stopped = follower.step(s, 100);
    assert(!stopped.stopReason.empty() && !stopped.replan);
  }

  // Replacing waypoints keeps W when the new heading is still aligned and
  // resets stall timers so recovery is not treated as a stuck trip.
  {
    RouteFollower follower;
    auto s = character({0, 0, 0});
    follower.setLiveReplan(true);
    follower.begin({{0, 0, 0}, {30, 0, 0}}, s, 0);
    s.position.x = 1.2f;
    auto moving = follower.step(s, 50);
    assert(moving.forward && follower.forwarding());
    s.position = {1.6f, 5.5f, 0};
    assert(follower.step(s, 100).replan);
    s.facing = 0;
    follower.replace({{1.6f, 5.5f, 0}, {30, 5.5f, 0}}, s, 150);
    assert(follower.forwarding());
    auto after = follower.step(s, 200);
    assert(after.stopReason.empty() && after.forward);
    for (uint64_t t = 250; t <= 1000; t += 50) {
      s.position.x += 0.3f;
      after = follower.step(s, t);
      assert(after.stopReason.empty());
    }
  }

  // Brief outdoor stall requests a replan rather than a 3-second hard stop.
  {
    RouteFollower follower;
    auto s = character({0, 0, 0});
    follower.setLiveReplan(true);
    follower.begin({{0, 0, 0}, {30, 0, 0}}, s, 0);
    MotionDecision last;
    for (uint64_t t = 50; t <= 2100; t += 50)
      last = follower.step(s, t);
    assert(last.replan && last.stopReason.empty() && follower.active());
  }

  // Forward-guard on an aligned outdoor block is a live-replan trigger.
  {
    ForwardGuard guard;
    MotionDecision d;
    d.headingError = 0.05f;
    assert(!guard.shouldStop(true, d.headingError, true));
    assert(!guard.shouldStop(true, d.headingError, true));
    assert(!guard.shouldStop(true, d.headingError, true));
    bool stop = guard.shouldStop(true, d.headingError, true);
    assert(stop);
    assert(liveReplanTrigger(d, true, stop));
    d.replan = true;
    assert(liveReplanTrigger(d, false, false));
  }

  // Five consecutive replan failures, or repeated stuck replans, hard-stop.
  {
    LiveReroute live;
    live.reset(0, {0, 0, 0});
    assert(live.periodicDue(9000));
    assert(!live.periodicDue(8900));
    assert(!live.replanReady(900));
    assert(live.replanReady(1000));
    assert(!live.shouldPeriodicReplan(9000, 1.0f, true));
    assert(live.shouldPeriodicReplan(9000, 4.5f, true));
    for (int i = 0; i < 4; ++i)
      assert(live.noteFailure());
    assert(!live.noteFailure());
    live.reset(0, {1, 1, 1});
    // Rapid 50 ms replans while the character is still moving must not stop.
    Position sprint{1, 1, 1};
    for (uint64_t t = 50; t <= 200; t += 50) {
      sprint.x += 0.35f;
      assert(live.noteSuccess(sprint, t));
    }
    assert(live.stuckPlans() == 0);
    live.reset(0, {1, 1, 1});
    assert(live.noteSuccess({1.1f, 1.0f, 1}, 3500));
    assert(live.noteSuccess({1.2f, 1.0f, 1}, 7000));
    assert(live.noteSuccess({1.3f, 1.0f, 1}, 10500));
    assert(!live.noteSuccess({1.4f, 1.0f, 1}, 14000));
    live.reset(0, {0, 0, 0});
    assert(live.noteSuccess({4, 0, 0}, 3500));
    assert(live.stuckPlans() == 0);
  }

  // A freshly snapped replan that starts behind the runner must not reverse
  // pursuit or spike heading error toward 180 degrees.
  {
    RouteFollower follower;
    auto s = character({10.2f, 0, 0});
    s.facing = 0;
    follower.setLiveReplan(true);
    follower.begin({{0, 0, 0}, {30, 0, 0}}, s, 0);
    s.position.x = 10.4f;
    auto moving = follower.step(s, 50);
    assert(moving.stopReason.empty());
    follower.replace({{9.0f, 0, 0}, {9.4f, 0.15f, 0}, {30, 0, 0}}, s, 100);
    assert(follower.waypoint() >= 2);
    auto after = follower.step(s, 150);
    assert(after.stopReason.empty() && !after.replan);
    assert(std::abs(after.headingError) < 0.45f);
  }

  // Mesh recovery: slip off a hill ramp, replan from the landed point.
  {
    auto root = std::filesystem::temp_directory_path() /
                ("icc-live-reroute-" +
                 std::to_string(std::chrono::steady_clock::now()
                                    .time_since_epoch()
                                    .count()));
    writeRamp(root / "000", 0);
    Navigation outdoor;
    std::string error;
    assert(outdoor.load(root / "000", error, 0));
    Position start{8.f, 4.f, 4.f}, goal{8.f, 16.f, 16.f};
    auto original = outdoor.route(start, goal);
    if (!original.complete)
      std::cerr << original.message << "\n";
    assert(original.complete);
    RouteFollower follower;
    auto s = character(start);
    s.facing = 1.5707963f;
    follower.setLiveReplan(true);
    follower.begin(original.points, s, 0);
    s.position = {8.f, 5.2f, 5.2f};
    assert(follower.step(s, 50).stopReason.empty());
    Position landed{10.f, 12.f, 10.f};
    outdoor.pick(landed.x, landed.y, landed.z, landed);
    s.position = landed;
    auto slip = follower.step(s, 100);
    assert(slip.replan || slip.stopReason.empty());
    auto recovered = outdoor.route(s.position, goal);
    assert(recovered.complete && !recovered.points.empty());
    follower.replace(recovered.points, s, 150);
    auto resumed = follower.step(s, 200);
    assert(resumed.stopReason.empty() && !resumed.replan);
    std::filesystem::remove_all(root);
  }

  // Long winding routes keep along-track progress, including after replace.
  {
    std::vector<Position> winding;
    winding.push_back({0, 0, 0});
    for (int i = 1; i <= 40; ++i) {
      const float x = float(i) * 4.f;
      const float y = (i % 2) ? 6.f : 0.f;
      winding.push_back({x, y, 0});
    }
    MotionController motion;
    auto s = character(winding.front());
    motion.setOutdoor(true);
    motion.begin(winding, s, 0);
    MotionCommand last;
    uint64_t now = 0;
    auto walkToward = [&](Position goal, int ticks) {
      for (int n = 0; n < ticks; ++n) {
        now += 50;
        const float dx = goal.x - s.position.x, dy = goal.y - s.position.y;
        const float dist = std::hypot(dx, dy);
        if (dist > 0.05f) {
          const float step = std::min(0.40f, dist);
          s.position.x += dx / dist * step;
          s.position.y += dy / dist * step;
          s.facing = std::atan2(dy, dx);
        }
        last = motion.step(s, now, nullptr);
        assert(last.stopReason.empty());
        assert(!last.replan);
        assert(last.replanReason.find("No forward progress") ==
               std::string::npos);
      }
    };
    for (int i = 1; i <= 12; ++i)
      walkToward(winding[size_t(i)], 20);
    std::vector<Position> rebuilt;
    rebuilt.push_back(s.position);
    for (size_t i = 0; i < winding.size(); ++i) {
      if (winding[i].x + 0.2f >= s.position.x)
        rebuilt.push_back(winding[i]);
    }
    motion.replace(rebuilt, s, now + 50);
    now += 50;
    assert(motion.lastReplanAge(now) == 0);
    assert(motion.lastReplanAge(now + 800) == 800);
    for (int i = 13; i <= 24; ++i)
      walkToward(winding[size_t(i)], 20);
    assert(motion.allowReplan(
        now + 10, "No forward progress. Check W/A/D bindings or an obstacle."));
    assert(motion.lastReplanAge(now + 10) > 0);
  }

  std::cout << "PASS: live replan recovery for off-route, hill-slip Z drop, "
               "brief stall, forward-guard, replace/W hold, failure limits, "
               "and winding-route progress after replace\n";
}
