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
#include "flight_level.h"
#include "terrain.h"
#include "world.h"
#include <cstdlib>
#include <iostream>

int main(int argc, char **argv) {
  if (argc < 3) {
    std::cerr << "Usage: level_flying_route <input.xml> <output.xml> "
                 "[maps_dir] [map_id]\n";
    return 1;
  }
  auto profile = loadGathererProfileFile(argv[1]);
  if (!profile.valid || !profile.flying) {
    std::cerr << profile.message << "\n";
    return 1;
  }
  spatial::Terrain terrain;
  spatial::World world;
  FlightFloorFn floor;
  if (argc >= 5) {
    const int mapId = std::atoi(argv[4]);
    terrain.configure(argv[3], mapId);
    world.bind(&terrain, nullptr);
    if (terrain.enabled()) {
      floor = [&](Position point) {
        world.ensure(point, 1500);
        const float cruise = world.cruiseAltitude(point.x, point.y, point.z);
        return cruise > -1e8f ? cruise : point.z;
      };
    }
  }
  auto leveled = levelFlyingRoute(profile, floor);
  if (floor) {
    auto blocked = [&](Position a, Position b) {
      return !world.cruiseSegmentClear(a, b);
    };
    leveled.profile = reshapeFlyingRoute(leveled.profile, blocked);
    leveled = levelFlyingRoute(leveled.profile, floor);
  }
  if (!saveGathererProfileFile(argv[2], leveled.profile)) {
    std::cerr << "Could not write " << argv[2] << "\n";
    return 1;
  }
  std::cout << leveled.summary << "\n";
  return 0;
}
