#include "map_profiles.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

int main() {
  assert(supportedMapId(0) && supportedMapId(1) && supportedMapId(530) &&
         supportedMapId(571) && supportedMapId(631));
  assert(!supportedMapId(999) && !supportedMapId(33));
  assert(findMapProfile(1) && std::string(findMapProfile(1)->name) == "Kalimdor");
  assert(findMapProfile(530) &&
         std::string(findMapProfile(530)->name) == "Outland");
  assert(findMapProfile(571) &&
         std::string(findMapProfile(571)->name) == "Northrend");
  assert(mapProfileIndex(631) == 4);
  assert(outdoorMapId(0) && outdoorMapId(571) && !outdoorMapId(631));
  assert(regionalStormwindDataset(0, 30));
  assert(!regionalStormwindDataset(0, 500));
  assert(movementDistanceLimit(631, 70) == 150.f);
  assert(movementDistanceLimit(0, 30) == 150.f);
  assert(movementDistanceLimit(0, 500) == 4000.f);
  assert(movementDistanceLimit(1, 12) == 4000.f);
  assert(std::string(loadedMapName(0, 30)) == "Stormwind area");
  assert(std::string(loadedMapName(0, 500)) == "Eastern Kingdoms");

  auto root = std::filesystem::temp_directory_path() / "icc-map-profiles";
  std::filesystem::remove_all(root);
  auto stormwind = root / "data" / "mmaps";
  auto world = root / "data" / "world";
  std::filesystem::create_directories(stormwind);
  std::filesystem::create_directories(world);
  std::ofstream(stormwind / "000.mmap").put('x');
  std::ofstream(stormwind / "0004628.mmtile").put('x');
  std::ofstream(world / "000.mmap").put('x');
  std::ofstream(world / "0003030.mmtile").put('x');
  std::ofstream(world / "0003031.mmtile").put('x');
  std::ofstream(world / "001.mmap").put('x');
  std::ofstream(world / "0012020.mmtile").put('x');
  assert(resolveMapDirectory(root, 0) == world);
  assert(resolveMapDirectory(root, 1) == world);
  {
    std::ofstream tile(stormwind / "0003250.mmtile", std::ios::binary);
    uint32_t fields[3] = {0x4d4d4150, 7, 15};
    tile.write(reinterpret_cast<char *>(fields), sizeof(fields));
  }
  assert(resolveMapDirectory(root, 0) == stormwind);
  assert(fallbackMapDirectory(root, 0, stormwind) == world);
  assert(resolveMapDirectory(root, 631).empty());
  MmapNavParams a{}, b{};
  a.orig[0] = -100.f;
  a.tileWidth = a.tileHeight = 533.3333f;
  a.maxTiles = 9;
  a.maxPolys = 1 << 20;
  b = a;
  b.maxTiles = 509;
  assert(mmapNavParamsCompatible(a, b));
  b.orig[0] = -1000.f;
  assert(!mmapNavParamsCompatible(a, b));
  float bmin[3] = {a.orig[0] + 2.f * a.tileWidth + 10.f, 0.f,
                   a.orig[2] + 3.f * a.tileHeight + 10.f};
  float bmax[3] = {bmin[0] + 20.f, 10.f, bmin[2] + 20.f};
  assert(tileFitsMmapParams(2, 3, bmin, bmax, a));
  assert(!tileFitsMmapParams(8, 3, bmin, bmax, a));
  std::filesystem::remove_all(root);
  std::cout << "PASS: outdoor map profile resolution, directory preference and "
               "distance limits\n";
}
