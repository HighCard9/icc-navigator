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
  bool straightFallback = false;
  float endToGoal = 0;
  int tilesNeeded = 0;
  int tilesLoaded = 0;
  float startPolyDist = -1;
  float endPolyDist = -1;
  unsigned short startFlags = 0, endFlags = 0;
  unsigned char startArea = 0, endArea = 0;
  bool disconnected = false;
  std::string clearanceTier;
  std::string clamps;
  std::string message;
  int fenceCrossingsFound = 0;
  int fenceCrossingsAvoided = 0;
};

struct LoopAdjust {
  int index = 0;
  Position from{};
  Position to{};
  float yards = 0;
};

struct RoutedPatrolLoop {
  PatrolLoop drawn;
  PatrolLoop routed;
  std::vector<LoopLegDiag> legs;
  std::vector<LoopAdjust> adjustments;
  std::vector<std::vector<Position>> failedLegs;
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

inline bool pointNeedsMove(Navigation &nav, Position point, Position prev,
                           Position next) {
  Position snapped{};
  if (!nav.snapNear(point, 1.5f, 15.f, snapped))
    return true;
  if (!nav.connected(snapped, prev) || !nav.connected(snapped, next))
    return true;
  return false;
}

inline bool relocateLoopPoint(Navigation &nav, Position original, Position prev,
                              Position next, Position &out, float &moved) {
  Position best{};
  float bestDist = 1e9f;
  bool found = false;
  bool foundLinked = false;
  for (float radius = 2.f; radius <= 10.f; radius += 2.f) {
    const int samples = 12;
    for (int i = 0; i < samples; ++i) {
      const float ang = float(i) * 6.2831853f / float(samples);
      Position guess{original.x + radius * std::cos(ang),
                     original.y + radius * std::sin(ang), original.z};
      Position hit{};
      if (!nav.snapNear(guess, 1.5f, 15.f, hit))
        continue;
      const float dist =
          std::hypot(hit.x - original.x, hit.y - original.y);
      if (dist > 10.05f)
        continue;
      const bool linked =
          nav.connected(prev, hit) && nav.connected(hit, next);
      if (linked && (!foundLinked || dist < bestDist)) {
        best = hit;
        bestDist = dist;
        found = foundLinked = true;
      } else if (!foundLinked && dist < bestDist) {
        best = hit;
        bestDist = dist;
        found = true;
      }
    }
    if (foundLinked)
      break;
  }
  if (!found)
    return false;
  out = best;
  moved = bestDist;
  return true;
}

inline void describeFailedLeg(Navigation &nav, LoopLegDiag &diag) {
  Position snap{};
  nav.nearestPoly(diag.from, 20.f, 20.f, snap, diag.startPolyDist,
                  diag.startFlags, diag.startArea);
  nav.nearestPoly(diag.to, 20.f, 20.f, snap, diag.endPolyDist, diag.endFlags,
                  diag.endArea);
  diag.disconnected = !nav.connected(diag.from, diag.to);
  std::ostringstream s;
  s << diag.message << " from=" << diag.from.x << "," << diag.from.y << ","
    << diag.from.z << " to=" << diag.to.x << "," << diag.to.y << "," << diag.to.z
    << " start_poly=" << diag.startPolyDist << " end_poly=" << diag.endPolyDist
    << " start_flags=" << diag.startFlags << " end_flags=" << diag.endFlags
    << " start_area=" << int(diag.startArea) << " end_area=" << int(diag.endArea)
    << " disconnected=" << (diag.disconnected ? 1 : 0);
  diag.message = s.str();
}

inline RoutedPatrolLoop planRoutedPatrol(Navigation &nav,
                                         const PatrolLoop &drawnIn) {
  PatrolLoop drawn = drawnIn;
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

  std::vector<Position> pts = drawn.points();
  for (size_t i = 0; i < pts.size(); ++i) {
    Position prev = pts[(i + pts.size() - 1) % pts.size()];
    Position next = pts[(i + 1) % pts.size()];
    if (!pointNeedsMove(nav, pts[i], prev, next))
      continue;
    Position moved{};
    float yards = 0;
    if (!relocateLoopPoint(nav, pts[i], prev, next, moved, yards)) {
      std::ostringstream s;
      s << "Patrol point " << (i + 1)
        << " has no walkable candidate within 10 yd.";
      out.message = s.str();
      out.drawn = drawn;
      return out;
    }
    out.adjustments.push_back({int(i + 1), pts[i], moved, yards});
    pts[i] = moved;
  }
  drawn.setPoints(pts);
  out.drawn = drawn;

  std::vector<Position> concat;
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
    if (!leg.complete || leg.partial || leg.points.size() < 2) {
      Position wideFrom = from, wideTo = to;
      nav.snapNear(from, 8.f, 20.f, wideFrom);
      nav.snapNear(to, 8.f, 20.f, wideTo);
      auto retry = nav.route(wideFrom, wideTo);
      if (retry.complete && !retry.partial && retry.points.size() >= 2)
        leg = retry;
      else if (retry.partial && retry.points.size() >= 2)
        leg = retry;
    }
    if ((!leg.complete || leg.points.size() < 2)) {
      Position movedFrom = from, movedTo = to;
      float unused = 0;
      const bool movedA =
          relocateLoopPoint(nav, from, pts[(i + pts.size() - 1) % pts.size()],
                            to, movedFrom, unused);
      const bool movedB =
          relocateLoopPoint(nav, to, from, pts[(i + 2) % pts.size()], movedTo,
                            unused);
      if (movedA || movedB) {
        auto retry = nav.route(movedA ? movedFrom : from, movedB ? movedTo : to);
        if (retry.points.size() >= 2)
          leg = retry;
        if (movedA) {
          pts[i] = movedFrom;
          from = movedFrom;
        }
        if (movedB) {
          pts[(i + 1) % pts.size()] = movedTo;
          to = movedTo;
        }
      }
    }
    LoopLegDiag diag;
    diag.from = from;
    diag.to = to;
    diag.straight = leg.straightDistance > 0 ? leg.straightDistance
                                             : std::hypot(to.x - from.x, to.y - from.y);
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
    diag.fenceCrossingsFound = leg.fenceCrossingsFound;
    diag.fenceCrossingsAvoided = leg.fenceCrossingsAvoided;
    if (leg.points.size() >= 2 && (leg.complete || leg.partial)) {
      appendRoutePoints(concat, leg.points);
    } else {
      diag.straightFallback = true;
      describeFailedLeg(nav, diag);
      std::vector<Position> straight{from, to};
      out.failedLegs.push_back(straight);
      appendRoutePoints(concat, straight);
    }
    out.legs.push_back(diag);
  }
  drawn.setPoints(pts);
  out.drawn = drawn;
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
  int fenceFound = 0, fenceAvoided = 0;
  for (const auto &leg : out.legs) {
    fenceFound += leg.fenceCrossingsFound;
    fenceAvoided += leg.fenceCrossingsAvoided;
  }
  std::ostringstream s;
  s << "Routed closed patrol loop: " << out.legs.size() << " legs, drawn "
    << int(out.drawnLength) << " yd, navmesh " << int(out.routedLength)
    << " yd, tiles " << out.tilesLoaded << "/" << out.tilesNeeded
    << " fence_crossings_found=" << fenceFound
    << " fence_crossings_avoided=" << fenceAvoided;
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

inline constexpr float kPatrolOnLoopYards = 4.f;

inline float patrolLoopLateral(const PatrolLoop &loop, Position player,
                               float sProg = -1.f) {
  LoopProjection proj;
  if (sProg >= 0.f)
    proj = loop.projectForward(player, sProg, 40.f);
  if (!proj.valid)
    proj = loop.project(player);
  return proj.valid ? proj.dPerp : 1e9f;
}

inline std::vector<Position>
joinPatrolFromPlayer(const PatrolLoop &loop, Position player, float sProg,
                     const std::vector<Position> *approach = nullptr) {
  auto slice = sliceLoopForward(loop, player, sProg);
  if (patrolLoopLateral(loop, player, sProg) <= kPatrolOnLoopYards)
    return slice;
  std::vector<Position> out;
  if (approach && approach->size() >= 2) {
    out = *approach;
  } else {
    out.push_back(player);
    out.push_back(nearestForwardLoopPoint(loop, player, sProg, 8.f));
  }
  Position join = out.back();
  auto rest = sliceLoopForward(loop, join, sProg);
  appendRoutePoints(out, rest);
  if (out.size() < 2) {
    out = {player, nearestForwardLoopPoint(loop, player, sProg, 8.f)};
  }
  return out;
}

inline std::vector<Position> buildPatrolRoute(Navigation &nav,
                                              const PatrolLoop &loop,
                                              Position player, float sProg) {
  if (patrolLoopLateral(loop, player, sProg) <= kPatrolOnLoopYards)
    return sliceLoopForward(loop, player, sProg);
  Position ahead = nearestForwardLoopPoint(loop, player, sProg, 8.f);
  nav.prepareCorridor(player, ahead, 400.f);
  auto approach = nav.route(player, ahead);
  if ((!approach.complete || approach.points.size() < 2) && nav.lazy()) {
    nav.prepareCorridor(player, ahead, 1600.f);
    approach = nav.route(player, ahead);
  }
  if (approach.points.size() >= 2)
    return joinPatrolFromPlayer(loop, player, sProg, &approach.points);
  return joinPatrolFromPlayer(loop, player, sProg, nullptr);
}

inline float pathHeading(Position a, Position b) {
  return std::atan2(b.y - a.y, b.x - a.x);
}

inline float pathTurn(Position a, Position b, Position c) {
  float h1 = pathHeading(a, b);
  float h2 = pathHeading(b, c);
  float d = h2 - h1;
  while (d > 3.14159265f)
    d -= 6.2831853f;
  while (d < -3.14159265f)
    d += 6.2831853f;
  return std::abs(d);
}

// Drop near-duplicate vertices and short reverse zigzags that make the
// outdoor controller stop and turn in place at a node approach.
inline std::vector<Position> prunePathZigzags(const std::vector<Position> &pts,
                                              float dupYards = 0.55f,
                                              float zigzagYards = 2.6f) {
  if (pts.size() < 2)
    return pts;
  std::vector<Position> compact;
  compact.push_back(pts.front());
  for (size_t i = 1; i < pts.size(); ++i) {
    const float d =
        std::hypot(pts[i].x - compact.back().x, pts[i].y - compact.back().y);
    if (d < dupYards && i + 1 < pts.size())
      continue;
    compact.push_back(pts[i]);
  }
  if (compact.size() < 3)
    return compact;
  std::vector<Position> out;
  out.push_back(compact.front());
  for (size_t i = 1; i + 1 < compact.size(); ++i) {
    const Position &a = out.back();
    const Position &b = compact[i];
    const Position &c = compact[i + 1];
    const float ab = std::hypot(b.x - a.x, b.y - a.y);
    const float bc = std::hypot(c.x - b.x, c.y - b.y);
    const float ac = std::hypot(c.x - a.x, c.y - a.y);
    const float turn = pathTurn(a, b, c);
    const bool shortLegs = ab <= zigzagYards && bc <= zigzagYards;
    const bool reverse = turn > 2.35f;
    const bool foldsBack = ac + 0.15f < ab;
    if (shortLegs && (reverse || foldsBack))
      continue;
    if (ab < dupYards)
      continue;
    out.push_back(b);
  }
  out.push_back(compact.back());
  return out;
}
