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
#include "navigation.h"
#include "map_profiles.h"
#include "vmap_collision.h"
#include "mob_avoid.h"

static_assert(sizeof(MmapNavParams) == sizeof(dtNavMeshParams),
              "mmap params must match dtNavMeshParams");
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <iomanip>
#include <sstream>
#include <unordered_set>

static_assert(sizeof(dtLink) == 16 && alignof(dtLink) == 4,
              "Legacy ICC tile links require a 16-byte, 4-aligned layout");

namespace {
std::vector<unsigned char> readFile(const std::filesystem::path &p) {
  std::ifstream f(p, std::ios::binary | std::ios::ate);
  if (!f)
    return {};
  auto size = f.tellg();
  if (size <= 0 || size > 64 * 1024 * 1024)
    return {};
  std::vector<unsigned char> b(static_cast<size_t>(size));
  f.seekg(0);
  f.read(reinterpret_cast<char *>(b.data()), b.size());
  return f ? b : std::vector<unsigned char>{};
}
std::vector<unsigned char> readPrefix(const std::filesystem::path &p,
                                      size_t n) {
  std::ifstream f(p, std::ios::binary);
  if (!f)
    return {};
  std::vector<unsigned char> b(n);
  f.read(reinterpret_cast<char *>(b.data()), static_cast<std::streamsize>(n));
  if (f.gcount() != static_cast<std::streamsize>(n))
    return {};
  return b;
}
float distance(Position a, Position b) {
  return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) +
                   (a.z - b.z) * (a.z - b.z));
}
bool valid(Position p) {
  return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
         std::abs(p.x) < 100000 && std::abs(p.y) < 100000 &&
         std::abs(p.z) < 100000;
}
size_t aligned(size_t n) { return (n + 3) & ~size_t(3); }
bool supportedMap(int mapId) {
  return mapId == 0 || mapId == 1 || mapId == 530 || mapId == 571 ||
         mapId == 631;
}
bool overlapsWorld(const float bmin[3], const float bmax[3], float minX,
                   float maxX, float minY, float maxY) {
  // Detour stores navigation (Y, Z, X) for world (X, Y, Z).
  return bmax[2] >= minX && bmin[2] <= maxX && bmax[0] >= minY &&
         bmin[0] <= maxY;
}
} // namespace
Navigation::~Navigation() { clear(); }
void Navigation::clear() {
  if (query_)
    dtFreeNavMeshQuery(query_);
  if (mesh_)
    dtFreeNavMesh(mesh_);
  query_ = nullptr;
  mesh_ = nullptr;
  tiles_ = polygons_ = 0;
  mapId_ = 631;
  lazy_ = false;
  directory_.clear();
  datasetNote_.clear();
  index_.clear();
  keepMinX_ = keepMaxX_ = keepMinY_ = keepMaxY_ = 0;
  playerMinX_ = playerMaxX_ = playerMinY_ = playerMaxY_ = 0;
  corridorMinX_ = corridorMaxX_ = corridorMinY_ = corridorMaxY_ = 0;
  havePlayerKeep_ = haveCorridorKeep_ = false;
  blocked_.clear();
}
void Navigation::applyQueryFilter(dtQueryFilter &filter) const {
  if (outdoor()) {
    // Players can walk ground and swim water. Magma/slime stay excluded.
    // Water costs more than ground so a swim is chosen only when it is
    // clearly shorter than walking around.
    filter.setIncludeFlags(kFlagGround | kFlagWater);
    filter.setExcludeFlags(kFlagMagma | (blocked_.empty() ? 0 : kBlockedFlag));
    filter.setAreaCost(kAreaGround, 1.0f);
    filter.setAreaCost(kAreaWater, kWaterAreaCost);
    filter.setAreaCost(kAreaSteep, 1.0f);
    filter.setAreaCost(kAreaMagma, 100.0f);
    filter.setAreaCost(kAreaFence, kFenceAreaCost);
    filter.setAreaCost(kAreaMob, kMobAreaCost);
  } else {
    filter.setIncludeFlags(kFlagGround);
    filter.setExcludeFlags(blocked_.empty() ? 0 : kBlockedFlag);
    filter.setAreaCost(kAreaFence, kFenceAreaCost);
    filter.setAreaCost(kAreaMob, kMobAreaCost);
  }
}
void Navigation::expireBlocked(uint64_t now) {
  if (!mesh_)
    return;
  for (auto it = blocked_.begin(); it != blocked_.end();) {
    if (now < it->untilMs) {
      ++it;
      continue;
    }
    mesh_->setPolyFlags(it->ref, it->flags);
    it = blocked_.erase(it);
  }
}
void Navigation::markBlocked(Position at, float radiusYards, uint64_t untilMs) {
  if (!mesh_ || !query_)
    return;
  auto nav = toNav(at);
  const float ext[3] = {radiusYards, 4.f, radiusYards};
  dtQueryFilter filter;
  applyQueryFilter(filter);
  filter.setExcludeFlags(0);
  dtPolyRef refs[64];
  int count = 0;
  query_->queryPolygons(nav.data(), ext, &filter, refs, &count, 64);
  for (int i = 0; i < count; ++i) {
    unsigned short flags = 0;
    if (dtStatusFailed(mesh_->getPolyFlags(refs[i], &flags)))
      continue;
    bool known = false;
    for (auto &blocked : blocked_)
      if (blocked.ref == refs[i]) {
        blocked.untilMs = untilMs;
        known = true;
        break;
      }
    if (known)
      continue;
    blocked_.push_back({refs[i], flags, untilMs});
    mesh_->setPolyFlags(refs[i], flags | kBlockedFlag);
  }
}
bool Navigation::loadIndexedTile(TileIndex &tile, std::string &error) {
  if (tile.loaded)
    return true;
  auto bytes = readFile(tile.path);
  if (bytes.size() < 20 + sizeof(dtMeshHeader)) {
    error = "Truncated tile: " + tile.path.filename().string();
    return false;
  }
  uint32_t fields[4];
  std::memcpy(fields, bytes.data(), 16);
    // Version 5 is the bundled dataset. Version 15 is the current TrinityCore
    // 3.3.5 generator output. Both use the same 20-byte header and Detour tile.
    if (fields[0] != 0x4d4d4150 || fields[1] != DT_NAVMESH_VERSION ||
        (fields[2] != 5 && fields[2] != 15) ||
        fields[3] != bytes.size() - 20) {
      error = "Unsupported tile format: " + tile.path.filename().string() +
            ". Use the bundled dataset.";
    return false;
  }
  dtMeshHeader h{};
  std::memcpy(&h, bytes.data() + 20, sizeof(h));
  if (h.magic != DT_NAVMESH_MAGIC || h.version != DT_NAVMESH_VERSION) {
    error = "Wrong Detour tile version.";
    return false;
  }
  int counts[] = {h.polyCount,       h.vertCount,       h.maxLinkCount,
                  h.detailMeshCount, h.detailVertCount, h.detailTriCount,
                  h.bvNodeCount,     h.offMeshConCount};
  for (int n : counts)
    if (n < 0 || n > 1000000) {
      error = "Invalid tile element count.";
      return false;
    }
  if (h.offMeshBase < 0 || h.offMeshBase > h.polyCount ||
      h.detailMeshCount > h.polyCount) {
    error = "Invalid tile polygon layout.";
    return false;
  }
  const size_t expected =
      aligned(sizeof(h)) + aligned(sizeof(float) * 3 * h.vertCount) +
      aligned(sizeof(dtPoly) * h.polyCount) +
      aligned(sizeof(dtLink) * h.maxLinkCount) +
      aligned(sizeof(dtPolyDetail) * h.detailMeshCount) +
      aligned(sizeof(float) * 3 * h.detailVertCount) +
      aligned(4 * h.detailTriCount) + aligned(sizeof(dtBVNode) * h.bvNodeCount) +
      aligned(sizeof(dtOffMeshConnection) * h.offMeshConCount);
  if (expected != fields[3]) {
    error = "Tile layout/ref-width mismatch: " + tile.path.filename().string();
    return false;
  }
  auto *data = static_cast<unsigned char *>(dtAlloc(fields[3], DT_ALLOC_PERM));
  if (!data) {
    error = "Out of memory loading tiles.";
    return false;
  }
  std::memcpy(data, bytes.data() + 20, fields[3]);
  dtTileRef ref = 0;
  auto st = mesh_->addTile(data, fields[3], DT_TILE_FREE_DATA, 0, &ref);
  if (dtStatusFailed(st)) {
    dtFree(data);
    error = "Detour rejected tile " + tile.path.filename().string();
    return false;
  }
  tile.loaded = true;
  tile.ref = ref;
  tile.polygons = h.polyCount;
  ++tiles_;
  polygons_ += h.polyCount;
  return true;
}
bool Navigation::loadWorldBox(float minX, float maxX, float minY, float maxY) {
  if (!mesh_)
    return false;
  if (minX > maxX)
    std::swap(minX, maxX);
  if (minY > maxY)
    std::swap(minY, maxY);
  std::string error;
  for (auto &tile : index_) {
    if (!overlapsWorld(tile.bmin, tile.bmax, minX, maxX, minY, maxY))
      continue;
    if (!loadIndexedTile(tile, error))
      return false;
  }
  refreshKeepBox();
  trimLoadedTiles();
  return true;
}
void Navigation::refreshKeepBox() {
  bool any = false;
  auto absorb = [&](float minX, float maxX, float minY, float maxY) {
    if (!any) {
      keepMinX_ = minX;
      keepMaxX_ = maxX;
      keepMinY_ = minY;
      keepMaxY_ = maxY;
      any = true;
      return;
    }
    keepMinX_ = std::min(keepMinX_, minX);
    keepMaxX_ = std::max(keepMaxX_, maxX);
    keepMinY_ = std::min(keepMinY_, minY);
    keepMaxY_ = std::max(keepMaxY_, maxY);
  };
  if (havePlayerKeep_)
    absorb(playerMinX_, playerMaxX_, playerMinY_, playerMaxY_);
  if (haveCorridorKeep_)
    absorb(corridorMinX_, corridorMaxX_, corridorMinY_, corridorMaxY_);
  if (!any)
    keepMinX_ = keepMaxX_ = keepMinY_ = keepMaxY_ = 0;
}
void Navigation::trimLoadedTiles() {
  // Keep marked fence tiles resident for the duration of a cost replan.
  if (fencePass_ || mobPass_ || !lazy_ || !mesh_ || tiles_ <= 192)
    return;
  const float pad = 80.f;
  for (auto &tile : index_) {
    if (!tile.loaded)
      continue;
    if (overlapsWorld(tile.bmin, tile.bmax, keepMinX_ - pad, keepMaxX_ + pad,
                      keepMinY_ - pad, keepMaxY_ + pad))
      continue;
    unsigned char *data = nullptr;
    int size = 0;
    if (dtStatusFailed(mesh_->removeTile(tile.ref, &data, &size)))
      continue;
    if (data)
      dtFree(data);
    tile.loaded = false;
    tile.ref = 0;
    polygons_ -= tile.polygons;
    tile.polygons = 0;
    --tiles_;
  }
}
bool Navigation::prepare(Position around, float radiusYards) {
  if (!mesh_ || !valid(around) || !std::isfinite(radiusYards) ||
      radiusYards <= 0)
    return false;
  if (!lazy_)
    return true;
  playerMinX_ = around.x - radiusYards;
  playerMaxX_ = around.x + radiusYards;
  playerMinY_ = around.y - radiusYards;
  playerMaxY_ = around.y + radiusYards;
  havePlayerKeep_ = true;
  return loadWorldBox(playerMinX_, playerMaxX_, playerMinY_, playerMaxY_);
}
bool Navigation::prepareCorridor(Position start, Position end,
                                 float marginYards) {
  if (!mesh_ || !valid(start) || !valid(end) || !std::isfinite(marginYards) ||
      marginYards <= 0)
    return false;
  if (!lazy_)
    return true;
  const float minX = std::min(start.x, end.x) - marginYards;
  const float maxX = std::max(start.x, end.x) + marginYards;
  const float minY = std::min(start.y, end.y) - marginYards;
  const float maxY = std::max(start.y, end.y) + marginYards;
  return prepareBox(minX, maxX, minY, maxY);
}
bool Navigation::prepareBox(float minX, float maxX, float minY, float maxY) {
  if (!mesh_ || !std::isfinite(minX) || !std::isfinite(maxX) ||
      !std::isfinite(minY) || !std::isfinite(maxY))
    return false;
  if (minX > maxX)
    std::swap(minX, maxX);
  if (minY > maxY)
    std::swap(minY, maxY);
  if (!lazy_)
    return true;
  if (haveCorridorKeep_) {
    corridorMinX_ = std::min(corridorMinX_, minX);
    corridorMaxX_ = std::max(corridorMaxX_, maxX);
    corridorMinY_ = std::min(corridorMinY_, minY);
    corridorMaxY_ = std::max(corridorMaxY_, maxY);
  } else {
    corridorMinX_ = minX;
    corridorMaxX_ = maxX;
    corridorMinY_ = minY;
    corridorMaxY_ = maxY;
    haveCorridorKeep_ = true;
  }
  return loadWorldBox(corridorMinX_, corridorMaxX_, corridorMinY_,
                      corridorMaxY_);
}
void Navigation::resetCorridorKeep() {
  haveCorridorKeep_ = false;
  corridorMinX_ = corridorMaxX_ = corridorMinY_ = corridorMaxY_ = 0;
  refreshKeepBox();
}
void Navigation::countTilesInBox(float minX, float maxX, float minY, float maxY,
                                 int &needed, int &loaded) const {
  needed = loaded = 0;
  if (minX > maxX)
    std::swap(minX, maxX);
  if (minY > maxY)
    std::swap(minY, maxY);
  for (const auto &tile : index_) {
    if (!overlapsWorld(tile.bmin, tile.bmax, minX, maxX, minY, maxY))
      continue;
    ++needed;
    if (tile.loaded)
      ++loaded;
  }
}
bool Navigation::load(const std::filesystem::path &dir, std::string &error,
                      int mapId, const std::filesystem::path &fallback) {
  clear();
  error.clear();
  datasetNote_.clear();
  auto fail = [&](std::string s) {
    error = std::move(s);
    clear();
    return false;
  };
  if (!supportedMap(mapId))
    return fail("Unsupported map selection.");
  mapId_ = mapId;
  directory_ = dir;
  std::ostringstream name;
  name << std::setfill('0') << std::setw(3) << mapId;
  const std::string prefix = name.str();
  auto file = readFile(dir / (prefix + ".mmap"));
  if (file.size() != sizeof(dtNavMeshParams))
    return fail("Missing or invalid " + prefix +
                ".mmap. Place outdoor maps in data/world or data/mmaps.");
  dtNavMeshParams params{};
  std::memcpy(&params, file.data(), sizeof(params));
  if (params.maxTiles < 1 || params.maxTiles > 4096 ||
      !std::isfinite(params.tileWidth) || params.tileWidth <= 0 ||
      !std::isfinite(params.tileHeight) || params.tileHeight <= 0)
    return fail("Invalid navigation map parameters.");
  mesh_ = dtAllocNavMesh();
  if (!mesh_ || dtStatusFailed(mesh_->init(&params)))
    return fail("Could not initialize Detour navigation.");
  std::vector<std::filesystem::path> paths;
  auto collect = [&](const std::filesystem::path &folder) {
    std::error_code walk;
    for (auto it = std::filesystem::directory_iterator(folder, walk);
         !walk && it != std::filesystem::directory_iterator();
         it.increment(walk)) {
      auto p = it->path();
      auto n = p.filename().string();
      if (n.size() == 14 && n.rfind(prefix, 0) == 0 &&
          p.extension() == ".mmtile")
        paths.push_back(p);
    }
  };
  collect(dir);
  int fallbackAdded = 0;
  if (!fallback.empty() && fallback != dir) {
    MmapNavParams primaryParams{}, fallbackParams{};
    std::memcpy(&primaryParams, &params, sizeof(primaryParams));
    if (readMmapNavParams(fallback, mapId, fallbackParams) &&
        mmapNavParamsCompatible(primaryParams, fallbackParams)) {
      std::vector<std::filesystem::path> extra;
      std::error_code walk;
      for (auto it = std::filesystem::directory_iterator(fallback, walk);
           !walk && it != std::filesystem::directory_iterator();
           it.increment(walk)) {
        auto p = it->path();
        auto n = p.filename().string();
        if (n.size() != 14 || n.rfind(prefix, 0) != 0 ||
            p.extension() != ".mmtile")
          continue;
        bool taken = false;
        for (const auto &have : paths)
          if (have.filename() == p.filename())
            taken = true;
        if (!taken)
          extra.push_back(p);
      }
      for (const auto &p : extra) {
        auto prefixBytes = readPrefix(p, 20 + sizeof(dtMeshHeader));
        if (prefixBytes.size() != 20 + sizeof(dtMeshHeader))
          continue;
        dtMeshHeader h{};
        std::memcpy(&h, prefixBytes.data() + 20, sizeof(h));
        if (!tileFitsMmapParams(h.x, h.y, h.bmin, h.bmax, primaryParams))
          continue;
        paths.push_back(p);
        ++fallbackAdded;
      }
      if (fallbackAdded)
        datasetNote_ = "mixed " + std::to_string(fallbackAdded) +
                       " older tiles from " + fallback.filename().string();
      if (params.maxTiles < int(paths.size()))
        params.maxTiles = int(paths.size());
      if (fallbackParams.maxTiles > params.maxTiles)
        params.maxTiles = fallbackParams.maxTiles;
      if (params.maxTiles > 4096)
        return fail("Mixed navigation map needs more than 4096 tiles.");
      dtFreeNavMesh(mesh_);
      mesh_ = dtAllocNavMesh();
      if (!mesh_ || dtStatusFailed(mesh_->init(&params)))
        return fail("Could not initialize Detour navigation.");
    } else {
      datasetNote_ =
          "older tiles were not mixed: mmap origin, tile size, or maxPolys differ";
    }
  }
  std::sort(paths.begin(), paths.end());
  if (paths.empty())
    return fail("No navigation tiles found for map " + prefix + ".");
  const size_t headerBytes = 20 + sizeof(dtMeshHeader);
  for (const auto &p : paths) {
    auto prefixBytes = readPrefix(p, headerBytes);
    if (prefixBytes.size() != headerBytes)
      return fail("Truncated tile: " + p.filename().string());
    uint32_t fields[4];
    std::memcpy(fields, prefixBytes.data(), 16);
    if (fields[0] != 0x4d4d4150 || fields[1] != DT_NAVMESH_VERSION ||
        (fields[2] != 5 && fields[2] != 15))
      return fail("Unsupported tile format: " + p.filename().string() +
                  ". Use the bundled dataset.");
    dtMeshHeader h{};
    std::memcpy(&h, prefixBytes.data() + 20, sizeof(h));
    if (h.magic != DT_NAVMESH_MAGIC || h.version != DT_NAVMESH_VERSION)
      return fail("Wrong Detour tile version.");
    TileIndex tile;
    tile.path = p;
    tile.x = h.x;
    tile.y = h.y;
    tile.layer = h.layer;
    std::memcpy(tile.bmin, h.bmin, sizeof(tile.bmin));
    std::memcpy(tile.bmax, h.bmax, sizeof(tile.bmax));
    index_.push_back(tile);
  }
  lazy_ = index_.size() > 48 || mapId == 1 || mapId == 530 || mapId == 571;
  if (!lazy_) {
    for (auto &tile : index_)
      if (!loadIndexedTile(tile, error))
        return fail(error);
  }
  query_ = dtAllocNavMeshQuery();
  const int nodes = lazy_ ? 65535 : 32768;
  if (!query_ || dtStatusFailed(query_->init(mesh_, nodes)))
    return fail("Could not initialize route query.");
  return true;
}
RouteResult Navigation::route(Position start, Position end) {
  RouteResult r;
  r.requestedStart = start;
  r.requestedGoal = end;
  r.straightDistance = valid(start) && valid(end)
                           ? std::hypot(end.x - start.x, end.y - start.y)
                           : 0;
  auto finishDiag = [&]() {
    r.vertexCount = int(r.points.size());
    r.tilesLoaded = tiles_;
    if (!r.points.empty()) {
      r.pathEnd = r.points.back();
      r.endToGoal = std::hypot(r.pathEnd.x - r.requestedGoal.x,
                               r.pathEnd.y - r.requestedGoal.y);
    }
    const float minX = std::min(r.requestedStart.x, r.requestedGoal.x);
    const float maxX = std::max(r.requestedStart.x, r.requestedGoal.x);
    const float minY = std::min(r.requestedStart.y, r.requestedGoal.y);
    const float maxY = std::max(r.requestedStart.y, r.requestedGoal.y);
    int needed = 0, loaded = 0;
    countTilesInBox(minX, maxX, minY, maxY, needed, loaded);
    r.tilesNeeded = needed;
    r.tilesLoadedAlongCorridor = loaded;
  };
  if (!query_) {
    r.message = "Navigation data is not loaded.";
    finishDiag();
    return r;
  }
  if (!valid(start) || !valid(end)) {
    r.message = "Coordinates must be finite world coordinates.";
    finishDiag();
    return r;
  }
  if (lazy_ || outdoor()) {
    prepare(start, 900.f);
    prepare(end, 900.f);
  }
  if (outdoor()) {
    Position snappedEnd;
    std::string harvestWhy;
    if (snapHarvestGoal(end.x, end.y, end.z, snappedEnd, &harvestWhy)) {
      if (std::hypot(snappedEnd.x - end.x, snappedEnd.y - end.y) > 0.2f ||
          std::fabs(snappedEnd.z - end.z) > 0.4f)
        r.clamps = "destination snapped to walkable ground";
      end = snappedEnd;
    } else if (harvestWhy.find("underwater") != std::string::npos) {
      r.goalUnderwater = true;
      r.message = harvestWhy;
      finishDiag();
      return r;
    } else if (snapDestination(end.x, end.y, end.z, snappedEnd)) {
      if (std::hypot(snappedEnd.x - end.x, snappedEnd.y - end.y) > 0.2f)
        r.clamps = "destination snapped to walkable ground";
      end = snappedEnd;
    }
  }
  if (lazy_) {
    float margin = 900.f;
    bool found = false;
    for (int attempt = 0; attempt < 4; ++attempt) {
      r.corridorMargin = margin;
      if (!prepareCorridor(start, end, margin)) {
        r.message = "Could not load outdoor navigation tiles for this route.";
        finishDiag();
        return r;
      }
      auto a = toNav(start), b = toNav(end);
      dtQueryFilter filter;
      applyQueryFilter(filter);
      const float ext[3] = {3.0f, 2.5f, 3.0f};
      float sa[3]{}, sb[3]{};
      dtPolyRef ra = 0, rb = 0;
      query_->findNearestPoly(a.data(), ext, &filter, &ra, sa);
      query_->findNearestPoly(b.data(), ext, &filter, &rb, sb);
      if (ra && rb) {
        found = true;
        break;
      }
      margin *= 1.8f;
      if (!r.clamps.empty())
        r.clamps += "; ";
      r.clamps += "widened corridor tile margin";
    }
    if (!found && (!prepare(start, 900.f) || !prepare(end, 900.f))) {
      r.message = "Could not load outdoor navigation tiles for this route.";
      finishDiag();
      return r;
    }
  }
  auto a = toNav(start), b = toNav(end);
  dtQueryFilter filter;
  applyQueryFilter(filter);
  // Small vertical extent avoids snapping to another floor. Outdoor
  // destinations may already have been snapped onto nearby walkable ground.
  const float startExt[3] = {3.0f, 2.5f, 3.0f};
  const float endExt[3] = {outdoor() ? 20.0f : 3.0f, outdoor() ? 400.0f : 2.5f,
                           outdoor() ? 20.0f : 3.0f};
  float sa[3]{}, sb[3]{};
  dtPolyRef ra = 0, rb = 0;
  auto sta = query_->findNearestPoly(a.data(), startExt, &filter, &ra, sa);
  auto stb = query_->findNearestPoly(b.data(), endExt, &filter, &rb, sb);
  if (dtStatusFailed(sta) || !ra) {
    r.message = "Start is outside the ground mesh on this floor.";
    finishDiag();
    return r;
  }
  if (dtStatusFailed(stb) || !rb) {
    r.partialReason = "polygon not found near goal";
    r.message = "Destination is outside the ground mesh on this floor. "
                "polygon not found near goal.";
    finishDiag();
    return r;
  }
  r.startSnap = distance(start, toWorld(sa));
  r.endSnap = distance(end, toWorld(sb));
  {
    unsigned char endArea = 0;
    mesh_->getPolyArea(rb, &endArea);
    float endHeight = toWorld(sb).z;
    query_->getPolyHeight(rb, sb, &endHeight);
    if (outdoor() && endArea == kAreaWater &&
        end.z < endHeight - kUnderwaterDepth) {
      r.goalUnderwater = true;
      r.message = "Goal is underwater; not routing to a submerged point.";
      finishDiag();
      return r;
    }
  }
  const float endLimit = outdoor() ? 20.5f : 3.5f;
  const float endHorizontal =
      std::hypot(toWorld(sb).x - end.x, toWorld(sb).y - end.y);
  if (r.startSnap > 3.5f ||
      (outdoor() ? endHorizontal > endLimit : r.endSnap > 3.5f)) {
    r.message = "Endpoint is too far from walkable ground.";
    finishDiag();
    return r;
  }
  const int pathCap = lazy_ ? 8192 : 4096;
  std::vector<dtPolyRef> corridor(pathCap);
  int count = 0;
  auto st = query_->findPath(ra, rb, sa, sb, &filter, corridor.data(), &count,
                             corridor.size());
  auto pathPartial = [&]() {
    return dtStatusDetail(st, DT_PARTIAL_RESULT) || count <= 0 ||
           corridor[count - 1] != rb;
  };
  if (lazy_ && (dtStatusFailed(st) || pathPartial())) {
    r.corridorMargin = std::max(r.corridorMargin, 1600.f);
    prepareCorridor(start, end, r.corridorMargin);
    if (!r.clamps.empty())
      r.clamps += "; ";
    r.clamps += "retried after widening tiles to 1600 yd";
    sta = query_->findNearestPoly(a.data(), startExt, &filter, &ra, sa);
    stb = query_->findNearestPoly(b.data(), endExt, &filter, &rb, sb);
    if (!dtStatusFailed(sta) && ra && !dtStatusFailed(stb) && rb) {
      count = 0;
      st = query_->findPath(ra, rb, sa, sb, &filter, corridor.data(), &count,
                            corridor.size());
    }
  }
  const bool partial = !dtStatusFailed(st) && pathPartial() && count > 0;
  r.partial = partial || dtStatusDetail(st, DT_PARTIAL_RESULT);
  if (dtStatusFailed(st) || dtStatusDetail(st, DT_OUT_OF_NODES) ||
      dtStatusDetail(st, DT_BUFFER_TOO_SMALL) || count <= 0 ||
      (!outdoor() && (r.partial || corridor[count - 1] != rb))) {
    r.message = "No complete ground route. A teleport, elevator, off-mesh link "
                "or missing connection may be needed.";
    finishDiag();
    return r;
  }
  if (r.partial && corridor[count - 1] != rb) {
    float partialEnd[3]{};
    bool over = false;
    if (dtStatusFailed(query_->closestPointOnPoly(corridor[count - 1], sb,
                                                 partialEnd, &over))) {
      r.partialReason = "polygon not found near goal";
      r.message = "No complete ground route. A teleport, elevator, off-mesh link "
                  "or missing connection may be needed.";
      finishDiag();
      return r;
    }
    sb[0] = partialEnd[0];
    sb[1] = partialEnd[1];
    sb[2] = partialEnd[2];
    rb = corridor[count - 1];
    if (!r.clamps.empty())
      r.clamps += "; ";
    r.clamps += "Detour DT_PARTIAL_RESULT; following reachable prefix";
    r.partialReason = "Detour DT_PARTIAL_RESULT";
    if (r.tilesNeeded > 0 && r.tilesLoadedAlongCorridor < r.tilesNeeded)
      r.partialReason += "; tile edge or missing corridor tile";
    unsigned char partialArea = 0;
    mesh_->getPolyArea(corridor[count - 1], &partialArea);
    if (partialArea == kAreaWater)
      r.partialReason += "; reachable prefix ends in water";
  } else if (r.partial) {
    r.message = "No complete ground route. A teleport, elevator, off-mesh link "
                "or missing connection may be needed.";
    finishDiag();
    return r;
  }
  bool inWaterLeg = false;
  for (int i = 0; i < count; ++i) {
    const dtMeshTile *tile;
    const dtPoly *poly;
    if (dtStatusFailed(mesh_->getTileAndPolyByRef(corridor[i], &tile, &poly)) ||
        poly->getType() == DT_POLYTYPE_OFFMESH_CONNECTION) {
      r.message = "Route requires an unsupported off-mesh transition.";
      finishDiag();
      return r;
    }
    const bool water = poly->getArea() == kAreaWater ||
                       (poly->flags & kFlagWater);
    if (water && !inWaterLeg) {
      ++r.waterLegs;
      inWaterLeg = true;
    } else if (!water) {
      inWaterLeg = false;
    }
  }
  std::vector<float> straight(pathCap * 3);
  std::vector<unsigned char> flags(pathCap);
  std::vector<dtPolyRef> refs(pathCap);
  int n = 0;
  st = query_->findStraightPath(sa, sb, corridor.data(), count, straight.data(),
                                flags.data(), refs.data(), &n, pathCap,
                                DT_STRAIGHTPATH_ALL_CROSSINGS);
  if (dtStatusFailed(st) || dtStatusDetail(st, DT_BUFFER_TOO_SMALL) || n < 1 ||
      !(flags[n - 1] & DT_STRAIGHTPATH_END)) {
    r.message = "Route waypoint buffer incomplete.";
    finishDiag();
    return r;
  }
  for (int i = 0; i < n; ++i)
    r.points.push_back(toWorld(&straight[i * 3]));
  const auto centerline = r.points;
  bool fitted = false;
  float used = wallMargin;
  if (outdoor()) {
    // One best-effort pass: keep 1.25 yd wherever the corridor allows it and
    // narrow only at a local pinch instead of dropping the whole route.
    r.points = centerline;
    fitted = offsetRoute(r.points, wallMargin, true);
    if (!fitted) {
      r.points = centerline;
      fitted = true;
      used = 0.f;
    }
  } else if (offsetRoute(r.points, wallMargin, false)) {
    fitted = true;
  }
  if (!fitted) {
    r.points.clear();
    r.message =
        "Cannot fit the wall-clearance route here. Choose a destination "
        "in a wider passage or away from the wall.";
    r.clearanceTier = "failed";
    finishDiag();
    return r;
  }
  for (size_t i = 1; i < r.points.size(); ++i)
    r.distance += distance(r.points[i - 1], r.points[i]);
  if (r.waterLegs > 0) {
    for (size_t i = 1; i < r.points.size(); ++i) {
      Position mid{(r.points[i - 1].x + r.points[i].x) * 0.5f,
                   (r.points[i - 1].y + r.points[i].y) * 0.5f,
                   (r.points[i - 1].z + r.points[i].z) * 0.5f};
      if (waterAt(mid) || waterAt(r.points[i]))
        r.waterYards += std::hypot(r.points[i].x - r.points[i - 1].x,
                                   r.points[i].y - r.points[i - 1].y);
    }
  }
  r.clearanceTier = used >= wallMargin - 0.01f ? "1.25yd" : "centerline";
  if (r.partial) {
    r.complete = false;
    if (r.partialReason.empty())
      r.partialReason = "Detour DT_PARTIAL_RESULT";
    std::ostringstream msg;
    msg << "Partial outdoor route ended before the requested goal. reason="
        << r.partialReason << " end_snap=" << r.endSnap
        << " path_end_gap=" << r.endToGoal << " tiles="
        << r.tilesLoadedAlongCorridor << "/" << r.tilesNeeded
        << " water_legs=" << r.waterLegs;
    r.message = msg.str();
  } else {
    r.complete = true;
    if (used >= wallMargin - 0.01f)
      r.message =
          "Ground route with 1.25-yard target wall clearance (tapered at "
          "endpoints). Doors and moving obstacles are not evaluated.";
    else
      r.message = "Outdoor route follows the walkable centerline through a "
                  "narrow pass.";
  }
  if (r.waterLegs > 0) {
    r.message += " water_legs=" + std::to_string(r.waterLegs) +
                 " water_yards=" + std::to_string(r.waterYards);
  }
  finishDiag();
  // finishDiag fills endToGoal after the partial message was built.
  if (r.partial) {
    std::ostringstream msg;
    msg << "Partial outdoor route ended before the requested goal. reason="
        << r.partialReason << " end_snap=" << r.endSnap
        << " path_end_gap=" << r.endToGoal << " tiles="
        << r.tilesLoadedAlongCorridor << "/" << r.tilesNeeded
        << " water_legs=" << r.waterLegs
        << " goal_snapped=" << (r.clamps.find("snapped") != std::string::npos
                                    ? "yes"
                                    : "no");
    r.message = msg.str();
  }
  if (!fencePass_ && !mobPass_ && vmaps_ && vmaps_->loaded() &&
      r.points.size() >= 2)
    avoidFenceCrossings(start, end, r);
  if (!fencePass_ && !mobPass_ && mobAvoid_ && !mobs_.empty() &&
      r.points.size() >= 2)
    avoidMobs(start, end, r);
  return r;
}

void Navigation::setMobThreats(const std::vector<MobThreat> &mobs, bool enabled) {
  mobs_ = mobs;
  mobAvoid_ = enabled;
}

void Navigation::avoidMobs(Position start, Position end, RouteResult &route) {
  const int hits = countMobHits(route.points, mobs_);
  route.mobsAvoided = 0;
  route.mobDetourYards = 0;
  auto logMobs = [&]() {
    route.message += " mobs_avoided=" + std::to_string(route.mobsAvoided) +
                     " mob_detour_yards=" + std::to_string(route.mobDetourYards);
  };
  if (hits == 0 || !mesh_ || !query_) {
    logMobs();
    return;
  }
  const float direct = route.distance > 0.1f ? route.distance : route.straightDistance;
  std::vector<dtPolyRef> marked;
  std::vector<unsigned char> original;
  dtQueryFilter filter;
  applyQueryFilter(filter);
  for (const auto &mob : mobs_) {
    if (!pathHitsMob(route.points, mob))
      continue;
    auto center = toNav(mob.position);
    const float ext[3] = {mob.radius, 8.f, mob.radius};
    dtPolyRef nearby[256];
    int count = 0;
    auto status = query_->queryPolygons(center.data(), ext, &filter, nearby,
                                        &count, 256);
    if (dtStatusFailed(status) && !dtStatusDetail(status, DT_BUFFER_TOO_SMALL))
      continue;
    for (int i = 0; i < count; ++i) {
      bool known = false;
      for (dtPolyRef have : marked)
        if (have == nearby[i])
          known = true;
      if (known)
        continue;
      unsigned char area = 0;
      if (dtStatusFailed(mesh_->getPolyArea(nearby[i], &area)))
        continue;
      marked.push_back(nearby[i]);
      original.push_back(area);
      mesh_->setPolyArea(nearby[i], kAreaMob);
    }
  }
  if (marked.empty()) {
    logMobs();
    return;
  }
  mobPass_ = true;
  RouteResult detour = this->route(start, end);
  mobPass_ = false;
  for (size_t i = 0; i < marked.size(); ++i) {
    unsigned char current = 0;
    if (dtStatusSucceed(mesh_->getPolyArea(marked[i], &current)))
      mesh_->setPolyArea(marked[i], original[i]);
  }
  const int left = detour.points.size() >= 2 ? countMobHits(detour.points, mobs_)
                                             : hits;
  if ((detour.complete || detour.partial) && detour.points.size() >= 2 &&
      left < hits && mobDetourAcceptable(direct, detour.distance)) {
    const int avoided = hits - left;
    const float extra = detour.distance - direct;
    route = detour;
    route.mobsAvoided = avoided;
    route.mobDetourYards = extra > 0 ? extra : 0;
  }
  logMobs();
}

bool Navigation::segmentCrossesLowObstacle(Position a, Position b) const {
  if (!vmaps_ || !vmaps_->loaded())
    return false;
  vmaps_->prepare(a);
  // Knee band: low fences sit under the generator climb and still hit here.
  const float heights[] = {0.50f, 0.75f, 1.00f};
  for (float height : heights) {
    Position from = a, to = b;
    from.z += height;
    to.z += height;
    if (vmaps_->raycast(from, to).hit)
      return true;
  }
  return false;
}

int Navigation::countFenceCrossings(const std::vector<Position> &points) const {
  int crossings = 0;
  for (size_t i = 1; i < points.size(); ++i)
    if (segmentCrossesLowObstacle(points[i - 1], points[i]))
      ++crossings;
  return crossings;
}

void Navigation::collectFencePolys(const std::vector<Position> &points,
                                   std::vector<dtPolyRef> &refs) const {
  if (!query_ || !mesh_)
    return;
  std::unordered_set<dtPolyRef> seen(refs.begin(), refs.end());
  dtQueryFilter filter;
  applyQueryFilter(filter);
  // A pulled segment can sit on a poly edge, so nearest-poly alone can mark
  // the neighbour and leave the corridor cheap. Cover both sides of the line.
  const float ext[3] = {2.5f, 3.0f, 2.5f};
  auto remember = [&](dtPolyRef ref) {
    if (ref && seen.insert(ref).second)
      refs.push_back(ref);
  };
  for (size_t i = 1; i < points.size(); ++i) {
    if (!segmentCrossesLowObstacle(points[i - 1], points[i]))
      continue;
    const float span = distance(points[i - 1], points[i]);
    const int samples = std::max(1, int(std::ceil(span / 0.5f)));
    for (int s = 0; s <= samples; ++s) {
      const float u = float(s) / float(samples);
      Position p{points[i - 1].x + (points[i].x - points[i - 1].x) * u,
                 points[i - 1].y + (points[i].y - points[i - 1].y) * u,
                 points[i - 1].z + (points[i].z - points[i - 1].z) * u};
      auto nav = toNav(p);
      dtPolyRef nearby[64];
      int nearbyCount = 0;
      auto nearStatus = query_->queryPolygons(nav.data(), ext, &filter, nearby,
                                              &nearbyCount, 64);
      if (dtStatusSucceed(nearStatus) ||
          dtStatusDetail(nearStatus, DT_BUFFER_TOO_SMALL)) {
        for (int n = 0; n < nearbyCount; ++n)
          remember(nearby[n]);
      }
    }
    dtPolyRef startRef = 0;
    float startNearest[3]{};
    auto a = toNav(points[i - 1]), b = toNav(points[i]);
    query_->findNearestPoly(a.data(), ext, &filter, &startRef, startNearest);
    if (!startRef)
      continue;
    float t = 0, normal[3]{};
    dtPolyRef visited[128];
    int count = 0;
    query_->raycast(startRef, a.data(), b.data(), &filter, &t, normal, visited,
                    &count, 128);
    for (int v = 0; v < count; ++v)
      remember(visited[v]);
  }
}

void Navigation::avoidFenceCrossings(Position start, Position end,
                                     RouteResult &route) {
  const int found = countFenceCrossings(route.points);
  route.fenceCrossingsFound = found;
  route.fenceCrossingsAvoided = 0;
  auto logFence = [&]() {
    route.message += " fence_crossings_found=" +
                     std::to_string(route.fenceCrossingsFound) +
                     " fence_crossings_avoided=" +
                     std::to_string(route.fenceCrossingsAvoided);
  };
  if (found == 0 || !mesh_) {
    logFence();
    return;
  }

  const float originalLength =
      route.distance > 0.1f ? route.distance : route.straightDistance;
  std::vector<dtPolyRef> marked;
  std::vector<unsigned char> originalAreas;
  auto restore = [&]() {
    for (size_t i = 0; i < marked.size(); ++i) {
      unsigned char current = 0;
      if (dtStatusSucceed(mesh_->getPolyArea(marked[i], &current)))
        mesh_->setPolyArea(marked[i], originalAreas[i]);
    }
    marked.clear();
    originalAreas.clear();
  };

  RouteResult best = route;
  int bestCrossings = found;
  // Each pass marks the polys the current segments cross. A detour can slide
  // along a fence and cross it again, so keep marking until the route clears
  // or the detour is no longer short enough.
  for (int pass = 0; pass < 8 && bestCrossings > 0; ++pass) {
    std::vector<dtPolyRef> next;
    collectFencePolys(best.points, next);
    bool added = false;
    for (dtPolyRef ref : next) {
      bool known = false;
      for (dtPolyRef have : marked)
        if (have == ref)
          known = true;
      if (known)
        continue;
      unsigned char area = 0;
      if (dtStatusFailed(mesh_->getPolyArea(ref, &area)))
        continue;
      marked.push_back(ref);
      originalAreas.push_back(area);
      mesh_->setPolyArea(ref, kAreaFence);
      added = true;
    }
    if (!added)
      break;
    fencePass_ = true;
    RouteResult detour = this->route(start, end);
    fencePass_ = false;
    const int left = detour.points.size() >= 2 ? countFenceCrossings(detour.points)
                                               : bestCrossings;
    const bool usable = detour.points.size() >= 2 &&
                        (detour.complete || detour.partial) &&
                        detour.distance > 0.1f &&
                        (originalLength <= 0.1f ||
                         detour.distance <= originalLength * kFenceDetourLimit);
    // A detour can slide along the fence and still clip it. Keep that path as
    // the next candidate so the following pass marks the new crossing.
    if (usable && left <= bestCrossings) {
      best = detour;
      bestCrossings = left;
    } else {
      break;
    }
  }
  restore();

  if (bestCrossings < found) {
    const int avoided = found - bestCrossings;
    route = best;
    route.fenceCrossingsFound = found;
    route.fenceCrossingsAvoided = avoided;
  }
  logFence();
}

bool Navigation::outdoor() const {
  return mapId_ == 0 || mapId_ == 1 || mapId_ == 530 || mapId_ == 571;
}

float Navigation::groundVerticalLimit() const {
  return outdoor() ? 6.0f : 1.5f;
}

bool Navigation::snapDestination(float x, float y, float z, Position &out) {
  if (!query_ || !valid({x, y, z}))
    return false;
  prepare({x, y, z}, outdoor() ? 900.f : 700.f);
  if (!outdoor())
    return pick(x, y, z, out);
  dtQueryFilter filter;
  applyQueryFilter(filter);
  const float radii[] = {0.5f, 4.0f, 10.0f, 20.0f};
  const float vertical = 400.0f;
  float bestScore = 1e9f;
  bool ok = false;
  Position best{};
  for (float radius : radii) {
    float p[] = {y, z, x}, ext[] = {radius, vertical, radius};
    dtPolyRef refs[256];
    int count = 0;
    auto st = query_->queryPolygons(p, ext, &filter, refs, &count, 256);
    if (dtStatusFailed(st))
      continue;
    for (int i = 0; i < count; ++i) {
      float closest[3]{};
      bool over = false;
      if (dtStatusFailed(
              query_->closestPointOnPoly(refs[i], p, closest, &over)))
        continue;
      Position hit = toWorld(closest);
      float horizontal = std::hypot(hit.x - x, hit.y - y);
      if (horizontal > 20.05f)
        continue;
      unsigned char area = 0;
      mesh_->getPolyArea(refs[i], &area);
      // Prefer land. Water is allowed only when no land poly is in range.
      float score = horizontal + 0.02f * std::abs(hit.z - z);
      if (area == kAreaWater)
        score += 8.0f;
      if (score < bestScore) {
        bestScore = score;
        best = hit;
        ok = true;
      }
    }
    if (ok && radius >= 0.5f && bestScore <= radius + 0.05f)
      break;
  }
  if (ok)
    out = best;
  return ok;
}

unsigned char Navigation::areaAt(Position point) const {
  if (!query_ || !valid(point))
    return 0;
  auto a = toNav(point);
  dtQueryFilter filter;
  applyQueryFilter(filter);
  const float ext[3] = {1.2f, outdoor() ? 6.0f : 2.0f, 1.2f};
  dtPolyRef ref = 0;
  float nearest[3]{};
  if (dtStatusFailed(query_->findNearestPoly(a.data(), ext, &filter, &ref,
                                            nearest)) ||
      !ref)
    return 0;
  unsigned char area = 0;
  mesh_->getPolyArea(ref, &area);
  return area;
}

bool Navigation::waterAt(Position point) const {
  return areaAt(point) == kAreaWater;
}

bool Navigation::snapHarvestGoal(float x, float y, float z, Position &out,
                                 std::string *why) {
  if (why)
    why->clear();
  if (!query_ || !valid({x, y, z}))
    return false;
  prepare({x, y, z}, outdoor() ? 900.f : 700.f);
  if (!outdoor())
    return pick(x, y, z, out);
  dtQueryFilter filter;
  applyQueryFilter(filter);
  const float radius = kHarvestSnapYards;
  const float vertical = 400.0f;
  float p[] = {y, z, x}, ext[] = {radius, vertical, radius};
  dtPolyRef refs[256];
  int count = 0;
  auto st = query_->queryPolygons(p, ext, &filter, refs, &count, 256);
  if (dtStatusFailed(st) || count <= 0) {
    if (why)
      *why = "polygon not found near harvest goal";
    return false;
  }
  float bestLand = 1e9f, bestWater = 1e9f;
  Position land{}, water{};
  bool haveLand = false, haveWater = false;
  float waterHeight = z;
  for (int i = 0; i < count; ++i) {
    float closest[3]{};
    bool over = false;
    if (dtStatusFailed(query_->closestPointOnPoly(refs[i], p, closest, &over)))
      continue;
    Position hit = toWorld(closest);
    float horizontal = std::hypot(hit.x - x, hit.y - y);
    if (horizontal > radius + 0.05f)
      continue;
    unsigned char area = 0;
    mesh_->getPolyArea(refs[i], &area);
    float score = horizontal + 0.02f * std::abs(hit.z - z);
    if (area == kAreaWater) {
      if (score < bestWater) {
        bestWater = score;
        water = hit;
        waterHeight = hit.z;
        haveWater = true;
      }
    } else if (score < bestLand) {
      bestLand = score;
      land = hit;
      haveLand = true;
    }
  }
  if (haveLand) {
    out = land;
    return true;
  }
  if (haveWater) {
    if (z < waterHeight - kUnderwaterDepth) {
      if (why)
        *why = "Goal is underwater; not routing to a submerged point.";
      return false;
    }
    out = water;
    return true;
  }
  if (why)
    *why = "no reachable polygon within harvest range";
  return false;
}

bool Navigation::onGround(Position point) {
  if (!query_ || !valid(point))
    return false;
  if (lazy_ || outdoor())
    prepare(point, 900.f);
  dtPolyRef ref = 0;
  Position snapped;
  if (ground(point, ref, snapped))
    return true;
  Position hit;
  return pick(point.x, point.y, point.z, hit);
}

bool Navigation::pick(float x, float y, float z, Position &out) {
  if (!query_ || !valid({x, y, z}))
    return false;
  prepare({x, y, z}, 700.f);
  dtQueryFilter filter;
  applyQueryFilter(filter);
  const float vertical = outdoor() ? 400.0f : 8.0f;
  float p[] = {y, z, x}, ext[] = {0.35f, vertical, 0.35f};
  dtPolyRef refs[128];
  int count = 0;
  auto st = query_->queryPolygons(p, ext, &filter, refs, &count, 128);
  if (dtStatusFailed(st) || dtStatusDetail(st, DT_BUFFER_TOO_SMALL))
    return false;
  float best = vertical + 0.001f;
  bool ok = false;
  for (int i = 0; i < count; i++) {
    float height = 0;
    if (dtStatusSucceed(query_->getPolyHeight(refs[i], p, &height)) &&
        std::abs(height - z) < best) {
      best = std::abs(height - z);
      out = {x, y, height};
      ok = true;
    }
  }
  return ok;
}

bool Navigation::heightAt(float x, float y, float z, float &height) const {
  if (!query_ || !valid({x, y, z}))
    return false;
  dtQueryFilter filter;
  applyQueryFilter(filter);
  const float vertical = outdoor() ? 400.0f : 8.0f;
  float p[] = {y, z, x}, ext[] = {0.35f, vertical, 0.35f};
  dtPolyRef refs[128];
  int count = 0;
  auto st = query_->queryPolygons(p, ext, &filter, refs, &count, 128);
  if (dtStatusFailed(st) || dtStatusDetail(st, DT_BUFFER_TOO_SMALL))
    return false;
  float best = vertical + 0.001f;
  bool ok = false;
  for (int i = 0; i < count; i++) {
    float candidate = 0;
    if (dtStatusSucceed(query_->getPolyHeight(refs[i], p, &candidate)) &&
        std::abs(candidate - z) < best) {
      best = std::abs(candidate - z);
      height = candidate;
      ok = true;
    }
  }
  return ok;
}

bool Navigation::ground(Position p, dtPolyRef &ref, Position &snapped) const {
  if (!query_ || !valid(p))
    return false;
  auto a = toNav(p);
  const float vertical = groundVerticalLimit();
  float q[3], ext[3] = {0.3f, vertical, 0.3f};
  dtQueryFilter filter;
  applyQueryFilter(filter);
  if (dtStatusFailed(
          query_->findNearestPoly(a.data(), ext, &filter, &ref, q)) ||
      !ref)
    return false;
  snapped = toWorld(q);
  return std::hypot(snapped.x - p.x, snapped.y - p.y) < 0.08f &&
         std::abs(snapped.z - p.z) < vertical;
}
float Navigation::wallClearance(Position p, float radius) const {
  dtPolyRef ref;
  Position on;
  if (!ground(p, ref, on) || !std::isfinite(radius) || radius <= 0)
    return -1;
  auto a = toNav(on);
  float d, hit[3], normal[3];
  dtQueryFilter filter;
  applyQueryFilter(filter);
  const auto status = query_->findDistanceToWall(ref, a.data(), radius, &filter,
                                                 &d, hit, normal);
  return dtStatusFailed(status) || dtStatusDetail(status, DT_OUT_OF_NODES) ? -1
                                                                           : d;
}
bool Navigation::walkableSegment(Position start, Position end,
                                 float margin) const {
  if (!valid(start) || !valid(end) || !std::isfinite(margin) || margin < 0)
    return false;
  dtPolyRef ref;
  Position on;
  if (!ground(start, ref, on))
    return false;
  Position target = end;
  if (outdoor()) {
    float height = end.z;
    if (heightAt(end.x, end.y, start.z, height))
      target.z = height;
  }
  auto a = toNav(on), b = toNav(target);
  dtQueryFilter filter;
  applyQueryFilter(filter);
  float t, normal[3];
  dtPolyRef visited[256];
  int count = 0;
  auto status = query_->raycast(ref, a.data(), b.data(), &filter, &t, normal,
                                visited, &count, 256);
  if (dtStatusFailed(status) || dtStatusDetail(status, DT_BUFFER_TOO_SMALL) ||
      t < 1 || count < 1)
    return false;
  float closest[3];
  const float vertical = groundVerticalLimit();
  if (dtStatusFailed(query_->closestPointOnPoly(visited[count - 1], b.data(),
                                                closest, nullptr)) ||
      std::hypot(closest[0] - b[0], closest[2] - b[2]) > 0.08f ||
      std::abs(closest[1] - target.z) > vertical ||
      (outdoor() && std::abs(closest[1] - end.z) > vertical))
    return false;
  if (vmaps_) {
    vmaps_->prepare(start);
    // Tall obstacles invalidate the segment. Low jumpable fences stay on the
    // path so a real stall can still trigger the jump rule.
    if (!vmaps_->segmentClear(start, target, VmapCollision::kWaistYards))
      return false;
  }
  if (margin <= 0)
    return true;
  int samples = std::max(1, int(std::ceil(distance(start, end) / 0.3f)));
  for (int i = 0; i <= samples; ++i) {
    float u = float(i) / samples;
    Position p{start.x + (end.x - start.x) * u, start.y + (end.y - start.y) * u,
               start.z + (end.z - start.z) * u};
    if (wallClearance(p, margin + 0.1f) < margin)
      return false;
  }
  return true;
}
bool Navigation::snapToGround(Position &p) const {
  float height = p.z;
  if (heightAt(p.x, p.y, p.z, height)) {
    p.z = height;
    return true;
  }
  dtPolyRef ref;
  Position on;
  if (ground(p, ref, on)) {
    p = on;
    return true;
  }
  return false;
}
bool Navigation::offsetRoute(std::vector<Position> &points, float margin,
                             bool bestEffort) const {
  if (points.size() < 2 || distance(points.front(), points.back()) < 0.05f)
    return true;
  if (margin <= 0.f)
    return true;
  const auto start = points.front(), end = points.back();
  // Captured endpoints remain exact. Ease out of/into their existing clearance.
  const float startWall = wallClearance(start), endWall = wallClearance(end);
  if (startWall < 0 || endWall < 0)
    return false;
  auto required = [&](Position p) {
    return std::min({margin, startWall + 0.5f * distance(start, p),
                     endWall + 0.5f * distance(end, p)});
  };
  std::vector<Position> dense{start};
  for (size_t i = 1; i < points.size(); ++i) {
    const auto a = points[i - 1], b = points[i];
    int count = std::max(1, int(std::ceil(distance(a, b) / 0.6f)));
    if (dense.size() + count > 16384)
      return false;
    for (int j = 1; j <= count; ++j) {
      float t = float(j) / count;
      Position sample{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                      a.z + (b.z - a.z) * t};
      snapToGround(sample);
      dense.push_back(sample);
    }
  }
  dtQueryFilter filter;
  applyQueryFilter(filter);
  auto adjust = [&](Position &p) {
    for (int iteration = 0; iteration < 24; ++iteration) {
      dtPolyRef ref;
      Position on;
      if (!ground(p, ref, on)) {
        if (!snapToGround(p) || !ground(p, ref, on))
          return bestEffort;
      }
      p = on;
      auto a = toNav(p);
      float d, hit[3], normal[3];
      auto status = query_->findDistanceToWall(ref, a.data(), margin + 0.3f,
                                               &filter, &d, hit, normal);
      if (dtStatusFailed(status) || dtStatusDetail(status, DT_OUT_OF_NODES))
        return bestEffort;
      const float wanted = required(p);
      if (d >= wanted + 0.03f)
        break;
      if (!std::isfinite(normal[0]) || !std::isfinite(normal[2]) ||
          std::hypot(normal[0], normal[2]) < 0.5f) {
        // A funnel corner can lie exactly on a wall, giving no distance normal.
        const dtMeshTile *tile;
        const dtPoly *poly;
        if (dtStatusFailed(mesh_->getTileAndPolyByRef(ref, &tile, &poly)))
          return bestEffort;
        float cx = 0, cz = 0;
        for (int k = 0; k < poly->vertCount; ++k) {
          cx += tile->verts[poly->verts[k] * 3];
          cz += tile->verts[poly->verts[k] * 3 + 2];
        }
        normal[0] = cx / poly->vertCount - a[0];
        normal[2] = cz / poly->vertCount - a[2];
        float length = std::hypot(normal[0], normal[2]);
        if (length < 0.001f)
          return false;
        normal[0] /= length;
        normal[2] /= length;
      }
      const float push = std::min(0.4f, wanted + 0.07f - d);
      float desired[3] = {a[0] + normal[0] * push, a[1],
                          a[2] + normal[2] * push},
            moved[3];
      dtPolyRef visited[32];
      int count = 0;
      status = query_->moveAlongSurface(ref, a.data(), desired, &filter, moved,
                                        visited, &count, 32);
      if (dtStatusFailed(status) ||
          dtStatusDetail(status, DT_BUFFER_TOO_SMALL) || count < 1)
        return bestEffort;
      float onPoly[3];
      if (dtStatusFailed(query_->closestPointOnPoly(visited[count - 1], moved,
                                                    onPoly, nullptr)))
        return bestEffort;
      p = toWorld(onPoly);
    }
    if (bestEffort)
      return true;
    return wallClearance(p) + 0.1f >= required(p);
  };
  for (size_t i = 1; i + 1 < dense.size(); ++i)
    if (!adjust(dense[i]))
      return false;
  auto clear = [&](Position a, Position b) {
    if (!walkableSegment(a, b))
      return false;
    // Endpoints are fixed for a shortcut. Avoid two Detour wall searches
    // per sample and never treat a failed clearance query as a narrow lane.
    const float cap = bestEffort ? std::min(wallClearance(a), wallClearance(b)) : margin;
    if (cap < 0.f)
      return false;
    int samples = std::max(1, int(std::ceil(distance(a, b) / 0.3f)));
    for (int i = 0; i <= samples; ++i) {
      float t = float(i) / samples;
      Position p{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                 a.z + (b.z - a.z) * t};
      if (bestEffort && !snapToGround(p))
        return false;
      const float have = wallClearance(p, margin + 0.2f);
      if (!bestEffort && have + 0.1f < required(p))
        return false;
      if (bestEffort) {
        const float local = std::min(required(p), cap);
        if (have + 0.12f < local)
          return false;
      }
    }
    return true;
  };
  // Offsetting a convex corner can leave a chord inside the desired margin.
  // Refine that chord on the mesh and project its midpoint outwards as well.
  for (int pass = 0; pass < 6; ++pass) {
    std::vector<Position> refined{dense.front()};
    bool changed = false;
    for (size_t i = 1; i < dense.size(); ++i) {
      auto a = dense[i - 1], b = dense[i];
      if (!clear(a, b)) {
        if (!walkableSegment(a, b))
          return false;
        Position mid{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f,
                     (a.z + b.z) * 0.5f};
        snapToGround(mid);
        if (!adjust(mid))
          return false;
        refined.push_back(mid);
        changed = true;
      }
      refined.push_back(b);
    }
    if (refined.size() > 16384)
      return false;
    dense = std::move(refined);
    if (!changed)
      break;
  }
  // Keep only shortcuts whose whole segment fits; never smooth across a wall.
  std::vector<Position> output{dense.front()};
  for (size_t i = 0; i + 1 < dense.size();) {
    size_t next = std::min(i + 24, dense.size() - 1);
    while (!clear(dense[i], dense[next])) {
      if (next == i + 1) {
        if (!(bestEffort && walkableSegment(dense[i], dense[next])))
          return false;
        break;
      }
      --next;
    }
    if (distance(output.back(), dense[next]) > 0.02f)
      output.push_back(dense[next]);
    i = next;
  }
  points = std::move(output);
  return true;
}

bool Navigation::nearestPoly(Position point, float horizontalYards,
                             float verticalYards, Position &snapped,
                             float &distanceOut, unsigned short &flags,
                             unsigned char &area) {
  snapped = {};
  distanceOut = 1e9f;
  flags = 0;
  area = 0;
  if (!query_ || !valid(point))
    return false;
  auto a = toNav(point);
  const float ext[3] = {horizontalYards, verticalYards, horizontalYards};
  dtQueryFilter filter;
  applyQueryFilter(filter);
  dtPolyRef ref = 0;
  float nearest[3]{};
  if (dtStatusFailed(query_->findNearestPoly(a.data(), ext, &filter, &ref,
                                            nearest)) ||
      !ref)
    return false;
  snapped = toWorld(nearest);
  distanceOut = distance(point, snapped);
  mesh_->getPolyFlags(ref, &flags);
  mesh_->getPolyArea(ref, &area);
  return true;
}

bool Navigation::snapNear(Position point, float horizontalYards,
                          float verticalYards, Position &out) {
  float dist = 0;
  unsigned short flags = 0;
  unsigned char area = 0;
  if (!nearestPoly(point, horizontalYards, verticalYards, out, dist, flags,
                   area))
    return false;
  return std::hypot(out.x - point.x, out.y - point.y) <= horizontalYards + 0.05f &&
         std::fabs(out.z - point.z) <= verticalYards + 0.05f;
}

bool Navigation::connected(Position a, Position b) {
  auto planned = route(a, b);
  return planned.complete && !planned.partial;
}
