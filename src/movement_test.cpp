#include "movement.h"
#include "map_profiles.h"
#include <cassert>
#include <iostream>
#include <deque>

ClientState character(Position p = {}) {
  ClientState s;
  s.valid = true;
  s.health = s.maxHealth = 100;
  s.guid = 77;
  s.position = p;
  s.facing = 0;
  return s;
}

void simulate(const std::vector<Position> &path, float initialFacing,
              float mouseSensitivity, int frameMs, float speed,
              Navigation *ground = nullptr, unsigned delayFrames = 0) {
  auto s = character(path.front());
  s.facing = initialFacing;
  RouteFollower f;
  MouseSteering mouse;
  f.begin(path, s, 0);
  mouse.reset(s.facing);
  std::deque<std::pair<int, bool>> inputQueue;
  for (uint64_t now = frameMs; now < 90000; now += frameMs) {
    auto d = f.step(s, now);
    if (!d.stopReason.empty()) {
      std::cerr << "SIM FAILED gain=" << mouseSensitivity << " dt=" << frameMs
                << " speed=" << speed << " facing=" << initialFacing << " at "
                << s.position.x << ',' << s.position.y
                << " waypoint=" << d.waypoint << " " << d.stopReason << '\n';
      std::abort();
    }
    if (d.arrived) {
      assert(RouteFollower::horizontal(s.position, path.back()) <= 0.81f);
      assert(!d.forward && !d.turn);
      return;
    }
    int pixels = mouse.step(s.facing, d.headingError, d.turn != 0, now);
    assert(std::abs(pixels) <= 60);
    if (std::abs(d.headingError) <= 0.5f)
      assert(std::abs(pixels) <= 20);
    bool forward = d.forward;
    if (delayFrames) {
      inputQueue.push_back({pixels, forward});
      if (inputQueue.size() > delayFrames) {
        pixels = inputQueue.front().first;
        forward = inputQueue.front().second;
        inputQueue.pop_front();
      } else {
        pixels = 0;
        forward = false;
      }
    }
    s.facing = RouteFollower::angle(s.facing - pixels * mouseSensitivity);
    if (forward) {
      s.position.x += std::cos(s.facing) * speed * frameMs / 1000.0f;
      s.position.y += std::sin(s.facing) * speed * frameMs / 1000.0f;
    }
    if (ground) {
      auto r = ground->route(s.position, s.position);
      assert(r.complete && !r.points.empty());
      s.position.z = r.points.front().z;
    }
  }
  std::abort();
}
int main() {
  const std::vector<Position> bent{
      {0, 0, 0}, {12, 0, 0}, {12, 12, 0}, {-5, 12, 0}};
  int scenarios = 0;
  for (float facing : {0.0f, 1.4f, -3.13f, 3.13f})
    for (float gain : {0.001f, 0.004f, 0.012f, 0.04f})
      for (int dt : {25, 50, 100})
        for (float speed : {2.5f, 7.0f}) {
          simulate(bent, facing, gain, dt, speed);
          ++scenarios;
        }
  for (float gain : {0.001f, 0.006f, 0.04f})
    for (unsigned delay : {1u, 2u, 3u}) {
      simulate(bent, 3.1f, gain, 50, 7, nullptr, delay);
      ++scenarios;
    }
  for (const auto &profile : mapProfiles) {
    Navigation nav;
    std::string error;
    assert(nav.load("data/mmaps", error, profile.id));
    auto route = nav.route(profile.sampleStart, profile.sampleEnd);
    assert(route.complete);
    for (float gain : {0.001f, 0.006f, 0.04f}) {
      simulate(route.points, 3.1f, gain, 50, 7, &nav);
      ++scenarios;
    }
  }
  RouteFollower f;
  auto s = character();
  auto begin = [&] {
    s = character();
    f.begin({{0, 0, 0}, {10, 0, 0}}, s, 0);
  };
  begin();
  assert(f.step(s, 251).stopReason.find("timed out") != std::string::npos);
  begin();
  s.valid = false;
  assert(!f.step(s, 50).stopReason.empty());
  begin();
  s.guid = 99;
  assert(!f.step(s, 50).stopReason.empty());
  begin();
  s.health = 0;
  assert(!f.step(s, 50).stopReason.empty());
  begin();
  s.position.x = 30;
  assert(!f.step(s, 50).stopReason.empty());
  begin();
  MotionDecision stopped;
  for (int t = 50; t <= 3200; t += 50)
    stopped = f.step(s, t);
  assert(!stopped.stopReason.empty() && !stopped.forward && !stopped.turn);
  begin();
  s.facing = 1;
  for (int t = 50; t <= 3200; t += 50)
    stopped = f.step(s, t);
  assert(!stopped.stopReason.empty() && !stopped.forward && !stopped.turn);
  begin();
  for (int t = 50; t <= 200; t += 50) {
    s.position.y += 1;
    stopped = f.step(s, t);
  }
  assert(!stopped.stopReason.empty());
  begin();
  f.stop();
  assert(!f.step(s, 50).stopReason.empty());
  // Stale feedback cannot queue a second mouse correction behind the first.
  MouseSteering delayed;
  delayed.reset(0, 0.006f);
  const int pulse = delayed.step(0, 1, true, 50);
  assert(pulse < 0);
  assert(delayed.step(0, 1, true, 100) == 0);
  assert(delayed.step(0, 1, true, 150) == 0);
  assert(delayed.step(0, 1, true, 200) == 0);
  assert(delayed.step(-pulse * 0.006f, 0.7f, true, 250) < 0);
  // W remains stable across small heading noise, but releases before a sharp
  // turn.
  begin();
  assert(f.step(s, 50).forward);
  s.facing = 0.10f;
  assert(f.step(s, 100).forward);
  s.facing = -0.13f;
  assert(f.step(s, 150).forward);
  s.facing = 0.5f;
  auto brake = f.step(s, 200);
  assert(!brake.forward && !brake.turn);
  assert(!f.step(s, 300).turn);
  assert(f.step(s, 400).turn);
  std::cout << "PASS: " << scenarios
            << " mouse-steering simulations (sensitivity, timestep, speed, "
               "corners, wraparound, both meshes)\n";
  std::cout
      << "PASS: stop on stale/invalid readings, changed GUID, death, jump, "
         "route deviation, no forward/turn progress, explicit stop\n";
}
