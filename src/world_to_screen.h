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
#pragma once
#include "client_state.h"
#include <cmath>
#include <cstdint>
#include <cstring>

// Read-only 3.3.5a (12340) CGCamera snapshot used by harvest projection.
// Stock pointer chain: Read(Read(0x00B7436C) + 0x7E20). Relocated images use
// imageBase + 0x77436C. Never invoke client functions.
struct CameraState {
  bool valid = false;
  uint32_t address = 0;
  float pos[3]{};
  float mat[9]{}; // row-major: row 0 forward, row 1 left, row 2 up
  float nearClip = 0, farClip = 0, fov = 0;
  const char *message = "Waiting for camera.";
};

inline bool cameraFloatFinite(float v) { return std::isfinite(v); }

inline float cameraDot3(const float *a, const float *b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline float cameraLen3(const float *a) {
  return std::sqrt(cameraDot3(a, a));
}

inline bool cameraBasisOrthonormal(const float mat[9]) {
  const float *forward = mat;
  const float *left = mat + 3;
  const float *up = mat + 6;
  if (!cameraFloatFinite(forward[0]) || !cameraFloatFinite(forward[1]) ||
      !cameraFloatFinite(forward[2]) || !cameraFloatFinite(left[0]) ||
      !cameraFloatFinite(left[1]) || !cameraFloatFinite(left[2]) ||
      !cameraFloatFinite(up[0]) || !cameraFloatFinite(up[1]) ||
      !cameraFloatFinite(up[2]))
    return false;
  const float fl = cameraLen3(forward), ll = cameraLen3(left),
              ul = cameraLen3(up);
  return std::abs(fl - 1.f) < 0.1f && std::abs(ll - 1.f) < 0.1f &&
         std::abs(ul - 1.f) < 0.1f &&
         std::abs(cameraDot3(forward, left)) < 0.1f &&
         std::abs(cameraDot3(forward, up)) < 0.1f &&
         std::abs(cameraDot3(left, up)) < 0.1f;
}

inline bool validCameraState(const CameraState &c) {
  return cameraFloatFinite(c.pos[0]) && cameraFloatFinite(c.pos[1]) &&
         cameraFloatFinite(c.pos[2]) && std::abs(c.pos[0]) < 50000.f &&
         std::abs(c.pos[1]) < 50000.f && std::abs(c.pos[2]) < 50000.f &&
         cameraBasisOrthonormal(c.mat) && cameraFloatFinite(c.nearClip) &&
         cameraFloatFinite(c.farClip) && cameraFloatFinite(c.fov) &&
         c.fov > 0.1f && c.fov < 3.0f && c.nearClip > 0.f &&
         c.farClip > c.nearClip;
}

inline CameraState readCameraState(const MemoryRead &read, uint32_t imageBase) {
  CameraState c;
  auto get = [&](uint64_t a, auto &v) {
    return a >= 0x10000 && a + sizeof(v) <= 0x100000000ull &&
           read(uint32_t(a), &v, sizeof(v));
  };
  uint32_t world = 0, camera = 0, endWorld = 0, endCamera = 0;
  unsigned char block[0x44]{};
  const uint32_t worldPtr = imageBase + 0x77436c; // stock 0x00B7436C
  if (!get(worldPtr, world) || !pointerOK(world) ||
      !get(uint64_t(world) + 0x7e20, camera) || !pointerOK(camera) ||
      !read(camera, block, sizeof(block))) {
    c.message = "Camera unavailable (loading or logged out).";
    return c;
  }
  auto copy = [&](size_t offset, auto &v) {
    std::memcpy(&v, block + offset, sizeof(v));
  };
  copy(0x08, c.pos);
  copy(0x14, c.mat);
  copy(0x38, c.nearClip);
  copy(0x3c, c.farClip);
  copy(0x40, c.fov);
  if (!get(worldPtr, endWorld) || world != endWorld ||
      !get(uint64_t(world) + 0x7e20, endCamera) || camera != endCamera ||
      !validCameraState(c)) {
    c.message = "Camera changed or projection data invalid.";
    return c;
  }
  c.address = camera;
  c.valid = true;
  c.message = "Camera ready.";
  return c;
}

// Project a world point through the live CGCamera into client pixels.
// zOffset lifts herbs/ore toward the mesh centre (default 0.35 yards).
inline bool worldToScreen(const CameraState &cam, Position node, int clientWidth,
                          int clientHeight, float &screenX, float &screenY,
                          float zOffset = 0.35f) {
  if (!cam.valid || clientWidth <= 0 || clientHeight <= 0)
    return false;
  if (!cameraFloatFinite(node.x) || !cameraFloatFinite(node.y) ||
      !cameraFloatFinite(node.z) || !cameraFloatFinite(zOffset))
    return false;
  const float target[3] = {node.x, node.y, node.z + zOffset};
  const float diff[3] = {target[0] - cam.pos[0], target[1] - cam.pos[1],
                         target[2] - cam.pos[2]};
  const float *forward = cam.mat;
  const float *left = cam.mat + 3;
  const float *up = cam.mat + 6;
  const float depth = cameraDot3(diff, forward);
  if (!(depth > 0.1f))
    return false;
  const float side = cameraDot3(diff, left);
  const float rise = cameraDot3(diff, up);
  const float aspect = float(clientWidth) / float(clientHeight);
  const float fovY = cam.fov * 0.6f;
  const float tanFovY = std::tan(fovY * 0.5f);
  const float tanFovX = tanFovY * aspect;
  if (!(tanFovY > 0.f) || !(tanFovX > 0.f) || !cameraFloatFinite(tanFovX) ||
      !cameraFloatFinite(tanFovY))
    return false;
  // Row 1 points LEFT (+Y in stock 12340), so ndcX uses -side.
  const float ndcX = -side / (depth * tanFovX);
  const float ndcY = rise / (depth * tanFovY);
  screenX = (clientWidth * 0.5f) * (1.0f + ndcX);
  screenY = (clientHeight * 0.5f) * (1.0f - ndcY);
  return cameraFloatFinite(screenX) && cameraFloatFinite(screenY) &&
         screenX >= 4.f && screenX <= float(clientWidth) - 5.f &&
         screenY >= 4.f && screenY <= float(clientHeight) - 5.f;
}

// Deterministic harvest aim spiral. Attempt 0 is the projected centre.
inline constexpr int kHarvestSpiralCount = 9;
inline constexpr int kHarvestSpiral[kHarvestSpiralCount][2] = {
    {0, 0},     {0, -14},  {0, 14},    {-16, 0},   {16, 0},
    {-16, -14}, {16, -14}, {-16, 14},  {16, 14}};

inline void harvestSpiralOffset(int attempt, int &dx, int &dy) {
  int i = attempt % kHarvestSpiralCount;
  if (i < 0)
    i += kHarvestSpiralCount;
  dx = kHarvestSpiral[i][0];
  dy = kHarvestSpiral[i][1];
}

inline void applyHarvestSpiral(int attempt, int clientWidth, int clientHeight,
                               float &screenX, float &screenY) {
  int dx = 0, dy = 0;
  harvestSpiralOffset(attempt, dx, dy);
  screenX += float(dx);
  screenY += float(dy);
  const float minX = 4.f, minY = 4.f;
  const float maxX = float(clientWidth) - 5.f;
  const float maxY = float(clientHeight) - 5.f;
  if (screenX < minX)
    screenX = minX;
  if (screenY < minY)
    screenY = minY;
  if (screenX > maxX)
    screenX = maxX;
  if (screenY > maxY)
    screenY = maxY;
}
