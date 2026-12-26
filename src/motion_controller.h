#pragma once
#include "client_state.h"
#include "movement.h"
#include "navigation.h"
#include "vmap_collision.h"
#include "outdoor_recovery.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

// Unified outdoor/indoor route driver. One control order per tick:
// validate -> unstick -> along-track progress -> bend-aware lookahead ->
// mesh probe -> stall/off-route -> steering intent.
struct MotionCommand {
  bool forward = false;
  bool jump = false;
  int turn = 0;
  float headingError = 0;
  bool arrived = false;
  bool replan = false;
  std::string stopReason;
  std::string replanReason;
  std::string jumpReason;
  std::string forwardGate;
  std::string vmapHit;
  bool vmapJumpable = false;
  bool swimming = false;
  float lateralOffset = 0;
  uint64_t replanAgeMs = 0;
  size_t waypoint = 0;
  int unstickAttempts = 0;
  float stallMs = 0;
  float stallDisp = 0;
  Position aim{};
  bool aimSet = false;
};

class MotionController {
  std::vector<Position> points_;
  std::vector<float> prefix_;
  size_t next_ = 0;
  uint64_t previousTime_ = 0, progressTime_ = 0, lastPlan_ = 0;
  uint64_t guid_ = 0;
  Position previous_{};
  float bestAlong_ = -1e9f;
  bool active_ = false, outdoor_ = false, keyboardTurns_ = false;
  bool wantProgress_ = false;
  float lastHeading_ = 0;
  bool haveHeading_ = false;
  OutdoorUnstick unstick_;
  Position unstickAnchor_{};
  bool haveUnstickAnchor_ = false;
  bool haveDetour_ = false;
  float detourYaw_ = 0;
  bool swimming_ = false;
  bool wasSwimming_ = false;
  bool snapLeg_ = false;
  uint64_t lastReplanAt_ = 0;
  uint64_t lastAllowAt_ = 0;
  std::string lastReplanCause_;
  uint64_t reasonWindowAt_ = 0;
  int reasonCount_ = 0;
  uint64_t offRouteSince_ = 0;
  float startSnap_ = 0;
  float lastLateral_ = 0;
  bool probeBlocked_ = false;
  Position progressPos_{};
  bool haveProgressPos_ = false;

  static Position mix(Position a, Position b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t};
  }
  void rebuildPrefix() {
    prefix_.assign(points_.size(), 0);
    for (size_t i = 1; i < points_.size(); ++i)
      prefix_[i] = prefix_[i - 1] + RouteFollower::horizontal(points_[i - 1],
                                                             points_[i]);
  }
  struct Proj {
    size_t seg = 0;
    float t = 0, s = 0, dist = 1e9f;
    Position point{};
  };
  Proj project(Position p) const {
    Proj best;
    if (points_.empty())
      return best;
    if (points_.size() == 1) {
      best.point = points_.front();
      best.dist = RouteFollower::horizontal(p, points_.front());
      return best;
    }
    auto consider = [&](size_t begin, size_t end) {
      for (size_t i = begin; i < end; ++i) {
        Position a = points_[i], b = points_[i + 1];
        float dx = b.x - a.x, dy = b.y - a.y;
        float len2 = dx * dx + dy * dy;
        float t = len2 > 1e-6f
                      ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / len2,
                                   0.f, 1.f)
                      : 0.f;
        Position q = mix(a, b, t);
        float d = RouteFollower::horizontal(p, q);
        if (d < best.dist) {
          best.seg = i;
          best.t = t;
          best.point = q;
          best.dist = d;
          best.s = prefix_[i] + t * RouteFollower::horizontal(a, b);
        }
      }
    };
    const size_t begin = next_ > 8 ? next_ - 8 : 0;
    const size_t end = std::min(points_.size() - 1, next_ + 16);
    consider(begin, end);
    // Long centerline routes can leave the local window after a replace or a
    // dense bend. Fall back to the whole polyline when the local snap is poor.
    if (best.dist > 2.8f)
      consider(0, points_.size() - 1);
    return best;
  }
  float bendAt(size_t i) const {
    if (i == 0 || i + 1 >= points_.size())
      return 0;
    Position a = points_[i - 1], b = points_[i], c = points_[i + 1];
    float h1 = std::atan2(b.y - a.y, b.x - a.x);
    float h2 = std::atan2(c.y - b.y, c.x - b.x);
    return std::abs(RouteFollower::angle(h2 - h1));
  }
  Position lookahead(Position from, const Proj &pr) const {
    if (points_.empty())
      return from;
    if (next_ >= points_.size())
      return points_.back();
    const float remain = std::max(0.f, prefix_.back() - pr.s);
    float look = outdoor_ ? 3.3f : 2.8f;
    const float distCorner =
        next_ < points_.size() ? RouteFollower::horizontal(from, points_[next_])
                               : remain;
    const float bend = bendAt(next_);
    // Keep the carrot on the incoming segment until the corner is close.
    // A 4.5-6 yd outdoor carrot cut 90-degree bends into trunks and walls.
    if (bend > 0.55f && distCorner < 5.5f)
      look = std::min(look, std::max(1.15f, distCorner * 0.50f));
    if (remain < look)
      look = remain;
    float left = look;
    Position cursor = pr.point;
    size_t i = pr.seg;
    while (i + 1 < points_.size() && left > 0.01f) {
      Position target = points_[i + 1];
      float span = RouteFollower::horizontal(cursor, target);
      if (span >= left)
        return mix(cursor, target, left / std::max(span, 1e-4f));
      left -= span;
      cursor = target;
      ++i;
    }
    return points_.back();
  }
  void advanceAlong(Position from, const Proj &pr) {
    while (next_ < points_.size()) {
      const bool last = next_ + 1 == points_.size();
      const float radius = last ? 0.95f : 1.15f;
      const float dist = RouteFollower::horizontal(from, points_[next_]);
      const bool passedAlong =
          !prefix_.empty() && pr.s + 0.20f >= prefix_[next_] && dist < 2.4f;
      if (dist <= radius || passedAlong) {
        ++next_;
        continue;
      }
      break;
    }
  }
  void skipBehindAlongTrack(Position from) {
    auto pr = project(from);
    while (next_ + 1 < points_.size()) {
      if (!prefix_.empty() && prefix_[next_] + 0.35f < pr.s &&
          RouteFollower::horizontal(from, points_[next_]) < 3.5f)
        ++next_;
      else
        break;
    }
  }

public:
  void setOutdoor(bool outdoor) { outdoor_ = outdoor; }
  void noteFocusChange(uint64_t now) { unstick_.noteFocusChange(now); }
  bool swimming() const { return swimming_; }
  void setSnapLeg(bool snap) { snapLeg_ = snap; }
  void setStartSnap(float snap) { startSnap_ = std::max(0.f, snap); }
  float lastLateral() const { return lastLateral_; }
  uint64_t lastReplanAge(uint64_t now) const {
    return lastReplanAt_ && now >= lastReplanAt_ ? now - lastReplanAt_ : 0;
  }
  void noteRouteApplied(uint64_t now) { lastReplanAt_ = now; }
  bool allowReplan(uint64_t now, const std::string &reason) {
    if (lastAllowAt_ && now >= lastAllowAt_ && now - lastAllowAt_ < 1000)
      return false;
    if (reason == lastReplanCause_ && reasonWindowAt_ && now >= reasonWindowAt_ &&
        now - reasonWindowAt_ < 10000) {
      if (reasonCount_ >= 3) {
        unstick_.kick(now);
        return false;
      }
      ++reasonCount_;
    } else {
      reasonWindowAt_ = now;
      reasonCount_ = 1;
    }
    lastAllowAt_ = now;
    lastReplanCause_ = reason;
    return true;
  }
  void setKeyboardTurns(bool keyboard) { keyboardTurns_ = keyboard; }
  bool active() const { return active_; }
  bool forwarding() const { return wantProgress_; }
  size_t waypoint() const { return next_; }
  const std::vector<Position> &points() const { return points_; }
  void stop() {
    active_ = false;
    wantProgress_ = false;
    unstick_.reset();
  }
  float distanceToRoute(Position p) const { return project(p).dist; }
  Position pursuitTarget(Position from) const {
    return lookahead(from, project(from));
  }

  void begin(const std::vector<Position> &points, const ClientState &s,
             uint64_t now) {
    points_ = points;
    rebuildPrefix();
    next_ = points.size() > 1 ? 1 : 0;
    previousTime_ = progressTime_ = lastPlan_ = now;
    guid_ = s.guid;
    previous_ = s.position;
    bestAlong_ = -1e9f;
    active_ = !points.empty();
    wantProgress_ = false;
    unstick_.reset();
    haveUnstickAnchor_ = false;
    haveHeading_ = false;
    snapLeg_ = false;
    offRouteSince_ = 0;
    probeBlocked_ = false;
    progressPos_ = s.position;
    haveProgressPos_ = true;
    lastReplanAt_ = now;
    lastAllowAt_ = 0;
    if (active_)
      skipBehindAlongTrack(s.position);
  }

  void replace(const std::vector<Position> &points, const ClientState &s,
               uint64_t now) {
    points_ = points;
    rebuildPrefix();
    next_ = points.size() > 1 ? 1 : 0;
    previousTime_ = now;
    previous_ = s.position;
    lastPlan_ = now;
    progressTime_ = now;
    bestAlong_ = -1e9f;
    progressPos_ = s.position;
    haveProgressPos_ = true;
    lastReplanAt_ = now;
    active_ = !points.empty();
    unstick_.suppressJumpUntil(now + 1000);
    if (active_)
      skipBehindAlongTrack(s.position);
  }

  MotionCommand step(const ClientState &s, uint64_t now, Navigation *nav,
                     VmapCollision *vmaps = nullptr) {
    MotionCommand d;
    auto fail = [&](const char *reason) {
      active_ = false;
      wantProgress_ = false;
      d.stopReason = reason;
      return d;
    };
    auto recover = [&](const char *reason) {
      if (!outdoor_)
        return fail(reason);
      d.replan = true;
      d.replanReason = reason;
      previous_ = s.position;
      previousTime_ = now;
      progressTime_ = now;
      if (!points_.empty()) {
        auto prHold = project(s.position);
        d.aim = lookahead(s.position, prHold);
        d.aimSet = true;
        if (!std::isfinite(d.aim.x) || !std::isfinite(d.aim.y)) {
          d.aim = points_[std::min(next_, points_.size() - 1)];
        }
      }
      return d;
    };
    if (!active_)
      return fail("Movement is not active.");
    if (!s.valid || !s.health || s.guid != guid_)
      return fail("Character readings unavailable, character changed, or "
                  "health is zero.");
    const uint64_t timeoutMs = outdoor_ ? 800 : 250;
    if (now < previousTime_ || now - previousTime_ > timeoutMs) {
      if (outdoor_ && now >= previousTime_ && now - previousTime_ <= 1500)
        return recover("Movement update delayed. Recalculate the route.");
      return fail("Movement update timed out.");
    }
    if (!std::isfinite(s.position.x) || !std::isfinite(s.position.y) ||
        !std::isfinite(s.position.z) || !std::isfinite(s.facing))
      return fail("Invalid position or facing.");
    float dt = (now - previousTime_) / 1000.0f;
    if (RouteFollower::horizontal(s.position, previous_) >
            std::max(2.0f, dt * 14.0f) ||
        std::abs(s.position.z - previous_.z) > 4)
      return recover("Position jumped unexpectedly. Recalculate the route.");
    previous_ = s.position;
    previousTime_ = now;

    auto pr = project(s.position);
    advanceAlong(s.position, pr);
    d.waypoint = next_;
    if (next_ >= points_.size()) {
      active_ = false;
      wantProgress_ = false;
      d.arrived = true;
      return d;
    }

    lastLateral_ = pr.dist;
    d.lateralOffset = pr.dist;
    d.replanAgeMs = lastReplanAge(now);
    const float offRoute =
        snapLeg_ ? 8.0f : (outdoor_ ? 3.5f + startSnap_ : 3.0f);
    const float offZ = snapLeg_ ? 6.0f : 3.5f;
    const bool off = pr.dist > offRoute ||
                     std::abs(s.position.z - pr.point.z) > offZ;
    if (off) {
      if (!offRouteSince_)
        offRouteSince_ = now;
      if (now >= offRouteSince_ && now - offRouteSince_ >= 700)
        return recover("Character left the planned ground route. Recalculate.");
    } else {
      offRouteSince_ = 0;
    }
    if (snapLeg_ && next_ > 1)
      snapLeg_ = false;

    // Unstick owns the tick while a jump/sidestep is running.
    float unstickError = 0;
    bool unstickForward = false;
    swimming_ = outdoor_ && nav && nav->waterAt(s.position);
    d.swimming = swimming_;
    if (unstick_.active()) {
      unstick_.step(s.position, s.facing, true, 0.f, now, unstickError,
                    unstickForward, swimming_);
      d.headingError = unstickError;
      d.forward = unstickForward;
      d.turn = std::abs(d.headingError) > 0.04f
                   ? (d.headingError > 0 ? 1 : -1)
                   : 0;
      d.jump = unstick_.consumeJump();
      d.unstickAttempts = unstick_.attempts();
      d.stallMs = unstick_.lastStallMs();
      d.stallDisp = unstick_.lastStallDisp();
      d.forwardGate = "unstick maneuver";
      wantProgress_ = d.forward;
      if (!points_.empty()) {
        d.aim = lookahead(s.position, pr);
        d.aimSet = true;
      }
      if (unstick_.consumeFinished()) {
        d.replan = outdoor_;
        d.replanReason = "Unstick maneuver finished; rebuild the route.";
      }
      return d;
    }

    Position pursuit = lookahead(s.position, pr);
    d.aim = pursuit;
    d.aimSet = true;
    float rawHeading =
        std::atan2(pursuit.y - s.position.y, pursuit.x - s.position.x);
    if (haveHeading_ && keyboardTurns_ &&
        std::abs(RouteFollower::angle(rawHeading - s.facing)) < 0.50f) {
      float delta = RouteFollower::angle(rawHeading - lastHeading_);
      rawHeading =
          RouteFollower::angle(lastHeading_ + std::clamp(delta, -0.22f, 0.22f));
    }
    lastHeading_ = rawHeading;
    haveHeading_ = true;
    d.headingError = RouteFollower::angle(rawHeading - s.facing);
    const float error = std::abs(d.headingError);
    const float bend = bendAt(next_);
    const bool sharp = error > 0.70f ||
                       (RouteFollower::horizontal(s.position, points_[next_]) <
                            2.4f &&
                        bend > 1.00f);
    d.turn = error > 0.030f ? (d.headingError > 0 ? 1 : -1) : 0;
    // Turn in place through sharp corners so a 50 ms WASD tick cannot walk
    // through the bend and then hunt left/right.
    d.forward = error < (sharp ? 0.18f : 0.42f);
    if (error > 0.42f)
      d.forward = false;
    if (!d.forward)
      d.forwardGate = sharp ? "sharp corner: turn in place"
                            : "heading error withheld W";
    else
      d.forwardGate = "aligned; W allowed";
    if (snapLeg_ && error < 1.2f) {
      d.forward = true;
      d.forwardGate = "off-mesh snap leg; forward relaxed";
    }

    bool blocked = false;
    if (nav && d.forward && !swimming_ && !snapLeg_) {
      Position ahead{s.position.x + 1.15f * std::cos(s.facing),
                     s.position.y + 1.15f * std::sin(s.facing), s.position.z};
      Position grounded;
      if (nav->pick(ahead.x, ahead.y, s.position.z, grounded))
        ahead.z = grounded.z;
      blocked = !nav->walkableSegment(s.position, ahead);
      probeBlocked_ = blocked;
      if (blocked)
        d.forwardGate = "mesh probe advisory";
    }

    bool tallVmap = false;
    if (vmaps && outdoor_) {
      vmaps->prepare(s.position);
      auto probe = [&](float yaw, float dist, float height) {
        Position to{s.position.x + dist * std::cos(yaw),
                    s.position.y + dist * std::sin(yaw), s.position.z + height};
        Position from = s.position;
        from.z += height;
        return vmaps->raycast(from, to);
      };
      const float look = 3.2f;
      auto waist = probe(s.facing, look, VmapCollision::kWaistYards);
      auto knee = probe(s.facing, look, VmapCollision::kKneeYards);
      Position pathTo = points_[std::min(next_, points_.size() - 1)];
      pathTo.z = s.position.z;
      float pathYaw = std::atan2(pathTo.y - s.position.y, pathTo.x - s.position.x);
      auto pathWaist = probe(pathYaw, look, VmapCollision::kWaistYards);
      VmapHit hit = waist.hit ? waist : (pathWaist.hit ? pathWaist : knee);
      if (hit.hit) {
        auto high = probe(s.facing, look, VmapCollision::kJumpClearYards);
        hit.jumpable = knee.hit && !waist.hit && !high.hit;
        hit.obstacleTop = hit.jumpable ? knee.point.z : hit.point.z;
        vmaps->rememberHit(hit);
        d.vmapHit = hit.model;
        d.vmapJumpable = hit.jumpable;
        tallVmap = !hit.jumpable;
        if (tallVmap) {
          if (!haveDetour_) {
            auto left = probe(s.facing + 1.15f, look, VmapCollision::kWaistYards);
            auto right = probe(s.facing - 1.15f, look, VmapCollision::kWaistYards);
            float side = !left.hit ? 1.f : (!right.hit ? -1.f : 1.f);
            detourYaw_ = RouteFollower::angle(s.facing + side * 1.5707963f);
            haveDetour_ = true;
          }
          d.headingError = RouteFollower::angle(detourYaw_ - s.facing);
          d.turn = d.headingError > 0 ? 1 : -1;
          auto stepClear = probe(detourYaw_, 1.4f, VmapCollision::kWaistYards);
          d.forward = std::abs(d.headingError) < 0.28f && !stepClear.hit;
          d.forwardGate = "vmap obstacle: steer around";
        } else {
          haveDetour_ = false;
          if (d.forward && hit.jumpable) {
            d.forwardGate = "low vmap obstacle; jump only after a real stall";
          }
        }
      }
    }

    // Jump/unstick only after W was actually allowed and the character is
    // aligned. Mesh-edge or lookahead blocks alone must not hop.
    if (outdoor_) {
      float dummyErr = d.headingError;
      bool dummyFwd = d.forward;
      if (unstick_.step(s.position, s.facing, d.forward, d.headingError, now,
                        dummyErr, dummyFwd, swimming_)) {
        d.headingError = dummyErr;
        d.forward = dummyFwd;
        d.turn = std::abs(d.headingError) > 0.04f
                     ? (d.headingError > 0 ? 1 : -1)
                     : 0;
        d.jump = unstick_.consumeJump();
        if (d.jump && (tallVmap || swimming_)) {
          d.jump = false;
          d.jumpReason.clear();
        }
        if (swimming_) {
          d.forwardGate = "swimming; surface heading";
          d.jump = false;
        }
        if (d.jump)
          d.jumpReason = unstick_.lastJumpReason();
        d.unstickAttempts = unstick_.attempts();
        d.stallMs = unstick_.lastStallMs();
        d.stallDisp = unstick_.lastStallDisp();
        d.forwardGate = d.jump ? "unstick jump" : "unstick sidestep";
        wantProgress_ = d.forward;
        haveUnstickAnchor_ = true;
        unstickAnchor_ = s.position;
        if (!d.aimSet && !points_.empty()) {
          d.aim = pursuit;
          d.aimSet = true;
        }
        return d;
      }
      d.unstickAttempts = unstick_.attempts();
      d.stallMs = unstick_.lastStallMs();
      d.stallDisp = unstick_.lastStallDisp();
    } else if (!outdoor_) {
      // Indoor keeps the original hard mesh stop via the caller.
    }

    if (haveUnstickAnchor_ &&
        RouteFollower::horizontal(s.position, unstickAnchor_) > 2.2f) {
      unstick_.reset();
      haveUnstickAnchor_ = false;
    }

    if (pr.s > bestAlong_ + 0.18f) {
      bestAlong_ = pr.s;
      progressTime_ = now;
      progressPos_ = s.position;
      haveProgressPos_ = true;
    } else if (pr.dist <= offRoute && haveProgressPos_ &&
               RouteFollower::horizontal(s.position, progressPos_) >= 1.2f) {
      // On-route travel still counts when a winding centerline keeps the
      // projected s from climbing after a replan.
      progressTime_ = now;
      progressPos_ = s.position;
    }
    if (swimming_ && d.forward)
      d.forwardGate = "swimming; surface heading";
    if (wasSwimming_ && !swimming_)
      unstick_.suppressJumpUntil(now + 700);
    wasSwimming_ = swimming_;

    const uint64_t progressLimit =
        swimming_ ? 3600 : (outdoor_ ? 2200 : 3000);
    if (now - progressTime_ > progressLimit)
      return recover(keyboardTurns_
                         ? "No forward progress. Check W/A/D bindings or an "
                           "obstacle."
                         : "No forward progress. Check W binding or an "
                           "obstacle.");

    // Probe misses are advisory. Replan only when the character is also not
    // advancing along the route.
    if (blocked && outdoor_ && error <= 0.22f && now >= progressTime_ &&
        now - progressTime_ > 700 && now - lastPlan_ > 900)
      return recover("Forward path is blocked by the ground mesh.");

    wantProgress_ = d.forward;
    d.waypoint = next_;
    if (!d.aimSet && !points_.empty()) {
      d.aim = points_[std::min(next_, points_.size() - 1)];
      d.aimSet = true;
    }
    return d;
  }
};
