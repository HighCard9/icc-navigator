#pragma once
#include "windows_client.h"
#include "ctm_command.h"

class BackgroundCtm {
  SRWLOCK lock_ = SRWLOCK_INIT;
  HANDLE event_ = nullptr, thread_ = nullptr, process_ = nullptr;
  bool shutdown_ = false, enabled_ = false, pending_ = false, owned_ = false;
  uint32_t base_ = 0;
  ULONGLONG heartbeat_ = 0;
  Position target_{};
  int fault_ = 0;
  bool write(uint32_t address, const void *data, size_t bytes) {
    // Explicit allowlist: only the four CTM data fields can be written.
    bool allowed =
        (address == base_ + Ctm::actionOffset && bytes == 4) ||
        (address == base_ + Ctm::distanceOffset && bytes == 4) ||
        (address == base_ + Ctm::guidOffset && bytes == 8) ||
        (address == base_ + Ctm::positionOffset && bytes == sizeof(Position));
    if (!allowed || !process_)
      return false;
    SIZE_T wrote = 0;
    return WriteProcessMemory(process_,
                              reinterpret_cast<void *>(uintptr_t(address)),
                              data, bytes, &wrote) &&
           wrote == bytes;
  }
  bool stopLocked() {
    enabled_ = pending_ = false;
    if (!owned_)
      return true;
    bool ok = Ctm::stop(
        [&](uint32_t a, const void *p, size_t n) { return write(a, p, n); },
        base_);
    if (ok)
      owned_ = false;
    else
      fault_ = 4;
    return ok;
  }
  static DWORD WINAPI entry(void *p) {
    static_cast<BackgroundCtm *>(p)->worker();
    return 0;
  }
  void worker() {
    for (;;) {
      WaitForSingleObject(event_, 20);
      AcquireSRWLockExclusive(&lock_);
      if (shutdown_) {
        stopLocked();
        ReleaseSRWLockExclusive(&lock_);
        break;
      }
      if (enabled_) {
        if (GetAsyncKeyState(VK_F8) & 0x8000)
          fault_ = 3;
        else if (GetTickCount64() - heartbeat_ > 250)
          fault_ = 2;
        if (fault_)
          stopLocked();
        else if (pending_) {
          // Mark ownership before the first write, so failed commands are
          // stopped.
          owned_ = true;
          if (!Ctm::move([&](uint32_t a, const void *p,
                             size_t n) { return write(a, p, n); },
                         base_, target_)) {
            fault_ = 4;
            stopLocked();
          }
          pending_ = false;
        }
      } else if (owned_)
        stopLocked(); // Retry a failed STOP without issuing MOVE.
      ReleaseSRWLockExclusive(&lock_);
    }
  }

public:
  ~BackgroundCtm() { shutdown(); }
  bool initialize() {
    event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!event_)
      return false;
    thread_ = CreateThread(nullptr, 0, entry, this, 0, nullptr);
    return thread_ != nullptr;
  }
  bool begin(WowClient &client, std::wstring &error) {
    if (!thread_) {
      error = L"Background movement worker is unavailable.";
      return false;
    }
    stop();
    AcquireSRWLockExclusive(&lock_);
    if (owned_) {
      ReleaseSRWLockExclusive(&lock_);
      error = L"Previous CTM stop was not acknowledged. Stop movement in WoW "
              L"before retrying.";
      return false;
    }
    if (process_) {
      CloseHandle(process_);
      process_ = nullptr;
    }
    base_ = client.base;
    process_ = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE |
                               PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION,
                           FALSE, client.pid);
    bool ok = process_ != nullptr;
    FILETIME ca{}, ea{}, ka{}, ua{}, cb{}, eb{}, kb{}, ub{};
    ok = ok && GetProcessTimes(client.process, &ca, &ea, &ka, &ua) &&
         GetProcessTimes(process_, &cb, &eb, &kb, &ub) &&
         CompareFileTime(&ca, &cb) == 0;
    // CTM fields must belong to committed writable image data, not executable
    // code.
    for (uint32_t offset : {Ctm::distanceOffset, Ctm::actionOffset,
                            Ctm::guidOffset, Ctm::positionOffset}) {
      MEMORY_BASIC_INFORMATION info{};
      if (!ok)
        break;
      SIZE_T n = VirtualQueryEx(
          process_, reinterpret_cast<void *>(uintptr_t(base_ + offset)), &info,
          sizeof(info));
      ok = n == sizeof(info) && info.State == MEM_COMMIT &&
           info.Type == MEM_IMAGE &&
           !(info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
           ((info.Protect & 0xff) == PAGE_READWRITE ||
            (info.Protect & 0xff) == PAGE_WRITECOPY) &&
           uintptr_t(info.BaseAddress) + info.RegionSize >=
               uint64_t(base_) + offset + 16;
    }
    uint32_t action = 0;
    float distance = 0;
    Position position{};
    SIZE_T read = 0;
    auto get = [&](uint32_t offset, void *out, size_t bytes) {
      return ok &&
             ReadProcessMemory(
                 process_, reinterpret_cast<void *>(uintptr_t(base_ + offset)),
                 out, bytes, &read) &&
             read == bytes;
    };
    ok = get(Ctm::actionOffset, &action, sizeof(action)) && action <= 0x13 &&
         get(Ctm::distanceOffset, &distance, sizeof(distance)) &&
         std::isfinite(distance) && distance >= 0 && distance <= 10000 &&
         get(Ctm::positionOffset, &position, sizeof(position)) &&
         Ctm::finite(position);
    if (ok) {
      fault_ = 0;
      pending_ = false;
      enabled_ = true;
      heartbeat_ = GetTickCount64();
    } else {
      if (process_)
        CloseHandle(process_);
      process_ = nullptr;
      error = L"Cannot validate or open CTM controls for this client. Check "
              L"privilege level; mouse mode remains available.";
    }
    ReleaseSRWLockExclusive(&lock_);
    return ok;
  }
  void command(Position p, bool changed) {
    AcquireSRWLockExclusive(&lock_);
    heartbeat_ = GetTickCount64();
    if (enabled_ && changed) {
      target_ = p;
      pending_ = true;
    }
    ReleaseSRWLockExclusive(&lock_);
    if (event_)
      SetEvent(event_);
  }
  int fault() {
    AcquireSRWLockShared(&lock_);
    int value = fault_;
    ReleaseSRWLockShared(&lock_);
    return value;
  }
  bool stop() {
    AcquireSRWLockExclusive(&lock_);
    bool ok = stopLocked();
    ReleaseSRWLockExclusive(&lock_);
    if (event_)
      SetEvent(event_);
    return ok;
  }
  void shutdown() {
    if (thread_) {
      stop();
      AcquireSRWLockExclusive(&lock_);
      shutdown_ = true;
      ReleaseSRWLockExclusive(&lock_);
      SetEvent(event_);
      WaitForSingleObject(thread_, INFINITE);
      CloseHandle(thread_);
      thread_ = nullptr;
    }
    if (event_) {
      CloseHandle(event_);
      event_ = nullptr;
    }
    if (process_) {
      CloseHandle(process_);
      process_ = nullptr;
    }
  }
};
