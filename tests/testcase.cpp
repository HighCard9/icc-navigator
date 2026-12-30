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
#include "gather_defense.h"
#undef NDEBUG
#include <cassert>
#ifdef NDEBUG
#error Tests require assertions
#endif
#include <iostream>
int main(){
 GatherDefense g; GatherObservation o{}; auto& p=o.player;
 p.valid=p.gatherValid=p.targetReadable=true;p.health=p.maxHealth=1000;p.guid=o.scan.playerGuid=1;
 o.scan.valid=true; NearbyObject n{};n.type=3;n.guid=2;n.health=100;n.unitMetaValid=n.positioned=true;
 n.position={5,0,0};n.targetGuid=1;o.scan.objects.push_back(n);
 std::string keys;
 auto tick=[&](uint64_t now){
  o.scan.timeMs=now;
  return g.update(o,55,now,[](std::string msg){std::cout<<msg<<"\n";},[&](int key){
   assert(!p.castingSpellId&&!p.channelSpellId);keys+=char(key);return true;
  });
 };
 assert(!tick(1000)&&keys.empty());
 p.inCombat=true;assert(!tick(1100)&&o.defenseGuid==2&&o.rangedDefense);
 p.targetGuid=2;p.facing=3;assert(!tick(1150)&&keys.empty());
 p.facing=0;assert(tick(1200)&&keys=="2");tick(1500);assert(keys=="2");
 p.castingSpellId=123;tick(2200);assert(keys=="2");
 p.castingSpellId=0;tick(2700);assert(keys=="22");
 o.scan.valid=false;tick(3500);tick(4100);assert(keys=="22");o.scan.valid=true;
 n.guid=3;o.scan.objects.push_back(n);o.scan.objects[0].health=0;tick(4200);
 assert(o.defenseGuid==3&&keys=="22");p.targetGuid=3;tick(4300);assert(keys=="222");
 p.channelSpellId=123;p.inCombat=false;tick(4500);tick(7200);assert(keys=="222");
 p.channelSpellId=0;tick(7300);tick(7800);assert(keys=="2223");
 p.castingSpellId=1;assert(tick(8000));assert(tick(11500));p.castingSpellId=0;
 assert(tick(11600));assert(!tick(11800));tick(12500);assert(keys=="2223");
 p.inCombat=true;tick(13000);o.scan.objects[1].health=0;tick(13100);tick(14500);
 assert(keys=="222323");assert(!tick(16500));tick(17500);assert(keys=="222323");
 p.inCombat=false;tick(18000);o.scan.objects[1].health=100;p.inCombat=true;tick(18200);
 p.inCombat=false;tick(18300);p.inCombat=true;tick(19000);assert(keys=="22232322");
 p.health=0;tick(19500);p.health=1000;p.inCombat=false;tick(21500);assert(keys=="22232322");
 std::cout<<"PASS targeting, facing, cast/channel, adds, kill, delayed cast, single tap, interrupted recovery and death\n";
 keys.clear(); p.inCombat=true;
 tick(23000);tick(23700);tick(24400);
 o.scan.objects[1].health=80;
 tick(25100);tick(26800);assert(keys=="222");
 tick(26900);assert(keys=="2222");
 p.castingSpellId=123;tick(27000);p.castingSpellId=0;
 tick(27600);assert(keys=="22222");
 std::cout<<"PASS backoff despite melee damage and reset on cast\n";
 return 0;
}

