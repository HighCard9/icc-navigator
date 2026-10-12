#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
mkdir -p .checks
g++ -std=c++17 -O2 -I vendor/Detour/Include src/navigation.cpp src/nav_test.cpp vendor/Detour/Source/*.cpp -o .checks/nav_test
.checks/nav_test data/mmaps
.checks/nav_test data/mmaps 0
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
.checks/marrowgar_test

g++ -std=c++17 -O2 -I vendor/Detour/Include src/camera_test.cpp -o .checks/camera_test
.checks/camera_test
