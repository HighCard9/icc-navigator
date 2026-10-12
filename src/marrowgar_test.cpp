#include "marrowgar.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
int main() {
  using namespace marrowgar;
  NearbyObject b;
  b.guid = 99;
  b.type = 3;
  b.entry = 36612;
  b.positioned = b.bossStateValid = true;
  b.health = 100;
  b.unitFlags = 0x80000;
  b.combatReach = 8;
  b.position = {0, 0, 42};
  b.facing = 0;
  auto walk = [](Position, Position) { return true; };
  Hazards empty({}, 10000);
  auto normal = plan({-15, 0, 42}, b, empty, walk);
  assert(normal.points.size() > 1 && goodPosition(normal.points.back(), b));
  assert(plan({-3, 0, 42}, b, empty, walk).holding);
  b.boneStorm = true;
  std::vector<FlameTrailSegment> cross{
      {1, 9000, 9000, {-20, 0, 42}, {20, 0, 42}},
      {2, 9000, 9000, {0, -20, 42}, {0, 20, 42}}};
  Hazards flames(cross, 10000);
  auto storm = plan({-15, -15, 42}, b, flames, walk);
  assert(storm.points.size() > 1 && goodPosition(storm.points.back(), b));
  for (size_t i = 1; i < storm.points.size(); ++i)
    assert(flames.segmentClear(storm.points[i - 1], storm.points[i], true));
  assert(!flames.segmentClear({-10, -10, 42}, {10, 10, 42}));
  assert(!flames.segmentClear({-10, -10, 42}, {10, 10, 42}, true));
  // Already burning: can escape monotonically, never cross to the opposite
  // side.
  assert(flames.segmentClear({-8, -2, 42}, {-8, -7, 42}, true));
  assert(!flames.segmentClear({-8, -2, 42}, {-8, 7, 42}, true));
  auto escape = plan({-8, -2, 42}, b, flames, walk);
  assert(escape.points.size() > 1);
  assert(plan({-15, -15, 42}, b, flames, [](Position, Position) {
           return false;
         }).points.empty());
  assert(flames.pointClear({0, 0, 50}));
  Hazards forecast({{8, 9500, 10000, {-10, 0, 42}, {-7, 0, 42}}}, 10000);
  assert(!forecast.pointClear({-4, 0, 42}));
  // Solid wall blocks a tempting shortcut; reachable positions stay on our
  // side.
  auto wall = [](Position a, Position z) { return a.x < -5 && z.x < -5; };
  auto detour = plan({-14, -14, 42}, b, empty, wall);
  assert(detour.points.size() > 1);
  for (auto p : detour.points)
    assert(p.x < -5);
  ClientState p;
  p.valid = true;
  p.guid = 1;
  p.health = 100;
  p.position = {-10, -10, 42};
  p.facing = 0;
  NearbySnapshot scan;
  scan.valid = scan.unitsComplete = scan.encounterComplete = true;
  scan.playerGuid = 1;
  scan.timeMs = 10000;
  scan.objects = {b};
  assert(observationError(&scan, p, 10000).empty());
  assert(!observationError(&scan, p, 10751).empty());
  scan.encounterComplete = false;
  assert(!observationError(&scan, p, 10000).empty());
  scan.encounterComplete = true;
  scan.objects[0].bossStateValid = false;
  assert(!observationError(&scan, p, 10000).empty());
  Driver d;
  d.begin(p, 10000);
  MotionDecision m;
  for (uint64_t t = 10050; t <= 13200; t += 50) {
    m = d.step(p, t, {-5, -10, 42}, false);
    if (!m.stopReason.empty())
      break;
  }
  assert(!m.stopReason.empty()); // Replans do not reset this watchdog.
  d.begin(p, 10000);
  assert(!d.step(p, 10400, p.position, true).stopReason.empty());
  d.begin(p, 10000);
  p.position.x += 10;
  assert(!d.step(p, 10050, p.position, true).stopReason.empty());
  // Exercise the real ICC mesh, not just an open-plane predicate.
  Navigation nav;
  std::string navError;
  assert(nav.load("data/mmaps", navError, 631));
  b.position = {-400, 2211, 42};
  auto started = std::chrono::steady_clock::now();
  auto real = plan({-415, 2196, 42}, b, empty, [&](Position a, Position z) {
    return nav.walkableSegment(a, z, Navigation::wallMargin);
  });
  assert(real.points.size() > 1);
  for (size_t i = 1; i < real.points.size(); ++i)
    assert(nav.walkableSegment(real.points[i - 1], real.points[i],
                               Navigation::wallMargin));
  std::cout << "Real ICC plan: " << real.points.size() << " points, "
            << std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - started)
                   .count()
            << " ms\n";
  std::vector<FlameTrailSegment> observed;
  for (int i = -20; i < 20; ++i) {
    observed.push_back({1,
                        8000,
                        8000,
                        {b.position.x + i, b.position.y, 42},
                        {b.position.x + i + 1, b.position.y, 42}});
    observed.push_back({2,
                        8000,
                        8000,
                        {b.position.x, b.position.y + i, 42},
                        {b.position.x, b.position.y + i + 1, 42}});
  }
  Hazards realFlames(observed, 10000);
  auto realStorm =
      plan({-415, 2196, 42}, b, realFlames, [&](Position a, Position z) {
        return nav.walkableSegment(a, z, Navigation::wallMargin);
      });
  assert(realStorm.points.size() > 1);
  for (size_t i = 1; i < realStorm.points.size(); ++i)
    assert(realFlames.segmentClear(realStorm.points[i - 1], realStorm.points[i],
                                   true));
  // Exact binary aura layout, both storage modes, corrupt count and races.
  std::map<uint32_t, unsigned char> mem;
  auto put = [&](uint32_t address, uint32_t v) {
    for (int i = 0; i < 4; ++i)
      mem[address + i] = (v >> (8 * i)) & 255;
  };
  MemoryRead read = [&](uint32_t a, void *out, size_t n) {
    for (size_t i = 0; i < n; ++i) {
      if (!mem.count(a + i))
        return false;
      static_cast<unsigned char *>(out)[i] = mem[a + i];
    }
    return true;
  };
  uint32_t unit = 0x100000;
  put(unit + 0xdd0, 1);
  put(unit + 0xc58, 69076);
  auto aura = readUnitAuras(read, unit);
  assert(aura.valid && aura.spells == std::vector<uint32_t>{69076});
  put(unit + 0xdd0, 17);
  assert(!readUnitAuras(read, unit).valid);
  put(unit + 0xdd0, 0xffffffff);
  put(unit + 0xc54, 1);
  put(unit + 0xc58, 0x200000);
  put(0x200008, 69076);
  assert(readUnitAuras(read, unit).valid);
  int calls = 0;
  MemoryRead race = [&](uint32_t a, void *out, size_t n) {
    if (a == 0x200008 && ++calls == 2)
      put(a, 0);
    return read(a, out, n);
  };
  assert(!readUnitAuras(race, unit).valid);
  put(unit + 0xc54, 257);
  assert(!readUnitAuras(read, unit).valid);
  put(unit + 0xdd0, 0);
  assert(readUnitAuras(read, unit).valid);
  std::cout << "Marrowgar: phases, safe paths, escape, wall, prediction, "
               "freshness, watchdog and aura fixtures passed.\n";
}
