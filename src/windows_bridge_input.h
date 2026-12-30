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
#include "windows_client.h"
#include "bridge_protocol.h"
#include "bridge_safety.h"
#include "harvest_bridge.h"
#include "recover_bridge.h"
#include "harvest_attach.h"
#include "windows_right_click.h"
#include "postmessage_keys.h"

class BackgroundInput {
  HANDLE mapping_ = nullptr, helper_ = nullptr;
  BridgeShared *shared_ = nullptr;
  HWND window_ = nullptr;
  int mountVk_ = 0;
  bool harvestOnlyPending_ = false;
  std::wstring lastDiagnostics_;
  int lastFault_ = 0;
  void close() {
    if (shared_) {
      lastDiagnostics_ = diagnostics();
      UnmapViewOfFile(shared_);
      shared_ = nullptr;
    }
    if (mapping_) {
      CloseHandle(mapping_);
      mapping_ = nullptr;
    }
    if (helper_) {
      CloseHandle(helper_);
      helper_ = nullptr;
    }
    window_ = nullptr;
  }

public:
  ~BackgroundInput() { shutdown(); }
  bool initialize() { return true; }
  bool beginHarvest(WowClient &client, std::wstring &error) {
    harvestOnlyPending_ = true;
    const bool ok = begin(client, error);
    harvestOnlyPending_ = false;
    return ok;
  }
  bool harvestOnly() const {
    return shared_ && bridgeRead(shared_->harvestOnly) != 0;
  }
  bool attached() const {
    return shared_ && bridgeRead(shared_->hookReady) &&
           bridgeRead(shared_->run) && bridgeRead(shared_->status) != 4 &&
           bridgeRead(shared_->status) != 3;
  }
  DWORD attachedPid() const { return shared_ ? shared_->target : 0; }
  bool attachedTo(DWORD pid) const { return attached() && attachedPid() == pid; }
  bool minimized(DWORD pid) const {
    DWORD owner=0;
    return window_ && GetWindowThreadProcessId(window_,&owner) && owner==pid && IsIconic(window_);
  }
  std::wstring attachReport() const {
    if (!shared_)
      return L"attach ipc=fail mapping missing";
    auto hex = [](const unsigned char *bytes) {
      std::wstring out;
      const wchar_t *digits = L"0123456789abcdef";
      for (int i = 0; i < 16; ++i) {
        if (i)
          out += L' ';
        out += digits[bytes[i] >> 4];
        out += digits[bytes[i] & 15];
      }
      return out;
    };
    return L"host=" + std::to_wstring(bridgeRead(shared_->attachHost)) +
           L" inject_err=" + std::to_wstring(bridgeRead(shared_->attachInject)) +
           L" module_base=" + std::to_wstring(bridgeRead(shared_->attachBase)) +
           L" hash=" + std::to_wstring(bridgeRead(shared_->attachHash)) +
           L" sig=" + std::to_wstring(bridgeRead(shared_->attachSig)) +
           L" queue_actual=" + hex(shared_->queueActual) +
           L" mouse_actual=" + hex(shared_->mouseActual) +
           L" prologue=" + std::to_wstring(bridgeRead(shared_->attachPrologue)) +
           L" ipc=" + std::to_wstring(bridgeRead(shared_->attachIpc)) +
           L" hook_ready=" + std::to_wstring(bridgeRead(shared_->hookReady)) +
           L" fault=" + std::to_wstring(bridgeRead(shared_->fault)) +
           L" win32=" + std::to_wstring(bridgeRead(shared_->winError));
  }
  bool pathHookActive() const {
    return shared_ && bridgeRead(shared_->pathHookStatus) == 1;
  }
  std::wstring pathDiagnostics() const {
    if (!shared_)
      return L"path_hook=detached";
    return L"path_hook=" + std::to_wstring(bridgeRead(shared_->pathHookStatus)) +
           L" device=" + std::to_wstring(bridgeRead(shared_->pathDevice)) +
           L" frames=" + std::to_wstring(bridgeRead(shared_->pathFrames)) +
           L" points=" + std::to_wstring(bridgeRead(shared_->pathRouteCount)) +
           L" attempts=" +
           std::to_wstring(bridgeRead(shared_->pathInstallAttempts)) +
           L" failures=" +
           std::to_wstring(bridgeRead(shared_->pathInstallFailures)) +
           L" discovery_ms=" +
           std::to_wstring(bridgeRead(shared_->pathDiscoveryMs)) +
           L" hook_avg_us=" +
           std::to_wstring(bridgeRead(shared_->pathHookAvgUs)) +
           L" hook_max_us=" +
           std::to_wstring(bridgeRead(shared_->pathHookMaxUs)) +
           L" endscene_per_sec=" +
           std::to_wstring(bridgeRead(shared_->pathEndScenePerSec)) +
           L" frames_per_sec=" +
           std::to_wstring(bridgeRead(shared_->pathFramesPerSec));
  }
  void publishPath(bool wanted, const PathRoutePoint *points, int count) {
    if (!shared_)
      return;
    InterlockedExchange(&shared_->pathDrawWanted, wanted ? 1 : 0);
    InterlockedExchange(&shared_->pathRouteVersion, LONG(kPathRouteVersion));
    if (!points || count < 0)
      count = 0;
    if (count > kPathRouteMaxPoints)
      count = kPathRouteMaxPoints;
    pathRouteBeginWrite(shared_->pathRouteSeq);
    for (int i = 0; i < count; ++i)
      shared_->pathPoints[i] = points[i];
    InterlockedExchange(&shared_->pathRouteCount, count);
    pathRouteEndWrite(shared_->pathRouteSeq);
  }
  void heartbeat() {
    if (shared_)
      InterlockedExchange(&shared_->heartbeat, GetTickCount());
  }
  bool begin(WowClient &client, std::wstring &error) {
    if (attachedTo(client.pid) && harvestOnlyPending_) {
      heartbeat();
      return true;
    }
    if (!stop()) {
      error = L"Previous bridge has pending releases. Retrying harvest attach.";
      return false;
    }
    close();
    lastFault_ = 0;
    struct Search {
      DWORD pid;
      HarvestAttachWindow windows[16]{};
      HWND handles[16]{};
      int count = 0;
    } search{client.pid};
    EnumWindows(
        [](HWND w, LPARAM context) -> BOOL {
          auto &s = *reinterpret_cast<Search *>(context);
          DWORD pid = 0;
          GetWindowThreadProcessId(w, &pid);
          if (pid != s.pid || s.count >= 16)
            return TRUE;
          wchar_t name[128]{};
          GetClassNameW(w, name, 128);
          RECT r{};
          HarvestAttachWindow info;
          info.gxClass = wcsncmp(name, L"GxWindowClass", 13) == 0;
          info.visible = IsWindowVisible(w) != FALSE;
          info.owned = GetWindow(w, GW_OWNER) != nullptr;
          info.iconic = IsIconic(w) != FALSE;
          if (GetClientRect(w, &r)) {
            info.width = r.right;
            info.height = r.bottom;
          }
          s.handles[s.count] = w;
          s.windows[s.count] = info;
          ++s.count;
          return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    int gxCount = 0, fallbackCount = 0;
    const int chosen = harvestAttachChooseWindow(search.windows, search.count,
                                                 gxCount, fallbackCount);
    HWND window = chosen >= 0 ? search.handles[chosen] : nullptr;
    DWORD foreground = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foreground);
    if (!window || client.base != 0x400000) {
      error = L"Harvest bridge attach failed: windows=" +
              std::to_wstring(search.count) + L" gx=" +
              std::to_wstring(gxCount) + L" fallback=" +
              std::to_wstring(fallbackCount) + L" foreground_pid=" +
              std::to_wstring(foreground) + L" wow_pid=" +
              std::to_wstring(client.pid) + L" iconic=" +
              std::to_wstring(window && IsIconic(window) ? 1 : 0) + L" base=" +
              std::to_wstring(client.base) +
              L". DLL control stays attached whether WoW is focused or not.";
      return false;
    }
    wchar_t name[100];
    const DWORD owner = GetCurrentProcessId();
    bridgeName(name, 100, owner, client.pid);
    mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
                                  0, sizeof(BridgeShared), name);
    if (mapping_ && GetLastError() == ERROR_ALREADY_EXISTS) {
      CloseHandle(mapping_);
      mapping_ = nullptr;
      const DWORD waitStart = GetTickCount();
      while (DWORD(GetTickCount() - waitStart) < 2000) {
        Sleep(50);
        mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr,
                                      PAGE_READWRITE, 0, sizeof(BridgeShared),
                                      name);
        if (mapping_ && GetLastError() != ERROR_ALREADY_EXISTS)
          break;
        if (mapping_) {
          CloseHandle(mapping_);
          mapping_ = nullptr;
        }
      }
    }
    if (!mapping_ || GetLastError() == ERROR_ALREADY_EXISTS) {
      error = L"An input bridge mapping is still busy after waiting for the "
              L"previous helper to exit.";
      close();
      return false;
    }
    shared_ = static_cast<BridgeShared *>(MapViewOfFile(
        mapping_, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(BridgeShared)));
    if (!shared_) {
      error = L"Cannot map input bridge commands.";
      close();
      return false;
    }
    window_ = window;
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    DWORD nonce = DWORD(counter.QuadPart) ^ owner ^ GetTickCount();
    *shared_ = {BridgeMagic,
                BridgeVersion,
                sizeof(BridgeShared),
                owner,
                client.pid,
                DWORD(reinterpret_cast<uintptr_t>(window)),
                nonce};
    InterlockedExchange(&shared_->interactVk, 'G');
    InterlockedExchange(&shared_->harvestOnly, harvestOnlyPending_ ? 1 : 0);
    InterlockedExchange(&shared_->heartbeat, GetTickCount());
    InterlockedExchange(&shared_->run, 1);
    wchar_t path[32768];
    DWORD len = GetModuleFileNameW(nullptr, path, 32768);
    wchar_t *slash = len && len < 32768 ? wcsrchr(path, L'\\') : nullptr;
    if (!slash) {
      error = L"Cannot locate the input helper.";
      close();
      return false;
    }
    std::wstring helper(path, slash + 1);
    helper += L"ICCInputHost32.exe";
    std::wstring command = L"\"" + helper + L"\" " + std::to_wstring(owner) +
                           L" " + std::to_wstring(client.pid) + L" " +
                           std::to_wstring(nonce);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(helper.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startup,
                        &process)) {
      error = L"Cannot start ICCInputHost32.exe. Extract the full package "
              L"together. Windows error " +
              std::to_wstring(GetLastError());
      close();
      return false;
    }
    CloseHandle(process.hThread);
    helper_ = process.hProcess;
    // Keep command heartbeat alive while the helper hashes the client and
    // attaches.
    DWORD started = GetTickCount();
    while (DWORD(GetTickCount() - started) < 6000 &&
           !bridgeRead(shared_->hookReady) && !bridgeRead(shared_->fault)) {
      InterlockedExchange(&shared_->heartbeat, GetTickCount());
      if (window_)
        PostMessageW(window_, WM_NULL, 0, 0);
      if (WaitForSingleObject(helper_, 20) != WAIT_TIMEOUT)
        break;
    }
    if (!bridgeRead(shared_->hookReady) || bridgeRead(shared_->fault)) {
      DWORD helperExit = STILL_ACTIVE;
      if (helper_)
        GetExitCodeProcess(helper_, &helperExit);
      error = L"Input helper did not attach. fault=" +
              std::to_wstring(bridgeRead(shared_->fault)) + L" win32_error=" +
              std::to_wstring(bridgeRead(shared_->winError)) +
              L" hook_ready=" +
              std::to_wstring(bridgeRead(shared_->hookReady)) +
              L" helper_exit=" + std::to_wstring(helperExit) + L" " +
              attachReport() +
              L" (1306 means this wow.exe hash is not in the allowed list).";
      stop();
      close();
      return false;
    }
    return true;
  }
  bool ensureHarvest(WowClient &client, std::wstring &error) {
    if (attachedTo(client.pid)) {
      heartbeat();
      return true;
    }
    harvestOnlyPending_ = true;
    const bool ok = begin(client, error);
    harvestOnlyPending_ = false;
    return ok;
  }
  bool mouseReady() const {
    return shared_ && bridgeRead(shared_->run) &&
           bridgeRead(shared_->mouseTotal) == bridgeRead(shared_->appliedMouse);
  }
  bool forwardRequested() const {
    return shared_ && (bridgeRead(shared_->forward) & MoveW);
  }
  void command(bool forward, int dx, int dy = 0, bool up = false,
               bool down = false, bool back = false) {
    if (!shared_ || !bridgeRead(shared_->run))
      return;
    LONG keys = back ? MoveBack : forward ? MoveW : 0;
    if (up != down)
      keys |= up ? MoveUp : MoveDown;
    InterlockedExchange(&shared_->forward, keys);
    if ((dx || dy) && mouseReady()) {
      const auto packet = bridgeMousePacket(bridgeRead(shared_->mouseTotal), dx, dy);
      InterlockedExchange(&shared_->mouseTotal, LONG(packet));
    }
    InterlockedExchange(&shared_->heartbeat, GetTickCount());
  }
  bool keyPending() const {
    return shared_ && bridgeRead(shared_->interactPulse) != bridgeRead(shared_->interactApplied);
  }
  bool pulseKey(int vk) {
    if (!shared_ || !bridgeRead(shared_->run) || vk <= 0 || vk >= 256 ||
        keyPending())
      return false;
    setInteractVk(vk);
    pulseInteract();
    return true;
  }
  void setInteractVk(int vk) {
    if (!shared_)
      return;
    InterlockedExchange(&shared_->interactVk, vk);
  }
  void setMountVk(int vk) { mountVk_ = vk > 0 ? vk : 0; }
  bool pulseMount() {
    // Mount uses the same external PostMessage key path as Background WASD.
    // No DLL hook, client call, or Lua is added for mounting.
    if (mountVk_ <= 0)
      return false;
    HWND window = window_;
    if (!window && shared_)
      window = reinterpret_cast<HWND>(static_cast<uintptr_t>(shared_->window));
    if (!window)
      return false;
    const unsigned scan = MapVirtualKeyW(UINT(mountVk_), MAPVK_VK_TO_VSC);
    const uint32_t down = keyMessageLParam(scan, true);
    const uint32_t up = keyMessageLParam(scan, false);
    if (shared_)
      InterlockedExchange(&shared_->heartbeat, GetTickCount());
    const bool pressed =
        PostMessageW(window, WM_KEYDOWN, WPARAM(mountVk_), LPARAM(down)) &&
        PostMessageW(window, WM_KEYUP, WPARAM(mountVk_), LPARAM(up));
    return pressed;
  }
  void setHarvestOnly(bool enabled) {
    if (shared_)
      InterlockedExchange(&shared_->harvestOnly, enabled ? 1 : 0);
  }
  bool attackGuid(uint64_t guid, int &result) {
    result = 0;
    if (!attached())
      return false;
    InterlockedExchange(&shared_->attackGuidLo, LONG(guid & 0xffffffffu));
    InterlockedExchange(&shared_->attackGuidHi, LONG(guid >> 32));
    InterlockedExchange(&shared_->attackResult, 0);
    InterlockedIncrement(&shared_->attackSeq);
    InterlockedExchange(&shared_->heartbeat, GetTickCount());
    const LONG seq = bridgeRead(shared_->attackSeq);
    const DWORD start = GetTickCount();
    while (DWORD(GetTickCount() - start) < 800) {
      if (bridgeRead(shared_->attackApplied) == seq) {
        result = int(bridgeRead(shared_->attackResult));
        return result == 1;
      }
      Sleep(10);
    }
    result = HarvestTimeout;
    return false;
  }
  bool harvestPending() const {
    return shared_ &&
           bridgeRead(shared_->harvestSeq) != bridgeRead(shared_->harvestApplied);
  }
  bool harvestGuid(uint64_t guid, int &result) {
    result = HarvestIdle;
    if (!attached() || !guid)
      return false;
    heartbeat();
    if (harvestPending()) {
      result = HarvestIdle;
      return false;
    }
    InterlockedExchange(&shared_->harvestGuidLo, LONG(guid & 0xffffffffu));
    InterlockedExchange(&shared_->harvestGuidHi, LONG(guid >> 32));
    InterlockedExchange(&shared_->harvestResult, 0);
    InterlockedIncrement(&shared_->harvestSeq);
    InterlockedExchange(&shared_->heartbeat, GetTickCount());
    // Do not block the steering tick. The DLL applies the call on its own
    // timer; the next gather tick reads harvestApplied.
    const LONG seq = bridgeRead(shared_->harvestSeq);
    if (bridgeRead(shared_->harvestApplied) == seq) {
      result = int(bridgeRead(shared_->harvestResult));
      return result == HarvestOk;
    }
    result = HarvestIdle;
    return false;
  }
  bool harvestPoll(int &result) {
    result = HarvestIdle;
    if (!attached())
      return false;
    if (harvestPending())
      return false;
    result = int(bridgeRead(shared_->harvestResult));
    return true;
  }
  bool recoverPending() const {
    return shared_ &&
           bridgeRead(shared_->recoverSeq) != bridgeRead(shared_->recoverApplied);
  }
  bool recoverCommand(int cmd, int &result) {
    result = RecoverIdle;
    if (!attached() || (cmd != RecoverRelease && cmd != RecoverRetrieve))
      return false;
    heartbeat();
    if (recoverPending())
      return false;
    InterlockedExchange(&shared_->recoverCmd, cmd);
    InterlockedExchange(&shared_->recoverResult, 0);
    InterlockedIncrement(&shared_->recoverSeq);
    InterlockedExchange(&shared_->heartbeat, GetTickCount());
    const LONG seq = bridgeRead(shared_->recoverSeq);
    if (bridgeRead(shared_->recoverApplied) == seq) {
      result = int(bridgeRead(shared_->recoverResult));
      return result == RecoverOk;
    }
    result = RecoverIdle;
    return false;
  }
  bool recoverPoll(int &result) {
    result = RecoverIdle;
    if (!attached())
      return false;
    if (recoverPending())
      return false;
    result = int(bridgeRead(shared_->recoverResult));
    return true;
  }
  std::wstring recoverDetail() const {
    if (!shared_)
      return L"recover detail unavailable";
    auto hex = [](const unsigned char *bytes, int n) {
      std::wstring out;
      const wchar_t *digits = L"0123456789abcdef";
      for (int i = 0; i < n; ++i) {
        if (i)
          out += L' ';
        out += digits[bytes[i] >> 4];
        out += digits[bytes[i] & 15];
      }
      return out;
    };
    return L"recover cmd=" +
           widenStep(recoverDllCmdName(int(bridgeRead(shared_->recoverCmd)))) +
           L" result=" +
           widenStep(recoverDllResultName(int(bridgeRead(shared_->recoverResult)))) +
           L" step=" +
           widenStep(recoverDllStepName(int(bridgeRead(shared_->recoverStep)))) +
           L" health=" + std::to_wstring(bridgeRead(shared_->recoverHealth)) +
           L" flags=" +
           std::to_wstring(uint32_t(bridgeRead(shared_->recoverPlayerFlags))) +
           L" thread_ok=" +
           std::to_wstring(bridgeRead(shared_->recoverThreadOk)) +
           L" execute_live=" + hex(shared_->recoverExecuteLive, 16);
  }
  static std::wstring widenStep(const char *text) {
    std::wstring out;
    for (; text && *text; ++text)
      out += wchar_t(static_cast<unsigned char>(*text));
    return out;
  }
  std::wstring harvestDetail() const {
    if (!shared_)
      return L"harvest detail unavailable";
    auto hex = [](const unsigned char *bytes, int n) {
      std::wstring out;
      const wchar_t *digits = L"0123456789abcdef";
      for (int i = 0; i < n; ++i) {
        if (i)
          out += L' ';
        out += digits[bytes[i] >> 4];
        out += digits[bytes[i] & 15];
      }
      return out;
    };
    const uint64_t guid =
        (uint64_t(uint32_t(bridgeRead(shared_->harvestGuidHi))) << 32) |
        uint32_t(bridgeRead(shared_->harvestGuidLo));
    return L"harvest guid=" + std::to_wstring(guid) + L" walk_ptr=" +
           std::to_wstring(uint32_t(bridgeRead(shared_->harvestWalkPtr))) +
           L" lookup_ptr=" +
           std::to_wstring(uint32_t(bridgeRead(shared_->harvestLookupPtr))) +
           L" type=" + std::to_wstring(bridgeRead(shared_->harvestLiveType)) +
           L" thread_ok=" +
           std::to_wstring(bridgeRead(shared_->harvestThreadOk)) + L" step=" +
           widenStep(harvestDllStepName(int(bridgeRead(shared_->harvestStep)))) +
           L" dist3d_cm=" +
           std::to_wstring(bridgeRead(shared_->harvestDistanceCm)) +
           L" right_click_live=" + hex(shared_->harvestRightClickLive, 32) +
           L" object_ptr_live=" + hex(shared_->harvestObjectPtrLive, 32);
  }
  void pulseInteract() {
    if (!shared_ || !bridgeRead(shared_->run))
      return;
    InterlockedIncrement(&shared_->interactPulse);
    InterlockedExchange(&shared_->heartbeat, GetTickCount());
  }
  bool pulseRightClick(int clientX, int clientY) {
    HWND window = window_;
    if (!window && shared_)
      window = reinterpret_cast<HWND>(static_cast<uintptr_t>(shared_->window));
    if (!window)
      return false;
    if (shared_)
      InterlockedExchange(&shared_->heartbeat, GetTickCount());
    // External PostMessage only. No DLL cursor/code hooks for harvest clicks.
    return postBackgroundRightClick(window, clientX, clientY);
  }
  HWND window() const { return window_; }
  int fault() {
    if (!shared_)
      return lastFault_;
    int f = bridgeRead(shared_->fault);
    if (!f && helper_ && WaitForSingleObject(helper_, 0) != WAIT_TIMEOUT &&
        bridgeRead(shared_->status) != 4)
      f = 4;
    return lastFault_ = f;
  }
  std::wstring diagnostics() {
    if (!shared_)
      return lastDiagnostics_;
    return L"native_bridge pid=" + std::to_wstring(shared_->target) +
           L" status=" + std::to_wstring(bridgeRead(shared_->status)) +
           L" ready=" + std::to_wstring(bridgeRead(shared_->hookReady)) +
           L" fault=" + std::to_wstring(bridgeRead(shared_->fault)) +
           L" win32_error=" + std::to_wstring(bridgeRead(shared_->winError)) +
           L" queued=" + std::to_wstring(bridgeRead(shared_->queued)) +
           L" mouse_packet=" +
           std::to_wstring(bridgeRead(shared_->appliedMouse)) +
           L" control_bits=" +
           std::to_wstring(bridgeRead(shared_->controlBits)) + L" mouse_mode=" +
           std::to_wstring(bridgeRead(shared_->mouseMode)) +
           L" release_pending=" +
           std::to_wstring(bridgeRead(shared_->releases)) + L" " +
           harvestDetail() + L" " + recoverDetail();
  }
  bool stop() {
    if (!shared_)
      return true;
    InterlockedExchange(&shared_->forward, 0);
    InterlockedExchange(&shared_->run, 0);
    const bool harvest = harvestOnly();
    DWORD start = GetTickCount();
    while (bridgeRead(shared_->status) != 4 &&
           DWORD(GetTickCount() - start) < 2500) {
      InterlockedExchange(&shared_->heartbeat, GetTickCount());
      if (helper_ && WaitForSingleObject(helper_, 20) != WAIT_TIMEOUT)
        break;
    }
    lastFault_ = bridgeRead(shared_->fault);
    if (bridgeRead(shared_->status) == 4 && !bridgeRead(shared_->releases))
      return true;
    // Harvest-only never owns native input. If the helper already exited or
    // the window thread missed the stop, do not wedge the next attach.
    if (harvest && helper_ &&
        WaitForSingleObject(helper_, 0) != WAIT_TIMEOUT)
      return true;
    return false;
  }
  void shutdown() {
    stop();
    close();
  }
};
