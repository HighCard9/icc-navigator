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
#include "navigation.h"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <unordered_set>

// Independently implemented, read-only 12340 object-manager walk.
// Addresses are relative to the stock image base (0x400000).
struct ClientState {
  bool valid = false;
  Position position{};
  float facing = 0;
  uint32_t health = 0, maxHealth = 0, level = 0;
  uint64_t guid = 0, transportGuid = 0;
  uint32_t castingSpellId = 0, channelSpellId = 0, unitFlags = 0,
           mountDisplayId = 0, movementFlags = 0;
  float pitch = 0;
  int mapId = -1;
  bool mapIdValid = false, gatherValid = false, inCombat = false,
       mounted = false, lootReadable = false, lootOpen = false;
  bool flying = false, canFly = false, falling = false, swimming = false,
       ascending = false, descending = false, movementValid = false;
  bool skillsReadable = false;
  int herbalism = 0, mining = 0, skinning = 0;
  uint64_t targetGuid = 0;
  bool targetReadable = false;
  bool ghostReadable = false, ghost = false;
  std::string message = "Waiting for an in-world character.";
};
inline bool supportedClientMapId(int id) {
  return id == 0 || id == 1 || id == 530 || id == 571 || id == 631;
}
using MemoryRead = std::function<bool(uint32_t, void *, size_t)>;
static_assert(sizeof(Position) == 12,
              "Client position must contain exactly three floats");
inline bool pointerOK(uint32_t p) {
  return p >= 0x10000 && p < 0xffff0000 && (p & 3) == 0;
}
inline ClientState readClientState(const MemoryRead &read, uint32_t imageBase,
                                   uint32_t &cachedPlayer) {
  ClientState s;
  auto get = [&](uint32_t a, auto &v) { return read(a, &v, sizeof(v)); };
  uint32_t connection = 0, manager = 0, object = 0;
  if (!get(imageBase + 0x879ce0, connection) || !pointerOK(connection) ||
      !get(connection + 0x2ed0, manager) || !pointerOK(manager) ||
      !get(manager + 0xc0, s.guid) || !s.guid) {
    cachedPlayer = 0;
    return s;
  }
  uint64_t checkGuid = 0;
  uint32_t type = 0;
  if (pointerOK(cachedPlayer) && get(cachedPlayer + 0x30, checkGuid) &&
      checkGuid == s.guid && get(cachedPlayer + 0x14, type) && type == 4)
    object = cachedPlayer;
  else {
    if (!get(manager + 0xac, object))
      object = 0;
    std::unordered_set<uint32_t> visited;
    bool found = false;
    const auto walkDeadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(40);
    for (int n = 0; pointerOK(object) && n < 5000; ++n) {
      if (std::chrono::steady_clock::now() >= walkDeadline)
        break;
      if (!visited.insert(object).second)
        break;
      if (!get(object + 0x30, checkGuid) || !get(object + 0x14, type))
        break;
      if (checkGuid == s.guid && type == 4) {
        found = true;
        break;
      }
      uint32_t next = 0;
      if (!get(object + 0x3c, next))
        break;
      object = next;
    }
    if (!found) {
      cachedPlayer = 0;
      s.message =
          "Character object unavailable; loading or unsupported memory layout.";
      return s;
    }
  }
  uint32_t fields = 0;
  if (!get(object + 0x790, s.transportGuid) ||
      !get(object + 0x798, s.position) || !get(object + 0x7a8, s.facing) ||
      !get(object + 8, fields) || !pointerOK(fields) ||
      !get(fields + 0x60, s.health) || !get(fields + 0x80, s.maxHealth) ||
      !get(fields + 0xd8, s.level)) {
    cachedPlayer = 0;
    s.message = "A character memory read failed.";
    return s;
  }
  uint64_t finalGuid = 0;
  uint32_t finalConnection = 0, finalManager = 0;
  bool stable = get(imageBase + 0x879ce0, finalConnection) &&
                finalConnection == connection &&
                get(connection + 0x2ed0, finalManager) &&
                finalManager == manager && get(manager + 0xc0, finalGuid) &&
                finalGuid == s.guid;
  auto p = s.position;
  if (!stable || !std::isfinite(p.x) || !std::isfinite(p.y) ||
      !std::isfinite(p.z) || std::abs(p.x) > 50000 || std::abs(p.y) > 50000 ||
      std::abs(p.z) > 50000 || !std::isfinite(s.facing) || s.facing < 0 ||
      s.facing > 6.284f || s.maxHealth == 0 || s.health > s.maxHealth ||
      s.level < 1 || s.level > 80) {
    cachedPlayer = 0;
    s.message =
        "Character values failed validation; no live start is available.";
    return s;
  }
  // 12340 CMovement sits at unit+0x788. Pitch is +0x7AC, flags +0x7CC.
  // Optional: a failed read never invalidates walking or gathering.
  float pitch = 0;
  uint32_t movementFlags = 0;
  if (get(object + 0x7ac, pitch) && std::isfinite(pitch) &&
      std::abs(pitch) <= 1.7f && get(object + 0x7cc, movementFlags)) {
    s.pitch = pitch;
    s.movementFlags = movementFlags;
    s.falling = (movementFlags & 0x00001000u) != 0;
    s.swimming = (movementFlags & 0x00200000u) != 0;
    s.ascending = (movementFlags & 0x00400000u) != 0;
    s.descending = (movementFlags & 0x00800000u) != 0;
    s.canFly = (movementFlags & 0x01000000u) != 0;
    s.flying = (movementFlags & 0x02000000u) != 0;
    s.movementValid = true;
  }
  uint64_t finalTransport = 0;
  if (!get(object + 0x790, finalTransport) ||
      finalTransport != s.transportGuid) {
    cachedPlayer = 0;
    s.message = "Transport changed during position read; waiting for stable "
                "ground position.";
    return s;
  }
  // 0x798 is relative to the transport when +0x790 is nonzero. Verified
  // in 12340: unit CMovement base +0x788; 4F4230/4F42A0 test base+8/+C.
  if (s.transportGuid) {
    cachedPlayer = object;
    s.message = "On a vehicle/transport (possibly Bone Spike). Free the "
                "character or exit it, then retry.";
    return s;
  }
  // Optional gather telemetry. Missing reads never invalidate movement.
  // Build 12340 PLAYER_FLAGS = OBJECT_END + 0x8e + 2 (32-bit fields).
  uint32_t playerFlags = 0;
  s.ghostReadable = get(fields + 0x258, playerFlags);
  s.ghost = s.ghostReadable && (playerFlags & 0x10u);
  uint32_t casting = 0, channel = 0, flags = 0, mount = 0, mapId = 0;
  if (get(object + 0xa6c, casting) && get(object + 0xa80, channel) &&
      get(fields + 0xec, flags) && get(fields + 0x114, mount) &&
      casting < 1000000 && channel < 1000000) {
    s.castingSpellId = casting;
    s.channelSpellId = channel;
    s.unitFlags = flags;
    s.mountDisplayId = mount;
    s.inCombat = (flags & 0x80000) != 0;
    s.mounted = mount != 0;
    s.gatherValid = true;
  }
  // PLAYER_SKILL_INFO_1_1 is private to the local player. A failed read leaves
  // gathering filtered by the GUI toggles only.
  uint32_t skillBlock[128 * 3]{};
  bool skillsOk = true;
  for (int i = 0; i < 128 * 3 && skillsOk; ++i)
    skillsOk = get(fields + 0x9f0 + uint32_t(i) * 4, skillBlock[i]);
  if (skillsOk) {
    s.skillsReadable = true;
    for (int i = 0; i < 128; ++i) {
      const uint32_t id = skillBlock[i * 3] & 0xffffu;
      const int value = int(skillBlock[i * 3 + 1] & 0xffffu);
      if (id == 182)
        s.herbalism = value;
      else if (id == 186)
        s.mining = value;
      else if (id == 393)
        s.skinning = value;
    }
  }
  if (get(manager + 0xcc, mapId) && supportedClientMapId(int(mapId))) {
    s.mapId = int(mapId);
    s.mapIdValid = true;
  } else if (get(imageBase + 0x6b63bc, mapId) &&
             supportedClientMapId(int(mapId))) {
    // Fallback: stock 12340 MapID global at 0xAB63BC.
    s.mapId = int(mapId);
    s.mapIdValid = true;
  }
  uint32_t loot = 0;
  // 12340 loot window pointer at 0xBFA8D8. Unreadable values use timeout.
  if (get(imageBase + 0x7fa8d8, loot)) {
    s.lootReadable = true;
    s.lootOpen = loot != 0;
  }
  // 12340 CGGameUI::m_lockedTarget at 0xBD07B0.
  uint64_t currentTarget = 0;
  if (get(imageBase + 0x7d07b0, currentTarget)) {
    s.targetGuid = currentTarget;
    s.targetReadable = true;
  }
  s.valid = true;
  s.message = "Live position and health";
  cachedPlayer = object;
  return s;
}
