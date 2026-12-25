#pragma once
#include "movement.h"
#include "navigation.h"
#include <cstdint>
#include <string>

// Outdoor live rerouting: recover from hill slips instead of hard-stopping on
// the first off-route / Z-drop / stall / forward-guard event.
class LiveReroute {
  uint64_t lastPlan_ = 0;
  int failures_ = 0, stuckPlans_ = 0;
  Position lastPlanPos_{};
  bool havePos_ = false;

public:
  static constexpr uint64_t kPeriodMs = 1200;
  static constexpr int kMaxFailures = 5;
  static constexpr int kMaxStuck = 4;
  static constexpr float kStuckYards = 1.5f;

  void reset(uint64_t now, Position position) {
    lastPlan_ = now;
    failures_ = stuckPlans_ = 0;
    lastPlanPos_ = position;
    havePos_ = true;
  }
  bool periodicDue(uint64_t now) const { return now - lastPlan_ >= kPeriodMs; }
  int failures() const { return failures_; }
  int stuckPlans() const { return stuckPlans_; }
  bool noteFailure() {
    ++failures_;
    return failures_ < kMaxFailures;
  }
  bool noteSuccess(Position position, uint64_t now) {
    failures_ = 0;
    if (havePos_ &&
        RouteFollower::horizontal(position, lastPlanPos_) < kStuckYards)
      ++stuckPlans_;
    else
      stuckPlans_ = 0;
    lastPlanPos_ = position;
    havePos_ = true;
    lastPlan_ = now;
    return stuckPlans_ < kMaxStuck;
  }
};

inline bool liveReplanTrigger(const MotionDecision &decision, bool forwardBlocked,
                              bool guardStop) {
  return decision.replan || guardStop ||
         (forwardBlocked && std::abs(decision.headingError) <= 0.20f);
}
