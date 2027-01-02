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
#include "smooth_flight.h"
#include "bridge_safety.h"
#include <cassert>
#include <iostream>

int main() {
  // Sweep through the closing bend. A tiny change of progress must not
  // snap the steering target to the next six-yard lookahead interval.
  PatrolLoop square;
  square.setPoints({{0,0,10},{100,0,10},{100,100,10},{0,100,10}});
  auto prior = flightPursuit(square,340.f);
  for (int step=1; step<=7000; ++step) {
    auto next = flightPursuit(square,340.f+step*.01f);
    assert(gatherDistance3d(prior,next)<.25f);
    prior = next;
  }
  uint32_t seq = 0xffff0000;
  for (int x = -120; x <= 120; ++x)
    for (int y = -120; y <= 120; ++y) {
      auto packet = bridgeMousePacket(seq, x, y);
      assert(packet != seq && bridgeMouseAxis(packet) == x &&
             bridgeMouseAxis(packet >> 8) == y);
      seq = packet;
    }
  for (float invert : {-1.f, 1.f}) {
    SmoothFlight steering;
    steering.reset(.006f);
    ClientState s{};
    s.flying = true;
    s.facing = 6.10f;
    FlightCommand cmd;
    cmd.state = FlightSubState::Cruise;
    cmd.forward = true;
    cmd.aim = {40, 0, 14};
    bool advanced = false;
    for (int i = 1; i <= 80; ++i) {
      cmd.headingError = RouteFollower::angle(1.1f - s.facing);
      auto out = steering.step(s, cmd, i * 62, true);
      if (i == 1)
        assert(!out.forward);
      s.facing = RouteFollower::angle(s.facing - out.dx * .006f);
      s.pitch += invert * out.dy * .004f;
      advanced |= out.forward;
      assert(!steering.failed());
    }
    assert(advanced && std::abs(s.facing - 1.1f) < .02f);
    assert(std::abs(s.pitch - std::atan2(14.f, 40.f)) < .02f);
    cmd.ascend = true;
    cmd.forward = true;
    auto climb = steering.step(s, cmd, 5050, true);
    assert(climb.forward && !climb.up && !climb.down);
    cmd.ascend = false;
    cmd.state = FlightSubState::Land;
    cmd.descend = true;
    auto land = steering.step(s, cmd, 5100, true);
    assert(!land.forward && land.down && !land.up);
    cmd.back = cmd.ascend = true;
    auto escape = steering.step(s, cmd, 5200, false);
    assert(!escape.forward && escape.back && escape.up && !escape.down);
  }
  for (float dz : {-32.f, 32.f}) {
    for (float invert : {-1.f, 1.f}) {
      SmoothFlight steer;
      steer.reset(.006f);
      ClientState player{};
      player.flying = true;
      FlightCommand vertical;
      vertical.state = FlightSubState::Descend;
      vertical.aim = {0,0,dz};
      vertical.forward = true;
      vertical.ascend = dz > 0;
      vertical.descend = dz < 0;
      bool moved = false;
      for (int i=1; i<=80; ++i) {
        auto out = steer.step(player, vertical, i*50, true);
        assert(!out.up && !out.down && !steer.failed());
        if (out.forward) {
          assert(std::abs(player.pitch - std::atan2(dz,0.f)) < .035f);
          moved = true;
        }
        player.pitch += invert * out.dy * .004f;
      }
      assert(moved);
      vertical.forward = false;
      auto hold = steer.step(player,vertical,4050,true);
      assert(!hold.forward && hold.up == (dz>0) && hold.down == (dz<0));
    }
  }
  SmoothFlight stalled;
  ClientState s{};
  s.flying = true;
  FlightCommand cmd;
  cmd.headingError = 1;
  for (int i = 1; i < 25; ++i)
    stalled.step(s, cmd, 100 * i, true);
  assert(stalled.failed());
  FlightController c;
  FlightObservation o{};
  o.valid = o.flying = o.canFly = true;
  o.position.z = -120.f;
  Position aim{48, 0, -120};
  assert(c.takeoff(o, aim, 100, true).state == FlightSubState::Cruise);
  FlightController turning;
  FlightObservation yaw = o;
  yaw.facing = 0;
  Position sideAim{0, 40, -120};
  for (uint64_t now = 100; now <= 1600; now += 50) {
    auto turn = turning.steerToward(yaw, sideAim, now, true);
    assert(!turn.back);
    assert(turn.state != FlightSubState::StuckRecover);
  }
  assert(c.steerToward(o, aim, 1400).back);
  o.position.z += 3;
  assert(c.steerToward(o, aim, 1550).back);
  assert(!c.steerToward(o, aim, 3100).back);
  FlightController recovering;
  FlightObservation stuck = o;
  stuck.facing = 0;
  recovering.takeoff(stuck, aim, 100, true);
  assert(recovering.steerToward(stuck, aim, 1400).back);
  stuck.facing = 1.2f;
  auto keep = recovering.steerToward(stuck, {0, 40, -120}, 1500);
  assert(keep.back);
  assert(keep.state == FlightSubState::StuckRecover);
  std::cout << "PASS: smooth steering, inverted pitch, stale feedback, recovery and XY packets\n";
}
