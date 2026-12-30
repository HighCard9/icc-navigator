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
#include <algorithm>
#include <cmath>
#include <cstdint>

struct WasdKeys {
  bool w = false, a = false, d = false;
  bool any() const { return w || a || d; }
};

// Keyboard steering for unfocused PostMessage WASD. Facing increases to the
// left, so A turns positive heading error and D turns negative error.
class WasdSteering {
public:
  static constexpr float kDefaultTurnRate = 3.14159265f;
  static constexpr float kEnter = 0.12f;
  static constexpr float kExit = 0.045f;
  static constexpr float kSharp = 1.04719755f; // 60 degrees
  static constexpr uint64_t kLeadMs = 90;
  static constexpr uint64_t kSettleMs = 120;
  // Below the sharp-corner W gate so a residual reverse cannot freeze with W
  // off and A/D idle, but high enough to ignore tiny opposite corrections.
  static constexpr float kReverseEnter = 0.16f;
  static constexpr uint64_t kHoldMs = 90;
  static constexpr uint64_t kMinPulseMs = 50;
  static constexpr uint64_t kMaxPulseMs = 80;

private:
  float turnRate_ = kDefaultTurnRate;
  float previousFacing_ = 0;
  uint64_t previousTime_ = 0;
  uint64_t pulseUntil_ = 0, settleUntil_ = 0;
  int turnDir_ = 0; // +1 A, -1 D
  int lastTurnDir_ = 0;
  int reverseTicks_ = 0;
  uint64_t lastReleaseAt_ = 0;
  bool turning_ = false, continuous_ = false, calibrated_ = false;
  bool aHeld_ = false, dHeld_ = false;
  unsigned samples_ = 0;

  float leadRadians() const { return turnRate_ * (float(kLeadMs) / 1000.0f); }
  void releaseTurn() {
    if (turnDir_)
      lastTurnDir_ = turnDir_;
    turning_ = continuous_ = false;
    turnDir_ = 0;
    reverseTicks_ = 0;
    pulseUntil_ = 0;
    aHeld_ = dHeld_ = false;
  }
  void observe(float facing, uint64_t now) {
    if (!previousTime_ || now <= previousTime_) {
      previousFacing_ = facing;
      previousTime_ = now;
      return;
    }
    const float dt = (now - previousTime_) / 1000.0f;
    const float delta = RouteFollower::angle(facing - previousFacing_);
    previousFacing_ = facing;
    previousTime_ = now;
    if (!(aHeld_ || dHeld_) || dt < 0.02f || dt > 0.25f)
      return;
    const float signedRate = (aHeld_ ? delta : -delta) / dt;
    if (signedRate < 1.0f || signedRate > 8.0f)
      return;
    const float mix = samples_ < 3 ? 0.45f : 0.22f;
    turnRate_ = std::clamp((1.0f - mix) * turnRate_ + mix * signedRate, 1.2f,
                           6.5f);
    ++samples_;
    calibrated_ = samples_ >= 2;
  }

public:
  void reset(float facing, uint64_t now = 0) {
    turnRate_ = kDefaultTurnRate;
    previousFacing_ = facing;
    previousTime_ = now;
    pulseUntil_ = settleUntil_ = lastReleaseAt_ = 0;
    turnDir_ = lastTurnDir_ = reverseTicks_ = 0;
    turning_ = continuous_ = calibrated_ = false;
    aHeld_ = dHeld_ = false;
    samples_ = 0;
  }
  void stop() {
    releaseTurn();
    settleUntil_ = lastReleaseAt_ = 0;
    lastTurnDir_ = 0;
  }
  float turnRate() const { return turnRate_; }
  bool calibrated() const { return calibrated_; }
  bool turning() const { return turning_; }

  WasdKeys step(float facing, float headingError, bool wantForward,
                bool faceOnly, uint64_t now) {
    observe(facing, now);
    WasdKeys keys;
    const float error = std::abs(headingError);
    const int dir = headingError > 0 ? 1 : (headingError < 0 ? -1 : 0);
    const float lead = leadRadians();

    if (now < settleUntil_) {
      releaseTurn();
    } else if (turning_) {
      const bool reverseWanted = dir && dir != turnDir_ && error >= kEnter;
      // A single noisy frame above 90 degrees must not slam A<->D. Require two
      // consecutive reverse samples before releasing into the opposite turn.
      if (reverseWanted && error > 1.5707963f)
        ++reverseTicks_;
      else
        reverseTicks_ = 0;
      const bool reverse =
          reverseWanted && (error <= 1.5707963f || reverseTicks_ >= 2);
      const bool insideExit = error <= kExit;
      // Continuous holds release early by the lead window so queued facing
      // updates do not carry the character past the target heading.
      const bool anticipate = continuous_ && error <= std::max(kExit, lead);
      const bool pulseDone = !continuous_ && pulseUntil_ && now >= pulseUntil_;
      if (reverse || insideExit || anticipate || pulseDone || !dir) {
        releaseTurn();
        lastReleaseAt_ = now;
        settleUntil_ = now + kSettleMs;
      }
    } else if (dir && error >= kEnter) {
      // Opposite-direction reversals wait a full settle window so a late
      // facing sample cannot slam A then D (or D then A) on stale error.
      const bool reverseBlocked =
          lastTurnDir_ && dir != lastTurnDir_ && lastReleaseAt_ &&
          now < lastReleaseAt_ + kSettleMs;
      const bool smallReverse =
          lastTurnDir_ && dir != lastTurnDir_ && error < kReverseEnter;
      if (!reverseBlocked && !smallReverse) {
        turning_ = true;
        turnDir_ = dir;
        const float durationMs =
            turnRate_ > 0.1f ? error / turnRate_ * 1000.0f : 0.0f;
        // The movement timer is ~50-63 ms, so 16-80 ms pulses cannot be
        // released on time and overshoot. Hold A/D until heading error
        // falls through the lead/exit window instead.
        (void)durationMs;
        continuous_ = true;
        pulseUntil_ = 0;
      }
    }

    keys.a = turning_ && turnDir_ > 0;
    keys.d = turning_ && turnDir_ < 0;
    aHeld_ = keys.a;
    dHeld_ = keys.d;
    keys.w = wantForward && !faceOnly && error <= kSharp;
    return keys;
  }
};
