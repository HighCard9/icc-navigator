#include "postmessage_keys.h"
#include "wasd_steering.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

static float wrap(float v) { return RouteFollower::angle(v); }

int main() {
  // Live turn-rate calibration from observed facing while A is held.
  {
    WasdSteering steer;
    steer.reset(0, 0);
    assert(std::abs(steer.turnRate() - WasdSteering::kDefaultTurnRate) < 1e-5f);
    float facing = 0;
    auto keys = steer.step(facing, 1.2f, true, false, 50);
    assert(keys.a && !keys.d);
    const float actual = 2.40f;
    for (int i = 1; i <= 16; ++i) {
      facing = wrap(facing + actual * 0.05f);
      keys = steer.step(facing, 1.2f, true, false, 50 + i * 50);
      assert(keys.a);
    }
    assert(steer.calibrated());
    assert(std::abs(steer.turnRate() - actual) < 0.25f);
  }

  // Deadband hysteresis: enter near 0.10 rad, stay engaged until ~0.045 rad.
  {
    WasdSteering steer;
    steer.reset(0, 0);
    auto idle = steer.step(0, 0.05f, true, false, 50);
    assert(!idle.a && !idle.d);
    auto below = steer.step(0, 0.10f, true, false, 80);
    assert(!below.a && !below.d);
    auto enter = steer.step(0, 0.40f, true, false, 100);
    assert(enter.a && !enter.d);
    auto still = steer.step(0.10f, 0.36f, true, false, 150);
    assert(still.a && !still.d);
    auto leave = steer.step(0.38f, 0.02f, true, false, 200);
    assert(!leave.a && !leave.d);
    // After release, a residual error below the enter threshold must not
    // restart turning; that hysteresis is what keeps straight segments quiet.
    auto quiet = steer.step(0.38f, 0.05f, true, false, 350);
    assert(!quiet.a && !quiet.d);
    auto reenter = steer.step(0.38f, 0.14f, true, false, 400);
    assert(reenter.a && !reenter.d);
  }

  // Small left/right noise on a straight segment never oscillates A/D.
  {
    WasdSteering steer;
    steer.reset(0, 0);
    int flips = 0, last = 0, turns = 0;
    const float noise[] = {0.04f,  -0.03f, 0.05f,  -0.045f, 0.02f,
                           -0.05f, 0.03f,  -0.02f, 0.048f,  -0.041f};
    for (int i = 0; i < 10; ++i) {
      auto keys = steer.step(0, noise[i], true, false, 50 + i * 50);
      int dir = keys.a ? 1 : keys.d ? -1 : 0;
      if (dir)
        ++turns;
      if (dir && last && dir != last)
        ++flips;
      if (dir)
        last = dir;
      assert(!(keys.a && keys.d));
    }
    assert(turns == 0 && flips == 0);
  }

  // Timed pulse / continuous hold releases before the heading crosses zero.
  {
    WasdSteering steer;
    steer.reset(0, 0);
    float facing = 0;
    float error = 0.55f;
    auto keys = steer.step(facing, error, true, false, 50);
    assert(keys.a && keys.w);
    bool releasedEarly = false;
    uint64_t releaseAt = 0;
    bool held = keys.a;
    for (int i = 1; i <= 20; ++i) {
      if (held)
        facing = wrap(facing + steer.turnRate() * 0.05f);
      error = wrap(0.55f - facing);
      keys = steer.step(facing, error, true, false, 50 + i * 50);
      held = keys.a;
      if (!keys.a && !releasedEarly) {
        releasedEarly = true;
        releaseAt = 50 + i * 50;
        assert(error > 0.0f);
      }
    }
    assert(releasedEarly);
    assert(releaseAt <= 350);
    assert(std::abs(error) < 0.20f);
    assert(error > -0.05f);
  }

  // Fine correction holds A/D until heading error falls through the exit
  // window. Sub-tick 16-80 ms pulses cannot be timed on the 50 ms timer.
  {
    WasdSteering steer;
    steer.reset(0, 0);
    auto start = steer.step(0, 0.40f, true, false, 50);
    assert(start.a && start.w);
    auto held = steer.step(0.00f, 0.36f, true, false, 100);
    assert(held.a && !held.d);
    auto later = steer.step(0.34f, 0.02f, true, false, 150);
    assert(!later.a && !later.d);
  }

  // Settle window covers WoW's unfocused key-up latency so a stale facing
  // sample cannot fire a second A pulse or an immediate D reversal.
  {
    WasdSteering steer;
    steer.reset(0, 0);
    auto first = steer.step(0, 0.45f, true, false, 50);
    assert(first.a && !first.d);
    auto midHold = steer.step(0, 0.45f, true, false, 80);
    assert(midHold.a && !midHold.d);
    auto released = steer.step(0.40f, 0.02f, true, false, 140);
    assert(!released.a && !released.d);
    auto stale = steer.step(0.40f, 0.18f, true, false, 190);
    assert(!stale.a && !stale.d);
    auto reverse = steer.step(0.40f, -0.55f, true, false, 200);
    assert(!reverse.a && !reverse.d);
    auto afterSettle = steer.step(0.40f, 0.18f, true, false, 280);
    assert(afterSettle.a && !afterSettle.d);
  }

  // A single >90 degree noisy reverse sample cannot slam A into D.
  {
    WasdSteering steer;
    steer.reset(0, 0);
    auto hold = steer.step(0, 1.20f, true, false, 50);
    assert(hold.a && !hold.d);
    auto noise = steer.step(0, -2.00f, true, false, 100);
    assert(noise.a && !noise.d);
    auto confirm = steer.step(0, -2.00f, true, false, 150);
    assert(!confirm.a && !confirm.d);
  }

  // Gentle/medium curves keep W; sharp errors and gather facing release W.
  {
    WasdSteering steer;
    steer.reset(0, 0);
    auto curve = steer.step(0, 0.45f, true, false, 50);
    assert(curve.w && curve.a);
    steer.reset(0, 0);
    auto medium = steer.step(0, 0.90f, true, false, 50);
    assert(medium.w && medium.a);
    steer.reset(0, 0);
    auto sharp = steer.step(0, 1.20f, true, false, 50);
    assert(!sharp.w && sharp.a);
    steer.reset(0, 0);
    auto face = steer.step(0, 0.20f, false, true, 50);
    assert(!face.w && face.a);
  }

  // Stop and arrival release every key.
  {
    WasdSteering steer;
    steer.reset(0, 0);
    auto moving = steer.step(0, 0.40f, true, false, 50);
    assert(moving.w && moving.a);
    steer.stop();
    auto stopped = steer.step(0.1f, 0.0f, false, false, 100);
    assert(!stopped.w && !stopped.a && !stopped.d);
    steer.reset(0, 0);
    steer.step(0, -0.40f, true, false, 50);
    auto arrived = steer.step(0, 0.0f, false, false, 100);
    assert(!arrived.any());
  }

  // Simulated 90-degree keyboard turn settles without reversing.
  {
    WasdSteering steer;
    float facing = 0;
    const float goal = 1.5707963f;
    steer.reset(facing, 0);
    bool settled = false;
    int reversals = 0, last = 0;
    for (uint64_t t = 50; t <= 2000; t += 50) {
      float error = wrap(goal - facing);
      auto keys = steer.step(facing, error, false, true, t);
      int dir = keys.a ? 1 : keys.d ? -1 : 0;
      if (dir && last && dir != last)
        ++reversals;
      if (dir)
        last = dir;
      if (keys.a)
        facing = wrap(facing + steer.turnRate() * 0.05f);
      if (keys.d)
        facing = wrap(facing - steer.turnRate() * 0.05f);
      if (std::abs(wrap(goal - facing)) < 0.08f && !keys.a && !keys.d) {
        settled = true;
        break;
      }
    }
    assert(settled);
    assert(reversals == 0);
  }

  // PostMessage packing, held-state tracking and clean KEYUP release.
  {
    assert(scanCodeForVk('W') == 0x11);
    assert(scanCodeForVk('A') == 0x1E);
    assert(scanCodeForVk('D') == 0x20);
    assert(scanCodeForVk('G') == 0x22);
    assert(scanCodeForVk(0x20) == 0x39);
    assert(keyMessageLParam(0x11, true) == 0x00110001u);
    assert(keyMessageLParam(0x11, false) == 0xC0110001u);
    PostMessageKeys keys;
    std::vector<PostedKey> sent;
    auto emit = [&](unsigned m, uint32_t w, uint32_t l) {
      sent.push_back({m, w, l});
      return true;
    };
    assert(keys.apply(emit, true, true, false));
    assert(keys.wHeld() && keys.aHeld() && !keys.dHeld());
    assert(sent.size() == 2);
    assert(sent[0].message == 0x100 && sent[0].vk == 'W');
    assert(sent[1].message == 0x100 && sent[1].vk == 'A');
    auto count = sent.size();
    assert(keys.apply(emit, true, true, false) && sent.size() == count);
    assert(keys.apply(emit, true, false, true));
    assert(!keys.aHeld() && keys.dHeld());
    keys.setInteractVk('G');
    assert(keys.interactDown(emit) && keys.interactHeld());
    assert(sent.back().vk == 'G' && sent.back().lParam == 0x00220001u);
    keys.setMountVk('T');
    assert(keys.mountVk() == 'T');
    assert(keys.mountDown(emit) && keys.mountHeld());
    assert(sent.back().vk == 'T' && sent.back().message == 0x100);
    assert(keys.mountUp(emit) && !keys.mountHeld());
    keys.setMountVk(0);
    count = sent.size();
    assert(keys.mountDown(emit) && sent.size() == count);
    assert(keys.jumpDown(emit) && keys.jumpHeld());
    assert(sent.back().vk == 0x20 && sent.back().lParam == 0x00390001u);
    assert(keys.jumpUp(emit) && !keys.jumpHeld());
    assert(keys.stop(emit) && !keys.held());
    bool sawWUp = false, sawDUp = false, sawGUp = false;
    for (const auto &k : sent) {
      if (k.message == 0x101 && k.vk == 'W')
        sawWUp = true;
      if (k.message == 0x101 && k.vk == 'D')
        sawDUp = true;
      if (k.message == 0x101 && k.vk == 'G')
        sawGUp = true;
    }
    assert(sawWUp && sawDUp && sawGUp);
    count = sent.size();
    assert(keys.stop(emit) && sent.size() == count);
  }

  // Simulate WoW deactivate clearing held keys: reassert KEYUP then KEYDOWN.
  {
    PostMessageKeys keys;
    std::vector<PostedKey> sent;
    auto emit = [&](unsigned m, uint32_t w, uint32_t l) {
      sent.push_back({m, w, l});
      return true;
    };
    assert(keys.apply(emit, true, false, false));
    sent.clear();
    // Client dropped W, but navigator still thinks it is held. apply() alone
    // would not re-post because held == want.
    assert(keys.apply(emit, true, false, false) && sent.empty());
    assert(keys.reassert(emit));
    assert(sent.size() == 2);
    assert(sent[0].message == 0x101 && sent[0].vk == 'W');
    assert(sent[0].lParam == 0xC0110001u);
    assert(sent[1].message == 0x100 && sent[1].vk == 'W');
    assert(sent[1].lParam == 0x00110001u);
    sent.clear();
    assert(keys.repeatHeld(emit));
    assert(sent.size() == 1 && sent[0].message == 0x100);
    assert(sent[0].lParam == 0x40110001u);
  }

  std::cout << "PASS: WASD turn-rate calibration, deadband hysteresis, no "
               "oscillation, timed pulse anticipation, curve W hold, sharp W "
               "release, stop/arrival release, PostMessage key packing\n";
}
