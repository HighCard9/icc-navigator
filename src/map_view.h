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
#pragma once
#include "navigation.h"
#include <algorithm>
#include <cmath>

// Top-down canvas: north (world +X) up, west (world +Y) right.
struct MapView {
  float centerX = 0, centerY = 0, floorZ = 0;
  double viewSpan = 190;
};

inline double mapPixelsPerYard(int width, int height, double viewSpan) {
  if (width < 1 || height < 1 || viewSpan <= 0)
    return 0;
  return std::min(width, height) / viewSpan;
}

inline void worldToScreen(const MapView &view, Position p, int width, int height,
                          int &sx, int &sy) {
  const double pixels = mapPixelsPerYard(width, height, view.viewSpan);
  sx = int(std::lround(width / 2.0 + (p.y - view.centerY) * pixels));
  sy = int(std::lround(height / 2.0 - (p.x - view.centerX) * pixels));
}

inline Position screenToWorld(const MapView &view, int sx, int sy, int width,
                              int height) {
  const double pixels = mapPixelsPerYard(width, height, view.viewSpan);
  if (pixels <= 0)
    return {view.centerX, view.centerY, view.floorZ};
  return {float(view.centerX - (sy - height / 2.0) / pixels),
          float(view.centerY + (sx - width / 2.0) / pixels), view.floorZ};
}

inline void panMapView(MapView &view, int dx, int dy, int width, int height) {
  const double pixels = mapPixelsPerYard(width, height, view.viewSpan);
  if (pixels <= 0)
    return;
  view.centerY -= float(dx / pixels);
  view.centerX += float(dy / pixels);
}
