#!/usr/bin/env bash
# SPDX-License-Identifier: CPAL-1.0
# The contents of this file are subject to the Common Public Attribution License Version 1.0
# (the "License"); you may not use this file except in compliance with the License. You may
# obtain a copy of the License at https://github.com/HighCard9/icc-navigator/blob/main/LICENSE.
# The License is based on the Mozilla Public License Version 1.1 but Sections 14 and 15 have
# been added to cover use of software over a computer network and provide for limited
# attribution for the Original Developer. In addition, Exhibit A has been modified to be
# consistent with Exhibit B.
# Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF
# ANY KIND, either express or implied. See the License for the specific language governing
# rights and limitations under the License.
# The Original Code is ICC Navigator and RouteForge, including their original build scripts and
# tests.
# The Initial Developer and Original Developer is HighCard9.
# All portions written by HighCard9 are Copyright (c) 2026 HighCard9. All Rights Reserved.
set -eu
cd "$(dirname "$0")"
mkdir -p .checks
g++ -std=c++17 -O2 -I vendor/Detour/Include src/map_profiles_test.cpp -o .checks/map_profiles_test
.checks/map_profiles_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/map_view_test.cpp -o .checks/map_view_test
.checks/map_view_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/outdoor_nav_test.cpp vendor/Detour/Source/*.cpp -o .checks/outdoor_nav_test
.checks/outdoor_nav_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/nav_test.cpp vendor/Detour/Source/*.cpp -o .checks/nav_test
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
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/movement_test.cpp vendor/Detour/Source/*.cpp -o .checks/movement_test
.checks/movement_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/background_input_test.cpp -o .checks/background_input_test
.checks/background_input_test
g++ -std=c++17 -O2 src/bridge_safety_test.cpp -o .checks/bridge_safety_test
.checks/bridge_safety_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/clearance_test.cpp vendor/Detour/Source/*.cpp -o .checks/clearance_test
.checks/clearance_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/marrowgar_test.cpp vendor/Detour/Source/*.cpp -o .checks/marrowgar_test
if [ -f data/mmaps/631.mmap ]; then
  .checks/marrowgar_test
else
  echo "SKIP: ICC mmap is not present for Marrowgar mesh checks"
fi

g++ -std=c++17 -O2 -I vendor/Detour/Include src/camera_test.cpp -o .checks/camera_test
.checks/camera_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/gather_test.cpp -o .checks/gather_test
.checks/gather_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/outdoor_fix_test.cpp vendor/Detour/Source/*.cpp -o .checks/outdoor_fix_test
.checks/outdoor_fix_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/wasd_steering_test.cpp -o .checks/wasd_steering_test
.checks/wasd_steering_test
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/live_reroute_test.cpp vendor/Detour/Source/*.cpp -o .checks/live_reroute_test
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
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/outdoor_closed_loop_test.cpp vendor/Detour/Source/*.cpp -o .checks/outdoor_closed_loop_test
.checks/outdoor_closed_loop_test
