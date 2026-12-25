#pragma once
#include "client_state.h"
#include "outdoor_lookahead.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>

struct MotionDecision {
  bool forward = false;
  int turn = 0; // +1 left (increasing facing), -1 right.
  bool arrived = false;
  bool replan = false;
  std::string stopReason;
  std::string replanReason;
  size_t waypoint = 0;
  float headingError = 0;
};

class RouteFollower {
  std::vector<Position> points_;
  size_t next_ = 0;
  uint64_t previousTime_ = 0, progressTime_ = 0;
  uint64_t guid_ = 0;
  Position previous_{};
  float bestDistance_ = 1e9f, bestTurnError_ = 4;
  bool wasTurning_ = false, active_ = false;
  bool forward_ = false, keyboardTurns_ = false, liveReplan_ = false;
  bool planar_ = false;
  uint64_t settleUntil_ = 0;
  WalkableChord chordClear_;

  static Position mix(Position a, Position b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t};
  }
  Position lookahead(Position from) const {
    if (points_.empty())
      return from;
    if (next_ >= points_.size())
      return points_.back();
    if (liveReplan_)
      return outdoorLookaheadTarget(from, points_, next_, chordClear_);
    const float remainToEnd = [&] {
      float d = horizontal(from, points_[next_]);
      for (size_t i = next_; i + 1 < points_.size(); ++i)
        d += horizontal(points_[i], points_[i + 1]);
      return d;
    }();
    const float bend = upcomingBend(from);
    float look = bend > 0.55f ? 1.8f : std::clamp(remainToEnd, 2.6f, 5.2f);
    Position cursor = from;
    float left = look;
    size_t i = next_ ? next_ - 1 : 0;
    // Start from the current projected segment so pursuit stays on the path.
    if (next_ > 0) {
      Position a = points_[next_ - 1], b = points_[next_];
      float dx = b.x - a.x, dy = b.y - a.y;
      float length2 = dx * dx + dy * dy;
      float t = length2 > 1e-6f ? std::clamp(((from.x - a.x) * dx +
                                              (from.y - a.y) * dy) /
                                                 length2,
                                             0.0f, 1.0f)
                                : 0;
      cursor = mix(a, b, t);
      i = next_ - 1;
    } else {
      cursor = points_.front();
      i = 0;
    }
    while (i + 1 < points_.size() && left > 0.01f) {
      Position target = points_[i + 1];
      float span = horizontal(cursor, target);
      if (span >= left)
        return mix(cursor, target, left / std::max(span, 1e-4f));
      left -= span;
      cursor = target;
      ++i;
    }
    return points_.back();
  }
  float upcomingBend(Position from) const {
    if (next_ + 1 >= points_.size())
      return 0;
    Position a = from, b = points_[next_], c = points_[next_ + 1];
    float h1 = std::atan2(b.y - a.y, b.x - a.x);
    float h2 = std::atan2(c.y - b.y, c.x - b.x);
    return std::abs(angle(h2 - h1));
  }

public:
  static float horizontal(Position a, Position b) {
    return std::hypot(a.x - b.x, a.y - b.y);
  }
  static float angle(float value) {
    return std::remainder(value, 6.28318530718f);
  }
  void begin(const std::vector<Position> &points, const ClientState &s,
             uint64_t now) {
    points_ = points;
    next_ = points.size() > 1 ? 1 : 0;
    previousTime_ = progressTime_ = now;
    guid_ = s.guid;
    previous_ = s.position;
    bestDistance_ = 1e9f;
    bestTurnError_ = 4;
    wasTurning_ = false;
    forward_ = false;
    settleUntil_ = 0;
    active_ = !points.empty();
  }
  void setKeyboardTurns(bool keyboard) { keyboardTurns_ = keyboard; }
  void setLiveReplan(bool enabled) { liveReplan_ = enabled; }
  void setPlanar(bool planar) { planar_ = planar; }
  void setChordClear(WalkableChord chordClear) {
    chordClear_ = std::move(chordClear);
  }
  bool active() const { return active_; }
  bool forwarding() const { return forward_; }
  size_t waypoint() const { return next_; }
  Position pursuitTarget(Position from) const { return lookahead(from); }
  void stop() { active_ = false; }
  float distanceToRoute(Position p) const {
    if (points_.empty())
      return 1e9f;
    if (points_.size() == 1)
      return horizontal(p, points_.front());
    float best = 1e9f;
    const size_t begin = next_ ? next_ - 1 : 0;
    for (size_t i = begin; i + 1 < points_.size(); ++i) {
      Position a = points_[i], b = points_[i + 1];
      float dx = b.x - a.x, dy = b.y - a.y;
      float length2 = dx * dx + dy * dy;
      float t = length2 > 1e-6f ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) /
                                                 length2,
                                             0.0f, 1.0f)
                                : 0;
      best = std::min(best, horizontal(p, mix(a, b, t)));
    }
    return best;
  }
  void advancePastPassed(const ClientState &s,
                         const WalkableChord &chordClear = {}) {
    if (points_.size() < 2)
      return;
    const float fx = std::cos(s.facing), fy = std::sin(s.facing);
    const WalkableChord &check = chordClear ? chordClear : chordClear_;
    // Skip leading waypoints that sit on top of or behind a moving character.
    // The final destination is never skipped. A nearby trunk-avoidance corner
    // stays active when the shortcut chord to the following waypoint fails
    // the walkable/clearance check.
    while (next_ + 1 < points_.size()) {
      const Position &wp = points_[next_];
      const float dist = horizontal(s.position, wp);
      const float ahead =
          (wp.x - s.position.x) * fx + (wp.y - s.position.y) * fy;
      if (ahead < 0.0f) {
        ++next_;
        continue;
      }
      if (dist <= 4.0f) {
        if (check && !check(s.position, points_[next_ + 1]))
          break;
        ++next_;
        continue;
      }
      break;
    }
  }
  void replace(const std::vector<Position> &points, const ClientState &s,
               uint64_t now) {
    const bool keepForward = forward_;
    points_ = points;
    next_ = points.size() > 1 ? 1 : 0;
    previousTime_ = progressTime_ = now;
    previous_ = s.position;
    bestDistance_ = 1e9f;
    bestTurnError_ = 4;
    wasTurning_ = false;
    settleUntil_ = 0;
    active_ = !points.empty();
    if (!active_ || points.size() < 2) {
      forward_ = false;
      return;
    }
    advancePastPassed(s);
    const Position &pursuit =
        next_ < points_.size() ? points_[next_] : points_.back();
    float heading =
        angle(std::atan2(pursuit.y - s.position.y, pursuit.x - s.position.x) -
              s.facing);
    // Keep W if the new heading is still aligned after a slip recovery.
    forward_ = keepForward && std::abs(heading) < 0.35f;
  }
  MotionDecision step(const ClientState &s, uint64_t now) {
    MotionDecision d;
    auto fail = [&](const char *reason) {
      active_ = false;
      d.forward = false;
      d.turn = 0;
      d.replan = false;
      d.stopReason = reason;
      return d;
    };
    auto recover = [&](const char *reason) {
      if (!liveReplan_)
        return fail(reason);
      d.forward = false;
      d.turn = 0;
      d.replan = true;
      d.replanReason = reason;
      previous_ = s.position;
      previousTime_ = now;
      progressTime_ = now;
      bestDistance_ = 1e9f;
      bestTurnError_ = 4;
      return d;
    };
    if (!active_)
      return fail("Movement is not active.");
    if (!s.valid || !s.health || s.guid != guid_)
      return fail("Character readings unavailable, character changed, or "
                  "health is zero.");
    if (now < previousTime_ || now - previousTime_ > 250)
      return fail("Movement update timed out.");
    if (!std::isfinite(s.position.x) || !std::isfinite(s.position.y) ||
        !std::isfinite(s.position.z) || !std::isfinite(s.facing))
      return fail("Invalid position or facing.");
    float dt = (now - previousTime_) / 1000.0f;
    if (horizontal(s.position, previous_) > std::max(2.0f, dt * 14.0f) ||
        (!planar_ && std::abs(s.position.z - previous_.z) > 4))
      return recover("Position jumped unexpectedly. Recalculate the route.");
    if (liveReplan_ && !planar_ && std::abs(s.position.z - previous_.z) > 2.5f)
      return recover("Height dropped after a hill or ledge slip.");
    previous_ = s.position;
    previousTime_ = now;
    const size_t previousWaypoint = next_;
    while (next_ < points_.size()) {
      float radius = next_ + 1 == points_.size() ? 0.8f : 0.85f;
      if (horizontal(s.position, points_[next_]) > radius ||
          (!planar_ && std::abs(s.position.z - points_[next_].z) > 1.5f))
        break;
      ++next_;
      bestDistance_ = 1e9f;
      bestTurnError_ = 4;
      progressTime_ = now;
    }
    d.waypoint = next_;
    if (next_ == points_.size()) {
      active_ = false;
      d.arrived = true;
      return d;
    }
    auto pursuit = lookahead(s.position);
    auto target = points_[next_];
    auto from = points_[next_ ? next_ - 1 : 0];
    float dx = target.x - from.x, dy = target.y - from.y;
    float length2 = dx * dx + dy * dy;
    float t = length2 > 1e-6f ? std::clamp(((s.position.x - from.x) * dx +
                                            (s.position.y - from.y) * dy) /
                                               length2,
                                           0.0f, 1.0f)
                              : 0;
    Position projected{from.x + t * dx, from.y + t * dy,
                       from.z + t * (target.z - from.z)};
    const float offRoute = liveReplan_ ? 4.0f : 3.0f;
    if (horizontal(s.position, projected) > offRoute ||
        (!planar_ && std::abs(s.position.z - projected.z) > 3))
      return recover("Character left the planned ground route. Recalculate.");
    d.headingError =
        angle(std::atan2(pursuit.y - s.position.y, pursuit.x - s.position.x) -
              s.facing);
    float error = std::abs(d.headingError);
    const float bend = upcomingBend(s.position);
    const bool sharp =
        error > 0.72f || (horizontal(s.position, target) < 2.2f && bend > 1.05f);
    // Gentle curves keep W down and steer with lookahead. Only a sharp corner
    // releases W, and even then the settle window is short.
    if (forward_ && (sharp || (next_ != previousWaypoint && error > 0.28f &&
                               bend > 0.85f))) {
      forward_ = false;
      settleUntil_ = now + 90;
    }
    if (!forward_ && now >= settleUntil_ && error < (sharp ? 0.08f : 0.22f))
      forward_ = true;
    d.turn = error > 0.028f && now >= settleUntil_
                 ? (d.headingError > 0 ? 1 : -1)
                 : 0;
    d.forward = forward_;
    float distance = horizontal(s.position, target);
    if (!d.forward) {
      if (!wasTurning_ || error < bestTurnError_ - 0.025f) {
        progressTime_ = now;
        bestTurnError_ = error;
      }
      if (now - progressTime_ > (liveReplan_ ? 2000 : 3000))
        return recover(keyboardTurns_
                           ? "Keyboard turning is not responding. Check A/D "
                             "bindings and close game menus."
                           : "Mouse turning is not responding. Check mouselook "
                             "and close game menus.");
    } else {
      if (wasTurning_ || distance < bestDistance_ - 0.15f) {
        progressTime_ = now;
        bestDistance_ = distance;
      }
      if (now - progressTime_ > (liveReplan_ ? 2000 : 3000))
        return recover("No forward progress. Check W binding or an obstacle.");
    }
    wasTurning_ = !d.forward;
    return d;
  }
};

// Adapt relative mouse pulses to observed facing changes, rather than assume
// one fixed in-game mouse sensitivity. Positive mouse X turns facing negative.
class MouseSteering {
  float radiansPerPixel_ = 0.006f, previousFacing_ = 0;
  int previousPixels_ = 0, lastCommand_ = 0;
  uint64_t issued_ = 0, clock_ = 0, changedAt_ = 0;
  float lastObservedFacing_ = 0;
  bool responseSeen_ = false, calibrated_ = false, blocksForward_ = false;
  unsigned cleanResponses_ = 0;
  bool turning_ = false;

public:
  void reset(float facing, float calibratedGain = 0.006f,
             bool calibrated = false) {
    radiansPerPixel_ = std::clamp(calibratedGain, 0.0005f, 0.06f);
    previousFacing_ = facing;
    previousPixels_ = 0;
    lastCommand_ = 0;
    issued_ = clock_ = changedAt_ = 0;
    lastObservedFacing_ = facing;
    responseSeen_ = blocksForward_ = turning_ = false;
    calibrated_ = calibrated;
    cleanResponses_ = 0;
  }
  bool blocksForward() const { return blocksForward_; }
  int step(float facing, float headingError, bool turn, uint64_t now = 0) {
    if (!now)
      now = clock_ + 50;
    clock_ = now;
    float changed = RouteFollower::angle(facing - previousFacing_);
    if (previousPixels_) {
      // Only one unobserved correction at a time. Repeating pulses against
      // stale facing was causing overshoot when the background client lagged.
      if (changed * previousPixels_ >= -0.00001f)
        return 0;
      // A large pulse can be reflected over several game frames. Wait for a
      // stable facing sample before learning gain or issuing another pulse.
      if (!responseSeen_ || std::abs(RouteFollower::angle(
                                facing - lastObservedFacing_)) > .001f) {
        responseSeen_ = true;
        lastObservedFacing_ = facing;
        changedAt_ = now;
        return 0;
      }
      if (now - changedAt_ < 40)
        return 0;
      float observed = std::abs(changed / previousPixels_);
      if (observed > 0.0002f && observed < 0.08f) {
        const float ratio = observed / radiansPerPixel_;
        if (ratio < .5f || ratio > 2.f) {
          calibrated_ = false;
          cleanResponses_ = 0;
        } else if (++cleanResponses_ >= 2)
          calibrated_ = true;
        radiansPerPixel_ = std::clamp(observed, .0005f, .06f);
      }
      blocksForward_ = false;
      previousPixels_ = 0;
    }
    if (now - issued_ < 40)
      return 0;
    int pixels = 0;
    const float absError = std::abs(headingError);
    if (!turn || absError < (turning_ ? 0.022f : 0.038f)) {
      turning_ = false;
    } else {
      turning_ = true;
      const bool large = calibrated_ && absError > .35f;
      const bool strong = absError > .20f;
      const float gain = large ? 0.90f : (calibrated_ ? 0.70f : 0.45f);
      const float cap = large ? 1.2f : (strong ? 0.55f : 0.12f);
      const float radians = std::min(absError * gain, cap);
      // Retain the working native bridge's 120-pixel limit. Uncalibrated
      // foreground input starts with small pulses until gain is observed.
      float magnitude = std::clamp(
          radians / radiansPerPixel_, 1.f,
          large ? 120.f : (strong ? (calibrated_ ? 80.f : 40.f) : 16.f));
      int wanted =
          static_cast<int>(std::round(magnitude)) * (headingError > 0 ? -1 : 1);
      // Rate-limit increases so straight segments stay steady, but always
      // allow a large pulse to shrink once the heading error drops.
      if (!strong && lastCommand_ && wanted * lastCommand_ > 0 &&
          std::abs(wanted) > std::abs(lastCommand_)) {
        const int maxStep = calibrated_ ? 8 : 6;
        if (std::abs(wanted) > std::abs(lastCommand_) + maxStep)
          wanted = lastCommand_ + (wanted > 0 ? maxStep : -maxStep);
      }
      pixels = wanted;
    }
    previousFacing_ = facing;
    previousPixels_ = pixels;
    lastCommand_ = pixels;
    if (pixels) {
      issued_ = now;
      responseSeen_ = false;
      blocksForward_ = absError > .18f;
    } else {
      blocksForward_ = false;
    }
    return pixels;
  }
};
