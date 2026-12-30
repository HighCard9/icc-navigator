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
  assert(!unstick.step(pos, 0.2f, true, 600, error, forward));
  pos.x = 1.3f;
  assert(unstick.step(pos, 0.2f, true, 1200, error, forward));
  assert(unstick.jumping() && unstick.consumeJump());
  assert(forward);
  assert(unstick.step(pos, 0.2f, true, 1400, error, forward));
  assert(!unstick.step(pos, 0.2f, true, 1700, error, forward));
  assert(!unstick.jumping());

  pos.x = 1.35f;
  assert(!unstick.step(pos, 0.2f, true, 1800, error, forward));
  pos.x = 1.40f;
  assert(unstick.step(pos, 0.2f, true, 3000, error, forward));
  assert(unstick.active() && !unstick.jumping());
  assert(unstick.lastSide() == 1);
  assert(error > 0.8f && error < 1.1f);
  assert(!forward);
  assert(unstick.step(pos, 0.2f, true, 3200, error, forward));
  assert(unstick.step(pos, 1.1f, true, 3500, error, forward));
  assert(forward);
  assert(!unstick.step(pos, 1.1f, true, 4400, error, forward));
  assert(unstick.consumeFinished());
  assert(!unstick.active());

  pos.x = 1.45f;
  assert(!unstick.step(pos, 1.1f, true, 4500, error, forward));
  pos.x = 1.50f;
  assert(unstick.step(pos, 1.1f, true, 5700, error, forward));
  assert(unstick.lastSide() == -1);
  assert(error < -0.8f && error > -1.1f);

  // Outdoor lookahead aims 4.5-6 yards along the polyline instead of a tight
  // side vertex, so heading stays smooth on dense Recast clusters.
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

  std::cout << "PASS: F8 fallback, outdoor off-mesh grace/snap, jump-then-detour "
               "unstick, and outdoor lookahead smoothing\n";
}
