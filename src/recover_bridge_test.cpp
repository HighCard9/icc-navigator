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
