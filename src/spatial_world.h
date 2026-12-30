#pragma once
#include "terrain.h"
#include "vmap_collision.h"

namespace spatial {
enum class State { Unknown, Clear, Hit };
enum class Source { None, Terrain, Model, Liquid };
struct Trace {
  State state = State::Unknown;
  Source source = Source::None;
  Position point{};
  float distance = 0;
  bool terrainKnown = false, modelsKnown = false;
};

inline const char *label(TileStatus status) {
  switch (status) {
    case TileStatus::Ready: return "ready";
    case TileStatus::Loading: return "loading";
    case TileStatus::Invalid: return "invalid";
    case TileStatus::Missing: return "missing";
    case TileStatus::Disabled: return "disabled";
    default: return "unknown";
  }
}

class World {
  Terrain &tiles_;
  VmapCollision &models_;
public:
  World(Terrain &tiles, VmapCollision &models) : tiles_(tiles), models_(models) {}

  float floor(float x, float y) const {
    auto t = tiles_.sample(x,y);
    if (!t.known || (t.hole && !t.liquid)) return -1e9f;
    return t.liquid ? t.water : t.z;
  }

  // Walkable bridges can be above ground and tunnels can lie under it.
  // Only veto shortcuts crossing a known rise from an exposed start.
  bool groundChord(Position a, Position b) const {
    auto start = tiles_.sample(a.x,a.y);
    if (!start.known || start.hole || start.z > a.z + 1.4f) return true;
    const float length = std::hypot(a.x-b.x,a.y-b.y);
    const int n = std::clamp(int(std::ceil(length/.7f)),1,128);
    for (int i=1; i<=n; ++i) {
      const float u = float(i)/n;
      const auto s = tiles_.sample(a.x+(b.x-a.x)*u,a.y+(b.y-a.y)*u);
      if (s.known && !s.hole && s.z > a.z+(b.z-a.z)*u+1.2f) return false;
    }
    return true;
  }

  // Terrain sampling and triangle rays share a world-space distance.
  Trace ray(Position a, Position b) const {
    Trace result;
    const float dx=b.x-a.x, dy=b.y-a.y, dz=b.z-a.z;
    const float length = std::hypot(dx,dy,dz);
    if (!std::isfinite(length) || length>1024.f) return result;
    const auto model = models_.raycast(a,b);
    result.modelsKnown = models_.covered(a) && models_.covered(b);
    result.terrainKnown = true;
    const int n = std::max(1,int(std::ceil(std::hypot(dx,dy)/1.25f)));
    float prior = 0;
    for (int i=0; i<=n; ++i) {
      const float t = float(i)/n;
      Position p{a.x+t*dx,a.y+t*dy,a.z+t*dz};
      auto s = tiles_.sample(p.x,p.y);
      if (!s.known || (s.hole && !s.liquid)) {
        result.terrainKnown = false;
        prior = 0;
        continue;
      }
      const float clearance = p.z - (s.liquid ? s.water : s.z);
      if (clearance <= 0) {
        const float u = prior > 0 ? (i-1+prior/(prior-clearance))/n : t;
        result.distance = length*u;
        result.point = {a.x+u*dx,a.y+u*dy,a.z+u*dz};
        result.source = s.liquid ? Source::Liquid : Source::Terrain;
        result.state = State::Hit;
        break;
      }
      prior = clearance;
    }
    if (model.hit && (result.state != State::Hit || model.distance < result.distance)) {
      result.state = State::Hit;
      result.point = model.point;
      result.distance = model.distance;
      result.source = Source::Model;
    }
    if (result.state != State::Hit && result.modelsKnown && result.terrainKnown)
      result.state = State::Clear;
    return result;
  }

  // Sample the center, shoulders, feet and head. This is a conservative
  // steering probe, not an exact continuous capsule intersection.
  Trace sweep(Position a, Position b) const {
    const float dx=b.x-a.x, dy=b.y-a.y;
    const float len=std::hypot(dx,dy);
    const float x=len>.01f ? -.9f*dy/len : .9f;
    const float y=len>.01f ? .9f*dx/len : 0.f;
    const Position offsets[]={{0,0,.35f},{x,y,1.1f},{-x,-y,1.1f},
                              {0,0,2.6f},{0,0,1.4f}};
    Trace result;
    result.state = State::Clear;
    result.terrainKnown = result.modelsKnown = true;
    for (auto d : offsets) {
      auto hit=ray({a.x+d.x,a.y+d.y,a.z+d.z},{b.x+d.x,b.y+d.y,b.z+d.z});
      if (hit.state == State::Hit) return hit;
      result.terrainKnown &= hit.terrainKnown;
      result.modelsKnown &= hit.modelsKnown;
      if (hit.state == State::Unknown) result.state = State::Unknown;
    }
    return result;
  }

  bool landing(Position p) const {
    auto s = tiles_.sample(p.x,p.y);
    if (s.known && (s.hole || s.liquid || std::abs(p.z-s.z)>3.5f)) return false;
    return ray({p.x,p.y,p.z+80.f},{p.x,p.y,p.z+2.f}).state != State::Hit;
  }
};
}
