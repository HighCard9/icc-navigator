#include "movement.h"
#include "outdoor_recovery.h"
#include "stop_hotkey.h"
#include <cassert>
#include <cmath>
#include <iostream>

ClientState character(Position p = {}) {
  ClientState s;
  s.valid = true;
  s.health = s.maxHealth = 100;
  s.guid = 77;
  s.position = p;
  s.facing = 0;
  return s;
}

int main() {
  assert(movementStopHotkeyReady(false));
  assert(movementStopHotkeyReady(true));
  assert(emergencyStopRequested(true, false));
  assert(emergencyStopRequested(false, true));
  assert(!emergencyStopRequested(false, false));

  OutdoorGroundRecovery ground;
  assert(ground.check(false, false, false, 250) == OutdoorGroundRecovery::Stop);
  assert(ground.check(true, true, false, 500) == OutdoorGroundRecovery::OnMesh);
  assert(ground.check(true, false, true, 750) == OutdoorGroundRecovery::Recover);
  ground.reset();
  assert(ground.check(true, false, false, 1000) == OutdoorGroundRecovery::Grace);
  assert(ground.check(true, false, false, 5999) == OutdoorGroundRecovery::Grace);
  assert(ground.check(true, false, false, 6001) == OutdoorGroundRecovery::Stop);
  ground.reset();
  assert(ground.check(true, false, true, 8000) == OutdoorGroundRecovery::Recover);
  assert(ground.check(true, true, false, 8250) == OutdoorGroundRecovery::OnMesh);

  OutdoorUnstick unstick;
  float error = 0;
  bool forward = true;
  Position pos{0, 0, 0};
  assert(!unstick.step(pos, 0, true, 0, error, forward));
  pos.x = 2.0f;
  assert(!unstick.step(pos, 0, true, 400, error, forward));
  pos.x = 4.0f;
  assert(!unstick.step(pos, 0, true, 800, error, forward));

  unstick.reset();
  pos = {1, 1, 0};
  assert(!unstick.step(pos, 0.2f, true, 0, error, forward));
  pos.x = 1.2f;
  assert(!unstick.step(pos, 0.2f, true, 400, error, forward));
  pos.x = 1.3f;
  assert(unstick.step(pos, 0.2f, true, 800, error, forward));
  assert(unstick.jumping() && unstick.consumeJump());
  assert(forward);
  assert(unstick.step(pos, 0.2f, true, 1000, error, forward));
  // Jump did not clear the trunk: start the wide detour on the same tick.
  assert(unstick.step(pos, 0.2f, true, 1250, error, forward));
  assert(unstick.active() && !unstick.jumping());
  assert(unstick.lastSide() == 1);
  assert(error > 1.35f && error < 1.50f); // 82 degrees
  assert(!forward);
  assert(unstick.step(pos, 0.2f, true, 1500, error, forward));
  assert(unstick.step(pos, 1.55f, true, 1850, error, forward));
  assert(forward);
  assert(!unstick.step(pos, 1.55f, true, 3400, error, forward));
  assert(unstick.consumeFinished());
  assert(!unstick.active());

  pos.x = 1.35f;
  assert(!unstick.step(pos, 1.55f, true, 3500, error, forward));
  pos.x = 1.40f;
  assert(unstick.step(pos, 1.55f, true, 4300, error, forward));
  assert(unstick.lastSide() == -1);
  assert(error < -1.70f && error > -1.80f); // attempt 3 escalates to 100 degrees

  // A jump that actually displaces the character does not start a detour.
  unstick.reset();
  pos = {2, 2, 0};
  assert(!unstick.step(pos, 0, true, 0, error, forward));
  assert(unstick.step(pos, 0, true, 800, error, forward));
  assert(unstick.jumping());
  pos.x = 2.7f;
  assert(!unstick.step(pos, 0, true, 1250, error, forward));
  assert(!unstick.active() && !unstick.jumping());

  // Attempt 3+ escalates to a 100-degree / 2000 ms swing.
  unstick.reset();
  pos = {4, 4, 0};
  assert(!unstick.step(pos, 0, true, 0, error, forward));
  assert(unstick.step(pos, 0, true, 800, error, forward)); // jump
  assert(unstick.step(pos, 0, true, 1250, error, forward)); // first 82° detour
  assert(unstick.lastTurnRadians() > 1.40f &&
         unstick.lastTurnRadians() < 1.46f);
  assert(!unstick.step(pos, 1.43f, true, 3400, error, forward));
  assert(unstick.consumeFinished());
  assert(unstick.step(pos, 1.43f, true, 4200, error, forward));
  assert(unstick.attempts() >= 3);
  assert(unstick.lastTurnRadians() > 1.70f &&
         unstick.lastTurnRadians() < 1.78f);

  unstick.reset();
  unstick.kick(6000);
  assert(unstick.active() && unstick.jumping() && unstick.consumeJump());

  // Outdoor lookahead still aims 4.5-6 yards along a straight/gentle polyline
  // so dense Recast vertices cannot yank heading or oscillate steering.
  {
    RouteFollower follower;
    auto s = character({0.2f, 0, 0});
    follower.setLiveReplan(true);
    follower.begin({{0, 0, 0},
                    {0.8f, 0.08f, 0},
                    {1.6f, -0.05f, 0},
                    {2.6f, 0.04f, 0},
                    {6.0f, 0, 0},
                    {12.0f, 0, 0}},
                   s, 0);
    auto pursuit = follower.pursuitTarget(s.position);
    assert(pursuit.x > 4.4f && pursuit.x < 6.3f);
    assert(std::abs(pursuit.y) < 0.35f);
    auto step = follower.step(s, 50);
    assert(step.stopReason.empty());
    assert(std::abs(step.headingError) < 0.20f);
    int flips = 0, lastTurn = 0;
    for (uint64_t t = 100; t <= 400; t += 50) {
      s.position.x += 0.35f;
      step = follower.step(s, t);
      assert(step.stopReason.empty());
      assert(std::abs(step.headingError) < 0.22f);
      if (step.turn && lastTurn && step.turn != lastTurn)
        ++flips;
      if (step.turn)
        lastTurn = step.turn;
    }
    assert(flips == 0);
  }

  // Sharp trunk-avoidance corners shorten the outdoor carrot so pursuit
  // tracks the detour instead of cutting a 5-yard chord across the cutout.
  {
    RouteFollower follower;
    auto s = character({0.2f, 2.0f, 0});
    follower.setLiveReplan(true);
    follower.begin({{0, 2, 0},
                    {1.6f, 0, 0},
                    {6.4f, 0, 0},
                    {8.0f, 2, 0},
                    {12.0f, 2, 0}},
                   s, 0);
    auto pursuit = follower.pursuitTarget(s.position);
    assert(pursuit.y < 1.15f);
    assert(pursuit.x < 3.4f);
  }

  std::cout << "PASS: F8 fallback, outdoor off-mesh grace/snap, wide oak-trunk "
               "unstick, outdoor lookahead smoothing, and bend-shortened trunk "
               "corners\n";
}
