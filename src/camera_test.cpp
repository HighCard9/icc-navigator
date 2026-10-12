#include "camera.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <map>

int main() {
  overlay::Camera c;
  c.valid = true;
  c.forward = {1, 0, 0};
  c.left = {0, 1, 0};
  c.up = {0, 0, 1};
  c.fov = 1.570796327f;
  c.aspect = 16.f / 9;
  c.nearClip = .2f;
  assert(overlay::validCamera(c));
  overlay::ScreenPoint p, a, b;
  assert(overlay::project(c, {10, 0, 0}, 1920, 1080, p));
  assert(std::abs(p.x - 960) < .01 && std::abs(p.y - 540) < .01);
  assert(overlay::project(c, {10, 1, 1}, 1920, 1080, p));
  assert(p.x < 960 && p.y < 540);
  assert(!overlay::project(c, {-1, 0, 0}, 1920, 1080, p));
  float y = 10 * std::tan(c.fov * .3f);
  assert(overlay::project(c, {10, 0, y - .00001f}, 1920, 1080, p) && p.y < .01);
  assert(overlay::projectLine(c, {-2, 0, 0}, {10, 0, 0}, 1920, 1080, a, b));
  assert(std::abs(a.x - 960) < .01);
  assert(!overlay::projectLine(c, {-2, 0, 0}, {-1, 2, 1}, 1920, 1080, a, b));
  assert(
      overlay::projectLine(c, {10, -100, 0}, {10, 100, 0}, 1920, 1080, a, b));
  assert(std::abs(a.x - 1920) < .01 && std::abs(b.x) < .01);
  assert(
      !overlay::projectLine(c, {10, 100, 0}, {20, 100, 0}, 1920, 1080, a, b));
  auto bad = c;
  bad.up = {0, 1, 0};
  assert(!overlay::validCamera(bad));
  bad = c;
  bad.fov = std::numeric_limits<float>::quiet_NaN();
  assert(!overlay::validCamera(bad));
  // Yaw +90 degrees, then a pitched camera looking down at the ground.
  c.forward = {0, 1, 0};
  c.left = {-1, 0, 0};
  assert(overlay::project(c, {0, 10, 0}, 1920, 1080, p) &&
         std::abs(p.x - 960) < .01);
  c.position = {-10, 0, 10};
  c.forward = {.70710678f, 0, -.70710678f};
  c.left = {0, 1, 0};
  c.up = {.70710678f, 0, .70710678f};
  assert(overlay::project(c, {0, 0, 0}, 1920, 1080, p));
  assert(std::abs(p.x - 960) < .01 && std::abs(p.y - 540) < .01);
  // Synthetic exact-layout memory, including relocation and pointer churn.
  std::map<uint32_t, unsigned char> memory;
  auto put = [&](uint32_t address, const auto &v) {
    const auto *p = reinterpret_cast<const unsigned char *>(&v);
    for (size_t i = 0; i < sizeof(v); ++i)
      memory[address + i] = p[i];
  };
  constexpr uint32_t base = 0x500000, world = 0x2000000, cam = 0x3000000;
  put(base + 0x77436c, world);
  put(world + 0x7e20, cam);
  std::array<unsigned char, 0x48> zeros{};
  put(cam, zeros);
  put(cam, base + uint32_t(0x61e864));
  put(cam + 8, c.position);
  put(cam + 0x14, c.forward);
  put(cam + 0x20, c.left);
  put(cam + 0x2c, c.up);
  put(cam + 0x38, c.nearClip);
  put(cam + 0x40, c.fov);
  put(cam + 0x44, c.aspect);
  auto read = [&](uint32_t address, void *out, size_t n) {
    auto *p = static_cast<unsigned char *>(out);
    for (size_t i = 0; i < n; ++i) {
      auto j = memory.find(address + uint32_t(i));
      if (j == memory.end())
        return false;
      p[i] = j->second;
    }
    return true;
  };
  auto result = overlay::readCamera(read, base);
  assert(result.valid && result.address == cam);
  put(cam, base + uint32_t(0x61ea54));
  put(cam + 0xa0, uint64_t(0));
  put(cam + 0x138, .1f);
  result = overlay::readCamera(read, base);
  assert(result.valid && std::abs(result.fov - c.fov - .1f) < .0001);
  put(cam + 0xa0, uint64_t(123));
  assert(!overlay::readCamera(read, base).valid);
  put(cam + 0xa0, uint64_t(0));
  int reads = 0;
  assert(!overlay::readCamera(
              [&](uint32_t a, void *p, size_t n) {
                if (a == base + 0x77436c && ++reads == 2)
                  return false;
                return read(a, p, n);
              },
              base)
              .valid);
  put(cam, uint32_t(0xdeadbeef));
  assert(!overlay::readCamera(read, base).valid);
  std::cout << "Camera projection, frustum clipping, rotation, memory "
               "validation and transport tests passed.\n";
}
