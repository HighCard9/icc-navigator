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
