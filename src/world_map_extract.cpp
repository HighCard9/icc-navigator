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
#include "world_map_extract.h"
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>

bool writeWorldMapsJson(const std::filesystem::path &path,
                        const std::vector<WorldMapLayer> &layers,
                        std::string &error) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  if (!out) {
    error = "Could not write worldmaps.json";
    return false;
  }
  out << "{\n  \"maps\": [\n";
  out << std::setprecision(9);
  for (size_t i = 0; i < layers.size(); ++i) {
    const auto &m = layers[i];
    out << "    {\"mapId\": " << m.mapId << ", \"areaId\": " << m.areaId
        << ", \"displayMapId\": " << m.displayMapId << ", \"name\": \""
        << m.name << "\", \"image\": \"" << m.image
        << "\", \"locLeft\": " << m.locLeft << ", \"locRight\": " << m.locRight
        << ", \"locTop\": " << m.locTop << ", \"locBottom\": " << m.locBottom
        << "}";
    if (i + 1 < layers.size())
      out << ",";
    out << "\n";
  }
  out << "  ]\n}\n";
  return bool(out);
}

namespace {
bool compositeZoneOverlays(
    MpqChain &chain, const WorldMapAreaRecord &record,
    const std::vector<const WorldMapOverlayRecord *> &overlays, BlpImage &map) {
  for (const WorldMapOverlayRecord *overlay : overlays) {
    if (!overlay || overlay->textureName.empty() || overlay->textureWidth <= 0 ||
        overlay->textureHeight <= 0)
      continue;
    const int cols = worldMapOverlayTilesWide(overlay->textureWidth);
    const int rows = worldMapOverlayTilesTall(overlay->textureHeight);
    for (int row = 0; row < rows; ++row) {
      for (int col = 0; col < cols; ++col) {
        const int index = row * cols + col + 1;
        std::ostringstream path;
        path << "Interface\\WorldMap\\" << record.areaName << "\\"
             << overlay->textureName << index << ".blp";
        std::vector<unsigned char> bytes;
        std::string local;
        if (!chain.readFile(path.str(), bytes, local))
          continue;
        BlpImage tile;
        if (!decodeBlp2(bytes.data(), bytes.size(), tile, local))
          continue;
        const int copyW =
            worldMapOverlayTilePixels(overlay->textureWidth, col, cols);
        const int copyH =
            worldMapOverlayTilePixels(overlay->textureHeight, row, rows);
        compositeWorldMapTile(map, tile, overlay->offsetX + col * kWorldMapTile,
                              overlay->offsetY + row * kWorldMapTile, copyW,
                              copyH);
      }
    }
  }
  return true;
}

bool extractOneMap(MpqChain &chain, const WorldMapAreaRecord &record,
                   const std::vector<const WorldMapOverlayRecord *> &overlays,
                   const std::filesystem::path &outputDir, WorldMapLayer &layer,
                   std::string &error) {
  BlpImage tiles[12];
  for (int i = 0; i < 12; ++i) {
    std::ostringstream path;
    path << "Interface\\WorldMap\\" << record.areaName << "\\" << record.areaName
         << (i + 1) << ".blp";
    std::vector<unsigned char> bytes;
    std::string local;
    if (!chain.readFile(path.str(), bytes, local)) {
      error = local;
      return false;
    }
    if (!decodeBlp2(bytes.data(), bytes.size(), tiles[i], error))
      return false;
  }
  BlpImage stitched;
  if (!stitchWorldMapTiles(tiles, stitched, error))
    return false;
  compositeZoneOverlays(chain, record, overlays, stitched);
  const int continent = worldMapDisplayContinent(record);
  std::ostringstream image;
  image << "map" << continent << "_" << record.areaName << ".png";
  if (!writeWorldMapPng(outputDir / image.str(), stitched, error))
    return false;
  layer.mapId = record.mapId;
  layer.areaId = record.areaId;
  layer.displayMapId = record.displayMapId;
  layer.name = worldMapDisplayName(record.areaName, continent, record.areaId);
  layer.image = image.str();
  layer.locLeft = record.locLeft;
  layer.locRight = record.locRight;
  layer.locTop = record.locTop;
  layer.locBottom = record.locBottom;
  return true;
}
} // namespace

bool extractWowWorldMaps(const std::filesystem::path &dataDir,
                         const std::filesystem::path &outputDir,
                         std::string &error, int *extractedCount) {
  MpqChain chain;
  if (!chain.openDataDirectory(dataDir, error))
    return false;
  std::vector<unsigned char> dbc;
  if (!chain.readFile("DBFilesClient\\WorldMapArea.dbc", dbc, error))
    return false;
  std::vector<WorldMapAreaRecord> records;
  if (!parseWorldMapAreaDbc(dbc.data(), dbc.size(), records, error))
    return false;
  std::vector<unsigned char> overlayDbc;
  if (!chain.readFile("DBFilesClient\\WorldMapOverlay.dbc", overlayDbc, error))
    return false;
  std::vector<WorldMapOverlayRecord> overlays;
  if (!parseWorldMapOverlayDbc(overlayDbc.data(), overlayDbc.size(), overlays,
                               error))
    return false;
  std::unordered_map<int, std::vector<const WorldMapOverlayRecord *>> byArea;
  for (const auto &overlay : overlays)
    byArea[overlay.mapAreaId].push_back(&overlay);
  std::filesystem::create_directories(outputDir);
  std::vector<WorldMapLayer> layers;
  int extracted = 0, skipped = 0;
  for (const auto &record : records) {
    if (!shouldExtractWorldMap(record))
      continue;
    WorldMapLayer layer;
    std::string local;
    const auto found = byArea.find(record.id);
    const std::vector<const WorldMapOverlayRecord *> empty;
    const auto &zoneOverlays =
        found == byArea.end() ? empty : found->second;
    if (!extractOneMap(chain, record, zoneOverlays, outputDir, layer, local)) {
      ++skipped;
      continue;
    }
    layers.push_back(std::move(layer));
    ++extracted;
  }
  if (layers.empty()) {
    error = "No outdoor continent or zone maps could be extracted";
    return false;
  }
  if (!writeWorldMapsJson(outputDir / "worldmaps.json", layers, error))
    return false;
  if (extractedCount)
    *extractedCount = extracted;
  if (extracted == 0) {
    error = "World map tiles were missing from the MPQ chain";
    return false;
  }
  (void)skipped;
  return true;
}
