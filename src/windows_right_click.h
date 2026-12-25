#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

// External, input-only right click. Background WASD gathering saves the
// cursor, places it on the projected node for WoW's GetCursorPos pick ray,
// posts the click, then restores the cursor. Focus is raised only when
// another window covers the target pixel.
inline bool clientArea(HWND hwnd, int &w, int &h) {
  RECT r{};
  if (!hwnd || !GetClientRect(hwnd, &r) || r.right < 10 || r.bottom < 10)
    return false;
  w = r.right;
  h = r.bottom;
  return true;
}

inline bool moveCursorIfForeground(HWND hwnd, int clientX, int clientY) {
  if (GetForegroundWindow() != hwnd)
    return true;
  POINT p{clientX, clientY};
  return ClientToScreen(hwnd, &p) && SetCursorPos(p.x, p.y);
}

inline LPARAM packClientPoint(int clientX, int clientY) {
  return MAKELPARAM(clientX, clientY);
}

inline bool hwndUncoveredAt(HWND hwnd, POINT screenPt) {
  HWND hit = WindowFromPoint(screenPt);
  if (!hit)
    return false;
  if (hit == hwnd)
    return true;
  return IsChild(hwnd, hit) != FALSE;
}

inline bool clampClientPoint(HWND hwnd, int &clientX, int &clientY) {
  int w = 0, h = 0;
  if (!clientArea(hwnd, w, h))
    return false;
  if (clientX < 0)
    clientX = 0;
  if (clientY < 0)
    clientY = 0;
  if (clientX >= w)
    clientX = w - 1;
  if (clientY >= h)
    clientY = h - 1;
  return true;
}

// Save the real cursor, place it on the projected node so WoW 3.3.5a's
// Direct3D GetCursorPos() pick ray hits the GameObject, right-click, then
// restore the cursor. Focus is stolen only when another window covers the
// target pixel.
inline bool postGatherCursorRightClick(HWND hwnd, int clientX, int clientY) {
  if (!clampClientPoint(hwnd, clientX, clientY))
    return false;
  POINT savedPos{};
  if (!GetCursorPos(&savedPos))
    return false;
  HWND prevFg = GetForegroundWindow();
  POINT pt{clientX, clientY};
  if (!ClientToScreen(hwnd, &pt))
    return false;

  const bool uncovered = hwndUncoveredAt(hwnd, pt);
  const bool raise = !uncovered && prevFg != hwnd;
  if (raise) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid)
      AllowSetForegroundWindow(pid);
    AllowSetForegroundWindow(ASFW_ANY);
    SetForegroundWindow(hwnd);
    Sleep(15);
  }

  const LPARAM lp = packClientPoint(clientX, clientY);
  bool ok = SetCursorPos(pt.x, pt.y) != FALSE;
  if (ok)
    ok = PostMessageW(hwnd, WM_MOUSEMOVE, 0, lp) != FALSE;
  if (ok)
    ok = PostMessageW(hwnd, WM_RBUTTONDOWN, MK_RBUTTON, lp) != FALSE;
  Sleep(30);
  if (!PostMessageW(hwnd, WM_RBUTTONUP, 0, lp))
    ok = false;
  SetCursorPos(savedPos.x, savedPos.y);
  if (raise && prevFg && IsWindow(prevFg))
    SetForegroundWindow(prevFg);
  return ok;
}

inline bool postBackgroundRightClick(HWND hwnd, int clientX, int clientY) {
  int w = 0, h = 0;
  if (!clientArea(hwnd, w, h))
    return false;
  if (clientX < 0)
    clientX = 0;
  if (clientY < 0)
    clientY = 0;
  if (clientX >= w)
    clientX = w - 1;
  if (clientY >= h)
    clientY = h - 1;
  const LPARAM lp = packClientPoint(clientX, clientY);
  if (!PostMessageW(hwnd, WM_MOUSEMOVE, 0, lp))
    return false;
  Sleep(15);
  if (!moveCursorIfForeground(hwnd, clientX, clientY))
    return false;
  if (!PostMessageW(hwnd, WM_RBUTTONDOWN, MK_RBUTTON, lp))
    return false;
  Sleep(35);
  return PostMessageW(hwnd, WM_RBUTTONUP, 0, lp) != FALSE;
}

inline bool sendForegroundRightClick(HWND hwnd, int clientX, int clientY) {
  int w = 0, h = 0;
  if (!clientArea(hwnd, w, h) || GetForegroundWindow() != hwnd)
    return false;
  if (clientX < 0)
    clientX = 0;
  if (clientY < 0)
    clientY = 0;
  if (clientX >= w)
    clientX = w - 1;
  if (clientY >= h)
    clientY = h - 1;
  if (!moveCursorIfForeground(hwnd, clientX, clientY))
    return false;
  INPUT down{};
  down.type = INPUT_MOUSE;
  down.mi.dwFlags = MOUSEEVENTF_RIGHTDOWN;
  if (SendInput(1, &down, sizeof(down)) != 1)
    return false;
  Sleep(35);
  INPUT up{};
  up.type = INPUT_MOUSE;
  up.mi.dwFlags = MOUSEEVENTF_RIGHTUP;
  return SendInput(1, &up, sizeof(up)) == 1;
}
