#pragma once
#include <cstdint>

struct CorpseRun {
  enum Action { Idle, Release, Walk, Retrieve, Wait, Resume, Timeout };
  bool active = false, released = false;
  uint64_t started = 0, lastPulse = 0, arrived = 0, living = 0;
  unsigned releases = 0;
  Action tick(uint64_t now, bool ghost, bool alive, float distance) {
    if (!active) {
      if (ghost || alive) return Idle;
      active = true;
      started = now;
    }
    if (now - started > 600000) return Timeout;
    if (!ghost && alive) {
      if (!living) living = now;
      return now - living >= 700 ? Resume : Wait;
    }
    living = 0;
    if (!ghost) {
      if (released) return Wait;
      if (now - started > 20000) return Timeout;
      if (now - started >= 800 && releases < 4 &&
          (!releases || now - lastPulse >= 3500)) {
        ++releases;
        lastPulse = now;
        return Release;
      }
      return Wait;
    }
    released = true;
    if (distance > 15.f) {
      arrived = 0;
      return Walk;
    }
    if (!arrived) arrived = now;
    if (now - arrived > 150000) return Timeout;
    if (now - arrived >= 500 && now - lastPulse >= 2000) {
      lastPulse = now;
      return Retrieve;
    }
    return Wait;
  }
};
