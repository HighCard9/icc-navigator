#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
mkdir -p .checks
g++ -std=c++17 -O2 -I vendor/Detour/Include src/map_profiles_test.cpp -o .checks/map_profiles_test
.checks/map_profiles_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/map_view_test.cpp -o .checks/map_view_test
.checks/map_view_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/vmap_collision.cpp src/outdoor_nav_test.cpp vendor/Detour/Source/*.cpp -o .checks/outdoor_nav_test
.checks/outdoor_nav_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/vmap_collision.cpp src/nav_test.cpp vendor/Detour/Source/*.cpp -o .checks/nav_test
if [ -f data/mmaps/631.mmap ] && [ -f data/mmaps/000.mmap ]; then
  .checks/nav_test data/mmaps
  .checks/nav_test data/mmaps 0
else
  echo "SKIP: bundled ICC/Stormwind mmaps are not present"
fi
if [ -f data/world/001.mmap ]; then
  .checks/nav_test data/world 0 || true
fi
g++ -std=c++17 -O2 -I vendor/Detour/Include src/client_state_test.cpp -o .checks/client_state_test
.checks/client_state_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/nearby_objects_test.cpp -o .checks/nearby_objects_test
.checks/nearby_objects_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/flame_trails_test.cpp -o .checks/flame_trails_test
.checks/flame_trails_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/vmap_collision.cpp src/movement_test.cpp vendor/Detour/Source/*.cpp -o .checks/movement_test
.checks/movement_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/background_input_test.cpp -o .checks/background_input_test
.checks/background_input_test
g++ -std=c++17 -O2 src/bridge_safety_test.cpp -o .checks/bridge_safety_test
.checks/bridge_safety_test
g++ -std=c++17 -O2 src/harvest_bridge_test.cpp -o .checks/harvest_bridge_test
.checks/harvest_bridge_test
g++ -std=c++17 -O2 -I src src/recover_bridge_test.cpp -o .checks/recover_bridge_test
.checks/recover_bridge_test
g++ -std=c++17 -O2 -I src -I vendor/Detour/Include tests/recovery_water.cpp -o .checks/recovery_water
.checks/recovery_water
g++ -std=c++17 -O2 src/path_route_test.cpp -o .checks/path_route_test
.checks/path_route_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/vmap_collision.cpp src/clearance_test.cpp vendor/Detour/Source/*.cpp -o .checks/clearance_test
.checks/clearance_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/vmap_collision.cpp src/marrowgar_test.cpp vendor/Detour/Source/*.cpp -o .checks/marrowgar_test
if [ -f data/mmaps/631.mmap ]; then
  .checks/marrowgar_test
else
  echo "SKIP: ICC mmap is not present for Marrowgar mesh checks"
fi

g++ -std=c++17 -O2 -I vendor/Detour/Include src/camera_test.cpp -o .checks/camera_test
.checks/camera_test
g++ -std=c++17 -O2 -I src -I vendor/Detour/Include tests/world_to_screen_test.cpp -o .checks/world_to_screen_test
.checks/world_to_screen_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/gather_test.cpp -o .checks/gather_test
.checks/gather_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/gatherer_profile_test.cpp -o .checks/gatherer_profile_test
.checks/gatherer_profile_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/flight_level_test.cpp -o .checks/flight_level_test
.checks/flight_level_test
g++ -std=c++17 -O2 -pthread -I src -I vendor/Detour/Include tools/level_flying_route.cpp src/vmap_collision.cpp -o .checks/level_flying_route
.checks/level_flying_route data/routes/sholazar_flying.xml .checks/sholazar_leveled.xml
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/vmap_collision.cpp src/outdoor_fix_test.cpp vendor/Detour/Source/*.cpp -o .checks/outdoor_fix_test
.checks/outdoor_fix_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/wasd_steering_test.cpp -o .checks/wasd_steering_test
.checks/wasd_steering_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/vmap_collision.cpp src/live_reroute_test.cpp vendor/Detour/Source/*.cpp -o .checks/live_reroute_test
.checks/live_reroute_test
MAP_CFLAGS="-std=c++17 -O2 -I vendor/Detour/Include -I vendor/miniz -I vendor/bzip2 -I vendor/blast -DMINIZ_NO_ARCHIVE_APIS -DMINIZ_NO_STDIO -DMINIZ_NO_TIME"
MAP_CFILES="vendor/miniz/miniz.c vendor/miniz/miniz_tinfl.c vendor/miniz/miniz_tdef.c vendor/blast/blast.c vendor/bzip2/bzlib.c vendor/bzip2/compress.c vendor/bzip2/decompress.c vendor/bzip2/blocksort.c vendor/bzip2/huffman.c vendor/bzip2/crctable.c vendor/bzip2/randtable.c"
gcc -O2 -I vendor/miniz -I vendor/bzip2 -I vendor/blast -DMINIZ_NO_ARCHIVE_APIS -DMINIZ_NO_STDIO -DMINIZ_NO_TIME -c $MAP_CFILES
mv miniz.o miniz_tinfl.o miniz_tdef.o blast.o bzlib.o compress.o decompress.o blocksort.o huffman.o crctable.o randtable.o .checks/
g++ $MAP_CFLAGS src/world_maps_test.cpp src/world_map_image.cpp src/world_map_extract.cpp src/mpq_reader.cpp \
  .checks/miniz.o .checks/miniz_tinfl.o .checks/miniz_tdef.o .checks/blast.o .checks/bzlib.o \
  .checks/compress.o .checks/decompress.o .checks/blocksort.o .checks/huffman.o .checks/crctable.o .checks/randtable.o -o .checks/world_maps_test
.checks/world_maps_test
g++ $MAP_CFLAGS tools/extract_wow_maps.cpp src/world_map_image.cpp src/world_map_extract.cpp src/mpq_reader.cpp \
  .checks/miniz.o .checks/miniz_tinfl.o .checks/miniz_tdef.o .checks/blast.o .checks/bzlib.o \
  .checks/compress.o .checks/decompress.o .checks/blocksort.o .checks/huffman.o .checks/crctable.o .checks/randtable.o -o .checks/extract_wow_maps
.checks/extract_wow_maps >/dev/null || test $? -eq 1
g++ -std=c++17 -O2 -I vendor/Detour/Include src/outdoor_recovery_test.cpp -o .checks/outdoor_recovery_test
.checks/outdoor_recovery_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/vmap_collision.cpp src/outdoor_closed_loop_test.cpp vendor/Detour/Source/*.cpp -o .checks/outdoor_closed_loop_test
.checks/outdoor_closed_loop_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/vmap_collision.cpp src/gather_loop_nav_test.cpp vendor/Detour/Source/*.cpp -o .checks/gather_loop_nav_test
.checks/gather_loop_nav_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/vmap_collision.cpp src/vmap_obstacle_test.cpp vendor/Detour/Source/*.cpp -o .checks/vmap_obstacle_test
.checks/vmap_obstacle_test
g++ -std=c++17 -O2 -pthread -I src -I vendor/Detour/Include src/navigation.cpp src/vmap_collision.cpp src/flight_vmap_test.cpp vendor/Detour/Source/*.cpp -o .checks/flight_vmap_test
.checks/flight_vmap_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/vmap_collision.cpp src/mob_avoid_test.cpp vendor/Detour/Source/*.cpp -o .checks/mob_avoid_test
.checks/mob_avoid_test
g++ -std=c++17 -O2 -pthread -I src src/terrain_test.cpp -o .checks/terrain_test
.checks/terrain_test
g++ -std=c++17 -O2 -I src -I vendor/Detour/Include src/corridor_test.cpp -o .checks/corridor_test
.checks/corridor_test
g++ -std=c++17 -O2 -pthread -I src -I vendor/Detour/Include src/vmap_collision.cpp src/world_test.cpp -o .checks/world_test
.checks/world_test
g++ -std=c++17 -O2 -pthread -I src -I vendor/Detour/Include src/vmap_collision.cpp src/flight_spatial_test.cpp -o .checks/flight_spatial_test
.checks/flight_spatial_test
g++ -std=c++17 -O2 -pthread -I src -I vendor/Detour/Include src/navigation.cpp src/vmap_collision.cpp src/flight_planner_test.cpp vendor/Detour/Source/*.cpp -o .checks/flight_planner_test
.checks/flight_planner_test
g++ -std=c++17 -O2 -I src src/ui_layout_test.cpp -o .checks/ui_layout_test
.checks/ui_layout_test
