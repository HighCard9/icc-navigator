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
