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
#include "map_profiles.h"
#include <algorithm>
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
    assert(std::abs(pixels) <= 120);
    if (std::abs(d.headingError) <= 0.20f)
      assert(std::abs(pixels) <= 20);
    bool forward = d.forward && !mouse.blocksForward();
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
    auto directory = resolveMapDirectory(".", profile.id);
    if (directory.empty())
      continue;
    Navigation nav;
    std::string error;
    assert(nav.load(directory, error, profile.id));
    auto route = nav.route(profile.sampleStart, profile.sampleEnd);
    if (!route.complete)
      continue;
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
  // A pulse that never changes facing must not stall the turn forever.
  assert(delayed.step(0, 1, true, 320) < 0);
  delayed.reset(0, 0.006f);
  assert(delayed.step(0, 1, true, 50) < 0);
  assert(delayed.step(-pulse * 0.006f, 0.7f, true, 250) == 0);
  assert(delayed.step(-pulse * 0.006f, 0.7f, true, 300) < 0);
  // Calibrated turns are larger, bounded to the unchanged bridge limit,
  // never repeated on stale/partial feedback, and keep W blocked until settled.
  MouseSteering fast;
  fast.reset(0, .006f, true);
  int big = fast.step(0, 1.5707963f, true, 50);
  assert(big == -120 && fast.blocksForward());
  assert(fast.step(0, 0, false, 100) == 0 && fast.blocksForward());
  assert(fast.step(.36f, 1.2f, true, 150) == 0 && fast.blocksForward());
  assert(fast.step(.72f, .85f, true, 200) == 0 && fast.blocksForward());
  assert(fast.step(.72f, .85f, true, 250) < 0);
  // 90/180-degree turns, both directions, wraparound and modest calibration
  // error.
  for (float gain : {.001f, .006f, .012f, .04f})
    for (float target : {-3.1415926f, -1.5707963f, 1.5707963f, 3.1415926f})
      for (float ratio : {.8f, 1.f, 1.2f}) {
        fast.reset(3.1f, gain * ratio, true);
        float facing = 3.1f;
        const float goal = RouteFollower::angle(facing + target);
        bool done = false;
        for (uint64_t t = 50; t <= 5000; t += 50) {
          float error = RouteFollower::angle(goal - facing);
          int dx = fast.step(facing, error, std::abs(error) > .04f, t);
          assert(std::abs(dx) <= 120);
          facing = RouteFollower::angle(facing - dx * gain);
          if (std::abs(RouteFollower::angle(goal - facing)) < .065f &&
              !fast.blocksForward()) {
            if (gain == .006f && ratio == 1.f) {
              assert(t <= 1000);
              std::cout << "Calibrated turn " << target << " rad settled in "
                        << t << " ms\n";
            }
            done = true;
            break;
          }
        }
        assert(done);
      }
  // W remains stable across small heading noise and gentle bends, but releases
  // before a sharp turn.
  begin();
  assert(f.step(s, 50).forward);
  s.facing = 0.10f;
  assert(f.step(s, 100).forward);
  s.facing = -0.13f;
  assert(f.step(s, 150).forward);
  s.facing = 0.35f;
  assert(f.step(s, 200).forward);
  s.facing = 1.15f;
  auto brake = f.step(s, 250);
  assert(!brake.forward);
  assert(f.step(s, 400).turn);
  // Outdoor trips may last longer than the old 90-second test cap.
  {
    RouteFollower longTrip;
    auto walker = character();
    longTrip.begin({{0, 0, 0}, {400, 0, 0}}, walker, 0);
    MotionDecision last;
    for (uint64_t t = 50; t <= 100000; t += 50) {
      last = longTrip.step(walker, t);
      assert(last.stopReason.find("90-second") == std::string::npos);
      if (!last.stopReason.empty() || last.arrived)
        break;
      walker.position.x += 0.2f;
    }
    assert(last.stopReason.empty() || last.arrived);
    assert(walker.position.x > 300);
  }
  // Stall detection remains after a long elapsed time.
  {
    RouteFollower stalled;
    auto idle = character();
    stalled.begin({{0, 0, 0}, {400, 0, 0}}, idle, 0);
    MotionDecision last;
    for (uint64_t t = 50; t <= 95000; t += 50) {
      last = stalled.step(idle, t);
      assert(last.stopReason.empty());
      idle.position.x += 0.15f;
    }
    for (uint64_t t = 95050; t <= 99000; t += 50) {
      last = stalled.step(idle, t);
      if (!last.stopReason.empty())
        break;
    }
    assert(last.stopReason.find("progress") != std::string::npos);
  }
  std::cout << "PASS: " << scenarios
            << " mouse-steering simulations (sensitivity, timestep, speed, "
               "corners, wraparound, both meshes)\n";
  std::cout
      << "PASS: stop on stale/invalid readings, changed GUID, death, jump, "
         "route deviation, no forward/turn progress, explicit stop\n";
  std::cout << "PASS: no 90-second trip cap; stall checks remain\n";
}
