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
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

struct LoopProjection {
  bool valid = false;
  float s = 0, dPerp = 0, length = 0;
  Position point{};
  size_t segment = 0;
};

struct RejoinPlan {
  bool valid = false;
  float sNow = 0, dPerp = 0, sRejoin = 0, length = 0;
  Position point{};
  int steps = 0;
  std::string message;
};

class PatrolLoop {
  std::vector<Position> points_;
  std::vector<float> prefix_;
  float length_ = 0;
  bool looping_ = true;

  static float horiz(Position a, Position b) {
    return std::hypot(a.x - b.x, a.y - b.y);
  }
  static Position mix(Position a, Position b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t};
  }
  size_t segmentCount() const {
    if (points_.size() < 2)
      return 0;
    return looping_ ? points_.size() : points_.size() - 1;
  }
  Position segmentEnd(size_t i) const {
    if (looping_)
      return points_[(i + 1) % points_.size()];
    return points_[i + 1];
  }
  void rebuild() {
    prefix_.assign(points_.size() + 1, 0);
    length_ = 0;
    if (points_.size() < 2)
      return;
    const size_t segs = segmentCount();
    for (size_t i = 0; i < segs; ++i) {
      length_ += horiz(points_[i], segmentEnd(i));
      prefix_[i + 1] = length_;
    }
    for (size_t i = segs + 1; i < prefix_.size(); ++i)
      prefix_[i] = length_;
  }

public:
  void clear() {
    points_.clear();
    prefix_.clear();
    length_ = 0;
    looping_ = true;
  }
  void setLooping(bool looping) {
    looping_ = looping;
    rebuild();
  }
  bool looping() const { return looping_; }
  void setPoints(std::vector<Position> points) {
    points_ = std::move(points);
    rebuild();
  }
  bool add(Position p) {
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
      return false;
    if (!points_.empty() && horiz(points_.back(), p) < 1.0f)
      return false;
    points_.push_back(p);
    rebuild();
    return true;
  }
  const std::vector<Position> &points() const { return points_; }
  float length() const { return length_; }
  float vertexS(size_t i) const {
    return i < prefix_.size() ? prefix_[i] : 0.f;
  }
  bool closed() const {
    if (looping_)
      return points_.size() >= 3 && length_ > 8.f;
    return points_.size() >= 2 && length_ > 8.f;
  }
  float wrap(float s) const {
    if (length_ <= 0)
      return 0;
    if (!looping_)
      return std::clamp(s, 0.f, length_);
    float m = std::fmod(s, length_);
    return m < 0 ? m + length_ : m;
  }
  // Forward distance from `from` to `to` along the closed loop, in [0, L).
  float forwardDelta(float from, float to) const {
    return wrap(to - from);
  }
  Position pointAt(float s) const {
    if (points_.empty())
      return {};
    if (points_.size() == 1 || length_ <= 0)
      return points_.front();
    s = wrap(s);
    const size_t segs = segmentCount();
    for (size_t i = 0; i < segs; ++i) {
      float a = prefix_[i], b = prefix_[i + 1];
      if (s <= b || i + 1 == segs) {
        float span = std::max(0.0001f, b - a);
        float t = std::clamp((s - a) / span, 0.f, 1.f);
        return mix(points_[i], segmentEnd(i), t);
      }
    }
    return points_.back();
  }
  LoopProjection projectForward(Position p, float sProg,
                               float windowYards = 40.f) const {
    LoopProjection out;
    out.length = length_;
    if (!closed())
      return out;
    const float start = wrap(sProg);
    const float window = std::max(4.f, windowYards);
    float best = 1e9f;
    const size_t segs = segmentCount();
    for (size_t i = 0; i < segs; ++i) {
      Position a = points_[i], b = segmentEnd(i);
      float dx = b.x - a.x, dy = b.y - a.y;
      float len2 = dx * dx + dy * dy;
      float t = len2 > 1e-6f ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) /
                                              len2,
                                          0.f, 1.f)
                             : 0.f;
      const float s = prefix_[i] + t * horiz(a, b);
      const float ahead = looping_ ? forwardDelta(start, s) : (s - start);
      if (ahead > window)
        continue;
      if (!looping_ && ahead < -1.f)
        continue;
      Position q = mix(a, b, t);
      float d = horiz(p, q);
      // Prefer the forward hit; a slightly farther forward point beats a
      // closer point that sits behind the current progress.
      if (d < best) {
        best = d;
        out.valid = true;
        out.dPerp = d;
        out.point = q;
        out.segment = i;
        out.s = s;
      }
    }
    return out;
  }
  LoopProjection project(Position p) const {
    LoopProjection out;
    out.length = length_;
    if (!closed())
      return out;
    float best = 1e9f;
    const size_t segs = segmentCount();
    for (size_t i = 0; i < segs; ++i) {
      Position a = points_[i], b = segmentEnd(i);
      float dx = b.x - a.x, dy = b.y - a.y;
      float len2 = dx * dx + dy * dy;
      float t = len2 > 1e-6f ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) /
                                              len2,
                                          0.f, 1.f)
                             : 0.f;
      Position q = mix(a, b, t);
      float d = horiz(p, q);
      if (d < best) {
        best = d;
        out.valid = true;
        out.dPerp = d;
        out.point = q;
        out.segment = i;
        out.s = prefix_[i] + t * horiz(a, b);
      }
    }
    return out;
  }
};

inline constexpr float rejoinK = 1.35f;
inline constexpr float rejoinMin = 8.f;
inline constexpr float rejoinMax = 45.f;
inline constexpr float rejoinSkipCap = 70.f;
inline constexpr float rejoinStep = 6.f;

// Diagonal / hypotenuse forward rejoin. Never snaps back to the leave point
// and never walks backward behind monotonic progress s_prog.
template <class Pathable>
inline RejoinPlan planForwardRejoin(const PatrolLoop &loop, Position player,
                                    float sProg, Pathable pathable) {
  RejoinPlan plan;
  auto proj = loop.project(player);
  plan.length = loop.length();
  if (!proj.valid) {
    plan.message = "Patrol loop is not closed.";
    return plan;
  }
  plan.sNow = proj.s;
  plan.dPerp = proj.dPerp;
  float advance =
      std::clamp(rejoinK * proj.dPerp, rejoinMin, rejoinMax);
  float s = loop.wrap(proj.s + advance);
  // Keep rejoin ahead of recorded progress, including wrap-around.
  float behind = loop.forwardDelta(s, sProg);
  if (behind > 0.05f && behind < loop.length() * 0.5f)
    s = loop.wrap(sProg + rejoinMin);
  float start = s;
  for (int step = 0; step < 16; ++step) {
    Position goal = loop.pointAt(s);
    if (pathable(player, goal)) {
      plan.valid = true;
      plan.sRejoin = s;
      plan.point = goal;
      plan.steps = step;
      plan.message = step ? "Forward rejoin stepped past an unpathable point."
                          : "Diagonal forward rejoin.";
      return plan;
    }
    s = loop.wrap(s + rejoinStep);
    if (loop.forwardDelta(start, s) > rejoinSkipCap)
      break;
    // Never wrap all the way behind progress while searching.
    if (loop.forwardDelta(sProg, s) > loop.length() * 0.5f)
      break;
  }
  plan.message = "No pathable forward rejoin within the skip cap.";
  return plan;
}

inline bool savePatrolLoop(const std::string &path, int mapId,
                           const PatrolLoop &loop) {
  std::ofstream f(path);
  if (!f)
    return false;
  f << "ICCNAV_LOOP 1\nmap " << mapId << "\n";
  for (auto p : loop.points())
    f << p.x << ' ' << p.y << ' ' << p.z << '\n';
  return bool(f);
}

inline bool loadPatrolLoop(const std::string &path, int &mapId,
                           PatrolLoop &loop) {
  std::ifstream f(path);
  if (!f)
    return false;
  std::string tag;
  int version = 0;
  if (!(f >> tag >> version) || tag != "ICCNAV_LOOP" || version != 1)
    return false;
  std::string key;
  if (!(f >> key >> mapId) || key != "map")
    return false;
  std::vector<Position> points;
  Position p;
  while (f >> p.x >> p.y >> p.z)
    points.push_back(p);
  loop.setLooping(true);
  loop.setPoints(std::move(points));
  return loop.closed();
}

inline PatrolLoop hillsbradPreset() {
  PatrolLoop loop;
  // Closed Hillsbrad Fields loop on Eastern Kingdoms (map 0). Z is a
  // starting guess; the GUI snaps each point onto the outdoor mesh.
  loop.setPoints({{-430.f, 150.f, 58.f},
                  {-560.f, 175.f, 56.f},
                  {-655.f, 95.f, 52.f},
                  {-640.f, 10.f, 48.f},
                  {-530.f, -25.f, 50.f},
                  {-415.f, 40.f, 55.f}});
  return loop;
}
