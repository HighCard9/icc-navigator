#pragma once

// F8 emergency stop for one or many Navigator instances. RegisterHotKey can
// fail when another process already owns VK_F8; movement must stay available
// and the 50 ms timer still polls GetAsyncKeyState as a fallback.
inline bool movementStopHotkeyReady(bool /*registered*/) { return true; }

inline bool emergencyStopRequested(bool asyncF8Down, bool hotkeyMessage) {
  return asyncF8Down || hotkeyMessage;
}
