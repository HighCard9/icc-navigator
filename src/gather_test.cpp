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
#include "client_state.h"
#include "gather.h"
#include "harvest_bridge.h"
#include "harvest_retry.h"
#include "harvest_stop.h"
#include "gather_nodes.h"
#include "movement_diag.h"
#include "nearby_objects.h"
#include "gatherer_profile.h"
#include "patrol_loop.h"
#include "routed_patrol.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <map>
#include <string>

static Position at(float x, float y, float z = 10) { return {x, y, z}; }

static NearbyObject herb(uint64_t guid, uint32_t entry, Position p) {
  NearbyObject o;
  o.guid = guid;
  o.type = 5;
  o.entry = entry;
  o.position = p;
  o.positioned = true;
  o.goType = 3;
  o.goState = 1;
  return o;
}

static NearbyObject otherPlayer(uint64_t guid, Position p, uint32_t faction) {
  NearbyObject o;
  o.guid = guid;
  o.type = 4;
  o.entry = 0;
  o.position = p;
  o.positioned = true;
  o.faction = faction;
  o.health = 100;
  return o;
}

static NearbyObject hostile(uint64_t guid, Position p, uint64_t target = 0) {
  NearbyObject o;
  o.guid = guid;
  o.type = 3;
  o.entry = 299;
  o.position = p;
  o.positioned = true;
  o.health = 80;
  o.level = 10;
  o.faction = 14;
  o.unitFlags = target ? 0x80000 : 0;
  o.unitMetaValid = true;
  o.targetGuid = target;
  return o;
}

int main() {
  {
    FlightCommand cruise{};
    cruise.aim.z = 125.f;
    cruise.ascend = true;
    applyTransitAltitude(cruise, 100.f, 102.f, true);
    assert(cruise.aim.z == 125.f && cruise.ascend);
    applyTransitAltitude(cruise, 100.f, 102.f, false);
    assert(cruise.aim.z == 100.f && !cruise.ascend);
    assert(stormPeaksExcludedNode(571, 6668, -544, 1120));
    assert(!stormPeaksExcludedNode(571, 6668, -544, 800));
    assert(!stormPeaksExcludedNode(0, 6668, -544, 1120));
  }
  assert(isHerbEntry(1618) && isHerbEntry(190176) && isHerbEntry(190171) &&
         isHerbEntry(190172));
  assert(isVeinEntry(1731) && isVeinEntry(191133) && isVeinEntry(189980));
  assert(!isHerbEntry(1731) && !isVeinEntry(1618) && !isHerbEntry(1));
  assert(professionAllows(GatherProfession::Herbalism, NodeKind::Herb));
  assert(!professionAllows(GatherProfession::Herbalism, NodeKind::Vein));
  assert(professionAllows(GatherProfession::Mining, NodeKind::Vein));
  assert(!professionAllows(GatherProfession::Mining, NodeKind::Herb));
  assert(professionAllows(GatherProfession::Both, NodeKind::Herb));
  assert(professionAllows(GatherProfession::Both, NodeKind::Vein));
  assert(std::string(lookupGatherNode(1618).name) == "Peacebloom");
  assert(std::string(lookupGatherNode(191133).name) == "Titanium Vein");
  assert(isHarvestSpell(2366) && isHarvestSpell(50310) && !isHarvestSpell(133));

  GameObjectView node;
  node.type = 5;
  node.guid = 9;
  node.entry = 1618;
  node.goType = 3;
  node.state = 1;
  node.positioned = true;
  node.position = at(0, 0);
  assert(gameObjectHarvestable(node, GatherProfession::Herbalism));
  assert(!gameObjectHarvestable(node, GatherProfession::Mining));
  node.goType = 5;
  assert(!gameObjectHarvestable(node, GatherProfession::Both));
  node.goType = 3;
  node.state = 0;
  assert(!gameObjectHarvestable(node, GatherProfession::Both));
  node.state = 1;
  node.flags = goFlagNotSelectable;
  assert(!gameObjectHarvestable(node, GatherProfession::Both));
  node.flags = 0;
  node.transportGuid = 7;
  assert(!gameObjectHarvestable(node, GatherProfession::Both));

  NearbySnapshot scan;
  scan.valid = true;
  scan.objects = {herb(1, 1618, at(4, 0)), herb(2, 1731, at(6, 0)),
                  herb(3, 68, at(2, 0))};
  scan.objects[2].goType = 3;
  auto herbs = collectHarvestNodes(scan, GatherProfession::Herbalism);
  auto veins = collectHarvestNodes(scan, GatherProfession::Mining);
  auto both = collectHarvestNodes(scan, GatherProfession::Both);
  assert(herbs.size() == 1 && herbs[0].entry == 1618);
  assert(veins.size() == 1 && veins[0].entry == 1731);
  assert(both.size() == 2);

  PatrolLoop loop;
  loop.setPoints({at(0, 0), at(40, 0), at(40, 40), at(0, 40)});
  assert(loop.closed());
  assert(std::abs(loop.length() - 160.f) < 0.01f);
  auto onLoop = loop.project(at(20, 0));
  assert(onLoop.valid && onLoop.dPerp < 0.01f && std::abs(onLoop.s - 20.f) < 0.2f);
  auto off = loop.project(at(20, -10));
  assert(off.valid && std::abs(off.dPerp - 10.f) < 0.2f);
  auto always = [](Position, Position) { return true; };
  auto rejoin = planForwardRejoin(loop, at(20, -10), 20.f, always);
  assert(rejoin.valid);
  assert(loop.forwardDelta(rejoin.sNow, rejoin.sRejoin) >= rejoinMin - 0.1f);
  assert(loop.forwardDelta(20.f, rejoin.sRejoin) + 0.1f >=
         loop.forwardDelta(20.f, rejoin.sNow));
  // Wrap-around: player near the closing corner should rejoin onto the first
  // edge rather than walking backward.
  auto wrap = planForwardRejoin(loop, at(2, 38), 150.f, always);
  assert(wrap.valid);
  assert(loop.forwardDelta(150.f, wrap.sRejoin) < 80.f);
  int calls = 0;
  auto sometimes = [&](Position, Position goal) {
    ++calls;
    return goal.y > 5.f;
  };
  auto stepped = planForwardRejoin(loop, at(10, -12), 10.f, sometimes);
  assert(stepped.valid && stepped.steps >= 1);
  auto never = [](Position, Position) { return false; };
  auto failed = planForwardRejoin(loop, at(10, -12), 10.f, never);
  assert(!failed.valid);

  Position approach;
  auto pick = [](Position guess, Position &hit) {
    hit = guess;
    return true;
  };
  assert(planApproachPoint(at(0, 0), at(10, 0), pick, approach));
  float d = gatherHorizontal(approach, at(10, 0));
  assert(d >= 1.8f && d <= 3.2f);

  GatherController gather;
  gather.setLoop(loop);
  gather.setProfession(GatherProfession::Both);
  ClientState player;
  player.valid = true;
  player.health = 100;
  player.guid = 1;
  player.position = at(0, 0);
  player.facing = 0;
  player.gatherValid = true;
  player.lootReadable = true;
  GatherObservation obs{player, scan};
  obs.harvestStopped = true;
  auto route = [](Position a, Position b) {
    RouteResult r;
    r.complete = true;
    r.distance = gatherHorizontal(a, b);
    r.points = {a, b};
    return r;
  };
  assert(gather.start(0, player.position));
  auto tick = gather.step(obs, 50, route, pick);
  assert(tick.phase == GatherPhase::GoToNode ||
         tick.phase == GatherPhase::Harvest ||
         tick.phase == GatherPhase::Patrol);
  if (gather.phase() == GatherPhase::GoToNode) {
    player.position = approach;
    obs.player = player;
    tick = gather.step(obs, 150, route, pick);
  }
  assert(gather.phase() == GatherPhase::Harvest);
  player.facing = std::atan2(0.f - player.position.y, 4.f - player.position.x);
  obs.player = player;
  tick = gather.step(obs, 250, route, pick);
  assert(tick.faceNode);
  player.castingSpellId = 2366;
  obs.player = player;
  tick = gather.step(obs, 300, route, pick);
  assert(!tick.interact);
  player.castingSpellId = 0;
  player.lootOpen = true;
  obs.player = player;
  tick = gather.step(obs, 350, route, pick);
  player.lootOpen = false;
  obs.player = player;
  scan.objects.clear();
  obs.scan = scan;
  tick = gather.step(obs, 400, route, pick);
  assert(gather.phase() == GatherPhase::Rejoin ||
         gather.phase() == GatherPhase::Patrol);

  assert(gather.completedHarvests() == 1);
  GatherController revivedGather = gather;
  for (int death = 0; death < 2; ++death) {
    revivedGather.stop();
    assert(revivedGather.resumeAfterRevive(500 + death * 100, player.position));
    assert(revivedGather.completedHarvests() == 1);
  }
  revivedGather.stop();
  assert(revivedGather.start(800, player.position));
  assert(revivedGather.completedHarvests() == 0);

  // Multi-tap mining: vein remains usable after each harvest, up to 4 taps.
  GatherController mine;
  mine.setLoop(loop);
  mine.setProfession(GatherProfession::Mining);
  NearbySnapshot veinscan;
  veinscan.valid = true;
  veinscan.objects = {herb(11, 1731, at(8, 0))};
  player.position = at(0, 0);
  player.facing = 0;
  player.castingSpellId = 0;
  player.lootOpen = false;
  obs = {player, veinscan};
  obs.harvestStopped = true;
  assert(mine.start(0, player.position));
  mine.step(obs, 10, route, pick);
  Position mineApproach;
  assert(planApproachPoint(player.position, at(8, 0), pick, mineApproach));
  if (mine.phase() != GatherPhase::Harvest) {
    player.position = mineApproach;
    obs.player = player;
    mine.step(obs, 20, route, pick);
  }
  assert(mine.phase() == GatherPhase::Harvest);
  int seenTaps = 0;
  uint64_t t = 30;
  for (int n = 0; n < 4; ++n) {
    player.facing =
        std::atan2(0.f - player.position.y, 8.f - player.position.x);
    player.castingSpellId = 0;
    player.lootOpen = false;
    obs.player = player;
    auto press = mine.step(obs, t, route, pick);
    t += 50;
    if (press.interact)
      ++seenTaps;
    player.castingSpellId = 2575;
    obs.player = player;
    mine.step(obs, t, route, pick);
    t += 50;
    player.castingSpellId = 0;
    player.lootOpen = true;
    obs.player = player;
    mine.step(obs, t, route, pick);
    t += 50;
    player.lootOpen = false;
    obs.player = player;
    mine.step(obs, t, route, pick);
    t += 50;
  }
  assert(mine.taps() == 4);
  assert(mine.phase() == GatherPhase::Rejoin ||
         mine.phase() == GatherPhase::Patrol);

  // Combat away from a node must not pause Patrol.
  GatherController combat;
  combat.setLoop(loop);
  player.position = at(0, 0);
  player.health = 100;
  player.inCombat = false;
  player.gatherValid = true;
  obs = {player, {}};
  obs.scan.valid = true;
  combat.start(0, player.position);
  auto patrolTick = combat.step(obs, 10, route, pick);
  assert(patrolTick.phase == GatherPhase::Patrol && patrolTick.moving);
  player.inCombat = true;
  obs.player = player;
  auto patrolCombat = combat.step(obs, 20, route, pick);
  assert(patrolCombat.phase == GatherPhase::Patrol && patrolCombat.moving);
  player.inCombat = false;
  obs.player = player;
  auto resumed = combat.step(obs, 30, route, pick);
  assert(resumed.phase == GatherPhase::Patrol && resumed.moving);

  // Distant GoToNode keeps moving through combat.
  GatherController farFight;
  farFight.setLoop(loop);
  farFight.setProfession(GatherProfession::Herbalism);
  NearbySnapshot farFightScan;
  farFightScan.valid = true;
  farFightScan.objects = {herb(31, 1617, at(30, 20))};
  player.position = at(0, 0);
  player.inCombat = false;
  obs = {player, farFightScan};
  farFight.start(0, player.position);
  auto going = farFight.step(obs, 10, route, pick);
  assert(going.phase == GatherPhase::GoToNode && going.moving);
  assert(gatherHorizontal(player.position, at(30, 20)) > 6.0f);
  player.inCombat = true;
  obs.player = player;
  auto goingCombat = farFight.step(obs, 20, route, pick);
  assert(goingCombat.phase == GatherPhase::GoToNode && goingCombat.moving);

  // Harvest combat fights the attacker, stays in combat past 20s, then
  // resumes the node for another DLL harvest.
  GatherController longCombat;
  longCombat.setLoop(loop);
  longCombat.setProfession(GatherProfession::Herbalism);
  NearbySnapshot harvestScan;
  harvestScan.valid = true;
  player.guid = 1;
  harvestScan.objects = {herb(32, 1617, at(4, 0)),
                         hostile(90, at(4.5f, 1), player.guid)};
  player.position = at(3, 0);
  player.health = 100;
  player.inCombat = false;
  player.gatherValid = true;
  player.mounted = false;
  obs = {player, harvestScan};
  obs.harvestStopped = true;
  longCombat.start(0, player.position);
  longCombat.step(obs, 10, route, pick);
  assert(longCombat.phase() == GatherPhase::Harvest);
  player.inCombat = true;
  obs.player = player;
  auto stillPaused = longCombat.step(obs, 20, route, pick);
  assert(stillPaused.phase == GatherPhase::Combat && !stillPaused.moving);
  assert(stillPaused.attack && stillPaused.attackGuid == 90);
  assert(stillPaused.faceNode);
  assert(std::abs(stillPaused.face.x - 4.5f) < 0.01f);
  stillPaused = longCombat.step(obs, 25000, route, pick);
  assert(stillPaused.stopReason.empty());
  assert(stillPaused.phase == GatherPhase::Combat && !stillPaused.moving);
  stillPaused = longCombat.step(obs, 45000, route, pick);
  assert(stillPaused.stopReason.empty());
  assert(longCombat.phase() == GatherPhase::Combat);
  player.inCombat = false;
  obs.player = player;
  auto waiting = longCombat.step(obs, 45050, route, pick);
  assert(waiting.arrivedHold && !waiting.moving);
  obs.scan.playerGuid = player.guid;
  obs.scan.timeMs = 45100;
  auto afterCombat = longCombat.step(obs, 45100, route, pick);
  assert(afterCombat.stopReason.empty());
  assert(afterCombat.phase == GatherPhase::Harvest);
  assert(longCombat.targetGuid() == 32);
  assert(!afterCombat.attack);

  // GoToNode within 6 yd pauses for combat, then returns to the node if the
  // fight pulled the character slightly away.
  GatherController nearFight;
  nearFight.setLoop(loop);
  nearFight.setProfession(GatherProfession::Herbalism);
  NearbySnapshot nearScan;
  nearScan.valid = true;
  nearScan.objects = {herb(33, 1617, at(10, 0)),
                      hostile(93, at(5.2f, 0.4f), 1)};
  player.position = at(4.5f, 0);
  player.inCombat = false;
  player.health = 100;
  obs = {player, nearScan};
  obs.harvestStopped = true;
  nearFight.start(0, player.position);
  nearFight.step(obs, 10, route, pick);
  assert(nearFight.phase() == GatherPhase::GoToNode);
  assert(gatherHorizontal(player.position, at(10, 0)) <= 6.0f);
  player.inCombat = true;
  obs.player = player;
  auto nearPaused = nearFight.step(obs, 20, route, pick);
  assert(nearPaused.phase == GatherPhase::Combat && !nearPaused.moving);
  assert(!nearPaused.interact);
  player.position = at(4.0f, 0);
  player.inCombat = false;
  obs.player = player;
  obs.scan.playerGuid = player.guid;
  obs.scan.timeMs = 30;
  auto nearResume = nearFight.step(obs, 30, route, pick);
  assert(nearResume.phase == GatherPhase::GoToNode ||
         nearResume.phase == GatherPhase::Harvest);
  assert(nearFight.targetGuid() == 33);

  // If the node despawns during harvest combat, rejoin the loop.
  GatherController goneNode;
  goneNode.setLoop(loop);
  goneNode.setProfession(GatherProfession::Herbalism);
  NearbySnapshot goneScan;
  goneScan.valid = true;
  goneScan.objects = {herb(34, 1617, at(4, 0)),
                      hostile(94, at(3.4f, 0.3f), 1)};
  player.position = at(3, 0);
  player.inCombat = false;
  obs = {player, goneScan};
  obs.harvestStopped = true;
  goneNode.start(0, player.position);
  goneNode.step(obs, 10, route, pick);
  assert(goneNode.phase() == GatherPhase::Harvest);
  player.inCombat = true;
  obs.player = player;
  goneNode.step(obs, 20, route, pick);
  assert(goneNode.phase() == GatherPhase::Combat);
  goneScan.objects.clear();
  obs.scan = goneScan;
  player.inCombat = false;
  obs.player = player;
  obs.scan.playerGuid = player.guid;
  obs.scan.timeMs = 30;
  assert(goneNode.step(obs, 30, route, pick).arrivedHold);
  obs.scan.timeMs = 2250;
  auto goneResume = goneNode.step(obs, 2250, route, pick);
  assert(goneResume.phase == GatherPhase::Rejoin ||
         goneResume.phase == GatherPhase::Patrol);

  player.health = 0;
  player.inCombat = true;
  obs.player = player;
  auto died = longCombat.step(obs, 45200, route, pick);
  assert(!died.stopReason.empty());

  // Rejoin plans a Detour route once on entry, then steers to the cache.
  GatherController rejoinCtrl;
  rejoinCtrl.setLoop(loop);
  player.position = at(20, -10);
  player.health = 100;
  player.inCombat = false;
  obs = {player, {}};
  obs.scan.valid = true;
  int rejoinRoutes = 0;
  auto countingRoute = [&](Position a, Position b) {
    ++rejoinRoutes;
    RouteResult r;
    r.complete = true;
    r.distance = gatherHorizontal(a, b);
    r.points = {a, b};
    return r;
  };
  rejoinCtrl.start(0, player.position);
  rejoinCtrl.step(obs, 10, countingRoute, pick);
  player.inCombat = true;
  obs.player = player;
  auto rejoinCombat = rejoinCtrl.step(obs, 20, countingRoute, pick);
  assert(rejoinCombat.phase != GatherPhase::Combat);
  rejoinCtrl.abandonAndAdvance(25, "Test rejoin after leaving a node.");
  player.inCombat = false;
  obs.player = player;
  auto rejoinTick = rejoinCtrl.step(obs, 30, countingRoute, pick);
  assert(rejoinTick.phase == GatherPhase::Rejoin);
  assert(rejoinRoutes >= 1);
  int afterEntry = rejoinRoutes;
  for (uint64_t t = 80; t <= 400; t += 50) {
    player.inCombat = true;
    obs.player = player;
    rejoinTick = rejoinCtrl.step(obs, t, countingRoute, pick);
    assert(rejoinTick.phase == GatherPhase::Rejoin);
    assert(rejoinTick.moving);
  }
  assert(rejoinRoutes == afterEntry);

  // Close-range harvest: walking inside 2.2 yd still starts Harvest.
  GatherController close;
  close.setLoop(loop);
  close.setProfession(GatherProfession::Herbalism);
  NearbySnapshot closeScan;
  closeScan.valid = true;
  closeScan.objects = {herb(21, 1617, at(4, 0))};
  player.position = at(3, 0);
  player.health = 100;
  player.inCombat = false;
  obs = {player, closeScan};
  obs.harvestStopped = true;
  close.start(0, player.position);
  auto closeTick = close.step(obs, 10, route, pick);
  if (close.phase() != GatherPhase::Harvest) {
    player.position = at(3.0f, 0);
    obs.player = player;
    closeTick = close.step(obs, 60, route, pick);
  }
  assert(gatherHorizontal(player.position, at(4, 0)) <= 1.01f);
  assert(close.phase() == GatherPhase::Harvest);

  // Live object-manager nodes beyond the old 90 yd cap remain eligible.
  GatherController farNode;
  farNode.setLoop(loop);
  farNode.setProfession(GatherProfession::Herbalism);
  NearbySnapshot farScan;
  farScan.valid = true;
  farScan.objects = {herb(22, 1617, at(120, 0))};
  player.position = at(0, 0);
  obs = {player, farScan};
  farNode.start(0, player.position);
  auto farTick = farNode.step(obs, 10, route, pick);
  assert(farTick.phase == GatherPhase::GoToNode ||
         farTick.phase == GatherPhase::Harvest);
  assert(farNode.targetGuid() == 22);

  // Stuck recoveries skip the node and keep the loop alive.
  GatherController stuck;
  stuck.setLoop(loop);
  stuck.setProfession(GatherProfession::Herbalism);
  NearbySnapshot stuckScan;
  stuckScan.valid = true;
  stuckScan.objects = {herb(23, 1617, at(30, 20))};
  player.position = at(0, 0);
  obs = {player, stuckScan};
  stuck.start(0, player.position);
  stuck.step(obs, 10, route, pick);
  assert(stuck.phase() == GatherPhase::GoToNode);
  uint64_t stuckNow = 10;
  for (int n = 0; n < 6; ++n) {
    stuckNow += 46000;
    auto stuckTick = stuck.step(obs, stuckNow, route, pick);
    assert(stuckTick.stopReason.empty());
    stuckNow += 1600;
    stuckTick = stuck.step(obs, stuckNow, route, pick);
    assert(stuckTick.stopReason.empty());
    assert(stuck.phase() != GatherPhase::Idle);
  }

  // Skipped nodes expire so a respawned herb can be targeted again.
  GatherController skipExpire;
  skipExpire.setLoop(loop);
  skipExpire.setProfession(GatherProfession::Herbalism);
  NearbySnapshot skipScan;
  skipScan.valid = true;
  skipScan.objects = {herb(24, 1617, at(4, 0))};
  player.position = at(3, 0);
  player.facing = 0;
  player.castingSpellId = 0;
  player.lootOpen = false;
  obs = {player, skipScan};
  obs.harvestStopped = true;
  skipExpire.start(0, player.position);
  skipExpire.step(obs, 10, route, pick);
  assert(skipExpire.phase() == GatherPhase::Harvest);
  player.castingSpellId = 2366;
  obs.player = player;
  skipExpire.step(obs, 40, route, pick);
  player.castingSpellId = 0;
  player.lootOpen = true;
  obs.player = player;
  skipExpire.step(obs, 80, route, pick);
  player.lootOpen = false;
  obs.player = player;
  skipExpire.step(obs, 120, route, pick);
  assert(skipExpire.phase() == GatherPhase::Rejoin ||
         skipExpire.phase() == GatherPhase::Patrol);
  player.position = at(3, 0);
  obs.player = player;
  auto stillSkipped = skipExpire.step(obs, 200, route, pick);
  assert(stillSkipped.phase != GatherPhase::GoToNode &&
         stillSkipped.phase != GatherPhase::Harvest);
  auto afterExpire = skipExpire.step(obs, 90200, route, pick);
  assert(afterExpire.phase == GatherPhase::GoToNode ||
         afterExpire.phase == GatherPhase::Harvest);
  assert(skipExpire.targetGuid() == 24);

  // GameObject memory fixture.
  std::map<uint32_t, unsigned char> memory;
  auto put = [&](uint32_t a, auto v) {
    auto *p = reinterpret_cast<unsigned char *>(&v);
    for (size_t i = 0; i < sizeof(v); ++i)
      memory[a + i] = p[i];
  };
  MemoryRead read = [&](uint32_t a, void *out, size_t size) {
    auto *p = static_cast<unsigned char *>(out);
    for (size_t i = 0; i < size; ++i) {
      auto it = memory.find(a + i);
      if (it == memory.end())
        return false;
      p[i] = it->second;
    }
    return true;
  };
  ClientState fixturePlayer;
  fixturePlayer.valid = true;
  fixturePlayer.guid = 123;
  fixturePlayer.position = at(-400, 2211, 42);
  put(0xc79ce0, uint32_t(0x100000));
  put(0x102ed0, uint32_t(0x200000));
  put(0x2000c0, fixturePlayer.guid);
  put(0x2000ac, uint32_t(0x300000));
  put(0x300008, uint32_t(0x300100));
  put(0x300014, uint32_t(5));
  put(0x300030, uint64_t(77));
  put(0x30003c, uint32_t(0));
  put(0x3000e0, uint64_t(0));
  put(0x3000e8, Position{-398, 2212, 42});
  put(0x300100, uint64_t(77));
  put(0x30010c, uint32_t(1618));
  put(0x300120, uint32_t(301));
  put(0x300124, uint32_t(0));
  put(0x300138, uint32_t(1));
  put(0x300144, uint32_t(1 | (3 << 8)));
  auto objects = readNearbyObjects(read, 0x400000, fixturePlayer, 1000);
  assert(objects.valid && objects.types[5] == 1 && objects.objects.size() == 1);
  assert(objects.objects[0].entry == 1618 && objects.objects[0].goType == 3 &&
         objects.objects[0].goState == 1 && objects.objects[0].positioned);

  // Optional gather fields on the player object.
  put(0x2000cc, uint32_t(0));
  put(0x400030, uint64_t(123));
  put(0x400014, uint32_t(4));
  put(0x40003c, uint32_t(0));
  put(0x400790, uint64_t(0));
  put(0x400798, Position{-400, 2211, 42});
  put(0x4007a8, 1.0f);
  put(0x400008, uint32_t(0x500000));
  put(0x400a6c, uint32_t(2366));
  put(0x400a80, uint32_t(0));
  put(0x500060, uint32_t(17000));
  put(0x500080, uint32_t(21000));
  put(0x5000d8, uint32_t(80));
  put(0x5000ec, uint32_t(0x80000));
  put(0x500114, uint32_t(0));
  put(0x2000ac, uint32_t(0x400000));
  uint32_t cached = 0;
  auto live = readClientState(read, 0x400000, cached);
  assert(live.valid && live.gatherValid && live.castingSpellId == 2366 &&
         live.inCombat && live.mapIdValid && live.mapId == 0);

  HarvestStopGate gate;
  Position still{0, 0, 0};
  assert(!gate.update(still, 0, 50));
  assert(!gate.update(still, 50, 50));
  assert(!gate.update(still, 100, 50));
  assert(!gate.update(still, 150, 50));
  assert(gate.update(still, 250, 50));
  HarvestStopGate wall;
  assert(!wall.update(still, 1000, 0));
  assert(!wall.update(still, 1100, 0));
  assert(wall.update(still, 1310, 0));
  HarvestStopGate timeout;
  Position drift{0, 0, 0};
  timeout.update(drift, 0, 0);
  drift.x = 1.0f;
  assert(!timeout.update(drift, 400, 0));
  drift.x = 2.0f;
  assert(timeout.update(drift, 1600, 0));
  assert(timeout.timedOut && timeout.waitedMs >= 1500);
  HarvestStopGate moving;
  moving.update(still, 0, 50);
  Position moved{0.2f, 0, 0};
  assert(!moving.update(moved, 50, 50));
  HarvestStopGate stationaryLong;
  stationaryLong.update(still, 0, 50);
  for (uint64_t t = 50; t <= 2000; t += 50)
    stationaryLong.update(still, t, 50);
  assert(stationaryLong.ready());
  assert(!stationaryLong.timedOut);
  assert(stationaryLong.speed == 0.f && stationaryLong.displacement == 0.f);
  assert(stationaryLong.update(still, 5750, 50));
  assert(!stationaryLong.timedOut);
  HarvestStopGate landed;
  Position falling{5318.69f, 4297.3f, -132.0f};
  landed.update(falling, 1000, 50);
  falling.z = -133.877f;
  assert(!landed.update(falling, 1400, 50));
  assert(landed.update(falling, 1650, 50));
  assert(landed.ready());
  assert(landed.speed == 0.f && landed.displacement == 0.f);
  assert(slopeStall({0, 0, 10}, {0.1f, 0, 10.5f}));
  assert(!slopeStall({0, 0, 10}, {1.5f, 0, 10.5f}));
  Position back{};
  assert(downhillBackoffPoint({{0, 0, 8}, {3, 0, 9}, {6, 0, 11}}, {6, 0, 11},
                              back));
  assert(back.z < 11.f);

  PatrolLoop bend;
  bend.setPoints({at(0, 0), at(20, 0), at(20, 4), at(0, 4), at(0, 0.5f)});
  auto behind = bend.project(at(1, 0.2f));
  auto forward = bend.projectForward(at(1, 0.2f), 30.f, 40.f);
  assert(behind.valid && forward.valid);
  assert(forward.s + 0.01f >= 30.f || bend.forwardDelta(30.f, forward.s) <= 40.f);
  assert(bend.forwardDelta(30.f, forward.s) < bend.length() * 0.5f);

  GatherFilter all;
  all.herbs = all.mining = all.chests = all.skinning = true;
  NearbyObject chest = herb(4, 2843, at(8, 0));
  NearbyObject corpse;
  corpse.guid = 5;
  corpse.type = 3;
  corpse.entry = 299;
  corpse.position = at(9, 0);
  corpse.positioned = true;
  corpse.unitMetaValid = true;
  corpse.health = 0;
  corpse.level = 8;
  corpse.unitFlags = unitFlagSkinnable;
  corpse.dynamicFlags = unitDynDead;
  NearbySnapshot extra;
  extra.valid = true;
  extra.objects = {herb(1, 1618, at(4, 0)), herb(2, 1731, at(6, 0)), chest,
                   corpse};
  auto gathered = collectHarvestNodes(extra, all);
  assert(gathered.size() == 4);
  GatherSkills low;
  low.readable = true;
  low.herbalism = 1;
  low.mining = 1;
  low.skinning = 1;
  auto skilled = collectHarvestNodes(extra, all, low);
  assert(skilled.size() == 4);
  low.mining = 1;
  low.herbalism = 1;
  NearbySnapshot highVein = extra;
  highVein.objects[1].entry = 1732; // tin needs 65
  assert(collectHarvestNodes(highVein, all, low).size() == 3);
  low.skinning = 0;
  auto noSkin = collectHarvestNodes(extra, all, low);
  assert(noSkin.size() == 3);
  GatherFilter herbsOnly;
  herbsOnly.herbs = true;
  herbsOnly.mining = herbsOnly.chests = herbsOnly.skinning = false;
  assert(collectHarvestNodes(extra, herbsOnly).size() == 1);
  assert(aggroRadiusYards(80, 80) == 20.f);
  assert(aggroRadiusYards(80, 70) == 10.f);
  assert(aggroRadiusYards(10, 80) == 45.f);
  assert(aggroRadiusYards(80, 1) == 5.f);
  assert(mobDetourAcceptable(100.f, 150.f));
  assert(!mobDetourAcceptable(100.f, 170.f));
  assert(isHarvestSpell(8613) && isHarvestSpell(50305));

  auto finishHerbHarvest = [&](GatherController &ctrl, ClientState &who,
                               GatherObservation &view, uint64_t &when) {
    who.facing = std::atan2(0.f - who.position.y, 4.f - who.position.x);
    who.castingSpellId = 0;
    who.lootOpen = false;
    who.mounted = false;
    view.player = who;
    view.harvestStopped = true;
    ctrl.step(view, when, route, pick);
    when += 40;
    who.castingSpellId = 2366;
    view.player = who;
    ctrl.step(view, when, route, pick);
    when += 40;
    who.castingSpellId = 0;
    who.lootOpen = true;
    view.player = who;
    ctrl.step(view, when, route, pick);
    when += 40;
    who.lootOpen = false;
    view.player = who;
    return ctrl.step(view, when, route, pick);
  };

  // Mounted arrival dismounts before harvest instead of stalling.
  GatherController dismount;
  dismount.setLoop(loop);
  dismount.setProfession(GatherProfession::Herbalism);
  dismount.setMountEnabled(true);
  NearbySnapshot mountScan;
  mountScan.valid = true;
  mountScan.objects = {herb(41, 1617, at(4, 0))};
  player.position = at(3, 0);
  player.health = 100;
  player.inCombat = false;
  player.mounted = true;
  player.castingSpellId = 0;
  player.lootOpen = false;
  player.gatherValid = true;
  obs = {player, mountScan};
  obs.harvestStopped = true;
  dismount.start(0, player.position);
  auto mountedArrive = dismount.step(obs, 10, route, pick);
  assert(dismount.phase() == GatherPhase::Dismount);
  assert(!mountedArrive.interact);
  assert(mountedArrive.mount);
  assert(!mountedArrive.moving);
  player.mounted = false;
  obs.player = player;
  auto afterDismount = dismount.step(obs, 60, route, pick);
  assert(dismount.phase() == GatherPhase::Harvest);
  assert(!afterDismount.mount);
  player.facing = std::atan2(0.f - player.position.y, 4.f - player.position.x);
  obs.player = player;
  auto harvestAfterDismount = dismount.step(obs, 110, route, pick);
  assert(harvestAfterDismount.interact ||
         dismount.phase() == GatherPhase::Harvest);

  // After a finished harvest, remount before rejoining travel.
  GatherController remount;
  remount.setLoop(loop);
  remount.setProfession(GatherProfession::Herbalism);
  remount.setMountEnabled(true);
  mountScan.objects = {herb(42, 1617, at(4, 0))};
  player.position = at(3, 0);
  player.mounted = false;
  player.inCombat = false;
  player.castingSpellId = 0;
  player.lootOpen = false;
  obs = {player, mountScan};
  obs.harvestStopped = true;
  remount.start(0, player.position);
  remount.step(obs, 10, route, pick);
  assert(remount.phase() == GatherPhase::Harvest);
  uint64_t remountAt = 40;
  auto harvested = finishHerbHarvest(remount, player, obs, remountAt);
  assert(remount.phase() == GatherPhase::Remount);
  assert(!harvested.moving);
  assert(harvested.mount);
  obs.harvestStopped = false;
  auto waitStill = remount.step(obs, remountAt + 20, route, pick);
  assert(remount.phase() == GatherPhase::Remount);
  assert(!waitStill.mount);
  assert(!waitStill.moving);
  obs.harvestStopped = true;
  player.castingSpellId = 1001;
  obs.player = player;
  auto mounting = remount.step(obs, remountAt + 80, route, pick);
  assert(remount.phase() == GatherPhase::Remount);
  assert(!mounting.mount);
  player.castingSpellId = 0;
  player.mounted = true;
  obs.player = player;
  auto mountedTravel = remount.step(obs, remountAt + 120, route, pick);
  assert(mountedTravel.phase == GatherPhase::Rejoin ||
         mountedTravel.phase == GatherPhase::Patrol);
  assert(!mountedTravel.mount);

  // Interrupted mount casts retry, then fall back so gathering never sticks.
  GatherController interrupted;
  interrupted.setLoop(loop);
  interrupted.setProfession(GatherProfession::Herbalism);
  interrupted.setMountEnabled(true);
  mountScan.objects = {herb(43, 1617, at(4, 0))};
  player.position = at(3, 0);
  player.mounted = false;
  player.inCombat = false;
  player.castingSpellId = 0;
  obs = {player, mountScan};
  obs.harvestStopped = true;
  interrupted.start(0, player.position);
  interrupted.step(obs, 10, route, pick);
  remountAt = 40;
  auto firstMount = finishHerbHarvest(interrupted, player, obs, remountAt);
  assert(interrupted.phase() == GatherPhase::Remount);
  assert(firstMount.mount);
  player.castingSpellId = 1001;
  obs.player = player;
  interrupted.step(obs, remountAt + 40, route, pick);
  player.castingSpellId = 0;
  player.mounted = false;
  obs.player = player;
  auto interruptedTick = interrupted.step(obs, remountAt + 80, route, pick);
  assert(interrupted.phase() == GatherPhase::Remount);
  auto retryMount = interrupted.step(obs, remountAt + 120, route, pick);
  assert(retryMount.mount);
  auto mountTimeout = interrupted.step(obs, remountAt + 6200, route, pick);
  assert(mountTimeout.phase == GatherPhase::Rejoin ||
         mountTimeout.phase == GatherPhase::Patrol);
  assert(interrupted.phase() != GatherPhase::Idle);

  // Multi-tap veins remount only after the last tap.
  GatherController veinMount;
  veinMount.setLoop(loop);
  veinMount.setProfession(GatherProfession::Mining);
  veinMount.setMountEnabled(true);
  NearbySnapshot veinMountScan;
  veinMountScan.valid = true;
  veinMountScan.objects = {herb(44, 1731, at(8, 0))};
  player.position = at(0, 0);
  player.facing = 0;
  player.mounted = false;
  player.castingSpellId = 0;
  player.lootOpen = false;
  obs = {player, veinMountScan};
  obs.harvestStopped = true;
  veinMount.start(0, player.position);
  veinMount.step(obs, 10, route, pick);
  Position veinApproach;
  assert(planApproachPoint(player.position, at(8, 0), pick, veinApproach));
  if (veinMount.phase() != GatherPhase::Harvest) {
    player.position = veinApproach;
    obs.player = player;
    veinMount.step(obs, 20, route, pick);
  }
  assert(veinMount.phase() == GatherPhase::Harvest);
  uint64_t veinAt = 30;
  for (int n = 0; n < 4; ++n) {
    player.facing =
        std::atan2(0.f - player.position.y, 8.f - player.position.x);
    player.castingSpellId = 0;
    player.lootOpen = false;
    obs.player = player;
    veinMount.step(obs, veinAt, route, pick);
    veinAt += 50;
    player.castingSpellId = 2575;
    obs.player = player;
    veinMount.step(obs, veinAt, route, pick);
    veinAt += 50;
    player.castingSpellId = 0;
    player.lootOpen = true;
    obs.player = player;
    veinMount.step(obs, veinAt, route, pick);
    veinAt += 50;
    player.lootOpen = false;
    obs.player = player;
    auto tapDone = veinMount.step(obs, veinAt, route, pick);
    veinAt += 50;
    if (n < 3) {
      assert(veinMount.phase() == GatherPhase::Harvest);
      assert(!tapDone.mount);
    }
  }
  assert(veinMount.taps() == 4);
  assert(veinMount.phase() == GatherPhase::Remount);

  // Combat during remount fights at the node, then remounts or rejoins.
  GatherController combatMount;
  combatMount.setLoop(loop);
  combatMount.setProfession(GatherProfession::Herbalism);
  combatMount.setMountEnabled(true);
  mountScan.objects = {herb(45, 1617, at(4, 0)),
                       hostile(91, at(3.5f, 1), player.guid)};
  player.position = at(3, 0);
  player.mounted = false;
  player.inCombat = false;
  player.castingSpellId = 0;
  player.lootOpen = false;
  obs = {player, mountScan};
  obs.harvestStopped = true;
  combatMount.start(0, player.position);
  combatMount.step(obs, 10, route, pick);
  remountAt = 40;
  finishHerbHarvest(combatMount, player, obs, remountAt);
  assert(combatMount.phase() == GatherPhase::Remount);
  player.inCombat = true;
  obs.player = player;
  auto combatSkip = combatMount.step(obs, remountAt + 20, route, pick);
  assert(combatSkip.phase == GatherPhase::Combat);
  assert(!combatSkip.mount);
  assert(combatSkip.attack && combatSkip.attackGuid == 91);
  player.inCombat = false;
  obs.player = player;
  auto afterRemountCombat = combatMount.step(obs, remountAt + 40, route, pick);
  assert(afterRemountCombat.phase == GatherPhase::Remount ||
         afterRemountCombat.phase == GatherPhase::Rejoin ||
         afterRemountCombat.phase == GatherPhase::Patrol);

  // Combat during a mount cast fights instead of waiting forever.
  GatherController combatCast;
  combatCast.setLoop(loop);
  combatCast.setProfession(GatherProfession::Herbalism);
  combatCast.setMountEnabled(true);
  mountScan.objects = {herb(46, 1617, at(4, 0)),
                       hostile(92, at(3.5f, 1), player.guid)};
  player.position = at(3, 0);
  player.mounted = false;
  player.inCombat = false;
  obs = {player, mountScan};
  obs.harvestStopped = true;
  combatCast.start(0, player.position);
  combatCast.step(obs, 10, route, pick);
  remountAt = 40;
  finishHerbHarvest(combatCast, player, obs, remountAt);
  player.castingSpellId = 1001;
  player.inCombat = true;
  obs.player = player;
  auto combatCastTick = combatCast.step(obs, remountAt + 60, route, pick);
  assert(combatCastTick.phase == GatherPhase::Combat);
  player.castingSpellId = 0;
  player.inCombat = false;
  obs.player = player;

  // Unset mount key disables auto-mount and remount, and a mounted stall
  // times out instead of hanging forever.
  GatherController noMount;
  noMount.setLoop(loop);
  noMount.setProfession(GatherProfession::Herbalism);
  noMount.setMountEnabled(false);
  mountScan.objects = {herb(47, 1617, at(4, 0))};
  player.position = at(3, 0);
  player.mounted = false;
  player.inCombat = false;
  player.castingSpellId = 0;
  player.lootOpen = false;
  obs = {player, mountScan};
  obs.harvestStopped = true;
  noMount.start(0, player.position);
  noMount.step(obs, 10, route, pick);
  remountAt = 40;
  auto noMountDone = finishHerbHarvest(noMount, player, obs, remountAt);
  assert(noMount.phase() == GatherPhase::Rejoin ||
         noMount.phase() == GatherPhase::Patrol);
  assert(!noMountDone.mount);

  GatherController mountedNoKey;
  mountedNoKey.setLoop(loop);
  mountedNoKey.setProfession(GatherProfession::Herbalism);
  mountedNoKey.setMountEnabled(false);
  mountScan.objects = {herb(48, 1617, at(4, 0))};
  player.position = at(3, 0);
  player.mounted = true;
  obs = {player, mountScan};
  obs.harvestStopped = true;
  mountedNoKey.start(0, player.position);
  auto mountedWait = mountedNoKey.step(obs, 10, route, pick);
  assert(mountedNoKey.phase() == GatherPhase::Harvest);
  assert(!mountedWait.mount);
  assert(!mountedWait.interact);
  auto mountedTimeout = mountedNoKey.step(obs, 4100, route, pick);
  assert(mountedTimeout.phase == GatherPhase::Rejoin ||
         mountedTimeout.phase == GatherPhase::Patrol);
  assert(!mountedTimeout.mount);
  player.mounted = false;

  // Mounted combat at the node dismounts, startattacks the mob hitting the
  // player, faces it, waits for combat to end, then harvests again.
  GatherController nodeFight;
  nodeFight.setLoop(loop);
  nodeFight.setProfession(GatherProfession::Herbalism);
  nodeFight.setMountEnabled(true);
  NearbySnapshot fightScan;
  fightScan.valid = true;
  fightScan.objects = {herb(49, 1617, at(4, 0)),
                       hostile(80, at(8, 0), 999),
                       hostile(81, at(3.2f, 0.4f), player.guid)};
  player.position = at(3, 0);
  player.health = 100;
  player.guid = 1;
  player.inCombat = false;
  player.mounted = true;
  player.castingSpellId = 0;
  player.lootOpen = false;
  player.gatherValid = true;
  obs = {player, fightScan};
  obs.harvestStopped = true;
  nodeFight.start(0, player.position);
  nodeFight.step(obs, 10, route, pick);
  assert(nodeFight.phase() == GatherPhase::Dismount);
  player.inCombat = true;
  obs.player = player;
  auto fightMount = nodeFight.step(obs, 20, route, pick);
  assert(fightMount.phase == GatherPhase::Combat);
  assert(fightMount.mount);
  assert(!fightMount.attack);
  assert(!fightMount.interact);
  player.mounted = false;
  obs.player = player;
  auto fightAttack = nodeFight.step(obs, 40, route, pick);
  assert(fightAttack.phase == GatherPhase::Combat);
  assert(!fightAttack.mount);
  assert(fightAttack.attack && fightAttack.attackGuid == 81);
  assert(fightAttack.faceNode);
  assert(std::abs(fightAttack.face.x - 3.2f) < 0.01f);
  auto stillFighting = nodeFight.step(obs, 80, route, pick);
  assert(stillFighting.phase == GatherPhase::Combat);
  assert(!stillFighting.attack);
  player.inCombat = false;
  obs.player = player;
  obs.scan.playerGuid = player.guid;
  obs.scan.timeMs = 120;
  auto resumeHarvest = nodeFight.step(obs, 120, route, pick);
  assert(resumeHarvest.phase == GatherPhase::Harvest);
  assert(nodeFight.targetGuid() == 49);
  player.facing =
      std::atan2(0.f - player.position.y, 4.f - player.position.x);
  obs.player = player;
  auto harvestAgain = nodeFight.step(obs, 160, route, pick);
  assert(harvestAgain.phase == GatherPhase::Harvest);
  assert(resumeHarvest.interact || harvestAgain.interact);
  assert(!harvestAgain.attack);

  NearbySnapshot pickScan;
  pickScan.valid = true;
  pickScan.objects = {hostile(80, at(8, 0), 999),
                      hostile(81, at(3.2f, 0.4f), 1),
                      hostile(82, at(2.5f, 0), 0)};
  pickScan.objects[2].unitFlags = 0x80000;
  const NearbyObject *chosen =
      findAttackingMob(pickScan, 1, at(3, 0));
  assert(chosen && chosen->guid == 81);

  // Huge outdoor detours are rejected; a nearby reasonable node wins.
  assert(!gatherDetourAcceptable(166.2f, 627.1f));
  assert(gatherDetourAcceptable(166.2f, 172.3f));
  assert(gatherDetourAcceptable(0.8f, 1.0f));
  GatherController detourPick;
  detourPick.setLoop(loop);
  detourPick.setProfession(GatherProfession::Herbalism);
  NearbySnapshot detourScan;
  detourScan.valid = true;
  detourScan.objects = {herb(90, 1617, at(166, 0)), herb(91, 1618, at(40, 0))};
  player.position = at(0, 0);
  obs = {player, detourScan};
  auto wildDetour = [](Position a, Position b) {
    RouteResult r;
    r.complete = true;
    r.distance = gatherHorizontal(a, b) * 3.8f;
    r.straightDistance = gatherHorizontal(a, b);
    r.points = {a, b};
    return r;
  };
  auto mixedRoute = [&](Position a, Position b) {
    if (gatherHorizontal(b, at(166, 0)) < 1.f)
      return wildDetour(a, b);
    RouteResult r;
    r.complete = true;
    r.distance = gatherHorizontal(a, b);
    r.straightDistance = r.distance;
    r.points = {a, b};
    return r;
  };
  detourPick.start(0, player.position);
  auto detourTick = detourPick.step(obs, 20, mixedRoute, pick);
  assert(detourPick.targetGuid() == 91);
  assert(detourTick.phase == GatherPhase::GoToNode ||
         detourTick.phase == GatherPhase::Harvest);

  GatherController onlyWild;
  onlyWild.setLoop(loop);
  onlyWild.setProfession(GatherProfession::Herbalism);
  onlyWild.start(0, player.position);
  auto wildTick = onlyWild.step(obs, 20, wildDetour, pick);
  assert(onlyWild.targetGuid() == 0);
  assert(wildTick.phase == GatherPhase::Patrol);

  // Arrival is 3D distance to the node, not 2D horizontal range.
  assert(gatherAtNodeArrival(at(4.4f, 0), at(0, 0), at(4.4f, 0)));
  assert(!gatherAtNodeArrival(at(5.1f, 0), at(0, 0), at(5.1f, 0)));
  assert(!gatherNeedsNodeRoute(at(4.4f, 0), at(0, 0), at(4.4f, 0)));
  assert(gatherNeedsNodeRoute(at(5.1f, 0), at(0, 0), at(5.1f, 0)));
  assert(gatherNeedsNodeRoute(at(20, 0), at(0, 0), at(4, 0)));
  // Live slope case: 4.9 yd horizontal and +3.35 yd uphill is 5.97 yd in 3D.
  Position slopePlayer{4.94f, 0.f, 10.f};
  Position slopeNode{0.f, 0.f, 13.35f};
  assert(std::fabs(gatherHorizontal(slopePlayer, slopeNode) - 4.94f) < 0.01f);
  assert(std::fabs(gatherDistance3d(slopePlayer, slopeNode) - 5.97f) < 0.02f);
  assert(!gatherAtNodeArrival(slopePlayer, slopeNode, slopePlayer));
  assert(gatherNeedsNodeRoute(slopePlayer, slopeNode, slopePlayer));
  GatherController approachArrive;
  approachArrive.setLoop(loop);
  approachArrive.setProfession(GatherProfession::Herbalism);
  NearbySnapshot approachScan;
  approachScan.valid = true;
  approachScan.objects = {herb(92, 1617, at(0, 0))};
  player.position = at(20, 0);
  obs = {player, approachScan};
  approachArrive.start(0, player.position);
  approachArrive.step(obs, 10, route, pick);
  assert(approachArrive.phase() == GatherPhase::GoToNode);
  player.position = approachArrive.approachPosition();
  obs.player = player;
  auto arrivedApproach = approachArrive.step(obs, 40, route, pick);
  assert(arrivedApproach.phase == GatherPhase::Harvest ||
         arrivedApproach.phase == GatherPhase::Dismount);
  player.position = at(5.15f, 0);
  obs.player = player;
  GatherController farArrive;
  farArrive.setLoop(loop);
  farArrive.setProfession(GatherProfession::Herbalism);
  farArrive.start(0, at(20, 0));
  NearbySnapshot farArriveScan;
  farArriveScan.valid = true;
  farArriveScan.objects = {herb(192, 1617, at(0, 0))};
  obs.scan = farArriveScan;
  obs.player = player;
  farArrive.step(obs, 10, route, pick);
  player.position = at(5.15f, 0);
  obs.player = player;
  auto stillGoing = farArrive.step(obs, 40, route, pick);
  assert(stillGoing.phase == GatherPhase::GoToNode);
  obs.scan = approachScan;

  // A committed node that leaves the 180 yd scan stays targeted from the last
  // known pose instead of silently rejoining.
  GatherController holdScan;
  holdScan.setLoop(loop);
  holdScan.setProfession(GatherProfession::Herbalism);
  NearbySnapshot holdNodes;
  holdNodes.valid = true;
  holdNodes.objects = {herb(93, 1617, at(30, 0))};
  player.position = at(0, 0);
  obs = {player, holdNodes};
  holdScan.start(0, player.position);
  holdScan.step(obs, 10, route, pick);
  assert(holdScan.targetGuid() == 93);
  player.position = at(210, 0);
  obs.player = player;
  holdNodes.objects.clear();
  obs.scan = holdNodes;
  auto held = holdScan.step(obs, 40, route, pick);
  assert(holdScan.targetGuid() == 93);
  assert(held.phase == GatherPhase::GoToNode);

  // Vein harvested, re-tap clears sawCast, then the node despawns: leave
  // Harvest and remount instead of clicking forever.
  GatherController veinGone;
  veinGone.setLoop(loop);
  veinGone.setProfession(GatherProfession::Mining);
  veinGone.setMountEnabled(true);
  NearbySnapshot veinGoneScan;
  veinGoneScan.valid = true;
  veinGoneScan.objects = {herb(101, 1731, at(8, 0))};
  player.position = at(4.2f, 0);
  player.facing = 0;
  player.mounted = false;
  player.inCombat = false;
  player.castingSpellId = 0;
  player.lootOpen = false;
  player.health = 100;
  player.gatherValid = true;
  player.lootReadable = true;
  obs = {player, veinGoneScan};
  obs.harvestStopped = true;
  veinGone.start(0, player.position);
  veinGone.step(obs, 10, route, pick);
  if (veinGone.phase() != GatherPhase::Harvest) {
    player.position = at(4.2f, 0);
    obs.player = player;
    veinGone.step(obs, 20, route, pick);
  }
  assert(veinGone.phase() == GatherPhase::Harvest);
  player.facing = std::atan2(0.f - player.position.y, 8.f - player.position.x);
  obs.player = player;
  auto veinClick = veinGone.step(obs, 40, route, pick);
  if (!veinClick.interact)
    veinClick = veinGone.step(obs, 50, route, pick);
  assert(veinGone.harvestAttempted() || veinClick.interact);
  player.castingSpellId = 2575;
  obs.player = player;
  veinGone.step(obs, 80, route, pick);
  player.castingSpellId = 0;
  player.lootOpen = true;
  obs.player = player;
  veinGone.step(obs, 120, route, pick);
  player.lootOpen = false;
  obs.player = player;
  auto veinRetap = veinGone.step(obs, 160, route, pick);
  assert(veinGone.phase() == GatherPhase::Harvest);
  assert(veinRetap.interact);
  assert(!veinGone.sawCast());
  veinGoneScan.objects.clear();
  obs.scan = veinGoneScan;
  auto veinDespawn = veinGone.step(obs, 200, route, pick);
  assert(veinGone.phase() == GatherPhase::Remount ||
         veinGone.phase() == GatherPhase::Rejoin);
  assert(veinDespawn.phase != GatherPhase::Harvest);
  assert(veinGone.completedHarvests() >= 1);

  // Node despawns after an interact even when no cast was seen.
  GatherController noCastGone;
  noCastGone.setLoop(loop);
  noCastGone.setProfession(GatherProfession::Herbalism);
  noCastGone.setMountEnabled(true);
  NearbySnapshot noCastScan;
  noCastScan.valid = true;
  noCastScan.objects = {herb(102, 1617, at(4, 0))};
  player.position = at(3, 0);
  player.facing = std::atan2(0.f - player.position.y, 4.f - player.position.x);
  player.castingSpellId = 0;
  player.lootOpen = false;
  player.mounted = false;
  obs = {player, noCastScan};
  obs.harvestStopped = true;
  noCastGone.start(0, player.position);
  noCastGone.step(obs, 10, route, pick);
  assert(noCastGone.phase() == GatherPhase::Harvest);
  auto firstClick = noCastGone.step(obs, 40, route, pick);
  if (!firstClick.interact)
    firstClick = noCastGone.step(obs, 50, route, pick);
  assert(noCastGone.harvestAttempted() || firstClick.interact);
  noCastScan.objects.clear();
  obs.scan = noCastScan;
  auto goneAfterClick = noCastGone.step(obs, 80, route, pick);
  assert(goneAfterClick.phase == GatherPhase::Remount ||
         goneAfterClick.phase == GatherPhase::Rejoin);
  assert(noCastGone.phase() != GatherPhase::Harvest);

  // Facing must not re-arm interact every tick while waiting for a cast.
  GatherController clickOnce;
  clickOnce.setLoop(loop);
  clickOnce.setProfession(GatherProfession::Herbalism);
  NearbySnapshot clickScan;
  clickScan.valid = true;
  clickScan.objects = {herb(103, 1617, at(4, 0))};
  player.position = at(3, 0);
  player.facing = std::atan2(0.f - player.position.y, 4.f - player.position.x);
  player.castingSpellId = 0;
  player.lootOpen = false;
  obs = {player, clickScan};
  obs.harvestStopped = true;
  clickOnce.start(0, player.position);
  auto arriveClick = clickOnce.step(obs, 10, route, pick);
  assert(clickOnce.phase() == GatherPhase::Harvest);
  int interactTicks = arriveClick.interact ? 1 : 0;
  bool prevInteract = arriveClick.interact;
  for (uint64_t when = 40; when <= 400; when += 40) {
    auto waitCast = clickOnce.step(obs, when, route, pick);
    if (waitCast.interact) {
      ++interactTicks;
      assert(!prevInteract);
    }
    prevInteract = waitCast.interact;
    assert(clickOnce.phase() == GatherPhase::Harvest);
  }
  assert(interactTicks == 1);
  assert(clickOnce.harvestAttempted());

  // Far-away patrol join starts at the player, so the motion route is not
  // a 760 yd lateral snap onto the loop.
  PatrolLoop farLoop;
  farLoop.setPoints({at(-9546, 254), at(-9500, 254), at(-9500, 300),
                     at(-9546, 300)});
  Position farPlayer = at(-8865.2f, 591.9f);
  auto rawSlice = sliceLoopForward(farLoop, farPlayer, 0.f);
  assert(!rawSlice.empty());
  assert(std::hypot(rawSlice.front().x - farPlayer.x,
                    rawSlice.front().y - farPlayer.y) > 100.f);
  auto joined = joinPatrolFromPlayer(farLoop, farPlayer, 0.f);
  assert(joined.size() >= 2);
  assert(std::hypot(joined.front().x - farPlayer.x,
                    joined.front().y - farPlayer.y) < 0.2f);
  assert(patrolLoopLateral(farLoop, farPlayer, 0.f) > 100.f);

  auto zig = prunePathZigzags({at(0, 0), at(0.2f, 0), at(1.2f, 0.1f),
                               at(1.3f, 1.4f), at(1.1f, 0.2f), at(4, 0)});
  assert(zig.size() < 6);
  assert(zig.size() >= 2);

  MovementDiag diag;
  diag.reset("gather");
  diag.event(1, "harvest", "method dll result pending");
  diag.event(1, "harvest-attempt", "dll harvest call 1");
  diag.event(2, "harvest-attempt", "dll harvest call 2");
  diag.event(3, "harvest-done", "completed node");
  diag.event(4, "jump", "stall jump");
  assert(diag.harvests() == 1);
  assert(diag.harvestAttempts() == 2);
  assert(diag.unsticks() == 1);
  assert(diag.jumps() == 1);

  // Unmounted travel remounts on Patrol / Rejoin / far GoToNode.
  GatherController travelMount;
  travelMount.setLoop(loop);
  travelMount.setProfession(GatherProfession::Herbalism);
  travelMount.setMountEnabled(true);
  player.position = at(0, 0);
  player.mounted = false;
  player.inCombat = false;
  player.castingSpellId = 0;
  player.lootOpen = false;
  player.gatherValid = true;
  obs = {player, {}};
  obs.scan.valid = true;
  obs.harvestStopped = true;
  travelMount.start(0, player.position);
  auto patrolRemount = travelMount.step(obs, 10, route, pick);
  assert(travelMount.phase() == GatherPhase::Remount);
  assert(!patrolRemount.moving);
  player.mounted = true;
  obs.player = player;
  auto afterTravelMount = travelMount.step(obs, 40, route, pick);
  assert(afterTravelMount.phase == GatherPhase::Patrol ||
         afterTravelMount.phase == GatherPhase::Rejoin);

  GatherController rejoinMount;
  rejoinMount.setLoop(loop);
  rejoinMount.setMountEnabled(true);
  player.position = at(20, -10);
  player.mounted = false;
  player.inCombat = false;
  obs = {player, {}};
  obs.scan.valid = true;
  obs.harvestStopped = true;
  rejoinMount.start(0, player.position);
  rejoinMount.abandonAndAdvance(10, "Test rejoin remount.");
  auto rejoinRemount = rejoinMount.step(obs, 20, route, pick);
  assert(rejoinMount.phase() == GatherPhase::Remount);
  assert(!rejoinRemount.moving);

  GatherController farNodeMount;
  farNodeMount.setLoop(loop);
  farNodeMount.setProfession(GatherProfession::Herbalism);
  farNodeMount.setMountEnabled(true);
  NearbySnapshot farMountScan;
  farMountScan.valid = true;
  farMountScan.objects = {herb(104, 1617, at(30, 0))};
  player.position = at(0, 0);
  player.mounted = false;
  player.inCombat = false;
  obs = {player, farMountScan};
  obs.harvestStopped = true;
  farNodeMount.start(0, player.position);
  auto farRemount = farNodeMount.step(obs, 10, route, pick);
  assert(farNodeMount.phase() == GatherPhase::Remount);
  assert(!farRemount.interact);

  // Do not remount in combat, while harvesting, already mounted, or close
  // to the node.
  GatherController noTravelMount;
  noTravelMount.setLoop(loop);
  noTravelMount.setProfession(GatherProfession::Herbalism);
  noTravelMount.setMountEnabled(true);
  player.position = at(0, 0);
  player.mounted = false;
  player.inCombat = true;
  obs = {player, {}};
  obs.scan.valid = true;
  noTravelMount.start(0, player.position);
  auto combatPatrol = noTravelMount.step(obs, 10, route, pick);
  assert(combatPatrol.phase == GatherPhase::Patrol);
  player.inCombat = false;
  player.mounted = true;
  obs.player = player;
  auto mountedPatrol = noTravelMount.step(obs, 20, route, pick);
  assert(mountedPatrol.phase == GatherPhase::Patrol);

  GatherController closeNodeMount;
  closeNodeMount.setLoop(loop);
  closeNodeMount.setProfession(GatherProfession::Herbalism);
  closeNodeMount.setMountEnabled(true);
  NearbySnapshot closeMountScan;
  closeMountScan.valid = true;
  closeMountScan.objects = {herb(105, 1617, at(4, 0))};
  player.position = at(3, 0);
  player.mounted = false;
  player.inCombat = false;
  player.castingSpellId = 0;
  obs = {player, closeMountScan};
  obs.harvestStopped = true;
  closeNodeMount.start(0, player.position);
  closeNodeMount.step(obs, 10, route, pick);
  assert(closeNodeMount.phase() == GatherPhase::Harvest ||
         closeNodeMount.phase() == GatherPhase::GoToNode);
  player.facing = std::atan2(0.f - player.position.y, 4.f - player.position.x);
  player.castingSpellId = 2366;
  obs.player = player;
  auto harvestingMount = closeNodeMount.step(obs, 40, route, pick);
  assert(harvestingMount.phase == GatherPhase::Harvest);
  assert(!harvestingMount.mount);

  // Failed travel mounts back off instead of immediately retrying.
  GatherController mountBackoff;
  mountBackoff.setLoop(loop);
  mountBackoff.setMountEnabled(true);
  player.position = at(0, 0);
  player.mounted = false;
  player.inCombat = false;
  player.castingSpellId = 0;
  obs = {player, {}};
  obs.scan.valid = true;
  obs.harvestStopped = true;
  mountBackoff.start(0, player.position);
  mountBackoff.step(obs, 10, route, pick);
  assert(mountBackoff.phase() == GatherPhase::Remount);
  auto mountTimeoutTravel = mountBackoff.step(obs, 6100, route, pick);
  assert(mountTimeoutTravel.phase == GatherPhase::Patrol ||
         mountTimeoutTravel.phase == GatherPhase::Rejoin);
  auto duringBackoff = mountBackoff.step(obs, 6200, route, pick);
  assert(duringBackoff.phase != GatherPhase::Remount);
  auto afterBackoff = mountBackoff.step(obs, 14200, route, pick);
  assert(afterBackoff.phase == GatherPhase::Remount);

  // HarvestOutOfRange steps toward the node instead of standing still.
  GatherController closeIn;
  closeIn.setLoop(loop);
  closeIn.setProfession(GatherProfession::Mining);
  NearbySnapshot closeInScan;
  closeInScan.valid = true;
  closeInScan.objects = {herb(210, 1731, at(0, 0))};
  player.position = at(2.4f, 0);
  player.facing = 0;
  player.mounted = false;
  player.inCombat = false;
  player.castingSpellId = 0;
  player.lootOpen = false;
  player.gatherValid = true;
  obs = {player, closeInScan};
  obs.harvestStopped = true;
  closeIn.start(0, player.position);
  closeIn.step(obs, 10, route, pick);
  if (closeIn.phase() != GatherPhase::Harvest) {
    player.position = closeIn.approachPosition();
    obs.player = player;
    closeIn.step(obs, 20, route, pick);
  }
  assert(closeIn.phase() == GatherPhase::Harvest);
  obs.dllHarvestGuid = 210;
  obs.dllHarvestResult = HarvestOutOfRange;
  player.position = at(4.2f, 0);
  obs.player = player;
  auto stepCloser = closeIn.step(obs, 40, route, pick);
  assert(stepCloser.phase == GatherPhase::Harvest);
  assert(stepCloser.moving);
  assert(!stepCloser.interact);
  assert(std::fabs(stepCloser.goal.x) < 0.01f &&
         std::fabs(stepCloser.goal.y) < 0.01f);

  // Out-of-range combat steps toward the attacker before startattack.
  GatherController meleeFight;
  meleeFight.setLoop(loop);
  meleeFight.setProfession(GatherProfession::Herbalism);
  NearbySnapshot meleeFightScan;
  meleeFightScan.valid = true;
  meleeFightScan.objects = {herb(211, 1617, at(4, 0)),
                            hostile(82, at(12, 0), 1)};
  player.position = at(3, 0);
  player.guid = 1;
  player.inCombat = true;
  player.mounted = false;
  obs = {player, meleeFightScan};
  obs.harvestStopped = true;
  meleeFight.start(0, player.position);
  meleeFight.step(obs, 10, route, pick);
  player.position = at(3.2f, 0);
  obs.player = player;
  auto fightClose = meleeFight.step(obs, 30, route, pick);
  if (meleeFight.phase() != GatherPhase::Combat) {
    player.inCombat = true;
    obs.player = player;
    fightClose = meleeFight.step(obs, 40, route, pick);
  }
  assert(meleeFight.phase() == GatherPhase::Combat);
  assert(fightClose.moving);
  assert(fightClose.attack && fightClose.attackGuid == 82);
  assert(std::fabs(fightClose.goal.x - 12.f) < 0.01f);

  // Loot left open must not silence the harvest watchdog.
  GatherController lootWatch;
  lootWatch.setLoop(loop);
  lootWatch.setProfession(GatherProfession::Herbalism);
  NearbySnapshot lootScan;
  lootScan.valid = true;
  lootScan.objects = {herb(212, 1617, at(4, 0))};
  player.position = at(3, 0);
  player.inCombat = false;
  player.castingSpellId = 0;
  player.lootOpen = false;
  player.lootReadable = true;
  obs = {player, lootScan};
  obs.harvestStopped = true;
  obs.dllHarvestResult = HarvestIdle;
  obs.dllHarvestGuid = 0;
  lootWatch.start(0, player.position);
  lootWatch.step(obs, 10, route, pick);
  player.facing = std::atan2(0.f - player.position.y, 4.f - player.position.x);
  obs.player = player;
  lootWatch.step(obs, 40, route, pick);
  player.castingSpellId = 2366;
  obs.player = player;
  lootWatch.step(obs, 80, route, pick);
  player.castingSpellId = 0;
  player.lootOpen = true;
  obs.player = player;
  lootWatch.step(obs, 120, route, pick);
  auto lootTimeout = lootWatch.step(obs, 8200, route, pick);
  assert(lootTimeout.phase == GatherPhase::Rejoin ||
         lootTimeout.phase == GatherPhase::Patrol ||
         lootTimeout.phase == GatherPhase::Remount);

  // DLL retry gate: no per-tick spam, no guid=0 after leaving a node.
  DllHarvestRetryGate retryGate;
  Position nodePos = at(0, 0);
  Position stand = at(4.9f, 0);
  assert(!retryGate.shouldIssue(0, 100, stand, nodePos, true));
  retryGate.noteIssued(55, 100, stand, nodePos);
  retryGate.noteResult(HarvestOutOfRange);
  assert(!retryGate.shouldIssue(55, 162, stand, nodePos, false));
  assert(retryGate.shouldIssue(55, 700, stand, nodePos, false));
  Position closer = at(3.4f, 0);
  assert(retryGate.shouldIssue(55, 200, closer, nodePos, false));
  int issued = 1;
  for (uint64_t t = 162; t <= 162 + 62 * 20; t += 62) {
    if (retryGate.shouldIssue(55, t, stand, nodePos, false)) {
      ++issued;
      retryGate.noteIssued(55, t, stand, nodePos);
      retryGate.noteResult(HarvestOutOfRange);
    }
  }
  assert(issued < 6);
  assert(issued >= 2);
  retryGate.noteTarget(0);
  assert(!retryGate.retry);
  assert(!retryGate.shouldIssue(0, 800, stand, nodePos, true));
  assert(!retryGate.shouldIssue(0, 900, stand, nodePos, false));

  assert(gatherHoldRouteWhileAirborne(true, 0, 1000));
  assert(gatherHoldRouteWhileAirborne(false, 1000, 1500));
  assert(!gatherHoldRouteWhileAirborne(false, 1000, 1900));
  assert(!gatherHoldRouteWhileAirborne(false, 0, 1000));

  MovementDiag gapDiag;
  gapDiag.reset("gather");
  gapDiag.heartbeat(1000);
  assert(gapDiag.heartbeat(1600) == 600);
  assert(gapDiag.tickGaps() == 0);
  assert(gapDiag.heartbeat(4000) == 2400);
  assert(gapDiag.tickGaps() == 1);
  assert(gapDiag.maxTickGapMs() == 2400);

  // Flying gather: takeoff, scan a ground node from altitude, descend, remount.
  GatherController flyGather;
  PatrolLoop flyLoop;
  flyLoop.setPoints({at(0, 0, 30), at(80, 0, 32), at(80, 80, 28), at(0, 80, 30)});
  flyGather.setLoop(flyLoop);
  flyGather.setProfession(GatherProfession::Herbalism);
  flyGather.setMountEnabled(true);
  flyGather.setFlyingRoute(true);
  NearbySnapshot flyScan;
  flyScan.valid = true;
  player.position = at(0, 0, 8);
  player.mounted = false;
  player.flying = false;
  player.inCombat = false;
  player.castingSpellId = 0;
  player.lootOpen = false;
  player.gatherValid = true;
  obs = {player, flyScan};
  obs.harvestStopped = true;
  obs.flying = false;
  assert(flyGather.start(0, player.position));
  auto flyTick = flyGather.step(obs, 10, route, pick);
  assert(flyGather.phase() == GatherPhase::Takeoff);
  assert(flyTick.mount);
  player.mounted = true;
  obs.player = player;
  flyTick = flyGather.step(obs, 60, route, pick);
  assert(flyTick.ascend);
  player.flying = true;
  player.position = at(0, 0, 30);
  obs.player = player;
  obs.flying = true;
  flyTick = flyGather.step(obs, 200, route, pick);
  assert(flyGather.phase() == GatherPhase::Patrol ||
         flyGather.phase() == GatherPhase::Takeoff);
  flyScan.objects = {herb(77, 1618, at(20, 0, 4))};
  obs.scan = flyScan;
  player.position = at(8, 0, 30);
  obs.player = player;
  flyTick = flyGather.step(obs, 400, route, pick);
  assert(flyGather.phase() == GatherPhase::Descend ||
         flyGather.targetGuid() == 77);
  player.position = at(20, 0, 16);
  obs.player = player;
  flyTick = flyGather.step(obs, 800, route, pick);
  assert(flyTick.descend || flyTick.mount ||
         flyGather.phase() == GatherPhase::Descend ||
         flyGather.phase() == GatherPhase::Dismount);
  player.flying = false;
  player.mounted = false;
  player.position = at(20, 0, 4);
  obs.player = player;
  obs.flying = false;
  flyTick = flyGather.step(obs, 1200, route, pick);
  assert(flyGather.phase() == GatherPhase::Harvest ||
         flyGather.phase() == GatherPhase::Descend ||
         flyGather.phase() == GatherPhase::Dismount);
  if (flyGather.phase() == GatherPhase::Harvest) {
    player.castingSpellId = 2366;
    obs.player = player;
    flyGather.step(obs, 1300, route, pick);
    player.castingSpellId = 0;
    player.lootOpen = true;
    obs.player = player;
    flyGather.step(obs, 1400, route, pick);
    player.lootOpen = false;
    flyScan.objects.clear();
    obs.scan = flyScan;
    obs.player = player;
    flyTick = flyGather.step(obs, 2500, route, pick);
    assert(flyGather.phase() == GatherPhase::Remount ||
           flyGather.phase() == GatherPhase::Takeoff);
    player.mounted = true;
    obs.player = player;
    flyTick = flyGather.step(obs, 2700, route, pick);
    assert(flyGather.phase() == GatherPhase::Takeoff ||
           flyGather.phase() == GatherPhase::Patrol || flyTick.ascend);
  }

  // Druid Flight Form: mounted stays false while can_fly is true. Remount
  // must not press the form key, and takeoff must ascend instead of toggling.
  GatherController formGather;
  formGather.setLoop(flyLoop);
  formGather.setProfession(GatherProfession::Herbalism);
  formGather.setMountEnabled(true);
  formGather.setFlyingRoute(true);
  player.mounted = false;
  player.canFly = true;
  player.flying = false;
  player.position = at(20, 0, 4);
  player.castingSpellId = 0;
  player.lootOpen = false;
  obs = {player, flyScan};
  obs.harvestStopped = true;
  obs.flying = false;
  flyScan.objects.clear();
  obs.scan = flyScan;
  assert(formGather.start(0, player.position));
  auto formTick = formGather.step(obs, 10, route, pick);
  assert(formGather.phase() == GatherPhase::Takeoff);
  assert(!formTick.mount);
  assert(formTick.ascend);
  player.flying = true;
  player.position = at(20, 0, 20);
  obs.player = player;
  obs.flying = true;
  formTick = formGather.step(obs, 80, route, pick);
  assert(!formTick.mount);

  formGather.stop();
  formGather.setLoop(flyLoop);
  formGather.setFlyingRoute(true);
  formGather.setMountEnabled(true);
  flyScan.objects = {herb(88, 1618, at(20, 0, 4))};
  player.flying = false;
  player.canFly = true;
  player.mounted = false;
  player.position = at(20, 0, 4);
  obs = {player, flyScan};
  obs.harvestStopped = true;
  obs.flying = false;
  formGather.start(0, player.position);
  formTick = formGather.step(obs, 20, route, pick);
  if (formGather.phase() == GatherPhase::Takeoff) {
    player.flying = true;
    obs.player = player;
    obs.flying = true;
    formGather.step(obs, 40, route, pick);
  }
  player.flying = false;
  player.canFly = true;
  player.mounted = false;
  player.position = at(20, 0, 4);
  obs.player = player;
  obs.flying = false;
  formGather.step(obs, 80, route, pick);
  if (formGather.phase() == GatherPhase::Harvest) {
    player.castingSpellId = 2366;
    obs.player = player;
    formGather.step(obs, 120, route, pick);
    player.castingSpellId = 0;
    player.lootOpen = true;
    obs.player = player;
    formGather.step(obs, 160, route, pick);
    player.lootOpen = false;
    flyScan.objects.clear();
    obs.scan = flyScan;
    obs.player = player;
    formTick = formGather.step(obs, 1200, route, pick);
    assert(formGather.phase() != GatherPhase::Remount);
    assert(!formTick.mount);
    assert(formGather.phase() == GatherPhase::Takeoff ||
           formGather.phase() == GatherPhase::Patrol);
    formTick = formGather.step(obs, 1260, route, pick);
    assert(!formTick.mount);
    assert(formTick.ascend || formGather.phase() == GatherPhase::Takeoff);
  }

  // After harvest at (20,0), flying rejoin/takeoff must aim near the loop,
  // not a 25% lookahead thousands of yards ahead.
  GatherController rejoinGather;
  PatrolLoop longLoop;
  longLoop.setPoints({at(0, 0, 20), at(400, 0, 20), at(400, 400, 20),
                      at(0, 400, 20)});
  rejoinGather.setLoop(longLoop);
  rejoinGather.setFlyingRoute(true);
  rejoinGather.setMountEnabled(true);
  player.canFly = true;
  player.flying = true;
  player.mounted = false;
  player.position = at(20, 0, 20);
  obs = {player, flyScan};
  obs.flying = true;
  obs.harvestStopped = true;
  rejoinGather.start(0, player.position);
  rejoinGather.step(obs, 10, route, pick);
  auto goal = rejoinGather.patrolGoal();
  assert(gatherDistance3d(player.position, goal) < 80.f);

  // Distant aggro at a harvest node is ignored: keep the DLL harvest and leave.
  GatherController farAggro;
  farAggro.setLoop(loop);
  farAggro.setProfession(GatherProfession::Herbalism);
  NearbySnapshot farAggroScan;
  farAggroScan.valid = true;
  farAggroScan.objects = {herb(301, 1617, at(4, 0)),
                          hostile(95, at(20, 0), 1)};
  player.position = at(3, 0);
  player.guid = 1;
  player.inCombat = true;
  player.mounted = false;
  player.castingSpellId = 0;
  player.lootOpen = false;
  player.gatherValid = true;
  obs = {player, farAggroScan};
  obs.harvestStopped = true;
  farAggro.start(0, player.position);
  farAggro.step(obs, 10, route, pick);
  auto distantTick = farAggro.step(obs, 40, route, pick);
  assert(farAggro.phase() == GatherPhase::Harvest);
  assert(!distantTick.attack);
  player.facing = std::atan2(0.f - player.position.y, 4.f - player.position.x);
  obs.player = player;
  distantTick = farAggro.step(obs, 80, route, pick);
  assert(farAggro.phase() == GatherPhase::Harvest);
  assert(distantTick.interact || distantTick.faceNode);

  // Close aggro on top of the player still fights.
  GatherController closeAggro;
  closeAggro.setLoop(loop);
  closeAggro.setProfession(GatherProfession::Herbalism);
  NearbySnapshot closeAggroScan;
  closeAggroScan.valid = true;
  closeAggroScan.objects = {herb(302, 1617, at(4, 0)),
                            hostile(96, at(4.2f, 0.5f), 1)};
  player.position = at(3, 0);
  player.inCombat = true;
  obs = {player, closeAggroScan};
  obs.harvestStopped = true;
  closeAggro.start(0, player.position);
  closeAggro.step(obs, 10, route, pick);
  auto closeAggroTick = closeAggro.step(obs, 40, route, pick);
  assert(closeAggro.phase() == GatherPhase::Combat);
  assert(closeAggroTick.attack && closeAggroTick.attackGuid == 96);
  player.inCombat = false;

  // Flying progress must wrap the Sholazar seam instead of orbiting wp1.
  GatherController seam;
  auto sholazarProfile = loadGathererProfileFile("data/routes/sholazar_flying.xml");
  PatrolLoop sholazar;
  assert(applyGathererProfile(sholazarProfile, sholazar));
  seam.setLoop(sholazar);
  seam.setFlyingRoute(true);
  seam.setMountEnabled(true);
  player.position = {4718.56f, 4339.783f, 41.7f};
  player.flying = true;
  player.canFly = true;
  player.mounted = false;
  player.inCombat = false;
  obs = {player, {}};
  obs.scan.valid = true;
  obs.flying = true;
  seam.start(0, player.position);
  seam.step(obs, 10, route, pick);
  player.position = {4821.723f, 4173.634f, 7.2f};
  obs.player = player;
  seam.step(obs, 80, route, pick);
  assert(seam.progress() < 80.f);
  auto seamGoal = seam.patrolGoal();
  assert(gatherHorizontal(player.position, seamGoal) > 8.f);
  player.position = {4804.31f, 4196.179f, 9.8f};
  obs.player = player;
  seam.step(obs, 140, route, pick);
  assert(seam.progress() > 20.f);

  // Underground / cave nodes are ignored on flying routes.
  GatherController cave;
  cave.setLoop(flyLoop);
  cave.setFlyingRoute(true);
  cave.setProfession(GatherProfession::Mining);
  cave.setUndergroundFilter([](Position node) { return node.z < -40.f; });
  NearbySnapshot caveScan;
  caveScan.valid = true;
  caveScan.objects = {herb(401, 1731, at(20, 0, -80)),
                      herb(402, 1731, at(24, 0, 4))};
  caveScan.objects[0].goType = 3;
  caveScan.objects[1].goType = 3;
  player.position = at(8, 0, 30);
  player.flying = true;
  player.canFly = true;
  obs = {player, caveScan};
  obs.flying = true;
  cave.start(0, player.position);
  cave.step(obs, 10, route, pick);
  cave.step(obs, 40, route, pick);
  assert(cave.targetGuid() == 402);

  // Flight Form must drop before mining, stay on for herbs, then re-enter.
  GatherController mineForm;
  mineForm.setLoop(flyLoop);
  mineForm.setFlyingRoute(true);
  mineForm.setProfession(GatherProfession::Mining);
  mineForm.setMountEnabled(true);
  NearbySnapshot mineFormScan;
  mineFormScan.valid = true;
  mineFormScan.objects = {herb(501, 1731, at(20, 0, 4))};
  mineFormScan.objects[0].goType = 3;
  player.position = at(20, 0, 4);
  player.facing = 0;
  player.mounted = false;
  player.canFly = true;
  player.flying = false;
  player.castingSpellId = 0;
  player.lootOpen = false;
  player.inCombat = false;
  player.gatherValid = true;
  obs = {player, mineFormScan};
  obs.harvestStopped = true;
  obs.flying = false;
  mineForm.start(0, player.position);
  auto mineTick = mineForm.step(obs, 10, route, pick);
  if (mineForm.phase() == GatherPhase::Takeoff ||
      mineForm.phase() == GatherPhase::Descend ||
      mineForm.phase() == GatherPhase::GoToNode) {
    mineTick = mineForm.step(obs, 40, route, pick);
  }
  assert(mineForm.phase() == GatherPhase::Dismount);
  assert(mineTick.mount);
  assert(!mineTick.interact);
  player.canFly = false;
  obs.player = player;
  mineTick = mineForm.step(obs, 80, route, pick);
  assert(mineForm.phase() == GatherPhase::Harvest);
  assert(!mineTick.mount);
  player.facing = std::atan2(0.f - player.position.y, 20.f - player.position.x);
  obs.player = player;
  mineTick = mineForm.step(obs, 120, route, pick);
  if (!mineTick.interact)
    mineTick = mineForm.step(obs, 150, route, pick);
  assert(mineTick.interact || mineForm.harvestAttempted());
  player.castingSpellId = 2575;
  obs.player = player;
  mineForm.step(obs, 180, route, pick);
  player.castingSpellId = 0;
  player.lootOpen = true;
  obs.player = player;
  mineForm.step(obs, 220, route, pick);
  player.lootOpen = false;
  mineFormScan.objects.clear();
  obs.scan = mineFormScan;
  obs.player = player;
  mineTick = mineForm.step(obs, 280, route, pick);
  assert(mineForm.phase() == GatherPhase::Remount);
  assert(mineTick.mount);
  player.canFly = true;
  obs.player = player;
  mineTick = mineForm.step(obs, 340, route, pick);
  assert(mineForm.phase() == GatherPhase::Takeoff ||
         mineForm.phase() == GatherPhase::Patrol);
  assert(!mineTick.mount);

  GatherController flyMine;
  flyMine.setLoop(flyLoop);
  flyMine.setFlyingRoute(true);
  flyMine.setProfession(GatherProfession::Mining);
  flyMine.setMountEnabled(true);
  NearbySnapshot flyMineScan;
  flyMineScan.valid = true;
  flyMineScan.objects = {herb(502, 1731, at(20, 0, 4))};
  flyMineScan.objects[0].goType = 3;
  player.position = at(20, 0, 4);
  player.mounted = false;
  player.canFly = true;
  player.flying = true;
  obs = {player, flyMineScan};
  obs.flying = true;
  obs.harvestStopped = true;
  flyMine.start(0, player.position);
  auto flyMineTick = flyMine.step(obs, 10, route, pick);
  if (flyMine.phase() == GatherPhase::Takeoff)
    flyMineTick = flyMine.step(obs, 40, route, pick);
  assert(flyMine.phase() == GatherPhase::Descend);
  assert(!flyMineTick.mount);
  assert(!flyMineTick.interact);
  player.flying = false;
  obs.player = player;
  obs.flying = false;
  flyMineTick = flyMine.step(obs, 80, route, pick);
  assert(flyMine.phase() == GatherPhase::Dismount);
  assert(flyMineTick.mount);

  GatherController herbForm;
  herbForm.setLoop(flyLoop);
  herbForm.setFlyingRoute(true);
  herbForm.setProfession(GatherProfession::Herbalism);
  herbForm.setMountEnabled(true);
  NearbySnapshot herbFormScan;
  herbFormScan.valid = true;
  herbFormScan.objects = {herb(502, 1618, at(20, 0, 4))};
  player.position = at(20, 0, 4);
  player.mounted = false;
  player.canFly = true;
  player.flying = false;
  player.castingSpellId = 0;
  player.lootOpen = false;
  obs = {player, herbFormScan};
  obs.harvestStopped = true;
  obs.flying = false;
  herbForm.start(0, player.position);
  auto herbTick = herbForm.step(obs, 10, route, pick);
  if (herbForm.phase() != GatherPhase::Harvest)
    herbTick = herbForm.step(obs, 40, route, pick);
  assert(herbForm.phase() == GatherPhase::Harvest);
  assert(!herbTick.mount);
  player.facing = std::atan2(0.f - player.position.y, 20.f - player.position.x);
  obs.player = player;
  herbTick = herbForm.step(obs, 80, route, pick);
  if (!herbTick.interact)
    herbTick = herbForm.step(obs, 110, route, pick);
  assert(herbTick.interact || herbForm.harvestAttempted());
  assert(player.canFly);
  player.castingSpellId = 2366;
  obs.player = player;
  herbForm.step(obs, 140, route, pick);
  player.castingSpellId = 0;
  player.lootOpen = true;
  obs.player = player;
  herbForm.step(obs, 180, route, pick);
  player.lootOpen = false;
  herbFormScan.objects.clear();
  obs.scan = herbFormScan;
  obs.player = player;
  herbTick = herbForm.step(obs, 240, route, pick);
  assert(herbForm.phase() != GatherPhase::Remount);
  assert(!herbTick.mount);
  assert(herbForm.phase() == GatherPhase::Takeoff ||
         herbForm.phase() == GatherPhase::Patrol);

  // Flight Form hovering 2–3 yd above an herb is still flying. Stay in
  // Descend/Land until touchdown, then harvest without dropping form.
  GatherController hoverHerb;
  hoverHerb.setLoop(flyLoop);
  hoverHerb.setFlyingRoute(true);
  hoverHerb.setProfession(GatherProfession::Herbalism);
  hoverHerb.setMountEnabled(true);
  NearbySnapshot hoverHerbScan;
  hoverHerbScan.valid = true;
  hoverHerbScan.objects = {herb(503, 1618, at(20, 0, 4))};
  player.position = at(20, 0, 6.5f);
  player.mounted = false;
  player.canFly = true;
  player.flying = true;
  player.castingSpellId = 0;
  player.lootOpen = false;
  player.inCombat = false;
  player.gatherValid = true;
  obs = {player, hoverHerbScan};
  obs.harvestStopped = true;
  obs.flying = true;
  hoverHerb.start(0, player.position);
  auto hoverTick = hoverHerb.step(obs, 10, route, pick);
  if (hoverHerb.phase() == GatherPhase::Takeoff)
    hoverTick = hoverHerb.step(obs, 40, route, pick);
  hoverTick = hoverHerb.step(obs, 80, route, pick);
  assert(hoverHerb.phase() == GatherPhase::Descend);
  assert(hoverTick.descend);
  assert(!hoverTick.mount);
  assert(!hoverTick.interact);
  // A missing scan while descending must neither abandon a live herb
  // immediately nor attempt to harvest from an old observation.
  auto lost = hoverHerb;
  auto gap = obs;
  gap.scan.objects.clear();
  gap.scan.complete = true;
  gap.scan.timeMs = 90;
  auto heldNode = hoverHerb.step(gap,90,route,pick);
  assert(heldNode.recheckingNode && !heldNode.interact && !heldNode.moving);
  assert(hoverHerb.targetGuid() == 503);
  assert(lost.step(gap,90,route,pick).recheckingNode);
  gap.scan.timeMs = 810;
  assert(!lost.step(gap,810,route,pick).recheckingNode);
  assert(lost.targetGuid() == 0);
  obs.scan.timeMs = 110;
  assert(!hoverHerb.step(obs,110,route,pick).recheckingNode);
  assert(hoverHerb.targetGuid() == 503);
  player.position = at(20, 0, 4);
  player.flying = false;
  player.canFly = true;
  obs.player = player;
  obs.flying = false;
  hoverTick = hoverHerb.step(obs, 120, route, pick);
  assert(hoverHerb.phase() == GatherPhase::Harvest);
  assert(!hoverTick.mount);
  assert(player.canFly);

  GatherController hoverMine;
  hoverMine.setLoop(flyLoop);
  hoverMine.setFlyingRoute(true);
  hoverMine.setProfession(GatherProfession::Mining);
  hoverMine.setMountEnabled(true);
  NearbySnapshot hoverMineScan;
  hoverMineScan.valid = true;
  hoverMineScan.objects = {herb(504, 1731, at(20, 0, 4))};
  hoverMineScan.objects[0].goType = 3;
  player.position = at(20, 0, 7);
  player.mounted = false;
  player.canFly = true;
  player.flying = true;
  obs = {player, hoverMineScan};
  obs.harvestStopped = true;
  obs.flying = true;
  hoverMine.start(0, player.position);
  auto hoverMineTick = hoverMine.step(obs, 10, route, pick);
  if (hoverMine.phase() == GatherPhase::Takeoff)
    hoverMineTick = hoverMine.step(obs, 40, route, pick);
  hoverMineTick = hoverMine.step(obs, 80, route, pick);
  assert(hoverMine.phase() == GatherPhase::Descend);
  assert(hoverMineTick.descend);
  assert(!hoverMineTick.mount);
  player.position = at(20, 0, 4);
  player.flying = false;
  player.canFly = true;
  obs.player = player;
  obs.flying = false;
  hoverMineTick = hoverMine.step(obs, 120, route, pick);
  assert(hoverMine.phase() == GatherPhase::Dismount);
  assert(hoverMineTick.mount);

  // Another player near a node, friendly or hostile, means skip that node.
  GatherController contested;
  contested.setLoop(loop);
  contested.setProfession(GatherProfession::Herbalism);
  NearbySnapshot contestedScan;
  contestedScan.valid = true;
  contestedScan.objects = {herb(601, 1617, at(8, 0)), herb(602, 1617, at(8, 18)),
                           otherPlayer(701, at(9, 0), 1),
                           otherPlayer(1, at(8, 0), 1)};
  player.guid = 1;
  player.position = at(0, 0);
  player.mounted = false;
  player.canFly = false;
  player.flying = false;
  player.inCombat = false;
  player.castingSpellId = 0;
  obs = {player, contestedScan};
  obs.harvestStopped = true;
  contested.start(0, player.position);
  contested.step(obs, 10, route, pick);
  assert(contested.targetGuid() == 602);

  GatherController hostileContest;
  hostileContest.setLoop(loop);
  hostileContest.setProfession(GatherProfession::Herbalism);
  NearbySnapshot hostileScan;
  hostileScan.valid = true;
  hostileScan.objects = {herb(603, 1617, at(8, 0)),
                         otherPlayer(702, at(8.5f, 1.f), 2)};
  obs = {player, hostileScan};
  hostileContest.start(0, player.position);
  hostileContest.step(obs, 10, route, pick);
  assert(hostileContest.targetGuid() != 603);
  assert(hostileContest.phase() == GatherPhase::Patrol ||
         hostileContest.phase() == GatherPhase::Rejoin);

  GatherController descendContest;
  descendContest.setLoop(flyLoop);
  descendContest.setFlyingRoute(true);
  descendContest.setProfession(GatherProfession::Herbalism);
  descendContest.setMountEnabled(true);
  NearbySnapshot descendScan;
  descendScan.valid = true;
  descendScan.objects = {herb(604, 1618, at(20, 0, 4))};
  player.position = at(8, 0, 30);
  player.flying = true;
  player.canFly = true;
  player.mounted = false;
  obs = {player, descendScan};
  obs.flying = true;
  descendContest.start(0, player.position);
  descendContest.step(obs, 10, route, pick);
  descendContest.step(obs, 40, route, pick);
  assert(descendContest.targetGuid() == 604);
  {
    auto grounded=descendContest;
    auto landing=obs;
    landing.flying=landing.player.flying=false;
    landing.player.position=at(-10,0,4);
    auto cmd=grounded.step(landing,60,route,pick);
    assert(!grounded.targetGuid() && cmd.phase==GatherPhase::Takeoff && !cmd.mount);
    landing.scan.objects.push_back(herb(8888,1618,at(-6,0,4)));
    cmd=grounded.step(landing,1060,route,pick);
    assert(!cmd.ascend && !cmd.mount && !grounded.targetGuid());
    cmd=grounded.step(landing,1300,route,pick);
    assert(cmd.ascend && !cmd.mount);
    assert(grounded.resumeAfterRevive(2000,landing.player.position));
    grounded.step(landing,9000,route,pick);
    assert(!grounded.targetGuid());
  }
  descendScan.objects.push_back(otherPlayer(703, at(21, 0, 4), 1));
  obs.scan = descendScan;
  auto contestTick = descendContest.step(obs, 80, route, pick);
  assert(descendContest.targetGuid() != 604);
  assert(descendContest.phase() == GatherPhase::Takeoff ||
         descendContest.phase() == GatherPhase::Patrol);
  assert(std::isfinite(contestTick.goal.x) && std::isfinite(contestTick.goal.y));
  assert(gatherHorizontal(player.position, contestTick.goal) < 200.f);
  assert(std::hypot(contestTick.goal.x, contestTick.goal.y) > 1.f);

  // Close node combat exits Flight Form before startattack.
  GatherController formFight;
  formFight.setLoop(flyLoop);
  formFight.setFlyingRoute(true);
  formFight.setProfession(GatherProfession::Herbalism);
  formFight.setMountEnabled(true);
  NearbySnapshot formFightScan;
  formFightScan.valid = true;
  formFightScan.objects = {herb(605, 1618, at(4, 0, 4)),
                           hostile(97, at(4.4f, 0.4f, 4), 1)};
  player.guid = 1;
  player.position = at(3, 0, 4);
  player.facing = 0;
  player.mounted = false;
  player.canFly = true;
  player.flying = false;
  player.inCombat = true;
  player.castingSpellId = 0;
  player.lootOpen = false;
  player.gatherValid = true;
  obs = {player, formFightScan};
  obs.harvestStopped = true;
  obs.flying = false;
  formFight.start(0, player.position);
  formFight.step(obs, 10, route, pick);
  auto formFightTick = formFight.step(obs, 40, route, pick);
  assert(formFight.phase() == GatherPhase::Combat);
  assert(formFightTick.mount);
  assert(!formFightTick.attack);
  assert(!formFightTick.faceNode);
  player.canFly = false;
  obs.player = player;
  formFightTick = formFight.step(obs, 80, route, pick);
  assert(formFight.phase() == GatherPhase::Combat);
  assert(!formFightTick.mount);
  assert(formFightTick.attack && formFightTick.attackGuid == 97);
  assert(formFightTick.faceNode);

  // A close attacker between melee and 10 yd still gets startattack.
  GatherController midFight;
  midFight.setLoop(loop);
  midFight.setProfession(GatherProfession::Herbalism);
  NearbySnapshot midScan;
  midScan.valid = true;
  midScan.objects = {herb(606, 1617, at(4, 0)), hostile(98, at(11.2f, 0), 1)};
  player.position = at(3, 0);
  player.canFly = false;
  player.mounted = false;
  player.inCombat = true;
  obs = {player, midScan};
  obs.harvestStopped = true;
  midFight.start(0, player.position);
  midFight.step(obs, 10, route, pick);
  auto midTick = midFight.step(obs, 40, route, pick);
  assert(midFight.phase() == GatherPhase::Combat);
  assert(midTick.attack && midTick.attackGuid == 98);

  // Combat with no close attacker does not sit forever.
  GatherController emptyFight;
  emptyFight.setLoop(loop);
  emptyFight.setProfession(GatherProfession::Herbalism);
  NearbySnapshot emptyScan;
  emptyScan.valid = true;
  emptyScan.objects = {herb(607, 1617, at(4, 0)), hostile(99, at(4.3f, 0), 1)};
  player.position = at(3, 0);
  player.inCombat = true;
  obs = {player, emptyScan};
  emptyFight.start(0, player.position);
  emptyFight.step(obs, 10, route, pick);
  emptyFight.step(obs, 40, route, pick);
  assert(emptyFight.phase() == GatherPhase::Combat);
  emptyScan.objects = {herb(607, 1617, at(4, 0))};
  obs.scan = emptyScan;
  obs.scan.playerGuid = player.guid;
  obs.scan.timeMs = 3000;
  auto resumedHarvest = emptyFight.step(obs, 3000, route, pick);
  assert(emptyFight.phase() != GatherPhase::Combat);
  assert(!resumedHarvest.attack);

  std::cout << "PASS: herb/ore filters, GameObject harvest flags, loop "
               "projection, diagonal rejoin wrap/unpathable fallback, "
               "harvest/multi-tap/combat transitions, cached rejoin routes, "
               "close-range harvest, skip expiry, stuck recovery, forward "
               "loop re-anchor, mount/dismount/remount lifecycle, "
               "node combat startattack/reharvest, detour rejection, "
               "approach arrival, scan-hold, stationary stop-gate, "
               "harvest despawn completion, far patrol join, travel "
               "remount backoff, 3D harvest range, out-of-range step-closer, "
               "DLL retry backoff, airborne route hold, tick-gap heartbeat, "
               "flying takeoff/descend/remount transitions, and ignoring "
               "distant aggro during node harvest, Sholazar seam wrap, "
               "underground node filtering, Flight Form exit before mining, "
               "landed Flight Form herb harvest, skipping nodes with another "
               "player nearby, and exiting Flight Form before close node combat\n";
}
