#include "gather.h"
#include "outdoor_motor.h"
#include "patrol_loop.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

static ClientState character(Position p = {}, float facing = 0) {
  ClientState s;
  s.valid = true;
  s.health = s.maxHealth = 100;
  s.guid = 77;
  s.position = p;
  s.facing = facing;
  return s;
}

static RouteResult straightRoute(Position a, Position b) {
  RouteResult r;
  r.complete = true;
  r.points = {a, b};
  r.distance = RouteFollower::horizontal(a, b);
  r.message = "mock route";
  return r;
}

static OutdoorNavView openNav(bool succeed = true) {
  OutdoorNavView nav;
  nav.route = [succeed](Position a, Position b) {
    if (!succeed)
      return RouteResult{};
    return straightRoute(a, b);
  };
  nav.pick = [](Position guess, Position &hit) {
    hit = guess;
    return true;
  };
  nav.onGround = [](Position) { return true; };
  nav.walkable = [](Position, Position) { return true; };
  return nav;
}

static OutdoorIntent moveTo(Position goal, bool goToNode = false) {
  OutdoorIntent intent;
  intent.kind = OutdoorIntentKind::MoveTo;
  intent.goal = goal;
  intent.goToNode = goToNode;
  return intent;
}

int main() {
  const Position goal{20.f, 0.f, 0.f};

  // 1. Unbaked giant tree trunk stall: pinned (x, y) while Navigating.
  // Watchdog fires at 800 ms, jump fails, immediately turn 82 deg and walk
  // 1500 ms, then replan and resume Navigating.
  {
    OutdoorMotor motor;
    auto nav = openNav(true);
    auto player = character({0.f, 0.f, 0.f}, 0.f);
    auto first = motor.tick(player, moveTo(goal), 0, nav, true);
    assert(first.state == OutdoorMotorState::Navigating);
    assert(outdoorRouteValid(first.route));
    assert(first.forward);

    OutdoorMotorOutput last = first;
    bool sawRecover = false, sawJump = false, sawTurn82 = false,
         sawWalk = false, sawReplan = false, resumed = false;
    for (uint64_t t = 50; t <= 3600; t += 50) {
      last = motor.tick(player, moveTo(goal), t, nav, true);
      if (last.state == OutdoorMotorState::Recovering) {
        sawRecover = true;
        if (last.jumpPulse)
          sawJump = true;
        if (sawJump && !last.forward && std::abs(last.headingError) > 1.35f &&
            std::abs(last.headingError) < 1.50f)
          sawTurn82 = true;
        if (sawTurn82 && last.forward)
          sawWalk = true;
      }
      if (sawWalk && last.state == OutdoorMotorState::Replanning)
        sawReplan = true;
      if (sawWalk && last.state == OutdoorMotorState::Navigating)
        resumed = true;
      // Never freeze with no recovery and no forward while pinned.
      if (t >= 850)
        assert(last.state != OutdoorMotorState::Holding);
    }
    assert(sawRecover && sawJump && sawTurn82 && sawWalk);
    assert(sawReplan || resumed);
    assert(resumed);
    assert(outdoorRouteValid(last.route) ||
           last.state == OutdoorMotorState::Navigating ||
           last.state == OutdoorMotorState::Recovering);
  }

  // 2. Disappeared path / off-mesh at tree: nav.route returns empty.
  // Motor enters Recovering automatically and does not freeze with
  // forward=false. After moving, Replanning succeeds and Navigating resumes.
  {
    OutdoorMotor motor;
    bool allowRoute = false;
    OutdoorNavView nav = openNav(true);
    nav.route = [&](Position a, Position b) {
      if (!allowRoute)
        return RouteResult{};
      return straightRoute(a, b);
    };
    auto player = character({1.f, 1.f, 0.f}, 0.f);
    auto failed = motor.tick(player, moveTo(goal), 0, nav, true);
    assert(failed.state == OutdoorMotorState::Recovering);
    assert(failed.forward); // jump / recovery movement, never a dead stall
    assert(failed.jumpPulse);

    bool moved = false, recoveredNav = false;
    for (uint64_t t = 50; t <= 5000; t += 50) {
      auto out = motor.tick(player, moveTo(goal), t, nav, true);
      assert(out.state != OutdoorMotorState::Holding);
      if (out.state == OutdoorMotorState::Recovering)
        assert(out.forward || std::abs(out.headingError) > 0.2f);
      if (t >= 400) {
        player.position.x = 1.f + 0.02f * float(t);
        moved = true;
      }
      if (moved && t >= 2400)
        allowRoute = true;
      if (allowRoute && out.state == OutdoorMotorState::Navigating) {
        recoveredNav = true;
        assert(outdoorRouteValid(out.route));
        break;
      }
    }
    assert(moved && recoveredNav);
  }

  // 3. Atomic route swap: periodic replan fails mid-Navigating. Existing
  // route stays active; the character never stops or loses the green path.
  {
    OutdoorMotor motor;
    int plans = 0;
    OutdoorNavView nav = openNav(true);
    nav.route = [&](Position a, Position b) {
      ++plans;
      if (plans == 1)
        return straightRoute(a, b);
      return RouteResult{};
    };
    auto player = character({0.f, 0.f, 0.f}, 0.f);
    auto start = motor.tick(player, moveTo(goal), 0, nav, true);
    assert(start.state == OutdoorMotorState::Navigating);
    assert(outdoorRouteValid(start.route));
    const auto kept = start.route.points;

    OutdoorMotorOutput last = start;
    for (uint64_t t = 50; t <= 9200; t += 50) {
      player.position.x = 0.001f * float(t);
      last = motor.tick(player, moveTo(goal), t, nav, true);
      assert(last.state == OutdoorMotorState::Navigating);
      assert(outdoorRouteValid(last.route));
      assert(last.route.points.size() == kept.size());
      assert(last.forward || std::abs(last.headingError) > 0.05f ||
             last.route.complete);
    }
    assert(plans >= 2);
    assert(last.route.complete);
    assert(last.state == OutdoorMotorState::Navigating);
  }

  // 4. Water / swimming 2D pathing: floating at Z = groundZ + 6 follows the
  // horizontal path without unreachable-goal failures.
  {
    OutdoorMotor motor;
    OutdoorNavView nav = openNav(true);
    nav.pick = [](Position guess, Position &hit) {
      hit = {guess.x, guess.y, 0.f};
      return true;
    };
    nav.onGround = [](Position) { return false; };
    auto player = character({0.f, 0.f, 6.f}, 0.f);
    auto first = motor.tick(player, moveTo(goal, true), 0, nav, true);
    assert(first.swimming);
    assert(first.state == OutdoorMotorState::Navigating);
    assert(!first.unreachableGoal);
    assert(outdoorRouteValid(first.route));

    OutdoorMotorOutput last = first;
    for (uint64_t t = 50; t <= 1500; t += 50) {
      player.position.x += 0.35f;
      player.position.z = 6.f;
      last = motor.tick(player, moveTo(goal, true), t, nav, true);
      assert(last.swimming);
      assert(!last.unreachableGoal);
      assert(last.state == OutdoorMotorState::Navigating ||
             last.state == OutdoorMotorState::Holding);
      assert(outdoorRouteValid(last.route) || last.arrived);
    }
    assert(player.position.x > 8.f);
    assert(last.state == OutdoorMotorState::Navigating || last.arrived);
  }

  // 5. Unreachable node after 3 recovery cycles signals unreachableGoal so
  // GatherLoop skips only that node and returns to Patrol with zero s jump.
  {
    OutdoorMotor motor;
    auto nav = openNav(false);
    auto player = character({2.f, 2.f, 0.f}, 0.f);
    bool signaled = false;
    OutdoorMotorOutput last{};
    for (uint64_t t = 0; t <= 20000; t += 50) {
      last = motor.tick(player, moveTo(goal, true), t, nav, true);
      if (last.state == OutdoorMotorState::Recovering)
        assert(last.forward || std::abs(last.headingError) > 0.15f ||
               last.jumpPulse);
      if (last.unreachableGoal) {
        signaled = true;
        break;
      }
    }
    assert(signaled);
    assert(motor.recoveryCycles() >= 3);

    PatrolLoop loop;
    loop.setPoints({{0, 0, 0}, {40, 0, 0}, {40, 40, 0}, {0, 40, 0}});
    GatherController gather;
    gather.setLoop(loop);
    gather.setProfession(GatherProfession::Herbalism);
    NearbySnapshot scan;
    scan.valid = true;
    NearbyObject herb;
    herb.guid = 44;
    herb.type = 5;
    herb.entry = 1618;
    herb.position = {12.f, 0.f, 0.f};
    herb.positioned = true;
    herb.goType = 3;
    herb.goState = 1;
    scan.objects = {herb};
    ClientState body = character({0.f, 0.f, 0.f});
    body.gatherValid = true;
    GatherObservation obs{body, scan};
    auto route = [](Position a, Position b) { return straightRoute(a, b); };
    auto pick = [](Position guess, Position &hit) {
      hit = guess;
      return true;
    };
    assert(gather.start(0, body.position));
    auto going = gather.step(obs, 10, route, pick);
    assert(going.phase == GatherPhase::GoToNode);
    assert(going.intent == GatherIntent::MoveTo);
    assert(going.goToNode);
    const float started = gather.progress();
    gather.noteUnreachableGoal(20);
    assert(gather.phase() == GatherPhase::Patrol);
    assert(std::abs(gather.progress() - started) < 0.01f);
    auto patrol = gather.step(obs, 30, route, pick);
    // The skipped node stays blacklisted; Patrol continues on the same s.
    assert(patrol.phase == GatherPhase::Patrol);
    assert(patrol.intent == GatherIntent::MoveTo);
    assert(std::abs(gather.progress() - started) < 0.01f);
  }

  // 6. Combat-at-node-only: Intent::Stop puts the motor cleanly into Holding
  // and immediately resumes Navigating / Harvest when cleared.
  {
    OutdoorMotor motor;
    auto nav = openNav(true);
    auto player = character({0.f, 0.f, 0.f}, 0.f);
    auto going = motor.tick(player, moveTo(goal), 0, nav, true);
    assert(going.state == OutdoorMotorState::Navigating);
    assert(going.forward);

    OutdoorIntent stop;
    stop.kind = OutdoorIntentKind::Stop;
    auto held = motor.tick(player, stop, 50, nav, true);
    assert(held.state == OutdoorMotorState::Holding);
    assert(!held.forward);
    assert(held.turn == 0);

    auto resumed = motor.tick(player, moveTo(goal), 100, nav, true);
    assert(resumed.state == OutdoorMotorState::Navigating);
    assert(outdoorRouteValid(resumed.route));

    OutdoorIntent harvest;
    harvest.kind = OutdoorIntentKind::Harvest;
    harvest.face = {4.f, 0.f, 0.f};
    auto face = motor.tick(player, harvest, 150, nav, true);
    assert(face.state == OutdoorMotorState::Holding);
    assert(!face.forward);
    assert(face.faceOnly);
    assert(std::abs(face.headingError) < 0.05f);

    auto again = motor.tick(player, moveTo(goal), 200, nav, true);
    assert(again.state == OutdoorMotorState::Navigating);
  }

  // GatherLoop combat pause is Stop intent; Patrol combat stays MoveTo.
  {
    PatrolLoop loop;
    loop.setPoints({{0, 0, 0}, {40, 0, 0}, {40, 40, 0}, {0, 40, 0}});
    GatherController combat;
    combat.setLoop(loop);
    combat.setProfession(GatherProfession::Herbalism);
    NearbySnapshot scan;
    scan.valid = true;
    NearbyObject herb;
    herb.guid = 32;
    herb.type = 5;
    herb.entry = 1617;
    herb.position = {4.f, 0.f, 0.f};
    herb.positioned = true;
    herb.goType = 3;
    herb.goState = 1;
    scan.objects = {herb};
    ClientState body = character({3.f, 0.f, 0.f});
    body.gatherValid = true;
    GatherObservation obs{body, scan};
    auto route = [](Position a, Position b) { return straightRoute(a, b); };
    auto pick = [](Position guess, Position &hit) {
      hit = guess;
      return true;
    };
    combat.start(0, body.position);
    combat.step(obs, 10, route, pick);
    assert(combat.phase() == GatherPhase::Harvest);
    body.inCombat = true;
    obs.player = body;
    auto paused = combat.step(obs, 20, route, pick);
    assert(paused.phase == GatherPhase::Combat);
    assert(paused.intent == GatherIntent::Stop);
    assert(!paused.moving);
  }

  std::cout << "PASS: OutdoorMotor trunk watchdog, off-mesh recovery, atomic "
               "route swap, swimming 2D path, unreachable-node skip, and "
               "combat Holding resume\n";
}
