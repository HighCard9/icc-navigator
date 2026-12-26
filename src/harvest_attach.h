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
