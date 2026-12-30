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
