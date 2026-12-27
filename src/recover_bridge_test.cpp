#include "recover_bridge.h"
#include "corpse_run.h"
#include <cassert>
#include <cstring>
#include <iostream>

int main() {
  RecoverPlayerView missing;
  assert(validateRecoverCommand(RecoverRelease, missing) == RecoverNoPlayer);
  assert(validateRecoverCommand(RecoverRetrieve, missing) == RecoverNoPlayer);
  assert(validateRecoverCommand(RecoverNone, missing) == RecoverFailed);

  RecoverPlayerView dead{true, 0, true, false};
  assert(validateRecoverCommand(RecoverRelease, dead) == RecoverOk);
  assert(validateRecoverCommand(RecoverRetrieve, dead) == RecoverNotGhost);

  RecoverPlayerView ghost{true, 1, true, true};
  assert(validateRecoverCommand(RecoverRelease, ghost) == RecoverNotDead);
  assert(validateRecoverCommand(RecoverRetrieve, ghost) == RecoverOk);

  RecoverPlayerView alive{true, 100, true, false};
  assert(validateRecoverCommand(RecoverRelease, alive) == RecoverNotDead);
  assert(validateRecoverCommand(RecoverRetrieve, alive) == RecoverNotGhost);

  RecoverPlayerView unreadGhost{true, 1, false, false};
  assert(validateRecoverCommand(RecoverRetrieve, unreadGhost) == RecoverNotGhost);

  assert(std::string(recoverDllScript(RecoverRelease)) == "RepopMe()");
  assert(std::string(recoverDllScript(RecoverRetrieve)) == "RetrieveCorpse()");
  assert(recoverDllScript(RecoverNone) == nullptr);
  assert(std::string(recoverDllResultName(RecoverUnverified)).find("verified") !=
         std::string::npos);
  assert(std::string(recoverDllStepName(RecoverStepCalled)) == "called");
  assert(std::string(recoverDllCmdName(RecoverRelease)) == "release");

  uint8_t live[sizeof(kFrameScriptExecutePrologue)];
  std::memcpy(live, kFrameScriptExecutePrologue, sizeof(live));
  assert(recoverExecuteVerified(live));
  live[0] ^= 0xff;
  assert(!recoverExecuteVerified(live));
  assert(!recoverExecuteVerified(nullptr));

  CorpseRun run;
  using A = CorpseRun;
  assert(run.tick(1, false, true, 0) == A::Idle);
  assert(run.tick(100, false, false, 0) == A::Wait);
  assert(run.tick(900, false, false, 0) == A::Release);
  assert(run.tick(1500, true, true, 800) == A::Walk);
  assert(run.tick(80000, true, true, 12) == A::Wait);
  assert(run.tick(80500, true, true, 12) == A::Retrieve);

  std::cout << "PASS: DLL recover command guards, FrameScript prologue, "
               "and corpse-run release/retrieve actions\n";
}
