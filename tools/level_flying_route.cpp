#include "flight_level.h"
#include <iostream>

int main(int argc, char **argv) {
  if (argc < 3) {
    std::cerr << "Usage: level_flying_route <input.xml> <output.xml>\n";
    return 1;
  }
  auto profile = loadGathererProfileFile(argv[1]);
  if (!profile.valid || !profile.flying) {
    std::cerr << profile.message << "\n";
    return 1;
  }
  auto leveled = levelFlyingRoute(profile);
  if (!saveGathererProfileFile(argv[2], leveled.profile)) {
    std::cerr << "Could not write " << argv[2] << "\n";
    return 1;
  }
  std::cout << leveled.summary << "\n";
  return 0;
}
