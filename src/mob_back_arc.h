#pragma once
#include <cmath>
#include <cstdint>

// Ground-plane rear arc behind a 12340 unit. Facing 0 looks along +X and
// increases toward +Y. The back side is facing + pi.
struct MobBackVec3 {
  float x = 0, y = 0, z = 0;
};

struct MobBackArc {
  float rearFacing = 0;
  float startAngle = 0;
  float endAngle = 0;
  float spanRadians = 0;
  float innerRadius = 0;
  float outerRadius = 0;
};

struct MobBackUnit {
  uint64_t guid = 0;
  uint32_t type = 0;
  uint32_t health = 0;
  uint32_t faction = 0;
  uint32_t npcFlags = 0;
  uint32_t dynamicFlags = 0;
  uint64_t summonedBy = 0;
  MobBackVec3 position{};
  float facing = 0;
  float combatReach = 0;
  float boundingRadius = 0;
  bool positioned = false;
  bool unitMetaValid = false;
};

inline constexpr float kMobBackPi = 3.14159265358979323846f;
inline constexpr float kMobBackTwoPi = 6.28318530717958647692f;
inline constexpr float kMobBackDefaultArcDegrees = 160.f;
inline constexpr float kMobBackMinArcDegrees = 90.f;
inline constexpr float kMobBackMaxArcDegrees = 180.f;
inline constexpr float kMobBackDefaultRangeYards = 40.f;
inline constexpr float kMobBackMinRangeYards = 8.f;
inline constexpr float kMobBackMaxRangeYards = 80.f;
inline constexpr int kMobBackMaxSegments = 24;
inline constexpr int kMobBackMaxMobs = 48;

inline bool mobBackFinite(float v) { return std::isfinite(v); }

inline float wrapAngle(float radians) {
  if (!mobBackFinite(radians))
    return 0.f;
  float wrapped = std::fmod(radians, kMobBackTwoPi);
  if (wrapped < 0.f)
    wrapped += kMobBackTwoPi;
  if (wrapped >= kMobBackTwoPi)
    wrapped -= kMobBackTwoPi;
  return wrapped;
}

inline float clampArcDegrees(float degrees) {
  if (!mobBackFinite(degrees))
    return kMobBackDefaultArcDegrees;
  if (degrees < kMobBackMinArcDegrees)
    return kMobBackMinArcDegrees;
  if (degrees > kMobBackMaxArcDegrees)
    return kMobBackMaxArcDegrees;
  return degrees;
}

inline float clampRangeYards(float yards) {
  if (!mobBackFinite(yards))
    return kMobBackDefaultRangeYards;
  if (yards < kMobBackMinRangeYards)
    return kMobBackMinRangeYards;
  if (yards > kMobBackMaxRangeYards)
    return kMobBackMaxRangeYards;
  return yards;
}

inline float rearFacing(float facing) { return wrapAngle(facing + kMobBackPi); }

inline float meleeOuterRadius(float combatReach, float boundingRadius) {
  const float reach =
      (mobBackFinite(combatReach) && combatReach > 0.2f && combatReach < 50.f)
          ? combatReach
          : 1.5f;
  const float bound = (mobBackFinite(boundingRadius) && boundingRadius > 0.15f &&
                       boundingRadius < 30.f)
                          ? boundingRadius
                          : reach * 0.5f;
  const float outer = reach + 2.0f;
  const float sized = outer < bound + 1.25f ? bound + 1.25f : outer;
  if (sized < 3.5f)
    return 3.5f;
  if (sized > 8.5f)
    return 8.5f;
  return sized;
}

inline float meleeInnerRadius(float combatReach, float boundingRadius,
                              float outerRadius) {
  const float reach =
      (mobBackFinite(combatReach) && combatReach > 0.2f && combatReach < 50.f)
          ? combatReach
          : 1.5f;
  float inner = (mobBackFinite(boundingRadius) && boundingRadius > 0.15f &&
                 boundingRadius < 30.f)
                    ? boundingRadius
                    : reach * 0.45f;
  if (inner < 0.55f)
    inner = 0.55f;
  if (inner > outerRadius - 0.8f)
    inner = outerRadius - 0.8f;
  if (inner < 0.4f)
    inner = 0.4f;
  return inner;
}

inline MobBackArc makeRearArc(float facing, float combatReach,
                              float boundingRadius, float arcDegrees) {
  MobBackArc arc;
  const float span = clampArcDegrees(arcDegrees) * (kMobBackPi / 180.f);
  arc.rearFacing = rearFacing(facing);
  arc.spanRadians = span;
  arc.startAngle = arc.rearFacing - span * 0.5f;
  arc.endAngle = arc.rearFacing + span * 0.5f;
  arc.outerRadius = meleeOuterRadius(combatReach, boundingRadius);
  arc.innerRadius =
      meleeInnerRadius(combatReach, boundingRadius, arc.outerRadius);
  return arc;
}

inline MobBackVec3 pointOnArc(MobBackVec3 origin, float angle, float radius,
                              float zLift = 0.08f) {
  MobBackVec3 p;
  p.x = origin.x + std::cos(angle) * radius;
  p.y = origin.y + std::sin(angle) * radius;
  p.z = origin.z + zLift;
  return p;
}

inline int arcSegmentCount(float spanRadians) {
  int segments = int(std::ceil(spanRadians / (kMobBackPi / 18.f)));
  if (segments < 8)
    segments = 8;
  if (segments > kMobBackMaxSegments)
    segments = kMobBackMaxSegments;
  return segments;
}

inline bool unitAliveForOverlay(const MobBackUnit &unit) {
  return unit.unitMetaValid && unit.health > 0 &&
         !(unit.dynamicFlags & 0x0020);
}

inline bool hostileOrNeutralMob(const MobBackUnit &unit, uint32_t playerFaction,
                                bool playerFactionValid, uint64_t playerGuid) {
  if (unit.type != 3 || !unit.positioned || !unitAliveForOverlay(unit))
    return false;
  if (unit.guid == 0 || unit.guid == playerGuid)
    return false;
  if (unit.summonedBy && unit.summonedBy == playerGuid)
    return false;
  if (unit.npcFlags)
    return false;
  if ((unit.dynamicFlags & 0x0004) && !(unit.dynamicFlags & 0x0008))
    return false;
  if (!playerFactionValid || !unit.faction || unit.faction == playerFaction)
    return false;
  if (!mobBackFinite(unit.facing) || unit.facing < 0.f || unit.facing > 6.284f)
    return false;
  if (!mobBackFinite(unit.position.x) || !mobBackFinite(unit.position.y) ||
      !mobBackFinite(unit.position.z))
    return false;
  return true;
}

inline float mobBackDistanceSquared(MobBackVec3 a, MobBackVec3 b) {
  const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
  return dx * dx + dy * dy + dz * dz;
}

inline bool shouldHighlightMob(const MobBackUnit &unit, uint32_t playerFaction,
                               bool playerFactionValid, uint64_t playerGuid,
                               MobBackVec3 playerPosition, uint64_t targetGuid,
                               bool targetOnly, float rangeYards) {
  if (!hostileOrNeutralMob(unit, playerFaction, playerFactionValid, playerGuid))
    return false;
  if (targetOnly && (!targetGuid || unit.guid != targetGuid))
    return false;
  const float range = clampRangeYards(rangeYards);
  return mobBackDistanceSquared(unit.position, playerPosition) <= range * range;
}
