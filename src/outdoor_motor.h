#pragma once
#include "forward_guard.h"
#include "movement.h"
#include "navigation.h"
#include <cmath>
#include <cstdint>
#include <functional>
#include <utility>

// High-level outdoor intent. GatherLoop / click-to-move decide this; they
// never write W/A/D, heading, jump, or the live route.
enum class OutdoorIntentKind { Stop, Harvest, MoveTo };

struct OutdoorIntent {
  OutdoorIntentKind kind = OutdoorIntentKind::Stop;
  Position goal{};
  Position face{};
  bool goToNode = false;
};

enum class OutdoorMotorState { Holding, Navigating, Replanning, Recovering };

inline const char *outdoorMotorStateName(OutdoorMotorState state) {
  switch (state) {
  case OutdoorMotorState::Navigating:
    return "Navigating";
  case OutdoorMotorState::Replanning:
    return "Replanning";
  case OutdoorMotorState::Recovering:
    return "Recovering";
  default:
    return "Holding";
  }
}

struct OutdoorNavView {
  std::function<RouteResult(Position, Position)> route;
  std::function<bool(Position, Position &)> pick;
  std::function<bool(Position)> onGround;
  std::function<bool(Position, Position)> walkable;
};

struct OutdoorMotorOutput {
  OutdoorMotorState state = OutdoorMotorState::Holding;
  bool forward = false;
  int turn = 0;
  float headingError = 0;
  bool jumpPulse = false;
  bool faceOnly = false;
  bool arrived = false;
  bool unreachableGoal = false;
  bool swimming = false;
  RouteResult route;
};

inline bool outdoorRouteValid(const RouteResult &route) {
  return route.complete && route.points.size() >= 2;
}

inline OutdoorNavView bindOutdoorNavigation(Navigation &nav) {
  OutdoorNavView view;
  view.pick = [&nav](Position guess, Position &hit) {
    nav.prepare(guess, 80.f);
    return nav.pick(guess.x, guess.y, guess.z, hit);
  };
  view.onGround = [&nav](Position point) { return nav.onGround(point); };
  view.route = [&nav](Position from, Position to) {
    nav.prepare(from, 900.f);
    nav.prepare(to, 900.f);
    Position start = from;
    Position hit;
    // Swim on the water surface: Detour's start extent is only 2.5 yd
    // vertically, so route from the riverbed under the floating character.
    if (nav.pick(from.x, from.y, from.z, hit) && from.z - hit.z > 2.0f)
      start = hit;
    else if (!nav.onGround(from) &&
             nav.snapDestination(from.x, from.y, from.z, hit))
      start = hit;
    nav.prepareCorridor(start, to);
    return nav.route(start, to);
  };
  view.walkable = [&nav](Position from, Position to) {
    nav.prepare(from, 80.f);
    nav.prepare(to, 80.f);
    Position a = from, b = to, hit;
    if (nav.pick(from.x, from.y, from.z, hit) && from.z - hit.z > 2.0f)
      a.z = hit.z;
    if (nav.pick(to.x, to.y, from.z, hit))
      b.z = hit.z;
    return nav.walkableSegment(a, b);
  };
  return view;
}

// Sole owner of outdoor movement output during Gather and outdoor
// click-to-move. Four mutually exclusive states; recovery always moves.
class OutdoorMotor {
public:
  static constexpr float kWatchdogYards = 0.5f;
  static constexpr uint64_t kWatchdogMs = 800;
  static constexpr uint64_t kProbeReplanMs = 300;
  static constexpr float kGoalShiftYards = 2.0f;
  static constexpr float kSwimYards = 2.0f;
  static constexpr uint64_t kJumpMs = 350;
  static constexpr uint64_t kPeriodMs = 9000;
  static constexpr uint64_t kMinReplanMs = 1500;
  static constexpr int kUnreachableCycles = 3;
  static constexpr float kTurn1 = 1.4311699866f;  // 82 deg
  static constexpr float kTurn2 = 1.7453292520f;  // 100 deg
  static constexpr float kTurn3 = 2.3561944902f;  // 135 deg
  static constexpr uint64_t kTurnMs1 = 500, kWalkMs1 = 1500;
  static constexpr uint64_t kTurnMs2 = 600, kWalkMs2 = 1800;
  static constexpr uint64_t kTurnMs3 = 750, kWalkMs3 = 2000;

  void reset() {
    state_ = OutdoorMotorState::Holding;
    route_ = {};
    follower_.stop();
    goal_ = {};
    haveGoal_ = false;
    goToNode_ = false;
    recoveryCycles_ = 0;
    recoverAttempt_ = 0;
    recoverPhase_ = RecoverPhase::Idle;
    jumpPulse_ = false;
    unreachable_ = false;
    arrived_ = false;
    swimming_ = false;
    watchdogArmed_ = false;
    probeBlockedSince_ = 0;
    probeReplanTried_ = false;
    lastPlanAt_ = 0;
    lastTickAt_ = 0;
    havePlan_ = false;
    keyboardTurns_ = false;
  }

  OutdoorMotorState state() const { return state_; }
  const RouteResult &route() const { return route_; }
  int recoveryCycles() const { return recoveryCycles_; }
  int recoverAttempt() const { return recoverAttempt_; }
  bool swimming() const { return swimming_; }

  OutdoorMotorOutput tick(const ClientState &player, const OutdoorIntent &intent,
                          uint64_t now, const OutdoorNavView &nav,
                          bool keyboardTurns = false) {
    keyboardTurns_ = keyboardTurns;
    jumpPulse_ = false;
    unreachable_ = false;
    arrived_ = false;
    lastTickAt_ = now;
    swimming_ = detectSwim(player.position, nav);

    if (intent.kind == OutdoorIntentKind::Stop ||
        intent.kind == OutdoorIntentKind::Harvest) {
      enterHolding(player, intent);
      return emit(player, intent);
    }

    // MoveTo
    const bool goalMoved =
        haveGoal_ &&
        RouteFollower::horizontal(goal_, intent.goal) > kGoalShiftYards;
    if (!haveGoal_ || goalMoved || goToNode_ != intent.goToNode) {
      if (goalMoved || goToNode_ != intent.goToNode)
        recoveryCycles_ = 0;
      goal_ = intent.goal;
      haveGoal_ = true;
      goToNode_ = intent.goToNode;
      if (state_ != OutdoorMotorState::Recovering)
        state_ = OutdoorMotorState::Replanning;
    } else if (state_ == OutdoorMotorState::Holding) {
      state_ = OutdoorMotorState::Replanning;
    }

    if (state_ == OutdoorMotorState::Replanning)
      stepReplanning(player, now, nav);
    if (state_ == OutdoorMotorState::Recovering) {
      stepRecovering(player, now);
      if (state_ == OutdoorMotorState::Replanning)
        stepReplanning(player, now, nav);
    }
    if (state_ == OutdoorMotorState::Navigating)
      stepNavigating(player, now, nav);

    return emit(player, intent);
  }

private:
  enum class RecoverPhase { Idle, Jump, Turn, Walk };

  OutdoorMotorState state_ = OutdoorMotorState::Holding;
  RouteResult route_{};
  RouteFollower follower_;
  Position goal_{};
  bool haveGoal_ = false, goToNode_ = false, keyboardTurns_ = false;
  bool jumpPulse_ = false, unreachable_ = false, arrived_ = false;
  bool swimming_ = false, watchdogArmed_ = false, probeReplanTried_ = false;
  bool havePlan_ = false;
  int recoveryCycles_ = 0, recoverAttempt_ = 0, recoverSide_ = 1;
  RecoverPhase recoverPhase_ = RecoverPhase::Idle;
  Position watchdogAnchor_{};
  uint64_t watchdogAt_ = 0, probeBlockedSince_ = 0, lastPlanAt_ = 0;
  uint64_t lastTickAt_ = 0, recoverUntil_ = 0, recoverTurnUntil_ = 0;
  float recoverHoldFacing_ = 0;
  float lastHeadingError_ = 0;
  bool lastForward_ = false;
  int lastTurn_ = 0;

  static bool detectSwim(Position pos, const OutdoorNavView &nav) {
    Position hit;
    if (nav.pick && nav.pick(pos, hit) && pos.z - hit.z > kSwimYards)
      return true;
    return false;
  }

  Position routeStart(Position pos, const OutdoorNavView &nav) const {
    Position hit;
    if (swimming_ && nav.pick && nav.pick(pos, hit))
      return hit;
    return pos;
  }

  void bindFollower(const OutdoorNavView &nav) {
    follower_.setLiveReplan(true);
    follower_.setKeyboardTurns(keyboardTurns_);
    follower_.setPlanar(swimming_);
    if (nav.walkable) {
      follower_.setChordClear(
          [walkable = nav.walkable](Position a, Position b) {
            return walkable(a, b);
          });
    } else {
      follower_.setChordClear({});
    }
  }

  bool tryInstallRoute(const ClientState &player, uint64_t now,
                       const OutdoorNavView &nav, bool replace) {
    if (!nav.route)
      return false;
    auto next = nav.route(routeStart(player.position, nav), goal_);
    lastPlanAt_ = now;
    havePlan_ = true;
    if (!outdoorRouteValid(next))
      return false;
    route_ = std::move(next);
    bindFollower(nav);
    if (replace && follower_.active())
      follower_.replace(route_.points, player, now);
    else
      follower_.begin(route_.points, player, now);
    follower_.setLiveReplan(true);
    follower_.setKeyboardTurns(keyboardTurns_);
    follower_.setPlanar(swimming_);
    return true;
  }

  void enterHolding(const ClientState &player, const OutdoorIntent &intent) {
    state_ = OutdoorMotorState::Holding;
    recoverPhase_ = RecoverPhase::Idle;
    watchdogArmed_ = false;
    probeBlockedSince_ = 0;
    probeReplanTried_ = false;
    lastForward_ = false;
    lastTurn_ = 0;
    if (intent.kind == OutdoorIntentKind::Harvest) {
      lastHeadingError_ = RouteFollower::angle(
          std::atan2(intent.face.y - player.position.y,
                     intent.face.x - player.position.x) -
          player.facing);
      lastTurn_ = std::abs(lastHeadingError_) > 0.04f
                      ? (lastHeadingError_ > 0 ? 1 : -1)
                      : 0;
    } else {
      lastHeadingError_ = 0;
    }
    follower_.stop();
  }

  void enterRecovering(Position pos, float facing, uint64_t now) {
    state_ = OutdoorMotorState::Recovering;
    watchdogArmed_ = false;
    probeBlockedSince_ = 0;
    probeReplanTried_ = false;
    ++recoverAttempt_;
    recoverSide_ = (recoverAttempt_ % 2 == 1) ? 1 : -1;
    if (recoverAttempt_ == 1) {
      recoverPhase_ = RecoverPhase::Jump;
      recoverUntil_ = now + kJumpMs;
      jumpPulse_ = true;
      watchdogAnchor_ = pos;
      lastForward_ = true;
      lastHeadingError_ = 0;
      lastTurn_ = 0;
      return;
    }
    beginTurnWalk(facing, now);
  }

  void beginTurnWalk(float facing, uint64_t now) {
    const int attempt = recoverAttempt_;
    float turn = kTurn1;
    uint64_t turnMs = kTurnMs1, walkMs = kWalkMs1;
    if (attempt == 2) {
      turn = kTurn2;
      turnMs = kTurnMs2;
      walkMs = kWalkMs2;
    } else if (attempt >= 3) {
      turn = kTurn3;
      turnMs = kTurnMs3;
      walkMs = kWalkMs3;
    }
    recoverPhase_ = RecoverPhase::Turn;
    recoverHoldFacing_ = RouteFollower::angle(facing + float(recoverSide_) * turn);
    recoverTurnUntil_ = now + turnMs;
    recoverUntil_ = now + turnMs + walkMs;
    lastForward_ = false;
    lastHeadingError_ = RouteFollower::angle(recoverHoldFacing_ - facing);
    lastTurn_ = lastHeadingError_ > 0 ? 1 : (lastHeadingError_ < 0 ? -1 : 0);
  }

  void finishRecovering(uint64_t now) {
    recoverPhase_ = RecoverPhase::Idle;
    ++recoveryCycles_;
    state_ = OutdoorMotorState::Replanning;
    lastPlanAt_ = now > kMinReplanMs ? now - kMinReplanMs : 0;
  }

  void stepReplanning(const ClientState &player, uint64_t now,
                      const OutdoorNavView &nav) {
    if (tryInstallRoute(player, now, nav, follower_.active())) {
      recoveryCycles_ = 0;
      recoverAttempt_ = 0;
      state_ = OutdoorMotorState::Navigating;
      watchdogArmed_ = false;
      probeBlockedSince_ = 0;
      probeReplanTried_ = false;
      return;
    }
    if (goToNode_ && recoveryCycles_ >= kUnreachableCycles) {
      unreachable_ = true;
      enterHolding(player, OutdoorIntent{});
      haveGoal_ = false;
      return;
    }
    enterRecovering(player.position, player.facing, now);
  }

  void stepRecovering(const ClientState &player, uint64_t now) {
    if (recoverPhase_ == RecoverPhase::Jump) {
      lastForward_ = true;
      lastHeadingError_ = 0;
      lastTurn_ = 0;
      if (now < recoverUntil_)
        return;
      const bool cleared =
          RouteFollower::horizontal(player.position, watchdogAnchor_) >=
          kWatchdogYards;
      if (cleared) {
        finishRecovering(now);
        return;
      }
      // Jump did not free the trunk: start the 82-degree detour this tick.
      beginTurnWalk(player.facing, now);
    }
    if (recoverPhase_ == RecoverPhase::Turn ||
        recoverPhase_ == RecoverPhase::Walk) {
      lastHeadingError_ =
          RouteFollower::angle(recoverHoldFacing_ - player.facing);
      lastTurn_ = std::abs(lastHeadingError_) > 0.04f
                      ? (lastHeadingError_ > 0 ? 1 : -1)
                      : 0;
      if (recoverPhase_ == RecoverPhase::Turn &&
          (now >= recoverTurnUntil_ || std::abs(lastHeadingError_) < 0.18f))
        recoverPhase_ = RecoverPhase::Walk;
      lastForward_ = recoverPhase_ == RecoverPhase::Walk;
      if (now >= recoverUntil_)
        finishRecovering(now);
    }
  }

  bool probeBlocked(const ClientState &player, const OutdoorNavView &nav) {
    if (!follower_.active())
      return false;
    Position aim = follower_.pursuitTarget(player.position);
    Position ahead =
        aimDirectedProbe(player.position, aim, player.facing, 3.0f);
    Position grounded;
    if (nav.pick && nav.pick(ahead, grounded)) {
      if (swimming_)
        ahead.z = grounded.z;
      else
        ahead = grounded;
    }
    Position from = player.position;
    if (swimming_) {
      Position hit;
      if (nav.pick && nav.pick(from, hit))
        from.z = hit.z;
    }
    if (nav.walkable)
      return !nav.walkable(from, ahead);
    return false;
  }

  void armWatchdog(Position pos, uint64_t now) {
    watchdogAnchor_ = pos;
    watchdogAt_ = now;
    watchdogArmed_ = true;
  }

  void stepNavigating(const ClientState &player, uint64_t now,
                      const OutdoorNavView &nav) {
    if (!outdoorRouteValid(route_) || !follower_.active()) {
      state_ = OutdoorMotorState::Replanning;
      stepReplanning(player, now, nav);
      return;
    }

    follower_.setPlanar(swimming_);
    auto decision = follower_.step(player, now);
    if (decision.arrived) {
      arrived_ = true;
      lastForward_ = false;
      lastHeadingError_ = 0;
      lastTurn_ = 0;
      follower_.stop();
      state_ = OutdoorMotorState::Holding;
      watchdogArmed_ = false;
      return;
    }

    const bool periodicDue = havePlan_ && now - lastPlanAt_ >= kPeriodMs &&
                             now - lastPlanAt_ >= kMinReplanMs;
    const bool followerWantsReplan =
        decision.replan || !decision.stopReason.empty();
    if (periodicDue || followerWantsReplan) {
      // Atomic swap: a failed live replan never clears the active route.
      tryInstallRoute(player, now, nav, true);
      if (follower_.active())
        decision = follower_.step(player, now);
    }

    lastHeadingError_ = decision.headingError;
    lastTurn_ = decision.turn;
    lastForward_ = decision.forward && decision.stopReason.empty();

    const bool blocked = probeBlocked(player, nav);
    if (blocked) {
      if (!probeBlockedSince_)
        probeBlockedSince_ = now;
      if (!probeReplanTried_) {
        probeReplanTried_ = true;
        tryInstallRoute(player, now, nav, true);
        if (follower_.active()) {
          decision = follower_.step(player, now);
          lastHeadingError_ = decision.headingError;
          lastTurn_ = decision.turn;
          lastForward_ = decision.forward;
        }
      }
      if (probeBlocked(player, nav)) {
        lastForward_ = false;
        if (now - probeBlockedSince_ >= kProbeReplanMs) {
          enterRecovering(player.position, player.facing, now);
          stepRecovering(player, now);
          return;
        }
      } else {
        probeBlockedSince_ = 0;
        probeReplanTried_ = false;
      }
    } else {
      probeBlockedSince_ = 0;
      probeReplanTried_ = false;
    }

    if (!watchdogArmed_)
      armWatchdog(player.position, now);
    if (RouteFollower::horizontal(player.position, watchdogAnchor_) >=
        kWatchdogYards) {
      armWatchdog(player.position, now);
    } else if (now - watchdogAt_ >= kWatchdogMs) {
      enterRecovering(player.position, player.facing, now);
      stepRecovering(player, now);
    }
  }

  OutdoorMotorOutput emit(const ClientState &, const OutdoorIntent &intent) {
    OutdoorMotorOutput out;
    out.state = state_;
    out.forward = lastForward_;
    out.turn = lastTurn_;
    out.headingError = lastHeadingError_;
    out.jumpPulse = jumpPulse_;
    out.faceOnly = intent.kind == OutdoorIntentKind::Harvest;
    out.arrived = arrived_;
    out.unreachableGoal = unreachable_;
    out.swimming = swimming_;
    out.route = route_;
    if (state_ == OutdoorMotorState::Holding &&
        intent.kind != OutdoorIntentKind::Harvest) {
      out.forward = false;
      out.turn = 0;
      out.headingError = 0;
    }
    if (state_ == OutdoorMotorState::Holding &&
        intent.kind == OutdoorIntentKind::Harvest) {
      out.forward = false;
    }
    return out;
  }
};
