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
  assert(resolveMapDirectory(root, 631).empty());
  std::filesystem::remove_all(root);
  std::cout << "PASS: outdoor map profile resolution, directory preference and "
               "distance limits\n";
}
