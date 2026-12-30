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
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

enum class GathererWaypointType { None, Flying, CanFlyTo };

inline GathererWaypointType parseGathererWaypointType(const std::string &raw) {
  std::string t;
  t.reserve(raw.size());
  for (unsigned char c : raw)
    t.push_back(char(std::tolower(c)));
  if (t == "flying")
    return GathererWaypointType::Flying;
  if (t == "canflyto")
    return GathererWaypointType::CanFlyTo;
  return GathererWaypointType::None;
}

inline const char *gathererWaypointTypeName(GathererWaypointType type) {
  switch (type) {
  case GathererWaypointType::Flying:
    return "Flying";
  case GathererWaypointType::CanFlyTo:
    return "CanFlyTo";
  default:
    return "None";
  }
}

struct GathererWaypoint {
  Position position{};
  GathererWaypointType type = GathererWaypointType::None;
};

struct GathererProfile {
  bool valid = false;
  bool flying = false;
  bool notLoop = false;
  int mapId = 571;
  std::vector<GathererWaypoint> waypoints;
  std::string message;
};

inline std::string gathererXmlAttr(const std::string &tag, const char *name) {
  const std::string key = std::string(name) + "=";
  auto pos = tag.find(key);
  if (pos == std::string::npos)
    return {};
  pos += key.size();
  if (pos >= tag.size())
    return {};
  const char quote = tag[pos];
  if (quote != '"' && quote != '\'')
    return {};
  const auto end = tag.find(quote, pos + 1);
  if (end == std::string::npos)
    return {};
  return tag.substr(pos + 1, end - pos - 1);
}

inline bool parseGathererFloat(const std::string &text, float &out) {
  if (text.empty())
    return false;
  try {
    size_t idx = 0;
    out = std::stof(text, &idx);
    return idx > 0 && std::isfinite(out);
  } catch (...) {
    return false;
  }
}

inline bool looksLikeGathererProfile(const std::string &text) {
  return text.find("<GathererProfile") != std::string::npos ||
         text.find("<Vectors3") != std::string::npos;
}

inline GathererProfile parseGathererProfileXml(const std::string &text) {
  GathererProfile profile;
  if (!looksLikeGathererProfile(text)) {
    profile.message = "File is not a GathererProfile XML route.";
    return profile;
  }
  size_t cursor = 0;
  while (cursor < text.size()) {
    const auto start = text.find("<Vector3", cursor);
    if (start == std::string::npos)
      break;
    const auto end = text.find('>', start);
    if (end == std::string::npos)
      break;
    const std::string tag = text.substr(start, end - start + 1);
    cursor = end + 1;
    float x = 0, y = 0, z = 0;
    if (!parseGathererFloat(gathererXmlAttr(tag, "X"), x) ||
        !parseGathererFloat(gathererXmlAttr(tag, "Y"), y) ||
        !parseGathererFloat(gathererXmlAttr(tag, "Z"), z))
      continue;
    if (std::abs(x) > 50000.f || std::abs(y) > 50000.f || std::abs(z) > 50000.f)
      continue;
    GathererWaypoint wp;
    wp.position = {x, y, z};
    wp.type = parseGathererWaypointType(gathererXmlAttr(tag, "Type"));
    if (wp.type == GathererWaypointType::Flying ||
        wp.type == GathererWaypointType::CanFlyTo)
      profile.flying = true;
    profile.waypoints.push_back(wp);
  }
  const auto notLoopAt = text.find("<NotLoop>");
  if (notLoopAt != std::string::npos) {
    const auto valueAt = notLoopAt + 9;
    const auto close = text.find("</NotLoop>", valueAt);
    std::string value =
        close == std::string::npos ? text.substr(valueAt)
                                   : text.substr(valueAt, close - valueAt);
    for (char &c : value)
      c = char(std::tolower(static_cast<unsigned char>(c)));
    profile.notLoop = value.find("true") != std::string::npos || value.find('1') != std::string::npos;
  }
  if (profile.waypoints.size() < 2) {
    profile.message = "GathererProfile has fewer than two usable waypoints.";
    return profile;
  }
  profile.valid = true;
  profile.message = profile.flying ? "Flying GathererProfile loaded."
                                   : "Ground GathererProfile loaded.";
  return profile;
}

inline GathererProfile loadGathererProfileFile(const std::string &path) {
  std::ifstream in(path);
  GathererProfile profile;
  if (!in) {
    profile.message = "Could not open the GathererProfile file.";
    return profile;
  }
  std::ostringstream buf;
  buf << in.rdbuf();
  return parseGathererProfileXml(buf.str());
}

inline bool applyGathererProfile(const GathererProfile &profile, PatrolLoop &loop) {
  if (!profile.valid)
    return false;
  std::vector<Position> points;
  points.reserve(profile.waypoints.size());
  for (const auto &wp : profile.waypoints)
    points.push_back(wp.position);
  loop.setLooping(!profile.notLoop);
  loop.setPoints(std::move(points));
  return loop.closed();
}

inline bool loadPatrolOrGathererProfile(const std::string &path, int &mapId,
                                        PatrolLoop &loop, bool &flying) {
  flying = false;
  std::ifstream in(path);
  if (!in)
    return false;
  std::ostringstream buf;
  buf << in.rdbuf();
  const std::string text = buf.str();
  if (looksLikeGathererProfile(text)) {
    auto profile = parseGathererProfileXml(text);
    if (!applyGathererProfile(profile, loop))
      return false;
    flying = profile.flying;
    mapId = profile.mapId;
    return true;
  }
  loop.setLooping(true);
  return loadPatrolLoop(path, mapId, loop);
}
