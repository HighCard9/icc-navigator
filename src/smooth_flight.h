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

    int step(float actual, float error, float dt, uint64_t now, bool pitch) {
      if (pending) {
        const float change = RouteFollower::angle(actual - before);
        if (std::abs(change) < .001f) {
          if (now - sent < 320)
            return 0;
          pending = 0;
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
      if (std::abs(error) < std::max(.012f, .6f * gain) || misses >= 3)
        return 0;
      const float limit = (pitch ? 1.05f : 2.1f) * dt;
      const float delta = std::clamp(error * (1.f - std::exp(-7.f * dt)),
                                     -limit, limit);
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
  bool failed() const { return yaw_.misses >= 3 || pitch_.misses >= 3; }
  Output step(const ClientState &s, const FlightCommand &cmd, uint64_t now,
              bool ready) {
    Output out;
    const float dt = last_ && now > last_
        ? std::clamp(float(now - last_) * .001f, .01f, .10f) : .05f;
    last_ = now;
    const bool land = cmd.state == FlightSubState::Land;
    const bool vertical = land || cmd.back || !s.flying ||
                          cmd.state == FlightSubState::Ascend ||
                          cmd.state == FlightSubState::Takeoff;
    const float distance = gatherHorizontal(s.position, cmd.aim);
    const float dz = cmd.aim.z - s.position.z;
    if (!vertical && std::abs(dz) > .65f)
      out.targetPitch = std::clamp(std::atan2(dz, std::max(4.f, distance)),
                                   -.95f, .95f);
    if (ready) {
      out.dx = yaw_.step(s.facing, land ? 0.f : cmd.headingError, dt, now, false);
      if (s.flying && !cmd.back)
        out.dy = pitch_.step(s.pitch, out.targetPitch - s.pitch, dt, now, true);
      else
        pitch_.pending = 0;
    }
    // Hysteresis keeps W down on gentle bends. Stop before a reversal or
    // when pitch is still pointing sharply away from the requested slope.
    advancing_ = !vertical && cmd.forward && !failed() &&
        std::abs(cmd.headingError) < (advancing_ ? .95f : .52f) &&
        std::abs(out.targetPitch - s.pitch) < (advancing_ ? .85f : .55f);
    out.forward = advancing_;
    out.back = cmd.back;
    out.up = cmd.ascend && (vertical || !advancing_ || dz > distance);
    out.down = !out.up && cmd.descend && (land || (!advancing_ && distance < 4.f));
    return out;
  }
};
