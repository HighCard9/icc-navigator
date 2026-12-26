// Visuals-only adapter for the 3.3.5.12340 client. Reads unit position/facing
// and draws rear-arc overlays. No movement, input, harvest, or combat calls.
#include "mob_back_draw_d3d.h"
#include "mob_back_protocol.h"
#include <cstring>

namespace {
MobBackShared *ipc = nullptr;
HANDLE mapping = nullptr, ownerProcess = nullptr;
HWND targetWindow = nullptr;
UINT_PTR timer = 0;
HHOOK selfHook = nullptr;

bool signature(uintptr_t at, const unsigned char *bytes, size_t n) {
  unsigned char got[32];
  SIZE_T read = 0;
  return n <= sizeof(got) &&
         ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(at),
                           got, n, &read) &&
         read == n && !std::memcmp(got, bytes, n);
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

void finish() {
  if (timer) {
    KillTimer(nullptr, timer);
    timer = 0;
  }
  mobbackdraw::uninstall(ipc);
  if (ipc) {
    mobBackWrite(ipc->hookReady, 0);
    mobBackWrite(ipc->overlayWanted, 0);
    mobBackWrite(ipc->status, 0);
    UnmapViewOfFile(ipc);
    ipc = nullptr;
  }
  if (mapping) {
    CloseHandle(mapping);
    mapping = nullptr;
  }
  if (ownerProcess) {
    CloseHandle(ownerProcess);
    ownerProcess = nullptr;
  }
  targetWindow = nullptr;
}

void CALLBACK timerProc(HWND, UINT, UINT_PTR, DWORD) {
  if (!ipc)
    return;
  if (ownerProcess && WaitForSingleObject(ownerProcess, 0) != WAIT_TIMEOUT) {
    mobBackWrite(ipc->run, 0);
    finish();
    return;
  }
  if (!mobBackRead(ipc->run)) {
    finish();
    return;
  }
  if (!mobbackdraw::hooked)
    mobbackdraw::requestDiscover(ipc, targetWindow);
  InterlockedIncrement(reinterpret_cast<volatile LONG *>(&ipc->heartbeat));
  mobBackWrite(ipc->status, mobbackdraw::hooked ? 2 : 1);
}

void initialize(DWORD owner, DWORD nonce, HWND window) {
  wchar_t name[100];
  mobBackMapName(name, 100, owner, GetCurrentProcessId());
  HANDLE map = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name);
  if (!map)
    return;
  auto *s = static_cast<MobBackShared *>(
      MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(MobBackShared)));
  if (!s || !mobBackSharedValid(*s, owner, GetCurrentProcessId(), nonce) ||
      s->window != reinterpret_cast<uintptr_t>(window)) {
    if (s)
      UnmapViewOfFile(s);
    CloseHandle(map);
    return;
  }
  if (ipc) {
    const bool same = mapping && ipc->owner == owner && ipc->nonce == nonce;
    if (same && mobBackRead(ipc->run) && mobBackRead(ipc->hookReady)) {
      UnmapViewOfFile(s);
      CloseHandle(map);
      return;
    }
    finish();
  }
  mobBackWrite(s->attachSig, verified() ? 1 : 0);
  if (!mobBackRead(s->attachSig)) {
    mobBackWrite(s->fault, 4);
    mobbackdraw::setStatus(s, 2, "client signature mismatch");
    UnmapViewOfFile(s);
    CloseHandle(map);
    return;
  }
  HMODULE pinned = nullptr;
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                              GET_MODULE_HANDLE_EX_FLAG_PIN,
                          reinterpret_cast<LPCWSTR>(&initialize), &pinned)) {
    mobBackWrite(s->fault, 4);
    UnmapViewOfFile(s);
    CloseHandle(map);
    return;
  }
  ipc = s;
  mapping = map;
  targetWindow = window;
  ownerProcess = OpenProcess(SYNCHRONIZE, FALSE, owner);
  mobbackdraw::ipcSlot = ipc;
  mobbackdraw::windowSlot = window;
  mobbackdraw::requestDiscover(ipc, window);
  timer = SetTimer(nullptr, 0, 50, timerProc);
  if (!timer) {
    mobBackWrite(ipc->fault, 4);
    finish();
    return;
  }
  mobBackWrite(ipc->hookReady, 1);
  mobBackWrite(ipc->status, 1);
}
} // namespace

extern "C" __declspec(dllexport) LRESULT CALLBACK VisualHook(int code, WPARAM wp,
                                                             LPARAM lp) {
  if (code >= 0 && wp == PM_REMOVE) {
    auto *msg = reinterpret_cast<MSG *>(lp);
    static UINT initMessage = RegisterWindowMessageW(kMobBackMessage);
    if (msg->message == initMessage) {
      initialize(DWORD(msg->wParam), DWORD(msg->lParam), msg->hwnd);
      msg->message = WM_NULL;
    }
  }
  return CallNextHookEx(selfHook, code, wp, lp);
}

BOOL APIENTRY DllMain(HMODULE, DWORD, LPVOID) { return TRUE; }
