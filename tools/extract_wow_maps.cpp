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
#include "../src/world_map_extract.h"
#include <filesystem>
#include <iostream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

static fs::path executableDir() {
#ifdef _WIN32
  wchar_t path[32768];
  DWORD n = GetModuleFileNameW(nullptr, path, 32768);
  if (n && n < 32768)
    return fs::path(path).parent_path();
#endif
  return fs::current_path();
}

int main(int argc, char **argv) {
  if (argc < 2) {
    std::cerr
        << "ExtractWowMaps - WoW 3.3.5a world/zone map extractor\n"
        << "Usage: ExtractWowMaps <WoW-Data-or-root> [output-directory]\n"
        << "Example: ExtractWowMaps \"C:\\Games\\World of Warcraft "
           "3.3.5a\\Data\"\n"
        << "Composites WorldMapOverlay.dbc explored terrain onto each map.\n"
        << "Writes PNGs and worldmaps.json to data/worldmaps beside this "
           "executable by default.\n";
    return 1;
  }
  fs::path input = argv[1];
  fs::path output = argc >= 3 ? fs::path(argv[2])
                              : executableDir() / "data" / "worldmaps";
  std::string error;
  int count = 0;
  if (!extractWowWorldMaps(input, output, error, &count)) {
    std::cerr << "Extract failed: " << error << "\n";
    return 2;
  }
  std::cout << "Extracted " << count << " maps to " << output.string() << "\n";
  return 0;
}

