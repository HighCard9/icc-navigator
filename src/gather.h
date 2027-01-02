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
#include "client_state.h"
#include "flight.h"
#include "recovery_policy.h"
#include "gather_nodes.h"
#include "storm_peaks.h"
#include "harvest_bridge.h"
#include "mob_avoid.h"
#include "nearby_objects.h"
#include "patrol_loop.h"
#include "routed_patrol.h"
#include <cmath>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

enum class GatherPhase {
  Idle,
  Patrol,
  GoToNode,
  Dismount,
  Harvest,
  Remount,
  Rejoin,
  Combat,
  Stuck,
  Takeoff,
  Descend
};

inline bool gatherStationaryPhase(GatherPhase phase) {
  return phase == GatherPhase::Harvest || phase == GatherPhase::Dismount ||
         phase == GatherPhase::Remount || phase == GatherPhase::Combat;
}

inline const char *gatherPhaseName(GatherPhase phase) {
  switch (phase) {
  case GatherPhase::Patrol:
    return "Patrol";
  case GatherPhase::GoToNode:
    return "GoToNode";
  case GatherPhase::Dismount:
    return "Dismount";
  case GatherPhase::Harvest:
    return "Harvest";
  case GatherPhase::Remount:
    return "Remount";
  case GatherPhase::Rejoin:
    return "Rejoin";
  case GatherPhase::Combat:
    return "Combat";
  case GatherPhase::Stuck:
    return "Stuck";
  case GatherPhase::Takeoff:
    return "Takeoff";
  case GatherPhase::Descend:
    return "Descend";
  default:
    return "Idle";
  }
}

struct GatherNode {
  uint64_t guid = 0;
  uint32_t entry = 0;
  NodeKind kind = NodeKind::None;
  Position position{};
  const char *name = "";
};

struct GatherObservation {
  ClientState player;
  NearbySnapshot scan;
  bool harvestStopped = false;
  bool swimming = false;
  bool falling = false;
  bool flying = false;
  float pitch = 0;
  int dllHarvestResult = HarvestIdle;
  uint64_t dllHarvestGuid = 0;
  uint64_t defenseGuid = 0;
  bool rangedDefense = false;
  int selectedMapId = -1;
};

struct GatherCommand {
  bool recheckingNode = false;
  const char *approachExit = nullptr;
  bool rejoinChanged = false;
  GatherPhase phase = GatherPhase::Idle;
  bool moving = false, faceNode = false, interact = false, arrivedHold = false;
  bool mount = false, attack = false;
  bool flying = false, ascend = false, descend = false, back = false;
  uint64_t attackGuid = 0;
  Position goal{};
  Position face{};
  int interactAttempt = 0;
  std::string status;
  std::string stopReason;
};

using GatherRouteFn = std::function<RouteResult(Position, Position)>;
using GatherPickFn = std::function<bool(Position, Position &)>;
using GatherUndergroundFn = std::function<bool(Position)>;

inline GameObjectView asGameObject(const NearbyObject &o) {
  GameObjectView v;
  v.type = o.type;
  v.entry = o.entry;
  v.displayId = o.displayId;
  v.flags = o.flags;
  v.dynamicFlags = o.dynamicFlags;
  v.state = o.goState;
  v.goType = o.goType;
  v.guid = o.guid;
  v.transportGuid = o.transportGuid;
  v.position = o.position;
  v.positioned = o.positioned;
  return v;
}

inline std::vector<GatherNode>
collectHarvestNodes(const NearbySnapshot &scan, const GatherFilter &filter,
                    const GatherSkills &skills = {}, int map = -1) {
  std::vector<GatherNode> nodes;
  if (!scan.valid)
    return nodes;
  for (const auto &o : scan.objects) {
    if (stormPeaksExcludedNode(map,o.position.x,o.position.y,o.position.z))
      continue;
    if (o.type == 5) {
      const NodeKind kind = gameObjectKind(asGameObject(o), filter);
      if (kind == NodeKind::None)
        continue;
      if (!skillAllows(skills, kind, o.entry, 0))
        continue;
      auto info = lookupGatherNode(o.entry);
      const char *name = info.name && info.name[0] ? info.name : "Treasure chest";
      nodes.push_back({o.guid, o.entry, kind, o.position, name});
    } else if (o.type == 3 && filter.skinning && skinnableCorpse(o)) {
      if (!skillAllows(skills, NodeKind::Skin, o.entry, int(o.level)))
        continue;
      nodes.push_back({o.guid, o.entry, NodeKind::Skin, o.position, "Skinnable corpse"});
    }
  }
  return nodes;
}

inline std::vector<GatherNode>
collectHarvestNodes(const NearbySnapshot &scan, GatherProfession profession) {
  return collectHarvestNodes(scan, filterFromProfession(profession));
}

inline const GatherNode *findNode(const std::vector<GatherNode> &nodes,
                                  uint64_t guid) {
  for (const auto &n : nodes)
    if (n.guid == guid)
      return &n;
  return nullptr;
}

// Prefer the living unit whose current target is the player. If none is
// readable, fall back to the nearest hostile already in combat.
inline const NearbyObject *findAttackingMob(const NearbySnapshot &scan,
                                            uint64_t playerGuid,
                                            Position player) {
  const NearbyObject *bestTargeting = nullptr;
  const NearbyObject *bestCombat = nullptr;
  float bestTargetingDist = 1e9f, bestCombatDist = 1e9f;
  if (!scan.valid || !playerGuid)
    return nullptr;
  for (const auto &o : scan.objects) {
    if (o.type != 3 || !o.positioned || !unitAlive(o))
      continue;
    if (o.coldflame() || o.entry == 36612)
      continue;
    const float dist = gatherHorizontal(player, o.position);
    if (o.targetGuid && o.targetGuid == playerGuid) {
      if (dist < bestTargetingDist) {
        bestTargeting = &o;
        bestTargetingDist = dist;
      }
      continue;
    }
    if ((o.unitFlags & 0x80000) && dist <= 12.f && dist < bestCombatDist) {
      bestCombat = &o;
      bestCombatDist = dist;
    }
  }
  return bestTargeting ? bestTargeting : bestCombat;
}

// Approach a walkable point 2.0-3.0 yd from the node so the 3D interact
// check stays inside the DLL's 5.5 yd limit, including on slopes.
inline constexpr float kGatherArriveYards = 4.5f;
inline constexpr float kGatherHarvestYards = 5.5f;
inline constexpr float kGatherApproachArriveYards = 1.35f;
inline constexpr float kGatherScanHoldYards = 170.f;
inline constexpr float kGatherMeleeYards = 5.0f;
inline constexpr float kGatherCloseAggroYards = 10.0f;
inline constexpr float kGatherPlayerContestYards = 14.0f;

inline bool nodeContestedByPlayer(const NearbySnapshot &scan, Position node,
                                  uint64_t selfGuid,
                                  float yards = kGatherPlayerContestYards) {
  if (!scan.valid)
    return false;
  for (const auto &o : scan.objects) {
    if (o.type != 4 || !o.positioned || !o.guid || o.guid == selfGuid)
      continue;
    if (gatherHorizontal(o.position, node) <= yards)
      return true;
  }
  return false;
}
inline constexpr float kGatherApproachMinYards = 1.8f;
inline constexpr float kGatherApproachMaxYards = 3.2f;
inline constexpr float kGatherApproachFallbackMinYards = 3.4f;
inline constexpr float kGatherApproachFallbackMaxYards = 4.6f;

// Outdoor gather walks should stay near the straight-line distance. The live
// Eastern Kingdoms run accepted a 627 yd centerline path for a 166 yd node.
inline bool gatherDetourAcceptable(float straightYards, float pathYards) {
  if (!std::isfinite(straightYards) || !std::isfinite(pathYards) ||
      straightYards < 0.f || pathYards < 0.f)
    return false;
  if (straightYards <= 12.f)
    return pathYards <= std::max(18.f, straightYards + 8.f);
  const float limit = std::max(straightYards * 2.2f, straightYards + 55.f);
  return pathYards <= limit + 0.05f;
}

inline bool gatherWithinHarvestRange(Position player, Position node) {
  return gatherDistance3d(player, node) <= kGatherArriveYards;
}

inline bool gatherAtNodeArrival(Position player, Position node,
                                Position approach) {
  (void)approach;
  return gatherDistance3d(player, node) <= kGatherArriveYards;
}

inline bool gatherNeedsNodeRoute(Position player, Position node,
                                 Position approach) {
  return !gatherAtNodeArrival(player, node, approach);
}

inline bool planApproachPoint(Position player, Position node, GatherPickFn pick,
                              Position &out) {
  float dx = player.x - node.x, dy = player.y - node.y;
  float dist = std::hypot(dx, dy);
  float base = dist > 0.2f ? std::atan2(dy, dx) : 0.f;
  const float turns[] = {0.f, 0.4f, -0.4f, 0.9f, -0.9f, 1.6f, -1.6f, 3.14f};
  auto tryRanges = [&](const float *ranges, int count, float minYards,
                       float maxYards) {
    for (int i = 0; i < count; ++i) {
      for (float turn : turns) {
        float a = base + turn;
        Position guess{node.x + ranges[i] * std::cos(a),
                       node.y + ranges[i] * std::sin(a), node.z};
        Position hit;
        if (pick && pick(guess, hit) &&
            gatherHorizontal(hit, node) >= minYards &&
            gatherHorizontal(hit, node) <= maxYards &&
            std::abs(hit.z - node.z) < 4.f) {
          out = hit;
          return true;
        }
      }
    }
    return false;
  };
  const float close[] = {2.5f, 2.2f, 2.8f, 2.0f, 3.0f};
  if (tryRanges(close, 5, kGatherApproachMinYards, kGatherApproachMaxYards))
    return true;
  // Closer ground was unwalkable. Fall back to the previous 3.5-4.5 yd ring.
  const float fallback[] = {4.0f, 3.6f, 4.4f, 3.5f, 4.5f};
  return tryRanges(fallback, 5, kGatherApproachFallbackMinYards,
                   kGatherApproachFallbackMaxYards);
}

class GatherController {
  GatherPhase phase_ = GatherPhase::Idle;
  GatherProfession profession_ = GatherProfession::Both;
  GatherFilter filter_ = filterFromProfession(GatherProfession::Both);
  GatherSkills skills_{};
  PatrolLoop loop_;
  float sProg_ = 0, scanRadius_ = 1000.f, hysteresis_ = 12.f;
  struct PassMark {
    Position pos{};
    uint64_t at = 0;
    int hits = 0;
  };
  std::vector<PassMark> passedMarks_;
  uint64_t targetGuid_ = 0;
  uint64_t missingSince_ = 0;
  uint64_t combatScanWait_ = 0;
  const NearbySnapshot *scan_ = nullptr;
  uint64_t selfGuid_ = 0;
  GatherNode target_{};
  Position approach_{};
  Position rejoinGoal_{};
  float rejoinS_ = 0;
  bool hasRejoinGoal_ = false;
  uint64_t rejoinProgressAt_=0;
  float rejoinBest_=1e9f;
  unsigned rejoinChanges_=0;
  uint64_t rejoinPlanAt_ = 0, lastNodeRouteAt_ = 0;
  int taps_ = 0, interactTries_ = 0, completedHarvests_ = 0;
  uint64_t scanAfter_ = 0;
  uint64_t phaseAt_ = 0, interactAt_ = 0, harvestStartAt_ = 0, lootAt_ = 0;
  uint64_t harvestProgressAt_ = 0;
  bool sawCast_ = false, sawLoot_ = false, waitingLoot_ = false;
  bool harvestAttempted_ = false;
  bool mountEnabled_ = false, sawMountCast_ = false;
  uint64_t mountAt_ = 0;
  int mountTries_ = 0;
  std::string travelStatus_;
  GatherPhase resumeAfterMount_ = GatherPhase::Rejoin;
  uint64_t travelMountRetryAt_ = 0;
  int travelMountFails_ = 0;
  bool travelRemount_ = false;
  bool flyingRoute_ = false;
  GatherUndergroundFn underground_;
  FlightController flight_;
  FlightSubState flightState_ = FlightSubState::Idle;
  float bestScore_ = 1e9f;
  std::unordered_map<uint64_t, uint64_t> skipped_;
  int stuckRecoveries_ = 0;
  std::string status_ = "Gathering idle.";
  static constexpr uint64_t kSkipTtlMs = 90000;
  static constexpr uint64_t kMountRetryMs = 1800;
  static constexpr uint64_t kDismountTimeoutMs = 4500;
  static constexpr uint64_t kRemountTimeoutMs = 6000;
  static constexpr uint64_t kMountedWaitMs = 4000;
  static constexpr uint64_t kAttackRetryMs = 1200;
  static constexpr uint64_t kHarvestRetryMs = 1800;
  static constexpr uint64_t kHarvestWatchdogMs = 14000;
  static constexpr uint64_t kTravelMountBackoffMs = 8000;
  static constexpr uint64_t kTravelMountFailBackoffMs = 20000;
  static constexpr float kTravelRemountNodeYards = 18.f;
  uint64_t attackAt_ = 0;
  uint64_t attackGuid_ = 0;
  bool stepCloser_ = false;
  uint64_t stepCloserAt_ = 0;
  Position stepCloserFrom_{};
  int stepCloserTries_ = 0;
  static constexpr uint64_t kStepCloserTimeoutMs = 4000;
  static constexpr uint64_t kStepCloserStuckMs = 1200;
  static constexpr int kStepCloserMaxTries = 4;

  void expireSkipped(uint64_t now) {
    for (auto it = skipped_.begin(); it != skipped_.end();) {
      if (now >= it->second && now - it->second >= kSkipTtlMs)
        it = skipped_.erase(it);
      else
        ++it;
    }
  }
  void skipNode(uint64_t guid, uint64_t now) {
    if (guid)
      skipped_[guid] = now;
  }
  bool isSkipped(uint64_t guid, uint64_t now) {
    expireSkipped(now);
    return skipped_.count(guid) != 0;
  }
  void advanceAlongLoop() {
    if (loop_.closed())
      sProg_ = loop_.wrap(sProg_ + 18.f);
  }

  void enter(GatherPhase phase, uint64_t now, const char *status) {
    missingSince_ = 0;
    if (phase == GatherPhase::Rejoin || phase_ == GatherPhase::Rejoin) {
      rejoinProgressAt_=0;rejoinBest_=1e9f;rejoinChanges_=0;
      hasRejoinGoal_ = false;
      rejoinPlanAt_ = 0;
    }
    phase_ = phase;
    phaseAt_ = now;
    status_ = status;
    if (phase == GatherPhase::Dismount || phase == GatherPhase::Remount) {
      mountAt_ = 0;
      mountTries_ = 0;
      sawMountCast_ = false;
    }
    if (phase != GatherPhase::Remount && phase != GatherPhase::Dismount &&
        phase != GatherPhase::Harvest && phase != GatherPhase::Combat)
      resumeAfterMount_ = phase;
    if (phase == GatherPhase::Combat) {
      combatScanWait_ = 0;
      attackAt_ = 0;
      attackGuid_ = 0;
      mountAt_ = 0;
      mountTries_ = 0;
      sawMountCast_ = false;
    }
    if (phase != GatherPhase::Harvest)
      clearStepCloser();
  }
  void clearStepCloser() {
    stepCloser_ = false;
    stepCloserAt_ = 0;
    stepCloserFrom_ = {};
    stepCloserTries_ = 0;
  }
  void beginStepCloser(uint64_t now, Position player) {
    if (!stepCloser_) {
      stepCloser_ = true;
      stepCloserAt_ = now;
      stepCloserFrom_ = player;
      ++stepCloserTries_;
    }
  }
  void resetHarvestFlags() {
    interactTries_ = 0;
    sawCast_ = sawLoot_ = waitingLoot_ = false;
    harvestAttempted_ = false;
    lootAt_ = harvestStartAt_ = harvestProgressAt_ = 0;
    interactAt_ = 0;
    clearStepCloser();
  }
  void noteHarvestProgress(uint64_t now) { harvestProgressAt_ = now; }
  bool flightReady(const GatherObservation &obs) const {
    return obs.player.mounted || obs.player.canFly || obs.player.flying ||
           obs.flying;
  }
  bool miningNeedsFormExit(const GatherObservation &obs) const {
    if (target_.kind != NodeKind::Vein || !obs.player.gatherValid)
      return false;
    return obs.player.mounted || obs.player.canFly || obs.player.flying ||
           obs.flying;
  }
  bool stillMountedOrMiningForm(const GatherObservation &obs) const {
    if (obs.player.mounted)
      return true;
    return target_.kind == NodeKind::Vein &&
           (obs.player.canFly || obs.player.flying || obs.flying);
  }
  bool wantsRemount(const GatherObservation &obs) const {
    if (!mountEnabled_ || !obs.player.gatherValid || obs.player.inCombat)
      return false;
    if (flyingRoute_)
      return !flightReady(obs);
    return !obs.player.mounted;
  }
  void leaveNodeForTravel(uint64_t now, const GatherObservation &obs,
                          const char *status) {
    skipNode(targetGuid_, now);
    targetGuid_ = 0;
    resetHarvestFlags();
    travelStatus_ = status;
    resumeAfterMount_ = GatherPhase::Rejoin;
    travelRemount_ = false;
    if (flyingRoute_)
      reanchorFlyingProgress(obs.player.position);
    if (wantsRemount(obs))
      enter(GatherPhase::Remount, now, "Remounting before travel.");
    else if (flyingRoute_)
      enter(GatherPhase::Takeoff, now, "Taking off to resume the flying loop.");
    else
      enter(GatherPhase::Rejoin, now, status);
  }
  bool travelCastingOrLooting(const GatherObservation &obs) const {
    return (obs.player.gatherValid &&
            (obs.player.castingSpellId || obs.player.channelSpellId)) ||
           (obs.player.lootReadable && obs.player.lootOpen);
  }
  bool shouldTravelRemount(const GatherObservation &obs, uint64_t now) const {
    if (!mountEnabled_ || !obs.player.gatherValid)
      return false;
    if (obs.player.inCombat)
      return false;
    if (flyingRoute_ ? flightReady(obs) : obs.player.mounted)
      return false;
    if (travelCastingOrLooting(obs) || obs.swimming)
      return false;
    if (!flyingRoute_ && obs.falling)
      return false;
    if (flyingRoute_ && (obs.flying || obs.player.flying))
      return false;
    if (travelMountRetryAt_ && now < travelMountRetryAt_)
      return false;
    if (phase_ == GatherPhase::GoToNode && targetGuid_ &&
        gatherHorizontal(obs.player.position, target_.position) <=
            kTravelRemountNodeYards)
      return false;
    return phase_ == GatherPhase::Patrol || phase_ == GatherPhase::Rejoin ||
           phase_ == GatherPhase::GoToNode;
  }
  void noteTravelMountFailure(uint64_t now) {
    ++travelMountFails_;
    const uint64_t wait = travelMountFails_ >= 2 ? kTravelMountFailBackoffMs
                                                 : kTravelMountBackoffMs;
    travelMountRetryAt_ = now + wait;
  }
  void resumeTravelAfterMount(uint64_t now, const char *status) {
    if (flyingRoute_) {
      enter(GatherPhase::Takeoff, now, "Taking off to resume the flying loop.");
      return;
    }
    if (resumeAfterMount_ == GatherPhase::GoToNode && targetGuid_)
      enter(GatherPhase::GoToNode, now, status);
    else if (resumeAfterMount_ == GatherPhase::Patrol)
      enter(GatherPhase::Patrol, now, status);
    else
      enter(GatherPhase::Rejoin, now, status);
  }
  bool airborne(const GatherObservation &obs) const {
    return obs.flying || obs.player.flying;
  }
  void arriveAtNode(uint64_t now, const GatherObservation &obs) {
    // Interact needs the character on the ground. Flight Form may stay up for
    // herbs, but hovering 2–3 yd above the node still counts as flying and
    // WoW will not harvest until touchdown.
    if (flyingRoute_ && airborne(obs))
      enter(GatherPhase::Descend, now, "Descending to land at the node.");
    else if (mountEnabled_ && obs.player.gatherValid && obs.player.mounted)
      enter(GatherPhase::Dismount, now, "Mounted at the node; dismounting.");
    else if (mountEnabled_ && miningNeedsFormExit(obs))
      enter(GatherPhase::Dismount, now,
            "Exiting Flight Form before mining the vein.");
    else
      enter(GatherPhase::Harvest, now, "Landed at the node; harvesting.");
  }
  float scoreNode(const GatherNode &node, Position player,
                  const GatherRouteFn &route) const {
    auto proj = loop_.project(node.position);
    float detour = gatherHorizontal(player, node.position);
    if (flyingRoute_) {
      detour = gatherDistance3d(player, node.position);
    } else if (route) {
      auto path = route(player, node.position);
      const float straight = gatherHorizontal(player, node.position);
      if (path.complete &&
          gatherDetourAcceptable(straight, path.distance > 0.1f
                                               ? path.distance
                                               : straight))
        detour = path.distance;
      else
        return 1e8f;
    }
    return detour + (proj.valid ? proj.dPerp : 0.f);
  }
  const GatherNode *chooseNode(const std::vector<GatherNode> &nodes,
                               Position player, const GatherRouteFn &route) {
    const GatherNode *best = nullptr;
    float bestScore = 1e9f;
    for (const auto &n : nodes) {
      if (skipped_.count(n.guid))
        continue;
      // Horizontal filter first so Detour route() is never called for nodes
      // outside the live object-manager scan window.
      if (gatherHorizontal(player, n.position) > scanRadius_)
        continue;
      if (flyingRoute_ && underground_ && underground_(n.position))
        continue;
      if (scan_ && nodeContestedByPlayer(*scan_, n.position, selfGuid_))
        continue;
      float score = scoreNode(n, player, route);
      if (score >= 1e7f)
        continue;
      if (score < bestScore) {
        bestScore = score;
        best = &n;
      }
    }
    if (!best)
      return nullptr;
    if (targetGuid_) {
      if (auto *current = findNode(nodes, targetGuid_)) {
        float currentScore = scoreNode(*current, player, route);
        if (best->guid != current->guid &&
            bestScore + hysteresis_ >= currentScore)
          return current;
      }
    }
    bestScore_ = bestScore;
    return best;
  }
  void updateProgress(Position player) {
    const float window = flyingRoute_ ? 120.f : 40.f;
    auto proj = loop_.projectForward(player, sProg_, window);
    if (!proj.valid)
      proj = loop_.project(player);
    if (!proj.valid)
      return;
    float ahead = loop_.forwardDelta(sProg_, proj.s);
    // Flying loops can wrap a long closing segment. If the projected point is
    // near the character, accept that forward s even when it sits past the
    // ground 40 yd window. The Sholazar seam otherwise stalls at s=7988.
    if (flyingRoute_ && proj.dPerp <= 20.f && ahead > 0.05f &&
        ahead < loop_.length() * 0.5f) {
      sProg_ = proj.s;
      return;
    }
    // Monotonic: accept forward motion inside the search window only.
    if (ahead > 0.05f && ahead <= window)
      sProg_ = proj.s;
  }
public:
  bool notePatrolOscillation(uint64_t now, Position player) {
    if (!loop_.closed())
      return false;
    if (!passedMarks_.empty() &&
        gatherHorizontal(player, passedMarks_.back().pos) < 3.f)
      return false;
    for (auto &mark : passedMarks_) {
      if (now < mark.at || now - mark.at > 20000)
        continue;
      if (now - mark.at < 2000)
        continue;
      if (gatherHorizontal(player, mark.pos) > 3.f)
        continue;
      ++mark.hits;
      mark.at = now;
      if (mark.hits >= 2) {
        const float skip =
            std::min(18.f, std::max(8.f, loop_.length() * 0.04f));
        sProg_ = loop_.wrap(sProg_ + skip);
        mark.hits = 0;
        passedMarks_.push_back({player, now, 1});
        return true;
      }
      passedMarks_.push_back({player, now, 1});
      return false;
    }
    if (passedMarks_.size() >= 32)
      passedMarks_.erase(passedMarks_.begin());
    passedMarks_.push_back({player, now, 1});
    return false;
  }
  Position patrolGoal() const {
    if (flyingRoute_)
      return loop_.pointAt(sProg_ + kFlightLookaheadYards);
    const float look = std::min(std::max(80.f, loop_.length() * 0.25f),
                                std::max(24.f, loop_.length() * 0.5f));
    return loop_.pointAt(sProg_ + look);
  }
  void reanchorFlyingProgress(Position player) {
    auto proj = loop_.project(player);
    if (proj.valid)
      sProg_ = proj.s;
  }

public:
  std::vector<Position> patrolSlice(Position player) const {
    return joinPatrolFromPlayer(loop_, player, sProg_);
  }
  void setProfession(GatherProfession profession) {
    profession_ = profession;
    filter_ = filterFromProfession(profession);
  }
  GatherProfession profession() const { return profession_; }
  void setFilter(GatherFilter filter) { filter_ = filter; }
  const GatherFilter &filter() const { return filter_; }
  void setSkills(GatherSkills skills) { skills_ = skills; }
  void setMountEnabled(bool enabled) { mountEnabled_ = enabled; }
  bool mountEnabled() const { return mountEnabled_; }
  void setFlyingRoute(bool flying) { flyingRoute_ = flying; }
  void setTakeoffClearZ(float clearZ) { flight_.setTakeoffClearZ(clearZ); }
  void setUndergroundFilter(GatherUndergroundFn filter) {
    underground_ = std::move(filter);
  }
  bool flyingRoute() const { return flyingRoute_; }
  FlightSubState flightState() const { return flightState_; }
  void setLoop(PatrolLoop loop) { loop_ = std::move(loop); }
  const PatrolLoop &loop() const { return loop_; }
  GatherPhase phase() const { return phase_; }
  float progress() const { return sProg_; }
  uint64_t targetGuid() const { return targetGuid_; }
  Position targetPosition() const { return target_.position; }
  Position approachPosition() const { return approach_; }
  int taps() const { return taps_; }
  int completedHarvests() const { return completedHarvests_; }
  bool sawCast() const { return sawCast_; }
  bool harvestAttempted() const { return harvestAttempted_; }
  void resumeInput(uint64_t elapsed) {
    for(auto t:{&phaseAt_,&interactAt_,&harvestStartAt_,&lootAt_,&harvestProgressAt_,
                &mountAt_,&attackAt_,&stepCloserAt_,&combatScanWait_,&rejoinProgressAt_,&missingSince_})
      if(*t) *t+=elapsed;
    flight_.reset();
  }
  bool interruptNode(uint64_t now) {
    if (!targetGuid_ || (phase_ != GatherPhase::Harvest &&
        phase_ != GatherPhase::Dismount && phase_ != GatherPhase::GoToNode &&
        phase_ != GatherPhase::Descend)) return false;
    resetHarvestFlags();
    enter(GatherPhase::Combat, now, "Combat interrupted the node.");
    return true;
  }
  const std::string &status() const { return status_; }
  void stop() {
    phase_ = GatherPhase::Idle;
    targetGuid_ = 0;
    taps_ = 0;
    resetHarvestFlags();
    mountAt_ = 0;
    mountTries_ = 0;
    sawMountCast_ = false;
    attackAt_ = 0;
    attackGuid_ = 0;
    clearStepCloser();
    travelStatus_.clear();
    hasRejoinGoal_ = false;
    rejoinPlanAt_ = lastNodeRouteAt_ = 0;
    flight_.reset();
    flightState_ = FlightSubState::Idle;
    status_ = "Gathering idle.";
  }
  bool start(uint64_t now, Position player) {
    if (!loop_.closed())
      return false;
    scanAfter_ = 0;
    skipped_.clear();
    targetGuid_ = 0;
    taps_ = stuckRecoveries_ = completedHarvests_ = 0;
    mountAt_ = 0;
    mountTries_ = 0;
    sawMountCast_ = false;
    travelMountRetryAt_ = 0;
    travelMountFails_ = 0;
    travelRemount_ = false;
    resumeAfterMount_ = GatherPhase::Patrol;
    attackAt_ = 0;
    attackGuid_ = 0;
    travelStatus_.clear();
    hasRejoinGoal_ = false;
    rejoinPlanAt_ = lastNodeRouteAt_ = 0;
    auto proj = loop_.project(player);
    sProg_ = proj.valid ? proj.s : 0;
    passedMarks_.clear();
    flight_.reset();
    if (flyingRoute_)
      enter(GatherPhase::Takeoff, now, "Taking off on the flying gather route.");
    else
      enter(GatherPhase::Patrol, now, "Patrolling the closed gather loop.");
    return true;
  }
  // A revival restarts navigation within the same diagnostic session.
  bool resumeAfterRevive(uint64_t now, Position player) {
    const int completed = completedHarvests_;
    if (!start(now, player))
      return false;
    completedHarvests_ = completed;
    scanAfter_ = now + 15000;
    return true;
  }
  void abandonAndAdvance(uint64_t now, const char *status) {
    if (phase_ == GatherPhase::Idle)
      return;
    skipNode(targetGuid_, now);
    targetGuid_ = 0;
    taps_ = 0;
    resetHarvestFlags();
    mountAt_ = 0;
    mountTries_ = 0;
    sawMountCast_ = false;
    attackAt_ = 0;
    attackGuid_ = 0;
    advanceAlongLoop();
    enter(GatherPhase::Rejoin, now, status);
  }

  GatherCommand step(const GatherObservation &obs, uint64_t now,
                     const GatherRouteFn &route, const GatherPickFn &pick) {
    GatherCommand cmd;
    cmd.phase = phase_;
    auto fail = [&](const char *reason) {
      cmd.stopReason = reason;
      cmd.moving = false;
      cmd.interact = false;
      phase_ = GatherPhase::Idle;
      return cmd;
    };
    scan_ = &obs.scan;
    selfGuid_ = obs.player.guid;
    if (phase_ == GatherPhase::Idle)
      return fail("Gathering is not active.");
    if (obs.player.valid && !obs.player.health)
      return fail("Character health is zero.");
    if (!obs.player.valid) {
      cmd.moving = false;
      cmd.status = "Waiting for live character readings.";
      const uint64_t harvestAnchor =
          harvestProgressAt_ ? harvestProgressAt_ : phaseAt_;
      if (phase_ == GatherPhase::Harvest && harvestAnchor && now >= harvestAnchor &&
          now - harvestAnchor > kHarvestWatchdogMs) {
        leaveNodeForTravel(now, obs,
                           "Harvest made no progress; rejoining the loop.");
        cmd.phase = phase_;
        cmd.status = status_;
      }
      return cmd;
    }
    if (!loop_.closed()) {
      cmd.moving = false;
      cmd.status = "Closed patrol loop is missing.";
      return cmd;
    }

    expireSkipped(now);
    auto nodes = collectHarvestNodes(obs.scan, filter_, skills_,
        obs.player.mapIdValid ? obs.player.mapId : obs.selectedMapId);
    const bool scanning = phase_ == GatherPhase::Patrol ||
                          phase_ == GatherPhase::GoToNode ||
                          phase_ == GatherPhase::Rejoin;
    const bool atHarvestNode =
        phase_ == GatherPhase::Harvest || phase_ == GatherPhase::Dismount ||
        (phase_ == GatherPhase::Remount && !travelRemount_) ||
        (phase_ == GatherPhase::GoToNode && targetGuid_ != 0 &&
         gatherHorizontal(obs.player.position, target_.position) <= 6.0f);
    const NearbyObject *closeAttacker =
        findAttackingMob(obs.scan, obs.player.guid, obs.player.position);
    if(obs.defenseGuid){
      closeAttacker=nullptr;
      for(const auto& u:obs.scan.objects)
        if(u.guid==obs.defenseGuid&&u.targetGuid==obs.player.guid&&unitAlive(u)){
          closeAttacker=&u;break;
        }
    }
    const bool closeAggro =
        closeAttacker &&
        gatherDistance3d(obs.player.position, closeAttacker->position) <=
            (obs.rangedDefense ? 30.f : kGatherCloseAggroYards);
    if (obs.player.gatherValid && obs.player.inCombat &&
        (atHarvestNode || (obs.defenseGuid && !airborne(obs) && !obs.falling)) &&
        closeAggro) {
      if (phase_ != GatherPhase::Combat) {
        resetHarvestFlags();
        enter(GatherPhase::Combat, now,
              "Combat at the harvest node; fighting the attacker.");
      }
    } else if (phase_ == GatherPhase::Combat &&
               (!obs.player.gatherValid || !obs.player.inCombat ||
                !closeAggro)) {
      if (targetGuid_) {
        if (!combatScanWait_) combatScanWait_ = now;
        const bool fresh = obs.scan.valid && obs.scan.playerGuid == obs.player.guid &&
            now >= obs.scan.timeMs && now - obs.scan.timeMs <= 800;
        if ((!fresh || !findNode(nodes,targetGuid_)) && now-combatScanWait_ < 2200) {
          cmd.moving = false;
          cmd.arrivedHold = true;
          cmd.status = "Rechecking interrupted node after combat.";
          return cmd;
        }
        if (!fresh) nodes.clear();
      }
      resetHarvestFlags();
      if (auto *live = targetGuid_ ? findNode(nodes, targetGuid_) : nullptr) {
        target_ = *live;
        if (gatherAtNodeArrival(obs.player.position, target_.position,
                                approach_))
          arriveAtNode(now, obs);
        else
          enter(GatherPhase::GoToNode, now,
                "Combat ended; returning to the node.");
      } else if (targetGuid_) {
        targetGuid_ = 0;
        enter(GatherPhase::Rejoin, now,
              "Combat ended; node gone, rejoining the loop.");
      } else if (wantsRemount(obs)) {
        resumeAfterMount_ = GatherPhase::Rejoin;
        travelRemount_ = false;
        enter(GatherPhase::Remount, now, "Combat ended; remounting.");
      } else {
        enter(GatherPhase::Rejoin, now,
              "Combat ended; rejoining the loop.");
      }
    }

    if (flyingRoute_ && targetGuid_ && airborne(obs) &&
        (phase_ == GatherPhase::Harvest || phase_ == GatherPhase::Dismount ||
         phase_ == GatherPhase::GoToNode)) {
      enter(GatherPhase::Descend, now,
            "Still airborne at the node; landing before harvest.");
    }

    const bool scanningNow = phase_ == GatherPhase::Patrol ||
                             phase_ == GatherPhase::GoToNode ||
                             phase_ == GatherPhase::Rejoin ||
                             phase_ == GatherPhase::Takeoff ||
                             phase_ == GatherPhase::Descend;

    if (phase_ == GatherPhase::Combat) {
      cmd.phase = phase_;
      cmd.moving = false;
      cmd.arrivedHold = true;
      cmd.interact = false;
      cmd.faceNode = false;
      cmd.mount = false;
      cmd.attack = false;
      cmd.attackGuid = 0;
      const bool stillFlightForm =
          obs.player.canFly || obs.player.flying || obs.flying;
      if (mountEnabled_ && obs.player.gatherValid &&
          (obs.player.mounted || stillFlightForm)) {
        if (!obs.harvestStopped) {
          cmd.status = "Waiting for the character to stop before dismount.";
        } else if (obs.player.castingSpellId || obs.player.channelSpellId) {
          cmd.status = "Waiting for the current cast to finish before dismount.";
        } else if (!mountAt_ || now - mountAt_ >= kMountRetryMs) {
          cmd.mount = true;
          mountAt_ = now;
          ++mountTries_;
          cmd.status = obs.player.mounted
                           ? "Combat at the harvest node; dismounting."
                           : "Combat at the harvest node; exiting Flight Form.";
        } else {
          cmd.status = obs.player.mounted
                           ? "Waiting for dismount before attacking."
                           : "Waiting for Flight Form to drop before attacking.";
        }
        cmd.phase = phase_;
        return cmd;
      }
      const NearbyObject *attacker = closeAttacker;
      if (attacker) {
        cmd.face = attacker->position;
        cmd.faceNode = true;
        cmd.attackGuid = attacker->guid;
        const float melee =
            gatherDistance3d(obs.player.position, attacker->position);
        if (!obs.rangedDefense && melee > kGatherMeleeYards) {
          cmd.moving = true;
          cmd.arrivedHold = false;
          cmd.goal = attacker->position;
          cmd.status =
              "Combat at the harvest node; stepping closer to the attacker.";
        }
        const bool retarget = attackGuid_ != attacker->guid;
        if (melee <= (obs.rangedDefense ? 30.f : kGatherCloseAggroYards) &&
            (!obs.rangedDefense || !obs.player.targetReadable || obs.player.targetGuid!=attacker->guid) &&
            (retarget || !attackAt_ || now - attackAt_ >= kAttackRetryMs)) {
          cmd.attack = true;
          attackAt_ = now;
          attackGuid_ = attacker->guid;
          cmd.status =
              "Combat at the harvest node; startattack and facing the attacker.";
        } else if (obs.rangedDefense) {
          cmd.status = "Facing the attacker for key 2.";
        } else if (melee <= kGatherCloseAggroYards) {
          cmd.status =
              "Combat at the harvest node; startattack and facing the attacker.";
        }
      } else if (now - phaseAt_ > 2500) {
        resetHarvestFlags();
        if (targetGuid_ && findNode(nodes, targetGuid_))
          enter(GatherPhase::Harvest, now,
                "No close attacker; resuming the harvest.");
        else
          enter(GatherPhase::Rejoin, now,
                "No close attacker; rejoining the loop.");
        cmd.phase = phase_;
        cmd.status = status_;
        return cmd;
      } else {
        cmd.status = "Combat at the harvest node; waiting for combat to end.";
      }
      return cmd;
    }

    if (scanningNow && now >= scanAfter_ && !(phase_ == GatherPhase::Descend && targetGuid_)) {
      const bool committed =
          phase_ == GatherPhase::GoToNode && targetGuid_ != 0;
      if (committed) {
        if (auto *live = findNode(nodes, targetGuid_)) {
          target_ = *live;
        } else if (!obs.scan.valid ||
                   gatherHorizontal(obs.player.position, target_.position) >
                       kGatherScanHoldYards) {
          // Nearby GameObjects drop out of the 180 yd scan. Keep the last
          // known node pose while the committed walk is still in progress.
        } else {
          skipNode(targetGuid_, now);
          targetGuid_ = 0;
          enter(GatherPhase::Rejoin, now, "Node lost; rejoining the loop.");
        }
        if (targetGuid_ &&
            nodeContestedByPlayer(obs.scan, target_.position, obs.player.guid)) {
          skipNode(targetGuid_, now);
          targetGuid_ = 0;
          enter(GatherPhase::Rejoin, now,
                "Another player is at the node; rejoining the loop.");
        }
      } else {
        bool nearby = false;
        for (const auto &n : nodes) {
          if (skipped_.count(n.guid))
            continue;
          if (gatherHorizontal(obs.player.position, n.position) > scanRadius_)
            continue;
          nearby = true;
          break;
        }
        if (nearby) {
          const bool fullProbe =
              lastNodeRouteAt_ == 0 || now - lastNodeRouteAt_ >= 500;
          GatherRouteFn probe = fullProbe ? route : GatherRouteFn{};
          if (fullProbe)
            lastNodeRouteAt_ = now;
          if (auto *chosen = chooseNode(nodes, obs.player.position, probe)) {
            if (chosen->guid != targetGuid_ ||
                phase_ != GatherPhase::GoToNode) {
              target_ = *chosen;
              targetGuid_ = chosen->guid;
              Position approach;
              if (planApproachPoint(obs.player.position, chosen->position, pick,
                                    approach)) {
                approach_ = approach;
                taps_ = 0;
                resetHarvestFlags();
                enter(flyingRoute_ ? GatherPhase::Descend : GatherPhase::GoToNode,
                      now, flyingRoute_ ? "Descending to a harvest node."
                                        : "Going to a harvest node.");
              } else if (pick && pick(chosen->position, approach) &&
                         gatherHorizontal(approach, chosen->position) <= 5.0f) {
                approach_ = approach;
                taps_ = 0;
                resetHarvestFlags();
                enter(flyingRoute_ ? GatherPhase::Descend : GatherPhase::GoToNode,
                      now, flyingRoute_
                               ? "Descending to a harvest node snapped within 5 yd."
                               : "Going to a harvest node snapped within 5 yd.");
              } else if (flyingRoute_) {
                approach_ = chosen->position;
                taps_ = 0;
                resetHarvestFlags();
                enter(GatherPhase::Descend, now,
                      "Descending to a harvest node.");
              }
            } else {
              target_ = *chosen;
            }
          }
        } else if (phase_ == GatherPhase::GoToNode) {
          skipNode(targetGuid_, now);
          targetGuid_ = 0;
          enter(GatherPhase::Rejoin, now, "Node lost; rejoining the loop.");
        }
      }
    }

    if (flyingRoute_ &&
        (phase_ == GatherPhase::Patrol || phase_ == GatherPhase::Rejoin ||
         phase_ == GatherPhase::Takeoff) &&
        obs.player.gatherValid &&
        (!flightReady(obs) || !(obs.flying || obs.player.flying))) {
      if (phase_ != GatherPhase::Takeoff)
        enter(GatherPhase::Takeoff, now,
              "Not flying; taking off before the flying patrol.");
    }

    auto applyTakeoff = [&]() {
      auto flightObs = flightObservationFrom(obs.player);
      flightObs.flying = obs.flying || obs.player.flying;
      auto fly = flight_.takeoff(flightObs, patrolGoal(), now, mountEnabled_);
      flightState_ = fly.state;
      cmd.flying = true;
      cmd.mount = fly.mount && !obs.player.castingSpellId &&
                  !obs.player.channelSpellId &&
                  (!mountAt_ || now - mountAt_ >= kMountRetryMs);
      if (cmd.mount)
        mountAt_ = now;
      cmd.ascend = fly.ascend;
      // Re-arm ascent after a rejected launch. Do not toggle flight form.
      if (!flightObs.flying && recovery_policy::releaseAscent(now-phaseAt_))
        cmd.ascend = false;
      cmd.descend = fly.descend;
      cmd.back = fly.back;
      cmd.moving = fly.forward;
      cmd.goal = fly.aim;
      cmd.status = fly.status;
      if (flightReady(obs) && (obs.flying || obs.player.flying) &&
          fly.state == FlightSubState::Cruise) {
        enter(targetGuid_ ? GatherPhase::Descend : GatherPhase::Patrol, now,
              targetGuid_ ? "Airborne; descending to the harvest node."
                          : "Airborne; cruising the flying loop.");
        cmd.phase = phase_;
      }
    };

    if (phase_ == GatherPhase::Takeoff) {
      applyTakeoff();
    } else if (phase_ == GatherPhase::Descend) {
      const bool missing = targetGuid_ && !findNode(nodes,targetGuid_) &&
          gatherHorizontal(obs.player.position,target_.position) <= kGatherScanHoldYards;
      if (!missing) missingSince_ = 0;
      if (targetGuid_ &&
          nodeContestedByPlayer(obs.scan, target_.position, obs.player.guid)) {
        cmd.approachExit = "Another player at node";
        skipNode(targetGuid_, now);
        targetGuid_ = 0;
        enter(GatherPhase::Takeoff, now,
              "Another player is at the node; taking off to rejoin.");
        applyTakeoff();
      } else if (missing) {
        // One dropped scan should not discard a live herb or vein. Hold
        // position while checking again, without interacting with stale data.
        if (!missingSince_ || now < missingSince_) missingSince_ = now;
        const bool confirmed = obs.scan.valid && obs.scan.complete &&
            obs.scan.timeMs >= missingSince_ && obs.scan.timeMs <= now;
        if (now - missingSince_ < (confirmed ? 650u : 1800u)) {
          cmd.phase = phase_;
          cmd.recheckingNode = true;
          cmd.status = "Rechecking node visibility.";
          return cmd;
        }
        cmd.approachExit = confirmed ? "Node missing after fresh scans" :
                                       "Node visibility could not be confirmed";
        skipNode(targetGuid_, now);
        targetGuid_ = 0;
        enter(GatherPhase::Takeoff, now, "Node lost; taking off to rejoin.");
        applyTakeoff();
      } else if (!airborne(obs) && obs.falling) {
        // The flying flag can clear a tick before ground contact.
        flightState_ = FlightSubState::Land;
        cmd.goal = obs.player.position;
        cmd.status = "Waiting for touchdown before gathering.";
      } else if (!airborne(obs) &&
                 gatherAtNodeArrival(obs.player.position, target_.position,
                                     approach_)) {
        arriveAtNode(now, obs);
      } else if (!airborne(obs)) {
        // Land suppresses forward input. Give the last yards to the ground
        // navigator, keeping the same GUID and the normal 3D harvest gate.
        flight_.reset();
        flightState_ = FlightSubState::Idle;
        if (gatherHorizontal(obs.player.position,target_.position) > kFlightLandFarYards) {
          cmd.approachExit = "Grounded too far from node";
          skipNode(targetGuid_,now);
          targetGuid_ = 0;
          scanAfter_ = now + 8000;
          enter(GatherPhase::Takeoff,now,"Unexpected grounding. Deferring node and relaunching.");
          applyTakeoff();
          cmd.status = "Unexpected grounding. Deferring node and relaunching.";
        } else {
          if (!planApproachPoint(obs.player.position,target_.position,pick,approach_) ||
              !gatherWithinHarvestRange(approach_,target_.position))
            approach_ = target_.position;
          enter(GatherPhase::GoToNode,now,"Landed outside harvest range; walking to the node.");
        }
      } else {
        updateProgress(obs.player.position);
        auto flightObs = flightObservationFrom(obs.player);
        flightObs.flying = airborne(obs);
        auto fly = flight_.descendTo(flightObs, target_.position, now);
        flightState_ = fly.state;
        cmd.flying = airborne(obs);
        cmd.mount = fly.mount;
        cmd.ascend = fly.ascend;
        cmd.descend = fly.descend;
        cmd.back = fly.back;
        cmd.moving = true;
        cmd.goal = fly.aim;
        cmd.status = fly.status;
        if (airborne(obs) && fly.state == FlightSubState::Land) {
          cmd.descend = true;
          cmd.ascend = false;
          cmd.status = "Landing to harvest.";
        }
      }
    } else if (phase_ == GatherPhase::Patrol) {
      updateProgress(obs.player.position);
      cmd.moving = true;
      cmd.goal = patrolGoal();
      cmd.flying = flyingRoute_;
      if (flyingRoute_) {
        auto flightObs = flightObservationFrom(obs.player);
        flightObs.flying = obs.flying || obs.player.flying;
        auto fly = flight_.cruise(flightObs, loop_, sProg_, now);
        flightState_ = fly.state;
        cmd.ascend = fly.ascend;
        cmd.descend = fly.descend;
        cmd.back = fly.back;
        cmd.goal = fly.aim;
        cmd.status = fly.status;
      } else {
        cmd.status = "Patrol  s=" + std::to_string(int(sProg_)) + " / " +
                     std::to_string(int(loop_.length()));
      }
    }
    if (phase_ == GatherPhase::GoToNode) {
      if (flyingRoute_ && obs.falling) {
        cmd.status = "Waiting for ground contact.";
      } else if (gatherAtNodeArrival(obs.player.position, target_.position,
                              approach_)) {
        arriveAtNode(now, obs);
      } else if (flyingRoute_ && now - phaseAt_ >= 8000) {
        leaveNodeForTravel(now, obs, "Ground approach blocked; rejoining the loop.");
        cmd.status = "Ground approach blocked; rejoining the loop.";
      } else if (now - phaseAt_ > 45000) {
        skipNode(targetGuid_, now);
        targetGuid_ = 0;
        enter(GatherPhase::Stuck, now, "Could not reach the node.");
      } else {
        cmd.moving = true;
        const bool nearApproach =
            gatherHorizontal(obs.player.position, approach_) <=
            kGatherApproachArriveYards + 0.4f;
        cmd.goal = (nearApproach &&
                    gatherDistance3d(obs.player.position, target_.position) >
                        kGatherArriveYards)
                       ? target_.position
                       : approach_;
        cmd.status = std::string("Going to ") + target_.name;
      }
    }

    if (shouldTravelRemount(obs, now)) {
      resumeAfterMount_ = phase_;
      travelRemount_ = true;
      travelStatus_ = "Remounted; continuing travel.";
      enter(GatherPhase::Remount, now, "Unmounted during travel; remounting.");
      cmd.moving = false;
      cmd.interact = false;
    }

    if (phase_ == GatherPhase::Dismount) {
      cmd.moving = false;
      cmd.arrivedHold = true;
      cmd.face = target_.position;
      cmd.faceNode = false;
      cmd.interact = false;
      if (targetGuid_ && !findNode(nodes, targetGuid_)) {
        leaveNodeForTravel(now, obs, "Node lost; rejoining the loop.");
      } else if (obs.player.gatherValid && !stillMountedOrMiningForm(obs) &&
                 !airborne(obs)) {
        enter(GatherPhase::Harvest, now, "Dismounted; harvesting.");
      } else if (now - phaseAt_ > kDismountTimeoutMs) {
        leaveNodeForTravel(now, obs, "Dismount timed out; rejoining the loop.");
      } else if (!obs.harvestStopped) {
        cmd.status = "Waiting for the character to stop before dismount.";
      } else if (obs.player.castingSpellId || obs.player.channelSpellId) {
        cmd.status = "Waiting for the current cast to finish before dismount.";
      } else if (!mountAt_ || now - mountAt_ >= kMountRetryMs) {
        cmd.mount = mountEnabled_;
        mountAt_ = now;
        ++mountTries_;
        cmd.status = target_.kind == NodeKind::Vein && !obs.player.mounted
                         ? "Exiting Flight Form to mine."
                         : "Dismounting to harvest.";
      } else {
        cmd.status = target_.kind == NodeKind::Vein && !obs.player.mounted
                         ? "Waiting for Flight Form to drop before mining."
                         : "Waiting for dismount.";
      }
    }

    if (phase_ == GatherPhase::Harvest) {
      cmd.moving = false;
      cmd.face = target_.position;
      cmd.arrivedHold = true;
      const float node3d =
          gatherDistance3d(obs.player.position, target_.position);
      const bool dllOutOfRange =
          obs.dllHarvestGuid == targetGuid_ &&
          obs.dllHarvestResult == HarvestOutOfRange;
      if (node3d > kGatherArriveYards || dllOutOfRange)
        beginStepCloser(now, obs.player.position);
      if (stepCloser_) {
        const bool closerStuck =
            stepCloserAt_ && now >= stepCloserAt_ &&
            now - stepCloserAt_ >= kStepCloserStuckMs &&
            gatherDistance3d(obs.player.position, stepCloserFrom_) < 0.35f;
        const bool closerTimeout =
            stepCloserAt_ && now >= stepCloserAt_ &&
            now - stepCloserAt_ >= kStepCloserTimeoutMs;
        const float closeEnough =
            dllOutOfRange ? 3.2f : kGatherArriveYards;
        if (!harvestProgressAt_)
          harvestProgressAt_ = phaseAt_ ? phaseAt_ : now;
        if (harvestProgressAt_ && now - harvestProgressAt_ > kHarvestWatchdogMs) {
          leaveNodeForTravel(now, obs,
                             "Harvest made no progress; rejoining the loop.");
        } else if (node3d <= closeEnough) {
          clearStepCloser();
        } else if ((closerStuck || closerTimeout) &&
                   stepCloserTries_ >= kStepCloserMaxTries) {
          leaveNodeForTravel(now, obs,
                             "Could not get within harvest range; rejoining.");
        } else if (closerStuck || closerTimeout) {
          stepCloserAt_ = now;
          stepCloserFrom_ = obs.player.position;
          ++stepCloserTries_;
          cmd.moving = true;
          cmd.arrivedHold = false;
          cmd.goal = target_.position;
          cmd.interact = false;
          cmd.status = "Harvest out of range; stepping closer to the node.";
          cmd.phase = phase_;
          return cmd;
        } else {
          cmd.moving = true;
          cmd.arrivedHold = false;
          cmd.goal = target_.position;
          cmd.interact = false;
          cmd.faceNode = false;
          cmd.status = "Harvest out of range; stepping closer to the node.";
          cmd.phase = phase_;
          return cmd;
        }
      }
      // Face only after the stop gate. Turning before that keeps steering keys
      // down and the gather cast is cancelled by movement.
      cmd.faceNode = obs.harvestStopped;
      if (obs.player.mounted || miningNeedsFormExit(obs)) {
        if (mountEnabled_ && obs.player.gatherValid) {
          enter(GatherPhase::Dismount, now,
                obs.player.mounted
                    ? "Mounted at the node; dismounting."
                    : "Exiting Flight Form before mining the vein.");
        } else if (now - phaseAt_ > kMountedWaitMs) {
          leaveNodeForTravel(now, obs,
                             "Still mounted; skipping the node and rejoining.");
        } else {
          cmd.interact = false;
          cmd.status = obs.player.mounted
                           ? "Mounted; dismount to harvest."
                           : "Flight Form; exit the form before mining.";
          cmd.phase = phase_;
          return cmd;
        }
      }
    }
    if (phase_ == GatherPhase::Harvest) {
      auto *live = findNode(nodes, targetGuid_);
      const bool present = live != nullptr;
      const bool harvesting =
          obs.player.gatherValid &&
          (isHarvestSpell(obs.player.castingSpellId) ||
           isHarvestSpell(obs.player.channelSpellId) ||
           obs.player.castingSpellId || obs.player.channelSpellId);
      if (!harvestProgressAt_)
        harvestProgressAt_ = phaseAt_ ? phaseAt_ : now;
      if (harvesting) {
        sawCast_ = true;
        harvestAttempted_ = true;
        harvestStartAt_ = harvestStartAt_ ? harvestStartAt_ : now;
        cmd.faceNode = false;
        cmd.status = "Harvest cast/channel in progress.";
      } else if (sawCast_ && !harvesting) {
        waitingLoot_ = true;
        if (!lootAt_)
          lootAt_ = now;
        if (!harvestStartAt_)
          harvestStartAt_ = lootAt_ ? lootAt_ : now;
      }
      if (obs.player.lootReadable && obs.player.lootOpen) {
        sawLoot_ = true;
        sawCast_ = true;
        harvestAttempted_ = true;
        waitingLoot_ = true;
        if (!harvestStartAt_)
          harvestStartAt_ = now;
        cmd.status = "Loot window open.";
      }
      bool harvestDone = false;
      if (sawCast_ && !harvesting) {
        if (obs.player.lootReadable) {
          if (sawLoot_ && !obs.player.lootOpen)
            harvestDone = true;
          else if (!obs.player.lootOpen && lootAt_ && now - lootAt_ > 900)
            harvestDone = true; // auto-loot / no window
        } else if (lootAt_ && now - lootAt_ > 1400) {
          harvestDone = true; // timeout fallback
        }
      }
      // A vein re-tap clears sawCast_. Despawn still means the node is gone
      // once any interact was issued or a cast was seen for this node.
      const bool attempted =
          sawCast_ || harvestAttempted_ || interactAt_ != 0 || interactTries_ > 0;
      if (!present && attempted)
        harvestDone = true;
      const bool clickPending =
          interactAt_ && now >= interactAt_ && now - interactAt_ <= kHarvestRetryMs;
      if (harvestDone) {
        // Completion wins over another interact this tick.
      } else if (!obs.harvestStopped) {
        cmd.faceNode = false;
        cmd.interact = false;
        cmd.status = "Waiting for the character to stop before harvest.";
      } else if (!sawCast_ && interactAt_ && now - interactAt_ > kHarvestRetryMs) {
        if (interactTries_ < 3) {
          cmd.interact = true;
          interactAt_ = now;
          harvestAttempted_ = true;
          noteHarvestProgress(now);
          ++interactTries_;
          cmd.interactAttempt = interactTries_ - 1;
          cmd.status = "Retrying harvest click.";
        } else {
          leaveNodeForTravel(now, obs,
                             "Harvest did not start; rejoining the loop.");
        }
      } else if (!sawCast_ && !cmd.interact && !clickPending) {
        float facingError = std::remainder(
            std::atan2(target_.position.y - obs.player.position.y,
                       target_.position.x - obs.player.position.x) -
                obs.player.facing,
            6.28318530718f);
        const bool inDllRange =
            gatherDistance3d(obs.player.position, target_.position) <= 5.5f;
        if ((std::abs(facingError) < 0.18f || inDllRange) && !interactAt_) {
          cmd.interact = true;
          interactAt_ = now;
          harvestAttempted_ = true;
          noteHarvestProgress(now);
          ++interactTries_;
          cmd.interactAttempt = interactTries_ - 1;
          cmd.status = "Harvesting the stopped node.";
        } else if (interactAt_) {
          cmd.status = "Waiting for harvest cast.";
        } else {
          cmd.status = "Facing the node.";
        }
      } else if (!sawCast_ && clickPending) {
        cmd.status = "Waiting for harvest cast.";
      }
      if (harvestDone && phase_ == GatherPhase::Harvest) {
        ++taps_;
        sawCast_ = sawLoot_ = waitingLoot_ = false;
        lootAt_ = harvestStartAt_ = 0;
        interactTries_ = 0;
        interactAt_ = 0;
        noteHarvestProgress(now);
        const bool vein = target_.kind == NodeKind::Vein;
        if (vein && present && taps_ < 4) {
          if (obs.harvestStopped) {
            cmd.interact = true;
            interactAt_ = now;
            harvestAttempted_ = true;
            cmd.interactAttempt = interactTries_;
            cmd.status = "Mining vein still present; tapping again.";
          } else {
            cmd.faceNode = false;
            cmd.status = "Waiting for the character to stop before harvest.";
          }
        } else {
          ++completedHarvests_;
          leaveNodeForTravel(now, obs,
                             "Harvest finished; diagonal forward rejoin.");
        }
      } else if (phase_ == GatherPhase::Harvest && sawCast_ && harvestStartAt_ &&
                 now - harvestStartAt_ > 8000) {
        leaveNodeForTravel(now, obs, "Harvest timed out; rejoining.");
      } else if (phase_ == GatherPhase::Harvest && harvestProgressAt_ &&
                 now - harvestProgressAt_ > kHarvestWatchdogMs) {
        leaveNodeForTravel(now, obs,
                           "Harvest made no progress; rejoining the loop.");
      }
    }

    if (phase_ == GatherPhase::Remount) {
      cmd.moving = false;
      cmd.arrivedHold = true;
      cmd.interact = false;
      cmd.faceNode = false;
      cmd.mount = false;
      if (!mountEnabled_ ||
          (obs.player.gatherValid &&
           (flyingRoute_ ? flightReady(obs) : obs.player.mounted))) {
        if (obs.player.mounted || (flyingRoute_ && flightReady(obs)))
          travelMountFails_ = 0;
        travelRemount_ = false;
        resumeTravelAfterMount(
            now, travelStatus_.empty()
                     ? "Harvest finished; diagonal forward rejoin."
                     : travelStatus_.c_str());
      } else if (obs.player.inCombat) {
        noteTravelMountFailure(now);
        travelRemount_ = false;
        resumeTravelAfterMount(now, "Combat; skipping remount and continuing.");
      } else if (obs.swimming || obs.falling) {
        noteTravelMountFailure(now);
        travelRemount_ = false;
        resumeTravelAfterMount(now,
                               "Swimming or falling; continuing without mount.");
      } else if (now - phaseAt_ > kRemountTimeoutMs) {
        noteTravelMountFailure(now);
        travelRemount_ = false;
        resumeTravelAfterMount(now, "Mount timed out; continuing on foot.");
      } else if (!obs.harvestStopped) {
        cmd.status = "Waiting for the character to stop before mounting.";
      } else {
        const bool casting =
            obs.player.gatherValid &&
            (obs.player.castingSpellId || obs.player.channelSpellId);
        if (casting) {
          sawMountCast_ = true;
          cmd.status = "Mount cast in progress.";
        } else if (sawMountCast_) {
          // Cast started, then dropped without a mount: interrupted or failed.
          sawMountCast_ = false;
          mountAt_ = 0;
          cmd.status = "Mount cast interrupted; retrying.";
        } else if (!mountAt_ || now - mountAt_ >= kMountRetryMs) {
          cmd.mount = true;
          mountAt_ = now;
          ++mountTries_;
          cmd.status = travelStatus_.find("Harvest finished") != std::string::npos
                           ? "Remounting after harvest."
                           : "Remounting during travel.";
        } else {
          cmd.status = "Waiting for the mount.";
        }
      }
    }

    if (phase_ == GatherPhase::Rejoin) {
      auto pathable = [&](Position a, Position b) {
        if (flyingRoute_)
          return gatherDistance3d(a, b) < 400.f;
        if (!route)
          return gatherHorizontal(a, b) < 80.f;
        return route(a, b).complete;
      };
      if (!hasRejoinGoal_ &&
          (rejoinPlanAt_ == 0 || now - rejoinPlanAt_ >= 2500)) {
        rejoinPlanAt_ = now;
        auto plan =
            planForwardRejoin(loop_, obs.player.position, sProg_, pathable);
        if (plan.valid) {
          hasRejoinGoal_ = true;
          rejoinGoal_ = plan.point;
          rejoinS_ = plan.sRejoin;
          status_ = plan.message;
        } else if (now - phaseAt_ > 45000) {
          enter(GatherPhase::Stuck, now, plan.message.c_str());
        } else {
          cmd.status = plan.message;
        }
      }
      if (phase_ == GatherPhase::Rejoin && hasRejoinGoal_) {
        const float rejoinDist =
            flyingRoute_ ? gatherDistance3d(obs.player.position, rejoinGoal_)
                         : gatherHorizontal(obs.player.position, rejoinGoal_);
        const float rejoinArrive = flyingRoute_ ? kFlightArriveYards : 6.5f;
        if(!rejoinProgressAt_ || rejoinDist+1.5f<rejoinBest_){
          rejoinProgressAt_=now;rejoinBest_=rejoinDist;
        }
        if (rejoinDist <= rejoinArrive) {
          sProg_ = rejoinS_;
          enter(GatherPhase::Patrol, now, "Rejoined the patrol loop.");
          cmd.moving = true;
          cmd.goal = patrolGoal();
        } else if (flyingRoute_ && airborne(obs) && now-rejoinProgressAt_>=5500) {
          bool changed=false;
          for(int i=1;i<=4 && rejoinChanges_<3;++i){
            float next=loop_.wrap(rejoinS_+i*3.f*rejoinStep);
            Position candidate=loop_.pointAt(next);
            if(gatherHorizontal(candidate,rejoinGoal_)<8.f ||
               loop_.forwardDelta(rejoinS_,next)>rejoinSkipCap ||
               !pathable(obs.player.position,candidate)) continue;
            rejoinGoal_=candidate; rejoinS_=next;
            ++rejoinChanges_; rejoinProgressAt_=now;rejoinBest_=1e9f;
            cmd.goal=candidate;cmd.moving=cmd.flying=true;
            cmd.rejoinChanged=true;
            cmd.status="Rejoin stalled. Trying a different forward point.";
            changed=true;break;
          }
          if(!changed) enter(GatherPhase::Stuck,now,"No progress on alternate rejoin paths.");
        } else if (now - phaseAt_ > 45000 && (!flyingRoute_ || now-rejoinProgressAt_>5000)) {
          enter(GatherPhase::Stuck, now, "Forward rejoin timed out.");
        } else {
          cmd.moving = true;
          cmd.goal = rejoinGoal_;
          cmd.flying = flyingRoute_;
          if (flyingRoute_) {
            auto flightObs = flightObservationFrom(obs.player);
            flightObs.flying = obs.flying || obs.player.flying;
            auto fly = flight_.steerToward(flightObs, rejoinGoal_, now, true);
            flightState_ = fly.state;
            cmd.ascend = fly.ascend;
            cmd.descend = fly.descend;
            cmd.back = fly.back;
            cmd.status = fly.status.empty() ? status_ : fly.status;
          } else {
            cmd.status = status_;
          }
        }
      }
    }

    if (phase_ == GatherPhase::Stuck) {
      cmd.moving = false;
      cmd.status = status_;
      ++stuckRecoveries_;
      if (now - phaseAt_ > 1500) {
        skipNode(targetGuid_, now);
        targetGuid_ = 0;
        advanceAlongLoop();
        enter(GatherPhase::Rejoin, now, "Recovering from a stuck gather step.");
      }
    }

    if (phase_ == GatherPhase::Patrol && !cmd.moving) {
      cmd.moving = true;
      cmd.goal = patrolGoal();
    }
    if (flyingRoute_ && (phase_ == GatherPhase::Rejoin) && !hasRejoinGoal_) {
      auto pathable = [](Position, Position) { return true; };
      auto plan = planForwardRejoin(loop_, obs.player.position, sProg_, pathable);
      if (plan.valid) {
        hasRejoinGoal_ = true;
        rejoinGoal_ = plan.point;
        rejoinS_ = plan.sRejoin;
      }
    }
    cmd.phase = phase_;
    if (cmd.status.empty())
      cmd.status = status_;
    return cmd;
  }
};
