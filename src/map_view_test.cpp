#include "map_view.h"
#include <cassert>
#include <cmath>
#include <iostream>

int main() {
  MapView view{-8833.38f, 628.628f, 94.0f, 190};
  const int width = 640, height = 480;
  Position stormwind{view.centerX, view.centerY, view.floorZ};
  int sx = 0, sy = 0;
  worldToScreen(view, stormwind, width, height, sx, sy);
  assert(std::abs(sx - width / 2) <= 1 && std::abs(sy - height / 2) <= 1);
  auto back = screenToWorld(view, sx, sy, width, height);
  assert(std::abs(back.x - stormwind.x) < 0.05f);
  assert(std::abs(back.y - stormwind.y) < 0.05f);

  Position north{stormwind.x + 40, stormwind.y, stormwind.z};
  worldToScreen(view, north, width, height, sx, sy);
  assert(sy < height / 2);
  Position west{stormwind.x, stormwind.y + 40, stormwind.z};
  worldToScreen(view, west, width, height, sx, sy);
  assert(sx > width / 2);

  Position kalimdor{9848.37f, 966.953f, 1306.38f};
  view = {kalimdor.x, kalimdor.y, kalimdor.z, 260};
  worldToScreen(view, kalimdor, width, height, sx, sy);
  back = screenToWorld(view, sx, sy, width, height);
  assert(std::hypot(back.x - kalimdor.x, back.y - kalimdor.y) < 0.05f);

  panMapView(view, 40, -20, width, height);
  assert(view.centerY < kalimdor.y);
  assert(view.centerX < kalimdor.x);
  std::cout << "PASS: outdoor map click/world coordinate round-trip and pan\n";
}
