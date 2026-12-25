#pragma once
#include "navigation.h"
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
