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
#include "navigation.h"
#include <cmath>
#include <cstdint>
#include <vector>

// Harvest may start only after the character has actually stopped. A gather
// cast is cancelled by movement, so the interact waits for a short still window.
struct HarvestStopGate {
  static constexpr float kMaxDisplacement = 0.05f;
  static constexpr float kMaxSpeed = 0.25f;
  static constexpr int kStillTicks = 3;
  static constexpr uint64_t kStillMs = 200;
  static constexpr uint64_t kTimeoutMs = 1500;

  bool active = false;
  bool haveSample = false;
  Position last{};
  uint64_t startedAt = 0;
  uint64_t stillSince = 0;
  int stillTicks = 0;
  float speed = 0;
  float displacement = 0;
  uint64_t waitedMs = 0;
  bool timedOut = false;

  void reset() { *this = HarvestStopGate{}; }

  void begin(uint64_t now) {
    reset();
    active = true;
    startedAt = now;
  }

  uint64_t lastAt = 0;

  bool stillHeld(uint64_t now) const {
    return stillTicks > 0 && now >= stillSince &&
           now - stillSince >= kStillMs &&
           (stillTicks >= kStillTicks || now - stillSince >= kStillMs);
  }

  bool update(Position pos, uint64_t now, uint64_t dtMs = 0) {
    (void)dtMs;
    if (!active)
      begin(now);
    waitedMs = now >= startedAt ? now - startedAt : 0;
    if (!haveSample) {
      last = pos;
      lastAt = now;
      haveSample = true;
      speed = 0;
      displacement = 0;
      // A live sample that is already stationary starts the still window.
      stillTicks = 1;
      stillSince = now;
      timedOut = false;
      return false;
    }
    const float dx = pos.x - last.x, dy = pos.y - last.y, dz = pos.z - last.z;
    displacement = std::sqrt(dx * dx + dy * dy + dz * dz);
    const uint64_t elapsed = now > lastAt ? now - lastAt : 0;
    const float dt = elapsed > 0 ? float(elapsed) / 1000.f : 0.05f;
    speed = displacement / dt;
    last = pos;
    lastAt = now;
    const bool still =
        displacement <= kMaxDisplacement && speed <= kMaxSpeed;
    if (still) {
      if (!stillTicks)
        stillSince = now;
      ++stillTicks;
    } else {
      stillTicks = 0;
      stillSince = 0;
    }
    const bool held = stillHeld(now);
    // Timeout only when the character never settled. A stationary wait is
    // ready from the still window and must not be reported as a timeout.
    timedOut = !held && waitedMs >= kTimeoutMs;
    // A landed character that is no longer moving must not sit in the stop
    // gate for many seconds. Speed and displacement of zero are enough once
    // the still window has elapsed.
    const bool settled = speed <= kMaxSpeed && displacement <= kMaxDisplacement &&
                         waitedMs >= kStillMs;
    return held || timedOut || settled;
  }

  bool ready() const {
    const bool settled = haveSample && speed <= kMaxSpeed &&
                         displacement <= kMaxDisplacement &&
                         waitedMs >= kStillMs;
    return timedOut || settled ||
           (stillTicks >= kStillTicks && waitedMs >= kStillMs);
  }
};

inline float harvestHorizontal(Position a, Position b) {
  return std::hypot(a.x - b.x, a.y - b.y);
}

// A slope stall slides in Z while horizontal progress stays small.
inline bool slopeStall(Position before, Position now, float horizontalLimit = 0.6f,
                       float verticalLimit = 0.35f) {
  return harvestHorizontal(before, now) <= horizontalLimit &&
         std::fabs(now.z - before.z) >= verticalLimit;
}

// Back downhill along the path already walked. Returns false when no earlier
// point is both behind the character and lower than the current position.
inline bool downhillBackoffPoint(const std::vector<Position> &path, Position here,
                                 Position &out) {
  if (path.size() < 2)
    return false;
  size_t nearest = 0;
  float best = 1e9f;
  for (size_t i = 0; i < path.size(); ++i) {
    const float d = harvestHorizontal(path[i], here);
    if (d < best) {
      best = d;
      nearest = i;
    }
  }
  for (size_t i = nearest; i > 0; --i) {
    const Position &candidate = path[i - 1];
    if (candidate.z + 0.15f < here.z &&
        harvestHorizontal(candidate, here) >= 2.0f) {
      out = candidate;
      return true;
    }
  }
  return false;
}
