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
