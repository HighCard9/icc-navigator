#include "world_map_extract.h"
#include <fstream>
#include <iomanip>
#include <sstream>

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
bool extractOneMap(MpqChain &chain, const WorldMapAreaRecord &record,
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
  std::filesystem::create_directories(outputDir);
  std::vector<WorldMapLayer> layers;
  int extracted = 0, skipped = 0;
  for (const auto &record : records) {
    if (!shouldExtractWorldMap(record))
      continue;
    WorldMapLayer layer;
    std::string local;
    if (!extractOneMap(chain, record, outputDir, layer, local)) {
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
