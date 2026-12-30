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
#include "wdbc.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

struct WorldMapLayer {
  int mapId = 0;
  int areaId = 0;
  int displayMapId = -1;
  std::string name;
  std::string image;
  float locLeft = 0, locRight = 0, locTop = 0, locBottom = 0;

  bool continent() const { return areaId == 0; }
  int displayContinent() const {
    return displayMapId >= 0 ? displayMapId : mapId;
  }
  float widthYards() const { return locLeft - locRight; }
  float heightYards() const { return locTop - locBottom; }
  float areaYards() const {
    return std::abs(widthYards()) * std::abs(heightYards());
  }
  bool contains(float worldX, float worldY) const {
    const float yMin = std::min(locLeft, locRight);
    const float yMax = std::max(locLeft, locRight);
    const float xMin = std::min(locTop, locBottom);
    const float xMax = std::max(locTop, locBottom);
    return worldY >= yMin && worldY <= yMax && worldX >= xMin && worldX <= xMax;
  }
};

enum class WorldMapMode { Auto = 0, ContinentOnly = 1, Off = 2 };

struct WorldMapCatalog {
  std::filesystem::path directory;
  std::vector<WorldMapLayer> layers;
  std::string status;
  bool loaded = false;
};

// Image UV: u=0 at locLeft (west / larger Y), v=0 at locTop (north / larger X).
inline bool worldToMapUv(const WorldMapLayer &layer, float worldX, float worldY,
                         float &u, float &v) {
  const float dy = layer.locLeft - layer.locRight;
  const float dx = layer.locTop - layer.locBottom;
  if (std::abs(dy) < 1e-3f || std::abs(dx) < 1e-3f)
    return false;
  u = (layer.locLeft - worldY) / dy;
  v = (layer.locTop - worldX) / dx;
  return true;
}

inline bool mapUvToWorld(const WorldMapLayer &layer, float u, float v,
                         float &worldX, float &worldY) {
  const float dy = layer.locLeft - layer.locRight;
  const float dx = layer.locTop - layer.locBottom;
  if (std::abs(dy) < 1e-3f || std::abs(dx) < 1e-3f)
    return false;
  worldY = layer.locLeft - u * dy;
  worldX = layer.locTop - v * dx;
  return true;
}

// Destination rectangle on the outdoor canvas. The existing canvas puts west
// (+Y / locLeft) on the right, so the bitmap is mirrored horizontally.
struct WorldMapScreenRect {
  int left = 0, top = 0, right = 0, bottom = 0;
  bool flipX = true;
};

inline void worldMapCornerToScreen(float centerX, float centerY, double viewSpan,
                                   float worldX, float worldY, int width,
                                   int height, int &sx, int &sy) {
  const double pixels =
      (width < 1 || height < 1 || viewSpan <= 0)
          ? 0
          : std::min(width, height) / viewSpan;
  sx = int(std::lround(width / 2.0 + (worldY - centerY) * pixels));
  sy = int(std::lround(height / 2.0 - (worldX - centerX) * pixels));
}

inline bool worldMapToScreenRect(float centerX, float centerY, double viewSpan,
                                 const WorldMapLayer &layer, int width,
                                 int height, WorldMapScreenRect &out) {
  int x0, y0, x1, y1, x2, y2, x3, y3;
  worldMapCornerToScreen(centerX, centerY, viewSpan, layer.locTop, layer.locLeft,
                         width, height, x0, y0);
  worldMapCornerToScreen(centerX, centerY, viewSpan, layer.locTop,
                         layer.locRight, width, height, x1, y1);
  worldMapCornerToScreen(centerX, centerY, viewSpan, layer.locBottom,
                         layer.locLeft, width, height, x2, y2);
  worldMapCornerToScreen(centerX, centerY, viewSpan, layer.locBottom,
                         layer.locRight, width, height, x3, y3);
  out.left = std::min(std::min(x0, x1), std::min(x2, x3));
  out.right = std::max(std::max(x0, x1), std::max(x2, x3));
  out.top = std::min(std::min(y0, y1), std::min(y2, y3));
  out.bottom = std::max(std::max(y0, y1), std::max(y2, y3));
  out.flipX = x0 > x1; // west (image left) lands to the right of east
  return out.right > out.left && out.bottom > out.top;
}

inline const WorldMapLayer *findContinentLayer(const WorldMapCatalog &catalog,
                                               int mapId) {
  for (const auto &layer : catalog.layers)
    if (layer.continent() && layer.displayContinent() == mapId)
      return &layer;
  return nullptr;
}

inline std::vector<const WorldMapLayer *>
zonesForViewport(const WorldMapCatalog &catalog, int mapId, float minX,
                 float maxX, float minY, float maxY, float focusX, float focusY,
                 double viewSpan, WorldMapMode mode) {
  std::vector<const WorldMapLayer *> zones;
  if (mode != WorldMapMode::Auto)
    return zones;
  // Prefer the smallest zone that contains the player. Drawing every
  // overlapping zone on top of the continent made the canvas unreadable.
  const WorldMapLayer *best = nullptr;
  for (const auto &layer : catalog.layers) {
    if (layer.continent() || layer.displayContinent() != mapId)
      continue;
    if (!layer.contains(focusX, focusY))
      continue;
    if (!best || layer.areaYards() < best->areaYards())
      best = &layer;
  }
  if (best)
    zones.push_back(best);
  (void)minX;
  (void)maxX;
  (void)minY;
  (void)maxY;
  (void)viewSpan;
  return zones;
}

inline std::string readTextFile(const std::filesystem::path &path) {
  std::ifstream in(path, std::ios::binary);
  if (!in)
    return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

inline void skipWs(const std::string &s, size_t &i) {
  while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' ||
                          s[i] == '\t'))
    ++i;
}

inline bool parseJsonString(const std::string &s, size_t &i, std::string &out) {
  skipWs(s, i);
  if (i >= s.size() || s[i] != '"')
    return false;
  ++i;
  out.clear();
  while (i < s.size() && s[i] != '"') {
    if (s[i] == '\\' && i + 1 < s.size()) {
      ++i;
      out.push_back(s[i++]);
    } else {
      out.push_back(s[i++]);
    }
  }
  if (i >= s.size() || s[i] != '"')
    return false;
  ++i;
  return true;
}

inline bool parseJsonNumber(const std::string &s, size_t &i, double &out) {
  skipWs(s, i);
  size_t start = i;
  if (i < s.size() && (s[i] == '-' || s[i] == '+'))
    ++i;
  bool any = false;
  while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.' ||
                          s[i] == 'e' || s[i] == 'E' || s[i] == '+' ||
                          s[i] == '-')) {
    any = true;
    ++i;
  }
  if (!any)
    return false;
  try {
    out = std::stod(s.substr(start, i - start));
  } catch (...) {
    return false;
  }
  return true;
}

inline bool parseWorldMapObject(const std::string &s, size_t &i,
                                WorldMapLayer &layer) {
  skipWs(s, i);
  if (i >= s.size() || s[i] != '{')
    return false;
  ++i;
  bool haveMap = false, haveArea = false, haveName = false, haveImage = false;
  bool haveL = false, haveR = false, haveT = false, haveB = false;
  while (i < s.size()) {
    skipWs(s, i);
    if (i < s.size() && s[i] == '}') {
      ++i;
      return haveMap && haveArea && haveName && haveImage && haveL && haveR &&
             haveT && haveB;
    }
    std::string key;
    if (!parseJsonString(s, i, key))
      return false;
    skipWs(s, i);
    if (i >= s.size() || s[i] != ':')
      return false;
    ++i;
    skipWs(s, i);
    if (key == "name" || key == "image") {
      std::string value;
      if (!parseJsonString(s, i, value))
        return false;
      if (key == "name") {
        layer.name = value;
        haveName = true;
      } else {
        layer.image = value;
        haveImage = true;
      }
    } else {
      double value = 0;
      if (!parseJsonNumber(s, i, value))
        return false;
      if (key == "mapId") {
        layer.mapId = int(value);
        haveMap = true;
      } else if (key == "areaId") {
        layer.areaId = int(value);
        haveArea = true;
      } else if (key == "displayMapId") {
        layer.displayMapId = int(value);
      } else if (key == "locLeft") {
        layer.locLeft = float(value);
        haveL = true;
      } else if (key == "locRight") {
        layer.locRight = float(value);
        haveR = true;
      } else if (key == "locTop") {
        layer.locTop = float(value);
        haveT = true;
      } else if (key == "locBottom") {
        layer.locBottom = float(value);
        haveB = true;
      }
    }
    skipWs(s, i);
    if (i < s.size() && s[i] == ',')
      ++i;
  }
  return false;
}

inline bool parseWorldMapsJson(const std::string &text,
                               std::vector<WorldMapLayer> &layers,
                               std::string &error) {
  layers.clear();
  size_t i = 0;
  skipWs(text, i);
  if (i < text.size() && text[i] == '{') {
    auto maps = text.find("\"maps\"");
    if (maps == std::string::npos) {
      error = "worldmaps.json is missing a maps array";
      return false;
    }
    i = maps + 6;
    skipWs(text, i);
    if (i < text.size() && text[i] == ':')
      ++i;
  }
  skipWs(text, i);
  if (i >= text.size() || text[i] != '[') {
    error = "worldmaps.json maps value is not an array";
    return false;
  }
  ++i;
  while (i < text.size()) {
    skipWs(text, i);
    if (i < text.size() && text[i] == ']')
      return !layers.empty();
    WorldMapLayer layer;
    if (!parseWorldMapObject(text, i, layer)) {
      error = "worldmaps.json contains an incomplete map object";
      return false;
    }
    layers.push_back(std::move(layer));
    skipWs(text, i);
    if (i < text.size() && text[i] == ',')
      ++i;
  }
  error = "worldmaps.json array is truncated";
  return false;
}

inline std::filesystem::path
resolveWorldMapsDirectory(const std::filesystem::path &root) {
  const std::filesystem::path candidates[] = {root / "data" / "worldmaps",
                                              root / "worldmaps"};
  std::error_code ec;
  for (const auto &directory : candidates) {
    if (std::filesystem::is_regular_file(directory / "worldmaps.json", ec))
      return directory;
  }
  return {};
}

inline bool loadWorldMapCatalog(const std::filesystem::path &root,
                                WorldMapCatalog &catalog) {
  catalog = {};
  catalog.directory = resolveWorldMapsDirectory(root);
  if (catalog.directory.empty()) {
    catalog.status =
        "WoW map artwork not found. Run ExtractWowMaps.exe on your 3.3.5a "
        "Data folder, then place worldmaps.json and PNGs in data/worldmaps.";
    return false;
  }
  const std::string text = readTextFile(catalog.directory / "worldmaps.json");
  std::string error;
  if (text.empty() || !parseWorldMapsJson(text, catalog.layers, error)) {
    catalog.status = error.empty() ? "worldmaps.json could not be read" : error;
    catalog.layers.clear();
    return false;
  }
  catalog.loaded = true;
  catalog.status = "WoW world map artwork loaded from data/worldmaps.";
  return true;
}

inline std::string worldMapDisplayName(const std::string &areaName, int mapId,
                                       int areaId) {
  if (areaId == 0) {
    if (mapId == 0)
      return "Eastern Kingdoms";
    if (mapId == 1)
      return "Kalimdor";
    if (mapId == 530)
      return "Outland";
    if (mapId == 571)
      return "Northrend";
  }
  if (areaName == "Hilsbrad")
    return "Hillsbrad Foothills";
  if (areaName == "Redridge")
    return "Redridge Mountains";
  if (areaName == "Ogrimmar")
    return "Orgrimmar";
  if (areaName == "Darnassis")
    return "Darnassus";
  if (areaName == "Aszhara")
    return "Azshara";
  if (areaName == "ShattrathCity")
    return "Shattrath City";
  if (areaName == "Expansion01")
    return "Outland";
  if (areaName == "Azeroth")
    return "Eastern Kingdoms";
  if (areaName == "IcecrownGlacier")
    return "Icecrown";
  if (areaName == "CrystalsongForest")
    return "Crystalsong Forest";
  if (areaName == "Hellfire")
    return "Hellfire Peninsula";
  if (areaName == "BladesEdgeMountains")
    return "Blade's Edge Mountains";
  if (areaName == "TerokkarForest")
    return "Terokkar Forest";
  if (areaName == "ShadowmoonValley")
    return "Shadowmoon Valley";
  if (areaName == "EversongWoods")
    return "Eversong Woods";
  if (areaName == "AzuremystIsle")
    return "Azuremyst Isle";
  if (areaName == "BloodmystIsle")
    return "Bloodmyst Isle";
  if (areaName == "SilvermoonCity")
    return "Silvermoon City";
  if (areaName == "TheExodar")
    return "The Exodar";
  if (areaName == "Sunwell")
    return "Isle of Quel'Danas";
  if (areaName == "HrothgarsLanding")
    return "Hrothgar's Landing";
  if (areaName == "LakeWintergrasp")
    return "Wintergrasp";
  if (areaName == "BoreanTundra")
    return "Borean Tundra";
  if (areaName == "HowlingFjord")
    return "Howling Fjord";
  if (areaName == "GrizzlyHills")
    return "Grizzly Hills";
  if (areaName == "SholazarBasin")
    return "Sholazar Basin";
  if (areaName == "TheStormPeaks")
    return "The Storm Peaks";
  if (areaName == "ZulDrak")
    return "Zul'Drak";
  if (areaName == "Stranglethorn")
    return "Stranglethorn Vale";
  if (areaName == "Elwynn")
    return "Elwynn Forest";
  if (areaName == "Tirisfal")
    return "Tirisfal Glades";
  if (areaName == "Silverpine")
    return "Silverpine Forest";
  if (areaName == "Barrens")
    return "The Barrens";
  std::string pretty = areaName;
  for (size_t i = 1; i < pretty.size(); ++i) {
    if (pretty[i] >= 'A' && pretty[i] <= 'Z' && pretty[i - 1] >= 'a' &&
        pretty[i - 1] <= 'z') {
      pretty.insert(i, 1, ' ');
      ++i;
    }
  }
  return pretty;
}

inline bool shouldExtractWorldMap(const WorldMapAreaRecord &r) {
  if (!worldMapAreaHasBounds(r) || r.areaName.empty())
    return false;
  if (r.defaultDungeonFloor > 0)
    return false;
  return outdoorContinentId(worldMapDisplayContinent(r));
}
