#include "harvest_bridge.h"
#include "harvest_attach.h"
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

  assert(!harvestAllowsRightClick());

  auto off = chooseHarvestMethod(false, true, HarvestOk, true, false);
  assert(!off.usedRightClick && !off.usedDll && off.retryDll &&
         off.method == "dll");

  auto noBridge = chooseHarvestMethod(true, false, HarvestIdle, false, false);
  assert(!noBridge.usedRightClick && noBridge.retryDll);

  auto unverified =
      chooseHarvestMethod(true, true, HarvestUnverified, false, false);
  assert(!unverified.usedRightClick && unverified.retryDll);
  assert(unverified.result.find("not verified") != std::string::npos);

  auto waiting = chooseHarvestMethod(true, true, HarvestOk, false, false);
  assert(waiting.usedDll && !waiting.usedRightClick && !waiting.retryDll);

  auto confirmed = chooseHarvestMethod(true, true, HarvestOk, true, false);
  assert(confirmed.usedDll && confirmed.result == "confirmed" &&
         !confirmed.usedRightClick);

  auto timeout = chooseHarvestMethod(true, true, HarvestOk, false, true);
  assert(!timeout.usedRightClick && timeout.retryDll);
  assert(timeout.result.find("not confirmed") != std::string::npos);

  auto failed = chooseHarvestMethod(true, true, HarvestFailed, false, false);
  assert(!failed.usedRightClick && failed.retryDll);

  auto mismatch =
      chooseHarvestMethod(true, true, HarvestPrologueMismatch, false, false);
  assert(!mismatch.usedRightClick && mismatch.retryDll);
  assert(mismatch.result.find("prologue") != std::string::npos);

  auto timedOut =
      chooseHarvestMethod(true, true, HarvestTimeout, false, false);
  assert(!timedOut.usedRightClick && timedOut.retryDll);
  assert(timedOut.result.find("timed out") != std::string::npos);

  HarvestObjectView attacker{true, 3, 4.f};
  assert(validateAttackTarget(attacker) == HarvestOk);
  HarvestObjectView nodeAttack{true, 5, 4.f};
  assert(validateAttackTarget(nodeAttack) == HarvestWrongType);
  HarvestObjectView farMob{true, 3, 25.f};
  assert(validateAttackTarget(farMob) == HarvestOutOfRange);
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

  HarvestAttachWindow windows[3]{};
  windows[0] = {true, true, false, false, 1280, 720};
  windows[1] = {false, true, false, false, 200, 200};
  windows[2] = {false, true, true, false, 400, 400};
  int gx = 0, fallback = 0;
  assert(harvestAttachChooseWindow(windows, 3, gx, fallback) == 0);
  assert(gx == 1);
  windows[0].iconic = true;
  assert(harvestAttachChooseWindow(windows, 3, gx, fallback) == 1);
  windows[1].visible = false;
  assert(harvestAttachChooseWindow(windows, 3, gx, fallback) == -1);
  windows[0] = {true, true, false, false, 1280, 720};
  windows[1] = {true, true, false, false, 800, 600};
  assert(harvestAttachChooseWindow(windows, 2, gx, fallback) == -1);

  assert(harvestAttachWanted(true, true, false));
  assert(harvestAttachWanted(true, false, true));
  assert(!harvestAttachWanted(false, true, true));
  assert(!harvestAttachWanted(true, false, false));
  assert(harvestAttachDue(true, false, 1000, 0, 0));
  assert(!harvestAttachDue(true, true, 1000, 0, 0));
  assert(!harvestAttachDue(false, false, 1000, 0, 0));
  assert(!harvestAttachDue(true, false, 1100, 1000, 1));
  assert(harvestAttachDue(true, false, 1250, 1000, 1));
  assert(!harvestAttachDue(true, false, 1400, 1000, 3));
  assert(harvestAttachDue(true, false, 2000, 1000, 3));
  assert(harvestAttachRetryMs(1) == 250);
  assert(harvestAttachRetryMs(5) == 2000);
  assert(harvestBridgeNeedsReload(true, false, 0));
  assert(harvestBridgeNeedsReload(true, true, 2));
  assert(!harvestBridgeNeedsReload(true, true, 0));
  assert(harvestAttachDue(true, false, 5000, 4000, 1));
  assert(!harvestAttachDue(true, true, 5000, 4000, 1));
  assert(!harvestBridgeNeedsReload(false, false, 4));
  assert(std::string(harvestAttachFaultName(2)).find("heartbeat") !=
         std::string::npos);
  assert(harvestAttachStatusLine(true, 0, "").find("attached") !=
         std::string::npos);
  assert(harvestAttachStatusLine(false, 2, "mapping busy").find("mapping busy") !=
         std::string::npos);

  std::cout << "PASS: harvest GUID validation, DLL-only harvest policy, "
               "attack target checks, and DLL bridge attach/retry policy\n";
}
