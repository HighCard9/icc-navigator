#include "client_state.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
int main() {
  std::map<uint32_t, unsigned char> memory;
  auto put = [&](uint32_t a, auto v) {
    auto *p = reinterpret_cast<unsigned char *>(&v);
    for (size_t i = 0; i < sizeof(v); ++i)
      memory[a + i] = p[i];
  };
  MemoryRead read = [&](uint32_t a, void *out, size_t size) {
    auto *p = static_cast<unsigned char *>(out);
    for (size_t i = 0; i < size; ++i) {
      auto it = memory.find(a + i);
      if (it == memory.end())
        return false;
      p[i] = it->second;
    }
    return true;
  };
  put(0xc79ce0, uint32_t(0x100000));
  put(0x102ed0, uint32_t(0x200000));
  put(0x2000c0, uint64_t(123));
  put(0x2000ac, uint32_t(0x300000));
  put(0x300030, uint64_t(456));
  put(0x300014, uint32_t(3));
  put(0x30003c, uint32_t(0x400000));
  put(0x400030, uint64_t(123));
  put(0x400014, uint32_t(4));
  put(0x400790, uint64_t(0));
  put(0x400798, Position{-400, 2211, 42});
  put(0x4007a8, 1.0f);
  put(0x4007ac, 0.1f);
  put(0x4007cc, uint32_t(0x02000000u | 0x01000000u));
  put(0x400008, uint32_t(0x500000));
  put(0x500060, uint32_t(17000));
  put(0x500080, uint32_t(21000));
  put(0x5000d8, uint32_t(80));
  uint32_t cached = 0;
  auto s = readClientState(read, 0x400000, cached);
  assert(s.valid && s.position.x == -400 && s.health == 17000 &&
         cached == 0x400000);
  assert(s.movementValid && s.flying && s.canFly && s.pitch > 0.09f);
  assert(!s.ghostReadable);
  put(0x500258, uint32_t(0x10));
  s = readClientState(read, 0x400000, cached);
  assert(s.ghostReadable && s.ghost);
  put(0x500258, uint32_t(0));
  assert(!readClientState(read, 0x400000, cached).ghost);
  // Regression: a spiked/passenger character's local (0,0,4) is not world XYZ.
  put(0x400790, uint64_t(0xf130000000000123ull));
  put(0x400798, Position{0, 0, 4});
  s = readClientState(read, 0x400000, cached);
  assert(!s.valid && s.transportGuid &&
         s.message.find("vehicle/transport") != std::string::npos);
  put(0x400790, uint64_t(0));
  put(0x400798, Position{-400, 2211, 42});
  assert(readClientState(read, 0x400000, cached).valid);
  int transportReads = 0;
  MemoryRead race = [&](uint32_t a, void *out, size_t n) {
    if (a == 0x400790 && ++transportReads == 2)
      put(a, uint64_t(7));
    return read(a, out, n);
  };
  assert(!readClientState(race, 0x400000, cached).valid);
  put(0x400790, uint64_t(0));
  assert(readClientState(read, 0x400000, cached).valid);
  put(0x30003c, uint32_t(0x300000));
  s = readClientState(read, 0x400000, cached);
  assert(s.valid); // cached pointer remains usable
  cached = 0;
  s = readClientState(read, 0x400000, cached);
  assert(!s.valid); // cyclic list bounded
  put(0x30003c, uint32_t(0x400000));
  put(0x400030, uint64_t(999));
  s = readClientState(read, 0x400000, cached);
  assert(!s.valid);
  put(0x400030, uint64_t(123));
  put(0x500060, uint32_t(22000));
  s = readClientState(read, 0x400000, cached);
  assert(!s.valid);
  put(0xc79ce0, uint32_t(0));
  s = readClientState(read, 0x400000, cached);
  assert(!s.valid && cached == 0);
  std::cout << "PASS: object traversal, cache, cyclic list, GUID mismatch, "
               "invalid health, disconnected client\n";
}
