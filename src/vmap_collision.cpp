#include "vmap_collision.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

namespace {
constexpr float kGrid = 533.33333333f;
constexpr float kMapHalf = 32.0f * kGrid;
constexpr uint32_t kModM2 = 1;
constexpr uint32_t kModHasBound = 1u << 2;

struct Reader {
  std::ifstream in;
  bool ok = true;
  explicit Reader(const std::filesystem::path &p)
      : in(p, std::ios::binary) {
    ok = bool(in);
  }
  template <typename T> bool read(T &v) {
    in.read(reinterpret_cast<char *>(&v), sizeof(T));
    ok = ok && bool(in);
    return ok;
  }
  bool readBytes(void *dst, size_t n) {
    in.read(reinterpret_cast<char *>(dst), std::streamsize(n));
    ok = ok && bool(in);
    return ok;
  }
  bool skip(size_t n) {
    in.seekg(std::streamoff(n), std::ios::cur);
    ok = ok && bool(in);
    return ok;
  }
  bool magic() {
    char buf[8]{};
    if (!readBytes(buf, 8))
      return false;
    return std::memcmp(buf, "VMAP_4.", 7) == 0;
  }
  bool chunk(const char *want, size_t n) {
    char buf[8]{};
    if (n > sizeof(buf) || !readBytes(buf, n))
      return false;
    return std::memcmp(buf, want, n) == 0;
  }
};

void toInternal(Position p, float out[3]) {
  out[0] = kMapHalf - p.x;
  out[1] = kMapHalf - p.y;
  out[2] = p.z;
}
Position toWorld(const float p[3]) { return {kMapHalf - p[0], kMapHalf - p[1], p[2]}; }

void worldToTile(float x, float y, int &tx, int &ty) {
  int gx = int(32.0f - x / kGrid);
  int gy = int(32.0f - y / kGrid);
  gx = std::clamp(gx, 0, 63);
  gy = std::clamp(gy, 0, 63);
  tx = 63 - gx;
  ty = 63 - gy;
}

bool readBih(Reader &r) {
  float bound[6];
  uint32_t treeSize = 0, count = 0;
  if (!r.readBytes(bound, sizeof(bound)) || !r.read(treeSize) || treeSize > 20000000)
    return false;
  if (!r.skip(size_t(treeSize) * 4) || !r.read(count) || count > 20000000)
    return false;
  return r.skip(size_t(count) * 4);
}

bool readSpawn(Reader &r, uint32_t &flags, uint16_t &adt, uint32_t &id, float pos[3],
               float rot[3], float &scale, float bmin[3], float bmax[3],
               bool &hasBound, std::string &name) {
  if (!r.read(flags) || !r.read(adt) || !r.read(id) || !r.readBytes(pos, 12) ||
      !r.readBytes(rot, 12) || !r.read(scale))
    return false;
  hasBound = (flags & kModHasBound) != 0;
  if (hasBound && (!r.readBytes(bmin, 12) || !r.readBytes(bmax, 12)))
    return false;
  uint32_t nameLen = 0;
  if (!r.read(nameLen) || nameLen == 0 || nameLen > 500)
    return false;
  name.assign(nameLen, '\0');
  return r.readBytes(name.data(), nameLen);
}

void rotateEulerZYX(const float rotDeg[3], const float in[3], float out[3]) {
  const float yaw = rotDeg[1] * 0.01745329252f;
  const float pitch = rotDeg[0] * 0.01745329252f;
  const float roll = rotDeg[2] * 0.01745329252f;
  const float cy = std::cos(yaw), sy = std::sin(yaw);
  const float cp = std::cos(pitch), sp = std::sin(pitch);
  const float cr = std::cos(roll), sr = std::sin(roll);
  // G3D fromEulerAnglesZYX(yaw, pitch, roll) = Rz * Ry * Rx
  const float x1 = in[0];
  const float y1 = cr * in[1] - sr * in[2];
  const float z1 = sr * in[1] + cr * in[2];
  const float x2 = cp * x1 + sp * z1;
  const float y2 = y1;
  const float z2 = -sp * x1 + cp * z1;
  out[0] = cy * x2 - sy * y2;
  out[1] = sy * x2 + cy * y2;
  out[2] = z2;
}

bool rayAabb(const float o[3], const float inv[3], const float bmin[3],
             const float bmax[3], float maxDist) {
  float tmin = 0.f, tmax = maxDist;
  for (int i = 0; i < 3; ++i) {
    float t1 = (bmin[i] - o[i]) * inv[i];
    float t2 = (bmax[i] - o[i]) * inv[i];
    if (t1 > t2)
      std::swap(t1, t2);
    tmin = std::max(tmin, t1);
    tmax = std::min(tmax, t2);
    if (tmin > tmax)
      return false;
  }
  return true;
}

bool rayTri(const float o[3], const float d[3], const float v[3][3], float &tHit) {
  const float e1[3] = {v[1][0] - v[0][0], v[1][1] - v[0][1], v[1][2] - v[0][2]};
  const float e2[3] = {v[2][0] - v[0][0], v[2][1] - v[0][1], v[2][2] - v[0][2]};
  const float p[3] = {d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2],
                      d[0] * e2[1] - d[1] * e2[0]};
  const float det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2];
  if (std::fabs(det) < 1e-7f)
    return false;
  const float inv = 1.f / det;
  const float s[3] = {o[0] - v[0][0], o[1] - v[0][1], o[2] - v[0][2]};
  const float u = inv * (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]);
  if (u < 0.f || u > 1.f)
    return false;
  const float q[3] = {s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2],
                      s[0] * e1[1] - s[1] * e1[0]};
  const float vv = inv * (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]);
  if (vv < 0.f || u + vv > 1.f)
    return false;
  const float t = inv * (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]);
  if (t <= 0.02f || t >= tHit)
    return false;
  tHit = t;
  return true;
}

std::filesystem::path tilePath(const std::filesystem::path &dir, int mapId, int tx,
                               int ty, bool swapped) {
  char name[64];
  if (swapped)
    std::snprintf(name, sizeof(name), "%03d_%02d_%02d.vmtile", mapId, ty, tx);
  else
    std::snprintf(name, sizeof(name), "%03d_%02d_%02d.vmtile", mapId, tx, ty);
  return dir / name;
}
} // namespace

void VmapCollision::clear() {
  dir_.clear();
  mapId_ = 0;
  loaded_ = false;
  status_ = "VMaps not loaded.";
  tiles_.clear();
  models_.clear();
  lastHit_ = {};
}

bool VmapCollision::load(const std::filesystem::path &directory, int mapId,
                         std::string &error) {
  clear();
  error.clear();
  dir_ = directory;
  mapId_ = mapId;
  char tree[32];
  std::snprintf(tree, sizeof(tree), "%03d.vmtree", mapId);
  if (!std::filesystem::exists(dir_ / tree)) {
    status_ = "VMaps missing. Fences and doodads are not detected. Put TrinityCore "
              "3.3.5a vmaps in data/vmaps or vmaps.";
    error = status_;
    return false;
  }
  loaded_ = true;
  status_ = "VMaps loaded for map " + std::to_string(mapId) + ".";
  return true;
}

bool VmapCollision::loadModel(const std::string &name, Model &out,
                              std::string &error) {
  std::string file = name;
  for (char &c : file)
    if (c == '\\')
      c = '/';
  auto path = dir_ / (file + ".vmo");
  if (!std::filesystem::exists(path))
    path = dir_ / (name + ".vmo");
  Reader r(path);
  if (!r.ok || !r.magic() || !r.chunk("WMOD", 4)) {
    error = "Could not read vmap model " + name;
    return false;
  }
  uint32_t chunkSize = 0, root = 0;
  if (!r.read(chunkSize) || !r.read(root))
    return false;
  char peek[4]{};
  if (!r.readBytes(peek, 4))
    return false;
  if (std::memcmp(peek, "GMOD", 4) != 0)
    return true;
  uint32_t groups = 0;
  if (!r.read(groups) || groups > 4096)
    return false;
  out.name = name;
  for (uint32_t g = 0; g < groups; ++g) {
    float bound[6];
    uint32_t mogp = 0, wmo = 0, vertCount = 0, chunk = 0;
    if (!r.readBytes(bound, sizeof(bound)) || !r.read(mogp) || !r.read(wmo) ||
        !r.chunk("VERT", 4) || !r.read(chunk) || !r.read(vertCount) ||
        vertCount > 2000000)
      return false;
    if (!vertCount)
      continue;
    std::vector<float> verts(vertCount * 3);
    if (!r.readBytes(verts.data(), verts.size() * 4) || !r.chunk("TRIM", 4) ||
        !r.read(chunk) || !r.read(vertCount))
      return false;
    uint32_t triCount = vertCount;
    if (triCount > 2000000)
      return false;
    std::vector<uint32_t> idx(triCount * 3);
    if (!r.readBytes(idx.data(), idx.size() * 4) || !r.chunk("MBIH", 4) ||
        !readBih(r) || !r.chunk("LIQU", 4) || !r.read(chunk))
      return false;
    if (chunk > 0 && !r.skip(chunk))
      return false;
    for (uint32_t t = 0; t < triCount; ++t) {
      Tri tri;
      for (int k = 0; k < 3; ++k) {
        uint32_t vi = idx[t * 3 + k];
        if (vi * 3 + 2 >= verts.size())
          return false;
        tri.v[k][0] = verts[vi * 3];
        tri.v[k][1] = verts[vi * 3 + 1];
        tri.v[k][2] = verts[vi * 3 + 2];
      }
      out.tris.push_back(tri);
    }
  }
  if (!r.chunk("GBIH", 4) || !readBih(r))
    return groups == 0;
  return true;
}

bool VmapCollision::loadTile(int tx, int ty) {
  const uint64_t key = tileKey(tx, ty);
  if (tiles_.count(key))
    return true;
  auto path = tilePath(dir_, mapId_, tx, ty, true);
  if (!std::filesystem::exists(path))
    path = tilePath(dir_, mapId_, tx, ty, false);
  Tile tile;
  if (!std::filesystem::exists(path)) {
    tiles_.emplace(key, std::move(tile));
    return true;
  }
  Reader r(path);
  uint32_t count = 0;
  if (!r.ok || !r.magic() || !r.read(count) || count > 200000)
    return false;
  for (uint32_t i = 0; i < count; ++i) {
    Spawn spawn;
    uint16_t adt = 0;
    if (!readSpawn(r, spawn.flags, adt, spawn.id, spawn.pos, spawn.rot, spawn.scale,
                   spawn.bmin, spawn.bmax, spawn.hasBound, spawn.name))
      return false;
    uint32_t node = 0;
    if (!r.read(node))
      return false;
    if (!models_.count(spawn.name)) {
      Model model;
      std::string error;
      if (loadModel(spawn.name, model, error))
      models_.emplace(spawn.name, std::move(model));
    }
    tile.spawns.push_back(std::move(spawn));
  }
  tiles_.emplace(key, std::move(tile));
  return true;
}

void VmapCollision::prepare(Position around) {
  if (!loaded_)
    return;
  int tx = 0, ty = 0;
  worldToTile(around.x, around.y, tx, ty);
  for (int dx = -1; dx <= 1; ++dx)
    for (int dy = -1; dy <= 1; ++dy) {
      int x = tx + dx, y = ty + dy;
      if (x >= 0 && x < 64 && y >= 0 && y < 64)
        loadTile(x, y);
    }
}

bool VmapCollision::raycastInternal(const float origin[3], const float dir[3],
                                    float maxDist, VmapHit &hit) const {
  float inv[3] = {dir[0] != 0 ? 1.f / dir[0] : 1e12f,
                  dir[1] != 0 ? 1.f / dir[1] : 1e12f,
                  dir[2] != 0 ? 1.f / dir[2] : 1e12f};
  float best = maxDist;
  bool any = false;
  std::string modelName;
  float hitPoint[3]{};
  for (const auto &tile : tiles_) {
    for (const auto &spawn : tile.second.spawns) {
      auto found = models_.find(spawn.name);
      if (found == models_.end())
        continue;
      if (spawn.hasBound &&
          !rayAabb(origin, inv, spawn.bmin, spawn.bmax, best))
        continue;
      for (const auto &src : found->second.tris) {
        float worldV[3][3];
        float bmin[3] = {1e9f, 1e9f, 1e9f}, bmax[3] = {-1e9f, -1e9f, -1e9f};
        for (int k = 0; k < 3; ++k) {
          float scaled[3] = {src.v[k][0] * spawn.scale, src.v[k][1] * spawn.scale,
                             src.v[k][2] * spawn.scale};
          float rotated[3];
          rotateEulerZYX(spawn.rot, scaled, rotated);
          for (int a = 0; a < 3; ++a) {
            worldV[k][a] = rotated[a] + spawn.pos[a];
            bmin[a] = std::min(bmin[a], worldV[k][a]);
            bmax[a] = std::max(bmax[a], worldV[k][a]);
          }
        }
        if (!rayAabb(origin, inv, bmin, bmax, best))
          continue;
        float t = best;
        if (rayTri(origin, dir, worldV, t)) {
          best = t;
          any = true;
          modelName = spawn.name;
          hitPoint[0] = origin[0] + dir[0] * t;
          hitPoint[1] = origin[1] + dir[1] * t;
          hitPoint[2] = origin[2] + dir[2] * t;
        }
      }
    }
  }
  if (!any)
    return false;
  hit.hit = true;
  hit.distance = best;
  hit.point = toWorld(hitPoint);
  hit.model = modelName;
  hit.obstacleTop = hit.point.z;
  return true;
}

VmapHit VmapCollision::raycast(Position from, Position to) const {
  VmapHit hit;
  if (!loaded_)
    return hit;
  float a[3], b[3];
  toInternal(from, a);
  toInternal(to, b);
  float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
  float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
  if (len < 1e-4f)
    return hit;
  d[0] /= len;
  d[1] /= len;
  d[2] /= len;
  raycastInternal(a, d, len, hit);
  return hit;
}

bool VmapCollision::segmentClear(Position from, Position to,
                                 float waistYards) const {
  if (!loaded_)
    return true;
  Position a = from, b = to;
  a.z += waistYards;
  b.z += waistYards;
  return !raycast(a, b).hit;
}
