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
