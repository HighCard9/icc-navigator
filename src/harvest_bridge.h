#pragma once
#include <cmath>
#include <cstdint>
#include <string>

// Harvest command results shared by the navigator, the DLL, and Linux tests.
enum HarvestDllResult {
  HarvestIdle = 0,
  HarvestOk = 1,
  HarvestMissing = 2,
  HarvestWrongType = 3,
  HarvestOutOfRange = 4,
  HarvestUnverified = 5,
  HarvestFailed = 6,
  HarvestPrologueMismatch = 7
};

inline const char *harvestDllResultName(int result) {
  switch (result) {
  case HarvestOk:
    return "ok";
  case HarvestMissing:
    return "guid missing";
  case HarvestWrongType:
    return "not a type 5 GameObject";
  case HarvestOutOfRange:
    return "outside interact range";
  case HarvestUnverified:
    return "interact call not verified on this client";
  case HarvestFailed:
    return "interact call failed";
  case HarvestPrologueMismatch:
    return "live prologue did not match";
  default:
    return "idle";
  }
}

struct HarvestObjectView {
  bool found = false;
  uint32_t type = 0;
  float distance = 0;
};

inline int validateHarvestTarget(const HarvestObjectView &object,
                                 float rangeYards = 5.5f) {
  if (!object.found)
    return HarvestMissing;
  if (object.type != 5)
    return HarvestWrongType;
  if (!std::isfinite(object.distance) || object.distance > rangeYards)
    return HarvestOutOfRange;
  return HarvestOk;
}

// Fallback policy: try the DLL when the toggle and bridge are ready. If the
// call is unverified, fails, times out, or the node is still present after the
// confirm window, use the camera right-click path.
struct HarvestAttempt {
  bool usedDll = false;
  bool usedRightClick = false;
  bool fallback = false;
  std::string method;
  std::string result;
};

inline HarvestAttempt chooseHarvestMethod(bool dllToggle, bool bridgeReady,
                                          int dllResult, bool confirmed,
                                          bool timedOut) {
  HarvestAttempt attempt;
  if (dllToggle && bridgeReady && dllResult == HarvestOk && confirmed) {
    attempt.usedDll = true;
    attempt.method = "dll";
    attempt.result = "confirmed";
    return attempt;
  }
  if (dllToggle && bridgeReady && dllResult == HarvestOk && !timedOut) {
    attempt.usedDll = true;
    attempt.method = "dll";
    attempt.result = "waiting for loot or despawn";
    return attempt;
  }
  attempt.usedRightClick = true;
  attempt.fallback = dllToggle;
  attempt.method = "right_click";
  if (!dllToggle)
    attempt.result = "dll harvest off";
  else if (!bridgeReady)
    attempt.result = "dll bridge unavailable";
  else if (dllResult != HarvestOk)
    attempt.result = harvestDllResultName(dllResult);
  else
    attempt.result = "dll harvest not confirmed";
  return attempt;
}
