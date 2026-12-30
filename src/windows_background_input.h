#pragma once
#include "windows_client.h"
#include "background_messages.h"

class BackgroundInput {
  SRWLOCK lock_ = SRWLOCK_INIT;
  HANDLE wake_ = nullptr, thread_ = nullptr, process_ = nullptr;
  HWND window_ = nullptr;
  DWORD pid_ = 0, lastError_ = 0;
  bool shutdown_ = false, enabled_ = false, forward_ = false;
  int mouse_ = 0, fault_ = 0;
  uint64_t heartbeat_ = 0, sent_ = 0;
  BackgroundMessages messages_;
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
    enabled_ = forward_ = false;
    mouse_ = 0;
    if (!sameTarget()) {
      messages_.reset(0, 0);
      return true;
    }
    return messages_.stop(
        [&](unsigned m, uint32_t w, uint32_t l) { return emit(m, w, l); });
  }
  static DWORD WINAPI entry(void *p) {
    static_cast<BackgroundInput *>(p)->worker();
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
        DWORD foreground = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &foreground);
        if (GetAsyncKeyState(VK_F8) & 0x8000)
          fault_ = 3;
        else if (GetTickCount64() - heartbeat_ > 250)
          fault_ = 2;
        else if (!sameTarget() || IsIconic(window_) ||
                 !IsWindowVisible(window_) || IsHungAppWindow(window_))
          fault_ = 1;
        else if (foreground == pid_)
          fault_ = 5;
        if (fault_)
          release();
        else {
          int dx = mouse_;
          mouse_ = 0;
          if (!messages_.apply([&](unsigned m, uint32_t w,
                                   uint32_t l) { return emit(m, w, l); },
                               forward_, dx)) {
            fault_ = 4;
            release();
          }
        }
      } else if (messages_.held())
        release();
      ReleaseSRWLockExclusive(&lock_);
    }
  }

public:
  ~BackgroundInput() { shutdown(); }
  bool initialize() {
    wake_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (wake_)
      thread_ = CreateThread(nullptr, 0, entry, this, 0, nullptr);
    return thread_ != nullptr;
  }
  bool begin(WowClient &client, std::wstring &error) {
    if (!thread_ || !stop()) {
      error = L"Background input worker unavailable or releases failed.";
      return false;
    }
    struct Search {
      DWORD pid;
      HWND window = nullptr;
      int count = 0;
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
    RECT r{};
    if (search.count != 1 || foreground == client.pid ||
        IsIconic(search.window) || !GetClientRect(search.window, &r) ||
        r.right > 30000 || r.bottom > 30000) {
      error = L"Leave one WoW window open and unminimized, with Navigator in "
              L"front. Close extra client dialogs.";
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
    window_ = search.window;
    pid_ = client.pid;
    messages_.reset(r.right / 2, r.bottom / 2);
    fault_ = 0;
    lastError_ = 0;
    sent_ = 0;
    mouse_ = 0;
    forward_ = false;
    heartbeat_ = GetTickCount64();
    enabled_ = true;
    ReleaseSRWLockExclusive(&lock_);
    SetEvent(wake_);
    return true;
  }
  void command(bool forward, int dx) {
    AcquireSRWLockExclusive(&lock_);
    if (enabled_) {
      forward_ = forward;
      mouse_ += dx;
      heartbeat_ = GetTickCount64();
    }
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
  std::wstring diagnostics() {
    AcquireSRWLockShared(&lock_);
    auto s = L"background_messages pid=" + std::to_wstring(pid_) + L" hwnd=" +
             std::to_wstring(reinterpret_cast<uintptr_t>(window_)) +
             L" queued=" + std::to_wstring(sent_) + L" win32_error=" +
             std::to_wstring(lastError_) + L" fault=" +
             std::to_wstring(fault_) + L" release_pending=" +
             std::to_wstring(messages_.held());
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
