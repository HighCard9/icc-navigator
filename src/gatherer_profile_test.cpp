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
#include "gatherer_profile.h"
#include "flight.h"
#include "client_state.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <map>

int main() {
  const char *sample =
      "<?xml version=\"1.0\"?>\n"
      "<GathererProfile>\n"
      "  <Vectors3>\n"
      "    <Vector3 X=\"10\" Y=\"20\" Z=\"30\" Type=\"Flying\" />\n"
      "    <Vector3 X=\"40\" Y=\"20\" Z=\"32\" Type=\"CanFlyTo\" />\n"
      "    <Vector3 X=\"40\" Y=\"50\" Z=\"28\" Type=\"None\" />\n"
      "  </Vectors3>\n"
      "  <NotLoop>false</NotLoop>\n"
      "</GathererProfile>\n";
  auto parsed = parseGathererProfileXml(sample);
  assert(parsed.valid && parsed.flying && !parsed.notLoop);
  assert(parsed.waypoints.size() == 3);
  assert(parsed.waypoints[0].type == GathererWaypointType::Flying);
  assert(parsed.waypoints[1].type == GathererWaypointType::CanFlyTo);
  assert(parsed.waypoints[2].type == GathererWaypointType::None);
  PatrolLoop loop;
  assert(applyGathererProfile(parsed, loop) && loop.closed() && loop.looping());

  auto sholazar = loadGathererProfileFile("data/routes/sholazar_flying.xml");
  assert(sholazar.valid && sholazar.flying && !sholazar.notLoop);
  assert(sholazar.waypoints.size() == 307);
  int flying = 0, canFlyTo = 0;
  for (const auto &wp : sholazar.waypoints) {
    if (wp.type == GathererWaypointType::Flying)
      ++flying;
    if (wp.type == GathererWaypointType::CanFlyTo)
      ++canFlyTo;
  }
  assert(flying == 305 && canFlyTo == 2);
  assert(std::abs(sholazar.waypoints.front().position.x - 4834.919f) < 0.01f);
  PatrolLoop sholazarLoop;
  assert(applyGathererProfile(sholazar, sholazarLoop));
  assert(sholazarLoop.closed() && sholazarLoop.points().size() == 307);
  assert(sholazarLoop.length() > 1000.f);

  const char *openRoute =
      "<GathererProfile><Vectors3>"
      "<Vector3 X=\"0\" Y=\"0\" Z=\"10\" Type=\"Flying\" />"
      "<Vector3 X=\"30\" Y=\"0\" Z=\"12\" Type=\"Flying\" />"
      "</Vectors3><NotLoop>true</NotLoop></GathererProfile>";
  auto opened = parseGathererProfileXml(openRoute);
  PatrolLoop openLoop;
  assert(opened.notLoop && applyGathererProfile(opened, openLoop));
  assert(!openLoop.looping() && openLoop.closed());

  std::map<uint32_t, unsigned char> memory;
  auto put = [&](uint32_t a, auto v) {
    auto *p = reinterpret_cast<unsigned char *>(&v);
    for (size_t i = 0; i < sizeof(v); ++i)
      memory[a + i] = p[i];
  };
  MemoryRead read = [&](uint32_t a, void *out, size_t size) {
    auto *p = static_cast<unsigned char *>(out);
    for (size_t i = 0; i < size; ++i) {
      auto it = memory.find(a + i);
      if (it == memory.end())
        return false;
      p[i] = it->second;
    }
    return true;
  };
  put(0xc79ce0, uint32_t(0x100000));
  put(0x102ed0, uint32_t(0x200000));
  put(0x2000c0, uint64_t(123));
  put(0x2000ac, uint32_t(0x300000));
  put(0x300030, uint64_t(123));
  put(0x300014, uint32_t(4));
  put(0x30003c, uint32_t(0));
  put(0x300790, uint64_t(0));
  put(0x300798, Position{100, 200, 40});
  put(0x3007a8, 0.5f);
  put(0x3007ac, 0.25f);
  put(0x3007cc, uint32_t(kMoveFlagFlying | kMoveFlagCanFly));
  put(0x300008, uint32_t(0x500000));
  put(0x500060, uint32_t(17000));
  put(0x500080, uint32_t(21000));
  put(0x5000d8, uint32_t(80));
  uint32_t cached = 0;
  auto state = readClientState(read, 0x400000, cached);
  assert(state.valid && state.movementValid && state.flying && state.canFly);
  assert(std::abs(state.pitch - 0.25f) < 0.001f);

  FlightController flight;
  FlightObservation obs;
  obs.valid = true;
  obs.mounted = false;
  obs.position = {0, 0, 10};
  obs.facing = 0;
  auto mountCmd = flight.takeoff(obs, {40, 0, 30}, 1000, true);
  assert(mountCmd.mount && mountCmd.state == FlightSubState::Mount);

  obs.mounted = true;
  auto takeoffCmd = flight.takeoff(obs, {40, 0, 30}, 1100, true);
  assert(takeoffCmd.ascend && takeoffCmd.state == FlightSubState::Takeoff);

  FlightController formFlight;
  FlightObservation form;
  form.valid = true;
  form.mounted = false;
  form.canFly = true;
  form.flying = false;
  form.position = {0, 0, 10};
  auto formTakeoff = formFlight.takeoff(form, {40, 0, 30}, 1000, true);
  assert(!formTakeoff.mount);
  assert(formTakeoff.ascend && formTakeoff.state == FlightSubState::Takeoff);

  obs.flying = true;
  obs.position = {0, 0, 12};
  auto ascendCmd = flight.takeoff(obs, {40, 0, 30}, 1200, true);
  assert(ascendCmd.ascend);

  obs.position = {0, 0, 28};
  obs.facing = 0;
  PatrolLoop cruise;
  cruise.setPoints({{0, 0, 28}, {40, 0, 30}, {80, 0, 26}, {40, 30, 28}});
  auto cruiseCmd = flight.cruise(obs, cruise, 0, 2000);
  assert(cruiseCmd.forward || std::abs(cruiseCmd.headingError) > 0.5f);
  assert(flightArrived3d({10, 0, 28}, {12, 0, 29}, 12.f));
  assert(!flightArrived3d({0, 0, 28}, {40, 0, 30}, 12.f));
  auto look = flightLookahead(cruise, 0, 48.f);
  assert(look.x > 20.f);

  obs.position = {5, 0, 28};
  auto first = flight.steerToward(obs, {80, 0, 28}, 3000, true);
  (void)first;
  auto stuck = flight.steerToward(obs, {80, 0, 28}, 4300, true);
  assert(stuck.state == FlightSubState::StuckRecover && stuck.ascend);

  obs.position = {20, 0, 40};
  obs.flying = true;
  obs.mounted = true;
  // Changing the requested phase must not cancel a timed recovery.
  auto during = flight.descendTo(obs, {22, 0, 12}, 5000);
  assert(during.state == FlightSubState::StuckRecover && during.back &&
         during.ascend && !during.descend);
  const auto resumeAt = 4300 + kFlightRecoverMs;
  auto descend = flight.descendTo(obs, {22, 0, 12}, resumeAt);
  assert(descend.state == FlightSubState::Descend && descend.descend);

  obs.position = {22, 0, 16};
  auto land = flight.descendTo(obs, {22, 0, 12}, resumeAt + 200);
  assert(land.state == FlightSubState::Land && land.descend && !land.forward);

  obs.position = {22, 0, 12.4f};
  auto hoverLand = flight.descendTo(obs, {22, 0, 12}, resumeAt + 280);
  assert(hoverLand.state == FlightSubState::Land && hoverLand.descend &&
         !hoverLand.ascend && !hoverLand.forward);
  auto heldLand =
      flight.descendTo(obs, {22, 0, 12}, resumeAt + 280 + kFlightStuckMs + 80);
  assert(heldLand.state == FlightSubState::Land && heldLand.descend &&
         !heldLand.ascend && !heldLand.back);

  FlightController smooth;
  FlightObservation cruiseObs;
  cruiseObs.valid = true;
  cruiseObs.flying = true;
  cruiseObs.canFly = true;
  cruiseObs.mounted = false;
  cruiseObs.facing = 0;
  int chatter = 0;
  bool prevAsc = false, prevDsc = false;
  for (int i = 0; i < 40; ++i) {
    cruiseObs.position = {float(i), 0.f, 30.f + ((i % 2) ? 1.4f : -1.4f)};
    auto step = smooth.steerToward(cruiseObs, {80.f, 0.f, 30.f}, 1000 + i * 50,
                                   true);
    if ((step.ascend && !prevAsc) || (step.descend && !prevDsc))
      ++chatter;
    prevAsc = step.ascend;
    prevDsc = step.descend;
  }
  assert(chatter <= 2);

  FlightObservation farObs = cruiseObs;
  farObs.position = {0, 0, 40};
  auto flyOver = smooth.descendTo(farObs, {180, 0, -20}, 4000);
  assert(flyOver.state == FlightSubState::Descend);
  assert(flyOver.descend);
  assert(flyOver.aim.z >= -20.f + kFlightCruiseClearYards - 0.1f);
  assert(flyOver.aim.z < 40.f);

  FlightCommand climb;
  climb.aim = {40, 0, 20};
  flightClimbOver(climb, 12.f, 28.f);
  assert(climb.ascend && !climb.descend && climb.aim.z >= 42.f);

  FlightObservation grounded = farObs;
  grounded.flying = false;
  grounded.position = {10, 0, -60};
  auto recover = smooth.descendTo(grounded, {160, 0, -70}, 5000);
  assert(recover.state == FlightSubState::Takeoff);
  assert(recover.ascend && !recover.descend);

  FlightController lift;
  FlightObservation climbObs;
  climbObs.valid = true;
  climbObs.flying = true;
  climbObs.canFly = true;
  climbObs.position = {0, 0, 0};
  climbObs.facing = 0;
  auto rising = lift.takeoff(climbObs, {80, 0, 30}, 1000, true);
  assert(rising.state == FlightSubState::Ascend);
  assert(rising.ascend && !rising.forward);
  FlightCommand pinned{};
  for (int i = 0; i < 40; ++i)
    pinned = lift.takeoff(climbObs, {80, 0, 30}, 1100 + i * 50, true);
  assert(pinned.state == FlightSubState::StuckRecover);
  assert(pinned.back && pinned.ascend && !pinned.forward);

  FlightProbeHit probes[3]{};
  probes[0].hit = true;
  probes[0].distance = 11.f;
  probes[0].obstacleTop = 36.f;
  probes[0].lateral = 0.f;
  probes[1].hit = true;
  probes[1].distance = 12.f;
  probes[1].obstacleTop = 34.f;
  probes[1].lateral = 0.5f;
  probes[2].hit = false;
  probes[2].distance = 1e9f;
  probes[2].lateral = -0.5f;
  auto avoid = chooseFlightClearance({0, 0, 22}, {40, 0, 22}, 0, probes, 3);
  assert(avoid.blocked);
  assert(avoid.yawBias < -0.1f);
  assert(!avoid.climb);
  FlightCommand steered;
  steered.aim = {40, 0, 22};
  applyFlightAvoidance(steered, {0, 0, 22}, avoid);
  assert(steered.aim.y < -1.f);
  assert(!steered.ascend);
  assert(steered.aim.z < 30.f);
  FlightProbeHit cruiseHit[3]{};
  cruiseHit[0].hit = true;
  cruiseHit[0].distance = 14.f;
  cruiseHit[0].obstacleTop = 18.f;
  cruiseHit[0].lateral = 0.f;
  cruiseHit[1].hit = true;
  cruiseHit[1].distance = 15.f;
  cruiseHit[1].obstacleTop = 18.f;
  cruiseHit[1].lateral = 0.5f;
  cruiseHit[2].hit = false;
  cruiseHit[2].lateral = -0.5f;
  auto cruiseAvoid =
      chooseFlightClearance({0, 0, 20}, {60, 0, 20}, 0, cruiseHit, 3);
  assert(cruiseAvoid.blocked && cruiseAvoid.yawBias < -0.1f);
  assert(flightTransitAltitude(20.f, 4.f, 28.f) >= 42.f);
  Position ring[2] = {{10, 0, 4}, {13, 0, 4}};
  bool clearDrop[2] = {false, true};
  auto drop = flightClearDropPoint({10, 0, 4}, ring, clearDrop, 2);
  assert(std::abs(drop.x - 13.f) < 0.01f);

  std::cout << "PASS: GathererProfile XML, Sholazar flying route, 12340 flight "
               "flags, takeoff/cruise/arrival/stuck/descend\n";
}
