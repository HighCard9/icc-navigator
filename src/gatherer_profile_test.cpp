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
  auto descend = flight.descendTo(obs, {22, 0, 12}, 5000);
  assert(descend.state == FlightSubState::Descend && descend.descend);

  obs.position = {22, 0, 16};
  auto land = flight.descendTo(obs, {22, 0, 12}, 5200);
  assert(land.state == FlightSubState::Land && land.descend && !land.forward);

  std::cout << "PASS: GathererProfile XML, Sholazar flying route, 12340 flight "
               "flags, takeoff/cruise/arrival/stuck/descend\n";
}
