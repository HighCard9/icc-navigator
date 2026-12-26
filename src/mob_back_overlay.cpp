#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "mob_back_arc.h"
#include "mob_back_protocol.h"
#include <commctrl.h>
#include <cstring>
#include <string>
#include <tlhelp32.h>
#include <vector>

namespace {
constexpr int kAttach = 1001, kStop = 1002, kOverlay = 1003, kNearby = 1004,
              kTarget = 1005, kRange = 1006, kArc = 1007, kClients = 1008,
              kRefresh = 1009;
constexpr UINT kUiTimer = 1;

HWND window = nullptr, clientBox = nullptr, statusLine = nullptr,
     overlayBox = nullptr, nearbyRadio = nullptr, targetRadio = nullptr,
     rangeBar = nullptr, arcBar = nullptr, rangeLabel = nullptr,
     arcLabel = nullptr;
std::vector<DWORD> pids;
HANDLE mapping = nullptr, wowProcess = nullptr;
MobBackShared *ipc = nullptr;
HMODULE localDll = nullptr;
HHOOK hook = nullptr;
DWORD attachedPid = 0, nonce = 0;
HWND wowWindow = nullptr;
bool attached = false;

std::wstring exeDir() {
  wchar_t path[32768];
  DWORD n = GetModuleFileNameW(nullptr, path, 32768);
  if (!n || n >= 32768)
    return L".";
  wchar_t *slash = wcsrchr(path, L'\\');
  if (slash)
    *slash = 0;
  return path;
}

void setStatus(const std::wstring &text) {
  if (statusLine)
    SetWindowTextW(statusLine, text.c_str());
}

void refreshClients() {
  pids.clear();
  SendMessageW(clientBox, CB_RESETCONTENT, 0, 0);
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE)
    return;
  PROCESSENTRY32W p{};
  p.dwSize = sizeof(p);
  if (Process32FirstW(snap, &p)) {
    do {
      if (_wcsicmp(p.szExeFile, L"Wow.exe") == 0) {
        pids.push_back(p.th32ProcessID);
        std::wstring label = L"Wow.exe  PID " + std::to_wstring(p.th32ProcessID);
        SendMessageW(clientBox, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(label.c_str()));
      }
    } while (Process32NextW(snap, &p));
  }
  CloseHandle(snap);
  if (!pids.empty())
    SendMessageW(clientBox, CB_SETCURSEL, 0, 0);
}

struct WindowHit {
  HWND hwnd = nullptr;
  int gx = 0, fallback = 0;
};

BOOL CALLBACK enumWindows(HWND hwnd, LPARAM lp) {
  auto *hit = reinterpret_cast<WindowHit *>(lp);
  DWORD pid = 0;
  GetWindowThreadProcessId(hwnd, &pid);
  if (pid != attachedPid || !IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER) ||
      IsIconic(hwnd))
    return TRUE;
  RECT r{};
  if (!GetClientRect(hwnd, &r) || r.right < 100 || r.bottom < 100)
    return TRUE;
  wchar_t cls[128]{};
  GetClassNameW(hwnd, cls, 128);
  const bool gx = wcsstr(cls, L"GxWindowClass") != nullptr;
  if (gx) {
    hit->hwnd = hwnd;
    ++hit->gx;
  } else if (!hit->gx) {
    hit->hwnd = hwnd;
    ++hit->fallback;
  }
  return TRUE;
}

HWND findWowWindow(DWORD pid) {
  attachedPid = pid;
  WindowHit hit;
  EnumWindows(enumWindows, reinterpret_cast<LPARAM>(&hit));
  if (hit.gx == 1)
    return hit.hwnd;
  if (hit.gx == 0 && hit.fallback == 1)
    return hit.hwnd;
  return nullptr;
}

bool clientLooksLike12340(HANDLE process, std::wstring &error) {
  wchar_t path[32768];
  DWORD n = 32768;
  if (!QueryFullProcessImageNameW(process, 0, path, &n)) {
    error = L"Could not read the Wow.exe path.";
    return false;
  }
  DWORD unused = 0;
  DWORD size = GetFileVersionInfoSizeW(path, &unused);
  if (!size) {
    error = L"Wow.exe has no version resource.";
    return false;
  }
  std::vector<unsigned char> bytes(size);
  VS_FIXEDFILEINFO *info = nullptr;
  UINT infoSize = 0;
  if (!GetFileVersionInfoW(path, 0, size, bytes.data()) ||
      !VerQueryValueW(bytes.data(), L"\\", reinterpret_cast<void **>(&info),
                      &infoSize) ||
      infoSize < sizeof(*info)) {
    error = L"Could not read the client version.";
    return false;
  }
  auto match = [](DWORD hi, DWORD lo) {
    return HIWORD(hi) == 3 && LOWORD(hi) == 3 && HIWORD(lo) == 5 &&
           LOWORD(lo) == 12340;
  };
  if (!match(info->dwFileVersionMS, info->dwFileVersionLS) &&
      !match(info->dwProductVersionMS, info->dwProductVersionLS)) {
    error = L"This overlay requires WoW 3.3.5.12340.";
    return false;
  }
  return true;
}

void publishControls() {
  if (!ipc)
    return;
  mobBackWrite(ipc->overlayWanted,
               SendMessageW(overlayBox, BM_GETCHECK, 0, 0) == BST_CHECKED ? 1
                                                                        : 0);
  mobBackWrite(ipc->targetOnly,
               SendMessageW(targetRadio, BM_GETCHECK, 0, 0) == BST_CHECKED ? 1
                                                                         : 0);
  mobBackWrite(ipc->rangeYards, int32_t(SendMessageW(rangeBar, TBM_GETPOS, 0, 0)));
  mobBackWrite(ipc->arcDegrees, int32_t(SendMessageW(arcBar, TBM_GETPOS, 0, 0)));
}

void updateSliderLabels() {
  wchar_t text[64];
  swprintf(text, 64, L"Range: %d yd",
           int(SendMessageW(rangeBar, TBM_GETPOS, 0, 0)));
  SetWindowTextW(rangeLabel, text);
  swprintf(text, 64, L"Rear arc: %d deg",
           int(SendMessageW(arcBar, TBM_GETPOS, 0, 0)));
  SetWindowTextW(arcLabel, text);
}

void detach() {
  if (ipc) {
    mobBackWrite(ipc->overlayWanted, 0);
    mobBackWrite(ipc->run, 0);
  }
  if (wowWindow)
    PostMessageW(wowWindow, WM_NULL, 0, 0);
  Sleep(160);
  if (hook) {
    UnhookWindowsHookEx(hook);
    hook = nullptr;
  }
  if (localDll) {
    FreeLibrary(localDll);
    localDll = nullptr;
  }
  if (ipc) {
    UnmapViewOfFile(ipc);
    ipc = nullptr;
  }
  if (mapping) {
    CloseHandle(mapping);
    mapping = nullptr;
  }
  if (wowProcess) {
    CloseHandle(wowProcess);
    wowProcess = nullptr;
  }
  attached = false;
  attachedPid = 0;
  wowWindow = nullptr;
  nonce = 0;
  EnableWindow(GetDlgItem(window, kAttach), TRUE);
  EnableWindow(GetDlgItem(window, kStop), FALSE);
  setStatus(L"Detached. Overlay hooks are released.");
}

bool attachSelected() {
  if (attached)
    detach();
  const int sel = int(SendMessageW(clientBox, CB_GETCURSEL, 0, 0));
  if (sel < 0 || sel >= int(pids.size())) {
    setStatus(L"Start WoW 3.3.5a, then refresh the client list.");
    return false;
  }
  const DWORD pid = pids[size_t(sel)];
  wowProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE,
                           pid);
  if (!wowProcess) {
    setStatus(L"Could not open Wow.exe. Run this overlay at the same privilege.");
    return false;
  }
  std::wstring error;
  if (!clientLooksLike12340(wowProcess, error)) {
    setStatus(error);
    CloseHandle(wowProcess);
    wowProcess = nullptr;
    return false;
  }
  wowWindow = findWowWindow(pid);
  if (!wowWindow) {
    setStatus(L"Could not find a unique visible WoW window.");
    CloseHandle(wowProcess);
    wowProcess = nullptr;
    return false;
  }
  nonce = GetTickCount() ^ pid ^ GetCurrentProcessId();
  wchar_t name[100];
  mobBackMapName(name, 100, GetCurrentProcessId(), pid);
  mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                               sizeof(MobBackShared), name);
  if (!mapping) {
    setStatus(L"Could not create overlay shared memory.");
    CloseHandle(wowProcess);
    wowProcess = nullptr;
    return false;
  }
  ipc = static_cast<MobBackShared *>(
      MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(MobBackShared)));
  if (!ipc) {
    setStatus(L"Could not map overlay shared memory.");
    detach();
    return false;
  }
  *ipc = {};
  ipc->magic = kMobBackMagic;
  ipc->version = kMobBackVersion;
  ipc->bytes = sizeof(MobBackShared);
  ipc->owner = GetCurrentProcessId();
  ipc->target = pid;
  ipc->window = uint32_t(reinterpret_cast<uintptr_t>(wowWindow));
  ipc->nonce = nonce;
  mobBackWrite(ipc->run, 1);
  publishControls();

  std::wstring dllPath = exeDir() + L"\\MobBackVisuals32.dll";
  localDll = LoadLibraryExW(dllPath.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  if (!localDll) {
    setStatus(L"MobBackVisuals32.dll was not found next to this executable.");
    detach();
    return false;
  }
  auto proc = reinterpret_cast<HOOKPROC>(GetProcAddress(localDll, "VisualHook"));
  if (!proc)
    proc = reinterpret_cast<HOOKPROC>(GetProcAddress(localDll, "VisualHook@12"));
  if (!proc) {
    setStatus(L"VisualHook export is missing from the visuals DLL.");
    detach();
    return false;
  }
  DWORD thread = 0, windowPid = 0;
  thread = GetWindowThreadProcessId(wowWindow, &windowPid);
  if (!thread || windowPid != pid) {
    setStatus(L"WoW window thread lookup failed.");
    detach();
    return false;
  }
  hook = SetWindowsHookExW(WH_GETMESSAGE, proc, localDll, thread);
  if (!hook) {
    setStatus(L"Could not attach the visuals hook to the WoW window thread.");
    detach();
    return false;
  }
  UINT message = RegisterWindowMessageW(kMobBackMessage);
  if (!message || !PostMessageW(wowWindow, message, GetCurrentProcessId(), nonce)) {
    setStatus(L"Could not start the visuals DLL inside WoW.");
    detach();
    return false;
  }
  attached = true;
  attachedPid = pid;
  EnableWindow(GetDlgItem(window, kAttach), FALSE);
  EnableWindow(GetDlgItem(window, kStop), TRUE);
  setStatus(L"Attached. Waiting for the EndScene overlay...");
  return true;
}

void pollStatus() {
  if (!attached || !ipc)
    return;
  if (wowProcess && WaitForSingleObject(wowProcess, 0) != WAIT_TIMEOUT) {
    detach();
    setStatus(L"WoW closed. Overlay detached.");
    return;
  }
  publishControls();
  wchar_t line[256];
  const int ready = mobBackRead(ipc->hookReady);
  const int hookStatus = mobBackRead(ipc->hookStatus);
  const int mobs = mobBackRead(ipc->mobsDrawn);
  const int overlay = mobBackRead(ipc->overlayWanted);
  char narrow[96]{};
  std::memcpy(narrow, ipc->statusText, sizeof(narrow) - 1);
  wchar_t wide[96]{};
  MultiByteToWideChar(CP_UTF8, 0, narrow, -1, wide, 96);
  swprintf(line, 256, L"%s  |  hook %s  |  overlay %s  |  mobs %d  |  %s",
           ready ? L"DLL ready" : L"DLL starting",
           hookStatus == 1 ? L"installed" : L"pending",
           overlay ? L"on" : L"off", mobs, wide[0] ? wide : L"waiting");
  setStatus(line);
  if (mobBackRead(ipc->fault))
    setStatus(L"Attach fault. Stop and retry after WoW is in the world.");
}

HWND make(const wchar_t *cls, const wchar_t *text, DWORD style, int x, int y,
          int w, int h, int id) {
  return CreateWindowW(cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h,
                       window, reinterpret_cast<HMENU>(intptr_t(id)),
                       GetModuleHandleW(nullptr), nullptr);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_CREATE: {
    window = hwnd;
    make(L"STATIC", L"WoW 12340 client", 0, 16, 14, 180, 18, 0);
    clientBox = make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 16, 34, 280,
                     180, kClients);
    make(L"BUTTON", L"Refresh", 0, 306, 32, 90, 26, kRefresh);
    make(L"BUTTON", L"Attach", 0, 16, 70, 90, 28, kAttach);
    make(L"BUTTON", L"Stop", WS_DISABLED, 114, 70, 90, 28, kStop);
    overlayBox = make(L"BUTTON", L"Overlay on", BS_AUTOCHECKBOX, 220, 74, 120, 22,
                      kOverlay);
    SendMessageW(overlayBox, BM_SETCHECK, BST_CHECKED, 0);
    nearbyRadio = make(L"BUTTON", L"All nearby mobs",
                       BS_AUTORADIOBUTTON | WS_GROUP, 16, 112, 160, 22, kNearby);
    targetRadio = make(L"BUTTON", L"Current target only", BS_AUTORADIOBUTTON, 186,
                       112, 180, 22, kTarget);
    SendMessageW(nearbyRadio, BM_SETCHECK, BST_CHECKED, 0);
    rangeLabel = make(L"STATIC", L"Range: 40 yd", 0, 16, 146, 160, 18, 0);
    rangeBar = make(TRACKBAR_CLASSW, L"", TBS_AUTOTICKS, 16, 166, 380, 28, kRange);
    SendMessageW(rangeBar, TBM_SETRANGE, TRUE, MAKELONG(8, 80));
    SendMessageW(rangeBar, TBM_SETPOS, TRUE, 40);
    arcLabel = make(L"STATIC", L"Rear arc: 160 deg", 0, 16, 200, 180, 18, 0);
    arcBar = make(TRACKBAR_CLASSW, L"", TBS_AUTOTICKS, 16, 220, 380, 28, kArc);
    SendMessageW(arcBar, TBM_SETRANGE, TRUE, MAKELONG(90, 180));
    SendMessageW(arcBar, TBM_SETPOS, TRUE, 160);
    statusLine = make(L"STATIC", L"Idle. Attach to a running 12340 client.", 0, 16,
                      258, 380, 36, 0);
    refreshClients();
    SetTimer(hwnd, kUiTimer, 200, nullptr);
    return 0;
  }
  case WM_HSCROLL:
    updateSliderLabels();
    publishControls();
    return 0;
  case WM_COMMAND:
    switch (LOWORD(wp)) {
    case kRefresh:
      refreshClients();
      return 0;
    case kAttach:
      attachSelected();
      return 0;
    case kStop:
      detach();
      return 0;
    case kOverlay:
    case kNearby:
    case kTarget:
      publishControls();
      return 0;
    }
    break;
  case WM_TIMER:
    pollStatus();
    return 0;
  case WM_CLOSE:
    detach();
    DestroyWindow(hwnd);
    return 0;
  case WM_DESTROY:
    KillTimer(hwnd, kUiTimer);
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}
} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
  INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_BAR_CLASSES};
  InitCommonControlsEx(&icc);
  WNDCLASSW wc{};
  wc.lpfnWndProc = wndProc;
  wc.hInstance = inst;
  wc.lpszClassName = L"MobBackOverlayWindow";
  wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  RegisterClassW(&wc);
  HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Mob Back Overlay",
                              WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU |
                                  WS_MINIMIZEBOX,
                              CW_USEDEFAULT, CW_USEDEFAULT, 430, 340, nullptr,
                              nullptr, inst, nullptr);
  ShowWindow(hwnd, show);
  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return 0;
}
