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
#include "flight.h"
#include "gatherer_profile.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

inline constexpr float kFlightPlateauSplitYards = 22.f;
inline constexpr float kFlightClimbLeadYards = 48.f;
inline constexpr float kFlightDescentHoldYards = 22.f;
inline constexpr float kFlightLevelFlatYards = 0.05f;
inline constexpr float kFlightLevelReverseYards = 1.0f;

using FlightFloorFn = std::function<float(Position)>;

struct FlightLevelStats {
  int waypoints = 0;
  int plateaus = 0;
  int transitions = 0;
  float originalTravel = 0;
  float leveledTravel = 0;
  int originalReversals = 0;
  int leveledReversals = 0;
  float originalMinZ = 0;
  float originalMaxZ = 0;
  float leveledMinZ = 0;
  float leveledMaxZ = 0;
};

struct FlightLevelResult {
  GathererProfile profile;
  FlightLevelStats stats;
  std::vector<float> floors;
  std::string summary;
};

inline float flightHoriz(Position a, Position b) {
  return std::hypot(a.x - b.x, a.y - b.y);
}

inline float flightVerticalTravel(const std::vector<Position> &points,
                                  bool loop) {
  if (points.size() < 2)
    return 0;
  float travel = 0;
  for (size_t i = 1; i < points.size(); ++i)
    travel += std::abs(points[i].z - points[i - 1].z);
  if (loop)
    travel += std::abs(points.front().z - points.back().z);
  return travel;
}

inline int flightVerticalReversals(const std::vector<Position> &points,
                                   bool loop,
                                   float threshold = kFlightLevelReverseYards) {
  if (points.size() < 2)
    return 0;
  std::vector<float> zs;
  zs.reserve(points.size() + 1);
  for (const auto &p : points)
    zs.push_back(p.z);
  if (loop)
    zs.push_back(points.front().z);
  int reversals = 0;
  int prev = 0;
  for (size_t i = 1; i < zs.size(); ++i) {
    const float d = zs[i] - zs[i - 1];
    if (std::abs(d) <= threshold)
      continue;
    const int sign = d > 0 ? 1 : -1;
    if (prev && sign != prev)
      ++reversals;
    prev = sign;
  }
  return reversals;
}

inline std::string formatGathererFloat(float value) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.6g", value);
  return buf;
}

inline std::string writeGathererProfileXml(const GathererProfile &profile) {
  std::ostringstream out;
  out << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
      << "<GathererProfile>\n"
      << "  <Vectors3>\n";
  for (const auto &wp : profile.waypoints) {
    out << "    <Vector3 X=\"" << formatGathererFloat(wp.position.x) << "\" Y=\""
        << formatGathererFloat(wp.position.y) << "\" Z=\""
        << formatGathererFloat(wp.position.z) << "\" Type=\""
        << gathererWaypointTypeName(wp.type) << "\" />\n";
  }
  out << "  </Vectors3>\n"
      << "  <NotLoop>" << (profile.notLoop ? "true" : "false") << "</NotLoop>\n"
      << "</GathererProfile>\n";
  return out.str();
}

inline bool saveGathererProfileFile(const std::string &path,
                                    const GathererProfile &profile) {
  std::ofstream out(path);
  if (!out)
    return false;
  out << writeGathererProfileXml(profile);
  return bool(out);
}

inline std::string flightLevelSummary(const FlightLevelStats &stats) {
  std::ostringstream out;
  out << "plateaus=" << stats.plateaus << " transitions=" << stats.transitions
      << " vertical " << int(stats.originalTravel + 0.5f) << "->"
      << int(stats.leveledTravel + 0.5f) << " yd reversals "
      << stats.originalReversals << "->" << stats.leveledReversals;
  return out.str();
}

// Bridge short dips without raising the entire loop. Each shoulder pair
// bounds a valley. Retain the original profile if any raised chord is unsafe.
using FlightChordFn = std::function<bool(Position, Position)>;
inline void bridgeFlightDips(const std::vector<Position> &raw,
                             std::vector<float> &z, bool loop,
                             const FlightChordFn &clear) {
  const int n = int(z.size());
  const auto original = z;
  for (int i = 0; i < n; ++i) {
    float span = 0, bottom = z[i], cap = original[i] + 8.f;
    for (int k = 1; k < std::min(n, 64) && (loop || i+k < n); ++k) {
      const int j = (i+k)%n, prev = (i+k-1)%n;
      span += flightHoriz(raw[prev], raw[j]);
      if (span > 220.f) break;
      const float level = std::min({z[i], z[j], cap});
      if (level > bottom + .5f) {
        bool safe = true;
        if (clear) {
          Position a = raw[i];
          a.z = z[i];
          for (int m = 1; m <= k; ++m) {
            const int idx = (i+m)%n;
            Position b = raw[idx];
            b.z = std::max(z[idx], level);
            if ((a.z > z[(i+m-1)%n] || b.z > z[idx]) && !clear(a,b)) {
              safe = false;
              break;
            }
            a = b;
          }
        }
        if (safe) {
          for (int m = 1; m < k; ++m)
            z[(i+m)%n] = std::max(z[(i+m)%n], level);
          bottom = level;
        }
      }
      if (z[j] >= z[i]) break;
      bottom = std::min(bottom, z[j]);
      cap = std::min(cap, original[j] + 8.f);
    }
  }
}

inline FlightLevelResult levelFlyingRoute(const GathererProfile &input,
                                          const FlightFloorFn &floorFn = {},
                                          const FlightChordFn &clear = {}) {
  FlightLevelResult result;
  result.profile = input;
  if (!input.valid || input.waypoints.size() < 2) {
    result.summary = "Flying route is too short to level.";
    return result;
  }
  const int n = int(input.waypoints.size());
  const bool loop = !input.notLoop;
  std::vector<Position> raw;
  raw.reserve(n);
  for (const auto &wp : input.waypoints)
    raw.push_back(wp.position);

  std::vector<float> floor(n);
  for (int i = 0; i < n; ++i) {
    floor[i] = raw[i].z;
    if (floorFn) {
      const float safe = floorFn(raw[i]);
      if (std::isfinite(safe) && safe > -1e8f)
        floor[i] = safe;
    }
  }
  if (floorFn) {
    const int segs = loop ? n : n - 1;
    for (int i = 0; i < segs; ++i) {
      const int j = (i + 1) % n;
      const float span = std::hypot(raw[j].x - raw[i].x, raw[j].y - raw[i].y);
      const int steps = int(std::clamp(std::ceil(span / 3.f), 4.f, 4096.f));
      for (int s = 1; s < steps; ++s) {
        const float t = float(s) / steps;
        Position sample{raw[i].x + (raw[j].x - raw[i].x) * t,
                        raw[i].y + (raw[j].y - raw[i].y) * t,
                        raw[i].z + (raw[j].z - raw[i].z) * t};
        const float safe = floorFn(sample);
        floor[i] = std::max(floor[i], safe);
        floor[j] = std::max(floor[j], safe);
      }
    }
  }
  result.floors = floor;

  std::vector<std::vector<int>> plateaus;
  std::vector<int> cur{0};
  float cmin = floor[0], cmax = floor[0];
  for (int i = 1; i < n; ++i) {
    const float nmin = std::min(cmin, floor[i]);
    const float nmax = std::max(cmax, floor[i]);
    if (nmax - nmin <= kFlightPlateauSplitYards) {
      cur.push_back(i);
      cmin = nmin;
      cmax = nmax;
    } else {
      plateaus.push_back(cur);
      cur = {i};
      cmin = cmax = floor[i];
    }
  }
  plateaus.push_back(cur);
  if (loop && plateaus.size() > 1) {
    std::vector<int> comb = plateaus.back();
    comb.insert(comb.end(), plateaus.front().begin(), plateaus.front().end());
    float pmin = floor[comb.front()], pmax = pmin;
    for (int idx : comb) {
      pmin = std::min(pmin, floor[idx]);
      pmax = std::max(pmax, floor[idx]);
    }
    if (pmax - pmin <= kFlightPlateauSplitYards) {
      plateaus.front() = comb;
      plateaus.pop_back();
    }
  }

  std::vector<float> base(n, 0.f);
  for (const auto &plateau : plateaus) {
    float cruise = floor[plateau.front()];
    for (int idx : plateau)
      cruise = std::max(cruise, floor[idx]);
    for (int idx : plateau)
      base[idx] = cruise;
  }

  auto nextIndex = [&](int i) { return loop ? (i + 1) % n : std::min(i + 1, n - 1); };
  auto prevIndex = [&](int i) { return loop ? (i + n - 1) % n : std::max(i - 1, 0); };
  auto stepYards = [&](int i, int j) { return flightHoriz(raw[i], raw[j]); };

  std::vector<float> leveled = base;
  const int steps = loop ? n : n - 1;
  for (int i = 0; i < steps; ++i) {
    const int j = nextIndex(i);
    if (base[j] <= base[i] + 0.5f)
      continue;
    int k = i;
    float traveled = 0;
    const float target = base[j];
    while (traveled < kFlightClimbLeadYards) {
      leveled[k] = std::max(leveled[k], std::max(target, floor[k]));
      if (!loop && k == 0)
        break;
      traveled += stepYards(k, nextIndex(k));
      k = prevIndex(k);
      if (k == j)
        break;
    }
  }

  const std::vector<float> afterClimb = leveled;
  for (int i = 0; i < steps; ++i) {
    const int j = nextIndex(i);
    if (afterClimb[i] <= afterClimb[j] + 0.5f)
      continue;
    int k = j;
    float traveled = 0;
    const float high = afterClimb[i];
    while (traveled < kFlightDescentHoldYards) {
      leveled[k] = std::max(leveled[k], high);
      if (!loop && k == n - 1)
        break;
      traveled += stepYards(k, nextIndex(k));
      k = nextIndex(k);
      if (k == i)
        break;
    }
  }

  for (int i = 0; i < n; ++i) {
    leveled[i] = std::max(leveled[i], floor[i]);
  }
  bridgeFlightDips(raw, leveled, loop, clear);
  for (int i = 0; i < n; ++i) {
    result.profile.waypoints[i].position.z = leveled[i];
  }

  std::vector<Position> originalPts = raw;
  std::vector<Position> leveledPts = raw;
  for (int i = 0; i < n; ++i)
    leveledPts[i].z = leveled[i];

  auto &stats = result.stats;
  stats.waypoints = n;
  stats.plateaus = int(plateaus.size());
  stats.originalTravel = flightVerticalTravel(originalPts, loop);
  stats.leveledTravel = flightVerticalTravel(leveledPts, loop);
  stats.originalReversals = flightVerticalReversals(originalPts, loop);
  stats.leveledReversals = flightVerticalReversals(leveledPts, loop);
  stats.originalMinZ = stats.originalMaxZ = raw.front().z;
  stats.leveledMinZ = stats.leveledMaxZ = leveled.front();
  for (int i = 0; i < n; ++i) {
    stats.originalMinZ = std::min(stats.originalMinZ, raw[i].z);
    stats.originalMaxZ = std::max(stats.originalMaxZ, raw[i].z);
    stats.leveledMinZ = std::min(stats.leveledMinZ, leveled[i]);
    stats.leveledMaxZ = std::max(stats.leveledMaxZ, leveled[i]);
    if (i + 1 < n || loop) {
      const int j = nextIndex(i);
      if (std::abs(leveled[j] - leveled[i]) > 0.5f)
        ++stats.transitions;
    }
  }
  result.profile.message = "Leveled flying GathererProfile.";
  result.summary = flightLevelSummary(stats);
  return result;
}

using FlightBlockedFn = std::function<bool(Position, Position)>;

inline GathererProfile reshapeFlyingRoute(const GathererProfile &input,
                                          const FlightBlockedFn &blocked,
                                          float maxOffset = 18.f) {
  GathererProfile out = input;
  if (!blocked || input.waypoints.size() < 2)
    return out;
  const bool loop = !input.notLoop;
  std::vector<GathererWaypoint> shaped;
  const int n = int(input.waypoints.size());
  const int segs = loop ? n : n - 1;
  shaped.push_back(input.waypoints.front());
  for (int i = 0; i < segs; ++i) {
    const Position a = shaped.back().position;
    const Position b = input.waypoints[(i + 1) % n].position;
    if (!blocked(a, b)) {
      if (i + 1 < n)
        shaped.push_back(input.waypoints[i + 1]);
      continue;
    }
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float len = std::hypot(dx, dy);
    const float nx = len > 0.1f ? -dy / len : 0.f;
    const float ny = len > 0.1f ? dx / len : 1.f;
    bool placed = false;
    for (float offset : {6.f, -6.f, 12.f, -12.f, maxOffset, -maxOffset}) {
      Position via{(a.x + b.x) * 0.5f + nx * offset,
                   (a.y + b.y) * 0.5f + ny * offset, std::max(a.z, b.z)};
      if (!blocked(a, via) && !blocked(via, b)) {
        GathererWaypoint mid = input.waypoints[i];
        mid.position = via;
        shaped.push_back(mid);
        placed = true;
        break;
      }
    }
    if (i + 1 < n)
      shaped.push_back(input.waypoints[i + 1]);
    (void)placed;
  }
  if (!loop && shaped.back().position.x != input.waypoints.back().position.x)
    shaped.push_back(input.waypoints.back());
  out.waypoints = std::move(shaped);
  out.message = "Reshaped flying GathererProfile around canopy.";
  return out;
}
