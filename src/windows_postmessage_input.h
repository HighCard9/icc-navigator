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
#include "postmessage_keys.h"
#include "windows_client.h"
#include "windows_right_click.h"
#include <string>

// Unfocused keyboard driver. Posts WM_KEYDOWN/WM_KEYUP to the selected WoW
// HWND. This mode never calls SetForegroundWindow or SendInput.
class PostMessageWasdInput {
  SRWLOCK lock_ = SRWLOCK_INIT;
  HANDLE wake_ = nullptr, thread_ = nullptr, process_ = nullptr;
  HWND window_ = nullptr;
  DWORD pid_ = 0, lastError_ = 0;
  bool shutdown_ = false, enabled_ = false;
  bool wantW_ = false, wantA_ = false, wantD_ = false;
  bool wantSpace_ = false, wantDescend_ = false, wantBack_ = false;
  int interactPhase_ = 0, jumpPhase_ = 0, mountPhase_ = 0, fault_ = 0;
  uint64_t heartbeat_ = 0, sent_ = 0;
  bool haveFocus_ = false, focused_ = false;
  PostMessageKeys keys_;

  static HWND findGameWindow(DWORD pid) {
    struct Search {
      DWORD pid;
      HWND known = nullptr, fallback = nullptr;
      int knownCount = 0, fallbackCount = 0;
    } s{pid};
    EnumWindows(
        [](HWND h, LPARAM p) -> BOOL {
          auto &s = *reinterpret_cast<Search *>(p);
          DWORD ownerPid = 0;
          GetWindowThreadProcessId(h, &ownerPid);
          if (ownerPid != s.pid)
            return TRUE;
          wchar_t name[128]{};
          GetClassNameW(h, name, 128);
          RECT r{};
          const bool rect = GetClientRect(h, &r);
          const bool owned = GetWindow(h, GW_OWNER) != nullptr;
          if (!owned && wcsncmp(name, L"GxWindowClass", 13) == 0) {
            s.known = h;
            ++s.knownCount;
          }
          if (!owned && IsWindowVisible(h) && rect && r.right >= 100 &&
              r.bottom >= 100) {
            s.fallback = h;
            ++s.fallbackCount;
          }
          return TRUE;
        },
        reinterpret_cast<LPARAM>(&s));
    if (s.knownCount == 1)
      return s.known;
    if (s.knownCount == 0 && s.fallbackCount == 1)
      return s.fallback;
    return nullptr;
  }
  bool sameTarget() const {
    DWORD id = 0, exit = 0;
    return process_ && GetExitCodeProcess(process_, &exit) &&
           exit == STILL_ACTIVE && IsWindow(window_) &&
           GetWindowThreadProcessId(window_, &id) && id == pid_;
  }
  bool emit(unsigned msg, uint32_t wp, uint32_t lp) {
    if (!sameTarget()) {
      lastError_ = ERROR_INVALID_WINDOW_HANDLE;
      return false;
    }
    if (!PostMessageW(window_, msg, wp, static_cast<LPARAM>(lp))) {
      lastError_ = GetLastError();
      return false;
    }
    ++sent_;
    return true;
  }
  bool release() {
    enabled_ = false;
    wantW_ = wantA_ = wantD_ = false;
    wantSpace_ = wantDescend_ = wantBack_ = false;
    interactPhase_ = jumpPhase_ = mountPhase_ = 0;
    if (!sameTarget()) {
      keys_.reset();
      return true;
    }
    return keys_.stop(
        [&](unsigned m, uint32_t w, uint32_t l) { return emit(m, w, l); });
  }
  static DWORD WINAPI entry(void *p) {
    static_cast<PostMessageWasdInput *>(p)->worker();
    return 0;
  }
  void worker() {
    for (;;) {
      WaitForSingleObject(wake_, 20);
      AcquireSRWLockExclusive(&lock_);
      if (shutdown_) {
        release();
        ReleaseSRWLockExclusive(&lock_);
        break;
      }
      if (enabled_) {
        // F8 is the dedicated emergency stop. Ordinary keyboard and mouse
        // use, including while another window is focused, never faults
        // Background WASD so the user can keep using the PC.
        if (GetAsyncKeyState(VK_F8) & 0x8000)
          fault_ = 3;
        else if (GetTickCount64() - heartbeat_ > 3000)
          fault_ = 2;
        else if (!sameTarget() || IsIconic(window_) ||
                 !IsWindowVisible(window_) || IsHungAppWindow(window_))
          fault_ = 1;
        if (fault_)
          release();
        else {
          auto post = [&](unsigned m, uint32_t w, uint32_t l) {
            return emit(m, w, l);
          };
          DWORD foregroundPid = 0;
          if (HWND foreground = GetForegroundWindow())
            GetWindowThreadProcessId(foreground, &foregroundPid);
          const bool focused = foregroundPid == pid_;
          if (haveFocus_ && focused != focused_) {
            if (!keys_.reassert(post)) {
              fault_ = 4;
              release();
            }
          }
          haveFocus_ = true;
          focused_ = focused;
          if (!fault_ && !keys_.applyFlight(post, wantW_, wantA_, wantD_,
                                            wantSpace_, wantDescend_,
                                            wantBack_)) {
            fault_ = 4;
            release();
          } else if (!fault_ && interactPhase_ == 1) {
            if (!keys_.interactDown(post)) {
              fault_ = 4;
              release();
            } else
              interactPhase_ = 2;
          } else if (interactPhase_ == 2) {
            keys_.interactUp(post);
            interactPhase_ = 0;
          }
          if (!fault_ && jumpPhase_ == 1) {
            if (!keys_.jumpDown(post)) {
              fault_ = 4;
              release();
            } else
              jumpPhase_ = 2;
          } else if (!fault_ && jumpPhase_ == 2) {
            keys_.jumpUp(post);
            jumpPhase_ = 0;
          }
          if (!fault_ && mountPhase_ == 1) {
            if (!keys_.mountDown(post)) {
              fault_ = 4;
              release();
            } else
              mountPhase_ = 2;
          } else if (!fault_ && mountPhase_ == 2) {
            keys_.mountUp(post);
            mountPhase_ = 0;
          }
        }
      } else if (keys_.held())
        release();
      ReleaseSRWLockExclusive(&lock_);
    }
  }

public:
  ~PostMessageWasdInput() { shutdown(); }
  bool initialize() {
    wake_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (wake_)
      thread_ = CreateThread(nullptr, 0, entry, this, 0, nullptr);
    return thread_ != nullptr;
  }
  bool begin(WowClient &client, std::wstring &error) {
    if (!thread_ || !stop()) {
      error = L"Background WASD worker unavailable or releases failed.";
      return false;
    }
    HWND window = findGameWindow(client.pid);
    RECT r{};
    if (!window || IsIconic(window) || !IsWindowVisible(window) ||
        !GetClientRect(window, &r) || r.right < 100 || r.bottom < 100) {
      error = L"Leave the selected WoW window open and unminimized. "
              L"Background WASD does not need focus.";
      return false;
    }
    HANDLE handle = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), client.process,
                         GetCurrentProcess(), &handle, 0, FALSE,
                         DUPLICATE_SAME_ACCESS)) {
      error = L"Cannot retain the selected client process handle.";
      return false;
    }
    AcquireSRWLockExclusive(&lock_);
    if (process_)
      CloseHandle(process_);
    process_ = handle;
    window_ = window;
    pid_ = client.pid;
    keys_.reset();
    fault_ = 0;
    lastError_ = 0;
    sent_ = 0;
    wantW_ = wantA_ = wantD_ = false;
    wantSpace_ = wantDescend_ = wantBack_ = false;
    interactPhase_ = jumpPhase_ = mountPhase_ = 0;
    heartbeat_ = GetTickCount64();
    haveFocus_ = false;
    focused_ = false;
    enabled_ = true;
    ReleaseSRWLockExclusive(&lock_);
    SetEvent(wake_);
    return true;
  }
  void setInteractVk(int vk) {
    AcquireSRWLockExclusive(&lock_);
    unsigned scan = 0;
    if (vk > 0)
      scan = MapVirtualKeyW(UINT(vk), MAPVK_VK_TO_VSC);
    keys_.setInteractVk(vk, scan);
    ReleaseSRWLockExclusive(&lock_);
  }
  void setMountVk(int vk) {
    AcquireSRWLockExclusive(&lock_);
    unsigned scan = 0;
    if (vk > 0)
      scan = MapVirtualKeyW(UINT(vk), MAPVK_VK_TO_VSC);
    keys_.setMountVk(vk, scan);
    ReleaseSRWLockExclusive(&lock_);
  }
  void heartbeat() {
    AcquireSRWLockExclusive(&lock_);
    if (enabled_)
      heartbeat_ = GetTickCount64();
    ReleaseSRWLockExclusive(&lock_);
  }
  void command(bool w, bool a, bool d) {
    commandFlight(w, a, d, false, false, false);
  }
  void commandFlight(bool w, bool a, bool d, bool space, bool descend,
                     bool back) {
    AcquireSRWLockExclusive(&lock_);
    if (enabled_) {
      wantW_ = w;
      wantA_ = a && !d;
      wantD_ = d && !a;
      wantSpace_ = space && !descend;
      wantDescend_ = descend && !space;
      wantBack_ = back;
      heartbeat_ = GetTickCount64();
    }
    ReleaseSRWLockExclusive(&lock_);
    if (wake_)
      SetEvent(wake_);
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
    HWND window = nullptr;
    AcquireSRWLockExclusive(&lock_);
    if (enabled_ && sameTarget()) {
      window = window_;
      heartbeat_ = GetTickCount64();
    }
    ReleaseSRWLockExclusive(&lock_);
    if (!window)
      return false;
    // While WoW is in the background, post the click to that window only.
    // Do not move the shared cursor or raise WoW over the window the user
    // is using. DLL harvest does not need this click.
    const bool clicked = GetForegroundWindow() == window
                             ? postGatherCursorRightClick(window, clientX, clientY)
                             : postBackgroundRightClick(window, clientX, clientY);
    AcquireSRWLockExclusive(&lock_);
    if (enabled_)
      heartbeat_ = GetTickCount64();
    ReleaseSRWLockExclusive(&lock_);
    return clicked;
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
    if (enabled_ && mountPhase_ == 0 && keys_.mountVk() > 0)
      mountPhase_ = 1;
    heartbeat_ = GetTickCount64();
    ReleaseSRWLockExclusive(&lock_);
    if (wake_)
      SetEvent(wake_);
  }
  int fault() {
    AcquireSRWLockShared(&lock_);
    int f = fault_;
    ReleaseSRWLockShared(&lock_);
    return f;
  }
  bool resume() {
    AcquireSRWLockExclusive(&lock_);
    const bool ok = sameTarget() && !IsIconic(window_) &&
                    IsWindowVisible(window_) && !IsHungAppWindow(window_);
    if (ok) {
      fault_ = 0;
      enabled_ = true;
      heartbeat_ = GetTickCount64();
    }
    ReleaseSRWLockExclusive(&lock_);
    if (ok && wake_)
      SetEvent(wake_);
    return ok;
  }
  bool reassertHeld() {
    AcquireSRWLockExclusive(&lock_);
    bool ok = true;
    if (enabled_ && sameTarget()) {
      ok = keys_.reassert(
          [&](unsigned m, uint32_t w, uint32_t l) { return emit(m, w, l); });
      heartbeat_ = GetTickCount64();
    }
    ReleaseSRWLockExclusive(&lock_);
    return ok;
  }
  bool repeatHeld() {
    AcquireSRWLockExclusive(&lock_);
    bool ok = true;
    if (enabled_ && sameTarget()) {
      ok = keys_.repeatHeld(
          [&](unsigned m, uint32_t w, uint32_t l) { return emit(m, w, l); });
      heartbeat_ = GetTickCount64();
    }
    ReleaseSRWLockExclusive(&lock_);
    return ok;
  }
  bool wHeld() {
    AcquireSRWLockShared(&lock_);
    bool held = keys_.wHeld();
    ReleaseSRWLockShared(&lock_);
    return held;
  }
  bool aHeld() {
    AcquireSRWLockShared(&lock_);
    bool held = keys_.aHeld();
    ReleaseSRWLockShared(&lock_);
    return held;
  }
  bool dHeld() {
    AcquireSRWLockShared(&lock_);
    bool held = keys_.dHeld();
    ReleaseSRWLockShared(&lock_);
    return held;
  }
  std::wstring diagnostics() {
    AcquireSRWLockShared(&lock_);
    auto s = L"postmessage_wasd pid=" + std::to_wstring(pid_) + L" hwnd=" +
             std::to_wstring(reinterpret_cast<uintptr_t>(window_)) +
             L" queued=" + std::to_wstring(sent_) + L" win32_error=" +
             std::to_wstring(lastError_) + L" fault=" + std::to_wstring(fault_) +
             L" w=" + std::to_wstring(keys_.wHeld()) + L" a=" +
             std::to_wstring(keys_.aHeld()) + L" d=" +
             std::to_wstring(keys_.dHeld()) + L" space=" +
             std::to_wstring(keys_.spaceHeld()) + L" descend=" +
             std::to_wstring(keys_.descendHeld()) + L" release_pending=" +
             std::to_wstring(keys_.held());
    ReleaseSRWLockShared(&lock_);
    return s;
  }
  bool stop() {
    AcquireSRWLockExclusive(&lock_);
    bool ok = release();
    ReleaseSRWLockExclusive(&lock_);
    if (wake_)
      SetEvent(wake_);
    return ok;
  }
  void shutdown() {
    if (thread_) {
      stop();
      AcquireSRWLockExclusive(&lock_);
      shutdown_ = true;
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
    if (process_) {
      CloseHandle(process_);
      process_ = nullptr;
    }
  }
};
