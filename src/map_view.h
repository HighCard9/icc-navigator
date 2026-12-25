#pragma once
#include "navigation.h"
#include <algorithm>
#include <cmath>

// Top-down canvas: north (world +X) up, west (world +Y) left, east (-Y) right.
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
  sx = int(std::lround(width / 2.0 - (p.y - view.centerY) * pixels));
  sy = int(std::lround(height / 2.0 - (p.x - view.centerX) * pixels));
}

inline Position screenToWorld(const MapView &view, int sx, int sy, int width,
                              int height) {
  const double pixels = mapPixelsPerYard(width, height, view.viewSpan);
  if (pixels <= 0)
    return {view.centerX, view.centerY, view.floorZ};
  return {float(view.centerX - (sy - height / 2.0) / pixels),
          float(view.centerY - (sx - width / 2.0) / pixels), view.floorZ};
}

inline void panMapView(MapView &view, int dx, int dy, int width, int height) {
  const double pixels = mapPixelsPerYard(width, height, view.viewSpan);
  if (pixels <= 0)
    return;
  view.centerX += float(dy / pixels);
  view.centerY += float(dx / pixels);
}

// WoW yaw 0 faces north (+X, screen up); yaw +pi/2 faces west (+Y, screen left).
inline void facingToScreenDir(float yaw, double &dx, double &dy) {
  dx = -std::sin(double(yaw));
  dy = -std::cos(double(yaw));
}
