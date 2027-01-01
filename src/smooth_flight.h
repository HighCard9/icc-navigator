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
#include "flight.h"

// Native right-drag couples the camera to player facing and flight pitch.
// Each axis waits for observed movement before issuing another correction.
class SmoothFlight {
  struct Axis {
    float gain = .006f, before = 0;
    int pending = 0, sign = -1;
    uint64_t sent = 0;
    bool calibrated = false;
    int misses = 0;
    float rate = 0;

    int step(float actual, float error, float dt, uint64_t now, bool pitch, bool cruise=false) {
      if (std::abs(error) < std::max(.014f, .7f * gain)) {
        misses = pending = 0;
        rate = 0;
        return 0;
      }
      if (pending) {
        const float change = RouteFollower::angle(actual - before);
        if (std::abs(change) < .001f) {
          if (now - sent < 320)
            return 0;
          pending = 0;
          rate = 0;
          ++misses;
          return 0;
        }
        const float measured = change / pending;
        if (std::abs(measured) >= .0004f && std::abs(measured) <= .06f) {
          if (pitch && !calibrated)
            sign = measured > 0 ? 1 : -1; // inverted mouse supported
          if (measured * sign > 0) {
            gain = calibrated ? .8f * gain + .2f * std::abs(measured)
                              : std::abs(measured);
            calibrated = true;
          }
        }
        misses = 0;
        pending = 0;
      }
      if (misses >= 3) {
        rate = 0;
        return 0;
      }
      const float limit = pitch ? .86f : cruise ? 3.2f : 1.85f;
      const float target = std::clamp(error * 5.5f, -limit, limit);
      if (target * rate < 0)
        rate = 0;
      const float ramp = (pitch ? 4.5f : cruise ? 12.f : 8.f) * dt;
      rate += std::clamp(target - rate, -ramp, ramp);
      const float delta = std::copysign(
          std::min(std::abs(error) * .45f, std::abs(rate) * dt), error);
      const int cap = calibrated ? 48 : 6;
      pending = std::clamp(int(std::round(sign * delta / gain)), -cap, cap);
      if (!pending && std::abs(error) > gain)
        pending = error * sign > 0 ? 1 : -1;
      before = actual;
      sent = now;
      return pending;
    }
  };
  Axis yaw_, pitch_;
  uint64_t last_ = 0;
  bool advancing_ = false;
  uint64_t retryAt_ = 0, lastRetry_ = 0, blockedSince_ = 0;
  bool blocked_ = false;
  unsigned retries_ = 0;

public:
  struct Output {
    int dx = 0, dy = 0;
    bool forward = false, up = false, down = false, back = false;
    float targetPitch = 0;
  };
  void reset(float gain) {
    *this = SmoothFlight{};
    yaw_.gain = pitch_.gain = std::clamp(gain, .0005f, .06f);
    yaw_.calibrated = true;
  }
  bool failed() const { return yaw_.misses >= 3 || pitch_.misses >= 3 || blocked_; }
  const char* fault() const {
    return blocked_ ? "mouse queue" : yaw_.misses >= 3 ? "yaw" : "pitch";
  }
  unsigned retries() const { return retries_; }
  bool recover(uint64_t now) {
    if (lastRetry_ && now-lastRetry_>15000) retries_=0;
    if (retries_>=2) return false;
    lastRetry_=now;
    retryAt_=now+500*++retries_;
    yaw_.pending=pitch_.pending=yaw_.misses=pitch_.misses=0;
    yaw_.rate=pitch_.rate=0;
    last_=blockedSince_=0;
    blocked_=false;
    advancing_=false;
    return true;
  }
  Output step(const ClientState &s, const FlightCommand &cmd, uint64_t now,
              bool ready) {
    Output out;
    if (now<retryAt_) return out;
    if (!ready) {
      if (!blockedSince_) blockedSince_=now;
      blocked_=now-blockedSince_>=1200;
      if (now-blockedSince_>=250) return out;
    } else blockedSince_=0;
    const float dt = last_ && now > last_
        ? std::clamp(float(now - last_) * .001f, .01f, .10f) : .05f;
    last_ = now;
    const bool land = cmd.state == FlightSubState::Land;
    const bool vertical = land || cmd.back || !s.flying ||
                          cmd.state == FlightSubState::Ascend ||
                          cmd.state == FlightSubState::Takeoff;
    const float distance = gatherHorizontal(s.position, cmd.aim);
    const float dz = cmd.aim.z - s.position.z;
    const bool steerSlope = !vertical && cmd.forward && std::abs(dz) > .65f;
    if (steerSlope)
      out.targetPitch = std::atan2(dz, distance);
    const bool steep = std::abs(out.targetPitch) > .95f;
    const bool column = steep && distance < .5f;
    if (ready) {
      out.dx = yaw_.step(s.facing, land ? 0.f : cmd.headingError, dt, now, false,cmd.wideTurn);
      if (s.flying && !cmd.back)
        out.dy = pitch_.step(s.pitch, out.targetPitch - s.pitch, dt, now, true);
      else
        pitch_.pending = pitch_.misses = 0;
    }
    // Hysteresis keeps W down on gentle bends. Stop before a reversal or
    // when pitch is still pointing sharply away from the requested slope.
    const float tolerance = column ? .035f : steep ? .13f :
                            (advancing_ ? .85f : .55f);
    advancing_ = !vertical && cmd.forward && !failed() &&
        std::abs(cmd.headingError) < (cmd.wideTurn ? (advancing_ ? 1.04f : .9f) :
                                                     (advancing_ ? .95f : .52f)) &&
        std::abs(out.targetPitch - s.pitch) < tolerance;
    out.forward = advancing_;
    out.back = cmd.back;
    // Don't add vertical key velocity to a pitched trajectory. While the
    // camera aligns, hold still instead of descending into an unchecked ledge.
    const bool pitchControl = steerSlope && ready && !pitch_.misses &&
        ((dz > 0 && cmd.ascend) || (dz < 0 && cmd.descend));
    out.up = cmd.ascend && !pitchControl;
    out.down = !out.up && cmd.descend && !pitchControl &&
               (land || !advancing_ || distance < 8.f || pitch_.misses);
    if (steep && (!ready || pitch_.misses)) out.forward = false;
    return out;
  }
};
