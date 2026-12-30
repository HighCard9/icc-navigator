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

// Platform-independent PostMessage key packing and held-state tracking.
// Windows code posts these values with PostMessageW; Linux tests exercise the
// same transitions without a desktop.
struct PostedKey {
  unsigned message = 0;
  uint32_t vk = 0;
  uint32_t lParam = 0;
};

inline unsigned scanCodeForVk(int vk) {
  switch (vk) {
  case 'A':
    return 0x1E;
  case 'D':
    return 0x20;
  case 'G':
    return 0x22;
  case 'S':
    return 0x1F;
  case 'W':
    return 0x11;
  case 'X':
    return 0x2D;
  case 0x20: // VK_SPACE
    return 0x39;
  default:
    break;
  }
  if (vk >= 'A' && vk <= 'Z') {
    static constexpr unsigned letters[26] = {
        0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25,
        0x26, 0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F,
        0x11, 0x2D, 0x15, 0x2C};
    return letters[vk - 'A'];
  }
  if (vk >= '0' && vk <= '9') {
    static constexpr unsigned digits[10] = {0x0B, 0x02, 0x03, 0x04, 0x05,
                                            0x06, 0x07, 0x08, 0x09, 0x0A};
    return digits[vk - '0'];
  }
  return 0;
}

inline uint32_t keyMessageLParam(unsigned scan, bool down, bool repeat = false) {
  uint32_t lp = 1u | (scan << 16);
  if (!down)
    lp |= 0xC0000000u;
  else if (repeat)
    lp |= 0x40000000u;
  return lp;
}

class PostMessageKeys {
  bool w_ = false, a_ = false, d_ = false, s_ = false, space_ = false,
       descend_ = false, interactHeld_ = false, jumpHeld_ = false,
       mountHeld_ = false;
  int interactVk_ = 'G';
  unsigned interactScan_ = 0x22;
  int mountVk_ = 0;
  unsigned mountScan_ = 0;

  template <typename Emit>
  bool setKey(Emit emit, bool &held, int vk, unsigned scan, bool want) {
    if (held == want)
      return true;
    PostedKey key{want ? 0x100u : 0x101u, uint32_t(vk),
                  keyMessageLParam(scan, want)};
    if (!emit(key.message, key.vk, key.lParam))
      return false;
    held = want;
    return true;
  }

public:
  static constexpr unsigned keyDown = 0x100, keyUp = 0x101;
  bool wHeld() const { return w_; }
  bool aHeld() const { return a_; }
  bool dHeld() const { return d_; }
  bool sHeld() const { return s_; }
  bool spaceHeld() const { return space_; }
  bool descendHeld() const { return descend_; }
  bool interactHeld() const { return interactHeld_; }
  bool jumpHeld() const { return jumpHeld_; }
  bool mountHeld() const { return mountHeld_; }
  bool held() const {
    return w_ || a_ || d_ || s_ || space_ || descend_ || interactHeld_ ||
           jumpHeld_ || mountHeld_;
  }
  int interactVk() const { return interactVk_; }
  int mountVk() const { return mountVk_; }
  void setInteractVk(int vk, unsigned scan = 0) {
    interactVk_ = vk > 0 ? vk : 'G';
    interactScan_ = scan ? scan : scanCodeForVk(interactVk_);
    if (!interactScan_)
      interactScan_ = 0x22;
  }
  void setMountVk(int vk, unsigned scan = 0) {
    mountVk_ = vk > 0 ? vk : 0;
    mountScan_ = mountVk_ ? (scan ? scan : scanCodeForVk(mountVk_)) : 0;
  }
  void reset() {
    w_ = a_ = d_ = s_ = space_ = descend_ = interactHeld_ = jumpHeld_ =
        mountHeld_ = false;
  }

  template <typename Emit> bool stop(Emit emit) {
    bool ok = true;
    // Release every owned key even if an earlier post fails.
    if (interactHeld_ &&
        !setKey(emit, interactHeld_, interactVk_, interactScan_, false))
      ok = false;
    if (w_ && !setKey(emit, w_, 'W', 0x11, false))
      ok = false;
    if (a_ && !setKey(emit, a_, 'A', 0x1E, false))
      ok = false;
    if (d_ && !setKey(emit, d_, 'D', 0x20, false))
      ok = false;
    if (s_ && !setKey(emit, s_, 'S', 0x1F, false))
      ok = false;
    if (space_ && !setKey(emit, space_, 0x20, 0x39, false))
      ok = false;
    if (descend_ && !setKey(emit, descend_, 'X', 0x2D, false))
      ok = false;
    if (jumpHeld_ && !setKey(emit, jumpHeld_, 0x20, 0x39, false))
      ok = false;
    if (mountHeld_ && mountVk_ &&
        !setKey(emit, mountHeld_, mountVk_, mountScan_, false))
      ok = false;
    return ok && !held();
  }

  template <typename Emit> bool reassert(Emit emit) {
    auto one = [&](bool held, int vk, unsigned scan) {
      if (!held)
        return true;
      if (!emit(keyUp, uint32_t(vk), keyMessageLParam(scan, false)))
        return false;
      return emit(keyDown, uint32_t(vk), keyMessageLParam(scan, true));
    };
    return one(w_, 'W', 0x11) && one(a_, 'A', 0x1E) && one(d_, 'D', 0x20) &&
           one(s_, 'S', 0x1F) && one(space_, 0x20, 0x39) &&
           one(descend_, 'X', 0x2D);
  }

  template <typename Emit> bool repeatHeld(Emit emit) {
    auto one = [&](bool held, int vk, unsigned scan) {
      if (!held)
        return true;
      return emit(keyDown, uint32_t(vk), keyMessageLParam(scan, true, true));
    };
    return one(w_, 'W', 0x11) && one(a_, 'A', 0x1E) && one(d_, 'D', 0x20) &&
           one(s_, 'S', 0x1F) && one(space_, 0x20, 0x39) &&
           one(descend_, 'X', 0x2D);
  }

  template <typename Emit> bool apply(Emit emit, bool w, bool a, bool d) {
    // Never hold A and D together; a conflicting request releases both turns.
    if (a && d)
      a = d = false;
    if (!setKey(emit, w_, 'W', 0x11, w)) {
      stop(emit);
      return false;
    }
    if (!a && a_ && !setKey(emit, a_, 'A', 0x1E, false)) {
      stop(emit);
      return false;
    }
    if (!d && d_ && !setKey(emit, d_, 'D', 0x20, false)) {
      stop(emit);
      return false;
    }
    if (a && !setKey(emit, a_, 'A', 0x1E, true)) {
      stop(emit);
      return false;
    }
    if (d && !setKey(emit, d_, 'D', 0x20, true)) {
      stop(emit);
      return false;
    }
    return true;
  }

  template <typename Emit>
  bool applyFlight(Emit emit, bool w, bool a, bool d, bool space, bool descend,
                   bool back) {
    if (!apply(emit, w, a, d))
      return false;
    if (space && descend)
      space = descend = false;
    if (!setKey(emit, space_, 0x20, 0x39, space) ||
        !setKey(emit, descend_, 'X', 0x2D, descend) ||
        !setKey(emit, s_, 'S', 0x1F, back)) {
      stop(emit);
      return false;
    }
    return true;
  }

  template <typename Emit> bool interactDown(Emit emit) {
    return setKey(emit, interactHeld_, interactVk_, interactScan_, true);
  }
  template <typename Emit> bool interactUp(Emit emit) {
    return setKey(emit, interactHeld_, interactVk_, interactScan_, false);
  }
  template <typename Emit> bool jumpDown(Emit emit) {
    return setKey(emit, jumpHeld_, 0x20, 0x39, true);
  }
  template <typename Emit> bool jumpUp(Emit emit) {
    return setKey(emit, jumpHeld_, 0x20, 0x39, false);
  }
  template <typename Emit> bool mountDown(Emit emit) {
    if (mountVk_ <= 0)
      return true;
    return setKey(emit, mountHeld_, mountVk_, mountScan_, true);
  }
  template <typename Emit> bool mountUp(Emit emit) {
    if (mountVk_ <= 0) {
      mountHeld_ = false;
      return true;
    }
    return setKey(emit, mountHeld_, mountVk_, mountScan_, false);
  }
};
