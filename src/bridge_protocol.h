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
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "path_route.h"
#include <windows.h>
#include <cstdint>
#include <cwchar>

// All IPC fields are 32-bit on both sides. One writer per command/status field.
// v11. forward is a single movement snapshot. mouseTotal is a mailbox
// with a 16-bit sequence and signed relative X/Y bytes, acknowledged
// verbatim in appliedMouse after the game thread queues the pair.
// recoverSeq/recoverCmd dispatch Release Spirit and Accept Revive.
enum BridgeMove : LONG { MoveW = 1, MoveUp = 2, MoveDown = 4, MoveBack = 8 };
struct BridgeShared {
  uint32_t magic, version, bytes, owner, target, window, nonce;
  volatile LONG heartbeat, run, forward, mouseTotal;
  volatile LONG status, fault, winError, queued, appliedMouse;
  volatile LONG controlBits, mouseMode, releases, hookReady;
  volatile LONG interactVk, interactPulse, interactApplied;
  volatile LONG harvestOnly, harvestSeq, harvestGuidLo, harvestGuidHi;
  volatile LONG harvestResult, harvestApplied;
  volatile LONG attackSeq, attackGuidLo, attackGuidHi;
  volatile LONG attackResult, attackApplied;
  volatile LONG attachHost, attachInject, attachBase, attachHash, attachSig;
  volatile LONG attachPrologue, attachIpc;
  unsigned char queueActual[16], mouseActual[16];
  volatile LONG harvestStep, harvestWalkPtr, harvestLookupPtr, harvestLiveType;
  volatile LONG harvestThreadOk, harvestLookupMask, harvestDistanceCm;
  unsigned char harvestRightClickLive[32], harvestObjectPtrLive[32];
  volatile LONG pathDrawWanted, pathHookStatus, pathDevice, pathFrames;
  volatile LONG pathRouteVersion, pathRouteSeq, pathRouteCount;
  volatile LONG pathInstallAttempts, pathInstallFailures, pathDiscoveryMs;
  volatile LONG pathHookAvgUs, pathHookMaxUs, pathEndScenePerSec;
  volatile LONG pathFramesPerSec;
  volatile LONG recoverSeq, recoverCmd, recoverResult, recoverApplied;
  volatile LONG recoverStep, recoverHealth, recoverPlayerFlags, recoverThreadOk;
  unsigned char recoverExecuteLive[16];
  PathRoutePoint pathPoints[kPathRouteMaxPoints];
};
static_assert(sizeof(BridgeShared) ==
                  288 + 28 + 28 + 48 + sizeof(PathRoutePoint) * 512,
              "IPC layout");
constexpr uint32_t BridgeMagic = 0x49434342;
constexpr uint32_t BridgeVersion = 11;
constexpr const wchar_t *BridgeMessage = L"ICCNavigator.InputBridge.2";
inline LONG bridgeRead(volatile LONG &v) {
  return InterlockedCompareExchange(&v, 0, 0);
}
inline void bridgeName(wchar_t *out, size_t n, DWORD owner, DWORD target) {
  swprintf(out, n, L"Local\\ICCNavigator.Input.%lu.%lu", owner, target);
}
inline bool bridgeValid(const BridgeShared &s, DWORD owner, DWORD target,
                        DWORD nonce) {
  return s.magic == BridgeMagic && s.version == BridgeVersion &&
         s.bytes == sizeof(s) &&
         s.owner == owner && s.target == target && s.nonce == nonce;
}
