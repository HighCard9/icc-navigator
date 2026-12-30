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
#include <cmath>
#include <cstdint>
#include <fstream>
#include <filesystem>
#include <iomanip>

namespace recovery_policy {
struct FocusPause {
  enum Action { Run, Hold, Resume };
  uint64_t since=0, until=0;
  // Background control only needs to pause for a minimized game window.
  Action update(uint64_t now,bool iconic) {
    if(iconic) {
      if(!since) since=now;
      until=now+250;
    }
    if(!since) return Run;
    return now<until ? Hold : Resume;
  }
  void resumed(){since=until=0;}
};
struct Checkpoint {
  uint64_t character=0, saved=0;
  uint32_t pid=0;
  int map=-1;
  Position position{};
  bool matches(uint64_t guid,uint32_t process,int zone,uint64_t now) const {
    return character && character==guid && pid==process && map==zone &&
      saved && now>=saved && now-saved<=600000 &&
      std::abs(position.x)<20000 && std::abs(position.y)<20000 && std::abs(position.z)<10000;
  }
  bool write(const std::filesystem::path& file) const {
    std::ofstream out(file);
    out<<character<<' '<<pid<<' '<<map<<' '<<std::setprecision(9)
       <<position.x<<' '<<position.y<<' '<<position.z<<' '<<saved<<'\n';
    out.close();
    return bool(out);
  }
  static Checkpoint read(const std::filesystem::path& file) {
    Checkpoint c;
    std::ifstream in(file);
    if(!(in>>c.character>>c.pid>>c.map>>c.position.x>>c.position.y>>c.position.z>>c.saved))
      return {};
    return c;
  }
};
inline float range(Position a, Position b) {
  return std::hypot(std::hypot(a.x-b.x,a.y-b.y),a.z-b.z);
}
inline bool usable(const RouteResult& route, Position corpse) {
  return (route.complete || route.partial) && route.points.size() >= 2 &&
         range(route.points.back(),corpse) <= 14.f;
}
// Short side step on a verified ground route. Never drive directly off mesh.
inline Position side(Position here, Position goal, unsigned retry) {
  const float angle=std::atan2(goal.y-here.y,goal.x-here.x)+
      (retry%2 ? -1.f : 1.f)*(retry<4 ? (retry<2 ? 1.12f : 1.87f) :
                                         (retry<6 ? .68f : 2.48f));
  const float step=retry<4?6.f:8.f;
  return {here.x+step*std::cos(angle),here.y+step*std::sin(angle),here.z};
}
inline bool localExit(const RouteResult& r, Position here, Position wanted) {
  return r.complete && r.points.size()>=2 && r.distance<=12.f &&
         range(r.points.front(),here)<2.5f && range(r.points.back(),wanted)<2.f;
}
inline bool advances(const RouteResult& r,Position here,Position goal) {
  return r.partial && r.points.size()>=2 && range(here,r.points.front())<=3.5f &&
         range(r.points.back(),goal)+8.f<range(here,goal);
}
inline bool releaseAscent(uint64_t elapsed) {
  return elapsed>=900 && elapsed%1100>=900;
}
}
