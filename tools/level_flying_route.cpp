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
