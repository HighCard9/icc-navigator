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
#include "movement.h"
#include "navigation.h"
#include <cstdint>
#include <string>

// Outdoor live rerouting: recover from hill slips instead of hard-stopping on
// the first off-route / Z-drop / stall / forward-guard event.
class LiveReroute {
  uint64_t lastPlan_ = 0, stuckWindowStart_ = 0;
  int failures_ = 0, stuckPlans_ = 0;
  Position lastPlanPos_{};
  bool havePos_ = false;

public:
  static constexpr uint64_t kPeriodMs = 9000;
  static constexpr uint64_t kMinReplanIntervalMs = 1000;
  static constexpr uint64_t kStuckWindowMs = 3500;
  static constexpr int kMaxFailures = 5;
  static constexpr int kMaxStuck = 4;
  static constexpr float kStuckYards = 2.0f;
  static constexpr float kOnRouteYards = 3.0f;

  void reset(uint64_t now, Position position) {
    lastPlan_ = stuckWindowStart_ = now;
    failures_ = stuckPlans_ = 0;
    lastPlanPos_ = position;
    havePos_ = true;
  }
  bool periodicDue(uint64_t now) const { return now - lastPlan_ >= kPeriodMs; }
  bool replanReady(uint64_t now) const {
    return now - lastPlan_ >= kMinReplanIntervalMs;
  }
  bool shouldPeriodicReplan(uint64_t now, float routeDistance,
                            bool progressing) const {
    if (!periodicDue(now) || !replanReady(now))
      return false;
    // Stay on a gentle refresh only when the character has actually left the
    // current corridor or stopped making forward progress.
    if (routeDistance <= kOnRouteYards && progressing)
      return false;
    return true;
  }
  int failures() const { return failures_; }
  int stuckPlans() const { return stuckPlans_; }
  bool noteFailure() {
    ++failures_;
    return failures_ < kMaxFailures;
  }
  bool noteSuccess(Position position, uint64_t now) {
    failures_ = 0;
    lastPlan_ = now;
    if (!havePos_) {
      lastPlanPos_ = position;
      stuckWindowStart_ = now;
      havePos_ = true;
      return true;
    }
    // Rapid back-to-back replans while sprinting must not look like a trap.
    // Count a stuck window only after real elapsed time with almost no travel.
    if (now - stuckWindowStart_ >= kStuckWindowMs) {
      if (RouteFollower::horizontal(position, lastPlanPos_) < kStuckYards)
        ++stuckPlans_;
      else
        stuckPlans_ = 0;
      lastPlanPos_ = position;
      stuckWindowStart_ = now;
    }
    return stuckPlans_ < kMaxStuck;
  }
};

inline bool liveReplanTrigger(const MotionDecision &decision, bool forwardBlocked,
                              bool guardStop) {
  return decision.replan || guardStop ||
         (forwardBlocked && std::abs(decision.headingError) <= 0.20f);
}
