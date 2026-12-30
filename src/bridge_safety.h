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
#include <cstdint>

inline bool bridgeQueueHasRoom(uint32_t read, uint32_t write) {
  return read < 16 && write < 16 && ((write + 1) & 15) != read;
}
inline bool bridgeMouseDelta(uint32_t total, uint32_t previous, int &dx) {
  const uint32_t raw = total - previous;
  if (raw <= 120) {
    dx = int(raw);
    return true;
  }
  if (raw >= UINT32_MAX - 119) {
    dx = int(int64_t(raw) - (int64_t(1) << 32));
    return true;
  }
  return false;
}
inline bool bridgeReleased(bool w, bool right, uint32_t control, uint32_t mode,
                           uint32_t buttons, uint32_t read, uint32_t write) {
  return !w && !right && !(control & 0x11) && mode == 0 && !(buttons & 4) &&
         read < 16 && write < 16 && read == write;
}
// Harvest-only attach never owns W, mouse buttons, cursor mode, or the native
// event queue. Waiting on those game-side states can leave release_pending=1
// forever and wedge the next attach.
inline bool harvestBridgeReleased() { return true; }
inline constexpr uint32_t kBridgeMoveWatchdogMs = 800;
inline constexpr uint32_t kBridgeHarvestWatchdogMs = 1200;
inline constexpr uint32_t kBridgeKeepaliveStaleMs = 450;

inline bool bridgeExpired(uint32_t now, uint32_t heartbeat) {
  // 800 ms absorbs Windows timer jitter and a slow spatial tick while still
  // releasing held keys promptly if Navigator hangs or exits.
  return uint32_t(now - heartbeat) > kBridgeMoveWatchdogMs;
}
inline bool harvestBridgeExpired(uint32_t now, uint32_t heartbeat) {
  // Harvest-only attach shares the UI/nav thread with route planning. A
  // slightly longer watchdog avoids a false detach during a slow gather tick.
  return uint32_t(now - heartbeat) > kBridgeHarvestWatchdogMs;
}
inline bool bridgeKeepaliveShouldPulse(uint32_t now, uint32_t lastUiProgress,
                                       bool movementActive, bool uiModal) {
  if (!movementActive)
    return false;
  // A drag, resize, or menu loop pauses WM_TIMER. Keep the DLL alive then,
  // but stop pulsing if the steering thread itself has gone silent.
  if (uiModal)
    return true;
  return uint32_t(now - lastUiProgress) <= kBridgeKeepaliveStaleMs;
}

inline uint32_t bridgeMousePacket(uint32_t last, int dx, int dy) {
  return ((last + 0x10000u) & 0xffff0000u) | (uint32_t(dy) & 255u) << 8 |
         (uint32_t(dx) & 255u);
}
inline int bridgeMouseAxis(uint32_t v) {
  return int((v & 255u) ^ 128u) - 128;
}
