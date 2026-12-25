#pragma once
#include "navigation.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

// Outdoor pure-pursuit helpers: shorten the carrot into sharp Recast
// trunk-avoidance corners, then pull it back along the route if the direct
// chord from the player crosses a cutout or a low-clearance edge.
using WalkableChord = std::function<bool(Position, Position)>;

inline float outdoorHorizontal(Position a, Position b) {
  return std::hypot(a.x - b.x, a.y - b.y);
}

inline Position outdoorMix(Position a, Position b, float t) {
  return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
          a.z + (b.z - a.z) * t};
}

inline float outdoorAngle(float value) {
  return std::remainder(value, 6.28318530718f);
}

inline Position projectOnOutdoorRoute(Position from,
                                      const std::vector<Position> &points,
                                      size_t next, size_t &segment) {
  if (points.empty()) {
    segment = 0;
    return from;
  }
  if (next == 0 || points.size() == 1) {
    segment = 0;
    return points.front();
  }
  const size_t i = next - 1;
  Position a = points[i], b = points[std::min(next, points.size() - 1)];
  float dx = b.x - a.x, dy = b.y - a.y;
  float length2 = dx * dx + dy * dy;
  float t = length2 > 1e-6f ? std::clamp(((from.x - a.x) * dx +
                                          (from.y - a.y) * dy) /
                                             length2,
                                         0.0f, 1.0f)
                            : 0;
  segment = i;
  return outdoorMix(a, b, t);
}

inline Position outdoorPointAlongRoute(Position from,
                                       const std::vector<Position> &points,
                                       size_t next, float look) {
  if (points.empty())
    return from;
  if (next >= points.size())
    return points.back();
  size_t i = 0;
  Position cursor = projectOnOutdoorRoute(from, points, next, i);
  float left = std::max(0.0f, look);
  while (i + 1 < points.size() && left > 0.01f) {
    Position target = points[i + 1];
    float span = outdoorHorizontal(cursor, target);
    if (span >= left)
      return outdoorMix(cursor, target, left / std::max(span, 1e-4f));
    left -= span;
    cursor = target;
    ++i;
  }
  return points.back();
}

inline float outdoorRemainToEnd(Position from,
                                const std::vector<Position> &points,
                                size_t next) {
  if (points.empty() || next >= points.size())
    return 0;
  float d = outdoorHorizontal(from, points[next]);
  for (size_t i = next; i + 1 < points.size(); ++i)
    d += outdoorHorizontal(points[i], points[i + 1]);
  return d;
}

// Sharpest bend within the outdoor carrot window, plus yards to that vertex.
inline void outdoorUpcomingBend(Position from,
                                const std::vector<Position> &points,
                                size_t next, float window, float &bend,
                                float &distanceToBend) {
  bend = 0;
  distanceToBend = window;
  if (next >= points.size() || next + 1 >= points.size())
    return;
  float travelled = outdoorHorizontal(from, points[next]);
  Position prev = from;
  for (size_t i = next; i + 1 < points.size(); ++i) {
    Position a = i == next ? from : points[i - 1];
    Position b = points[i];
    Position c = points[i + 1];
    if (i != next)
      travelled += outdoorHorizontal(points[i - 1], b);
    if (travelled > window + 0.05f)
      break;
    float h1 = std::atan2(b.y - a.y, b.x - a.x);
    float h2 = std::atan2(c.y - b.y, c.x - b.x);
    float turn = std::abs(outdoorAngle(h2 - h1));
    if (turn > bend) {
      bend = turn;
      distanceToBend = travelled;
    }
    prev = b;
  }
  (void)prev;
}

inline float outdoorLookaheadDistance(float remainToEnd, float bend,
                                      float distanceToBend) {
  float look = remainToEnd < 4.5f ? remainToEnd
                                  : std::clamp(remainToEnd, 4.5f, 6.0f);
  // Sharp trunk-avoidance corners keep the carrot on the detour instead of
  // cutting a 4.5-6 yard chord across the Recast cutout.
  if (bend > 0.70f)
    look = std::min(look, std::max(1.35f, distanceToBend + 0.30f));
  else if (bend > 0.40f)
    look = std::min(look, std::max(2.10f, distanceToBend + 0.70f));
  const float floor = std::min(remainToEnd, 1.15f);
  return std::max(look, floor);
}

inline Position clampOutdoorLookahead(
    Position from, const std::vector<Position> &points, size_t next, float look,
    const WalkableChord &chordClear) {
  Position carrot = outdoorPointAlongRoute(from, points, next, look);
  if (!chordClear || chordClear(from, carrot))
    return carrot;
  float lo = 0.35f, hi = look;
  Position best = outdoorPointAlongRoute(from, points, next, lo);
  if (chordClear(from, best)) {
    for (int i = 0; i < 12; ++i) {
      const float mid = 0.5f * (lo + hi);
      Position sample = outdoorPointAlongRoute(from, points, next, mid);
      if (chordClear(from, sample)) {
        best = sample;
        lo = mid;
      } else {
        hi = mid;
      }
    }
    return best;
  }
  // Even a short chord failed: stay on the next route vertex so pursuit
  // tracks the detour instead of the blocked carrot.
  if (next < points.size())
    return points[next];
  return best;
}

inline Position outdoorLookaheadTarget(Position from,
                                       const std::vector<Position> &points,
                                       size_t next,
                                       const WalkableChord &chordClear = {}) {
  if (points.empty())
    return from;
  if (next >= points.size())
    return points.back();
  const float remain = outdoorRemainToEnd(from, points, next);
  float bend = 0, distanceToBend = 6.0f;
  outdoorUpcomingBend(from, points, next, 6.0f, bend, distanceToBend);
  const float look = outdoorLookaheadDistance(remain, bend, distanceToBend);
  return clampOutdoorLookahead(from, points, next, look, chordClear);
}
