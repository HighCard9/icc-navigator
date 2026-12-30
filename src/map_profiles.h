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
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>

struct MapProfile {
  int id;
  const wchar_t *label;
  const char *name;
  Position sampleStart, sampleEnd;
};

inline constexpr MapProfile mapProfiles[] = {
    {0,
     L"Eastern Kingdoms / Stormwind (map 0)",
     "Eastern Kingdoms",
     {-8833.38f, 628.628f, 94.0066f},
     {-8850, 660, 97}},
    {1,
     L"Kalimdor (map 1)",
     "Kalimdor",
     {9848.37f, 966.953f, 1306.38f},
     {9868.0f, 980.0f, 1306.38f}},
    {530,
     L"Outland (map 530)",
     "Outland",
     {-1838.16f, 5301.79f, -12.428f},
     {-1818.0f, 5318.0f, -12.428f}},
    {571,
     L"Northrend (map 571)",
     "Northrend",
     {2213.95f, 5273.15f, 11.2565f},
     {2234.0f, 5288.0f, 11.2565f}},
    {631,
     L"Icecrown Citadel (map 631)",
     "Icecrown Citadel",
     {-350, 2211, 42},
     {-420, 2222, 42}}};

inline constexpr int mapProfileCount =
    int(sizeof(mapProfiles) / sizeof(mapProfiles[0]));

inline const MapProfile *findMapProfile(int id) {
  for (const auto &profile : mapProfiles)
    if (profile.id == id)
      return &profile;
  return nullptr;
}

inline int mapProfileIndex(int id) {
  for (int i = 0; i < mapProfileCount; ++i)
    if (mapProfiles[i].id == id)
      return i;
  return -1;
}

inline bool supportedMapId(int id) { return findMapProfile(id) != nullptr; }

inline bool outdoorMapId(int id) {
  return id == 0 || id == 1 || id == 530 || id == 571;
}

inline std::string mapFilePrefix(int mapId) {
  std::ostringstream name;
  name << std::setfill('0') << std::setw(3) << mapId;
  return name.str();
}

inline int countMapTiles(const std::filesystem::path &directory, int mapId) {
  const std::string prefix = mapFilePrefix(mapId);
  int count = 0;
  std::error_code ec;
  if (!std::filesystem::is_directory(directory, ec))
    return 0;
  for (auto it = std::filesystem::directory_iterator(directory, ec);
       !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
    auto name = it->path().filename().string();
    if (name.size() == 14 && name.rfind(prefix, 0) == 0 &&
        it->path().extension() == ".mmtile")
      ++count;
  }
  return count;
}

inline bool mapDatasetPresent(const std::filesystem::path &directory,
                              int mapId) {
  std::error_code ec;
  return std::filesystem::is_regular_file(
             directory / (mapFilePrefix(mapId) + ".mmap"), ec) &&
         countMapTiles(directory, mapId) > 0;
}

inline bool directoryHasGeneratorV15(const std::filesystem::path &directory,
                                     int mapId) {
  const std::string prefix = mapFilePrefix(mapId);
  std::error_code ec;
  if (!std::filesystem::is_directory(directory, ec))
    return false;
  for (auto it = std::filesystem::directory_iterator(directory, ec);
       !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
    auto name = it->path().filename().string();
    if (name.size() != 14 || name.rfind(prefix, 0) != 0 ||
        it->path().extension() != ".mmtile")
      continue;
    std::ifstream in(it->path(), std::ios::binary);
    uint32_t fields[3]{};
    in.read(reinterpret_cast<char *>(fields), sizeof(fields));
    if (in && fields[0] == 0x4d4d4150 && fields[2] == 15)
      return true;
  }
  return false;
}

struct MmapNavParams {
  float orig[3]{};
  float tileWidth = 0;
  float tileHeight = 0;
  int maxTiles = 0;
  int maxPolys = 0;
};

inline bool readMmapNavParams(const std::filesystem::path &directory, int mapId,
                              MmapNavParams &params) {
  std::ifstream in(directory / (mapFilePrefix(mapId) + ".mmap"),
                   std::ios::binary);
  return bool(in.read(reinterpret_cast<char *>(&params), sizeof(params))) &&
         in.gcount() == std::streamsize(sizeof(params));
}

// Origin, tile size, and max polygons must match before tiles from two
// generator runs can share one Detour mesh. maxTiles is only capacity.
inline bool mmapNavParamsCompatible(const MmapNavParams &a,
                                    const MmapNavParams &b) {
  const float eps = 0.05f;
  for (int i = 0; i < 3; ++i)
    if (std::fabs(a.orig[i] - b.orig[i]) > eps)
      return false;
  return std::fabs(a.tileWidth - b.tileWidth) <= eps &&
         std::fabs(a.tileHeight - b.tileHeight) <= eps &&
         a.maxPolys == b.maxPolys && a.maxPolys > 0;
}

inline bool tileFitsMmapParams(int tileX, int tileY, const float bmin[3],
                               const float bmax[3],
                               const MmapNavParams &params) {
  if (params.tileWidth <= 0 || params.tileHeight <= 0)
    return false;
  const float cellMinX = params.orig[0] + float(tileX) * params.tileWidth;
  const float cellMinZ = params.orig[2] + float(tileY) * params.tileHeight;
  const float cellMaxX = cellMinX + params.tileWidth;
  const float cellMaxZ = cellMinZ + params.tileHeight;
  const float pad = 1.f;
  return bmax[0] >= cellMinX - pad && bmin[0] <= cellMaxX + pad &&
         bmax[2] >= cellMinZ - pad && bmin[2] <= cellMaxZ + pad;
}

// A TrinityCore generator-v15 drop in data/mmaps wins over older tiles.
// Otherwise prefer the dataset with the most tiles.
inline std::filesystem::path
resolveMapDirectory(const std::filesystem::path &root, int mapId) {
  const std::filesystem::path candidates[] = {
      root / "data" / "world", root / "data" / "mmaps", root / "mmaps",
      root / "world"};
  for (const auto &directory : candidates) {
    if (mapDatasetPresent(directory, mapId) &&
        directoryHasGeneratorV15(directory, mapId))
      return directory;
  }
  std::filesystem::path best;
  int bestTiles = -1;
  for (const auto &directory : candidates) {
    if (!mapDatasetPresent(directory, mapId))
      continue;
    int tiles = countMapTiles(directory, mapId);
    if (tiles > bestTiles) {
      bestTiles = tiles;
      best = directory;
    }
  }
  return best;
}

// When the preferred folder is a partial v15 drop, older tiles for the same
// map can fill the gaps if both .mmap headers are compatible.
inline std::filesystem::path
fallbackMapDirectory(const std::filesystem::path &root, int mapId,
                     const std::filesystem::path &primary) {
  const std::filesystem::path candidates[] = {
      root / "data" / "world", root / "data" / "mmaps", root / "mmaps",
      root / "world"};
  std::filesystem::path best;
  int bestTiles = -1;
  for (const auto &directory : candidates) {
    if (directory == primary || !mapDatasetPresent(directory, mapId))
      continue;
    int tiles = countMapTiles(directory, mapId);
    if (tiles > bestTiles) {
      bestTiles = tiles;
      best = directory;
    }
  }
  return best;
}

inline bool regionalStormwindDataset(int mapId, int indexedTiles) {
  return mapId == 0 && indexedTiles > 0 && indexedTiles <= 40;
}

inline float movementDistanceLimit(int mapId, int indexedTiles) {
  if (mapId == 631 || regionalStormwindDataset(mapId, indexedTiles))
    return 150.f;
  return 4000.f;
}

inline const char *loadedMapName(int mapId, int indexedTiles) {
  if (regionalStormwindDataset(mapId, indexedTiles))
    return "Stormwind area";
  if (const auto *profile = findMapProfile(mapId))
    return profile->name;
  return "Unknown map";
}
