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
#include <string>

// Platform-independent harvest-bridge attach/retry policy. Windows code uses
// the same decisions when loading ICCInput32.dll for DLL-only harvesting.
struct HarvestAttachWindow {
  bool gxClass = false;
  bool visible = false;
  bool owned = false;
  bool iconic = false;
  int width = 0;
  int height = 0;
};

inline bool harvestAttachUsableWindow(const HarvestAttachWindow &w) {
  return w.visible && !w.owned && !w.iconic && w.width >= 100 && w.height >= 100;
}

// Prefer a unique GxWindowClass surface. Fall back to a unique visible
// unowned main window when the renderer suffix is missing.
inline int harvestAttachChooseWindow(const HarvestAttachWindow *windows, int n,
                                     int &gxCount, int &fallbackCount) {
  gxCount = fallbackCount = 0;
  int gxIndex = -1, fallbackIndex = -1;
  for (int i = 0; i < n; ++i) {
    if (!harvestAttachUsableWindow(windows[i]))
      continue;
    if (windows[i].gxClass) {
      gxIndex = i;
      ++gxCount;
    }
    fallbackIndex = i;
    ++fallbackCount;
  }
  if (gxCount == 1)
    return gxIndex;
  if (gxCount == 0 && fallbackCount == 1)
    return fallbackIndex;
  return -1;
}

inline uint64_t harvestAttachRetryMs(int failures) {
  if (failures <= 1)
    return 250;
  if (failures == 2)
    return 500;
  if (failures == 3)
    return 1000;
  if (failures == 4)
    return 1500;
  return 2000;
}

inline bool harvestAttachWanted(bool gatherMode, bool armed, bool moving) {
  return gatherMode && (armed || moving);
}

inline bool harvestAttachDue(bool wanted, bool attached, uint64_t now,
                             uint64_t lastAttemptAt, int failures) {
  if (!wanted || attached)
    return false;
  if (!lastAttemptAt)
    return true;
  return now >= lastAttemptAt &&
         now - lastAttemptAt >= harvestAttachRetryMs(failures);
}

inline bool harvestBridgeNeedsReload(bool wanted, bool attached, int fault) {
  return wanted && (!attached || fault != 0);
}

inline const char *harvestAttachFaultName(int fault) {
  switch (fault) {
  case 1:
    return "wow window closed, minimized, or unresponsive";
  case 2:
    return "harvest bridge heartbeat timed out";
  case 3:
    return "stopped with F8";
  case 4:
    return "harvest bridge helper or hook failed";
  case 5:
    return "wow became foreground during a non-harvest attach";
  default:
    return fault ? "unknown harvest bridge fault" : "none";
  }
}

inline std::string harvestAttachStatusLine(bool attached, int failures,
                                           const std::string &reason) {
  if (attached)
    return "dll harvest attached";
  if (reason.empty())
    return "dll harvest attach pending";
  return "dll harvest attach failed (" + std::to_string(failures) +
         "): " + reason;
}
