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
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <queue>
#include <vector>

namespace spatial {

struct CorridorResult {
  bool valid = false;
  Position aim{};
  int expanded = 0;
  bool cached = false;
  int sweeps = 0;
  bool unknownFloor = false;
};

// A moving local horizon, shared by cruise and approaches. The floor callback
// returns the minimum permitted flight Z, or -1e9 for missing terrain. The
// sweep checks the complete segment for known model/terrain obstructions.
class Corridor {
  static constexpr int columns = 9, lanes = 7, layers = 6;
  static constexpr int size = columns * lanes * layers;
  static constexpr float spacing = 6.f;
  static constexpr int maxSweeps = 48;
  static constexpr int maxExpansions = 80;
  std::vector<Position> path_;
  Position goal_{}, origin_{};
  uint64_t planned_ = 0;

  static float horizontal(Position a, Position b) {
    return std::hypot(a.x - b.x, a.y - b.y);
  }
  static float dist(Position a, Position b) {
    return std::hypot(horizontal(a,b), a.z - b.z);
  }
  static Position mix(Position a, Position b, float t) {
    return {a.x + (b.x-a.x)*t, a.y + (b.y-a.y)*t, a.z + (b.z-a.z)*t};
  }
  static bool finite(Position p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
  }
  static int key(int col, int lane, int layer) {
    return (col * lanes + lane + lanes / 2) * layers + layer;
  }

public:
  void reset() { path_.clear(); planned_ = 0; }

  template<class FloorFn, class SweepFn>
  CorridorResult step(Position player, Position goal, uint64_t now,
                      FloorFn floor, SweepFn sweep) {
    CorridorResult out;
    const float length = horizontal(player, goal);
    if (!finite(player) || !finite(goal) || !std::isfinite(length)) {
      reset();
      return out;
    }
    auto surface = [&](Position p) {
      const float h = floor(p.x, p.y);
      if (!std::isfinite(h) || h <= -1e8f) {
        out.unknownFloor = true;
        return -1e9f;
      }
      return h;
    };
    auto clear = [&](Position a, Position b) {
      if (out.sweeps >= maxSweeps) return false;
      const int samples = std::max(1, int(std::ceil(horizontal(a,b) / 2.f)));
      for (int i = 1; i <= samples; ++i) {
        Position p = mix(a,b,float(i)/samples);
        if (p.z + .01f < surface(p)) return false;
      }
      ++out.sweeps;
      return sweep(a,b);
    };
    auto accept = [&](Position aim) {
      out.valid = true;
      out.aim = aim;
      return out;
    };
    const float minZ = surface(player);
    if (player.z + .01f < minZ) {
      reset();
      Position up{player.x, player.y, minZ + 2.f};
      ++out.sweeps;
      // A vertical exit starts inside the clearance margin. The actual
      // collision volume still has to be empty, including overhead.
      if (sweep(player, up)) return accept(up);
      return out;
    }
    if (!path_.empty() && now >= planned_ && now - planned_ < 1800 &&
        dist(goal_,goal) < 18.f && dist(player,origin_) < 36.f) {
      while (!path_.empty() && dist(player,path_.back()) < 2.f)
        path_.pop_back();
      if (!path_.empty() && clear(player,path_.back())) {
        out.cached = true;
        origin_ = player;
        return accept(path_.back());
      }
    }
    reset();
    origin_ = player;
    goal_ = goal;
    planned_ = now;
    const float horizon = std::min(length, spacing * (columns-1));
    Position end = length > horizon ? mix(player,goal,horizon/length) : goal;
    end.z = std::max(end.z, surface(end));
    if (clear(player,end)) {
      path_.push_back(end);
      return accept(end);
    }
    if (length < 1.f) return out;

    const int last = std::max(1, int(std::ceil(horizon / spacing)));
    const float nx = (player.y-goal.y)/length, ny = (goal.x-player.x)/length;
    constexpr int cruiseLayer = 1;
    auto point = [&](int col, int lane, int layer) {
      auto p = mix(player,end,float(col)/last);
      p.x += nx * lane * spacing;
      p.y += ny * lane * spacing;
      p.z += float(layer - cruiseLayer) * spacing;
      return p;
    };
    // Lazy edge validation: an obstructed incoming edge does not close
    // its destination. Other predecessors can still reach that vertex.
    struct Edge {
      float rank, cost;
      int col, lane, layer, parent;
      bool operator<(const Edge &o) const {
        if (rank != o.rank) return rank > o.rank;
        if (col != o.col) return col < o.col;
        if (layer != o.layer) return layer < o.layer;
        if (lane != o.lane) return std::abs(lane) > std::abs(o.lane);
        return parent > o.parent;
      }
    };
    std::priority_queue<Edge> open;
    std::array<int,size> parent;
    parent.fill(-2);
    std::array<Position,size> positions{};
    open.push({0,0,0,0,cruiseLayer,-1});
    while (!open.empty() && out.expanded < maxExpansions && out.sweeps < maxSweeps) {
      auto e = open.top();
      open.pop();
      int k = key(e.col,e.lane,e.layer);
      if (parent[k] != -2) continue;
      Position p = point(e.col,e.lane,e.layer);
      if (e.parent >= 0 && !clear(positions[e.parent],p)) continue;
      positions[k] = p;
      parent[k] = e.parent;
      ++out.expanded;
      if (e.col == last && !e.lane && e.layer == cruiseLayer) {
        for (int i = k; parent[i] >= 0; i = parent[i])
          path_.push_back(positions[i]);
        // Skip only vertices with a verified clear shortcut. Keep the
        // first proven edge as a fallback if the query budget runs out.
        for (size_t i = 0; i + 1 < path_.size() && i < 10; ++i) {
          if (clear(player,path_[i])) {
            path_.resize(i+1);
            break;
          }
        }
        return accept(path_.back());
      }
      auto offer = [&](int col, int lane, int layer) {
        if (col > last || std::abs(lane) > lanes/2 || layer < 0 ||
            layer >= layers || parent[key(col,lane,layer)] != -2) return;
        auto q = point(col,lane,layer);
        float floorZ = surface(q);
        if (q.z + .01f < floorZ) return;
        float risk = .18f * std::max(0.f, 3.f - (q.z-floorZ));
        const float climb = std::max(0.f, q.z - p.z);
        float g = e.cost + dist(p,q) + 1.15f * climb +
                  .25f * std::max(0.f, p.z - q.z) + risk;
        open.push({g + dist(q,end), g, col,lane,layer,k});
      };
      // Offer lateral steps before climbs so a blocked cruise lane detours
      // around a trunk instead of popping over the crown first.
      for (int sign : {-1,1})
        offer(e.col,e.lane+sign,e.layer);
      for (int side = -1; side <= 1; ++side)
        offer(e.col+1,e.lane+side,e.layer);
      for (int side = -1; side <= 1; ++side)
        for (int dz = -1; dz <= 1; ++dz)
          if (dz)
            offer(e.col+1,e.lane+side,e.layer+dz);
      for (int sign : {-1,1})
        offer(e.col,e.lane,e.layer+sign);
    }
    return out;
  }
};

} // namespace spatial
