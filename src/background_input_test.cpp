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
#include "background_messages.h"
#include "postmessage_keys.h"
#include <cassert>
#include <iostream>
#include <vector>

struct Message {
  unsigned message;
  uint32_t w, l;
};
int main() {
  BackgroundMessages input;
  std::vector<Message> sent;
  auto emit = [&](unsigned m, uint32_t w, uint32_t l) {
    sent.push_back({m, w, l});
    return true;
  };
  input.reset(400, 300);
  assert(input.apply(emit, false, 12));
  assert(sent.size() == 3 && sent[0].message == 0x200 && sent[0].w == 0);
  assert(sent[1].message == 0x204 && sent[1].w == 2);
  assert(sent[2].message == 0x200 && sent[2].w == 2);
  assert((sent[2].l & 0xffff) == 412 && (sent[2].l >> 16) == 300);
  assert(input.apply(emit, true, -12));
  assert(sent.back().message == 0x100 && sent.back().w == 'W');
  assert(sent.back().l == 0x00110001u);
  auto count = sent.size();
  assert(input.apply(emit, true, 0) &&
         sent.size() == count); // No key repeat flood.
  assert(input.stop(emit) && !input.held());
  assert(sent[sent.size() - 2].message == 0x101 &&
         sent[sent.size() - 2].l == 0xc0110001u);
  assert(sent.back().message == 0x205);
  count = sent.size();
  assert(input.stop(emit) && sent.size() == count);

  // Fail at every acquisition/movement send; no held input is forgotten.
  for (int fail = 0; fail < 4; ++fail) {
    input.reset(400, 300);
    int calls = 0;
    sent.clear();
    auto faulty = [&](unsigned m, uint32_t w, uint32_t l) {
      sent.push_back({m, w, l});
      return calls++ != fail;
    };
    assert(!input.apply(faulty, true, 12));
    assert(!input.held());
    if (fail >= 2)
      assert(sent.back().message == 0x205);
  }
  input.reset(400, 300);
  assert(input.apply(emit, true, 0));
  // A failed W release must not prevent the right-button release.
  sent.clear();
  auto failWRelease = [&](unsigned m, uint32_t w, uint32_t l) {
    sent.push_back({m, w, l});
    return m != 0x101;
  };
  assert(!input.stop(failWRelease) && input.held());
  assert(sent.size() == 2 && sent.back().message == 0x205);
  assert(input.stop(emit) && !input.held());
  input.reset(29999, 300);
  assert(!input.apply(emit, true, 12));
  assert(!input.held());
  input.reset(-29999, 300);
  assert(!input.apply(emit, true, -12));
  input.reset(2, 300);
  assert(input.apply(emit, false, -12));
  assert(int16_t(sent.back().l & 0xffff) == -10);
  assert(input.stop(emit));

  ClientState state{};
  state.valid = true;
  state.health = 100;
  state.facing = 0;
  state.position = {10, 10, 10};
  BackgroundMouseProbe probe;
  probe.begin(state, 100);
  assert(probe.step(state, 300).dx == 0);
  assert(probe.step(state, 350).dx == 12);
  state.facing = -0.05f;
  assert(!probe.step(state, 400).passed);
  assert(probe.step(state, 700).dx == -12);
  assert(!probe.step(state, 750).passed);
  state.facing = 0;
  assert(probe.step(state, 1050).passed);
  // Silent discard and response in only one direction must both fail.
  probe.begin(state, 100);
  assert(probe.step(state, 350).dx == 12);
  assert(!probe.step(state, 1851).error.empty());
  probe.begin(state, 100);
  probe.step(state, 350);
  state.facing = -0.05f;
  probe.step(state, 700);
  assert(!probe.step(state, 2201).error.empty());
  // Wrong-sign movement, excessive turn, moving before W, invalid state/time.
  state.facing = 0;
  probe.begin(state, 100);
  probe.step(state, 350);
  state.facing = 0.1f;
  assert(!probe.step(state, 1851).error.empty());
  probe.begin(state, 100);
  state.facing += 1;
  assert(probe.step(state, 200).error.empty());
  probe.begin(state, 100);
  state.position.x += 1;
  assert(!probe.step(state, 200).error.empty());
  probe.begin(state, 100);
  assert(!probe.step(state, 99).error.empty());
  state.valid = false;
  assert(!probe.step(state, 200).error.empty());
  PostMessageKeys keys;
  std::vector<PostedKey> posted;
  auto emitKey = [&](unsigned m, uint32_t w, uint32_t l) {
    posted.push_back({m, w, l});
    return true;
  };
  assert(keys.applyFlight(emitKey, true, false, false, true, false, false));
  assert(keys.wHeld() && keys.spaceHeld() && !keys.descendHeld());
  assert(keys.applyFlight(emitKey, true, false, false, false, true, false));
  assert(!keys.spaceHeld() && keys.descendHeld());
  assert(keys.stop(emitKey) && !keys.held());

  std::cout << "PASS: background message coordinates/key bits, acquisition "
               "failures, release retry, no repeat flood, bounds, "
               "bidirectional mouse probe, ignored/wrong/unsafe feedback\n";
}
