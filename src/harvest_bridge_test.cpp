#include "harvest_bridge.h"
#include <cassert>
#include <iostream>

int main() {
  HarvestObjectView missing;
  assert(validateHarvestTarget(missing) == HarvestMissing);

  HarvestObjectView unit{true, 3, 2.f};
  assert(validateHarvestTarget(unit) == HarvestWrongType);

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

  std::cout << "PASS: harvest GUID validation, DLL command results, and "
               "right-click fallback\n";
}
