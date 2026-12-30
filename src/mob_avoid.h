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
#include "nearby_objects.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

inline float aggroRadiusYards(int playerLevel, int mobLevel) {
  const float raw = 20.f + float(mobLevel - playerLevel);
  return std::max(5.f, std::min(45.f, raw));
}

inline bool tappedByOther(uint32_t dynamicFlags) {
  return (dynamicFlags & 0x0004) && !(dynamicFlags & 0x0008);
}

inline bool unitAlive(const NearbyObject &o) {
  return o.unitMetaValid && o.health > 0 && !(o.dynamicFlags & 0x0020);
}

// Hostile or neutral: a different faction from the player, alive, not a
// service NPC, and not tapped by someone else.
inline bool avoidableMob(const NearbyObject &o, uint32_t playerFaction,
                         bool playerFactionValid, uint64_t playerGuid) {
  if (o.type != 3 || !o.positioned || !unitAlive(o))
    return false;
  if (o.coldflame() || o.entry == 36612)
    return false;
  if (o.summonedBy && o.summonedBy == playerGuid)
    return false;
  if (o.npcFlags)
    return false;
  if (tappedByOther(o.dynamicFlags))
    return false;
  if (!playerFactionValid || !o.faction || o.faction == playerFaction)
    return false;
  return true;
}

inline bool skinnableCorpse(const NearbyObject &o) {
  if (o.type != 3 || !o.positioned || !o.unitMetaValid)
    return false;
  if (!(o.unitFlags & 0x04000000))
    return false;
  if (tappedByOther(o.dynamicFlags))
    return false;
  return o.health == 0 || (o.dynamicFlags & 0x0020);
}

inline float segmentDistance2d(Position a, Position b, Position p) {
  const float dx = b.x - a.x, dy = b.y - a.y;
  const float len2 = dx * dx + dy * dy;
  float t = 0.f;
  if (len2 > 1e-4f)
    t = std::max(0.f, std::min(1.f, ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2));
  const float qx = a.x + dx * t, qy = a.y + dy * t;
  return std::hypot(p.x - qx, p.y - qy);
}

inline bool pathHitsMob(const std::vector<Position> &points, const MobThreat &mob) {
  if (points.size() < 2)
    return false;
  for (size_t i = 1; i < points.size(); ++i) {
    if (std::fabs(points[i].z - mob.position.z) > 12.f &&
        std::fabs(points[i - 1].z - mob.position.z) > 12.f)
      continue;
    if (segmentDistance2d(points[i - 1], points[i], mob.position) <= mob.radius)
      return true;
  }
  return false;
}

inline int countMobHits(const std::vector<Position> &points,
                        const std::vector<MobThreat> &mobs) {
  int hits = 0;
  for (const auto &mob : mobs)
    if (pathHitsMob(points, mob))
      ++hits;
  return hits;
}

inline std::vector<MobThreat> collectMobThreats(const NearbySnapshot &scan,
                                                int playerLevel,
                                                uint64_t playerGuid) {
  std::vector<MobThreat> mobs;
  if (!scan.valid)
    return mobs;
  for (const auto &o : scan.objects) {
    if (!avoidableMob(o, scan.playerFaction, scan.playerFactionValid, playerGuid))
      continue;
    MobThreat mob;
    mob.guid = o.guid;
    mob.position = o.position;
    mob.level = int(o.level);
    mob.radius = aggroRadiusYards(playerLevel, int(o.level));
    mobs.push_back(mob);
  }
  return mobs;
}

inline bool mobDetourAcceptable(float directYards, float detourYards) {
  if (directYards <= 0.1f || detourYards <= 0.1f)
    return false;
  const float limit = std::max(directYards * 1.6f, directYards + 60.f);
  return detourYards <= limit + 0.05f;
}
