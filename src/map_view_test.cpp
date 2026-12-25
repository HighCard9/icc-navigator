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
  assert(sx < width / 2);
  Position east{stormwind.x, stormwind.y - 40, stormwind.z};
  worldToScreen(view, east, width, height, sx, sy);
  assert(sx > width / 2);

  const double pixels = mapPixelsPerYard(width, height, view.viewSpan);
  auto clickWest = screenToWorld(view, width / 2 - int(std::lround(40 * pixels)),
                                 height / 2, width, height);
  assert(clickWest.y > stormwind.y);
  auto clickNorth = screenToWorld(view, width / 2,
                                  height / 2 - int(std::lround(40 * pixels)),
                                  width, height);
  assert(clickNorth.x > stormwind.x);

  double dx = 0, dy = 0;
  facingToScreenDir(0.f, dx, dy);
  assert(std::abs(dx) < 1e-6 && dy < -0.99);
  facingToScreenDir(float(std::acos(-1.0) / 2), dx, dy);
  assert(dx < -0.99 && std::abs(dy) < 1e-6);
  facingToScreenDir(float(-std::acos(-1.0) / 2), dx, dy);
  assert(dx > 0.99 && std::abs(dy) < 1e-6);

  Position kalimdor{9848.37f, 966.953f, 1306.38f};
  view = {kalimdor.x, kalimdor.y, kalimdor.z, 260};
  worldToScreen(view, kalimdor, width, height, sx, sy);
  back = screenToWorld(view, sx, sy, width, height);
  assert(std::hypot(back.x - kalimdor.x, back.y - kalimdor.y) < 0.05f);

  panMapView(view, 40, -20, width, height);
  assert(view.centerY > kalimdor.y);
  assert(view.centerX < kalimdor.x);
  std::cout << "PASS: outdoor map click/world coordinate round-trip and pan\n";
}
