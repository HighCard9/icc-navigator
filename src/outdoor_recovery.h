#pragma once
#include "movement.h"
#include <cstdint>

// Outdoor-only recovery for Recast cutouts (tree trunks, rocks) and brief
// collision snags. ICC indoor movement keeps the original hard-stop checks.
struct OutdoorGroundRecovery {
  uint64_t offMeshSince = 0;
  static constexpr uint64_t kGraceMs = 5000;

  enum Result { OnMesh, Recover, Grace, Stop };

  void reset() { offMeshSince = 0; }

  Result check(bool outdoor, bool onGround, bool snappedNearby, uint64_t now) {
    if (onGround) {
      offMeshSince = 0;
      return OnMesh;
    }
    if (!outdoor)
      return Stop;
    if (!offMeshSince)
      offMeshSince = now;
    if (snappedNearby)
      return Recover;
    if (now - offMeshSince > kGraceMs)
      return Stop;
    return Grace;
  }
};

class OutdoorUnstick {
  Position samplePos_{};
  uint64_t sampleAt_ = 0, jumpUntil_ = 0, turnUntil_ = 0, maneuverUntil_ = 0;
  float holdFacing_ = 0;
  int side_ = 1;
  int attempts_ = 0;
  bool active_ = false;
  bool jumping_ = false;
  bool finished_ = false;
  bool jumpPulse_ = false;
  bool haveSample_ = false;
  uint64_t activeTurnMs_ = kTurnMs;
  uint64_t activeWalkMs_ = kWalkMs;
  float activeTurnRadians_ = kTurnRadians;

  void beginManeuver(float facing, uint64_t now, float &headingError,
                     bool &forward) {
    active_ = true;
    jumping_ = false;
    side_ = ((attempts_++ - 1) % 2 == 0) ? 1 : -1;
    const bool escalate = attempts_ >= 3;
    activeTurnRadians_ = escalate ? kEscalateTurnRadians : kTurnRadians;
    activeTurnMs_ = kTurnMs;
    activeWalkMs_ = escalate ? kEscalateWalkMs : kWalkMs;
    holdFacing_ =
        RouteFollower::angle(facing + float(side_) * activeTurnRadians_);
    turnUntil_ = now + activeTurnMs_;
    maneuverUntil_ = now + activeTurnMs_ + activeWalkMs_;
    headingError = RouteFollower::angle(holdFacing_ - facing);
    forward = false;
  }

public:
  static constexpr float kStuckYards = 0.5f;
  static constexpr uint64_t kStuckMs = 800;
  static constexpr uint64_t kJumpMs = 450;
  static constexpr uint64_t kTurnMs = 550;
  static constexpr uint64_t kWalkMs = 1600;
  static constexpr float kTurnRadians = 1.4311699866f; // 82 degrees
  static constexpr uint64_t kEscalateWalkMs = 2000;
  static constexpr float kEscalateTurnRadians = 1.7453292520f; // 100 degrees

  void reset() {
    samplePos_ = {};
    sampleAt_ = jumpUntil_ = turnUntil_ = maneuverUntil_ = 0;
    holdFacing_ = 0;
    side_ = 1;
    attempts_ = 0;
    active_ = jumping_ = finished_ = jumpPulse_ = haveSample_ = false;
    activeTurnMs_ = kTurnMs;
    activeWalkMs_ = kWalkMs;
    activeTurnRadians_ = kTurnRadians;
  }
  bool active() const { return active_ || jumping_; }
  bool jumping() const { return jumping_; }
  int lastSide() const { return side_; }
  int attempts() const { return attempts_; }
  float lastTurnRadians() const { return activeTurnRadians_; }
  bool consumeJump() {
    const bool pulse = jumpPulse_;
    jumpPulse_ = false;
    return pulse;
  }
  bool consumeFinished() {
    const bool done = finished_;
    finished_ = false;
    return done;
  }
  void kick(uint64_t now) {
    if (active_ || jumping_)
      return;
    jumping_ = true;
    jumpPulse_ = true;
    jumpUntil_ = now + kJumpMs;
    ++attempts_;
  }

  bool step(Position pos, float facing, bool wantForward, uint64_t now,
            float &headingError, bool &forward) {
    finished_ = false;
    if (jumping_) {
      headingError = 0;
      forward = true;
      if (now >= jumpUntil_) {
        jumping_ = false;
        const bool cleared =
            haveSample_ &&
            RouteFollower::horizontal(pos, samplePos_) >= kStuckYards;
        if (cleared || !haveSample_) {
          sampleAt_ = now;
          samplePos_ = pos;
          haveSample_ = true;
          return false;
        }
        // Jump did not clear a solid trunk: start the wide detour now.
        beginManeuver(facing, now, headingError, forward);
        return true;
      }
      return true;
    }
    if (active_) {
      headingError = RouteFollower::angle(holdFacing_ - facing);
      if (now >= maneuverUntil_) {
        active_ = false;
        finished_ = true;
        sampleAt_ = now;
        samplePos_ = pos;
        haveSample_ = true;
        forward = false;
        return false;
      }
      // Turn first, then walk forward to clear the trunk or rock.
      forward = now >= turnUntil_ || std::abs(headingError) < 0.18f;
      return true;
    }
    if (!wantForward) {
      sampleAt_ = now;
      samplePos_ = pos;
      haveSample_ = true;
      return false;
    }
    if (!haveSample_) {
      sampleAt_ = now;
      samplePos_ = pos;
      haveSample_ = true;
      return false;
    }
    if (RouteFollower::horizontal(pos, samplePos_) >= kStuckYards) {
      sampleAt_ = now;
      samplePos_ = pos;
      return false;
    }
    if (now - sampleAt_ < kStuckMs)
      return false;
    sampleAt_ = now;
    samplePos_ = pos;
    haveSample_ = true;
    // First snag: tap jump to clear roots, rocks, steps and fence lips.
    if (attempts_ == 0) {
      ++attempts_;
      jumping_ = true;
      jumpPulse_ = true;
      jumpUntil_ = now + kJumpMs;
      headingError = 0;
      forward = true;
      return true;
    }
    beginManeuver(facing, now, headingError, forward);
    return true;
  }
};
