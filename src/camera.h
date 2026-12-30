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
#include <algorithm>
#include <array>
#include <cstring>

namespace overlay {
struct Camera {
  bool valid = false;
  uint32_t address = 0;
  Position position{}, forward{}, left{}, up{};
  float fov = 0, aspect = 0, nearClip = 0;
  std::string message = "Waiting for camera.";
};
inline float dot(Position a, Position b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline Position sub(Position a, Position b) {
  return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline bool finite(Position p) {
  return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}
inline bool validCamera(const Camera &c) {
  return finite(c.position) && std::abs(c.position.x) < 50000 &&
         std::abs(c.position.y) < 50000 && std::abs(c.position.z) < 50000 &&
         finite(c.forward) && finite(c.left) && finite(c.up) &&
         std::abs(dot(c.forward, c.forward) - 1) < .03f &&
         std::abs(dot(c.left, c.left) - 1) < .03f &&
         std::abs(dot(c.up, c.up) - 1) < .03f &&
         std::abs(dot(c.forward, c.left)) < .03f &&
         std::abs(dot(c.forward, c.up)) < .03f &&
         std::abs(dot(c.left, c.up)) < .03f && std::isfinite(c.fov) &&
         c.fov > .1f && c.fov < 3.1f && std::isfinite(c.aspect) &&
         c.aspect > .3f && c.aspect < 6 && std::isfinite(c.nearClip) &&
         c.nearClip > 0 && c.nearClip < 20;
}
// Stock 12340: 4F5960 -> world frame +7E20; camera getters at 5FEE70.
// 607CB0 supplies vertical FOV = virtual FOV * 0.6 to 6BF370.
// Never invoke client functions. Unsupported/transport cameras fail closed.
inline Camera readCamera(const MemoryRead &read, uint32_t base) {
  Camera c;
  auto get = [&](uint64_t a, auto &v) {
    return a >= 0x10000 && a + sizeof(v) <= 0x100000000ull &&
           read(uint32_t(a), &v, sizeof(v));
  };
  uint32_t world = 0, camera = 0, endWorld = 0, endCamera = 0;
  std::array<unsigned char, 0x48> block{};
  if (!get(uint64_t(base) + 0x77436c, world) || !pointerOK(world) ||
      !get(uint64_t(world) + 0x7e20, camera) || !pointerOK(camera) ||
      !get(camera, block)) {
    c.message = "Camera unavailable (loading or logged out).";
    return c;
  }
  auto copy = [&](size_t offset, auto &v) {
    std::memcpy(&v, block.data() + offset, sizeof(v));
  };
  uint32_t table = 0;
  copy(0, table);
  if (table != uint64_t(base) + 0x61e864 &&
      table != uint64_t(base) + 0x61ea54) {
    c.message = "Unsupported camera layout.";
    return c;
  }
  copy(8, c.position);
  copy(0x14, c.forward);
  copy(0x20, c.left);
  copy(0x2c, c.up);
  copy(0x38, c.nearClip);
  copy(0x40, c.fov);
  copy(0x44, c.aspect);
  if (table == uint64_t(base) + 0x61ea54) {
    uint64_t transport = 0;
    float extraFov = 0;
    if (!get(uint64_t(camera) + 0xa0, transport) || transport ||
        !get(uint64_t(camera) + 0x138, extraFov) || !std::isfinite(extraFov)) {
      c.message = "Transport/special camera unavailable.";
      return c;
    }
    c.fov += extraFov;
  }
  uint32_t endTable = 0;
  if (!get(uint64_t(base) + 0x77436c, endWorld) || world != endWorld ||
      !get(uint64_t(world) + 0x7e20, endCamera) || camera != endCamera ||
      !get(camera, endTable) || table != endTable || !validCamera(c)) {
    c.message = "Camera changed or projection data invalid.";
    return c;
  }
  c.address = camera;
  c.valid = true;
  c.message = "Camera ready.";
  return c;
}
struct ScreenPoint {
  float x = 0, y = 0;
};
// Camera space: +X right, +Y up, +Z forward.
inline Position view(const Camera &c, Position p) {
  const auto d = sub(p, c.position);
  return {-dot(d, c.left), dot(d, c.up), dot(d, c.forward)};
}
inline ScreenPoint screen(const Camera &c, Position p, int w, int h) {
  const float vertical = std::tan(c.fov * .3f);
  return {w * .5f * (1 + p.x / (p.z * vertical * c.aspect)),
          h * .5f * (1 - p.y / (p.z * vertical))};
}
inline bool project(const Camera &c, Position p, int w, int h,
                    ScreenPoint &out) {
  if (!c.valid || w <= 0 || h <= 0 || !finite(p))
    return false;
  const auto v = view(c, p);
  if (v.z < std::max(.1f, c.nearClip))
    return false;
  out = screen(c, v, w, h);
  return std::isfinite(out.x) && std::isfinite(out.y) && out.x >= 0 &&
         out.y >= 0 && out.x <= w && out.y <= h;
}
// Clip world segments against all five view-frustum planes before division.
// Rings crossing the near plane cannot produce huge inverted screen strokes.
inline bool projectLine(const Camera &c, Position a, Position b, int w, int h,
                        ScreenPoint &pa, ScreenPoint &pb) {
  if (!c.valid || w <= 0 || h <= 0 || !finite(a) || !finite(b))
    return false;
  a = view(c, a);
  b = view(c, b);
  float lo = 0, hi = 1;
  const float ty = std::tan(c.fov * .3f), tx = ty * c.aspect;
  const float n = std::max(.1f, c.nearClip);
  std::array<float, 5> fa{a.z - n, a.z * tx + a.x, a.z * tx - a.x,
                          a.z * ty + a.y, a.z * ty - a.y};
  std::array<float, 5> fb{b.z - n, b.z * tx + b.x, b.z * tx - b.x,
                          b.z * ty + b.y, b.z * ty - b.y};
  for (int i = 0; i < 5; ++i) {
    if (fa[i] < 0 && fb[i] < 0)
      return false;
    if (fa[i] < 0)
      lo = std::max(lo, fa[i] / (fa[i] - fb[i]));
    if (fb[i] < 0)
      hi = std::min(hi, fa[i] / (fa[i] - fb[i]));
  }
  if (lo > hi)
    return false;
  auto at = [&](float t) -> Position {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t};
  };
  pa = screen(c, at(lo), w, h);
  pb = screen(c, at(hi), w, h);
  return std::isfinite(pa.x) && std::isfinite(pa.y) && std::isfinite(pb.x) &&
         std::isfinite(pb.y);
}
} // namespace overlay
