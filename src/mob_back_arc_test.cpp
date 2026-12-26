#include "mob_back_arc.h"
#include "mob_back_project.h"
#include <cassert>
#include <cmath>
#include <iostream>

static bool nearly(float a, float b, float eps = 0.001f) {
  return std::fabs(a - b) <= eps;
}

static MobBackCamera lookPlusX() {
  MobBackCamera cam;
  cam.valid = true;
  cam.pos[0] = cam.pos[1] = cam.pos[2] = 0;
  cam.mat[0] = 1;
  cam.mat[4] = 1;
  cam.mat[8] = 1;
  cam.nearClip = 0.2f;
  cam.farClip = 1000.f;
  cam.fov = 1.570796327f;
  return cam;
}

static MobBackUnit mobAt(uint64_t guid, MobBackVec3 p, float facing,
                         uint32_t faction = 14) {
  MobBackUnit u;
  u.guid = guid;
  u.type = 3;
  u.health = 100;
  u.faction = faction;
  u.position = p;
  u.facing = facing;
  u.combatReach = 1.5f;
  u.boundingRadius = 0.6f;
  u.positioned = true;
  u.unitMetaValid = true;
  return u;
}

int main() {
  assert(nearly(wrapAngle(0.f), 0.f));
  assert(nearly(wrapAngle(kMobBackTwoPi), 0.f));
  assert(nearly(wrapAngle(-0.25f), kMobBackTwoPi - 0.25f));
  assert(nearly(wrapAngle(kMobBackTwoPi + 0.4f), 0.4f));
  assert(nearly(wrapAngle(6.2f + kMobBackPi), wrapAngle(6.2f + kMobBackPi)));

  assert(nearly(rearFacing(0.f), kMobBackPi));
  assert(nearly(rearFacing(kMobBackPi), 0.f) ||
         nearly(rearFacing(kMobBackPi), kMobBackTwoPi));
  assert(nearly(rearFacing(6.2f), wrapAngle(6.2f + kMobBackPi)));
  assert(rearFacing(6.2f) >= 0.f && rearFacing(6.2f) < kMobBackTwoPi);

  const MobBackArc half = makeRearArc(0.f, 1.5f, 0.6f, 180.f);
  assert(nearly(half.rearFacing, kMobBackPi));
  assert(nearly(half.spanRadians, kMobBackPi));
  assert(nearly(wrapAngle(half.startAngle), kMobBackPi * 0.5f));
  assert(nearly(wrapAngle(half.endAngle), kMobBackPi * 1.5f));
  assert(half.outerRadius > half.innerRadius);
  assert(half.innerRadius >= 0.4f);

  const MobBackArc melee = makeRearArc(0.f, 1.5f, 0.6f, 160.f);
  const float halfSpan = melee.spanRadians * 0.5f;
  assert(nearly(melee.startAngle, kMobBackPi - halfSpan));
  assert(nearly(melee.endAngle, kMobBackPi + halfSpan));
  const MobBackVec3 origin{10.f, 20.f, 30.f};
  const MobBackVec3 rear = pointOnArc(origin, melee.rearFacing, melee.outerRadius);
  assert(nearly(rear.x, origin.x - melee.outerRadius));
  assert(nearly(rear.y, origin.y));
  const MobBackVec3 start =
      pointOnArc(origin, melee.startAngle, melee.outerRadius);
  const MobBackVec3 end = pointOnArc(origin, melee.endAngle, melee.outerRadius);
  assert(start.y > origin.y);
  assert(end.y < origin.y);

  const MobBackArc wrapped = makeRearArc(0.2f, 2.f, 0.8f, 160.f);
  assert(wrapped.startAngle < 0.f || wrapped.endAngle > kMobBackTwoPi ||
         (wrapped.startAngle >= 0.f && wrapped.endAngle <= kMobBackTwoPi + 1.f));
  const MobBackVec3 wrappedRear =
      pointOnArc({0, 0, 0}, wrapped.rearFacing, wrapped.outerRadius);
  const float expected = wrapAngle(0.2f + kMobBackPi);
  assert(nearly(wrappedRear.x, std::cos(expected) * wrapped.outerRadius, 0.002f));
  assert(nearly(wrappedRear.y, std::sin(expected) * wrapped.outerRadius, 0.002f));

  assert(clampArcDegrees(40.f) == kMobBackMinArcDegrees);
  assert(clampArcDegrees(200.f) == kMobBackMaxArcDegrees);
  assert(clampRangeYards(2.f) == kMobBackMinRangeYards);
  assert(clampRangeYards(120.f) == kMobBackMaxRangeYards);

  const uint32_t playerFaction = 1;
  const uint64_t playerGuid = 99;
  const MobBackVec3 playerPos{0, 0, 0};
  auto hostile = mobAt(7, {10, 0, 0}, 0.f, 14);
  assert(shouldHighlightMob(hostile, playerFaction, true, playerGuid, playerPos,
                            0, false, 40.f));
  auto friendly = hostile;
  friendly.faction = playerFaction;
  assert(!shouldHighlightMob(friendly, playerFaction, true, playerGuid, playerPos,
                             0, false, 40.f));
  auto dead = hostile;
  dead.health = 0;
  assert(!shouldHighlightMob(dead, playerFaction, true, playerGuid, playerPos, 0,
                             false, 40.f));
  auto vendor = hostile;
  vendor.npcFlags = 1;
  assert(!shouldHighlightMob(vendor, playerFaction, true, playerGuid, playerPos,
                             0, false, 40.f));
  auto farMob = mobAt(8, {70, 0, 0}, 1.f, 16);
  assert(!shouldHighlightMob(farMob, playerFaction, true, playerGuid, playerPos,
                             0, false, 40.f));
  assert(shouldHighlightMob(farMob, playerFaction, true, playerGuid, playerPos, 0,
                            false, 80.f));
  assert(!shouldHighlightMob(hostile, playerFaction, true, playerGuid, playerPos,
                             3, true, 40.f));
  assert(shouldHighlightMob(hostile, playerFaction, true, playerGuid, playerPos,
                            7, true, 40.f));
  auto missingFaction = hostile;
  missingFaction.faction = 0;
  assert(!hostileOrNeutralMob(missingFaction, playerFaction, true, playerGuid));
  assert(!shouldHighlightMob(hostile, playerFaction, false, playerGuid, playerPos,
                             0, false, 40.f));

  auto cam = lookPlusX();
  assert(mobBackCameraValid(cam));
  float sx = 0, sy = 0, depth = 0;
  assert(worldToScreenRaw(cam, {10, 0, 0}, 1920, 1080, sx, sy, depth));
  assert(nearly(sx, 960.f, 0.05f) && nearly(sy, 540.f, 0.05f));
  assert(!worldToScreenRaw(cam, {-4, 0, 0}, 1920, 1080, sx, sy, depth));

  MobBackVec3 clipA{}, clipB{};
  assert(!clipSegmentNearCamera(cam, {-2, 0, 0}, {-1, 1, 0}, clipA, clipB));
  assert(clipSegmentNearCamera(cam, {4, 0, 0}, {8, 1, 0}, clipA, clipB));
  assert(clipSegmentNearCamera(cam, {-1, 0, 0}, {5, 0, 0}, clipA, clipB));
  assert(mobBackDepth(cam, clipA) > cam.nearClip);
  assert(mobBackDepth(cam, clipB) > cam.nearClip);
  assert(clipA.x > 0.f);

  MobBackVec3 tri[3] = {{-1, -1, 0}, {6, -1, 0}, {6, 1, 0}};
  MobBackVec3 clipped[4]{};
  const int n = clipTriangleNearCamera(cam, tri, clipped);
  assert(n >= 3);
  for (int i = 0; i < n; ++i)
    assert(mobBackDepth(cam, clipped[i]) > cam.nearClip);

  MobBackVec3 behind[3] = {{-3, -1, 0}, {-2, 1, 0}, {-4, 0, 1}};
  assert(clipTriangleNearCamera(cam, behind, clipped) == 0);

  std::cout << "PASS: rear-arc facing, wrapped endpoints, melee sizing, "
               "hostile/neutral filtering, target-only, and near-camera clip\n";
  return 0;
}
