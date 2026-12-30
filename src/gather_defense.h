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
#include "gather.h"
#include "defense_trace.h"
#include <cmath>
#include <string>

// No spell provider. The owner performs one ordinary key tap per accepted decision.
class GatherDefense {
  enum class Phase { Idle, Fight, Finish, WaitForCast, Done };
  Phase phase=Phase::Idle;
  uint64_t player=0,focus=0,lastTap=0,quiet=0,finishAt=0,reported=0;
  uint32_t session=0;
  bool sawCast=false;
  unsigned unconfirmed=0;
public:
  void reset(){*this=GatherDefense{};}
  bool finishing()const{return phase==Phase::Finish||phase==Phase::WaitForCast;}
  template<class Log,class Tap>
  bool update(GatherObservation& o,uint32_t pid,uint64_t now,Log log,Tap tap){
    auto& p=o.player;
    o.defenseGuid=0;o.rangedDefense=false;
    if(!p.valid||!p.gatherValid)return phase!=Phase::Idle;
    if(!pid||!p.guid||p.ghost||!p.health||p.flying||o.flying||o.falling){
      reset();return false;
    }
    if(player!=p.guid||session!=pid){reset();player=p.guid;session=pid;}
    const bool busy=p.castingSpellId||p.channelSpellId;
    const bool fresh=o.scan.valid&&o.scan.playerGuid==player&&now>=o.scan.timeMs&&now-o.scan.timeMs<=800;
    const NearbyObject* enemy=nullptr;
    float nearest=1e6f;
    bool dead=false;
    if(fresh)for(const auto& n:o.scan.objects){
      if(n.type!=3||!n.guid||!n.unitMetaValid)continue;
      if(n.guid==focus&&!unitAlive(n))dead=true;
      if(!p.inCombat||n.targetGuid!=player||!unitAlive(n)||!n.positioned||n.coldflame()||n.entry==36612)continue;
      const float d=gatherDistance3d(p.position,n.position);
      if(!(d<=30.f))continue;
      const float score=d-(n.guid==focus?32.f:0.f)-(p.targetReadable&&p.targetGuid==n.guid?1.f:0.f);
      if(score<nearest){nearest=score;enemy=&n;}
    }
    if(phase==Phase::Idle&&!enemy)return false;
    if(phase==Phase::Done&&!enemy){
      if(!p.inCombat)reset();
      return false;
    }
    if(!reported||now-reported>=1000){
      reported=now;
      std::ostringstream s;
      s<<"hp="<<p.health<<"/"<<p.maxHealth<<" combat="<<p.inCombat<<" target="<<p.targetGuid
       <<" cast="<<p.castingSpellId<<" channel="<<p.channelSpellId<<" scan_fresh="<<fresh
       <<" attacker="<<(enemy?enemy->guid:0)<<" enemy_hp="<<(enemy?enemy->health:0);
      defenseTrace().record(now,"key_combat",s.str());
    }
    if(enemy){
      if(phase!=Phase::Fight||focus!=enemy->guid){
        unconfirmed=0;
        log("Attacker selected guid="+std::to_string(enemy->guid));
      }
      phase=Phase::Fight;focus=enemy->guid;sawCast=false;quiet=0;
      o.defenseGuid=focus;o.rangedDefense=true;
      if(busy){
        if(unconfirmed)log("Cast/channel observed after key 2, spell="+
          std::to_string(p.castingSpellId?p.castingSpellId:p.channelSpellId));
        unconfirmed=0;
        return true;
      }
      // Let the existing gathering state machine dismount, target and face first.
      if(p.mounted||p.canFly||!p.targetReadable||p.targetGuid!=focus)return false;
      if(!(std::abs(flightHeadingError(p.position,enemy->position,p.facing))<.24f))return false;
      if(lastTap&&now-lastTap<(unconfirmed>=3?2500:650))return true;
      lastTap=now;
      if(unconfirmed==3)log("No cast observed after three key 2 attempts. Retrying every 2.5s.");
      ++unconfirmed;
      log(std::string(tap('2')?"Key 2 queued":"Key 2 unavailable")+" guid="+std::to_string(focus));
      return true;
    }
    if(phase==Phase::Fight){
      // A missing/stale scan alone is not a kill.
      if(p.inCombat&&!dead)return busy;
      phase=Phase::Finish;quiet=0;
      log(dead?"Attacker died. Waiting for clear cast.":"Combat ended. Waiting for clear cast.");
    }
    if(phase==Phase::Finish){
      if(p.inCombat&&!fresh){quiet=0;return true;}
      if(busy){quiet=0;return true;}
      if(!quiet)quiet=now;
      if(now-quiet<400||(lastTap&&now-lastTap<1500))return true;
      if(p.mounted||p.canFly){reset();return false;}
      const bool posted=tap('3');
      log(posted?"Key 3 queued once":"Key 3 unavailable. No repeat.");
      if(!posted){phase=Phase::Done;focus=0;return false;}
      finishAt=now;quiet=0;sawCast=false;phase=Phase::WaitForCast;
      return true;
    }
    if(phase==Phase::WaitForCast){
      if(busy){sawCast=true;quiet=0;return true;}
      if(!quiet)quiet=now;
      if(sawCast?now-quiet<150:now-finishAt<1500)return true;
      log(sawCast?"Final cast ended. Returning to gather.":"Key 3 sent once. No cast observed. Returning to gather.");
      phase=Phase::Done;focus=0;
      if(!p.inCombat)reset();
    }
    return false;
  }
};
