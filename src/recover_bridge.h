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
#include "client_hash.h"
#include <cstdint>
#include <string>

// Release Spirit / Accept Revive results shared by Navigator, ICCInput32.dll,
// and the Linux protocol tests. Commands run only on the WoW window thread.
enum RecoverDllCmd {
  RecoverNone = 0,
  RecoverRelease = 1,
  RecoverRetrieve = 2
};

enum RecoverDllResult {
  RecoverIdle = 0,
  RecoverOk = 1,
  RecoverNoPlayer = 2,
  RecoverNotDead = 3,
  RecoverNotGhost = 4,
  RecoverUnverified = 5,
  RecoverFailed = 6,
  RecoverTimeout = 7,
  RecoverWrongThread = 8
};

enum RecoverDllStep {
  RecoverStepNone = 0,
  RecoverStepThread = 1,
  RecoverStepPlayer = 2,
  RecoverStepState = 3,
  RecoverStepPrologue = 4,
  RecoverStepCalled = 5,
  RecoverStepTimeout = 6
};

// 12340 FrameScript_Execute. Documented cdecl(script, name, tainted).
inline constexpr uintptr_t kFrameScriptExecute = 0x819210;
inline constexpr uint8_t kFrameScriptExecutePrologue[] = {
    0x55, 0x8b, 0xec, 0x51, 0x83, 0x05, 0xa0, 0x13, 0xd4, 0x00, 0x01, 0xa1,
    0x9c, 0x13, 0xd4, 0x00};
inline constexpr uint32_t kPlayerFlagGhost = 0x10u;

inline const char *recoverDllResultName(int result) {
  switch (result) {
  case RecoverOk:
    return "ok";
  case RecoverNoPlayer:
    return "player unavailable";
  case RecoverNotDead:
    return "character is not a released corpse";
  case RecoverNotGhost:
    return "character is not a ghost";
  case RecoverUnverified:
    return "FrameScript_Execute not verified on this client";
  case RecoverFailed:
    return "recover call failed";
  case RecoverTimeout:
    return "recover call timed out";
  case RecoverWrongThread:
    return "recover call was not on the window thread";
  default:
    return "idle";
  }
}

inline const char *recoverDllStepName(int step) {
  switch (step) {
  case RecoverStepThread:
    return "wrong thread";
  case RecoverStepPlayer:
    return "player";
  case RecoverStepState:
    return "state";
  case RecoverStepPrologue:
    return "prologue";
  case RecoverStepCalled:
    return "called";
  case RecoverStepTimeout:
    return "timeout";
  default:
    return "none";
  }
}

inline const char *recoverDllCmdName(int cmd) {
  switch (cmd) {
  case RecoverRelease:
    return "release";
  case RecoverRetrieve:
    return "retrieve";
  default:
    return "none";
  }
}

inline const char *recoverDllScript(int cmd) {
  switch (cmd) {
  case RecoverRelease:
    return "RepopMe()";
  case RecoverRetrieve:
    return "RetrieveCorpse()";
  default:
    return nullptr;
  }
}

struct RecoverPlayerView {
  bool found = false;
  uint32_t health = 0;
  bool ghostReadable = false;
  bool ghost = false;
};

// Release requires a dead, unreleased character. Retrieve requires the ghost
// flag. Alive characters, missing objects, and unknown commands fail closed
// so a stray mailbox write cannot call into the client.
inline int validateRecoverCommand(int cmd, const RecoverPlayerView &player) {
  if (cmd != RecoverRelease && cmd != RecoverRetrieve)
    return RecoverFailed;
  if (!player.found)
    return RecoverNoPlayer;
  if (cmd == RecoverRelease) {
    if (player.ghost || player.health > 0)
      return RecoverNotDead;
    return RecoverOk;
  }
  if (!player.ghostReadable || !player.ghost)
    return RecoverNotGhost;
  return RecoverOk;
}

inline bool recoverExecuteVerified(const uint8_t *live) {
  return prologueMatches(live, kFrameScriptExecutePrologue,
                         sizeof(kFrameScriptExecutePrologue));
}
