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
        << "Example: ExtractWowMaps \"D:\\Download archive\\World of Warcraft "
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
