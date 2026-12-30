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
#include "DetourNavMesh.h"
#include "DetourNavMeshQuery.h"
#include <array>
#include <filesystem>
#include <string>
#include <vector>

struct Position {
  float x = 0, y = 0, z = 0;
};
struct RouteResult {
  bool complete = false;
  bool partial = false;
  std::string message;
  std::vector<Position> points;
  float distance = 0;
  float startSnap = 0, endSnap = 0;
  Position requestedStart{};
  Position requestedGoal{};
  Position pathEnd{};
  float straightDistance = 0;
  float endToGoal = 0;
  int vertexCount = 0;
  int tilesLoaded = 0;
  int tilesNeeded = 0;
  int tilesLoadedAlongCorridor = 0;
  float corridorMargin = 0;
  std::string clamps;
  std::string clearanceTier;
  int waterLegs = 0;
  float waterYards = 0;
  bool goalUnderwater = false;
  std::string partialReason;
  int fenceCrossingsFound = 0;
  int fenceCrossingsAvoided = 0;
  int mobsAvoided = 0;
  float mobDetourYards = 0;
};
struct MobThreat {
  uint64_t guid = 0;
  Position position{};
  float radius = 20.f;
  int level = 0;
};
class VmapCollision;
class Navigation {
public:
  Navigation() = default;
  ~Navigation();
  Navigation(const Navigation &) = delete;
  Navigation &operator=(const Navigation &) = delete;
  bool load(const std::filesystem::path &directory, std::string &error,
            int mapId = 631,
            const std::filesystem::path &fallback = {});
  const std::string &datasetNote() const { return datasetNote_; }
  bool prepare(Position around, float radiusYards = 800.f);
  bool prepareCorridor(Position start, Position end, float marginYards = 800.f);
  bool prepareBox(float minX, float maxX, float minY, float maxY);
  void resetCorridorKeep();
  void countTilesInBox(float minX, float maxX, float minY, float maxY,
                       int &needed, int &loaded) const;
  RouteResult route(Position start, Position end);
  bool pick(float x, float y, float z, Position &out);
  bool onGround(Position point);
  bool snapDestination(float x, float y, float z, Position &out);
  bool snapHarvestGoal(float x, float y, float z, Position &out,
                       std::string *why = nullptr);
  bool waterAt(Position point) const;
  unsigned char areaAt(Position point) const;
  bool snapNear(Position point, float horizontalYards, float verticalYards,
                Position &out);
  bool nearestPoly(Position point, float horizontalYards, float verticalYards,
                   Position &snapped, float &distance, unsigned short &flags,
                   unsigned char &area);
  bool connected(Position a, Position b);
  static constexpr float wallMargin = 1.25f;
  static constexpr float outdoorWallMargin = 0.6f;
  float wallClearance(Position point, float radius = 3.0f) const;
  bool walkableSegment(Position start, Position end, float margin = 0) const;
  void setVmaps(VmapCollision *vmaps) { vmaps_ = vmaps; }
  void setMobThreats(const std::vector<MobThreat> &mobs, bool enabled);
  void markBlocked(Position at, float radiusYards, uint64_t untilMs);
  void expireBlocked(uint64_t now);
  bool outdoor() const;
  int tileCount() const { return tiles_; }
  int indexedTileCount() const { return int(index_.size()); }
  int polygonCount() const { return polygons_; }
  int mapId() const { return mapId_; }
  bool lazy() const { return lazy_; }
  const dtNavMesh *mesh() const { return mesh_; }
  static std::array<float, 3> toNav(Position p) { return {p.y, p.z, p.x}; }
  static Position toWorld(const float *p) { return {p[2], p[0], p[1]}; }

private:
  struct TileIndex {
    std::filesystem::path path;
    int x = 0, y = 0, layer = 0;
    float bmin[3]{}, bmax[3]{};
    bool loaded = false;
    int polygons = 0;
    dtTileRef ref = 0;
  };
  dtNavMesh *mesh_ = nullptr;
  dtNavMeshQuery *query_ = nullptr;
  int tiles_ = 0, polygons_ = 0, mapId_ = 631;
  bool lazy_ = false;
  std::filesystem::path directory_;
  std::string datasetNote_;
  std::vector<TileIndex> index_;
  float keepMinX_ = 0, keepMaxX_ = 0, keepMinY_ = 0, keepMaxY_ = 0;
  float playerMinX_ = 0, playerMaxX_ = 0, playerMinY_ = 0, playerMaxY_ = 0;
  float corridorMinX_ = 0, corridorMaxX_ = 0, corridorMinY_ = 0,
        corridorMaxY_ = 0;
  bool havePlayerKeep_ = false, haveCorridorKeep_ = false;
  VmapCollision *vmaps_ = nullptr;
  bool fencePass_ = false;
  bool mobPass_ = false;
  bool mobAvoid_ = false;
  std::vector<MobThreat> mobs_;
  struct BlockedPoly {
    dtPolyRef ref = 0;
    unsigned short flags = 0;
    uint64_t untilMs = 0;
  };
  std::vector<BlockedPoly> blocked_;
  static constexpr unsigned short kBlockedFlag = 0x8000;
  // TrinityCore 3.3.5 mmap areas/flags, shared by generator v5 and v15:
  // GROUND=11/0x01, GROUND_STEEP=10/0x02, WATER=9/0x04, MAGMA_SLIME=8/0x08.
  static constexpr unsigned char kAreaGround = 11;
  static constexpr unsigned char kAreaSteep = 10;
  static constexpr unsigned char kAreaWater = 9;
  static constexpr unsigned char kAreaMagma = 8;
  static constexpr unsigned short kFlagGround = 0x01;
  static constexpr unsigned short kFlagSteep = 0x02;
  static constexpr unsigned short kFlagWater = 0x04;
  static constexpr unsigned short kFlagMagma = 0x08;
  static constexpr float kWaterAreaCost = 2.5f;
  static constexpr float kHarvestSnapYards = 5.0f;
  static constexpr float kUnderwaterDepth = 2.0f;
  // Temporary area used while replanning around a vmap fence. Cost is high,
  // but the poly stays passable so a real gate can still be crossed.
  static constexpr unsigned char kAreaFence = 15;
  static constexpr float kFenceAreaCost = 28.0f;
  static constexpr float kFenceDetourLimit = 3.0f;
  static constexpr unsigned char kAreaMob = 16;
  static constexpr float kMobAreaCost = 18.0f;
  void applyQueryFilter(dtQueryFilter &filter) const;
  bool segmentCrossesLowObstacle(Position a, Position b) const;
  int countFenceCrossings(const std::vector<Position> &points) const;
  void collectFencePolys(const std::vector<Position> &points,
                         std::vector<dtPolyRef> &refs) const;
  void avoidFenceCrossings(Position start, Position end, RouteResult &route);
  void avoidMobs(Position start, Position end, RouteResult &route);
  void clear();
  bool loadIndexedTile(TileIndex &tile, std::string &error);
  bool loadWorldBox(float minX, float maxX, float minY, float maxY);
  void trimLoadedTiles();
  bool ground(Position point, dtPolyRef &ref, Position &snapped) const;
  bool offsetRoute(std::vector<Position> &points, float margin,
                   bool bestEffort = false) const;
  void refreshKeepBox();
  bool snapToGround(Position &p) const;
  float groundVerticalLimit() const;
  bool heightAt(float x, float y, float z, float &height) const;
};
