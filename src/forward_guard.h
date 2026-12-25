#pragma once
#include "navigation.h"
#include <algorithm>
#include <cmath>

// Outdoor/slope lookahead can fail for a single frame while turning or while a
// tile edge is sampled. Stop only after consecutive blocked ticks. Aim-directed
// probes stay honest while turning: a cutout on the route is not ignored just
// because heading error is still large.
struct ForwardGuard {
  int blockedAligned = 0;
  void reset() { blockedAligned = 0; }
  bool shouldStop(bool blocked, float headingError, bool outdoor,
                  int alignedTicks = 4) {
    if (!blocked) {
      blockedAligned = 0;
      return false;
    }
    ++blockedAligned;
    const bool turning = std::abs(headingError) > 0.20f;
    const int needed =
        outdoor ? alignedTicks + (turning ? 1 : 0) : (turning ? 4 : 3);
    return blockedAligned >= needed;
  }
};

inline Position aimDirectedProbe(Position from, Position aim, float facing,
                                 float yards = 3.0f) {
  const float dx = aim.x - from.x, dy = aim.y - from.y;
  const float length = std::hypot(dx, dy);
  if (length < 0.05f) {
    return {from.x + yards * std::cos(facing),
            from.y + yards * std::sin(facing), from.z};
  }
  const float step = std::min(yards, length);
  return {from.x + dx / length * step, from.y + dy / length * step, from.z};
}

inline bool outdoorUnstickClearsForwardBlock(bool unstickActive) {
  return unstickActive;
}
