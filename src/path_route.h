#pragma once
#include <cmath>
#include <cstdint>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

// Versioned route block shared with ICCInput32.dll. Kinds let the in-game
// drawer color the active path, the patrol loop, the next node, and the
// harvest target separately.
constexpr uint32_t kPathRouteVersion = 1;
constexpr int kPathRouteMaxPoints = 512;
enum PathRouteKind : uint32_t {
  PathRouteActive = 0,
  PathRouteLoop = 1,
  PathRouteNode = 2,
  PathRouteHarvest = 3
};

struct PathRoutePoint {
  float x = 0, y = 0, z = 0;
  uint32_t kind = PathRouteActive;
};

inline bool pathRoutePointFinite(const PathRoutePoint &p) {
  return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
         std::fabs(p.x) < 100000.f && std::fabs(p.y) < 100000.f &&
         std::fabs(p.z) < 100000.f && p.kind <= PathRouteHarvest;
}

// Writer: bump seq to odd, store points, publish count, bump seq to even.
// Reader copies only when seq is even and unchanged across the copy.
inline long pathRouteLoad(volatile long &seq) {
#if defined(_WIN32)
  return InterlockedCompareExchange(&seq, 0, 0);
#else
  return __atomic_load_n(&seq, __ATOMIC_ACQUIRE);
#endif
}
inline void pathRouteStore(volatile long &seq, long value) {
#if defined(_WIN32)
  InterlockedExchange(&seq, value);
#else
  __atomic_store_n(&seq, value, __ATOMIC_RELEASE);
#endif
}
inline void pathRouteBeginWrite(volatile long &seq) {
  const long s = pathRouteLoad(seq);
  pathRouteStore(seq, (s & ~1L) + 1);
}
inline void pathRouteEndWrite(volatile long &seq) {
  const long s = pathRouteLoad(seq);
  pathRouteStore(seq, (s | 1L) + 1);
}

// Device discovery backoff after a failed attempt: 5s, 15s, 60s, then stop.
inline unsigned pathDiscoverDelayMs(int failures) {
  if (failures <= 1)
    return failures <= 0 ? 0u : 5000u;
  if (failures == 2)
    return 15000u;
  if (failures == 3)
    return 60000u;
  return 0u;
}
inline bool pathDiscoverStopped(int failures) { return failures >= 4; }
