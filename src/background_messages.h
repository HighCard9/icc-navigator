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
#include "movement.h"

// Message-only transport: deliberately never changes the desktop input state.
// A successful emit means queued, not that a game consumed the input.
class BackgroundMessages {
  int x_ = 0, y_ = 0;
  bool w_ = false, right_ = false;

public:
  static constexpr unsigned keyDown = 0x100, keyUp = 0x101;
  static constexpr unsigned mouseMove = 0x200, rightDown = 0x204,
                            rightUp = 0x205;
  uint32_t point() const {
    return uint16_t(x_) | (uint32_t(uint16_t(y_)) << 16);
  }
  bool held() const { return w_ || right_; }
  void reset(int x, int y) {
    x_ = x;
    y_ = y;
    w_ = right_ = false;
  }
  template <typename Emit> bool stop(Emit emit) {
    bool ok = true;
    // Attempt both releases even when the first fails; retain failed ownership.
    if (w_) {
      if (emit(keyUp, 'W', 0xc0110001u))
        w_ = false;
      else
        ok = false;
    }
    if (right_) {
      if (emit(rightUp, 0, point()))
        right_ = false;
      else
        ok = false;
    }
    return ok;
  }
  template <typename Emit> bool apply(Emit emit, bool forward, int dx) {
    // No wrapping/recentering: that would create a reverse turn in the game.
    if (dx < -120 || dx > 120 || x_ + dx < -30000 || x_ + dx > 30000) {
      stop(emit);
      return false;
    }
    if (w_ && !forward) {
      if (!emit(keyUp, 'W', 0xc0110001u)) {
        stop(emit);
        return false;
      }
      w_ = false;
    }
    if (!right_) {
      if (!emit(mouseMove, 0, point()) || !emit(rightDown, 2, point())) {
        stop(emit);
        return false;
      }
      right_ = true;
    }
    if (dx) {
      int previous = x_;
      x_ += dx;
      if (!emit(mouseMove, 2, point())) {
        x_ = previous;
        stop(emit);
        return false;
      }
    }
    if (!w_ && forward) {
      if (!emit(keyDown, 'W', 0x00110001u)) {
        stop(emit);
        return false;
      }
      w_ = true;
    }
    return true;
  }
};

// Require responses in BOTH directions before W can ever be requested.
// This is evidence of turn response, not proof that the real cursor is
// isolated.
class BackgroundMouseProbe {
  uint64_t began_ = 0, phaseBegan_ = 0;
  float facing_ = 0;
  Position position_{};
  int phase_ = 0;

public:
  struct Result {
    int dx = 0;
    bool passed = false;
    std::string error;
  };
  void begin(const ClientState &s, uint64_t now) {
    began_ = phaseBegan_ = now;
    position_ = s.position;
    facing_ = s.facing;
    phase_ = 0;
    gain_ = 0.006f;
  }
  Result step(const ClientState &s, uint64_t now) {
    Result r;
    if (!s.valid || !s.health || !std::isfinite(s.facing) ||
        now < phaseBegan_ || !std::isfinite(s.position.x) ||
        !std::isfinite(s.position.y) || !std::isfinite(s.position.z)) {
      r.error = "Invalid character reading during background mouse test.";
      return r;
    }
    if (RouteFollower::horizontal(s.position, position_) > 0.4f ||
        std::abs(s.position.z - position_.z) > 0.5f) {
      r.error = "Character moved during the mouse test. Disable autorun and "
                "stand still.";
      return r;
    }
    if (phase_ == 3) {
      r.passed = true;
      return r;
    }
    float change = RouteFollower::angle(s.facing - facing_);
    if (std::abs(change) > 0.8f) {
      // A bumped mouse or a focus click can swing facing. Keep calibrating
      // instead of aborting the run.
      facing_ = s.facing;
      phaseBegan_ = now;
      return r;
    }
    if (phase_ == 0) {
      if (now - began_ < 250)
        return r;
      facing_ = s.facing;
      phase_ = 1;
      phaseBegan_ = now;
      r.dx = 12;
      return r;
    }
    bool responded = phase_ == 1 ? change < -0.015f : change > 0.015f;
    // Allow the first small pulse to settle before sending its opposite.
    if (responded && now - phaseBegan_ >= 350) {
      gain_ = std::abs(change) / 12.0f;
      if (phase_ == 1) {
        facing_ = s.facing;
        phase_ = 2;
        phaseBegan_ = now;
        r.dx = -12;
      } else {
        phase_ = 3;
        r.passed = true;
      }
      return r;
    }
    if (now - phaseBegan_ > 1500)
      r.error = "Background mouse-look did not respond in both directions. W "
                "was NOT started. Export diagnostics to inspect native input "
                "delivery.";
    return r;
  }
  float gain() const { return gain_; }

private:
  float gain_ = 0.006f;
};
