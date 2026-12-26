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
  HarvestPrologueMismatch = 7,
  HarvestTimeout = 8
};

enum HarvestDllStep {
  HarvestStepNone = 0,
  HarvestStepThread = 1,
  HarvestStepWalk = 2,
  HarvestStepPrologue = 3,
  HarvestStepLookup = 4,
  HarvestStepType = 5,
  HarvestStepGuid = 6,
  HarvestStepCalled = 7,
  HarvestStepTimeout = 8
};

inline const char *harvestDllResultName(int result) {
  switch (result) {
  case HarvestOk:
    return "ok";
  case HarvestMissing:
    return "guid missing";
  case HarvestWrongType:
    return "not a harvest target";
  case HarvestOutOfRange:
    return "outside interact range";
  case HarvestUnverified:
    return "interact call not verified on this client";
  case HarvestFailed:
    return "interact call failed";
  case HarvestPrologueMismatch:
    return "live prologue did not match";
  case HarvestTimeout:
    return "interact call timed out";
  default:
    return "idle";
  }
}

inline const char *harvestDllStepName(int step) {
  switch (step) {
  case HarvestStepThread:
    return "wrong thread";
  case HarvestStepWalk:
    return "object walk";
  case HarvestStepPrologue:
    return "prologue";
  case HarvestStepLookup:
    return "lookup";
  case HarvestStepType:
    return "type";
  case HarvestStepGuid:
    return "guid";
  case HarvestStepCalled:
    return "called";
  case HarvestStepTimeout:
    return "timeout";
  default:
    return "none";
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
  if (object.type != 5 && object.type != 3)
    return HarvestWrongType;
  if (!std::isfinite(object.distance) || object.distance > rangeYards)
    return HarvestOutOfRange;
  return HarvestOk;
}

// Harvest is DLL-only. Camera/mouse right-click is never selected, including
// when the toggle is off, the bridge is missing, or the DLL call fails.
inline constexpr bool harvestAllowsRightClick() { return false; }

struct HarvestAttempt {
  bool usedDll = false;
  bool usedRightClick = false;
  bool retryDll = false;
  std::string method;
  std::string result;
};

inline HarvestAttempt chooseHarvestMethod(bool dllToggle, bool bridgeReady,
                                          int dllResult, bool confirmed,
                                          bool timedOut) {
  HarvestAttempt attempt;
  attempt.usedRightClick = false;
  attempt.method = "dll";
  if (dllToggle && bridgeReady && dllResult == HarvestOk && confirmed) {
    attempt.usedDll = true;
    attempt.result = "confirmed";
    return attempt;
  }
  if (dllToggle && bridgeReady && dllResult == HarvestOk && !timedOut) {
    attempt.usedDll = true;
    attempt.result = "waiting for loot or despawn";
    return attempt;
  }
  attempt.retryDll = true;
  if (!dllToggle)
    attempt.result = "dll harvest required";
  else if (!bridgeReady)
    attempt.result = "dll bridge unavailable";
  else if (dllResult != HarvestOk)
    attempt.result = harvestDllResultName(dllResult);
  else
    attempt.result = "dll harvest not confirmed";
  return attempt;
}

inline int validateAttackTarget(const HarvestObjectView &object,
                                float rangeYards = 20.f) {
  if (!object.found)
    return HarvestMissing;
  if (object.type != 3)
    return HarvestWrongType;
  if (!std::isfinite(object.distance) || object.distance > rangeYards)
    return HarvestOutOfRange;
  return HarvestOk;
}
