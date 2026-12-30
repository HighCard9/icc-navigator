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
// 3D Lazy Theta* over the cached flight grid, with persisted polylines and
// pure-pursuit following. Planning can run on a background thread so the
// 60 ms flight tick never waits on a full search.
#include "flight_grid.h"
#include "flight_level.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <queue>
#include <thread>
#include <unordered_map>
#include <vector>

namespace spatial {

inline constexpr float kFlightPlanPadXy = 56.f;
inline constexpr float kFlightPlanPadZ = 28.f;
inline constexpr float kFlightPursuitYards = 20.f;
inline constexpr float kFlightReplanDriftYards = 11.f;
inline constexpr float kFlightClimbCost = 2.15f;
inline constexpr float kFlightDescendCost = 0.35f;
inline constexpr int kFlightPlanBudget = 3800;
inline constexpr float kFlightHeuristicWeight = 1.18f;

struct FlightPlan {
  bool valid = false;
  bool partial = false;
  bool cached = false;
  bool direct = false;
  bool detour = false;
  int planningMs = 0;
  int expanded = 0;
  int chunks = 0;
  float cost = 0;
  Position start{};
  Position goal{};
  Position snappedStart{};
  Position snappedGoal{};
  std::vector<Position> points;
};

inline float flightPlanDist(Position a, Position b) {
  return std::hypot(std::hypot(a.x - b.x, a.y - b.y), a.z - b.z);
}

// Include the unavoidable vertical part of stepCost in the remaining cost.
inline float flightEstimate(Position a, Position b) {
  float dz=b.z-a.z;
  return kFlightHeuristicWeight*flightPlanDist(a,b) +
      (dz>0 ? (kFlightClimbCost-1.f)*dz : -kFlightDescendCost*dz);
}

template<class Clear>
inline void roundFlightCorners(std::vector<Position>& path, Clear clear) {
  if (path.size()<3) return;
  std::vector<Position> result{path.front()};
  auto mix=[](Position a,Position b,float t) {
    return Position{a.x+t*(b.x-a.x),a.y+t*(b.y-a.y),a.z+t*(b.z-a.z)};
  };
  for(size_t i=1;i+1<path.size();++i) {
    const Position a=path[i-1],b=path[i],c=path[i+1];
    const float in=flightPlanDist(a,b),out=flightPlanDist(b,c);
    const float trim=std::min({8.f,.32f*in,.32f*out});
    if(trim<1.5f || flightPlanDist(a,c)>.995f*(in+out)) {
      result.push_back(b);
      continue;
    }
    const Position entry=mix(b,a,trim/in),exit=mix(b,c,trim/out);
    const Position mid=mix(mix(entry,b,.5f),mix(b,exit,.5f),.5f);
    if(flightPlanDist(entry,exit)>trim*.6f && clear(result.back(),entry) &&
       clear(entry,mid) && clear(mid,exit) && clear(exit,c)) {
      result.insert(result.end(),{entry,mid,exit});
    } else result.push_back(b);
  }
  result.push_back(path.back());
  path.swap(result);
}

inline float flightPlanHoriz(Position a, Position b) {
  return std::hypot(a.x - b.x, a.y - b.y);
}

// Check the actual steering chord, including shoulder and head clearance.
// Sparse map packs may have unknown coverage. A known hit always vetoes it.
inline bool flightWorldClear(World &world, Position a, Position b) {
  if(workshopBarrier(world.flightMap,a,b)>-1e8f)return false;
  const float dx = b.x - a.x, dy = b.y - a.y;
  const float h = std::hypot(dx, dy);
  if (world.terrainReady()) {
    const int n = std::max(1, int(std::ceil(h / 3.f)));
    for (int i = 0; i <= n; ++i) {
      const float t = float(i) / n;
      const auto g = world.groundAt(a.x + dx*t, a.y + dy*t).terrain;
      if (g.known && g.liquid && a.z + (b.z - a.z)*t < g.water + 2.f &&
          !(h <= .1f && b.z > a.z))
        return false;
    }
  }
  const float nx = h > 0.1f ? -dy / h : 1.f;
  const float ny = h > 0.1f ? dx / h : 0.f;
  auto clear = [&](float side, float up) {
    return world.raycast({a.x + nx * side, a.y + ny * side, a.z + up},
                         {b.x + nx * side, b.y + ny * side, b.z + up})
               .state != QueryState::Hit;
  };
  return clear(0, 0) && clear(1.6f, 0) && clear(-1.6f, 0) && clear(0, 2.f);
}

// The final movement gate may reject an avoidance turn after the route
// controller has already decided it is making progress. Observe that gate
// separately, and keep an exit fixed while the character turns toward it.
struct ForwardStall {
  Position anchor{}, blockedAim{};
  uint64_t since=0, avoidUntil=0;
  bool update(Position here,Position aim,bool forward,uint64_t now){
    if(!forward || !since || now<since || flightPlanDist(here,anchor)>1.5f){
      since=forward?now:0;
      anchor=here;
      return false;
    }
    if(now-since<900)return false;
    blockedAim=aim;
    avoidUntil=now+3600;
    since=0;
    return true;
  }
  bool retrying(Position here,Position end,uint64_t now)const{
    if(now>=avoidUntil)return false;
    float dx=end.x-here.x,dy=end.y-here.y;
    return dx*(blockedAim.x-here.x)+dy*(blockedAim.y-here.y)>
           .65f*std::hypot(dx,dy)*flightPlanHoriz(here,blockedAim);
  }
};

struct PatrolEscape {
  Position target{}, anchor{};
  uint64_t blockedAt = 0, started = 0, retryAt = 0;
  unsigned attempt = 0;
  bool active = false, vertical = false;

  template <typename Clear>
  bool update(Position here, Position goal, float facing, uint64_t now,
              bool blocked, Clear clear) {
    if (active) {
      const bool done = flightPlanDist(here, target) <= 1.8f ||
                        flightPlanDist(here, anchor) >= 6.f;
      if (!done && now - started < 3200 && clear(here, target))
        return true;
      active = false;
      blockedAt = 0;
      retryAt = now + 180;
      if (done)
        attempt = 0;
      return false;
    }
    if (!blocked) {
      blockedAt = 0;
      if (flightPlanDist(here, anchor) > 3.f)
        attempt = 0;
      return false;
    }
    if (!blockedAt || flightPlanDist(here, anchor) > 1.5f) {
      blockedAt = now;
      anchor = here;
    }
    if (now < retryAt || now - blockedAt < 320)
      return false;
    retryAt = now + 450;
    const float yaw = std::atan2(goal.y - here.y, goal.x - here.x);
    float best = -1e9f;
    Position candidate{};
    // Look around both sides, including back toward open air. Prefer an
    // exit that also opens the next leg. Rotate failed choices on retry.
    for (int i = 0; i < 12; ++i) {
      const float angle = yaw + i * .523598776f;
      Position end{here.x + 8.f * std::cos(angle),
                   here.y + 8.f * std::sin(angle), here.z};
      float shortPenalty = 0;
      if (!clear(here, end)) {
        end = {here.x + 4.f * std::cos(angle),
               here.y + 4.f * std::sin(angle), here.z};
        if (!clear(here, end))
          continue;
        shortPenalty = 4.f;
      }
      const float onward = std::atan2(goal.y - end.y, goal.x - end.x);
      Position next{end.x + 8.f * std::cos(onward),
                    end.y + 8.f * std::sin(onward), end.z};
      float score = 3.f * std::cos(angle - yaw) + std::cos(angle - facing) - shortPenalty;
      if (clear(end, next))
        score += 5.f;
      if (attempt && flightPlanDist(end, target) < 5.f)
        score -= 12.f;
      if (score > best) {
        best = score;
        candidate = end;
      }
    }
    vertical = best < -1e8f;
    if (vertical) {
      // An overhead obstruction can make a short descent the only way out.
      bool found = false;
      for (float dz : {6.f, -5.f}) {
        Position end{here.x, here.y, here.z + dz};
        if (clear(here, end)) {
          candidate = end;
          found = true;
          break;
        }
      }
      if (!found)
        return false;
    }
    target = candidate;
    ++attempt;
    anchor = here;
    started = now;
    active = true;
    return true;
  }
};

// The inflated cruise grid can end several yards away from a low herb.
// Use actual model/terrain rays to finish the last leg at full resolution.
struct NodeApproach {
  Position aim{};
  bool clear = false;
  bool centered = false;
};

template <typename Clear>
inline NodeApproach nodeApproach(Position here, Position node, Clear clear) {
  NodeApproach best;
  float cost = 1e9f;
  for (int i = 0; i < 9; ++i) {
    const float angle = (i - 1) * .785398163f;
    Position hover = node;
    hover.z += 2.4f;
    if (i) {
      hover.x += 2.75f * std::cos(angle);
      hover.y += 2.75f * std::sin(angle);
    }
    const float distance = flightPlanHoriz(here, hover);
    const bool centered = distance <= (i ? 1.1f : 2.5f) &&
                          flightPlanHoriz(here, node) <= 3.85f;
    // Before descending in place, check the actual offset from the node.
    if (centered) {
      hover.x = here.x;
      hover.y = here.y;
    }
    if (!clear(here, hover))
      continue;
    const float score = centered ? 0.f : flightPlanDist(here, hover);
    if (score < cost) {
      best = {hover, true, centered};
      cost = score;
    }
    if (!i || centered)
      break;
  }
  return best;
}

inline NodeApproach nodeApproach(World &world, Position here, Position node) {
  return nodeApproach(here, node, [&](Position start, Position &hover) {
    const auto ground = world.groundAt(hover.x, hover.y);
    if (world.terrainReady()) {
      const auto &g = ground.terrain;
      if (!g.known || g.hole || (g.liquid && g.water >= node.z - 1.f))
        return false;
      hover.z = std::max(node.z, g.z) + 2.4f;
    }
    // Check only the space traversed. A canopy above the player is harmless.
    Position low{hover.x, hover.y, hover.z - 1.9f};
    // Validate the landing footprint as well as the center of the drop.
    return world.segmentClear(hover, low) && flightWorldClear(world, hover, low) &&
           world.segmentClear(start, hover) &&
           flightWorldClear(world, start, hover);
  });
}

// Observe displacement independently of how often a plan is requested.
// A rolling horizon may move every tick even while the player is stuck.
struct CorridorProgress {
  Position anchor{};
  uint64_t since = 0;
  bool stalled(Position here, uint64_t now) {
    if (!since || now < since || flightPlanDist(anchor,here) >= 1.5f) {
      anchor = here;
      since = now;
      return false;
    }
    if (now - since < 900) return false;
    since = now;
    return true;
  }
};

struct ApproachProgress {
  uint64_t guid = 0, improved = 0;
  float best = 0;
  bool expired(uint64_t target, float distance, uint64_t now) {
    if (!target || target != guid || distance + .75f < best || now < improved) {
      guid = target;
      best = distance;
      improved = now;
    }
    return target && now - improved >= 6500;
  }
};

class FlightPlanner {
  World *world_ = nullptr;
  FlightGrid *grid_ = nullptr;

  static uint64_t pack(int x, int y, int z) {
    return (uint64_t(uint32_t(x) & 0x1FFFFFu) << 42) |
           (uint64_t(uint32_t(y) & 0x1FFFFFu) << 21) |
           uint64_t(uint32_t(z) & 0x1FFFFFu);
  }

  float terrainZ(Position p) const {
    if (!world_ || !world_->terrainReady())
      return p.z - kFlightCruiseClearYards;
    const auto ground = world_->groundAt(p.x, p.y);
    if (ground.terrain.hasFlightSurface())
      return ground.terrain.flightSurface();
    return p.z - kFlightCruiseClearYards;
  }

  float stepCost(Position a, Position b, int ix, int iy, int iz) const {
    const float dist = flightPlanDist(a, b);
    const float dz = b.z - a.z;
    float cost = dist;
    if (dz > 0.f)
      cost += (kFlightClimbCost - 1.f) * dz;
    else
      cost += kFlightDescendCost * -dz;
    const float clearance = grid_->clearanceAt(ix, iy, iz);
    if (clearance < kFlightClearanceWanted)
      cost += (kFlightClearanceWanted - clearance) * 0.55f;
    const float excess = b.z - (terrainZ(b) + kFlightCruiseClearYards);
    if (excess > 3.f)
      cost += 0.10f * excess;
    return cost;
  }

  bool verifyWorld_ = true;

  bool los(Position a, Position b) {
    if (!grid_->lineClear(a, b))
      return false;
    if (!verifyWorld_ || !world_)
      return true;
    return flightWorldClear(*world_, a, b);
  }

  void stringPull(std::vector<Position> &path) {
    if (path.size() < 3)
      return;
    std::vector<Position> pulled;
    pulled.push_back(path.front());
    size_t i = 0;
    while (i + 1 < path.size()) {
      size_t best = i + 1;
      for (size_t j = path.size() - 1; j > i + 1; --j) {
        if (los(path[i], path[j])) {
          best = j;
          break;
        }
      }
      pulled.push_back(path[best]);
      i = best;
    }
    path.swap(pulled);
  }

public:
  void bind(World *world, FlightGrid *grid) {
    world_ = world;
    grid_ = grid;
    if (grid_)
      grid_->bind(world);
  }

  bool directPlan(Position a, Position b, FlightPlan &out) {
    if (!grid_ || !world_ || flightPlanDist(a,b) < 1.f)
      return false;
    auto free = [&](Position p) {
      return grid_->freeCell(flightCellIndex(p.x), flightCellIndex(p.y), flightCellIndex(p.z));
    };
    if (!free(a) || !free(b) || !grid_->lineClear(a,b) || !directClear(a,b))
      return false;
    out = {};
    out.start = out.snappedStart = a;
    out.goal = out.snappedGoal = b;
    out.points = {a,b};
    out.valid = out.direct = true;
    out.cost = flightPlanDist(a,b);
    out.chunks = grid_->cachedChunks();
    return true;
  }

  bool directClear(Position a, Position b) {
    if (!world_)
      return false;
    world_->ensure(a);
    world_->ensure(b);
    return flightWorldClear(*world_, a, b);
  }

  FlightPlan plan(Position start, Position goal, bool buildRegion = true,
                  bool verifyWorld = true) {
    FlightPlan out;
    out.start = start;
    out.goal = goal;
    auto finite = [](Position p) {
      return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
    };
    if (!grid_ || !finite(start) || !finite(goal))
      return out;
    // Search LOS is the inflated voxel supercover. Capsule/VMap verification
    // runs once on the string-pulled polyline so each expansion stays cheap.
    verifyWorld_ = false;
    if (buildRegion)
      grid_->ensureRegion(start, goal, kFlightPlanPadXy, kFlightPlanPadZ, 96);
    out.chunks = grid_->cachedChunks();

    Position snappedStart = start, snappedGoal = goal;
    if (!grid_->snapFree(start, snappedStart) ||
        !grid_->snapFree(goal, snappedGoal))
      return out;
    out.snappedStart = snappedStart;
    out.snappedGoal = snappedGoal;

    const int sx = flightCellIndex(snappedStart.x);
    const int sy = flightCellIndex(snappedStart.y);
    const int sz = flightCellIndex(snappedStart.z);
    const int gx = flightCellIndex(snappedGoal.x);
    const int gy = flightCellIndex(snappedGoal.y);
    const int gz = flightCellIndex(snappedGoal.z);

    struct Node {
      float f = 0, g = 0;
      int x = 0, y = 0, z = 0;
      bool operator<(const Node &o) const { return f > o.f; }
    };
    std::priority_queue<Node> open;
    std::unordered_map<uint64_t, float> gScore;
    std::unordered_map<uint64_t, uint64_t> parent;
    std::unordered_map<uint64_t, char> closed;
    const uint64_t startKey = pack(sx, sy, sz);
    const uint64_t goalKey = pack(gx, gy, gz);
    const int minX = std::min(sx, gx) - int(kFlightPlanPadXy / kFlightCellYards);
    const int maxX = std::max(sx, gx) + int(kFlightPlanPadXy / kFlightCellYards);
    const int minY = std::min(sy, gy) - int(kFlightPlanPadXy / kFlightCellYards);
    const int maxY = std::max(sy, gy) + int(kFlightPlanPadXy / kFlightCellYards);
    const int minZ = std::min(sz, gz) - int(kFlightPlanPadZ / kFlightCellYards);
    const int maxZ = std::max(sz, gz) + int(kFlightPlanPadZ / kFlightCellYards);

    auto cellPos = [](int x, int y, int z) { return flightCellCenter(x, y, z); };
    struct Coord {
      int x, y, z;
    };
    std::unordered_map<uint64_t, Coord> coords;
    coords[startKey] = {sx, sy, sz};
    gScore[startKey] = 0.f;
    parent[startKey] = startKey;
    open.push({flightEstimate(snappedStart, snappedGoal),
               0.f, sx, sy, sz});
    uint64_t bestKey = startKey;
    float bestH = flightPlanDist(snappedStart, snappedGoal);
    bool reached = false;

    auto losCells = [&](int ax, int ay, int az, int bx, int by, int bz) {
      return los(cellPos(ax, ay, az), cellPos(bx, by, bz));
    };

    while (!open.empty() && out.expanded < kFlightPlanBudget) {
      const Node cur = open.top();
      open.pop();
      const uint64_t key = pack(cur.x, cur.y, cur.z);
      if (closed[key] || !gScore.count(key) || cur.g > gScore[key]+.001f)
        continue;

      uint64_t par = parent[key];
      if (par != key) {
        const Coord pc = coords[par];
        if (!losCells(pc.x, pc.y, pc.z, cur.x, cur.y, cur.z)) {
          float bestG = 1e9f;
          uint64_t bestP = par;
          for (int dz = -1; dz <= 1; ++dz)
            for (int dy = -1; dy <= 1; ++dy)
              for (int dx = -1; dx <= 1; ++dx) {
                if (!dx && !dy && !dz)
                  continue;
                const int nx = cur.x + dx, ny = cur.y + dy, nz = cur.z + dz;
                const uint64_t nk = pack(nx, ny, nz);
                if (!closed[nk])
                  continue;
                if (!losCells(nx, ny, nz, cur.x, cur.y, cur.z))
                  continue;
                const float cand =
                    gScore[nk] + stepCost(cellPos(nx, ny, nz),
                                          cellPos(cur.x, cur.y, cur.z), cur.x,
                                          cur.y, cur.z);
                if (cand < bestG) {
                  bestG = cand;
                  bestP = nk;
                }
              }
          if (bestG < 1e8f) {
            parent[key] = bestP;
            gScore[key] = bestG;
          } else {
            // A diagonal predecessor can itself cut through a solid edge.
            // Allow rediscovery when a reachable neighbour closes.
            gScore.erase(key);
            continue;
          }
        }
      }

      closed[key] = 1;
      ++out.expanded;
      const Position curPos = cellPos(cur.x, cur.y, cur.z);
      const float h = flightPlanDist(curPos, snappedGoal);
      if (h + 0.01f < bestH) {
        bestH = h;
        bestKey = key;
      }
      if (key == goalKey || h <= kFlightCellYards * 1.2f) {
        reached = key == goalKey || grid_->lineClear(curPos, snappedGoal);
        bestKey = key;
        if (reached)
          break;
      }

      const uint64_t thetaParent = parent[key];
      const Coord tp = coords[thetaParent];
      const Position thetaPos = cellPos(tp.x, tp.y, tp.z);
      for (int dz = -1; dz <= 1; ++dz)
        for (int dy = -1; dy <= 1; ++dy)
          for (int dx = -1; dx <= 1; ++dx) {
            if (!dx && !dy && !dz)
              continue;
            const int nx = cur.x + dx, ny = cur.y + dy, nz = cur.z + dz;
            if (nx < minX || nx > maxX || ny < minY || ny > maxY || nz < minZ ||
                nz > maxZ)
              continue;
            if (!grid_->freeCell(nx, ny, nz))
              continue;
            const uint64_t nk = pack(nx, ny, nz);
            if (closed[nk])
              continue;
            const Position np = cellPos(nx, ny, nz);
            const float tentative =
                gScore[thetaParent] + stepCost(thetaPos, np, nx, ny, nz);
            auto found = gScore.find(nk);
            if (found != gScore.end() && tentative + 0.001f >= found->second)
              continue;
            gScore[nk] = tentative;
            parent[nk] = thetaParent;
            coords[nk] = {nx, ny, nz};
            const float heur = flightEstimate(np, snappedGoal);
            open.push({tentative + heur, tentative, nx, ny, nz});
          }
    }

    auto decode = [&](uint64_t key) {
      const Coord c = coords[key];
      return cellPos(c.x, c.y, c.z);
    };
    std::vector<Position> raw;
    for (uint64_t key = bestKey;;) {
      raw.push_back(decode(key));
      if (key == startKey)
        break;
      const uint64_t next = parent[key];
      if (next == key)
        break;
      key = next;
    }
    std::reverse(raw.begin(), raw.end());
    if (raw.empty())
      return out;
    raw.front() = start;
    if (flightPlanDist(raw.front(), snappedStart) > 0.4f)
      raw.insert(raw.begin() + 1, snappedStart);
    if (reached) {
      if (flightPlanDist(raw.back(), snappedGoal) > 0.4f)
        raw.push_back(snappedGoal);
      else
        raw.back() = snappedGoal;
    }
    verifyWorld_ = verifyWorld;
    stringPull(raw);
    if (verifyWorld && world_)
      roundFlightCorners(raw,[&](Position a,Position b){return los(a,b);});
    verifyWorld_ = false;
    for (size_t i=1;i<raw.size();++i) {
      // The real start can be inside the inflated margin. Only exempt
      // its short connector to the snapped start from the grid check.
      if (i==1 && flightPlanDist(start,snappedStart)>.4f &&
          flightPlanDist(raw[i],snappedStart)<.01f && verifyWorld && world_) continue;
      if (!grid_->lineClear(raw[i-1],raw[i])) return out;
    }
    if (verifyWorld && world_)
      for (size_t i = 1; i < raw.size(); ++i)
        if (!flightWorldClear(*world_, raw[i - 1], raw[i]))
          return out;
    if (raw.size() < 2 || flightPlanDist(start, raw.back()) < 0.01f)
      return out;
    out.points = std::move(raw);
    out.valid = true;
    out.partial = !reached || flightPlanDist(snappedGoal, goal) > 0.01f;
    out.cost = gScore[bestKey];
    return out;
  }
};

inline float flightPathLength(const std::vector<Position> &path) {
  float len = 0;
  for (size_t i = 1; i < path.size(); ++i)
    len += flightPlanDist(path[i - 1], path[i]);
  return len;
}

inline float flightDistanceToPath(Position p, const std::vector<Position> &path,
                                  float *alongOut = nullptr) {
  if (path.empty())
    return 1e9f;
  if (path.size() == 1)
    return flightPlanDist(p, path.front());
  float best = 1e9f, alongBest = 0, walked = 0;
  for (size_t i = 1; i < path.size(); ++i) {
    const Position a = path[i - 1], b = path[i];
    const float vx = b.x - a.x, vy = b.y - a.y, vz = b.z - a.z;
    const float span2 = vx * vx + vy * vy + vz * vz;
    float t = 0;
    if (span2 > 1e-4f)
      t = std::clamp(((p.x - a.x) * vx + (p.y - a.y) * vy + (p.z - a.z) * vz) /
                         span2,
                     0.f, 1.f);
    Position q{a.x + vx * t, a.y + vy * t, a.z + vz * t};
    const float d = flightPlanDist(p, q);
    if (d < best) {
      best = d;
      alongBest = walked + std::sqrt(span2) * t;
    }
    walked += std::sqrt(span2);
  }
  if (alongOut)
    *alongOut = alongBest;
  return best;
}

inline bool flightChordFits(const FlightPlan &plan,Position a,Position b) {
  if(!plan.valid || plan.direct || plan.points.size()<3) return true;
  // Keep long pursuit chords near the inflated corridor on tight bends.
  const float initial=flightDistanceToPath(a,plan.points);
  for(float t : {.25f,.5f,.75f,1.f}){
    Position sample{a.x+t*(b.x-a.x),a.y+t*(b.y-a.y),a.z+t*(b.z-a.z)};
    if(flightDistanceToPath(sample,plan.points)>std::max(2.5f,initial*(1-t)+.75f))
      return false;
  }
  return true;
}

// A moving patrol horizon is allowed to advance along a still-useful
// corridor. Never extend this exception to a landing or a partial route.
inline const char *flightReject(const FlightPlan &p, Position here, Position goal,
                                bool landing) {
  if (!p.valid || p.points.size() < 2) return "no-path";
  const auto end = p.points.back();
  const float shift = flightPlanDist(p.goal, goal);
  const float remaining = flightPlanDist(here, end);
  if (remaining <= 1.f) return "arrived";
  if (flightDistanceToPath(here,p.points) > kFlightReplanDriftYards)
    return "off-corridor";
  const float gap = flightPlanDist(end,goal), total = flightPlanDist(here,goal);
  if (p.partial && gap + 1.f >= total) return "partial-no-progress";
  if (!landing && p.partial && remaining < 8.f) return "partial-end";
  if (shift > (landing ? 4.f : 20.f)) {
    if (landing || p.partial || shift > 40.f || remaining < 5.f ||
        remaining + gap > total + 2.f || gap + 3.f >= total)
      return "goal-moved";
  }
  // A player that has flown past the endpoint must not turn back to it.
  const Position prev = p.points[p.points.size()-2];
  if ((here.x-end.x)*(end.x-prev.x) + (here.y-end.y)*(end.y-prev.y) +
      (here.z-end.z)*(end.z-prev.z) > 0 && total < gap)
    return "passed-end";
  return nullptr;
}

inline Position flightPurePursuit(Position player,
                                  const std::vector<Position> &path,
                                  float lookahead = kFlightPursuitYards) {
  if (path.empty())
    return player;
  if (path.size() == 1)
    return path.front();
  float along = 0;
  flightDistanceToPath(player, path, &along);
  const float target = along + lookahead;
  float walked = 0;
  for (size_t i = 1; i < path.size(); ++i) {
    const float span = flightPlanDist(path[i - 1], path[i]);
    if (walked + span >= target) {
      const float t = span > 1e-3f ? (target - walked) / span : 1.f;
      return {path[i - 1].x + (path[i].x - path[i - 1].x) * t,
              path[i - 1].y + (path[i].y - path[i - 1].y) * t,
              path[i - 1].z + (path[i].z - path[i - 1].z) * t};
    }
    walked += span;
  }
  return path.back();
}

inline Position flightSafePursuit(FlightGrid &grid, Position player,
                                  const std::vector<Position> &path,
                                  float lookahead = kFlightPursuitYards) {
  for (float look = std::min(lookahead, 14.f); look >= 0.5f; look = look > 4.f ? look - 2.f : look * 0.5f) {
    Position aim = flightPurePursuit(player, path, look);
    if (path.size() < 2 || grid.lineClear(player, aim))
      return aim;
  }
  return player;
}

inline bool flightPathAheadClear(FlightGrid &grid, Position player,
                                 const std::vector<Position> &path,
                                 float lookYards = 24.f) {
  if (path.size() < 2)
    return false;
  float along = 0;
  flightDistanceToPath(player, path, &along);
  Position prev = player;
  float walked = 0;
  for (size_t i = 1; i < path.size(); ++i) {
    const float span = flightPlanDist(path[i - 1], path[i]);
    if (walked + span < along) {
      walked += span;
      continue;
    }
    if (!grid.lineClear(prev, path[i]))
      return false;
    prev = path[i];
    if (walked + span - along >= lookYards)
      return true;
    walked += span;
  }
  return true;
}

// Bounded alternatives for cruise legs that exceed the local search box.
// Check the entire bypass before committing to a climb or a side.
template<class Clear>
inline bool flightBypass(Position a,Position b,FlightPlan& plan,Clear clear) {
  float span=flightPlanHoriz(a,b);
  if(span<20.f || span>110.f) return false;
  const float nx=-(b.y-a.y)/span, ny=(b.x-a.x)/span;
  struct Offset {float side,up;};
  for(auto offset : {Offset{16,0},Offset{-16,0},Offset{0,16},
                     Offset{32,0},Offset{-32,0},Offset{0,32},
                     Offset{0,48},Offset{56,0},Offset{-56,0},
                     Offset{80,0},Offset{-80,0}}) {
    auto point=[&](float t){
      return Position{a.x+(b.x-a.x)*t+nx*offset.side,
                      a.y+(b.y-a.y)*t+ny*offset.side,
                      std::max(a.z,b.z)+offset.up};
    };
    Position p=point(.25f),q=point(.75f);
    if(!clear(a,p)||!clear(p,q)||!clear(q,b)) continue;
    plan.start=plan.snappedStart=a;
    plan.goal=plan.snappedGoal=b;
    plan.points={a,p,q,b};
    plan.valid=plan.detour=true;
    plan.partial=plan.direct=false;
    plan.cost=flightPathLength(plan.points);
    return true;
  }
  return false;
}

class FlightPathService {
  World *world_ = nullptr;
  FlightGrid grid_;
  FlightPlanner planner_;
  // Offline route editing and live planning never share a mutable grid.
  FlightGrid workerGrid_;
  FlightPlanner workerPlanner_;
  std::mutex mutex_;
  std::condition_variable cv_;
  std::thread worker_;
  std::atomic<bool> run_{false};
  bool pending_ = false;
  Position reqStart_{}, reqGoal_{};
  bool reqCruise_=false;
  uint64_t reqId_ = 0;
  FlightPlan latest_{};
  uint64_t latestId_ = 0;

  void loop() {
    while (run_) {
      Position start{}, goal{};
      bool cruise=false;
      uint64_t id = 0;
      {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [&] { return !run_ || pending_; });
        if (!run_)
          return;
        start = reqStart_;
        goal = reqGoal_;
        cruise = reqCruise_;
        id = reqId_;
        pending_ = false;
      }
      const auto began = std::chrono::steady_clock::now();
      // Build only the direct corridor first. A failed probe expands the
      // same cache for a full detour search, checking cancellation per chunk.
      auto prepare = [&](float xy, float z) {
        for (int i = 0; i < 96; ++i) {
          if (!workerGrid_.ensureRegion(start, goal, xy, z, 1)) break;
          std::lock_guard<std::mutex> lock(mutex_);
          if (!run_ || id != reqId_) return false;
        }
        return true;
      };
      FlightPlan plan;
      if (std::isfinite(flightPlanDist(start,goal))) {
        if (!prepare(0.f,0.f)) continue;
        if (!workerPlanner_.directPlan(start,goal,plan)) {
          if (!prepare(kFlightPlanPadXy,kFlightPlanPadZ)) continue;
          plan = workerPlanner_.plan(start,goal,false,true);
          if(cruise && (!plan.valid || plan.partial)) {
            const int initial=workerGrid_.builds();
            flightBypass(start,goal,plan,[&](Position a,Position b) {
              for(;;) {
                {
                  std::lock_guard<std::mutex> lock(mutex_);
                  if(!run_ || id!=reqId_) return false;
                }
                if(workerGrid_.regionReady(a,b,0,0)) break;
                if(workerGrid_.builds()-initial>=16) return false;
                workerGrid_.ensureRegion(a,b,0,0,1);
              }
              return workerGrid_.lineClear(a,b) && workerPlanner_.directClear(a,b);
            });
          }
        }
      }
      plan.planningMs = int(std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now()-began).count());
      std::lock_guard<std::mutex> lock(mutex_);
      if (run_ && id == reqId_) {
        latest_ = std::move(plan);
        latestId_ = id;
      }
    }
  }

public:
  FlightPathService() = default;
  ~FlightPathService() { stop(); }
  FlightPathService(const FlightPathService &) = delete;
  FlightPathService &operator=(const FlightPathService &) = delete;

  void bind(World *world, World *background = nullptr) {
    stop();
    reset();
    workerGrid_.reset();
    workerPlanner_.bind(background ? background : world, &workerGrid_);
    world_ = world;
    grid_.bind(world);
    planner_.bind(world, &grid_);
  }
  void startWorker() {
    if (run_)
      return;
    run_ = true;
    worker_ = std::thread([this] { loop(); });
  }
  void stop() {
    if (!run_ && !worker_.joinable())
      return;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      run_ = false;
    }
    cancel();
    cv_.notify_all();
    if (worker_.joinable())
      worker_.join();
  }
  void reset() {
    cancel();
    grid_.reset();
  }
  void cancel() {
    std::lock_guard<std::mutex> lock(mutex_);
    ++reqId_;
    pending_ = false;
    latest_ = {};
    latestId_ = 0;
  }

  FlightGrid &grid() { return grid_; }
  FlightPlanner &planner() { return planner_; }

  int prepare(Position start, Position goal, int maxChunks = 3) {
    return grid_.ensureRegion(start, goal, kFlightPlanPadXy, kFlightPlanPadZ,
                              maxChunks);
  }
  bool ready(Position start, Position goal) {
    return grid_.regionReady(start, goal, kFlightPlanPadXy, kFlightPlanPadZ);
  }

  FlightPlan planNow(Position start, Position goal) {
    return planner_.plan(start, goal, true);
  }

  void request(Position start, Position goal, bool cruise=false) {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      reqStart_ = start;
      reqGoal_ = goal;
      reqCruise_ = cruise;
      ++reqId_;
      latestId_ = 0;
      latest_ = {};
      pending_ = true;
    }
    cv_.notify_one();
  }

  bool takeLatest(FlightPlan &result) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!latestId_)
      return false;
    result = std::move(latest_);
    latest_ = {};
    latestId_ = 0;
    return true;
  }

  FlightPlan latest() {
    std::lock_guard<std::mutex> lock(mutex_);
    return latest_;
  }
};

inline GathererProfile reshapeFlyingRoutePlanner(const GathererProfile &input,
                                                 FlightPlanner &planner,
                                                 FlightGrid &) {
  GathererProfile out = input;
  if (input.waypoints.size() < 2)
    return out;
  const bool loop = !input.notLoop;
  const int n = int(input.waypoints.size());
  const int segs = loop ? n : n - 1;
  std::vector<GathererWaypoint> shaped;
  shaped.push_back(input.waypoints.front());
  for (int i = 0; i < segs; ++i) {
    const Position a = shaped.back().position;
    const Position b = input.waypoints[(i + 1) % n].position;
    const bool blocked = !planner.directClear(a, b);
    if (blocked) {
      auto plan = planner.plan(a, b, true);
      if (plan.valid && !plan.partial && plan.points.size() > 2) {
        for (size_t k = 1; k + 1 < plan.points.size(); ++k) {
          if (flightPlanHoriz(shaped.back().position, plan.points[k]) < 8.f &&
              planner.directClear(shaped.back().position, plan.points[k+1]))
            continue;
          GathererWaypoint mid = input.waypoints[i];
          mid.position = plan.points[k];
          shaped.push_back(mid);
        }
      }
    }
    if (i + 1 < n)
      shaped.push_back(input.waypoints[i + 1]);
  }
  out.waypoints = std::move(shaped);
  out.message = "Reshaped flying GathererProfile with the 3D planner.";
  return out;
}

} // namespace spatial
