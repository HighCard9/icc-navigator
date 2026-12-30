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
#include <windows.h>
#include "camera_steps.h"
#include <initializer_list>
#include "windows_right_click.h"

// Only foreground W + right-mouse input. A worker releases owned inputs if the
// UI stops supplying commands, the selected window loses focus, or F8 is
// pressed.
class ForegroundInput {
  SRWLOCK lock_ = SRWLOCK_INIT;
  HANDLE wake_ = nullptr, thread_ = nullptr;
  bool shuttingDown_ = false, enabled_ = false;
  DWORD pid_ = 0;
  HWND window_ = nullptr;
  ULONGLONG heartbeat_ = 0;
  unsigned desired_ = 0, held_ = 0;
  int heldTurn_ = 0;
  CameraSteps camera_;
  int turnKey_ = 0;
  int interactVk_ = 'G', interactPhase_ = 0, jumpPhase_ = 0;
  int mountVk_ = 0, mountPhase_ = 0;
  int clickPhase_ = 0, clickX_ = 0, clickY_ = 0;
  int fault_ = 0;
  static DWORD WINAPI workerEntry(void *p) {
    static_cast<ForegroundInput *>(p)->worker();
    return 0;
  }
  static bool key(unsigned bit, bool down) {
    INPUT input{};
    if (bit != 2) {
      input.type = INPUT_KEYBOARD;
      // Physical W, Space, X and S.
      input.ki.wScan = bit == 1 ? 0x11 : bit == 4 ? 0x39 : bit == 8 ? 0x2d : 0x1f;
      input.ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP);
    } else {
      input.type = INPUT_MOUSE;
      input.mi.dwFlags = down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP;
    }
    return SendInput(1, &input, sizeof(input)) == 1;
  }
  bool apply(unsigned want) {
    bool ok = true;
    for (unsigned bit : {1u, 4u, 8u, 16u, 2u})
      if ((held_ & bit) && !(want & bit)) {
        if (key(bit, false))
          held_ &= ~bit;
        else
          ok = false;
      }
    if (!ok)
      return false;
    for (unsigned bit : {2u, 1u, 4u, 8u, 16u})
      if ((want & bit) && !(held_ & bit)) {
        if (key(bit, true))
          held_ |= bit;
        else
          return false;
      }
    return true;
  }
  void worker() {
    for (;;) {
      WaitForSingleObject(wake_, 12);
      AcquireSRWLockExclusive(&lock_);
      if (shuttingDown_) {
        apply(0);
        ReleaseSRWLockExclusive(&lock_);
        break;
      }
      if (enabled_) {
        DWORD foreground = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &foreground);
        if (GetAsyncKeyState(VK_F8) & 0x8000)
          fault_ = 3;
        else if (foreground != pid_)
          fault_ = 1;
        else if (GetTickCount64() - heartbeat_ >
                 ((desired_ == 2 && held_ == 2 && !camera_.left &&
                   !turnKey_ && !heldTurn_ && !mountPhase_ && !interactPhase_ &&
                   !clickPhase_ && !jumpPhase_) ? 1200u : 250u))
          fault_ = 2;
        else if ((GetAsyncKeyState(VK_CONTROL) | GetAsyncKeyState(VK_MENU) |
                  GetAsyncKeyState(VK_SHIFT) | GetAsyncKeyState(VK_LWIN) |
                  GetAsyncKeyState(VK_RWIN) | GetAsyncKeyState(VK_RETURN) |
                  GetAsyncKeyState(VK_ESCAPE) | GetAsyncKeyState(VK_LBUTTON)) &
                 0x8000)
          fault_ = 5;
        if (fault_)
          enabled_ = false;
      }
      if (!apply(enabled_ ? desired_ : 0)) {
        fault_ = 4;
        enabled_ = false;
        apply(0);
      }
      const int wantTurn = enabled_ ? turnKey_ : 0;
      if (heldTurn_ != wantTurn) {
        auto sendTurn = [](int vk, bool down) {
          INPUT input{};
          input.type = INPUT_KEYBOARD;
          input.ki.wVk = static_cast<WORD>(vk);
          input.ki.wScan =
              static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
          input.ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP);
          return SendInput(1, &input, sizeof(input)) == 1;
        };
        if (heldTurn_)
          sendTurn(heldTurn_ > 0 ? VK_LEFT : VK_RIGHT, false);
        if (wantTurn)
          sendTurn(wantTurn > 0 ? VK_LEFT : VK_RIGHT, true);
        heldTurn_ = wantTurn;
      }
      if (enabled_ && camera_.left && (held_ & 2)) {
        int dx = 0, dy = 0;
        INPUT input{};
        input.type = INPUT_MOUSE;
        input.mi.dwFlags = MOUSEEVENTF_MOVE;
        if (camera_.next(dx, dy)) {
          input.mi.dx = dx;
          input.mi.dy = dy;
          if (SendInput(1, &input, sizeof(input)) != 1) {
            fault_ = 4;
            enabled_ = false;
            apply(0);
          }
        }
      }
      if (!enabled_)
        camera_ = {};
      if (enabled_ && clickPhase_ == 1) {
        const bool resumeRight = (desired_ & 2) != 0;
        if (held_ & 2) {
          if (key(2, false))
            held_ &= ~2;
        }
        HWND window = window_;
        int x = clickX_, y = clickY_;
        ReleaseSRWLockExclusive(&lock_);
        sendForegroundRightClick(window, x, y);
        AcquireSRWLockExclusive(&lock_);
        if (enabled_ && resumeRight && !(held_ & 2)) {
          if (key(2, true))
            held_ |= 2;
        }
        clickPhase_ = 0;
      }
      if (enabled_ && interactPhase_ == 1) {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = static_cast<WORD>(interactVk_);
        input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(interactVk_, MAPVK_VK_TO_VSC));
        input.ki.dwFlags = KEYEVENTF_SCANCODE;
        if (SendInput(1, &input, sizeof(input)) != 1) {
          fault_ = 4;
          enabled_ = false;
          apply(0);
        } else
          interactPhase_ = 2;
      } else if (interactPhase_ == 2) {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = static_cast<WORD>(interactVk_);
        input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(interactVk_, MAPVK_VK_TO_VSC));
        input.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
        SendInput(1, &input, sizeof(input));
        interactPhase_ = 0;
      }
      if (enabled_ && jumpPhase_ == 1) {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = VK_SPACE;
        input.ki.wScan = 0x39;
        input.ki.dwFlags = KEYEVENTF_SCANCODE;
        if (SendInput(1, &input, sizeof(input)) != 1) {
          fault_ = 4;
          enabled_ = false;
          apply(0);
        } else
          jumpPhase_ = 2;
      } else if (jumpPhase_ == 2) {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = VK_SPACE;
        input.ki.wScan = 0x39;
        input.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
        SendInput(1, &input, sizeof(input));
        jumpPhase_ = 0;
      }
      if (enabled_ && mountPhase_ == 1 && mountVk_ > 0) {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = static_cast<WORD>(mountVk_);
        input.ki.wScan =
            static_cast<WORD>(MapVirtualKeyW(mountVk_, MAPVK_VK_TO_VSC));
        input.ki.dwFlags = KEYEVENTF_SCANCODE;
        if (SendInput(1, &input, sizeof(input)) != 1) {
          fault_ = 4;
          enabled_ = false;
          apply(0);
        } else
          mountPhase_ = 2;
      } else if (mountPhase_ == 2) {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = static_cast<WORD>(mountVk_);
        input.ki.wScan =
            static_cast<WORD>(MapVirtualKeyW(mountVk_, MAPVK_VK_TO_VSC));
        input.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
        SendInput(1, &input, sizeof(input));
        mountPhase_ = 0;
      }
      ReleaseSRWLockExclusive(&lock_);
    }
  }

public:
  ~ForegroundInput() { shutdown(); }
  bool initialize() {
    wake_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!wake_)
      return false;
    thread_ = CreateThread(nullptr, 0, workerEntry, this, 0, nullptr);
    return thread_ != nullptr;
  }
  static bool foregroundIs(DWORD pid) {
    DWORD foreground = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foreground);
    return foreground == pid;
  }
  bool begin(DWORD pid) {
    if (!thread_ || !foregroundIs(pid) ||
        ((GetAsyncKeyState('W') | GetAsyncKeyState('S') | GetAsyncKeyState('X') |
          GetAsyncKeyState(VK_SPACE) | GetAsyncKeyState(VK_LBUTTON) |
          GetAsyncKeyState(VK_RBUTTON)) &
         0x8000))
      return false;
    HWND window = GetForegroundWindow();
    RECT area{};
    if (!GetClientRect(window, &area) || area.right < 100 || area.bottom < 100)
      return false;
    POINT center{area.right / 2, area.bottom / 2};
    if (!ClientToScreen(window, &center) || !SetCursorPos(center.x, center.y))
      return false;
    AcquireSRWLockExclusive(&lock_);
    bool ready = held_ == 0;
    if (ready) {
      pid_ = pid;
      window_ = window;
      fault_ = 0;
      desired_ = 2; // Hold right mouse before enabling forward movement.
      camera_ = {};
      interactPhase_ = jumpPhase_ = mountPhase_ = clickPhase_ = 0;
      heartbeat_ = GetTickCount64();
      enabled_ = true;
    }
    ReleaseSRWLockExclusive(&lock_);
    return ready;
  }
  bool forwardRequested() {
    AcquireSRWLockShared(&lock_);
    bool forward = enabled_ && (desired_ & 1);
    ReleaseSRWLockShared(&lock_);
    return forward;
  }
  bool mouseReady() {
    AcquireSRWLockShared(&lock_);
    bool ready = enabled_ && !camera_.left;
    ReleaseSRWLockShared(&lock_);
    return ready;
  }
  void command(bool forward, int mousePixels, int dy = 0, bool up = false,
               bool down = false, bool back = false) {
    AcquireSRWLockExclusive(&lock_);
    desired_ = 2 | (back ? 16 : forward ? 1 : 0) | (up ? 4 : down ? 8 : 0);
    if (mousePixels || dy)
      camera_.start(mousePixels, dy);
    heartbeat_ = GetTickCount64();
    ReleaseSRWLockExclusive(&lock_);
    SetEvent(wake_);
  }
  void commandTurn(bool forward, int turn) {
    AcquireSRWLockExclusive(&lock_);
    desired_ = (forward ? 1 : 0) | 2;
    turnKey_ = turn;
    camera_ = {};
    heartbeat_ = GetTickCount64();
    ReleaseSRWLockExclusive(&lock_);
    SetEvent(wake_);
  }
  void setInteractVk(int vk) {
    AcquireSRWLockExclusive(&lock_);
    interactVk_ = vk > 0 ? vk : 'G';
    ReleaseSRWLockExclusive(&lock_);
  }
  void setMountVk(int vk) {
    AcquireSRWLockExclusive(&lock_);
    mountVk_ = vk > 0 ? vk : 0;
    ReleaseSRWLockExclusive(&lock_);
  }
  void pulseInteract() {
    AcquireSRWLockExclusive(&lock_);
    if (enabled_ && interactPhase_ == 0)
      interactPhase_ = 1;
    heartbeat_ = GetTickCount64();
    ReleaseSRWLockExclusive(&lock_);
    if (wake_)
      SetEvent(wake_);
  }
  bool pulseRightClick(int clientX, int clientY) {
    AcquireSRWLockExclusive(&lock_);
    bool queued = false;
    if (enabled_ && clickPhase_ == 0 && window_) {
      clickX_ = clientX;
      clickY_ = clientY;
      clickPhase_ = 1;
      queued = true;
    }
    heartbeat_ = GetTickCount64();
    ReleaseSRWLockExclusive(&lock_);
    if (wake_)
      SetEvent(wake_);
    return queued;
  }
  HWND window() {
    AcquireSRWLockShared(&lock_);
    HWND h = window_;
    ReleaseSRWLockShared(&lock_);
    return h;
  }
  void pulseJump() {
    AcquireSRWLockExclusive(&lock_);
    if (enabled_ && jumpPhase_ == 0)
      jumpPhase_ = 1;
    heartbeat_ = GetTickCount64();
    ReleaseSRWLockExclusive(&lock_);
    if (wake_)
      SetEvent(wake_);
  }
  void pulseMount() {
    AcquireSRWLockExclusive(&lock_);
    if (enabled_ && mountPhase_ == 0 && mountVk_ > 0)
      mountPhase_ = 1;
    heartbeat_ = GetTickCount64();
    ReleaseSRWLockExclusive(&lock_);
    if (wake_)
      SetEvent(wake_);
  }
  int fault() {
    AcquireSRWLockShared(&lock_);
    int result = fault_;
    ReleaseSRWLockShared(&lock_);
    return result;
  }
  bool resume() {
    // SendInput goes to the foreground window. Never re-arm mouse or key
    // holds while WoW is not in front.
    if (!foregroundIs(pid_))
      return false;
    AcquireSRWLockExclusive(&lock_);
    const bool ok = thread_ != nullptr;
    if (ok) {
      fault_ = 0;
      enabled_ = true;
      heartbeat_ = GetTickCount64();
    }
    ReleaseSRWLockExclusive(&lock_);
    if (ok)
      SetEvent(wake_);
    return ok;
  }
  void releaseHeld() { stop(); }
  void stop() {
    AcquireSRWLockExclusive(&lock_);
    enabled_ = false;
    desired_ = 0;
    camera_ = {};
    turnKey_ = 0;
    if (heldTurn_) {
      INPUT input{};
      input.type = INPUT_KEYBOARD;
      input.ki.wVk = static_cast<WORD>(heldTurn_ > 0 ? VK_LEFT : VK_RIGHT);
      input.ki.wScan = static_cast<WORD>(
          MapVirtualKeyW(heldTurn_ > 0 ? VK_LEFT : VK_RIGHT, MAPVK_VK_TO_VSC));
      input.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
      SendInput(1, &input, sizeof(input));
      heldTurn_ = 0;
    }
    clickPhase_ = 0;
    if (interactPhase_) {
      INPUT input{};
      input.type = INPUT_KEYBOARD;
      input.ki.wVk = static_cast<WORD>(interactVk_);
      input.ki.wScan =
          static_cast<WORD>(MapVirtualKeyW(interactVk_, MAPVK_VK_TO_VSC));
      input.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
      SendInput(1, &input, sizeof(input));
      interactPhase_ = 0;
    }
    if (jumpPhase_) {
      INPUT input{};
      input.type = INPUT_KEYBOARD;
      input.ki.wVk = VK_SPACE;
      input.ki.wScan = 0x39;
      input.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
      SendInput(1, &input, sizeof(input));
      jumpPhase_ = 0;
    }
    if (mountPhase_) {
      INPUT input{};
      input.type = INPUT_KEYBOARD;
      input.ki.wVk = static_cast<WORD>(mountVk_);
      input.ki.wScan =
          static_cast<WORD>(MapVirtualKeyW(mountVk_, MAPVK_VK_TO_VSC));
      input.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
      SendInput(1, &input, sizeof(input));
      mountPhase_ = 0;
    }
    apply(0);
    ReleaseSRWLockExclusive(&lock_);
    if (wake_)
      SetEvent(wake_);
  }
  void shutdown() {
    if (thread_) {
      stop();
      AcquireSRWLockExclusive(&lock_);
      shuttingDown_ = true;
      ReleaseSRWLockExclusive(&lock_);
      SetEvent(wake_);
      WaitForSingleObject(thread_, INFINITE);
      CloseHandle(thread_);
      thread_ = nullptr;
    }
    if (wake_) {
      CloseHandle(wake_);
      wake_ = nullptr;
    }
  }
};
