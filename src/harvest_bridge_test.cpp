#include "harvest_bridge.h"
#include "client_hash.h"
#include <cassert>
#include <cstring>
#include <iostream>

int main() {
  HarvestObjectView missing;
  assert(validateHarvestTarget(missing) == HarvestMissing);

  HarvestObjectView unit{true, 3, 2.f};
  assert(validateHarvestTarget(unit) == HarvestOk);
  HarvestObjectView item{true, 1, 2.f};
  assert(validateHarvestTarget(item) == HarvestWrongType);

  HarvestObjectView farNode{true, 5, 8.f};
  assert(validateHarvestTarget(farNode) == HarvestOutOfRange);

  HarvestObjectView node{true, 5, 4.2f};
  assert(validateHarvestTarget(node) == HarvestOk);

  auto off = chooseHarvestMethod(false, true, HarvestOk, true, false);
  assert(off.usedRightClick && !off.usedDll && off.method == "right_click");

  auto noBridge = chooseHarvestMethod(true, false, HarvestIdle, false, false);
  assert(noBridge.usedRightClick && noBridge.fallback);

  auto unverified =
      chooseHarvestMethod(true, true, HarvestUnverified, false, false);
  assert(unverified.usedRightClick && unverified.fallback);
  assert(unverified.result.find("not verified") != std::string::npos);

  auto waiting = chooseHarvestMethod(true, true, HarvestOk, false, false);
  assert(waiting.usedDll && !waiting.usedRightClick);

  auto confirmed = chooseHarvestMethod(true, true, HarvestOk, true, false);
  assert(confirmed.usedDll && confirmed.result == "confirmed");

  auto timeout = chooseHarvestMethod(true, true, HarvestOk, false, true);
  assert(timeout.usedRightClick && timeout.fallback);
  assert(timeout.result.find("not confirmed") != std::string::npos);

  auto failed = chooseHarvestMethod(true, true, HarvestFailed, false, false);
  assert(failed.usedRightClick && failed.fallback);

  auto mismatch =
      chooseHarvestMethod(true, true, HarvestPrologueMismatch, false, false);
  assert(mismatch.usedRightClick && mismatch.fallback);
  assert(mismatch.result.find("prologue") != std::string::npos);

  auto timedOut =
      chooseHarvestMethod(true, true, HarvestTimeout, false, false);
  assert(timedOut.usedRightClick && timedOut.fallback);
  assert(timedOut.result.find("timed out") != std::string::npos);
  assert(std::string(harvestDllStepName(HarvestStepThread)) == "wrong thread");
  assert(std::string(harvestDllStepName(HarvestStepLookup)) == "lookup");
  assert(std::string(harvestDllStepName(HarvestStepCalled)) == "called");

  assert(clientHashAllowed(kAllowedClientHashes[0]));
  assert(clientHashAllowed(kAllowedClientHashes[1]));
  uint8_t other[32]{};
  assert(!clientHashAllowed(other));
  assert(prologueMatches(kOnRightClickPrologue, kOnRightClickPrologue,
                         sizeof(kOnRightClickPrologue)));
  uint8_t bad[sizeof(kObjectPtrPrologue)];
  std::memcpy(bad, kObjectPtrPrologue, sizeof(bad));
  bad[0] ^= 0xff;
  assert(!prologueMatches(bad, kObjectPtrPrologue, sizeof(bad)));

  std::cout << "PASS: harvest GUID validation, DLL command results, and "
               "right-click fallback\n";
}
