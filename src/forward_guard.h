#pragma once
#include <cmath>

// Outdoor/slope lookahead can fail for a single frame while turning or while a
// tile edge is sampled. Stop only after consecutive blocked ticks once facing
// has settled.
struct ForwardGuard {
  int blockedAligned = 0;
  void reset() { blockedAligned = 0; }
  bool shouldStop(bool blocked, float headingError, bool outdoor,
                  int alignedTicks = 4) {
    if (!blocked) {
      blockedAligned = 0;
      return false;
    }
    if (std::abs(headingError) > 0.20f)
      return false;
    ++blockedAligned;
    const int needed = outdoor ? alignedTicks : 3;
    return blockedAligned >= needed;
  }
};
