// Experimental adapter for the exact user-supplied 3.3.5.12340 client.
// Native queue calls execute ONLY on the hooked window/message-pump thread.
#include "bridge_protocol.h"
#include "bridge_safety.h"
#include <cstring>
#include <atomic>

namespace {
BridgeShared *ipc;
HANDLE mapping, ownerProcess;
HWND targetWindow;
UINT_PTR timer;
DWORD inputThread, stopAt;
std::atomic<bool> downW, downRight, downInteract;
int interactVk = 'G';
LONG lastInteractPulse = 0;
bool releasing;
LONG lastMouse;
POINT cursor, center;
SRWLOCK cursorLock = SRWLOCK_INIT;
struct Replacement {
  uintptr_t slot;
  void *replacement;
  void *previous = nullptr;
  bool set = false;
};

BOOL WINAPI virtualGetCursor(LPPOINT p) {
  if (!p)
    return FALSE;
  AcquireSRWLockShared(&cursorLock);
  *p = cursor;
  ReleaseSRWLockShared(&cursorLock);
  return TRUE;
}
BOOL WINAPI virtualSetCursor(int x, int y) {
  AcquireSRWLockExclusive(&cursorLock);
  cursor = {x, y};
  ReleaseSRWLockExclusive(&cursorLock);
  return TRUE;
}
BOOL WINAPI virtualClip(const RECT *) { return TRUE; }
HWND WINAPI virtualCapture(HWND) { return targetWindow; }
BOOL WINAPI virtualRelease() { return TRUE; }
HCURSOR WINAPI virtualSetShape(HCURSOR) { return nullptr; }
SHORT WINAPI virtualKey(int vk) {
  return (vk == 'W' && downW) || (vk == VK_RBUTTON && downRight) ||
                 (vk == interactVk && downInteract)
             ? SHORT(0x8000)
             : 0;
}
Replacement slots[] = {
    {0x9df5d8, reinterpret_cast<void *>(virtualGetCursor)},
    {0x9df610, reinterpret_cast<void *>(virtualClip)},
    {0x9df53c, reinterpret_cast<void *>(virtualCapture)},
    {0x9df624, reinterpret_cast<void *>(virtualRelease)},
    {0x9df5d4, reinterpret_cast<void *>(virtualSetShape)},
    {0x9df548, reinterpret_cast<void *>(virtualKey)},
    {0x9df568, reinterpret_cast<void *>(virtualKey)},
    // These two pointers are resolved dynamically, outside the import table.
    {0xd41590, reinterpret_cast<void *>(virtualGetCursor)},
    {0xd41594, reinterpret_cast<void *>(virtualSetCursor)}};
bool exchange(Replacement &s, bool install) {
  auto slot = reinterpret_cast<PVOID volatile *>(s.slot);
  DWORD old;
  if (!VirtualProtect(reinterpret_cast<void *>(s.slot), sizeof(void *),
                      PAGE_READWRITE, &old))
    return false;
  if (install) {
    s.previous = InterlockedExchangePointer(slot, s.replacement);
    s.set = true;
  } else if (s.set) {
    // Do not overwrite a subsequent adapter installed by another component.
    if (InterlockedCompareExchangePointer(slot, s.previous, s.replacement) !=
        s.replacement) {
      DWORD ignored;
      VirtualProtect(reinterpret_cast<void *>(s.slot), sizeof(void *), old,
                     &ignored);
      return false;
    }
    s.set = false;
  }
  DWORD ignored;
  return VirtualProtect(reinterpret_cast<void *>(s.slot), sizeof(void *), old,
                        &ignored) != FALSE;
}
bool restore() {
  bool ok = true;
  for (auto &s : slots)
    if (s.set && !exchange(s, false))
      ok = false;
  return ok;
}
bool signature(uintptr_t at, const unsigned char *bytes, size_t n) {
  unsigned char got[32];
  SIZE_T read;
  return n <= sizeof(got) &&
         ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(at),
                           got, n, &read) &&
         read == n && !memcmp(got, bytes, n);
}
bool verified() {
  if (reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) != 0x400000)
    return false;
  const unsigned char q[] = {0x55, 0x8b, 0xec, 0xa1, 0x04, 0x14, 0xd4, 0,
                             0x83, 0xf8, 0x0f, 0x56, 0x75, 0x04, 0x33, 0xf6};
  const unsigned char m[] = {0xa1, 0x6c, 0x15, 0xd4, 0,    0x83, 0xe8, 0,
                             0x74, 0x48, 0x8d, 0x55, 0xf0, 0x52, 0xe8, 0xe4};
  return signature(0x868d40, q, sizeof(q)) && signature(0x86a619, m, sizeof(m));
}
uint32_t value(uintptr_t address) {
  uint32_t v = 0;
  SIZE_T got;
  if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(address),
                         &v, 4, &got) ||
      got != 4)
    return 0xffffffff;
  return v;
}
void telemetry() {
  const uint32_t control = value(0xc24954);
  InterlockedExchange(
      &ipc->controlBits,
      control >= 0x10000 && control < 0xfffffff0 ? value(control + 4) : -1);
  InterlockedExchange(&ipc->mouseMode, value(0xd4156c));
}
bool enqueue(int type, int parameter, int x, int y) {
  if (GetCurrentThreadId() != inputThread)
    return false;
  const uint32_t r = value(0xd41400), w = value(0xd41404);
  if (!bridgeQueueHasRoom(r, w))
    return false;
  using Queue = void(__cdecl *)(int, int, int, int, int);
  reinterpret_cast<Queue>(0x868d40)(type, parameter, x, y, 0);
  InterlockedIncrement(&ipc->queued);
  return true;
}
void requestStop(int fault) {
  if (fault)
    InterlockedCompareExchange(&ipc->fault, fault, 0);
  if (!releasing) {
    releasing = true;
    stopAt = GetTickCount();
  }
  InterlockedExchange(&ipc->status, 3);
}
void finish() {
  if (!restore()) {
    InterlockedCompareExchange(&ipc->fault, 4, 0);
    InterlockedExchange(&ipc->winError, ERROR_INVALID_FUNCTION);
    return; // Keep the callback/module alive and report the incomplete restore.
  }
  KillTimer(nullptr, timer);
  timer = 0;
  CloseHandle(ownerProcess);
  ownerProcess = nullptr;
  InterlockedExchange(&ipc->releases, 0);
  InterlockedExchange(&ipc->status, 4);
  UnmapViewOfFile(ipc);
  ipc = nullptr;
  CloseHandle(mapping);
  mapping = nullptr;
}
void pulse() {
  if (!ipc)
    return;
  const DWORD now = GetTickCount();
  DWORD fg = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &fg);
  if (!bridgeRead(ipc->run))
    requestStop(0);
  else if (WaitForSingleObject(ownerProcess, 0) != WAIT_TIMEOUT ||
           bridgeExpired(now, DWORD(bridgeRead(ipc->heartbeat))))
    requestStop(2);
  else if (GetAsyncKeyState(VK_F8) & 0x8000)
    requestStop(3);
  else if (!IsWindow(targetWindow) || IsIconic(targetWindow))
    requestStop(1);
  else if (fg == GetCurrentProcessId())
    requestStop(5);
  telemetry();
  if (releasing) {
    if (downW && enqueue(8, 'W', 1, 0))
      downW = false;
    if (downInteract && enqueue(8, interactVk, 1, 0))
      downInteract = false;
    if (downRight && enqueue(13, 4, center.x, center.y))
      downRight = false;
    InterlockedExchange(
        &ipc->releases,
        !bridgeReleased(downW || downInteract, downRight,
                        bridgeRead(ipc->controlBits),
                        bridgeRead(ipc->mouseMode), value(0xb41834),
                        value(0xd41400), value(0xd41404)));
    // Wait for game-side consumption, not merely for queue insertion.
    if (!bridgeRead(ipc->releases) && DWORD(now - stopAt) >= 50)
      finish();
    // A delayed game pump must still be allowed to consume releases. Do not
    // force flags or unload callbacks on timeout; keep retrying and report it.
    else if (DWORD(now - stopAt) > 2000)
      InterlockedCompareExchange(&ipc->fault, 4, 0);
    return;
  }
  if (!downRight) {
    if (!enqueue(9, 4, center.x, center.y)) {
      requestStop(4);
      return;
    }
    downRight = true;
    return; // Let the normal game loop dispatch right-down first.
  }
  const LONG total = bridgeRead(ipc->mouseTotal);
  int dx = 0;
  if (!bridgeMouseDelta(total, lastMouse, dx)) {
    requestStop(4);
    return;
  }
  if (dx) {
    if (!enqueue(12, 0, dx, 0)) {
      requestStop(4);
      return;
    }
    lastMouse = total;
    InterlockedExchange(&ipc->appliedMouse, total);
  }
  const bool forward = bridgeRead(ipc->forward) != 0;
  if (forward != downW) {
    if (!enqueue(forward ? 7 : 8, 'W', 1, 0)) {
      requestStop(4);
      return;
    }
    downW = forward;
  }
  const LONG pulse = bridgeRead(ipc->interactPulse);
  const int vk = int(bridgeRead(ipc->interactVk));
  if (vk > 0 && vk < 256)
    interactVk = vk;
  if (downInteract) {
    if (!enqueue(8, interactVk, 1, 0)) {
      requestStop(4);
      return;
    }
    downInteract = false;
    InterlockedExchange(&ipc->interactApplied, pulse);
  } else if (pulse != lastInteractPulse) {
    if (!enqueue(7, interactVk, 1, 0)) {
      requestStop(4);
      return;
    }
    downInteract = true;
    lastInteractPulse = pulse;
  }
  InterlockedExchange(&ipc->status, 2);
}
void CALLBACK timerProc(HWND, UINT, UINT_PTR, DWORD) { pulse(); }
void initialize(DWORD owner, DWORD nonce, HWND window) {
  if (ipc || !verified())
    return;
  wchar_t name[100];
  bridgeName(name, 100, owner, GetCurrentProcessId());
  HANDLE map = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name);
  if (!map)
    return;
  auto s = static_cast<BridgeShared *>(
      MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(BridgeShared)));
  if (!s || !bridgeValid(*s, owner, GetCurrentProcessId(), nonce) ||
      s->window != reinterpret_cast<uintptr_t>(window)) {
    if (s)
      UnmapViewOfFile(s);
    CloseHandle(map);
    return;
  }
  ipc = s;
  mapping = map;
  targetWindow = window;
  inputThread = GetCurrentThreadId();
  ownerProcess = OpenProcess(SYNCHRONIZE, FALSE, owner);
  RECT rect{};
  DWORD fg = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &fg);
  telemetry();
  if (!ownerProcess || fg == GetCurrentProcessId() || IsIconic(window) ||
      !GetClientRect(window, &rect) || bridgeRead(ipc->mouseMode) != 0 ||
      (bridgeRead(ipc->controlBits) & 0x13) || value(0xb41834) != 0) {
    InterlockedExchange(&ipc->fault, 4);
    finish();
    return;
  }
  // Pin the module: callbacks must never point into an unloaded DLL, including
  // during a stalled window or a crashed controller. Dormant after cleanup.
  HMODULE pinned;
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                              GET_MODULE_HANDLE_EX_FLAG_PIN,
                          reinterpret_cast<LPCWSTR>(&initialize), &pinned)) {
    InterlockedExchange(&ipc->fault, 4);
    finish();
    return;
  }
  center = {rect.right / 2, rect.bottom / 2};
  cursor = center;
  ClientToScreen(window, &cursor);
  downW = downRight = downInteract = releasing = false;
  lastMouse = lastInteractPulse = 0;
  interactVk = 'G';
  for (auto &slot : slots)
    if (!exchange(slot, true)) {
      InterlockedExchange(&ipc->fault, 4);
      finish();
      return;
    }
  timer = SetTimer(nullptr, 0, 20, timerProc);
  if (!timer) {
    InterlockedExchange(&ipc->fault, 4);
    finish();
    return;
  }
  InterlockedExchange(&ipc->hookReady, 1);
  InterlockedExchange(&ipc->status, 1);
}
} // namespace
extern "C" __declspec(dllexport) LRESULT CALLBACK InputHook(int code, WPARAM wp,
                                                            LPARAM lp) {
  if (code >= 0 && wp == PM_REMOVE) {
    auto msg = reinterpret_cast<MSG *>(lp);
    static UINT initMessage = RegisterWindowMessageW(BridgeMessage);
    if (msg->message == initMessage) {
      initialize(DWORD(msg->wParam), DWORD(msg->lParam), msg->hwnd);
      msg->message = WM_NULL;
    } else if (ipc && msg->hwnd == targetWindow &&
               ((msg->message >= WM_KEYFIRST && msg->message <= WM_KEYLAST) ||
                (msg->message >= WM_MOUSEFIRST &&
                 msg->message <= WM_MOUSELAST))) {
      msg->message = WM_NULL;
    }
  }
  return CallNextHookEx(nullptr, code, wp, lp);
}
