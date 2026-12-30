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
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

struct VmapHit {
  bool hit = false;
  bool jumpable = false;
  float distance = 0;
  float obstacleTop = 0;
  Position point{};
  std::string model;
};

class VmapCollision {
public:
  bool load(const std::filesystem::path &directory, int mapId, std::string &error);
  void clear();
  bool loaded() const { return loaded_; }
  const std::string &status() const { return status_; }
  int loadedTiles() const { return int(tiles_.size()); }
  void prepare(Position around);
  bool covered(Position point) const;
  VmapHit raycast(Position from, Position to) const;
  bool segmentClear(Position from, Position to, float waistYards = 1.05f) const;
  const VmapHit &lastHit() const { return lastHit_; }
  void rememberHit(const VmapHit &hit) { lastHit_ = hit; }

  static constexpr float kKneeYards = 0.45f;
  static constexpr float kWaistYards = 1.05f;
  static constexpr float kJumpClearYards = 1.85f;

private:
  struct Tri {
    float v[3][3]{};
    float bmin[3]{}, bmax[3]{};
  };
  struct Branch {
    float bmin[3], bmax[3];
    unsigned begin, end, left = 0, right = 0;
  };
  struct Model {
    std::vector<Branch> index;
    std::string name;
    std::vector<Tri> tris;
  };
  struct Spawn {
    uint32_t flags = 0;
    uint32_t id = 0;
    float pos[3]{}, rot[3]{}, scale = 1;
    float bmin[3]{}, bmax[3]{};
    float axis[3][3]{};
    bool hasBound = false;
    std::string name;
  };
  struct Tile {
    bool complete = false;
    uint64_t touched = 0;
    std::vector<Branch> index;
    std::vector<Spawn> spawns;
  };

  std::filesystem::path dir_;
  uint64_t generation_ = 0;
  int activeX_ = -1, activeY_ = -1;
  int mapId_ = 0;
  bool loaded_ = false;
  std::string status_ = "VMaps not loaded.";
  std::unordered_map<uint64_t, Tile> tiles_;
  std::unordered_map<std::string, Model> models_;
  VmapHit lastHit_{};

  static uint64_t tileKey(int x, int y) {
    return (uint64_t(uint32_t(x)) << 32) | uint32_t(y);
  }
  bool loadTile(int tx, int ty);
  bool loadModel(const std::string &name, Model &out, std::string &error);
  bool raycastInternal(const float origin[3], const float dir[3], float maxDist,
                       VmapHit &hit) const;
};
