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
#include "client_state.h"
#include "gather_nodes.h"
#include "patrol_loop.h"
#include "wasd_steering.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

// WoW 3.3.5a 12340 movement flags. Flying is MOVEMENTFLAG_FLYING.
inline constexpr uint32_t kMoveFlagPitchUp = 0x00000040;
inline constexpr uint32_t kMoveFlagPitchDown = 0x00000080;
inline constexpr uint32_t kMoveFlagFalling = 0x00001000;
inline constexpr uint32_t kMoveFlagSwimming = 0x00200000;
inline constexpr uint32_t kMoveFlagAscending = 0x00400000;
inline constexpr uint32_t kMoveFlagDescending = 0x00800000;
inline constexpr uint32_t kMoveFlagCanFly = 0x01000000;
inline constexpr uint32_t kMoveFlagFlying = 0x02000000;

inline constexpr float kFlightArriveYards = 12.f;
inline constexpr float kFlightLookaheadYards = 48.f;
inline constexpr float kFlightVerticalDeadband = 1.6f;
inline constexpr float kFlightVerticalEnterYards = 4.2f;
inline constexpr float kFlightVerticalExitYards = 1.1f;
inline constexpr uint64_t kFlightVerticalHoldMs = 320;
inline constexpr float kFlightTakeoffClearYards = 10.f;
inline constexpr float kFlightLandClearYards = 5.5f;
inline constexpr float kFlightSafeClearYards = 14.f;
inline constexpr float kFlightCruiseClearYards = 8.f;
inline constexpr float kFlightCanopyGapYards = 6.f;
inline constexpr float kFlightApproachHorizYards = 22.f;
inline constexpr float kFlightLandFarYards = 14.f;
inline constexpr float kFlightObstacleLookYards = 28.f;
inline constexpr float kFlightStuckYards = 1.4f;
inline constexpr uint64_t kFlightStuckMs = 1200;
inline constexpr uint64_t kFlightRecoverMs = 1600;

enum class FlightSubState {
  Idle,
  Mount,
  Takeoff,
  Ascend,
  Cruise,
  Descend,
  Land,
  StuckRecover
};

inline const char *flightSubStateName(FlightSubState state) {
  switch (state) {
  case FlightSubState::Mount:
    return "Mount";
  case FlightSubState::Takeoff:
    return "Takeoff";
  case FlightSubState::Ascend:
    return "Ascend";
  case FlightSubState::Cruise:
    return "Cruise";
  case FlightSubState::Descend:
    return "Descend";
  case FlightSubState::Land:
    return "Land";
  case FlightSubState::StuckRecover:
    return "StuckRecover";
  default:
    return "Idle";
  }
}

struct FlightObservation {
  Position position{};
  float facing = 0;
  float pitch = 0;
  bool mounted = false;
  bool flying = false;
  bool canFly = false;
  bool falling = false;
  bool swimming = false;
  bool inCombat = false;
  bool valid = false;
};

struct FlightCommand {
  bool wideTurn = false;
  FlightSubState state = FlightSubState::Idle;
  bool forward = false;
  bool ascend = false;
  bool descend = false;
  bool back = false;
  bool mount = false;
  bool arrived = false;
  float headingError = 0;
  float dist3d = 0;
  Position aim{};
  std::string status;
  std::string event;
};

inline bool flightCapable(const ClientState &s) {
  return s.mounted || s.canFly || s.flying;
}

inline bool flightCapable(const FlightObservation &o) {
  return o.mounted || o.canFly || o.flying;
}

inline FlightObservation flightObservationFrom(const ClientState &s) {
  FlightObservation o;
  o.position = s.position;
  o.facing = s.facing;
  o.pitch = s.pitch;
  o.mounted = s.mounted;
  o.flying = s.flying;
  o.canFly = s.canFly;
  o.falling = s.falling;
  o.swimming = s.swimming;
  o.inCombat = s.inCombat;
  o.valid = s.valid;
  return o;
}

inline float flightHeadingError(Position from, Position to, float facing) {
  return RouteFollower::angle(std::atan2(to.y - from.y, to.x - from.x) - facing);
}

inline bool flightVerticalDeparture(FlightSubState state) {
  return state == FlightSubState::Mount || state == FlightSubState::Takeoff ||
         state == FlightSubState::Ascend || state == FlightSubState::StuckRecover;
}

// Limit sudden target swaps on cruise replans. The caller must check the
// new chord for collisions before using it. Never blend across a reversal.
inline Position flightBlendAim(Position here, Position previous, Position next,
                               float seconds) {
  const float range = gatherHorizontal(here, next);
  if (range < 5.f || gatherHorizontal(here, previous) < 4.f ||
      seconds <= 0.f || seconds > .15f)
    return next;
  const float yaw = std::atan2(previous.y - here.y, previous.x - here.x);
  const float change = flightHeadingError(here, next, yaw);
  const float step = 4.f * seconds;
  if (std::abs(change) <= step || std::abs(change) > 1.45f)
    return next;
  const float angle = yaw + std::copysign(step, change);
  const float reach = std::min(range, 8.f);
  return {here.x + reach * std::cos(angle), here.y + reach * std::sin(angle),
          here.z + (next.z - here.z) * reach / range};
}

inline Position flightLookahead(const PatrolLoop &loop, float sProg,
                                float lookahead = kFlightLookaheadYards) {
  return loop.pointAt(sProg + lookahead);
}

inline bool flightArrived3d(Position player, Position goal,
                            float yards = kFlightArriveYards) {
  return gatherDistance3d(player, goal) <= yards;
}

inline bool flightCanCommitLand(float horiz, float dz) {
  return horiz <= 4.0f && dz <= 10.f && dz >= -1.5f;
}

inline bool flightPassedWaypoint(Position player, Position waypoint,
                                 Position next, float arriveYards) {
  if (gatherDistance3d(player, waypoint) <= arriveYards)
    return true;
  const float ax = next.x - waypoint.x, ay = next.y - waypoint.y;
  const float bx = player.x - waypoint.x, by = player.y - waypoint.y;
  const float len2 = ax * ax + ay * ay;
  if (len2 < 1.f)
    return gatherDistance3d(player, waypoint) <= arriveYards * 1.4f;
  const float along = (bx * ax + by * ay) / len2;
  return along > 0.15f && gatherDistance3d(player, waypoint) <= arriveYards * 1.8f;
}

inline void applyTransitAltitude(FlightCommand &fly, float currentZ,
                                 float transit, bool checkedPatrol) {
  // A RouteForge climb can gain well over six yards within one lookahead.
  // Keep its target for the 3D planner even when the low lane is flat.
  if (fly.aim.z + 1.f < transit && transit <= currentZ + 6.f) {
    fly.aim.z = transit;
    fly.ascend = currentZ + 1.5f < transit;
    fly.descend = false;
  } else if (!checkedPatrol && fly.aim.z > currentZ + 6.f) {
    fly.aim.z = currentZ;
    fly.ascend = false;
  }
}

// Shorten pursuit on tight bends. A long chord across a switchback can
// point behind the player even when the next segment is straight ahead.
inline Position flightPursuit(const PatrolLoop &loop, float progress) {
  const Position start = loop.pointAt(progress);
  // Fade out distant samples as the bend tightens. A hard cutoff used
  // to move the aim by six yards from one tick to the next.
  float reach = 12.f;
  float weight = 1.f;
  for (float d = 18.f; d <= kFlightLookaheadYards; d += 6.f) {
    const Position end = loop.pointAt(progress + d);
    const Position mid = loop.pointAt(progress + d * .5f);
    const float deviation = std::hypot(mid.x - .5f * (start.x + end.x),
                                       mid.y - .5f * (start.y + end.y));
    float t = std::clamp((6.f-deviation)/3.f,0.f,1.f);
    weight = std::min(weight,t*t*(3.f-2.f*t));
    reach += 6.f*weight;
    if (weight == 0.f) break;
  }
  return loop.pointAt(progress + reach);
}

class FlightController {
  FlightSubState state_ = FlightSubState::Idle;
  Position lastPos_{};
  uint64_t lastMoveAt_ = 0;
  uint64_t recoverUntil_ = 0;
  bool haveLaunch_ = false;
  uint64_t cruiseAt_ = 0;
  uint64_t takeoffAt_ = 0;
  float takeoffZ_ = 0;
  float takeoffClearZ_ = -1e9f;
  bool haveLast_ = false;
  std::string lastEvent_;
  int vertHold_ = 0;
  uint64_t vertSince_ = 0;
  float cruiseZ_ = 0;
  bool haveCruiseZ_ = false;

  void applyVertical(FlightCommand &cmd, float dz, uint64_t now) {
    const bool holding = vertHold_ != 0 && vertSince_ && now >= vertSince_ &&
                         now - vertSince_ < kFlightVerticalHoldMs;
    if (vertHold_ > 0) {
      if (dz > kFlightVerticalExitYards || holding) {
        cmd.ascend = true;
        cmd.descend = false;
        return;
      }
      vertHold_ = 0;
    } else if (vertHold_ < 0) {
      if (dz < -kFlightVerticalExitYards || holding) {
        cmd.descend = true;
        cmd.ascend = false;
        return;
      }
      vertHold_ = 0;
    }
    if (dz > kFlightVerticalEnterYards) {
      vertHold_ = 1;
      vertSince_ = now;
      cmd.ascend = true;
      cmd.descend = false;
    } else if (dz < -kFlightVerticalEnterYards) {
      vertHold_ = -1;
      vertSince_ = now;
      cmd.descend = true;
      cmd.ascend = false;
    } else {
      cmd.ascend = cmd.descend = false;
    }
  }

  void noteMotion(Position pos, uint64_t now) {
    if (!haveLast_ || gatherDistance3d(pos, lastPos_) >= kFlightStuckYards) {
      lastPos_ = pos;
      lastMoveAt_ = now;
      haveLast_ = true;
    }
  }
  bool stalled(uint64_t now) const {
    return haveLast_ && lastMoveAt_ && now >= lastMoveAt_ &&
           now - lastMoveAt_ >= kFlightStuckMs;
  }
  bool recoverIfStalled(const FlightObservation &obs, FlightCommand &cmd,
                        uint64_t now) {
    noteMotion(obs.position, now);
    // Phase handlers set their intended state each tick. Keep the escape
    // deadline independent so the first yard of movement cannot cancel it.
    // Takeoff and ascend must recover even before MOVEMENTFLAG_FLYING is set.
    if (!obs.flying && state_ != FlightSubState::Takeoff &&
        state_ != FlightSubState::Ascend) {
      recoverUntil_ = 0;
      return false;
    }
    // A landing drop can hover or sink slowly. Climbing out would stall the
    // touchdown the harvest needs.
    if (state_ == FlightSubState::Land) {
      recoverUntil_ = 0;
      return false;
    }
    // Yaw-in-place does not move the character. That is not a stall.
    // Keep an active escape running even if the heading is still off.
    // Vertical movement is independent of yaw. A turn toward the route
    // must not keep restarting the lift watchdog under a canopy.
    if (!recoverUntil_ && state_ != FlightSubState::Takeoff &&
        state_ != FlightSubState::Ascend &&
        std::abs(cmd.headingError) > 0.45f) {
      lastMoveAt_ = now;
      lastPos_ = obs.position;
      return false;
    }
    if (recoverUntil_ && now >= recoverUntil_) {
      recoverUntil_ = 0;
      lastMoveAt_ = now;
      lastPos_ = obs.position;
      lastEvent_ = cmd.event = "recover";
      return false;
    }
    if (!recoverUntil_) {
      if (!stalled(now))
        return false;
      recoverUntil_ = now + kFlightRecoverMs;
      vertHold_ = 0;
      lastEvent_ = cmd.event = "stuck";
    }
    cmd.state = FlightSubState::StuckRecover;
    cmd.forward = false;
    cmd.descend = false;
    cmd.ascend = true;
    cmd.back = true;
    cmd.headingError = 0.8f;
    cmd.status = "Flight snag; backing out and climbing to clear sky.";
    return true;
  }

public:
  void reset() {
    state_ = FlightSubState::Idle;
    lastPos_ = {};
    lastMoveAt_ = recoverUntil_ = cruiseAt_ = 0;
    haveLaunch_ = false;
    takeoffZ_ = 0;
    haveLast_ = false;
    lastEvent_.clear();
    vertHold_ = 0;
    vertSince_ = 0;
    cruiseZ_ = 0;
    haveCruiseZ_ = false;
    takeoffAt_ = 0;
    takeoffClearZ_ = -1e9f;
  }
  void setTakeoffClearZ(float clearZ) { takeoffClearZ_ = clearZ; }
  FlightSubState state() const { return state_; }
  const std::string &lastEvent() const { return lastEvent_; }

  FlightCommand steerToward(const FlightObservation &obs, Position aim,
                            uint64_t now, bool allowForward = true) {
    FlightCommand cmd;
    cmd.aim = aim;
    cmd.dist3d = gatherDistance3d(obs.position, aim);
    cmd.headingError = flightHeadingError(obs.position, aim, obs.facing);
    applyVertical(cmd, aim.z - obs.position.z, now);
    cmd.forward = allowForward && std::abs(cmd.headingError) <= WasdSteering::kSharp;
    if (recoverIfStalled(obs, cmd, now))
      return cmd;
    cmd.state = state_;
    return cmd;
  }

  FlightCommand takeoff(const FlightObservation &obs, Position cruiseAim,
                        uint64_t now, bool mountEnabled) {
    FlightCommand cmd;
    cmd.aim = cruiseAim;
    cmd.dist3d = gatherDistance3d(obs.position, cruiseAim);
    if (!obs.valid) {
      cmd.status = "Waiting for live character readings before takeoff.";
      cmd.state = state_;
      return cmd;
    }
    // Druid Flight Form sets canFly without UNIT_FIELD_MOUNTDISPLAYID.
    // Pressing the mount/form key again cancels Flight Form.
    if (!flightCapable(obs)) {
      state_ = FlightSubState::Mount;
      cmd.state = state_;
      cmd.mount = mountEnabled;
      cmd.status = mountEnabled ? "Mounting the flying mount."
                                : "Flying route needs a flying mount key.";
      lastEvent_ = "mount";
      cmd.event = "mount";
      return cmd;
    }
    if (!obs.flying) {
      if (!haveLaunch_ || state_ == FlightSubState::Mount) {
        haveLaunch_ = true;
        haveCruiseZ_ = haveLast_ = false;
        recoverUntil_ = 0;
        vertHold_ = 0;
        takeoffZ_ = obs.position.z;
        takeoffAt_ = now;
        lastEvent_ = "takeoff";
        cmd.event = "takeoff";
      }
      state_ = FlightSubState::Takeoff;
      cmd.state = state_;
      cmd.ascend = true;
      cmd.forward = false;
      cmd.status = "Taking off; jumping into flight.";
      if (recoverIfStalled(obs, cmd, now))
        return cmd;
      if (takeoffAt_ && now >= takeoffAt_ && now - takeoffAt_ >= 12000) {
        cmd.back = true;
        cmd.ascend = true;
        cmd.status = "Takeoff exceeded 12 s; backing out and climbing clear.";
        cmd.event = "takeoff-timeout";
      }
      return cmd;
    }
    // A distant waypoint may be high above a basin. Finish the local
    // launch first and leave the rest of the climb to cruise steering.
    float clearZ = haveLaunch_
        ? std::max(takeoffZ_ + kFlightTakeoffClearYards, cruiseAim.z - 2.f)
        : cruiseAim.z - 2.f;
    if (takeoffClearZ_ > -1e8f)
      clearZ = std::max(clearZ, takeoffClearZ_);
    if (haveLaunch_)
      clearZ = std::min(clearZ, takeoffZ_ + kFlightSafeClearYards);
    if (obs.position.z + 0.4f < clearZ) {
      state_ = FlightSubState::Ascend;
      cmd.state = state_;
      cmd.ascend = true;
      cmd.forward = false;
      cmd.headingError = flightHeadingError(obs.position, cruiseAim, obs.facing);
      cmd.status = "Ascending clear of ground and trees.";
      lastEvent_ = "ascend";
      cmd.event = cmd.event.empty() ? "ascend" : cmd.event;
      if (recoverIfStalled(obs, cmd, now))
        return cmd;
      return cmd;
    }
    haveLaunch_ = false;
    state_ = FlightSubState::Cruise;
    cmd = steerToward(obs, cruiseAim, now, true);
    if (cmd.back)
      return cmd;
    cmd.status = "Cruising the flying route.";
    return cmd;
  }

  FlightCommand cruise(const FlightObservation &obs, const PatrolLoop &loop,
                       float sProg, uint64_t now) {
    if (!obs.flying || !flightCapable(obs))
      return takeoff(obs, flightLookahead(loop, sProg), now, true);
    state_ = FlightSubState::Cruise;
    Position aim = flightPursuit(loop, sProg);
    if (!haveCruiseZ_ || now < cruiseAt_ || now - cruiseAt_ > 1000) {
      cruiseZ_ = aim.z;
      haveCruiseZ_ = true;
    } else {
      // Match the old 62 ms response independently of the tick rate.
      const float alpha = -std::expm1(-float(now - cruiseAt_) / 411.f);
      cruiseZ_ += alpha * (aim.z - cruiseZ_);
    }
    cruiseAt_ = now;
    aim.z = cruiseZ_;
    auto cmd = steerToward(obs, aim, now, true);
    if (cmd.back)
      return cmd;
    cmd.arrived = flightArrived3d(obs.position, loop.pointAt(sProg),
                                  kFlightArriveYards);
    cmd.status = "Flying waypoint  dist3d=" + std::to_string(int(cmd.dist3d));
    return cmd;
  }

  FlightCommand descendTo(const FlightObservation &obs, Position node,
                          uint64_t now) {
    haveCruiseZ_ = false;
    const float horiz = gatherHorizontal(obs.position, node);
    const float dz = obs.position.z - node.z;
    if (!obs.flying) {
      if (horiz > kFlightLandFarYards ||
          gatherDistance3d(obs.position, node) > 6.5f) {
        state_ = FlightSubState::Takeoff;
        FlightCommand cmd;
        cmd.state = state_;
        cmd.aim = {node.x, node.y,
                   std::max(obs.position.z + 8.f, node.z + kFlightSafeClearYards)};
        cmd.dist3d = gatherDistance3d(obs.position, node);
        cmd.ascend = true;
        cmd.descend = false;
        cmd.forward = false;
        cmd.status = "Grounded far from the node; taking off to climb clear.";
        lastEvent_ = "takeoff";
        cmd.event = "takeoff";
        return cmd;
      }
      state_ = FlightSubState::Land;
      FlightCommand cmd;
      cmd.state = state_;
      cmd.aim = node;
      cmd.dist3d = gatherDistance3d(obs.position, node);
      cmd.arrived = gatherDistance3d(obs.position, node) <= 4.5f;
      cmd.descend = false;
      cmd.status = "Landed; approaching the node on the ground.";
      return cmd;
    }
    if (horiz > kFlightApproachHorizYards) {
      const float safeZ = node.z + kFlightCruiseClearYards;
      Position over{node.x, node.y, safeZ};
      state_ = FlightSubState::Descend;
      auto cmd = steerToward(obs, over, now, true);
      if (cmd.back)
        return cmd;
      cmd.descend = obs.position.z > safeZ + kFlightVerticalEnterYards;
      cmd.ascend = obs.position.z + 1.5f < node.z + kFlightCruiseClearYards;
      cmd.status = "Flying over the node at cruise altitude.";
      lastEvent_ = "descent";
      cmd.event = "descent";
      return cmd;
    }
    const float hoverClear =
        horiz < 12.f ? 2.4f : (horiz < 18.f ? 4.0f : 7.5f);
    Position hover{node.x, node.y, node.z + hoverClear};
    if (flightCanCommitLand(horiz, dz)) {
      state_ = FlightSubState::Land;
      FlightCommand cmd;
      cmd.state = state_;
      cmd.aim = node;
      cmd.headingError = 0;
      cmd.dist3d = gatherDistance3d(obs.position, node);
      cmd.forward = false;
      cmd.ascend = false;
      // Hold descend until MOVEMENTFLAG_FLYING clears. Stopping at a 1 yd
      // hover leaves the character airborne and unable to harvest.
      cmd.descend = true;
      cmd.status = "Landing to harvest.";
      lastEvent_ = "land";
      cmd.event = "land";
      return cmd;
    }
    state_ = FlightSubState::Descend;
    auto cmd = steerToward(obs, hover, now, horiz > 3.25f);
    if (cmd.back)
      return cmd;
    cmd.status = "Descending to the harvest node.";
    lastEvent_ = "descent";
    cmd.event = "descent";
    return cmd;
  }
};

inline void flightClimbOver(FlightCommand &cmd, float hitDistance,
                            float obstacleTop,
                            float clearYards = kFlightSafeClearYards) {
  if (hitDistance > kFlightObstacleLookYards)
    return;
  cmd.aim.z = std::max(cmd.aim.z, obstacleTop + clearYards);
  cmd.ascend = true;
  cmd.descend = false;
  cmd.status = "Climbing over a flight obstacle.";
  cmd.event = "climb";
}

struct FlightProbeHit {
  bool hit = false;
  float distance = 1e9f;
  float obstacleTop = 0;
  float lateral = 0;
  float vertical = 0;
};

struct FlightAvoidChoice {
  bool blocked = false;
  bool climb = false;
  float yawBias = 0;
  float clearZ = 0;
  float hitDistance = 0;
  float obstacleTop = 0;
};

inline FlightAvoidChoice chooseFlightClearance(Position player, Position aim,
                                               float facing,
                                               const FlightProbeHit *hits,
                                               int count) {
  FlightAvoidChoice out;
  const FlightProbeHit *center = nullptr;
  const FlightProbeHit *left = nullptr;
  const FlightProbeHit *right = nullptr;
  float nearest = 1e9f;
  for (int i = 0; i < count; ++i) {
    if (!hits[i].hit || hits[i].distance > kFlightObstacleLookYards + 8.f)
      continue;
    if (hits[i].distance < nearest) {
      nearest = hits[i].distance;
      out.hitDistance = hits[i].distance;
      out.obstacleTop = hits[i].obstacleTop;
    }
    if (std::abs(hits[i].lateral) < 0.2f) {
      if (!center || hits[i].distance < center->distance)
        center = &hits[i];
    } else if (hits[i].lateral > 0.2f) {
      if (!left || hits[i].distance < left->distance)
        left = &hits[i];
    } else if (!right || hits[i].distance < right->distance) {
      right = &hits[i];
    }
  }
  if (nearest > kFlightObstacleLookYards)
    return out;
  out.blocked = true;
  if (center)
    out.obstacleTop = std::max(out.obstacleTop, center->obstacleTop);
  out.clearZ = std::max(aim.z, out.obstacleTop + kFlightSafeClearYards);
  const bool leftClear = !left || left->distance > nearest + 6.f;
  const bool rightClear = !right || right->distance > nearest + 6.f;
  const float leftDist = left ? left->distance : 1e9f;
  const float rightDist = right ? right->distance : 1e9f;
  // A Sholazar crown sits far above cruise. Climbing into it stalls; steer
  // around the trunk unless the hit is a low ridge that can be hopped.
  const bool tallCanopy = out.obstacleTop > player.z + 8.f;
  if (leftClear && !rightClear)
    out.yawBias = 0.55f;
  else if (rightClear && !leftClear)
    out.yawBias = -0.55f;
  else if (tallCanopy)
    out.yawBias = leftDist >= rightDist ? 0.55f : -0.55f;
  if (!tallCanopy &&
      (std::abs(out.yawBias) < 0.01f || out.obstacleTop > player.z + 2.f ||
       (center && center->vertical >= 7.f)))
    out.climb = true;
  (void)facing;
  return out;
}

inline void applyFlightAvoidance(FlightCommand &cmd, Position player,
                                 const FlightAvoidChoice &avoid) {
  if (!avoid.blocked)
    return;
  if (avoid.climb) {
    cmd.aim.z = std::max(cmd.aim.z, avoid.clearZ);
    cmd.ascend = true;
    cmd.descend = false;
  }
  if (std::abs(avoid.yawBias) > 0.01f) {
    const float yaw =
        std::atan2(cmd.aim.y - player.y, cmd.aim.x - player.x) + avoid.yawBias;
    const float dist = std::max(12.f, gatherHorizontal(player, cmd.aim));
    cmd.aim.x = player.x + dist * std::cos(yaw);
    cmd.aim.y = player.y + dist * std::sin(yaw);
    cmd.headingError = avoid.yawBias;
  }
  if (avoid.climb && std::abs(avoid.yawBias) > 0.01f)
    cmd.status = "Climbing and steering around a flight obstacle.";
  else
    cmd.status = avoid.climb ? "Climbing over a flight obstacle."
                             : "Steering around a flight obstacle.";
  cmd.event = "avoid";
}

inline Position flightCanopySample(Position hit, Position from) {
  const float dx = hit.x - from.x, dy = hit.y - from.y;
  const float len = std::sqrt(dx * dx + dy * dy);
  if (len > 0.05f) {
    hit.x += 0.75f * dx / len;
    hit.y += 0.75f * dy / len;
  }
  return hit;
}

inline float flightTransitAltitude(float currentZ, float nodeZ,
                                   float corridorTop,
                                   float margin = kFlightSafeClearYards) {
  return std::max(currentZ, std::max(nodeZ + margin, corridorTop + margin));
}

inline Position flightClearDropPoint(Position node, const Position *points,
                                     const bool *clear, int count) {
  Position best = node;
  float bestDist = 1e9f;
  bool found = false;
  for (int i = 0; i < count; ++i) {
    if (!clear[i])
      continue;
    const float d = gatherHorizontal(points[i], node);
    if (d > 4.6f)
      continue;
    if (d < bestDist) {
      bestDist = d;
      best = points[i];
      found = true;
    }
  }
  return found ? best : node;
}
