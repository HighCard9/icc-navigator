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
#include <cmath>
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
  uint64_t lastJumpAt_ = 0, suppressUntil_ = 0, focusGraceUntil_ = 0;
  uint64_t jumpStartedAt_ = 0, maneuverStartedAt_ = 0;
  float holdFacing_ = 0;
  int side_ = 1;
  int attempts_ = 0;
  bool active_ = false;
  bool jumping_ = false;
  bool finished_ = false;
  bool jumpPulse_ = false;
  bool haveSample_ = false;
  bool jumpedThisStall_ = false;
  float lastStallMs_ = 0;
  float lastStallDisp_ = 0;
  float lastAimError_ = 0;
  const char *lastJumpReason_ = "";

public:
  static constexpr float kStuckYards = 0.5f;
  static constexpr uint64_t kStuckMs = 900;
  static constexpr uint64_t kJumpMs = 450;
  static constexpr uint64_t kJumpCooldownMs = 2500;
  static constexpr uint64_t kTurnMs = 400;
  static constexpr uint64_t kWalkMs = 900;
  static constexpr float kTurnRadians = 0.9599310886f; // 55 degrees
  static constexpr float kAimAlign = 0.436332313f;     // 25 degrees

  void reset() {
    samplePos_ = {};
    sampleAt_ = jumpUntil_ = turnUntil_ = maneuverUntil_ = 0;
    lastJumpAt_ = suppressUntil_ = focusGraceUntil_ = 0;
    jumpStartedAt_ = maneuverStartedAt_ = 0;
    holdFacing_ = 0;
    side_ = 1;
    attempts_ = 0;
    active_ = jumping_ = finished_ = jumpPulse_ = haveSample_ = false;
    jumpedThisStall_ = false;
    lastStallMs_ = lastStallDisp_ = lastAimError_ = 0;
    lastJumpReason_ = "";
  }
  void suppressJumpUntil(uint64_t now) { suppressUntil_ = now; }
  void noteFocusChange(uint64_t now) { focusGraceUntil_ = now + 500; }
  bool inFocusGrace(uint64_t now) const {
    return focusGraceUntil_ && now < focusGraceUntil_;
  }
  bool active() const { return active_ || jumping_; }
  bool jumping() const { return jumping_; }
  int lastSide() const { return side_; }
  int attempts() const { return attempts_; }
  float lastStallMs() const { return lastStallMs_; }
  float lastStallDisp() const { return lastStallDisp_; }
  float lastAimError() const { return lastAimError_; }
  const char *lastJumpReason() const { return lastJumpReason_; }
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
    // Recovery starts with a sidestep. Jump is reserved for a measured
    // W-held stall, never for a generic kick.
    jumpedThisStall_ = true;
    if (attempts_ == 0)
      attempts_ = 1;
    suppressUntil_ = now + 400;
  }

  bool step(Position pos, float facing, bool wHeld, float aimError, uint64_t now,
            float &headingError, bool &forward, bool swimming = false) {
    finished_ = false;
    lastAimError_ = aimError;
    if (jumping_) {
      headingError = 0;
      forward = true;
      const bool jumpDone = now >= jumpUntil_ ||
                            (jumpStartedAt_ && now >= jumpStartedAt_ + 800);
      if (jumpDone) {
        jumping_ = false;
        const float jumped = RouteFollower::horizontal(pos, samplePos_);
        sampleAt_ = now;
        samplePos_ = pos;
        haveSample_ = true;
        // Jump did not free the character. Sidestep immediately rather than
        // sitting in the jump gate.
        if (jumped < kStuckYards && !swimming) {
          beginSidestep(facing, now);
          headingError = RouteFollower::angle(holdFacing_ - facing);
          forward = false;
          return true;
        }
        return false;
      }
      return true;
    }
    if (active_) {
      headingError = RouteFollower::angle(holdFacing_ - facing);
      const bool maneuverDone =
          now >= maneuverUntil_ ||
          (maneuverStartedAt_ && now >= maneuverStartedAt_ + 2000);
      if (maneuverDone) {
        active_ = false;
        finished_ = true;
        sampleAt_ = now;
        samplePos_ = pos;
        haveSample_ = true;
        forward = false;
        return false;
      }
      forward = now >= turnUntil_ || std::abs(headingError) < 0.18f;
      return true;
    }
    if (inFocusGrace(now)) {
      haveSample_ = false;
      sampleAt_ = now;
      samplePos_ = pos;
      lastStallMs_ = 0;
      return false;
    }
    if (!wHeld || std::abs(aimError) > kAimAlign) {
      haveSample_ = false;
      sampleAt_ = now;
      samplePos_ = pos;
      return false;
    }
    if (!haveSample_) {
      sampleAt_ = now;
      samplePos_ = pos;
      haveSample_ = true;
      return false;
    }
    const float disp = RouteFollower::horizontal(pos, samplePos_);
    lastStallDisp_ = disp;
    lastStallMs_ = now >= sampleAt_ ? float(now - sampleAt_) : 0;
    const float stuckYards = swimming ? 0.35f : kStuckYards;
    const uint64_t stuckMs = swimming ? 1600 : kStuckMs;
    if (disp >= stuckYards) {
      if (attempts_ > 0 && disp >= 2.0f) {
        attempts_ = 0;
        jumpedThisStall_ = false;
      }
      sampleAt_ = now;
      samplePos_ = pos;
      return false;
    }
    if (now < sampleAt_ || now - sampleAt_ < stuckMs)
      return false;
    const bool cooled =
        lastJumpAt_ == 0 || now >= lastJumpAt_ + kJumpCooldownMs;
    const bool allowed = now >= suppressUntil_;
    if (!jumpedThisStall_ && (!cooled || !allowed) && !swimming)
      return false;
    sampleAt_ = now;
    samplePos_ = pos;
    haveSample_ = true;
    if (!swimming && !jumpedThisStall_ && cooled && allowed) {
      ++attempts_;
      jumpedThisStall_ = true;
      jumping_ = true;
      jumpPulse_ = true;
      jumpStartedAt_ = now;
      jumpUntil_ = now + kJumpMs;
      lastJumpAt_ = now;
      lastJumpReason_ = "W held, aligned, <0.5 yd for >=0.9 s";
      headingError = 0;
      forward = true;
      return true;
    }
    beginSidestep(facing, now);
    headingError = RouteFollower::angle(holdFacing_ - facing);
    forward = false;
    return true;
  }

private:
  void beginSidestep(float facing, uint64_t now) {
    active_ = true;
    side_ = (attempts_ % 2 == 1) ? 1 : -1;
    const float turn = attempts_ <= 2 ? kTurnRadians
                       : attempts_ <= 4 ? 1.5707963f
                                        : 2.35619449f;
    ++attempts_;
    holdFacing_ = RouteFollower::angle(facing + float(side_) * turn);
    turnUntil_ = now + kTurnMs;
    maneuverUntil_ = now + kTurnMs + kWalkMs;
    maneuverStartedAt_ = now;
  }
};
