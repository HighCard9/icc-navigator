#pragma once
#include "navigation.h"
#include "patrol_loop.h"
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

struct LoopLegDiag {
  Position from{};
  Position to{};
  float straight = 0;
  float pathLength = 0;
  int vertices = 0;
  bool complete = false;
  bool partial = false;
  float endToGoal = 0;
  int tilesNeeded = 0;
  int tilesLoaded = 0;
  std::string clearanceTier;
  std::string clamps;
  std::string message;
};

struct RoutedPatrolLoop {
  PatrolLoop drawn;
  PatrolLoop routed;
  std::vector<LoopLegDiag> legs;
  float drawnLength = 0;
  float routedLength = 0;
  int tilesNeeded = 0;
  int tilesLoaded = 0;
  bool complete = false;
  std::string message;
};

inline void loopBounds(const PatrolLoop &loop, float &minX, float &maxX,
                       float &minY, float &maxY) {
  minX = maxX = minY = maxY = 0;
  if (loop.points().empty())
    return;
  minX = maxX = loop.points().front().x;
  minY = maxY = loop.points().front().y;
  for (auto p : loop.points()) {
    minX = std::min(minX, p.x);
    maxX = std::max(maxX, p.x);
    minY = std::min(minY, p.y);
    maxY = std::max(maxY, p.y);
  }
}

inline bool loadLoopTiles(Navigation &nav, const PatrolLoop &loop,
                          float marginYards = 400.f) {
  if (loop.points().empty())
    return false;
  float minX, maxX, minY, maxY;
  loopBounds(loop, minX, maxX, minY, maxY);
  return nav.prepareBox(minX - marginYards, maxX + marginYards,
                        minY - marginYards, maxY + marginYards);
}

inline void appendRoutePoints(std::vector<Position> &out,
                              const std::vector<Position> &leg) {
  for (size_t i = 0; i < leg.size(); ++i) {
    if (!out.empty()) {
      const float d = std::hypot(leg[i].x - out.back().x, leg[i].y - out.back().y);
      if (d < 0.35f)
        continue;
    }
    out.push_back(leg[i]);
  }
}

inline RoutedPatrolLoop planRoutedPatrol(Navigation &nav,
                                         const PatrolLoop &drawn) {
  RoutedPatrolLoop out;
  out.drawn = drawn;
  out.drawnLength = drawn.length();
  if (!drawn.closed()) {
    out.message = "Patrol loop is not closed.";
    return out;
  }
  nav.resetCorridorKeep();
  if (!loadLoopTiles(nav, drawn, 400.f)) {
    out.message = "Could not load navigation tiles for the patrol loop.";
    return out;
  }
  float minX, maxX, minY, maxY;
  loopBounds(drawn, minX, maxX, minY, maxY);
  nav.countTilesInBox(minX - 400.f, maxX + 400.f, minY - 400.f, maxY + 400.f,
                      out.tilesNeeded, out.tilesLoaded);

  std::vector<Position> concat;
  const auto &pts = drawn.points();
  for (size_t i = 0; i < pts.size(); ++i) {
    Position from = pts[i];
    Position to = pts[(i + 1) % pts.size()];
    nav.prepareCorridor(from, to, 400.f);
    auto leg = nav.route(from, to);
    if ((!leg.complete || leg.partial) && nav.lazy()) {
      loadLoopTiles(nav, drawn, 800.f);
      nav.prepareCorridor(from, to, 800.f);
      leg = nav.route(from, to);
    }
    LoopLegDiag diag;
    diag.from = from;
    diag.to = to;
    diag.straight = leg.straightDistance;
    diag.pathLength = leg.distance;
    diag.vertices = leg.vertexCount;
    diag.complete = leg.complete;
    diag.partial = leg.partial;
    diag.endToGoal = leg.endToGoal;
    diag.tilesNeeded = leg.tilesNeeded;
    diag.tilesLoaded = leg.tilesLoadedAlongCorridor;
    diag.clearanceTier = leg.clearanceTier;
    diag.clamps = leg.clamps;
    diag.message = leg.message;
    out.legs.push_back(diag);
    if (!leg.complete || leg.partial || leg.points.size() < 2) {
      std::ostringstream s;
      s << "Patrol leg " << (i + 1) << " failed: " << leg.message;
      out.message = s.str();
      return out;
    }
    appendRoutePoints(concat, leg.points);
  }
  if (concat.size() >= 2) {
    const float close = std::hypot(concat.front().x - concat.back().x,
                                   concat.front().y - concat.back().y);
    if (close < 1.0f)
      concat.pop_back();
  }
  out.routed.setPoints(std::move(concat));
  out.routedLength = out.routed.length();
  if (!out.routed.closed()) {
    out.message = "Routed patrol loop is too short or open.";
    return out;
  }
  out.complete = true;
  std::ostringstream s;
  s << "Routed closed patrol loop: " << out.legs.size() << " legs, drawn "
    << int(out.drawnLength) << " yd, navmesh " << int(out.routedLength)
    << " yd, tiles " << out.tilesLoaded << "/" << out.tilesNeeded;
  out.message = s.str();
  return out;
}

inline std::vector<Position> sliceLoopForward(const PatrolLoop &loop,
                                              Position player,
                                              float sProg = -1.f) {
  std::vector<Position> out;
  if (!loop.closed())
    return out;
  LoopProjection proj;
  if (sProg >= 0.f)
    proj = loop.projectForward(player, sProg, 40.f);
  if (!proj.valid)
    proj = loop.project(player);
  float s0 = proj.valid ? proj.s : 0.f;
  if (sProg >= 0.f && proj.valid) {
    const float ahead = loop.forwardDelta(sProg, s0);
    if (ahead > loop.length() * 0.5f)
      s0 = loop.wrap(sProg);
  }
  out.push_back(proj.valid ? proj.point : player);
  const auto &pts = loop.points();
  const size_t n = pts.size();
  size_t i = proj.valid ? (proj.segment + 1) % n : 0;
  for (size_t k = 0; k < n; ++k) {
    const Position v = pts[i];
    if (std::hypot(v.x - out.back().x, v.y - out.back().y) >= 0.35f)
      out.push_back(v);
    i = (i + 1) % n;
  }
  const Position close = loop.pointAt(s0);
  if (std::hypot(close.x - out.back().x, close.y - out.back().y) >= 0.35f)
    out.push_back(close);
  return out;
}

inline Position nearestForwardLoopPoint(const PatrolLoop &loop, Position player,
                                        float sProg, float minAhead = 8.f) {
  auto proj = loop.projectForward(player, sProg, 40.f);
  if (!proj.valid)
    proj = loop.project(player);
  float s = proj.valid ? proj.s : sProg;
  float ahead = loop.forwardDelta(sProg, s);
  if (ahead > loop.length() * 0.5f)
    s = sProg;
  return loop.pointAt(loop.wrap(s + minAhead));
}
