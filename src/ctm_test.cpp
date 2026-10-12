#include "ctm_command.h"
#include "movement.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <limits>
struct WriteRecord {
  uint32_t address;
  std::vector<unsigned char> bytes;
};
int main() {
  uint32_t base = 0x400000;
  std::vector<WriteRecord> writes;
  int failAt = -1, calls = 0;
  auto writer = [&](uint32_t a, const void *p, size_t n) {
    writes.push_back({a, std::vector<unsigned char>(
                             static_cast<const unsigned char *>(p),
                             static_cast<const unsigned char *>(p) + n)});
    return calls++ != failAt;
  };
  Position goal{-8840, 640, 96};
  assert(Ctm::move(writer, base, goal));
  assert(writes.size() == 5);
  auto action = [&](size_t i) {
    uint32_t a = 0;
    std::memcpy(&a, writes[i].bytes.data(), 4);
    return a;
  };
  assert(writes[0].address == base + Ctm::actionOffset && action(0) == 3);
  assert(writes[1].address == base + Ctm::positionOffset &&
         writes[1].bytes.size() == 12);
  assert(writes[2].address == base + Ctm::distanceOffset);
  assert(writes[3].address == base + Ctm::guidOffset);
  assert(writes[4].address == base + Ctm::actionOffset && action(4) == 4);
  for (int failed = 0; failed < 5; ++failed) {
    writes.clear();
    calls = 0;
    failAt = failed;
    assert(!Ctm::move(writer, base, goal));
    if (failed > 0)
      assert(writes.back().address == base + Ctm::actionOffset &&
             action(writes.size() - 1) == 3);
    for (size_t i = 0; i < writes.size(); ++i)
      if (writes[i].address == base + Ctm::actionOffset && action(i) == 4)
        assert(failed == 4);
  }
  writes.clear();
  calls = 0;
  failAt = -1;
  assert(!Ctm::move(writer, base,
                    {std::numeric_limits<float>::quiet_NaN(), 0, 0}));
  assert(!Ctm::move(writer, UINT32_MAX, goal));
  assert(writes.empty());
  RouteFollower f;
  ClientState s;
  s.valid = true;
  s.health = 100;
  s.guid = 1;
  s.facing = 3.14f;
  f.begin({{0, 0, 0}, {10, 0, 0}, {10, 10, 0}}, s, 0);
  bool arrived = false;
  for (int t = 50; t < 6000; t += 50) {
    auto d = f.step(s, t, true);
    assert(d.stopReason.empty());
    if (d.arrived) {
      arrived = true;
      break;
    }
    Position p = d.waypoint == 1 ? Position{10, 0, 0} : Position{10, 10, 0};
    // Model native engine position progress independently of camera facing.
    float dx = p.x - s.position.x, dy = p.y - s.position.y;
    float distance = std::hypot(dx, dy);
    s.position.x += dx / distance * std::min(.35f, distance);
    s.position.y += dy / distance * std::min(.35f, distance);
  }
  assert(arrived);
  std::cout
      << "PASS: CTM field order, MOVE committed last, all write failures, STOP "
         "fallback, invalid targets and native waypoint progress\n";
}
