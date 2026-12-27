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
inline constexpr float kFlightTakeoffClearYards = 10.f;
inline constexpr float kFlightLandClearYards = 5.5f;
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

inline Position flightLookahead(const PatrolLoop &loop, float sProg,
                                float lookahead = kFlightLookaheadYards) {
  return loop.pointAt(sProg + lookahead);
}

inline bool flightArrived3d(Position player, Position goal,
                            float yards = kFlightArriveYards) {
  return gatherDistance3d(player, goal) <= yards;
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

class FlightController {
  FlightSubState state_ = FlightSubState::Idle;
  Position lastPos_{};
  uint64_t lastMoveAt_ = 0;
  uint64_t recoverUntil_ = 0;
  uint64_t takeoffAt_ = 0;
  float takeoffZ_ = 0;
  bool haveLast_ = false;
  std::string lastEvent_;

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

public:
  void reset() {
    state_ = FlightSubState::Idle;
    lastPos_ = {};
    lastMoveAt_ = recoverUntil_ = takeoffAt_ = 0;
    takeoffZ_ = 0;
    haveLast_ = false;
    lastEvent_.clear();
  }
  FlightSubState state() const { return state_; }
  const std::string &lastEvent() const { return lastEvent_; }

  FlightCommand steerToward(const FlightObservation &obs, Position aim,
                            uint64_t now, bool allowForward = true) {
    FlightCommand cmd;
    cmd.aim = aim;
    cmd.dist3d = gatherDistance3d(obs.position, aim);
    cmd.headingError = flightHeadingError(obs.position, aim, obs.facing);
    const float dz = aim.z - obs.position.z;
    cmd.ascend = dz > kFlightVerticalDeadband;
    cmd.descend = dz < -kFlightVerticalDeadband;
    cmd.forward = allowForward && std::abs(cmd.headingError) <= WasdSteering::kSharp;
    noteMotion(obs.position, now);
    if (obs.flying && stalled(now) && state_ != FlightSubState::StuckRecover) {
      state_ = FlightSubState::StuckRecover;
      recoverUntil_ = now + kFlightRecoverMs;
      lastEvent_ = "stuck";
      cmd.event = "stuck";
    }
    if (state_ == FlightSubState::StuckRecover) {
      cmd.state = FlightSubState::StuckRecover;
      cmd.forward = false;
      cmd.descend = false;
      cmd.ascend = true;
      cmd.back = now < recoverUntil_ && now + 700 >= recoverUntil_;
      cmd.status = "Flight snag; ascending clear of the obstacle.";
      if (now >= recoverUntil_ && !stalled(now)) {
        state_ = FlightSubState::Cruise;
        lastEvent_ = "recover";
        cmd.event = "recover";
        cmd.status = "Cleared the flight snag; resuming cruise.";
      } else if (now >= recoverUntil_) {
        recoverUntil_ = now + kFlightRecoverMs;
      }
      cmd.state = state_;
      return cmd;
    }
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
      if (state_ != FlightSubState::Takeoff) {
        takeoffAt_ = now;
        takeoffZ_ = obs.position.z;
        lastEvent_ = "takeoff";
        cmd.event = "takeoff";
      }
      state_ = FlightSubState::Takeoff;
      cmd.state = state_;
      cmd.ascend = true;
      cmd.status = "Taking off; jumping into flight.";
      return cmd;
    }
    const float clearZ = std::max(takeoffZ_ + kFlightTakeoffClearYards,
                                  cruiseAim.z - 2.f);
    if (obs.position.z + 0.4f < clearZ) {
      state_ = FlightSubState::Ascend;
      cmd.state = state_;
      cmd.ascend = true;
      cmd.forward = std::abs(flightHeadingError(obs.position, cruiseAim,
                                                obs.facing)) <= 0.7f;
      cmd.headingError = flightHeadingError(obs.position, cruiseAim, obs.facing);
      cmd.status = "Ascending clear of ground and trees.";
      lastEvent_ = "ascend";
      cmd.event = cmd.event.empty() ? "ascend" : cmd.event;
      return cmd;
    }
    state_ = FlightSubState::Cruise;
    cmd = steerToward(obs, cruiseAim, now, true);
    cmd.state = state_;
    cmd.status = "Cruising the flying route.";
    return cmd;
  }

  FlightCommand cruise(const FlightObservation &obs, const PatrolLoop &loop,
                       float sProg, uint64_t now) {
    if (!obs.flying || !flightCapable(obs))
      return takeoff(obs, flightLookahead(loop, sProg), now, true);
    state_ = FlightSubState::Cruise;
    Position aim = flightLookahead(loop, sProg);
    auto cmd = steerToward(obs, aim, now, true);
    cmd.state = state_;
    cmd.arrived = flightArrived3d(obs.position, loop.pointAt(sProg),
                                  kFlightArriveYards);
    cmd.status = "Flying waypoint  dist3d=" + std::to_string(int(cmd.dist3d));
    return cmd;
  }

  FlightCommand descendTo(const FlightObservation &obs, Position node,
                          uint64_t now) {
    const float horiz = gatherHorizontal(obs.position, node);
    const float dz = obs.position.z - node.z;
    const float hoverClear =
        horiz < 18.f ? 2.4f : (horiz < 40.f ? 4.0f : kFlightLandClearYards);
    Position hover{node.x, node.y, node.z + hoverClear};
    if (!obs.flying) {
      state_ = FlightSubState::Land;
      FlightCommand cmd;
      cmd.state = state_;
      cmd.aim = node;
      cmd.dist3d = gatherDistance3d(obs.position, node);
      cmd.arrived = gatherDistance3d(obs.position, node) <= 4.5f;
      cmd.status = "Landed; approaching the node on the ground.";
      return cmd;
    }
    if (horiz <= 8.f && dz <= 8.f) {
      state_ = FlightSubState::Land;
      FlightCommand cmd;
      cmd.state = state_;
      cmd.aim = node;
      cmd.headingError = 0;
      cmd.dist3d = gatherDistance3d(obs.position, node);
      cmd.forward = false;
      cmd.descend = dz > 0.9f;
      cmd.status = "Landing to harvest.";
      lastEvent_ = "land";
      cmd.event = "land";
      return cmd;
    }
    state_ = FlightSubState::Descend;
    auto cmd = steerToward(obs, hover, now, horiz > 3.5f);
    cmd.state = state_;
    cmd.descend = obs.position.z > hover.z + 0.35f;
    cmd.ascend = obs.position.z + 1.6f < hover.z;
    cmd.status = "Descending to the harvest node.";
    lastEvent_ = "descent";
    cmd.event = "descent";
    return cmd;
  }
};
