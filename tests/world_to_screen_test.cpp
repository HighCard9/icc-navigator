#include "world_to_screen.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <map>

static CameraState lookPlusX() {
  CameraState c;
  c.valid = true;
  c.pos[0] = 0;
  c.pos[1] = 0;
  c.pos[2] = 0;
  // Looking +X, left = +Y, up = +Z. Stock 12340 basis.
  c.mat[0] = 1;
  c.mat[1] = 0;
  c.mat[2] = 0;
  c.mat[3] = 0;
  c.mat[4] = 1;
  c.mat[5] = 0;
  c.mat[6] = 0;
  c.mat[7] = 0;
  c.mat[8] = 1;
  c.nearClip = 0.2f;
  c.farClip = 1000.f;
  c.fov = 1.570796327f;
  return c;
}

int main() {
  auto cam = lookPlusX();
  assert(validCameraState(cam));
  float sx = 0, sy = 0;
  const int w = 1920, h = 1080;

  // Centre hit: node straight ahead, with the default +0.35 zOffset still
  // on the optical axis when the camera is level with the raised point.
  cam.pos[2] = 0.35f;
  assert(worldToScreen(cam, {10, 0, 0}, w, h, sx, sy));
  assert(std::abs(sx - 960.f) < 0.05f && std::abs(sy - 540.f) < 0.05f);

  // Left / right: row 1 is LEFT (+Y). A node at +Y must land left of centre.
  cam.pos[2] = 0;
  assert(worldToScreen(cam, {10, 2, 0}, w, h, sx, sy, 0.f));
  assert(sx < 960.f);
  const float leftX = sx;
  assert(worldToScreen(cam, {10, -2, 0}, w, h, sx, sy, 0.f));
  assert(sx > 960.f);
  assert(std::abs((960.f - leftX) - (sx - 960.f)) < 0.2f);

  // Up / down: +Z is up, so screen Y decreases.
  assert(worldToScreen(cam, {10, 0, 2}, w, h, sx, sy, 0.f));
  assert(sy < 540.f);
  const float upY = sy;
  assert(worldToScreen(cam, {10, 0, -2}, w, h, sx, sy, 0.f));
  assert(sy > 540.f);
  assert(std::abs((540.f - upY) - (sy - 540.f)) < 0.2f);

  // Default zOffset aims above the node origin.
  float groundY = 0, raisedY = 0;
  assert(worldToScreen(cam, {10, 0, 0}, w, h, sx, groundY, 0.f));
  assert(worldToScreen(cam, {10, 0, 0}, w, h, sx, raisedY));
  assert(raisedY < groundY);

  // Behind camera.
  assert(!worldToScreen(cam, {-4, 0, 0}, w, h, sx, sy, 0.f));
  assert(!worldToScreen(cam, {0.05f, 0, 0}, w, h, sx, sy, 0.f));

  // Out of bounds: far to the side of a nearby node.
  assert(!worldToScreen(cam, {2, 20, 0}, w, h, sx, sy, 0.f));
  assert(!worldToScreen(cam, {2, 0, 20}, w, h, sx, sy, 0.f));
  assert(!worldToScreen(cam, {10, 0, 0}, 8, 8, sx, sy, 0.f));

  // Invalid camera.
  auto bad = cam;
  bad.valid = false;
  assert(!worldToScreen(bad, {10, 0, 0}, w, h, sx, sy, 0.f));
  bad = cam;
  bad.fov = 0.05f;
  assert(!validCameraState(bad));
  bad = cam;
  bad.fov = 3.0f;
  assert(!validCameraState(bad));
  bad = cam;
  bad.mat[4] = 0;
  bad.mat[3] = 1; // left parallel to forward
  assert(!validCameraState(bad));
  bad = cam;
  bad.pos[0] = std::numeric_limits<float>::quiet_NaN();
  assert(!validCameraState(bad));

  // Spiral offsets: 9 unique samples, wrap by attempt, clamp to the inset.
  int dx = 0, dy = 0;
  harvestSpiralOffset(0, dx, dy);
  assert(dx == 0 && dy == 0);
  harvestSpiralOffset(1, dx, dy);
  assert(dx == 0 && dy == -14);
  harvestSpiralOffset(2, dx, dy);
  assert(dx == 0 && dy == 14);
  harvestSpiralOffset(3, dx, dy);
  assert(dx == -16 && dy == 0);
  harvestSpiralOffset(4, dx, dy);
  assert(dx == 16 && dy == 0);
  harvestSpiralOffset(5, dx, dy);
  assert(dx == -16 && dy == -14);
  harvestSpiralOffset(6, dx, dy);
  assert(dx == 16 && dy == -14);
  harvestSpiralOffset(7, dx, dy);
  assert(dx == -16 && dy == 14);
  harvestSpiralOffset(8, dx, dy);
  assert(dx == 16 && dy == 14);
  harvestSpiralOffset(9, dx, dy);
  assert(dx == 0 && dy == 0);
  harvestSpiralOffset(-1, dx, dy);
  assert(dx == 16 && dy == 14);

  sx = 960;
  sy = 540;
  applyHarvestSpiral(4, w, h, sx, sy);
  assert(std::abs(sx - 976.f) < 0.01f && std::abs(sy - 540.f) < 0.01f);
  sx = 5;
  sy = 5;
  applyHarvestSpiral(5, w, h, sx, sy);
  assert(sx >= 4.f && sy >= 4.f);
  sx = float(w) - 6.f;
  sy = float(h) - 6.f;
  applyHarvestSpiral(8, w, h, sx, sy);
  assert(sx <= float(w) - 5.f && sy <= float(h) - 5.f);

  // Synthetic camera memory: stock pointer chain and validation.
  std::map<uint32_t, unsigned char> memory;
  auto put = [&](uint32_t address, const auto &v) {
    const auto *p = reinterpret_cast<const unsigned char *>(&v);
    for (size_t i = 0; i < sizeof(v); ++i)
      memory[address + uint32_t(i)] = p[i];
  };
  constexpr uint32_t base = 0x400000, world = 0x2000000, camAddr = 0x3000000;
  put(base + 0x77436c, world);
  put(world + 0x7e20, camAddr);
  unsigned char zeros[0x44]{};
  put(camAddr, zeros);
  put(camAddr + 0x08, cam.pos[0]);
  put(camAddr + 0x0c, cam.pos[1]);
  put(camAddr + 0x10, cam.pos[2]);
  for (int i = 0; i < 9; ++i)
    put(camAddr + 0x14 + uint32_t(i * 4), cam.mat[i]);
  put(camAddr + 0x38, cam.nearClip);
  put(camAddr + 0x3c, cam.farClip);
  put(camAddr + 0x40, cam.fov);
  auto read = [&](uint32_t address, void *out, size_t n) {
    auto *p = static_cast<unsigned char *>(out);
    for (size_t i = 0; i < n; ++i) {
      auto it = memory.find(address + uint32_t(i));
      if (it == memory.end())
        return false;
      p[i] = it->second;
    }
    return true;
  };
  auto live = readCameraState(read, base);
  assert(live.valid && live.address == camAddr);
  assert(std::abs(live.fov - cam.fov) < 1e-6f);
  assert(std::abs(live.farClip - cam.farClip) < 1e-6f);
  put(camAddr + 0x40, 4.0f);
  assert(!readCameraState(read, base).valid);
  put(camAddr + 0x40, cam.fov);
  put(world + 0x7e20, uint32_t(0));
  assert(!readCameraState(read, base).valid);

  std::cout << "PASS: worldToScreen centre/left/right/up/down, behind-camera "
               "and out-of-bounds rejection, harvest spiral offsets, and "
               "CGCamera memory validation\n";
}
