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
// Unified 3D queries over ADT terrain heightmaps and VMap models.
// A missing tile is Unknown, never Clear, whenever that source is enabled.
#include "flight.h"
#include "terrain.h"
#include "workshops.h"
#include "vmap_collision.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace spatial {

enum class QueryState { Clear, Hit, Unknown };
enum class HitSource { None, Terrain, VMapModel };

struct WorldHit {
  QueryState state = QueryState::Clear;
  HitSource source = HitSource::None;
  float distance = 0;
  Position point{};
  float obstacleTop = 0;
  std::string model;
};

struct GroundInfo {
  QueryState state = QueryState::Unknown;
  TerrainSample terrain{};
  TileStatus tile = TileStatus::Disabled;
};

struct ColumnBand {
  bool known = false;
  float terrain = 0;
  float canopyBottom = 1e9f;
  float canopyTop = -1e9f;
  bool liquid = false;
  bool underCanopy = false;
};

inline const char *queryStateName(QueryState state) {
  switch (state) {
  case QueryState::Hit:
    return "hit";
  case QueryState::Unknown:
    return "unknown";
  default:
    return "clear";
  }
}

inline const char *hitSourceName(HitSource source) {
  switch (source) {
  case HitSource::Terrain:
    return "terrain";
  case HitSource::VMapModel:
    return "vmap";
  default:
    return "";
  }
}

inline const char *tileStatusName(TileStatus status) {
  switch (status) {
  case TileStatus::Missing:
    return "missing";
  case TileStatus::Invalid:
    return "invalid";
  case TileStatus::Loading:
    return "loading";
  case TileStatus::Ready:
    return "ready";
  case TileStatus::Unknown:
    return "unknown";
  default:
    return "disabled";
  }
}

class World {
  Terrain *terrain_ = nullptr;
  VmapCollision *vmaps_ = nullptr;

  static float length(Position a, Position b) {
    return std::hypot(std::hypot(a.x - b.x, a.y - b.y), a.z - b.z);
  }
  static Position mix(Position a, Position b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
  }
  bool terrainEnabled() const { return terrain_ && terrain_->enabled(); }
  bool vmapsEnabled() const { return vmaps_ && vmaps_->loaded(); }

  WorldHit terrainRay(Position from, Position to) const {
    WorldHit hit;
    if (!terrainEnabled())
      return hit;
    const float span = length(from, to);
    if (span < 1e-4f)
      return hit;
    const int samples =
        std::max(1, int(std::ceil(std::max(span, std::hypot(from.x - to.x,
                                                            from.y - to.y)) /
                                  1.5f)));
    bool unknown = false;
    for (int i = 0; i <= samples; ++i) {
      const Position p = mix(from, to, float(i) / float(samples));
      const auto tile = terrain_->status(p.x, p.y);
      if (tile != TileStatus::Ready) {
        unknown = true;
        continue;
      }
      const auto sample = terrain_->sample(p.x, p.y);
      if (!sample.known)
        continue;
      if (sample.hole)
        continue;
      if (p.z + 0.35f < sample.z) {
        hit.state = QueryState::Hit;
        hit.source = HitSource::Terrain;
        hit.point = p;
        hit.distance = span * float(i) / float(samples);
        hit.obstacleTop = sample.z;
        hit.model = "terrain";
        return hit;
      }
    }
    if (unknown)
      hit.state = QueryState::Unknown;
    return hit;
  }

public:
  int flightMap = -1;
  void bind(Terrain *terrain, VmapCollision *vmaps, int map = -1) {
    flightMap = map;
    terrain_ = terrain;
    vmaps_ = vmaps;
  }
  Terrain *terrain() const { return terrain_; }
  VmapCollision *vmaps() const { return vmaps_; }
  bool terrainReady() const { return terrainEnabled(); }
  bool vmapsReady() const { return vmapsEnabled(); }

  void prewarm(Position point) {
    if (terrainEnabled())
      terrain_->prewarm(point.x, point.y);
    if (vmapsEnabled())
      vmaps_->prepare(point);
  }
  void ensure(Position point, int timeoutMs = 1500) {
    prewarm(point);
    if (terrainEnabled())
      terrain_->wait(point.x, point.y, timeoutMs);
  }

  GroundInfo groundAt(float x, float y) {
    GroundInfo info;
    if (!terrainEnabled()) {
      info.state = QueryState::Unknown;
      info.tile = TileStatus::Disabled;
      return info;
    }
    info.tile = terrain_->status(x, y);
    if (info.tile == TileStatus::Unknown || info.tile == TileStatus::Loading) {
      terrain_->prewarm(x, y);
      info.tile = terrain_->status(x, y);
    }
    if (info.tile != TileStatus::Ready) {
      info.state = QueryState::Unknown;
      return info;
    }
    info.terrain = terrain_->sample(x, y);
    info.state = info.terrain.known ? QueryState::Clear : QueryState::Unknown;
    return info;
  }

  float columnTop(float x, float y, float hintZ = 0) {
    float top = workshopTop(flightMap,x,y);
    bool known = top > -1e8f;
    const auto ground = groundAt(x, y);
    if (ground.state != QueryState::Unknown && ground.terrain.hasFlightSurface()) {
      top = std::max(top,ground.terrain.flightSurface());
      known = true;
    }
    if (vmapsEnabled()) {
      if (!vmaps_->covered({x, y, hintZ}))
        vmaps_->prepare({x, y, hintZ});
      if (!vmaps_->covered({x, y, hintZ})) {
        if (!known)
          return -1e9f;
      } else {
        // Huge trees can rise well above a node-height hint. Start the
        // canopy ray high enough to see the crown, not from inside it.
        const float sky = std::max(hintZ, known ? top : hintZ) + 160.f;
        auto canopy = vmaps_->raycast({x, y, sky}, {x, y, (known ? top : hintZ) - 24.f});
        if (canopy.hit) {
          top = std::max(top, canopy.point.z);
          known = true;
        }
      }
    }
    return known ? top : -1e9f;
  }

  float flightFloor(float x, float y, float hintZ = 0,
                    float margin = kFlightSafeClearYards) {
    const float top = columnTop(x, y, hintZ);
    if (top <= -1e8f)
      return -1e9f;
    return top + margin;
  }

  ColumnBand columnBand(float x, float y, float hintZ = 0) {
    ColumnBand band;
    const auto ground = groundAt(x, y);
    if (ground.state != QueryState::Unknown && ground.terrain.hasFlightSurface()) {
      band.terrain = ground.terrain.flightSurface();
      band.liquid = ground.terrain.liquid;
      band.known = true;
    } else if (!terrainEnabled()) {
      band.terrain = hintZ;
    }
    if (vmapsEnabled()) {
      if (!vmaps_->covered({x, y, hintZ}))
        vmaps_->prepare({x, y, hintZ});
      if (vmaps_->covered({x, y, hintZ})) {
        const float base = band.known ? band.terrain : hintZ;
        auto crown = vmaps_->raycast({x, y, base + 160.f}, {x, y, base - 4.f});
        if (crown.hit) {
          band.canopyTop = crown.point.z;
          // Start below the surface so the ray enters trunks and crowns from
          // outside instead of exiting through the top of a solid model.
          auto underside =
              vmaps_->raycast({x, y, base - 2.f}, {x, y, base + 160.f});
          if (underside.hit && underside.point.z > base + 4.f)
            band.canopyBottom = underside.point.z;
          else
            band.canopyBottom = base;
          band.underCanopy = true;
          band.known = true;
        }
      }
    }
    const float roof=workshopTop(flightMap,x,y,4.f);
    if(roof > -1e8f){
      band.terrain=band.known ? std::max(band.terrain,roof) : roof;
      band.known=true;
    }
    return band;
  }

  float lowCruiseAltitude(float x, float y, float hintZ = 0) {
    const auto band = columnBand(x, y, hintZ);
    if (!band.known)
      return -1e9f;
    return band.terrain + kFlightCruiseClearYards;
  }

  float cruiseAltitude(float x, float y, float hintZ = 0) {
    const auto band = columnBand(x, y, hintZ);
    if (!band.known)
      return -1e9f;
    float cruise = band.terrain + kFlightCruiseClearYards;
    if (band.underCanopy &&
        band.canopyBottom < cruise + kFlightCanopyGapYards) {
      // Trunk or low crown blocks the under-canopy lane. Prefer a lateral
      // detour later; this ceiling is only the overfly fallback.
      cruise = std::max(cruise, band.canopyTop + kFlightCruiseClearYards);
    }
    return cruise;
  }

  bool cruiseSegmentClear(Position from, Position to) {
    const int samples = std::max(
        1, int(std::ceil(std::hypot(from.x - to.x, from.y - to.y) / 4.f)));
    for (int i = 0; i <= samples; ++i) {
      const float t = float(i) / float(samples);
      Position p{from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t,
                 from.z + (to.z - from.z) * t};
      const auto band = columnBand(p.x, p.y, p.z);
      if (!band.known)
        continue;
      const float low = band.terrain + kFlightCruiseClearYards;
      if (band.underCanopy &&
          band.canopyBottom < low + kFlightCanopyGapYards)
        return false;
      p.z = low;
      Position ahead = p;
      if (i < samples) {
        const float u = float(i + 1) / float(samples);
        ahead.x = from.x + (to.x - from.x) * u;
        ahead.y = from.y + (to.y - from.y) * u;
        ahead.z = low;
      }
      if (i < samples && !segmentClear(p, ahead))
        return false;
    }
    return true;
  }

  WorldHit raycast(Position from, Position to) {
    prewarm(from);
    prewarm(to);
    WorldHit best;
    best.distance = length(from, to);
    bool unknown = false;
    if (vmapsEnabled()) {
      if (!vmaps_->covered(from) || !vmaps_->covered(to))
        unknown = true;
      auto model = vmaps_->raycast(from, to);
      if (model.hit) {
        best.state = QueryState::Hit;
        best.source = HitSource::VMapModel;
        best.distance = model.distance;
        best.point = model.point;
        best.obstacleTop = model.obstacleTop;
        best.model = model.model;
      }
    }
    auto ground = terrainRay(from, to);
    if (ground.state == QueryState::Unknown)
      unknown = true;
    if (ground.state == QueryState::Hit &&
        (best.state != QueryState::Hit || ground.distance < best.distance))
      best = ground;
    if (best.state != QueryState::Hit && unknown)
      best.state = QueryState::Unknown;
    return best;
  }

  bool segmentClear(Position from, Position to) {
    const auto hit = raycast(from, to);
    if (hit.state == QueryState::Hit)
      return false;
    if (hit.state == QueryState::Unknown && (terrainEnabled() || vmapsEnabled()))
      return false;
    return true;
  }

  bool isUnderCover(Position node) {
    const auto ground = groundAt(node.x, node.y);
    if (ground.state != QueryState::Unknown && ground.terrain.known &&
        !ground.terrain.hole && ground.terrain.z - node.z >= 8.f)
      return true;
    const float top = columnTop(node.x, node.y, node.z);
    return top > -1e8f && top >= node.z + 6.f;
  }

  bool landingColumnClear(Position node) {
    prewarm(node);
    const auto ground = groundAt(node.x, node.y);
    if (terrainEnabled()) {
      if (ground.state == QueryState::Unknown)
        return false;
      if (ground.terrain.hole)
        return false;
      if (ground.terrain.liquid && ground.terrain.water >= node.z - 1.f)
        return false;
    }
    const float top = columnTop(node.x, node.y, node.z);
    if (top > -1e8f && top >= node.z + 6.f)
      return false;
    const float surface = ground.terrain.known && !ground.terrain.hole
                              ? ground.terrain.z
                              : node.z;
    Position sky{node.x, node.y, std::max(node.z, surface) + 160.f};
    Position low{node.x, node.y, std::max(node.z, surface) + 2.f};
    const auto hit = raycast(sky, low);
    return hit.state == QueryState::Clear;
  }

  bool groundSegmentClear(Position from, Position to) {
    if (!terrainEnabled())
      return true;
    const float span = std::hypot(from.x - to.x, from.y - to.y);
    const int samples = std::max(1, int(std::ceil(span / 1.25f)));
    float previous = 0;
    bool havePrevious = false;
    for (int i = 0; i <= samples; ++i) {
      const Position p = mix(from, to, float(i) / float(samples));
      const auto ground = groundAt(p.x, p.y);
      if (ground.state == QueryState::Unknown) {
        havePrevious = false;
        continue;
      }
      if (!ground.terrain.known || ground.terrain.hole)
        return false;
      if (havePrevious && std::abs(ground.terrain.z - previous) > 2.2f)
        return false;
      previous = ground.terrain.z;
      havePrevious = true;
    }
    return true;
  }
};

} // namespace spatial
