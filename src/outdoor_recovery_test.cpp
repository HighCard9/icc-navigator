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
  assert(!unstick.step(pos, 0, true, 0.f, 0, error, forward));
  pos.x = 2.0f;
  assert(!unstick.step(pos, 0, true, 0.f, 400, error, forward));
  pos.x = 4.0f;
  assert(!unstick.step(pos, 0, true, 0.f, 800, error, forward));

  unstick.reset();
  pos = {1, 1, 0};
  assert(!unstick.step(pos, 0.2f, true, 0.05f, 0, error, forward));
  pos.x = 1.2f;
  assert(!unstick.step(pos, 0.2f, true, 0.05f, 400, error, forward));
  pos.x = 1.3f;
  assert(unstick.step(pos, 0.2f, true, 0.05f, 900, error, forward));
  assert(unstick.jumping() && unstick.consumeJump());
  assert(forward);
  assert(unstick.step(pos, 0.2f, true, 0.05f, 1100, error, forward));
  assert(unstick.step(pos, 0.2f, true, 0.05f, 1400, error, forward));
  assert(!unstick.jumping());
  assert(unstick.active() && !unstick.jumping());
  assert(unstick.lastSide() == 1);
  assert(error > 0.8f && error < 1.1f);
  assert(!forward);
  assert(unstick.step(pos, 0.2f, true, 0.05f, 1600, error, forward));
  assert(unstick.step(pos, 1.1f, true, 0.05f, 1900, error, forward));
  assert(forward);
  assert(!unstick.step(pos, 1.1f, true, 0.05f, 2800, error, forward));
  assert(unstick.consumeFinished());
  assert(!unstick.active());

  pos.x = 1.45f;
  assert(!unstick.step(pos, 1.1f, true, 0.05f, 3000, error, forward));
  pos.x = 1.50f;
  assert(unstick.step(pos, 1.1f, true, 0.05f, 4000, error, forward));
  assert(unstick.lastSide() == -1);
  assert(error < -0.8f && error > -1.1f);

  // Turning in place or W withheld must not jump.
  unstick.reset();
  pos = {2, 2, 0};
  assert(!unstick.step(pos, 0.f, false, 0.8f, 0, error, forward));
  assert(!unstick.step(pos, 0.f, false, 0.8f, 1200, error, forward));
  assert(!unstick.jumping());
  unstick.reset();
  assert(!unstick.step(pos, 0.f, true, 0.80f, 0, error, forward));
  assert(!unstick.step(pos, 0.f, true, 0.80f, 1200, error, forward));
  assert(!unstick.jumping());

  unstick.reset();
  unstick.kick(6000);
  assert(!unstick.jumping());
  assert(!unstick.consumeJump());

  unstick.reset();
  unstick.noteFocusChange(1000);
  pos = {3, 3, 0};
  assert(!unstick.step(pos, 0.f, true, 0.02f, 1000, error, forward));
  assert(!unstick.step(pos, 0.f, true, 0.02f, 1400, error, forward));
  assert(!unstick.jumping());
  assert(!unstick.step(pos, 0.f, true, 0.02f, 1600, error, forward));
  assert(unstick.step(pos, 0.f, true, 0.02f, 2500, error, forward));
  assert(unstick.jumping());

  unstick.reset();
  pos = {4, 4, 0};
  assert(!unstick.step(pos, 0.f, true, 0.02f, 0, error, forward, true));
  assert(!unstick.step(pos, 0.f, true, 0.02f, 1000, error, forward, true));
  assert(!unstick.jumping());
  assert(unstick.step(pos, 0.f, true, 0.02f, 1700, error, forward, true));
  assert(!unstick.jumping() && unstick.active());

  {
    RouteFollower follower;
    auto s = character({0.2f, 0, 0});
    follower.setLiveReplan(true);
    follower.begin({{0, 0, 0},
                    {0.5f, 1.2f, 0},
                    {1.0f, 0, 0},
                    {6.0f, 0, 0},
                    {12.0f, 0, 0}},
                   s, 0);
    auto pursuit = follower.pursuitTarget(s.position);
    assert(pursuit.x > 4.4f && pursuit.x < 6.3f);
    assert(std::abs(pursuit.y) < 0.35f);
    auto step = follower.step(s, 50);
    assert(step.stopReason.empty());
    assert(std::abs(step.headingError) < 0.20f);
  }

  std::cout << "PASS: F8 fallback, outdoor off-mesh grace/snap, W-held stall "
               "jump-then-detour, and outdoor lookahead smoothing\n";
}
