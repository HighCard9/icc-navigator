#pragma once
#include "windows_client.h"
#include "bridge_protocol.h"
#include "windows_right_click.h"

class BackgroundInput {
  HANDLE mapping_ = nullptr, helper_ = nullptr;
  BridgeShared *shared_ = nullptr;
  HWND window_ = nullptr;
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
  bool attached() const { return shared_ && bridgeRead(shared_->hookReady); }
  void heartbeat() {
    if (shared_)
      InterlockedExchange(&shared_->heartbeat, GetTickCount());
  }
  bool begin(WowClient &client, std::wstring &error) {
    if (!stop()) {
      error = L"Previous bridge has pending releases. Close that WoW client "
              L"before retrying.";
      return false;
    }
    close();
    lastFault_ = 0;
    struct Search {
      DWORD pid;
      HWND window;
      int count;
    } search{client.pid};
    EnumWindows(
        [](HWND w, LPARAM context) -> BOOL {
          auto &s = *reinterpret_cast<Search *>(context);
          DWORD pid = 0;
          RECT r{};
          GetWindowThreadProcessId(w, &pid);
          if (pid == s.pid && IsWindowVisible(w) && !GetWindow(w, GW_OWNER) &&
              GetClientRect(w, &r) && r.right >= 100 && r.bottom >= 100) {
            s.window = w;
            ++s.count;
          }
          return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    DWORD foreground = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foreground);
    if (search.count != 1 || foreground == client.pid ||
        IsIconic(search.window) || client.base != 0x400000) {
      error = L"Leave one WoW window open and unminimized, with Navigator in "
              L"front.";
      return false;
    }
    wchar_t name[100];
    const DWORD owner = GetCurrentProcessId();
    bridgeName(name, 100, owner, client.pid);
    mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
                                  0, sizeof(BridgeShared), name);
    if (!mapping_ || GetLastError() == ERROR_ALREADY_EXISTS) {
      error = L"An input bridge is already attached or its mapping could not "
              L"be created.";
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
    window_ = search.window;
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    DWORD nonce = DWORD(counter.QuadPart) ^ owner ^ GetTickCount();
    *shared_ = {BridgeMagic,
                3,
                sizeof(BridgeShared),
                owner,
                client.pid,
                DWORD(reinterpret_cast<uintptr_t>(search.window)),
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
    while (DWORD(GetTickCount() - started) < 4000 &&
           !bridgeRead(shared_->hookReady) && !bridgeRead(shared_->fault)) {
      InterlockedExchange(&shared_->heartbeat, GetTickCount());
      if (WaitForSingleObject(helper_, 20) != WAIT_TIMEOUT)
        break;
    }
    if (!bridgeRead(shared_->hookReady) || bridgeRead(shared_->fault)) {
      error = L"Input helper did not attach. Windows error " +
              std::to_wstring(bridgeRead(shared_->winError)) +
              L" (1306 means this wow.exe differs from the inspected file). "
              L"Export diagnostics.";
      stop();
      return false;
    }
    return true;
  }
  void command(bool forward, int dx) {
    if (!shared_ || !bridgeRead(shared_->run))
      return;
    InterlockedExchange(&shared_->forward, forward);
    if (dx)
      InterlockedExchangeAdd(&shared_->mouseTotal, dx);
    InterlockedExchange(&shared_->heartbeat, GetTickCount());
  }
  void setInteractVk(int vk) {
    if (!shared_)
      return;
    InterlockedExchange(&shared_->interactVk, vk);
  }
  void setHarvestOnly(bool enabled) {
    if (shared_)
      InterlockedExchange(&shared_->harvestOnly, enabled ? 1 : 0);
  }
  bool harvestGuid(uint64_t guid, int &result) {
    result = 0;
    if (!shared_ || !bridgeRead(shared_->run) || !bridgeRead(shared_->hookReady))
      return false;
    InterlockedExchange(&shared_->harvestGuidLo, LONG(guid & 0xffffffffu));
    InterlockedExchange(&shared_->harvestGuidHi, LONG(guid >> 32));
    InterlockedExchange(&shared_->harvestResult, 0);
    InterlockedIncrement(&shared_->harvestSeq);
    InterlockedExchange(&shared_->heartbeat, GetTickCount());
    const LONG seq = bridgeRead(shared_->harvestSeq);
    const DWORD start = GetTickCount();
    while (DWORD(GetTickCount() - start) < 800) {
      if (bridgeRead(shared_->harvestApplied) == seq) {
        result = int(bridgeRead(shared_->harvestResult));
        return result == 1;
      }
      Sleep(10);
    }
    result = 6;
    return false;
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
           L" mouse_total=" +
           std::to_wstring(bridgeRead(shared_->appliedMouse)) +
           L" control_bits=" +
           std::to_wstring(bridgeRead(shared_->controlBits)) + L" mouse_mode=" +
           std::to_wstring(bridgeRead(shared_->mouseMode)) +
           L" release_pending=" +
           std::to_wstring(bridgeRead(shared_->releases));
  }
  bool stop() {
    if (!shared_)
      return true;
    InterlockedExchange(&shared_->forward, 0);
    InterlockedExchange(&shared_->run, 0);
    DWORD start = GetTickCount();
    while (bridgeRead(shared_->status) != 4 &&
           DWORD(GetTickCount() - start) < 2500) {
      if (helper_ && WaitForSingleObject(helper_, 20) != WAIT_TIMEOUT)
        break;
    }
    lastFault_ = bridgeRead(shared_->fault);
    return bridgeRead(shared_->status) == 4 && !bridgeRead(shared_->releases);
  }
  void shutdown() {
    stop();
    close();
  }
};
