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
// Experimental adapter for the exact user-supplied 3.3.5.12340 client.
// Native queue calls execute ONLY on the hooked window/message-pump thread.
#include "bridge_protocol.h"
#include "bridge_safety.h"
#include "camera_steps.h"
#include "harvest_bridge.h"
#include "recover_bridge.h"
#include "client_hash.h"
#include "path_draw_d3d.h"
#include <cstring>
#include <atomic>
#include <cmath>

namespace {
BridgeShared *ipc;
HANDLE mapping, ownerProcess;
HWND targetWindow;
UINT_PTR timer;
DWORD inputThread, stopAt;
std::atomic<bool> downW, downRight, downInteract;
std::atomic<bool> downUp, downDescend, downBack;
int interactVk = 'G';
LONG lastInteractPulse = 0, lastHarvestSeq = 0, lastAttackSeq = 0,
     lastRecoverSeq = 0;
bool harvestOnly = false;
bool releasing;
LONG lastMouse;
CameraSteps camera;
POINT cursor, center;
SRWLOCK cursorLock = SRWLOCK_INIT;
struct Replacement {
  uintptr_t slot;
  void *replacement;
  void *previous = nullptr;
  bool set = false;
};

BOOL WINAPI virtualGetCursor(LPPOINT p) {
  if (!p)
    return FALSE;
  AcquireSRWLockShared(&cursorLock);
  *p = cursor;
  ReleaseSRWLockShared(&cursorLock);
  return TRUE;
}
BOOL WINAPI virtualSetCursor(int x, int y) {
  AcquireSRWLockExclusive(&cursorLock);
  cursor = {x, y};
  ReleaseSRWLockExclusive(&cursorLock);
  return TRUE;
}
BOOL WINAPI virtualClip(const RECT *) { return TRUE; }
HWND WINAPI virtualCapture(HWND) { return targetWindow; }
BOOL WINAPI virtualRelease() { return TRUE; }
HCURSOR WINAPI virtualSetShape(HCURSOR) { return nullptr; }
SHORT WINAPI virtualKey(int vk) {
  return (vk == VK_SPACE && downUp) || (vk == 'X' && downDescend) ||
                 (vk == 'S' && downBack) || (vk == 'W' && downW) || (vk == VK_RBUTTON && downRight) ||
                 (vk == interactVk && downInteract)
             ? SHORT(0x8000)
             : 0;
}
Replacement slots[] = {
    {0x9df5d8, reinterpret_cast<void *>(virtualGetCursor)},
    {0x9df610, reinterpret_cast<void *>(virtualClip)},
    {0x9df53c, reinterpret_cast<void *>(virtualCapture)},
    {0x9df624, reinterpret_cast<void *>(virtualRelease)},
    {0x9df5d4, reinterpret_cast<void *>(virtualSetShape)},
    {0x9df548, reinterpret_cast<void *>(virtualKey)},
    {0x9df568, reinterpret_cast<void *>(virtualKey)},
    // These two pointers are resolved dynamically, outside the import table.
    {0xd41590, reinterpret_cast<void *>(virtualGetCursor)},
    {0xd41594, reinterpret_cast<void *>(virtualSetCursor)}};
bool exchange(Replacement &s, bool install) {
  auto slot = reinterpret_cast<PVOID volatile *>(s.slot);
  DWORD old;
  if (!VirtualProtect(reinterpret_cast<void *>(s.slot), sizeof(void *),
                      PAGE_READWRITE, &old))
    return false;
  if (install) {
    s.previous = InterlockedExchangePointer(slot, s.replacement);
    s.set = true;
  } else if (s.set) {
    // Do not overwrite a subsequent adapter installed by another component.
    if (InterlockedCompareExchangePointer(slot, s.previous, s.replacement) !=
        s.replacement) {
      DWORD ignored;
      VirtualProtect(reinterpret_cast<void *>(s.slot), sizeof(void *), old,
                     &ignored);
      return false;
    }
    s.set = false;
  }
  DWORD ignored;
  return VirtualProtect(reinterpret_cast<void *>(s.slot), sizeof(void *), old,
                        &ignored) != FALSE;
}
bool restore() {
  bool ok = true;
  for (auto &s : slots)
    if (s.set && !exchange(s, false))
      ok = false;
  return ok;
}
bool signature(uintptr_t at, const unsigned char *bytes, size_t n) {
  unsigned char got[32];
  SIZE_T read;
  return n <= sizeof(got) &&
         ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(at),
                           got, n, &read) &&
         read == n && !memcmp(got, bytes, n);
}
bool verified() {
  if (reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) != 0x400000)
    return false;
  const unsigned char q[] = {0x55, 0x8b, 0xec, 0xa1, 0x04, 0x14, 0xd4, 0,
                             0x83, 0xf8, 0x0f, 0x56, 0x75, 0x04, 0x33, 0xf6};
  const unsigned char m[] = {0xa1, 0x6c, 0x15, 0xd4, 0,    0x83, 0xe8, 0,
                             0x74, 0x48, 0x8d, 0x55, 0xf0, 0x52, 0xe8, 0xe4};
  return signature(0x868d40, q, sizeof(q)) && signature(0x86a619, m, sizeof(m));
}
uint32_t value(uintptr_t address) {
  uint32_t v = 0;
  SIZE_T got;
  if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(address),
                         &v, 4, &got) ||
      got != 4)
    return 0xffffffff;
  return v;
}
void telemetry() {
  const uint32_t control = value(0xc24954);
  InterlockedExchange(
      &ipc->controlBits,
      control >= 0x10000 && control < 0xfffffff0 ? value(control + 4) : -1);
  InterlockedExchange(&ipc->mouseMode, value(0xd4156c));
}
bool enqueue(int type, int parameter, int x, int y) {
  if (GetCurrentThreadId() != inputThread)
    return false;
  const uint32_t r = value(0xd41400), w = value(0xd41404);
  if (!bridgeQueueHasRoom(r, w))
    return false;
  using Queue = void(__cdecl *)(int, int, int, int, int);
  reinterpret_cast<Queue>(0x868d40)(type, parameter, x, y, 0);
  InterlockedIncrement(&ipc->queued);
  return true;
}
bool readable(uintptr_t address, void *out, size_t n) {
  SIZE_T got = 0;
  return address >= 0x10000 &&
         ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(address),
                           out, n, &got) &&
         got == n;
}
bool pointerOk(uint32_t p) {
  return p >= 0x10000 && p < 0xffff0000 && (p & 3) == 0;
}
// Object-manager walk uses the same 12340 offsets Navigator already reads.
// The interact call runs only when the live prologues match the bytes read
// from the owner's Wow.exe.
void recordHarvestPrologues() {
  if (!ipc)
    return;
  ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(0x711140),
                    ipc->harvestRightClickLive, sizeof(ipc->harvestRightClickLive),
                    nullptr);
  ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(0x4d4db0),
                    ipc->harvestObjectPtrLive, sizeof(ipc->harvestObjectPtrLive),
                    nullptr);
}
bool prologuesMatch(const unsigned char *rightClick,
                    const unsigned char *objectPtr) {
  return prologueMatches(rightClick, kOnRightClickPrologue,
                         sizeof(kOnRightClickPrologue)) &&
         prologueMatches(objectPtr, kObjectPtrPrologue,
                         sizeof(kObjectPtrPrologue));
}
bool interactCallVerified() {
  recordHarvestPrologues();
  return ipc && prologuesMatch(ipc->harvestRightClickLive,
                               ipc->harvestObjectPtrLive);
}
void noteHarvest(int step, uint32_t walkPtr, uint32_t lookupPtr, uint32_t type,
                 int threadOk) {
  InterlockedExchange(&ipc->harvestStep, step);
  InterlockedExchange(&ipc->harvestWalkPtr, LONG(walkPtr));
  InterlockedExchange(&ipc->harvestLookupPtr, LONG(lookupPtr));
  InterlockedExchange(&ipc->harvestLiveType, LONG(type));
  InterlockedExchange(&ipc->harvestThreadOk, threadOk);
}
void noteHarvestDistance(float yards) {
  if (!ipc)
    return;
  if (!std::isfinite(yards) || yards < 0.f)
    InterlockedExchange(&ipc->harvestDistanceCm, -1);
  else
    InterlockedExchange(&ipc->harvestDistanceCm,
                        LONG(yards * 100.f + 0.5f));
}
// 12340 ClntObjMgrObjectPtr is cdecl(guid, typemask, file, line). Callers in
// this client push 0x14 bytes. The reconstructed body does not read file or
// line, but the live call still passes both so the stack matches those sites.
void *lookupGameObject(uint64_t guid, int typeMask = 0x20) {
  using ObjectPtr = void *(__cdecl *)(uint64_t, int, const char *, int);
  return reinterpret_cast<ObjectPtr>(0x4d4db0)(guid, typeMask, "ICCInput32.dll",
                                               1);
}
bool callGameObjectRightClick(uint32_t object) {
  using OnRightClick = void(__thiscall *)(void *);
  reinterpret_cast<OnRightClick>(0x711140)(reinterpret_cast<void *>(object));
  return true;
}
// 12340 CGUnit_C::OnRightClick. Used only for a corpse that still has the
// skinnable flag, and only when the live vtable slot matches this address.
bool unitRightClickVerified(uint32_t object) {
  uint32_t vtable = 0, fn = 0;
  return readable(object, &vtable, 4) && pointerOk(vtable) &&
         readable(vtable + 44 * 4, &fn, 4) && fn == 0x731260;
}
bool callUnitRightClick(uint32_t object) {
  using OnRightClick = void(__thiscall *)(void *);
  reinterpret_cast<OnRightClick>(0x731260)(reinterpret_cast<void *>(object));
  return true;
}
int harvestObject(uint64_t guid) {
  const int threadOk = GetCurrentThreadId() == inputThread ? 1 : 0;
  noteHarvest(HarvestStepNone, 0, 0, 0, threadOk);
  noteHarvestDistance(-1.f);
  recordHarvestPrologues();
  if (!threadOk) {
    noteHarvest(HarvestStepThread, 0, 0, 0, 0);
    return HarvestFailed;
  }
  uint32_t connection = 0, manager = 0, current = 0;
  if (!readable(0xc79ce0, &connection, 4) || !pointerOk(connection) ||
      !readable(connection + 0x2ed0, &manager, 4) || !pointerOk(manager) ||
      !readable(manager + 0xac, &current, 4)) {
    noteHarvest(HarvestStepWalk, 0, 0, 0, threadOk);
    return HarvestMissing;
  }
  uint64_t playerGuid = 0;
  float px = 0, py = 0, pz = 0;
  bool havePlayer = false;
  if (!readable(manager + 0xc0, &playerGuid, 8) || !playerGuid) {
    noteHarvest(HarvestStepWalk, 0, 0, 0, threadOk);
    return HarvestMissing;
  }
  uint32_t scan = current;
  for (int n = 0; pointerOk(scan) && !(scan & 1) && n < 5000; ++n) {
    uint32_t next = 0, type = 0;
    uint64_t objectGuid = 0;
    if (!readable(scan + 0x3c, &next, 4) || !readable(scan + 0x14, &type, 4) ||
        !readable(scan + 0x30, &objectGuid, 8)) {
      noteHarvest(HarvestStepWalk, 0, 0, 0, threadOk);
      return HarvestMissing;
    }
    if (type == 4 && objectGuid == playerGuid &&
        readable(scan + 0x798, &px, 4) && readable(scan + 0x79c, &py, 4) &&
        readable(scan + 0x7a0, &pz, 4)) {
      havePlayer = true;
      break;
    }
    scan = next;
  }
  if (!havePlayer) {
    noteHarvest(HarvestStepWalk, 0, 0, 0, threadOk);
    return HarvestMissing;
  }
  for (int n = 0; pointerOk(current) && !(current & 1) && n < 5000; ++n) {
    uint32_t next = 0, type = 0;
    uint64_t objectGuid = 0;
    if (!readable(current + 0x3c, &next, 4) ||
        !readable(current + 0x14, &type, 4) ||
        !readable(current + 0x30, &objectGuid, 8)) {
      noteHarvest(HarvestStepWalk, current, 0, 0, threadOk);
      return HarvestMissing;
    }
    if (objectGuid == guid) {
      HarvestObjectView view;
      view.found = true;
      view.type = type;
      noteHarvest(HarvestStepWalk, current, 0, type, threadOk);
      if (type != 5 && type != 3) {
        noteHarvest(HarvestStepType, current, 0, type, threadOk);
        return HarvestWrongType;
      }
      float x = 0, y = 0, z = 0;
      const uint32_t pos = type == 5 ? 0xe8 : 0x798;
      if (!readable(current + pos, &x, 4) ||
          !readable(current + pos + 4, &y, 4) ||
          !readable(current + pos + 8, &z, 4)) {
        noteHarvest(HarvestStepWalk, current, 0, type, threadOk);
        return HarvestMissing;
      }
      if (type == 3) {
        uint32_t fields = 0, flags = 0;
        if (!readable(current + 8, &fields, 4) || !pointerOk(fields) ||
            !readable(fields + 0xec, &flags, 4) ||
            !(flags & 0x04000000)) {
          noteHarvest(HarvestStepType, current, 0, type, threadOk);
          return HarvestWrongType;
        }
      }
      const float dx = x - px, dy = y - py, dz = z - pz;
      view.distance = std::sqrt(dx * dx + dy * dy + dz * dz);
      noteHarvestDistance(view.distance);
      const int checked = validateHarvestTarget(view);
      if (checked != HarvestOk) {
        noteHarvest(HarvestStepWalk, current, 0, type, threadOk);
        return checked;
      }
      if (type == 5 && !interactCallVerified()) {
        noteHarvest(HarvestStepPrologue, current, 0, type, threadOk);
        return HarvestPrologueMismatch;
      }
      if (type == 3 && !unitRightClickVerified(current)) {
        noteHarvest(HarvestStepPrologue, current, 0, type, threadOk);
        return HarvestPrologueMismatch;
      }
      // Log the official lookup, then interact with the pointer the walk
      // already proved is this GUID. A null lookup no longer blocks the call.
      const uint32_t lookup =
          uint32_t(reinterpret_cast<uintptr_t>(
              lookupGameObject(guid, type == 5 ? 0x20 : 0x08)));
      InterlockedExchange(&ipc->harvestLookupMask, type == 5 ? 0x20 : 0x08);
      noteHarvest(HarvestStepLookup, current, lookup, type, threadOk);
      uint32_t liveType = 0;
      uint64_t liveGuid = 0;
      if (!readable(current + 0x14, &liveType, 4) || liveType != type) {
        noteHarvest(HarvestStepType, current, lookup, liveType, threadOk);
        return HarvestFailed;
      }
      if (!readable(current + 0x30, &liveGuid, 8) || liveGuid != guid) {
        noteHarvest(HarvestStepGuid, current, lookup, liveType, threadOk);
        return HarvestFailed;
      }
      if (type == 5)
        callGameObjectRightClick(current);
      else
        callUnitRightClick(current);
      noteHarvest(HarvestStepCalled, current, lookup, liveType, threadOk);
      return HarvestOk;
    }
    current = next;
  }
  noteHarvest(HarvestStepWalk, 0, 0, 0, threadOk);
  return HarvestMissing;
}
void serviceHarvest() {
  const LONG seq = bridgeRead(ipc->harvestSeq);
  if (seq == lastHarvestSeq)
    return;
  const uint64_t guid =
      (uint64_t(uint32_t(bridgeRead(ipc->harvestGuidHi))) << 32) |
      uint32_t(bridgeRead(ipc->harvestGuidLo));
  const int result = guid ? harvestObject(guid) : HarvestMissing;
  InterlockedExchange(&ipc->harvestResult, result);
  InterlockedExchange(&ipc->harvestApplied, seq);
  lastHarvestSeq = seq;
}
// startattack: target the living unit and use the verified CGUnit_C::OnRightClick
// path already used for skinning. On a hostile this selects the unit and starts
// auto-attack. No camera click and no Lua.
int attackObject(uint64_t guid) {
  const int threadOk = GetCurrentThreadId() == inputThread ? 1 : 0;
  if (!threadOk)
    return HarvestFailed;
  uint32_t connection = 0, manager = 0, current = 0;
  if (!readable(0xc79ce0, &connection, 4) || !pointerOk(connection) ||
      !readable(connection + 0x2ed0, &manager, 4) || !pointerOk(manager) ||
      !readable(manager + 0xac, &current, 4))
    return HarvestMissing;
  uint64_t playerGuid = 0;
  float px = 0, py = 0, pz = 0;
  bool havePlayer = false;
  if (!readable(manager + 0xc0, &playerGuid, 8) || !playerGuid)
    return HarvestMissing;
  uint32_t scan = current;
  for (int n = 0; pointerOk(scan) && !(scan & 1) && n < 5000; ++n) {
    uint32_t next = 0, type = 0;
    uint64_t objectGuid = 0;
    if (!readable(scan + 0x3c, &next, 4) || !readable(scan + 0x14, &type, 4) ||
        !readable(scan + 0x30, &objectGuid, 8))
      return HarvestMissing;
    if (type == 4 && objectGuid == playerGuid &&
        readable(scan + 0x798, &px, 4) && readable(scan + 0x79c, &py, 4) &&
        readable(scan + 0x7a0, &pz, 4)) {
      havePlayer = true;
      break;
    }
    scan = next;
  }
  if (!havePlayer)
    return HarvestMissing;
  for (int n = 0; pointerOk(current) && !(current & 1) && n < 5000; ++n) {
    uint32_t next = 0, type = 0;
    uint64_t objectGuid = 0;
    if (!readable(current + 0x3c, &next, 4) ||
        !readable(current + 0x14, &type, 4) ||
        !readable(current + 0x30, &objectGuid, 8))
      return HarvestMissing;
    if (objectGuid == guid) {
      HarvestObjectView view;
      view.found = true;
      view.type = type;
      if (type != 3)
        return HarvestWrongType;
      float x = 0, y = 0, z = 0;
      uint32_t fields = 0, health = 0;
      if (!readable(current + 0x798, &x, 4) ||
          !readable(current + 0x79c, &y, 4) ||
          !readable(current + 0x7a0, &z, 4) ||
          !readable(current + 8, &fields, 4) || !pointerOk(fields) ||
          !readable(fields + 0x60, &health, 4) || !health)
        return HarvestMissing;
      const float dx = x - px, dy = y - py, dz = z - pz;
      view.distance = std::sqrt(dx * dx + dy * dy + dz * dz);
      const int checked = validateAttackTarget(view);
      if (checked != HarvestOk)
        return checked;
      if (!unitRightClickVerified(current))
        return HarvestPrologueMismatch;
      uint32_t liveType = 0;
      uint64_t liveGuid = 0;
      if (!readable(current + 0x14, &liveType, 4) || liveType != type)
        return HarvestFailed;
      if (!readable(current + 0x30, &liveGuid, 8) || liveGuid != guid)
        return HarvestFailed;
      callUnitRightClick(current);
      return HarvestOk;
    }
    current = next;
  }
  return HarvestMissing;
}
void serviceAttack() {
  const LONG seq = bridgeRead(ipc->attackSeq);
  if (seq == lastAttackSeq)
    return;
  const uint64_t guid =
      (uint64_t(uint32_t(bridgeRead(ipc->attackGuidHi))) << 32) |
      uint32_t(bridgeRead(ipc->attackGuidLo));
  const int result = guid ? attackObject(guid) : HarvestMissing;
  InterlockedExchange(&ipc->attackResult, result);
  InterlockedExchange(&ipc->attackApplied, seq);
  lastAttackSeq = seq;
}
void noteRecover(int step, uint32_t health, uint32_t flags, int threadOk) {
  if (!ipc)
    return;
  InterlockedExchange(&ipc->recoverStep, step);
  InterlockedExchange(&ipc->recoverHealth, LONG(health));
  InterlockedExchange(&ipc->recoverPlayerFlags, LONG(flags));
  InterlockedExchange(&ipc->recoverThreadOk, threadOk);
}
bool recoverPlayer(RecoverPlayerView &player, uint32_t &flags) {
  player = {};
  flags = 0;
  uint32_t connection = 0, manager = 0, current = 0;
  if (!readable(0xc79ce0, &connection, 4) || !pointerOk(connection) ||
      !readable(connection + 0x2ed0, &manager, 4) || !pointerOk(manager) ||
      !readable(manager + 0xac, &current, 4))
    return false;
  uint64_t playerGuid = 0;
  if (!readable(manager + 0xc0, &playerGuid, 8) || !playerGuid)
    return false;
  for (int n = 0; pointerOk(current) && !(current & 1) && n < 5000; ++n) {
    uint32_t next = 0, type = 0, fields = 0, health = 0;
    uint64_t objectGuid = 0;
    if (!readable(current + 0x3c, &next, 4) || !readable(current + 0x14, &type, 4) ||
        !readable(current + 0x30, &objectGuid, 8))
      return false;
    if (type == 4 && objectGuid == playerGuid &&
        readable(current + 8, &fields, 4) && pointerOk(fields) &&
        readable(fields + 0x60, &health, 4)) {
      player.found = true;
      player.health = health;
      player.ghostReadable = readable(fields + 0x258, &flags, 4);
      player.ghost = player.ghostReadable && (flags & kPlayerFlagGhost);
      return true;
    }
    current = next;
  }
  return false;
}
int recoverAction(int cmd) {
  const int threadOk = GetCurrentThreadId() == inputThread ? 1 : 0;
  noteRecover(RecoverStepNone, 0, 0, threadOk);
  if (ipc)
    ReadProcessMemory(GetCurrentProcess(),
                      reinterpret_cast<void *>(kFrameScriptExecute),
                      ipc->recoverExecuteLive, sizeof(ipc->recoverExecuteLive),
                      nullptr);
  if (!threadOk) {
    noteRecover(RecoverStepThread, 0, 0, 0);
    return RecoverWrongThread;
  }
  RecoverPlayerView player;
  uint32_t flags = 0;
  if (!recoverPlayer(player, flags)) {
    noteRecover(RecoverStepPlayer, 0, 0, threadOk);
    return RecoverNoPlayer;
  }
  const int checked = validateRecoverCommand(cmd, player);
  if (checked != RecoverOk) {
    noteRecover(RecoverStepState, player.health, flags, threadOk);
    return checked;
  }
  if (!ipc || !recoverExecuteVerified(ipc->recoverExecuteLive)) {
    noteRecover(RecoverStepPrologue, player.health, flags, threadOk);
    return RecoverUnverified;
  }
  const char *script = recoverDllScript(cmd);
  if (!script) {
    noteRecover(RecoverStepState, player.health, flags, threadOk);
    return RecoverFailed;
  }
  using Execute = void(__cdecl *)(const char *, const char *, int);
  reinterpret_cast<Execute>(kFrameScriptExecute)(script, "ICCInput32", 0);
  noteRecover(RecoverStepCalled, player.health, flags, threadOk);
  return RecoverOk;
}
void serviceRecover() {
  const LONG seq = bridgeRead(ipc->recoverSeq);
  if (seq == lastRecoverSeq)
    return;
  const int cmd = int(bridgeRead(ipc->recoverCmd));
  const int result = recoverAction(cmd);
  InterlockedExchange(&ipc->recoverResult, result);
  InterlockedExchange(&ipc->recoverApplied, seq);
  lastRecoverSeq = seq;
}
void requestStop(int fault) {
  if (fault)
    InterlockedCompareExchange(&ipc->fault, fault, 0);
  if (!releasing) {
    releasing = true;
    stopAt = GetTickCount();
  }
  InterlockedExchange(&ipc->status, 3);
}
void finish() {
  pathdraw::uninstall(ipc);
  if (!restore()) {
    InterlockedCompareExchange(&ipc->fault, 4, 0);
    InterlockedExchange(&ipc->winError, ERROR_INVALID_FUNCTION);
    return; // Keep the callback/module alive and report the incomplete restore.
  }
  KillTimer(nullptr, timer);
  timer = 0;
  CloseHandle(ownerProcess);
  ownerProcess = nullptr;
  InterlockedExchange(&ipc->releases, 0);
  InterlockedExchange(&ipc->status, 4);
  UnmapViewOfFile(ipc);
  ipc = nullptr;
  CloseHandle(mapping);
  mapping = nullptr;
}
void pulse() {
  if (!ipc)
    return;
  const DWORD now = GetTickCount();
  DWORD fg = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &fg);
  if (!bridgeRead(ipc->run))
    requestStop(0);
  else if (WaitForSingleObject(ownerProcess, 0) != WAIT_TIMEOUT ||
           // Allow the harvest budget only with no motion, pulse or look
           // queued or held. Moving still uses the short release watchdog.
           ((bridgeRead(ipc->harvestOnly) ||
             (!downW && !downUp && !downBack && !downDescend && !downInteract &&
              !bridgeRead(ipc->forward) &&
              bridgeRead(ipc->mouseTotal) == lastMouse &&
              bridgeRead(ipc->interactPulse) == lastInteractPulse))
                ? harvestBridgeExpired(now, DWORD(bridgeRead(ipc->heartbeat)))
                : bridgeExpired(now, DWORD(bridgeRead(ipc->heartbeat)))))
    requestStop(2);
  else if (GetAsyncKeyState(VK_F8) & 0x8000)
    requestStop(3);
  else if (!IsWindow(targetWindow) || IsIconic(targetWindow))
    requestStop(1);
  // Focus changes and local mouse/keyboard use must not stop a live run.
  // The navigator keeps DLL control until Stop, F8, or WoW exits.
  (void)fg;
  telemetry();
  harvestOnly = bridgeRead(ipc->harvestOnly) != 0;
  serviceHarvest();
  serviceAttack();
  serviceRecover();
  if (bridgeRead(ipc->pathDrawWanted) && !pathdraw::hooked)
    pathdraw::requestDiscover(ipc, targetWindow);
  if (!bridgeRead(ipc->pathDrawWanted) && pathdraw::hooked)
    pathdraw::uninstall(ipc);
  pathdraw::publishTelemetry(ipc);
  if (releasing) {
    if (harvestOnly) {
      InterlockedExchange(&ipc->releases, harvestBridgeReleased() ? 0 : 1);
      finish();
      return;
    }
    if (downW && enqueue(8, 'W', 1, 0))
      downW = false;
    if (downUp && enqueue(8, VK_SPACE, 1, 0))
      downUp = false;
    if (downDescend && enqueue(8, 'X', 1, 0))
      downDescend = false;
    if (downBack && enqueue(8, 'S', 1, 0))
      downBack = false;
    if (downInteract && enqueue(8, interactVk, 1, 0))
      downInteract = false;
    if (downRight && enqueue(13, 4, center.x, center.y))
      downRight = false;
    InterlockedExchange(
        &ipc->releases,
        !bridgeReleased(downW || downInteract || downUp || downDescend ||
                            downBack, downRight,
                        bridgeRead(ipc->controlBits),
                        bridgeRead(ipc->mouseMode), value(0xb41834),
                        value(0xd41400), value(0xd41404)));
    // Wait for game-side consumption, not merely for queue insertion.
    if (!bridgeRead(ipc->releases) && DWORD(now - stopAt) >= 50)
      finish();
    // A delayed game pump must still be allowed to consume releases. Do not
    // force flags or unload callbacks on timeout; keep retrying and report it.
    else if (DWORD(now - stopAt) > 2000)
      InterlockedCompareExchange(&ipc->fault, 4, 0);
    return;
  }
  if (harvestOnly) {
    InterlockedExchange(&ipc->status, 2);
    return;
  }
  if (!downRight) {
    if (!enqueue(9, 4, center.x, center.y)) {
      requestStop(4);
      return;
    }
    downRight = true;
    return; // Let the normal game loop dispatch right-down first.
  }
  const LONG total = bridgeRead(ipc->mouseTotal);
  if (total != lastMouse) {
    if (!camera.left) {
      const int dx = bridgeMouseAxis(total);
      const int dy = bridgeMouseAxis(uint32_t(total) >> 8);
      if (std::abs(dx) > 120 || std::abs(dy) > 120) {
        requestStop(4);
        return;
      }
      camera.start(dx, dy);
    }
    int dx = 0, dy = 0;
    if (camera.next(dx, dy) && !enqueue(12, 0, dx, dy)) {
      requestStop(4);
      return;
    }
    if (!camera.left) {
      lastMouse = total;
      InterlockedExchange(&ipc->appliedMouse, total);
    }
  }
  const LONG keys = bridgeRead(ipc->forward);
  auto syncKey = [&](int vk, LONG bit, std::atomic<bool> &held) {
    const bool want = (keys & bit) != 0;
    if (want == held)
      return true;
    if (!enqueue(want ? 7 : 8, vk, 1, 0))
      return false;
    held = want;
    return true;
  };
  if (!syncKey('W', MoveW, downW) || !syncKey(VK_SPACE, MoveUp, downUp) ||
      !syncKey('X', MoveDown, downDescend) || !syncKey('S', MoveBack, downBack)) {
    requestStop(4);
    return;
  }
  const LONG pulse = bridgeRead(ipc->interactPulse);
  const int vk = int(bridgeRead(ipc->interactVk));
  if (!downInteract && vk > 0 && vk < 256)
    interactVk = vk;
  if (downInteract) {
    if (!enqueue(8, interactVk, 1, 0)) {
      requestStop(4);
      return;
    }
    downInteract = false;
    InterlockedExchange(&ipc->interactApplied, pulse);
  } else if (pulse != lastInteractPulse) {
    if (!enqueue(7, interactVk, 1, 0)) {
      requestStop(4);
      return;
    }
    downInteract = true;
    lastInteractPulse = pulse;
  }
  InterlockedExchange(&ipc->status, 2);
}
void CALLBACK timerProc(HWND, UINT, UINT_PTR, DWORD) { pulse(); }
void recordSignatures(BridgeShared *s) {
  ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(0x868d40),
                    s->queueActual, sizeof(s->queueActual), nullptr);
  ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(0x86a619),
                    s->mouseActual, sizeof(s->mouseActual), nullptr);
  ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(0x711140),
                    s->harvestRightClickLive, sizeof(s->harvestRightClickLive),
                    nullptr);
  ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(0x4d4db0),
                    s->harvestObjectPtrLive, sizeof(s->harvestObjectPtrLive),
                    nullptr);
  ReadProcessMemory(GetCurrentProcess(),
                    reinterpret_cast<void *>(kFrameScriptExecute),
                    s->recoverExecuteLive, sizeof(s->recoverExecuteLive),
                    nullptr);
  InterlockedExchange(&s->attachSig, verified() ? 1 : 0);
  InterlockedExchange(&s->attachPrologue,
                      prologuesMatch(s->harvestRightClickLive,
                                     s->harvestObjectPtrLive)
                          ? 1
                          : 0);
  InterlockedExchange(
      &s->attachBase,
      LONG(reinterpret_cast<uintptr_t>(GetModuleHandleW(L"ICCInput32.dll"))));
}
void initialize(DWORD owner, DWORD nonce, HWND window) {
  wchar_t name[100];
  bridgeName(name, 100, owner, GetCurrentProcessId());
  HANDLE map = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name);
  if (!map)
    return;
  auto s = static_cast<BridgeShared *>(
      MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(BridgeShared)));
  if (!s || !bridgeValid(*s, owner, GetCurrentProcessId(), nonce) ||
      s->window != reinterpret_cast<uintptr_t>(window)) {
    if (s)
      UnmapViewOfFile(s);
    CloseHandle(map);
    return;
  }
  if (ipc) {
    const bool sameSession = mapping && ipc->owner == owner &&
                             ipc->nonce == nonce && ipc->window == s->window;
    if (sameSession && bridgeRead(ipc->run) && bridgeRead(ipc->hookReady)) {
      UnmapViewOfFile(s);
      CloseHandle(map);
      return;
    }
    // The DLL stays pinned after the first attach. A new Navigator mapping
    // must replace a finished or abandoned session instead of ignoring init.
    finish();
    if (ipc) {
      UnmapViewOfFile(s);
      CloseHandle(map);
      return;
    }
  }
  recordSignatures(s);
  if (!bridgeRead(s->attachSig)) {
    InterlockedExchange(&s->fault, 4);
    InterlockedExchange(&s->winError, ERROR_INVALID_DATA);
    UnmapViewOfFile(s);
    CloseHandle(map);
    return;
  }
  ipc = s;
  mapping = map;
  targetWindow = window;
  inputThread = GetCurrentThreadId();
  ownerProcess = OpenProcess(SYNCHRONIZE, FALSE, owner);
  RECT rect{};
  DWORD fg = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &fg);
  telemetry();
  harvestOnly = bridgeRead(ipc->harvestOnly) != 0;
  if (!ownerProcess || (!harvestOnly && fg == GetCurrentProcessId()) ||
      (!harvestOnly && IsIconic(window)) || !GetClientRect(window, &rect) ||
      (!harvestOnly &&
       (bridgeRead(ipc->mouseMode) != 0 ||
        (bridgeRead(ipc->controlBits) & 0x13) || value(0xb41834) != 0))) {
    InterlockedExchange(&ipc->fault, 4);
    finish();
    return;
  }
  // Pin the module: callbacks must never point into an unloaded DLL, including
  // during a stalled window or a crashed controller. Dormant after cleanup.
  HMODULE pinned;
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                              GET_MODULE_HANDLE_EX_FLAG_PIN,
                          reinterpret_cast<LPCWSTR>(&initialize), &pinned)) {
    InterlockedExchange(&ipc->fault, 4);
    finish();
    return;
  }
  center = {rect.right / 2, rect.bottom / 2};
  cursor = center;
  ClientToScreen(window, &cursor);
  downUp = downDescend = downBack = false;
  downW = downRight = downInteract = releasing = false;
  camera = {};
  lastMouse = lastInteractPulse = lastHarvestSeq = lastAttackSeq =
      lastRecoverSeq = 0;
  harvestOnly = bridgeRead(ipc->harvestOnly) != 0;
  interactVk = 'G';
  // Harvest-only attachment leaves cursor and key pointers untouched so
  // PostMessage movement can keep running. The mouse bridge still substitutes
  // them and restores the saved pointers on stop.
  if (!harvestOnly) {
    for (auto &slot : slots)
      if (!exchange(slot, true)) {
        InterlockedExchange(&ipc->fault, 4);
        finish();
        return;
      }
  }
  if (bridgeRead(ipc->pathDrawWanted))
    pathdraw::requestDiscover(ipc, window);
  else
    pathdraw::setStatus(ipc, 0, "in-game path off");
  timer = SetTimer(nullptr, 0, 12, timerProc);
  if (!timer) {
    InterlockedExchange(&ipc->fault, 4);
    finish();
    return;
  }
  InterlockedExchange(&ipc->attachIpc, 1);
  InterlockedExchange(&ipc->hookReady, 1);
  InterlockedExchange(&ipc->status, 1);
}
} // namespace
extern "C" __declspec(dllexport) LRESULT CALLBACK InputHook(int code, WPARAM wp,
                                                            LPARAM lp) {
  if (code >= 0 && wp == PM_REMOVE) {
    auto msg = reinterpret_cast<MSG *>(lp);
    static UINT initMessage = RegisterWindowMessageW(BridgeMessage);
    if (msg->message == initMessage) {
      initialize(DWORD(msg->wParam), DWORD(msg->lParam), msg->hwnd);
      msg->message = WM_NULL;
    } else if (ipc && !bridgeRead(ipc->harvestOnly) &&
               msg->hwnd == targetWindow &&
               ((msg->message >= WM_KEYFIRST && msg->message <= WM_KEYLAST) ||
                (msg->message >= WM_MOUSEFIRST &&
                 msg->message <= WM_MOUSELAST))) {
      msg->message = WM_NULL;
    }
  }
  return CallNextHookEx(nullptr, code, wp, lp);
}
