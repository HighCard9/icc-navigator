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
