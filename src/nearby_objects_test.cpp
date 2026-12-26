#include "nearby_objects.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <limits>
#include <map>

struct Fixture {
  std::map<uint32_t, unsigned char> memory;
  ClientState player;
  Fixture() {
    player.valid = true;
    player.guid = 123;
    player.position = {-400, 2211, 42};
    put(0xc79ce0, uint32_t(0x100000));
    put(0x102ed0, uint32_t(0x200000));
    put(0x2000c0, player.guid);
    put(0x2000ac, uint32_t(0x300000));
  }
  template <class T> void put(uint32_t a, T value) {
    auto bytes = reinterpret_cast<const unsigned char *>(&value);
    for (size_t i = 0; i < sizeof(value); ++i)
      memory[a + i] = bytes[i];
  }
  bool read(uint32_t a, void *out, size_t size) {
    auto bytes = static_cast<unsigned char *>(out);
    for (size_t i = 0; i < size; ++i) {
      auto it = memory.find(a + i);
      if (it == memory.end())
        return false;
      bytes[i] = it->second;
    }
    return true;
  }
  void unit(uint32_t address, uint64_t guid, uint32_t entry, uint32_t next,
            Position pos = {-400, 2211, 42}) {
    uint32_t fields = address + 0x100;
    put(address + 8, fields);
    put(address + 0x14, uint32_t(3));
    put(address + 0x30, guid);
    put(address + 0x3c, next);
    put(fields, guid);
    put(fields + 0xc, entry);
    put(address + 0x790, uint64_t(0));
    put(address + 0x798, pos);
    put(address + 0x7a8, 1.0f);
  }
  NearbySnapshot scan() {
    return readNearbyObjects(
        [&](uint32_t a, void *p, size_t n) { return read(a, p, n); }, 0x400000,
        player, 1000);
  }
};
int main() {
  Fixture f;
  f.unit(0x300000, 10, 36672, 0x310000);
  f.unit(0x310000, 11, 36612, 0x320000);
  f.unit(0x320000, 12, 68, 1);
  f.put(0x320160, uint32_t(40));
  f.put(0x3201d8, uint32_t(12));
  f.put(0x3201dc, uint32_t(14));
  f.put(0x3201ec, uint32_t(0));
  f.put(0x32023c, uint32_t(0));
  f.put(0x320138, uint64_t(0));
  f.put(0x320248, uint32_t(0));
  f.put(0x320148, uint64_t(123));
  auto good = f.scan();
  assert(good.valid && good.complete && good.objects.size() == 3);
  assert(good.objects[0].coldflame() && !good.objects[1].coldflame());
  assert(good.objects[2].unitMetaValid && good.objects[2].targetGuid == 123);
  // Boss metadata is optional for display but mandatory for encounter control.
  assert(!good.objects[1].bossStateValid && good.unitsComplete);
  f.put(0x310dd0, uint32_t(1));
  f.put(0x310c58, uint32_t(69076));
  f.put(0x310160, uint32_t(500000));
  f.put(0x3101ec, uint32_t(0x80000));
  f.put(0x310208, 8.f);
  auto bossScan = f.scan();
  assert(bossScan.objects[1].bossStateValid && bossScan.objects[1].boneStorm);
  f.put(0x310c58, uint32_t(0));
  assert(!f.scan().objects[1].boneStorm);
  f.put(0x32003c, uint32_t(0x300000));
  auto cycle = f.scan();
  assert(cycle.valid && !cycle.complete && cycle.visited == 3);
  f.put(0x32003c, uint32_t(0));
  f.put(0x310798, Position{std::numeric_limits<float>::quiet_NaN(), 0, 0});
  auto corrupt = f.scan();
  assert(!corrupt.complete && corrupt.skipped == 1 &&
         corrupt.objects.size() == 2);
  f.put(0x310798, Position{1000, 2000, 42});
  auto distant = f.scan();
  assert(distant.complete &&
         distant.objects.size() == 3); // retain boss for diagnostics
  f.put(0x320100, uint64_t(999));
  auto recycled = f.scan();
  assert(!recycled.complete && recycled.skipped == 1 &&
         recycled.objects.size() == 2);
  // Dynamic-object metadata must not attempt to read unit position offsets.
  Fixture d;
  d.unit(0x300000, 22, 0, 0);
  d.put(0x300014, uint32_t(6));
  d.put(0x300118, uint64_t(10));
  d.put(0x300124, uint32_t(69145));
  d.put(0x300128, 3.0f);
  d.memory.erase(0x300798);
  auto dynamic = d.scan();
  assert(dynamic.complete && dynamic.objects.size() == 1);
  assert(!dynamic.objects[0].positioned && !dynamic.objects[0].coldflame());
  assert(dynamic.objects[0].spell == 69145 && dynamic.objects[0].caster == 10);
  // A malformed unrelated NPC is recorded but cannot hide a relevant hazard.
  Fixture unrelated;
  unrelated.unit(0x300000, 22, 68, 0);
  unrelated.put(0x3007a8, std::numeric_limits<float>::quiet_NaN());
  auto irrelevant = unrelated.scan();
  assert(!irrelevant.complete && !irrelevant.unitsComplete &&
         irrelevant.encounterComplete && !irrelevant.readIssues.empty());
  unrelated.put(0x30010c, uint32_t(36672));
  assert(!unrelated.scan().encounterComplete);
  unrelated.put(0x30010c, uint32_t(36612));
  assert(!unrelated.scan().encounterComplete);
  unrelated.put(0x30010c, uint32_t(68));
  unrelated.put(0x300100, uint64_t(999));
  assert(!unrelated.scan()
              .encounterComplete); // changed identity is always blocking
  bool switched = false;
  auto changed = readNearbyObjects(
      [&](uint32_t a, void *p, size_t n) {
        bool ok = d.read(a, p, n);
        if (a == 0x30003c && !switched) {
          d.put(0x2000c0, uint64_t(456));
          switched = true;
        }
        return ok;
      },
      0x400000, d.player, 1100);
  assert(!changed.valid && changed.objects.empty());
  d.put(0xc79ce0, uint32_t(0));
  assert(!d.scan().valid);
  // Bounded capture, late-list flame retention and duplicate GUID suppression.
  Fixture many;
  for (uint32_t i = 0; i < 520; ++i)
    many.unit(0x300000 + i * 0x1000, i + 1, i == 519 ? 36672 : 68,
              i == 519 ? 0 : 0x300000 + (i + 1) * 0x1000);
  auto capped = many.scan();
  assert(capped.valid && !capped.complete && capped.omitted == 8);
  assert(capped.objects.size() == 512 &&
         std::count_if(capped.objects.begin(), capped.objects.end(),
                       [](const auto &o) { return o.coldflame(); }) == 1);
  Fixture duplicate;
  duplicate.unit(0x300000, 10, 36672, 0x310000);
  duplicate.unit(0x310000, 10, 36672, 0);
  assert(duplicate.scan().objects.size() == 1);
  NearbyHistory h;
  h.add(good);
  assert(h.live(1200, f.player) && !h.live(2001, f.player));
  ClientState invalid = f.player;
  invalid.valid = false;
  assert(!h.live(1200, invalid));
  auto failed = good;
  failed.valid = false;
  failed.timeMs = 1300;
  h.add(failed);
  assert(!h.live(1400, f.player));
  for (int i = 0; i < 500; ++i) {
    auto s = good;
    s.timeMs = 2000 + i * 50;
    h.add(s);
  }
  assert(h.frames.size() == 400);
  auto changedPlayer = good;
  changedPlayer.playerGuid = 456;
  changedPlayer.timeMs = 40000;
  h.add(changedPlayer);
  assert(h.frames.size() == 1);
  auto teleported = changedPlayer;
  teleported.origin.x += 200;
  teleported.timeMs += 200;
  h.add(teleported);
  assert(h.frames.size() == 1);
  std::ostringstream json;
  writeNearbyJson(json, dynamic);
  assert(json.str().find("\"position\":null") != std::string::npos);
  std::cout << "PASS: Coldflame/NPC detection, dynamic metadata, range filter, "
               "invalid positions, "
               "cyclic/recycled objects, session changes, caps, duplicate "
               "GUIDs, freshness and history\n";
}
