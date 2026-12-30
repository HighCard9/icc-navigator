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
// World-aligned 3D occupancy and clearance cache over spatial::World.
// Chunks are built on demand and reused so flight planning does not repeat
// VMap sweeps every control tick.
#include "world.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <list>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace spatial {

inline constexpr float kFlightCellYards = 4.f;
inline constexpr float kFlightChunkYards = 64.f;
inline constexpr int kFlightChunkCells = 16;
inline constexpr float kFlightInflateYards = 2.75f;
inline constexpr int kFlightGridLru = 72;
inline constexpr float kFlightClearanceWanted = 6.5f;

enum FlightCellState : uint8_t { FlightFree = 0, FlightOccupied = 1, FlightUnknown = 2 };

struct FlightCell {
  uint8_t state = FlightUnknown;
  uint8_t clearance = 0; // half-yards, saturates at 255
};

inline int flightFloorDiv(int value, int divisor) {
  int q = value / divisor;
  int r = value % divisor;
  if (r && ((r < 0) != (divisor < 0)))
    --q;
  return q;
}

inline int flightCellIndex(float value) {
  return int(std::floor(value / kFlightCellYards));
}

inline Position flightCellCenter(int ix, int iy, int iz) {
  return {(float(ix) + 0.5f) * kFlightCellYards,
          (float(iy) + 0.5f) * kFlightCellYards,
          (float(iz) + 0.5f) * kFlightCellYards};
}

inline uint64_t flightChunkKey(int cx, int cy, int cz) {
  return (uint64_t(uint32_t(cx) & 0x1FFFFFu) << 42) |
         (uint64_t(uint32_t(cy) & 0x1FFFFFu) << 21) |
         uint64_t(uint32_t(cz) & 0x1FFFFFu);
}

class FlightGrid {
  struct Chunk {
    int cx = 0, cy = 0, cz = 0;
    FlightCell cells[kFlightChunkCells * kFlightChunkCells * kFlightChunkCells]{};
    bool built = false;
  };

  World *world_ = nullptr;
  std::unordered_map<uint64_t, Chunk> chunks_;
  std::list<uint64_t> lru_;
  mutable std::mutex mutex_;
  int builds_ = 0;

  static int localIndex(int ix, int iy, int iz, int cx, int cy, int cz) {
    const int lx = ix - cx * kFlightChunkCells;
    const int ly = iy - cy * kFlightChunkCells;
    const int lz = iz - cz * kFlightChunkCells;
    return (lz * kFlightChunkCells + ly) * kFlightChunkCells + lx;
  }

  void touch(uint64_t key) {
    if (!lru_.empty() && lru_.front()==key) return;
    lru_.remove(key);
    lru_.push_front(key);
  }

  void evict() {
    while (int(chunks_.size()) > kFlightGridLru && !lru_.empty()) {
      const uint64_t key = lru_.back();
      lru_.pop_back();
      chunks_.erase(key);
    }
  }

  FlightCellState sampleCell(Position center) {
    if (!world_)
      return FlightFree;
    if(center.z < workshopTop(world_->flightMap,center.x,center.y,3.f)+kFlightInflateYards)
      return FlightOccupied;
    bool unknown = false;
    if (world_->terrainReady()) {
      const auto ground = world_->groundAt(center.x, center.y);
      if (ground.state == QueryState::Unknown)
        unknown = true;
      else if (ground.terrain.hasFlightSurface() &&
               center.z < ground.terrain.flightSurface() + kFlightInflateYards)
        return FlightOccupied;
    }
    if (world_->vmapsReady()) {
      auto *vmaps = world_->vmaps();
      vmaps->prepare(center);
      const float r = kFlightInflateYards;
      const Position probes[3][2] = {
          {{center.x, center.y, center.z - r}, {center.x, center.y, center.z + r}},
          {{center.x - r, center.y, center.z}, {center.x + r, center.y, center.z}},
          {{center.x, center.y - r, center.z}, {center.x, center.y + r, center.z}}};
      for (const auto &probe : probes) {
        // Missing vmtile files are empty space, not unknown solid. World
        // raycasts mark uncovered endpoints Unknown, which would seal the
        // whole search volume on sparse test tiles.
        if (vmaps->raycast(probe[0], probe[1]).hit)
          return FlightOccupied;
      }
      // A lone wall or fence has odd parity on just one side. Require
      // evidence of an enclosed volume on both sides of this cell.
      auto oddCrossings = [&](float direction) {
        Position from = center;
        const Position end{center.x + direction * 220.f, center.y, center.z};
        for (int hop = 0; hop < 8; ++hop) {
          const auto hit = vmaps->raycast(from, end);
          if (!hit.hit)
            return hop % 2 != 0;
          from = hit.point;
          from.x += direction * 0.2f;
          if (direction * (end.x - from.x) <= 0)
            return (hop + 1) % 2 != 0;
        }
        return false;
      };
      if (oddCrossings(1.f) && oddCrossings(-1.f))
        return FlightOccupied;
    }
    return unknown ? FlightUnknown : FlightFree;
  }

  void computeClearance(Chunk &chunk) {
    constexpr int n = kFlightChunkCells;
    auto at = [&](int x, int y, int z) -> FlightCell & {
      return chunk.cells[(z * n + y) * n + x];
    };
    for (int z = 0; z < n; ++z)
      for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
          at(x, y, z).clearance =
              at(x, y, z).state == FlightFree ? 255 : 0;
    auto relax = [&](int x, int y, int z, int dx, int dy, int dz, uint8_t step) {
      const int nx = x + dx, ny = y + dy, nz = z + dz;
      if (nx < 0 || ny < 0 || nz < 0 || nx >= n || ny >= n || nz >= n)
        return;
      const uint8_t next = uint8_t(std::min(255, int(at(nx, ny, nz).clearance) + step));
      if (next < at(x, y, z).clearance)
        at(x, y, z).clearance = next;
    };
    for (int pass = 0; pass < 2; ++pass) {
      for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
          for (int x = 0; x < n; ++x) {
            if (at(x, y, z).state != FlightFree)
              continue;
            relax(x, y, z, -1, 0, 0, 8);
            relax(x, y, z, 0, -1, 0, 8);
            relax(x, y, z, 0, 0, -1, 8);
            relax(x, y, z, -1, -1, 0, 11);
            relax(x, y, z, -1, 0, -1, 11);
            relax(x, y, z, 0, -1, -1, 11);
          }
      for (int z = n - 1; z >= 0; --z)
        for (int y = n - 1; y >= 0; --y)
          for (int x = n - 1; x >= 0; --x) {
            if (at(x, y, z).state != FlightFree)
              continue;
            relax(x, y, z, 1, 0, 0, 8);
            relax(x, y, z, 0, 1, 0, 8);
            relax(x, y, z, 0, 0, 1, 8);
            relax(x, y, z, 1, 1, 0, 11);
            relax(x, y, z, 1, 0, 1, 11);
            relax(x, y, z, 0, 1, 1, 11);
          }
    }
  }

  Chunk &ensureChunkLocked(int cx, int cy, int cz) {
    const uint64_t key = flightChunkKey(cx, cy, cz);
    auto found = chunks_.find(key);
    if (found != chunks_.end() && found->second.built) {
      touch(key);
      return found->second;
    }
    Chunk chunk;
    chunk.cx = cx;
    chunk.cy = cy;
    chunk.cz = cz;
    if (world_) {
      const Position mid = flightCellCenter(cx * kFlightChunkCells + 8,
                                            cy * kFlightChunkCells + 8,
                                            cz * kFlightChunkCells + 8);
      world_->prewarm(mid);
      world_->ensure(mid, 1500);
    }
    for (int lz = 0; lz < kFlightChunkCells; ++lz)
      for (int ly = 0; ly < kFlightChunkCells; ++ly)
        for (int lx = 0; lx < kFlightChunkCells; ++lx) {
          const int ix = cx * kFlightChunkCells + lx;
          const int iy = cy * kFlightChunkCells + ly;
          const int iz = cz * kFlightChunkCells + lz;
          chunk.cells[(lz * kFlightChunkCells + ly) * kFlightChunkCells + lx]
              .state = sampleCell(flightCellCenter(ix, iy, iz));
        }
    // Inflate occupied cells by one neighbor so paths keep a capsule gap
    // from WMO walls and trunks instead of skimming the mesh.
    FlightCell dilated[kFlightChunkCells * kFlightChunkCells * kFlightChunkCells];
    for (int i = 0; i < kFlightChunkCells * kFlightChunkCells * kFlightChunkCells; ++i)
      dilated[i] = chunk.cells[i];
    for (int z = 0; z < kFlightChunkCells; ++z)
      for (int y = 0; y < kFlightChunkCells; ++y)
        for (int x = 0; x < kFlightChunkCells; ++x) {
          if (chunk.cells[(z * kFlightChunkCells + y) * kFlightChunkCells + x]
                  .state != FlightOccupied)
            continue;
          for (int dz = -1; dz <= 1; ++dz)
            for (int dy = -1; dy <= 1; ++dy)
              for (int dx = -1; dx <= 1; ++dx) {
                const int nx = x + dx, ny = y + dy, nz = z + dz;
                if (nx < 0 || ny < 0 || nz < 0 || nx >= kFlightChunkCells ||
                    ny >= kFlightChunkCells || nz >= kFlightChunkCells)
                  continue;
                dilated[(nz * kFlightChunkCells + ny) * kFlightChunkCells + nx]
                    .state = FlightOccupied;
              }
        }
    for (int i = 0; i < kFlightChunkCells * kFlightChunkCells * kFlightChunkCells; ++i)
      chunk.cells[i] = dilated[i];
    computeClearance(chunk);
    chunk.built = true;
    chunks_[key] = chunk;
    touch(key);
    evict();
    ++builds_;
    return chunks_[key];
  }

  const FlightCell *cellLocked(int ix, int iy, int iz) {
    const int cx = flightFloorDiv(ix, kFlightChunkCells);
    const int cy = flightFloorDiv(iy, kFlightChunkCells);
    const int cz = flightFloorDiv(iz, kFlightChunkCells);
    const uint64_t key = flightChunkKey(cx, cy, cz);
    auto found = chunks_.find(key);
    if (found == chunks_.end() || !found->second.built)
      return nullptr;
    touch(key);
    return &found->second.cells[localIndex(ix, iy, iz, cx, cy, cz)];
  }

public:
  void bind(World *world) {
    std::lock_guard<std::mutex> lock(mutex_);
    world_ = world;
  }
  void reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    chunks_.clear();
    lru_.clear();
    builds_ = 0;
  }
  int builds() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return builds_;
  }
  int cachedChunks() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return int(chunks_.size());
  }

  bool ensureChunk(int cx, int cy, int cz) {
    std::lock_guard<std::mutex> lock(mutex_);
    ensureChunkLocked(cx, cy, cz);
    return true;
  }

  int ensureRegion(Position a, Position b, float padXy, float padZ,
                   int maxChunks = 64) {
    const float minX = std::min(a.x, b.x) - padXy;
    const float maxX = std::max(a.x, b.x) + padXy;
    const float minY = std::min(a.y, b.y) - padXy;
    const float maxY = std::max(a.y, b.y) + padXy;
    const float minZ = std::min(a.z, b.z) - padZ;
    const float maxZ = std::max(a.z, b.z) + padZ;
    const int cx0 = flightFloorDiv(flightCellIndex(minX), kFlightChunkCells);
    const int cy0 = flightFloorDiv(flightCellIndex(minY), kFlightChunkCells);
    const int cz0 = flightFloorDiv(flightCellIndex(minZ), kFlightChunkCells);
    const int cx1 = flightFloorDiv(flightCellIndex(maxX), kFlightChunkCells);
    const int cy1 = flightFloorDiv(flightCellIndex(maxY), kFlightChunkCells);
    const int cz1 = flightFloorDiv(flightCellIndex(maxZ), kFlightChunkCells);
    int built = 0;
    for (int cz = cz0; cz <= cz1; ++cz)
      for (int cy = cy0; cy <= cy1; ++cy)
        for (int cx = cx0; cx <= cx1; ++cx) {
          const uint64_t key = flightChunkKey(cx, cy, cz);
          {
            std::lock_guard<std::mutex> lock(mutex_);
            auto found = chunks_.find(key);
            if (found != chunks_.end() && found->second.built) {
              touch(key);
              continue;
            }
          }
          if (built >= maxChunks)
            return built;
          ensureChunk(cx, cy, cz);
          ++built;
        }
    return built;
  }

  bool regionReady(Position a, Position b, float padXy, float padZ) {
    const float minX = std::min(a.x, b.x) - padXy;
    const float maxX = std::max(a.x, b.x) + padXy;
    const float minY = std::min(a.y, b.y) - padXy;
    const float maxY = std::max(a.y, b.y) + padXy;
    const float minZ = std::min(a.z, b.z) - padZ;
    const float maxZ = std::max(a.z, b.z) + padZ;
    const int cx0 = flightFloorDiv(flightCellIndex(minX), kFlightChunkCells);
    const int cy0 = flightFloorDiv(flightCellIndex(minY), kFlightChunkCells);
    const int cz0 = flightFloorDiv(flightCellIndex(minZ), kFlightChunkCells);
    const int cx1 = flightFloorDiv(flightCellIndex(maxX), kFlightChunkCells);
    const int cy1 = flightFloorDiv(flightCellIndex(maxY), kFlightChunkCells);
    const int cz1 = flightFloorDiv(flightCellIndex(maxZ), kFlightChunkCells);
    std::lock_guard<std::mutex> lock(mutex_);
    for (int cz = cz0; cz <= cz1; ++cz)
      for (int cy = cy0; cy <= cy1; ++cy)
        for (int cx = cx0; cx <= cx1; ++cx) {
          auto found = chunks_.find(flightChunkKey(cx, cy, cz));
          if (found == chunks_.end() || !found->second.built)
            return false;
        }
    return true;
  }

  FlightCellState stateAt(int ix, int iy, int iz) {
    std::lock_guard<std::mutex> lock(mutex_);
    const FlightCell *cell = cellLocked(ix, iy, iz);
    if (!cell)
      return FlightUnknown;
    return FlightCellState(cell->state);
  }

  float clearanceAt(int ix, int iy, int iz) {
    std::lock_guard<std::mutex> lock(mutex_);
    const FlightCell *cell = cellLocked(ix, iy, iz);
    if (!cell)
      return 0.f;
    return float(cell->clearance) * 0.5f;
  }

  bool freeCell(int ix, int iy, int iz) {
    return stateAt(ix, iy, iz) == FlightFree;
  }

  bool lineClear(Position a, Position b) {
    // Traverse every voxel boundary. At an edge or corner the line must
    // clear all touching neighbours, including those between samples.
    const double from[]={a.x,a.y,a.z},to[]={b.x,b.y,b.z};
    int cell[3],end[3],step[3];
    double next[3],stride[3];
    for(int i=0;i<3;++i){
      if(!std::isfinite(from[i])||!std::isfinite(to[i])) return false;
      cell[i]=flightCellIndex(from[i]);
      end[i]=flightCellIndex(to[i]);
      step[i]=(end[i]>cell[i])-(end[i]<cell[i]);
      next[i]=2.; stride[i]=0;
      if(step[i]){
        const double d=to[i]-from[i];
        next[i]=((cell[i]+(step[i]>0))*kFlightCellYards-from[i])/d;
        stride[i]=kFlightCellYards/std::abs(d);
      }
    }
    std::lock_guard<std::mutex> lock(mutex_);
    auto free=[&](int x,int y,int z){
      const auto *c=cellLocked(x,y,z);
      return c && c->state==FlightFree;
    };
    if(!free(cell[0],cell[1],cell[2])) return false;
    while(true){
      const double t=std::min({next[0],next[1],next[2]});
      if(t>1.5) return true;
      int mask=0;
      for(int i=0;i<3;++i) if(next[i]<=t+1e-9) mask|=1<<i;
      for(int m=mask;m;m=(m-1)&mask)
        if(!free(cell[0]+((m&1)?step[0]:0),cell[1]+((m&2)?step[1]:0),
                 cell[2]+((m&4)?step[2]:0))) return false;
      for(int i=0;i<3;++i) if(mask&(1<<i)){
        cell[i]+=step[i];
        next[i]=cell[i]==end[i]?2.:next[i]+stride[i];
      }
    }
  }

  bool snapFree(Position from, Position &out, int maxRadius = 12) {
    const int sx = flightCellIndex(from.x);
    const int sy = flightCellIndex(from.y);
    const int sz = flightCellIndex(from.z);
    if (freeCell(sx, sy, sz)) {
      out = from;
      return true;
    }
    int best = maxRadius * maxRadius * 4;
    bool found = false;
    Position pick = from;
    for (int r = 1; r <= maxRadius; ++r) {
      for (int dz = -r; dz <= r; ++dz)
        for (int dy = -r; dy <= r; ++dy)
          for (int dx = -r; dx <= r; ++dx) {
            if (std::max(std::abs(dx), std::max(std::abs(dy), std::abs(dz))) != r)
              continue;
            if (!freeCell(sx + dx, sy + dy, sz + dz))
              continue;
            const int score = dx * dx + dy * dy + dz * dz * 2;
            if (score < best) {
              best = score;
              pick = flightCellCenter(sx + dx, sy + dy, sz + dz);
              found = true;
            }
          }
      if (found) {
        out = pick;
        return true;
      }
    }
    return false;
  }
};

} // namespace spatial
