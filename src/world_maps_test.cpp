#include "blp2.h"
#include "map_profiles.h"
#include "map_view.h"
#include "mpq_reader.h"
#include "wdbc.h"
#include "world_map_extract.h"
#include "world_map_image.h"
#include "world_maps.h"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

static void writeU32(std::vector<unsigned char> &b, uint32_t v) {
  b.push_back(v & 255);
  b.push_back((v >> 8) & 255);
  b.push_back((v >> 16) & 255);
  b.push_back((v >> 24) & 255);
}
static void writeF32(std::vector<unsigned char> &b, float v) {
  uint32_t u;
  std::memcpy(&u, &v, 4);
  writeU32(b, u);
}

static std::vector<unsigned char>
makeWorldMapAreaDbc(const std::vector<WorldMapAreaRecord> &rows) {
  std::string strings(1, '\0');
  std::vector<uint32_t> offsets;
  for (const auto &r : rows) {
    offsets.push_back(uint32_t(strings.size()));
    strings += r.areaName;
    strings.push_back('\0');
  }
  std::vector<unsigned char> out;
  out.insert(out.end(), {'W', 'D', 'B', 'C'});
  writeU32(out, uint32_t(rows.size()));
  writeU32(out, 11);
  writeU32(out, 44);
  writeU32(out, uint32_t(strings.size()));
  for (size_t i = 0; i < rows.size(); ++i) {
    const auto &r = rows[i];
    writeU32(out, uint32_t(r.id));
    writeU32(out, uint32_t(r.mapId));
    writeU32(out, uint32_t(r.areaId));
    writeU32(out, offsets[i]);
    writeF32(out, r.locLeft);
    writeF32(out, r.locRight);
    writeF32(out, r.locTop);
    writeF32(out, r.locBottom);
    writeU32(out, uint32_t(r.displayMapId));
    writeU32(out, uint32_t(r.defaultDungeonFloor));
    writeU32(out, uint32_t(r.parentWorldMapId));
  }
  out.insert(out.end(), strings.begin(), strings.end());
  return out;
}

static std::vector<unsigned char>
makeWorldMapOverlayDbc(const std::vector<WorldMapOverlayRecord> &rows) {
  std::string strings(1, '\0');
  std::vector<uint32_t> offsets;
  for (const auto &r : rows) {
    offsets.push_back(uint32_t(strings.size()));
    strings += r.textureName;
    strings.push_back('\0');
  }
  std::vector<unsigned char> out;
  out.insert(out.end(), {'W', 'D', 'B', 'C'});
  writeU32(out, uint32_t(rows.size()));
  writeU32(out, 17);
  writeU32(out, 68);
  writeU32(out, uint32_t(strings.size()));
  for (size_t i = 0; i < rows.size(); ++i) {
    const auto &r = rows[i];
    writeU32(out, uint32_t(r.id));
    writeU32(out, uint32_t(r.mapAreaId));
    for (int a = 0; a < 4; ++a)
      writeU32(out, uint32_t(r.areaId[a]));
    writeU32(out, uint32_t(r.mapPointX));
    writeU32(out, uint32_t(r.mapPointY));
    writeU32(out, offsets[i]);
    writeU32(out, uint32_t(r.textureWidth));
    writeU32(out, uint32_t(r.textureHeight));
    writeU32(out, uint32_t(r.offsetX));
    writeU32(out, uint32_t(r.offsetY));
    writeU32(out, uint32_t(r.hitRectTop));
    writeU32(out, uint32_t(r.hitRectLeft));
    writeU32(out, uint32_t(r.hitRectBottom));
    writeU32(out, uint32_t(r.hitRectRight));
  }
  out.insert(out.end(), strings.begin(), strings.end());
  return out;
}

static std::vector<unsigned char> makeBlpPalette(int w, int h, unsigned char seed,
                                                 unsigned char alpha = 200) {
  std::vector<unsigned char> blp(148 + 1024, 0);
  std::memcpy(blp.data(), "BLP2", 4);
  uint32_t type = 1, width = w, height = h;
  std::memcpy(blp.data() + 4, &type, 4);
  blp[8] = 1;
  blp[9] = 8;
  std::memcpy(blp.data() + 12, &width, 4);
  std::memcpy(blp.data() + 16, &height, 4);
  uint32_t mipOff = uint32_t(blp.size());
  uint32_t mipSize = uint32_t(w * h * 2);
  std::memcpy(blp.data() + 20, &mipOff, 4);
  std::memcpy(blp.data() + 84, &mipSize, 4);
  for (int i = 0; i < 256; ++i) {
    blp[148 + i * 4 + 0] = (unsigned char)(i);         // B
    blp[148 + i * 4 + 1] = (unsigned char)(255 - i);   // G
    blp[148 + i * 4 + 2] = seed;                       // R
    blp[148 + i * 4 + 3] = 255;
  }
  blp.resize(mipOff + mipSize);
  for (int i = 0; i < w * h; ++i)
    blp[mipOff + i] = (unsigned char)((i + seed) & 255);
  for (int i = 0; i < w * h; ++i)
    blp[mipOff + w * h + i] = alpha;
  return blp;
}

static void writeDxtColor(unsigned char *block, uint16_t c0, uint16_t c1) {
  block[0] = c0 & 255;
  block[1] = c0 >> 8;
  block[2] = c1 & 255;
  block[3] = c1 >> 8;
  std::memset(block + 4, 0, 4);
}

static std::vector<unsigned char> makeBlpDxt(int w, int h, int alphaEnc) {
  const int blockBytes = alphaEnc == 0 ? 8 : 16;
  const int blocks = ((w + 3) / 4) * ((h + 3) / 4);
  std::vector<unsigned char> blp(148, 0);
  std::memcpy(blp.data(), "BLP2", 4);
  uint32_t type = 1, width = w, height = h;
  std::memcpy(blp.data() + 4, &type, 4);
  blp[8] = 2;
  blp[9] = alphaEnc == 0 ? 0 : 8;
  blp[10] = (unsigned char)alphaEnc;
  std::memcpy(blp.data() + 12, &width, 4);
  std::memcpy(blp.data() + 16, &height, 4);
  uint32_t mipOff = 148;
  uint32_t mipSize = uint32_t(blocks * blockBytes);
  std::memcpy(blp.data() + 20, &mipOff, 4);
  std::memcpy(blp.data() + 84, &mipSize, 4);
  blp.resize(148 + mipSize);
  for (int i = 0; i < blocks; ++i) {
    unsigned char *block = blp.data() + 148 + i * blockBytes;
    if (alphaEnc == 0) {
      writeDxtColor(block, 0xF800, 0x001F); // red / blue
    } else if (alphaEnc == 1) {
      std::memset(block, 0xFF, 8);
      writeDxtColor(block + 8, 0x07E0, 0x001F); // green
    } else {
      block[0] = 255;
      block[1] = 0;
      std::memset(block + 2, 0, 6);
      writeDxtColor(block + 8, 0x001F, 0xF800); // blue
    }
  }
  return blp;
}

static void expectLandmark(const WorldMapLayer &layer, float x, float y,
                           const char *label) {
  float u = 0, v = 0;
  assert(worldToMapUv(layer, x, y, u, v));
  assert(u >= -0.02f && u <= 1.02f);
  assert(v >= -0.02f && v <= 1.02f);
  MapView view{x, y, 0, 400};
  const int width = 800, height = 600;
  int sx = 0, sy = 0;
  worldToScreen(view, {x, y, 0}, width, height, sx, sy);
  assert(std::abs(sx - width / 2) <= 1 && std::abs(sy - height / 2) <= 1);
  WorldMapScreenRect rect;
  assert(worldMapToScreenRect(view.centerX, view.centerY, view.viewSpan, layer,
                              width, height, rect));
  assert(rect.flipX);
  const float px = rect.flipX ? rect.right - u * (rect.right - rect.left)
                              : rect.left + u * (rect.right - rect.left);
  const float py = rect.top + v * (rect.bottom - rect.top);
  assert(std::abs(px - sx) < 2.0f);
  assert(std::abs(py - sy) < 2.0f);
  Position north{x + 40, y, 0};
  int nx, ny;
  worldToScreen(view, north, width, height, nx, ny);
  assert(ny < sy);
  Position west{x, y + 40, 0};
  int wx, wy;
  worldToScreen(view, west, width, height, wx, wy);
  assert(wx > sx);
  std::cout << "  landmark " << label << " uv=(" << u << "," << v << ")\n";
}

int main() {
  WorldMapAreaRecord azeroth{14, 0, 0, "Azeroth", 18171.9707031f, -22569.2109375f,
                             11176.34375f, -15973.34375f, -1, 0, 0};
  WorldMapAreaRecord kalimdor{13, 1, 0, "Kalimdor", 17066.5996094f,
                              -19733.2109375f, 12799.9003906f, -11733.2998047f,
                              -1, 0, 0};
  WorldMapAreaRecord outland{466, 530, 0, "Expansion01", 12996.0390625f,
                             -4468.0390625f, 5821.359375f, -5821.359375f, -1, 0,
                             0};
  WorldMapAreaRecord northrend{485, 571, 0, "Northrend", 9217.15234375f,
                               -8534.24609375f, 10593.375f, -1240.89001465f, -1,
                               0, 0};
  WorldMapAreaRecord redridge{36, 0, 44, "Redridge", -1570.83325195f,
                              -3741.66650391f, -8575.0f, -10022.9160156f, -1, 0,
                              0};
  WorldMapAreaRecord hillsbrad{24, 0, 267, "Hilsbrad", 1066.66662598f,
                               -2133.33325195f, 400.0f, -1733.33325195f, -1, 0,
                               0};
  auto dbc = makeWorldMapAreaDbc(
      {azeroth, kalimdor, outland, northrend, redridge, hillsbrad});
  std::vector<WorldMapAreaRecord> parsed;
  std::string error;
  assert(parseWorldMapAreaDbc(dbc.data(), dbc.size(), parsed, error));
  assert(parsed.size() == 6);
  assert(parsed[0].areaName == "Azeroth" && parsed[0].mapId == 0);
  assert(std::abs(parsed[0].locLeft - 18171.9707031f) < 0.01f);
  assert(parsed[4].areaName == "Redridge" && parsed[4].areaId == 44);
  assert(shouldExtractWorldMap(parsed[0]));
  assert(shouldExtractWorldMap(parsed[5]));

  WorldMapLayer ek{0, 0, -1, "Eastern Kingdoms", "map0_Azeroth.png",
                   azeroth.locLeft, azeroth.locRight, azeroth.locTop,
                   azeroth.locBottom};
  WorldMapLayer kal{1, 0, -1, "Kalimdor", "map1_Kalimdor.png", kalimdor.locLeft,
                    kalimdor.locRight, kalimdor.locTop, kalimdor.locBottom};
  WorldMapLayer ol{530, 0, -1, "Outland", "map530_Expansion01.png",
                   outland.locLeft, outland.locRight, outland.locTop,
                   outland.locBottom};
  WorldMapLayer nr{571, 0, -1, "Northrend", "map571_Northrend.png",
                   northrend.locLeft, northrend.locRight, northrend.locTop,
                   northrend.locBottom};
  WorldMapLayer rr{0, 44, -1, "Redridge Mountains", "map0_Redridge.png",
                   redridge.locLeft, redridge.locRight, redridge.locTop,
                   redridge.locBottom};
  WorldMapLayer hb{0, 267, -1, "Hillsbrad Foothills", "map0_Hilsbrad.png",
                   hillsbrad.locLeft, hillsbrad.locRight, hillsbrad.locTop,
                   hillsbrad.locBottom};

  expectLandmark(ek, -8913.23f, 554.63f, "Stormwind");
  expectLandmark(rr, -9277.86f, -2285.33f, "Lakeshire Redridge");
  expectLandmark(ek, -3239.78f, -2461.01f, "Three Corners");
  expectLandmark(hb, -28.15f, -899.24f, "Tarren Mill Hillsbrad");
  expectLandmark(kal, 1502.71f, -4415.42f, "Orgrimmar");
  expectLandmark(ol, -1722.58f, 5382.70f, "Shattrath");
  expectLandmark(nr, 5804.15f, 624.77f, "Dalaran");

  auto palette = makeBlpPalette(256, 256, 40);
  BlpImage decoded;
  assert(decodeBlp2(palette.data(), palette.size(), decoded, error));
  assert(decoded.width == 256 && decoded.rgba[3] == 200);
  for (int enc : {0, 1, 7}) {
    auto dxt = makeBlpDxt(256, 256, enc);
    assert(decodeBlp2(dxt.data(), dxt.size(), decoded, error));
    assert(decoded.width == 256 && decoded.height == 256);
    if (enc == 0)
      assert(decoded.rgba[0] > 200 && decoded.rgba[2] < 40);
    if (enc == 1)
      assert(decoded.rgba[1] > 200);
    if (enc == 7)
      assert(decoded.rgba[2] > 200 && decoded.rgba[3] == 255);
  }
  BlpImage tiles[12];
  for (int i = 0; i < 12; ++i) {
    auto tile = makeBlpPalette(256, 256, (unsigned char)(10 * i));
    assert(decodeBlp2(tile.data(), tile.size(), tiles[i], error));
  }
  BlpImage stitched;
  assert(stitchWorldMapTiles(tiles, stitched, error));
  assert(stitched.width == 1002 && stitched.height == 668);

  auto root = fs::temp_directory_path() / "icc-worldmaps-test";
  fs::remove_all(root);
  WorldMapCatalog missing;
  assert(!loadWorldMapCatalog(root, missing));
  assert(!missing.loaded);
  assert(missing.status.find("ExtractWowMaps") != std::string::npos);

  auto mapsDir = root / "data" / "worldmaps";
  fs::create_directories(mapsDir);
  std::vector<WorldMapLayer> layers{ek, kal, ol, nr, rr, hb};
  assert(writeWorldMapsJson(mapsDir / "worldmaps.json", layers, error));
  assert(writeWorldMapPng(mapsDir / "map0_Azeroth.png", stitched, error));
  WorldMapCatalog catalog;
  assert(loadWorldMapCatalog(root, catalog));
  assert(catalog.loaded && catalog.layers.size() == 6);
  assert(findContinentLayer(catalog, 0));
  assert(findContinentLayer(catalog, 571)->name == "Northrend");
  auto zones = zonesForViewport(catalog, 0, -9500, -9000, -2500, -2000, -9277,
                                -2285, 800, WorldMapMode::Auto);
  assert(!zones.empty());
  bool sawRedridge = false;
  for (auto *z : zones)
    sawRedridge |= z->areaId == 44;
  assert(sawRedridge);
  auto none = zonesForViewport(catalog, 0, -9500, -9000, -2500, -2000, -9277,
                               -2285, 800, WorldMapMode::ContinentOnly);
  assert(none.empty());
  BlpImage loadedPng;
  assert(loadWorldMapImage(mapsDir / "map0_Azeroth.png", loadedPng, error));
  assert(loadedPng.width == 1002 && loadedPng.height == 668);

  auto mpqPath = root / "tiny.mpq";
  std::vector<unsigned char> payload{'W', 'D', 'B', 'C', 1, 2, 3, 4};
  assert(writeSyntheticMpq(mpqPath, "DBFilesClient\\WorldMapArea.dbc", payload,
                           error));
  MpqArchive archive;
  assert(archive.open(mpqPath, error));
  std::vector<unsigned char> roundtrip;
  assert(archive.readFile("DBFilesClient\\WorldMapArea.dbc", roundtrip, error));
  assert(roundtrip == payload);

  WorldMapOverlayRecord goldshire;
  goldshire.id = 12;
  goldshire.mapAreaId = 30;
  goldshire.areaId[0] = 87;
  goldshire.textureName = "Goldshire";
  goldshire.textureWidth = 300;
  goldshire.textureHeight = 200;
  goldshire.offsetX = 40;
  goldshire.offsetY = 50;
  goldshire.hitRectTop = 50;
  goldshire.hitRectLeft = 40;
  goldshire.hitRectBottom = 250;
  goldshire.hitRectRight = 340;
  auto overlayDbc = makeWorldMapOverlayDbc({goldshire});
  std::vector<WorldMapOverlayRecord> parsedOverlays;
  assert(parseWorldMapOverlayDbc(overlayDbc.data(), overlayDbc.size(),
                                 parsedOverlays, error));
  assert(parsedOverlays.size() == 1);
  assert(parsedOverlays[0].mapAreaId == 30);
  assert(parsedOverlays[0].textureName == "Goldshire");
  assert(parsedOverlays[0].textureWidth == 300);
  assert(parsedOverlays[0].textureHeight == 200);
  assert(parsedOverlays[0].offsetX == 40 && parsedOverlays[0].offsetY == 50);
  assert(worldMapOverlayTilesWide(300) == 2);
  assert(worldMapOverlayTilesTall(200) == 1);
  assert(worldMapOverlayTilePixels(300, 0, 2) == 256);
  assert(worldMapOverlayTilePixels(300, 1, 2) == 44);

  BlpImage overlayBase = stitched;
  BlpImage overlayTile;
  auto overlayBlp = makeBlpPalette(256, 256, 90, 255);
  assert(decodeBlp2(overlayBlp.data(), overlayBlp.size(), overlayTile, error));
  compositeWorldMapTile(overlayBase, overlayTile, 40, 50, 256, 200);
  const size_t painted = (size_t(50) * overlayBase.width + 40) * 4;
  const size_t untouched = (size_t(10) * overlayBase.width + 10) * 4;
  assert(overlayBase.rgba[painted] != stitched.rgba[painted] ||
         overlayBase.rgba[painted + 1] != stitched.rgba[painted + 1]);
  assert(overlayBase.rgba[untouched] == stitched.rgba[untouched]);
  BlpImage faded;
  auto fadedBlp = makeBlpPalette(8, 8, 10, 0);
  assert(decodeBlp2(fadedBlp.data(), fadedBlp.size(), faded, error));
  BlpImage keep = stitched;
  compositeWorldMapTile(keep, faded, 10, 10, 8, 8);
  assert(keep.rgba[untouched] == stitched.rgba[untouched]);

  WorldMapAreaRecord elwynn{30, 0, 12, "Elwynn", -7939.5830078125f,
                            -10297.916015625f, 1535.41662597656f,
                            -640.0f, -1, 0, 0};
  auto areaDbc = makeWorldMapAreaDbc({elwynn});
  std::vector<std::pair<std::string, std::vector<unsigned char>>> files;
  files.push_back({"DBFilesClient\\WorldMapArea.dbc", areaDbc});
  files.push_back({"DBFilesClient\\WorldMapOverlay.dbc", overlayDbc});
  for (int i = 0; i < 12; ++i) {
    std::string name = "Interface\\WorldMap\\Elwynn\\Elwynn" +
                       std::to_string(i + 1) + ".blp";
    files.push_back({name, makeBlpPalette(256, 256, 20, 255)});
  }
  files.push_back({"Interface\\WorldMap\\Elwynn\\Goldshire1.blp",
                   makeBlpPalette(256, 256, 180, 255)});
  files.push_back({"Interface\\WorldMap\\Elwynn\\Goldshire2.blp",
                   makeBlpPalette(64, 256, 180, 255)});
  auto extractRoot = root / "extract";
  auto extractMpq = extractRoot / "Data" / "patch.mpq";
  assert(writeSyntheticMpqFiles(extractMpq, files, error));
  auto extractOut = extractRoot / "worldmaps";
  int extracted = 0;
  assert(extractWowWorldMaps(extractRoot, extractOut, error, &extracted));
  assert(extracted == 1);
  BlpImage extractedMap;
  assert(loadWorldMapImage(extractOut / "map0_Elwynn.png", extractedMap, error));
  assert(extractedMap.width == 1002 && extractedMap.height == 668);
  BlpImage baseOnly;
  BlpImage baseTiles[12];
  for (int i = 0; i < 12; ++i) {
    auto tile = makeBlpPalette(256, 256, 20, 255);
    assert(decodeBlp2(tile.data(), tile.size(), baseTiles[i], error));
  }
  assert(stitchWorldMapTiles(baseTiles, baseOnly, error));
  const size_t overlayPx = (size_t(50) * 1002 + 40) * 4;
  const size_t lastColPx = (size_t(50) * 1002 + 40 + 256) * 4;
  const size_t beyondPx = (size_t(50) * 1002 + 40 + 300) * 4;
  const size_t basePx = (size_t(8) * 1002 + 8) * 4;
  assert(extractedMap.rgba[overlayPx] != baseOnly.rgba[overlayPx] ||
         extractedMap.rgba[overlayPx + 1] != baseOnly.rgba[overlayPx + 1]);
  assert(extractedMap.rgba[lastColPx] != baseOnly.rgba[lastColPx] ||
         extractedMap.rgba[lastColPx + 1] != baseOnly.rgba[lastColPx + 1]);
  assert(extractedMap.rgba[beyondPx] == baseOnly.rgba[beyondPx] &&
         extractedMap.rgba[beyondPx + 1] == baseOnly.rgba[beyondPx + 1]);
  assert(extractedMap.rgba[basePx] == baseOnly.rgba[basePx]);

  fs::remove_all(root);
  std::cout << "PASS: WorldMapArea WDBC, WorldMapOverlay 12340 layout, overlay "
               "composite, UV/screen landmarks, BLP2 stitch, worldmaps.json "
               "fallback, synthetic MPQ\n";
}
