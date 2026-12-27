#pragma once

// Subdivide a controller correction without accumulating rounding error.
// Finish the original displacement before acknowledging another packet.
struct CameraSteps {
  int x = 0, y = 0, left = 0;
  void start(int dx, int dy) {
    x = dx;
    y = dy;
    left = dx || dy ? 3 : 0;
  }
  bool next(int &dx, int &dy) {
    if (!left)
      return false;
    auto part = [this](int n) {
      return (n + (n < 0 ? -left / 2 : left / 2)) / left;
    };
    dx = part(x);
    dy = part(y);
    x -= dx;
    y -= dy;
    if (!x && !y)
      left = 0;
    else
      --left;
    return dx || dy;
  }
};
