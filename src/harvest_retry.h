#pragma once
#include "gather_nodes.h"
#include "harvest_bridge.h"
#include <cstdint>

// DLL harvest retries must not fire every movement tick, and a dropped
// target must never produce a guid=0 interact.
inline constexpr uint64_t kDllHarvestRetryBackoffMs = 500;
inline constexpr float kDllHarvestCloserYards = 0.25f;

struct DllHarvestRetryGate {
  bool retry = false;
  uint64_t guid = 0;
  uint64_t lastCallAt = 0;
  int lastResult = HarvestIdle;
  Position lastPlayer{};
  Position lastNode{};
  bool haveSample = false;

  void clear() {
    retry = false;
    guid = 0;
    lastCallAt = 0;
    lastResult = HarvestIdle;
    lastPlayer = {};
    lastNode = {};
    haveSample = false;
  }

  void noteTarget(uint64_t liveGuid) {
    if (!liveGuid || (guid && liveGuid != guid))
      clear();
    guid = liveGuid;
  }

  void noteIssued(uint64_t liveGuid, uint64_t now, Position player,
                  Position node) {
    guid = liveGuid;
    lastCallAt = now;
    lastPlayer = player;
    lastNode = node;
    haveSample = true;
  }

  void noteResult(int result) {
    lastResult = result;
    retry = guid != 0 && result != HarvestOk;
  }

  bool shouldIssue(uint64_t liveGuid, uint64_t now, Position player,
                   Position node, bool firstForGuid) const {
    if (!liveGuid)
      return false;
    if (firstForGuid)
      return true;
    if (!retry || guid != liveGuid)
      return false;
    if (lastResult == HarvestOutOfRange) {
      const bool waited =
          lastCallAt && now >= lastCallAt &&
          now - lastCallAt >= kDllHarvestRetryBackoffMs;
      bool closer = false;
      if (haveSample) {
        const float before = gatherDistance3d(lastPlayer, lastNode);
        const float after = gatherDistance3d(player, node);
        closer = after + kDllHarvestCloserYards < before;
      }
      return closer || waited;
    }
    const bool waited = lastCallAt && now >= lastCallAt &&
                        now - lastCallAt >= kDllHarvestRetryBackoffMs;
    return waited;
  }
};

inline bool gatherHoldRouteWhileAirborne(bool falling, uint64_t lastJumpAt,
                                         uint64_t now,
                                         uint64_t holdMs = 800) {
  if (falling)
    return true;
  return lastJumpAt && now >= lastJumpAt && now - lastJumpAt < holdMs;
}
