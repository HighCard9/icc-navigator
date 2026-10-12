#pragma once
#include "navigation.h"
#include <cmath>
#include <cstdint>
#include <functional>

// 12340 CTM data offsets relative to the stock image base (0x400000).
// These are data fields only. No code patch, hook, DLL or function invocation.
namespace Ctm {
constexpr uint32_t distanceOffset = 0x8a11e4, actionOffset = 0x8a11f4,
                   guidOffset = 0x8a11f8, positionOffset = 0x8a1264;
constexpr uint32_t stopAction = 3, moveAction = 4;
using Write = std::function<bool(uint32_t, const void *, size_t)>;
inline bool finite(Position p) {
  return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
         std::abs(p.x) < 50000 && std::abs(p.y) < 50000 &&
         std::abs(p.z) < 50000;
}
inline bool stop(const Write &write, uint32_t base) {
  return write(base + actionOffset, &stopAction, sizeof(stopAction));
}
inline bool move(const Write &write, uint32_t base, Position p) {
  if (!finite(p) || base > UINT32_MAX - positionOffset - sizeof(Position))
    return false;
  float distance = 0.2f;
  uint64_t guid = 0;
  // Stop before changing fields; commit MOVE only after every field succeeded.
  if (!stop(write, base))
    return false;
  if (!write(base + positionOffset, &p, sizeof(p)) ||
      !write(base + distanceOffset, &distance, sizeof(distance)) ||
      !write(base + guidOffset, &guid, sizeof(guid)) ||
      !write(base + actionOffset, &moveAction, sizeof(moveAction))) {
    stop(write, base);
    return false;
  }
  return true;
}
} // namespace Ctm
