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
// TrinityCore 3.3.5 mapextractor, MAPS version 10. Terrain is a height
// surface, not solid geometry: a hole must not be treated as a floor.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace spatial {
struct TerrainSample {
  bool known = false, hole = false, liquid = false;
  float z = 0, water = 0;
  bool hasFlightSurface() const { return known && (!hole || liquid); }
  float flightSurface() const { return liquid ? (hole ? water : std::max(z, water)) : z; }
};
enum class TileStatus { Disabled, Missing, Invalid, Loading, Ready, Unknown };

class TerrainTile {
  std::vector<float> heights_, levels_;
  float base_ = 0, level_ = 0;
  int left_ = 0, top_ = 0, width_ = 0, rows_ = 0;
  std::array<uint16_t, 256> holes_{};
  std::array<uint8_t, 256> wet_{};

  struct Reader {
    const std::vector<uint8_t> &bytes;
    uint16_t u16(size_t i) const {
      return uint16_t(bytes[i] | unsigned(bytes[i+1]) << 8);
    }
    uint32_t u32(size_t i) const {
      return u16(i) | uint32_t(u16(i+2)) << 16;
    }
    float real(size_t i) const {
      float value;
      uint32_t bits = u32(i);
      static_assert(sizeof(bits) == sizeof(value), "32-bit floats required");
      std::memcpy(&value, &bits, sizeof(bits));
      return value;
    }
    bool tag(size_t i, const char *s) const {
      return std::memcmp(bytes.data() + i, s, 4) == 0;
    }
  };

  bool read(const std::vector<uint8_t> &bytes) {
    Reader r{bytes};
    if (bytes.size() < 44 || !r.tag(0,"MAPS") || r.u32(4) != 10)
      return false;
    size_t end = 44;
    for (size_t i = 12; i <= 36; i += 8) {
      const size_t offset = r.u32(i), n = r.u32(i+4);
      if (!offset && !n) continue;
      if (offset < end || !n || offset > bytes.size() || n > bytes.size() - offset)
        return false;
      end = offset + n;
    }
    const size_t h = r.u32(20), length = r.u32(24);
    if (length < 16 || !r.tag(h, "MHGT")) return false;
    const auto flags = r.u32(h+4);
    const auto encoding = flags & 7;
    if (flags > 15 || (encoding != 0 && encoding != 1 && encoding != 2 && encoding != 4))
      return false;
    base_ = r.real(h+8);
    float high = r.real(h+12);
    if (!std::isfinite(base_) || !std::isfinite(high) || high < base_)
      return false;
    const size_t stride = encoding == 4 ? 1 : encoding == 2 ? 2 : 4;
    constexpr size_t count = 129*129 + 128*128;
    const size_t minimum = 16 + (encoding == 1 ? 0 : count*stride) +
                           ((flags & 8) ? 36 : 0);
    if (length < minimum) return false;
    if (encoding != 1) {
      heights_.resize(count);
      const float scale = (high - base_) / (stride == 1 ? 255.f : 65535.f);
      size_t ptr = h+16;
      for (float &z : heights_) {
        z = stride == 4 ? r.real(ptr) :
            base_ + (stride == 1 ? bytes[ptr] : r.u16(ptr))*scale;
        if (!std::isfinite(z)) return false;
        ptr += stride;
      }
    }
    if (const size_t holes = r.u32(36)) {
      if (r.u32(40) != 512) return false;
      for (size_t i = 0; i < holes_.size(); ++i)
        holes_[i] = r.u16(holes + i*2);
    }
    if (const size_t offset = r.u32(28)) {
      const size_t size = r.u32(32);
      if (size < 16 || !r.tag(offset, "MLIQ")) return false;
      const unsigned mode = bytes[offset+4];
      if (mode > 3) return false;
      left_ = bytes[offset+8]; top_ = bytes[offset+9];
      width_ = bytes[offset+10]; rows_ = bytes[offset+11];
      level_ = r.real(offset+12);
      if (left_+width_ > 129 || top_+rows_ > 129 || !width_ || !rows_ ||
          !std::isfinite(level_)) return false;
      size_t start = offset + 16;
      if (mode & 1) {
        wet_.fill(bytes[offset+5]);
      } else {
        if (size < 16+768) return false;
        // First 256 uint16 liquid entries, then 256 uint8 type masks.
        std::copy_n(bytes.data()+start+512, 256, wet_.begin());
        start += 768;
      }
      if (!(mode & 2)) {
        const size_t total = width_*rows_;
        if (size < start-offset+total*4) return false;
        levels_.reserve(total);
        for (size_t i = 0; i < total; ++i) {
          const float z = r.real(start+4*i);
          if (!std::isfinite(z)) return false;
          levels_.push_back(z);
        }
      }
    }
    return true;
  }

public:
  static std::shared_ptr<const TerrainTile> decode(const std::vector<uint8_t> &bytes) {
    auto tile = std::make_shared<TerrainTile>();
    if (!tile->read(bytes)) return {};
    return tile;
  }
  // Row increases south (-world X), column east (-world Y). V9 is
  // the corner lattice. V8 stores one center vertex per square.
  TerrainSample at(double row, double col) const {
    if (!(row >= 0 && row < 128 && col >= 0 && col < 128)) return {};
    const int i = int(row), j = int(col), cell = i/8*16 + j/8;
    TerrainSample s;
    s.known = true;
    s.hole = (holes_[cell] & (1u << (4*((i%8)/2) + (j%8)/2))) != 0;
    s.z = base_;
    if (!heights_.empty()) {
      const int index = i*129+j;
      const float x = float(row-i), y = float(col-j);
      const float mid = heights_[129*129 + i*128+j];
      // Barycentric weights of the center and two bordering corners.
      const float wx = std::abs(2*x-1), wy = std::abs(2*y-1);
      if (wx >= wy) {
        int k = index + (x >= .5f ? 129 : 0);
        const float w = y-.5f*(1-wx);
        s.z = (1-wx)*mid + (wx-w)*heights_[k] + w*heights_[k+1];
      } else {
        int k = index + (y >= .5f ? 1 : 0);
        const float w = x-.5f*(1-wy);
        s.z = (1-wy)*mid + (wy-w)*heights_[k] + w*heights_[k+129];
      }
    }
    const int u = j-left_, v = i-top_;
    if (wet_[cell] && u >= 0 && u < width_ && v >= 0 && v < rows_) {
      s.water = levels_.empty() ? level_ : levels_[v*width_+u];
      s.liquid = s.hole || s.water >= s.z;
    }
    return s;
  }
};

class Terrain {
  struct Entry {
    TileStatus state = TileStatus::Loading;
    std::shared_ptr<const TerrainTile> tile;
    uint64_t use = 0;
  };
  static constexpr size_t capacity = 32;
  mutable std::mutex mutex_;
  std::condition_variable wake_;
  std::filesystem::path directory_;
  int map_ = -1;
  bool quitting_ = false;
  uint64_t generation_ = 0;
  mutable uint64_t clock_ = 0;
  mutable std::unordered_map<int, Entry> entries_;
  std::deque<int> queue_;
  std::thread worker_;

  static int locate(float x, float y, double &row, double &col) {
    const double gx = 32. - double(x)*(3./1600.);
    const double gy = 32. - double(y)*(3./1600.);
    if (!(gx >= 0 && gx < 64 && gy >= 0 && gy < 64)) return -1;
    row = (gx-int(gx))*128;
    col = (gy-int(gy))*128;
    return int(gx)*64 + int(gy);
  }
  static Entry load(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return {TileStatus::Missing, {}};
    const auto size = file.tellg();
    if (size < 44 || size > 1024*1024) return {TileStatus::Invalid, {}};
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (!file.seekg(0).read(reinterpret_cast<char *>(bytes.data()), size))
      return {TileStatus::Invalid, {}};
    auto tile = TerrainTile::decode(bytes);
    return {tile ? TileStatus::Ready : TileStatus::Invalid, std::move(tile)};
  }
  void run() {
    std::unique_lock<std::mutex> lock(mutex_);
    for (;;) {
      wake_.wait(lock, [&]{ return quitting_ || !queue_.empty(); });
      if (quitting_) return;
      const auto generation = generation_;
      const int key = queue_.front();
      queue_.pop_front();
      char name[40];
      std::snprintf(name, sizeof(name), "%03d%02d%02d.map", map_, key/64, key%64);
      auto dir = directory_;
      lock.unlock();
      Entry item;
      try {
        item = load(dir / name);
      } catch (const std::exception &) {
        item.state = TileStatus::Invalid;
      }
      lock.lock();
      if (generation != generation_) continue;
      item.use = ++clock_;
      entries_[key] = std::move(item);
    }
  }
  void request(int key) {
    auto found = entries_.find(key);
    if (found != entries_.end()) {
      found->second.use = ++clock_;
      return;
    }
    if (entries_.size() >= capacity) {
      auto victim = entries_.end();
      for (auto it = entries_.begin(); it != entries_.end(); ++it) {
        if (it->second.state == TileStatus::Loading) continue;
        if (victim == entries_.end() || it->second.use < victim->second.use)
          victim = it;
      }
      if (victim == entries_.end()) return;
      entries_.erase(victim);
    }
    entries_[key].use = ++clock_;
    queue_.push_back(key);
  }

public:
  Terrain() = default;
  Terrain(const Terrain &) = delete;
  Terrain &operator=(const Terrain &) = delete;
  ~Terrain() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      quitting_ = true;
    }
    wake_.notify_one();
    if (worker_.joinable()) worker_.join();
  }
  void configure(std::filesystem::path dir, int mapId) {
    std::error_code error;
    bool active = mapId >= 0 && !dir.empty() && std::filesystem::is_directory(dir, error);
    std::lock_guard<std::mutex> lock(mutex_);
    ++generation_;
    directory_ = std::move(dir);
    map_ = active ? mapId : -1;
    entries_.clear();
    queue_.clear();
    if (active && !worker_.joinable())
      worker_ = std::thread([this]{ run(); });
  }
  bool enabled() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return map_ >= 0;
  }
  void prewarm(float x, float y) {
    double row, col;
    const int key = locate(x,y,row,col);
    if (key < 0) return;
    std::lock_guard<std::mutex> lock(mutex_);
    if (map_ < 0) return;
    request(key);
    for (int i = key/64-1; i <= key/64+1; ++i)
      for (int j = key%64-1; j <= key%64+1; ++j)
        if (i >= 0 && i < 64 && j >= 0 && j < 64 && i*64+j != key)
          request(i*64+j);
    if (!queue_.empty()) wake_.notify_one();
  }
  TileStatus status(float x, float y) const {
    double row, col;
    const int key = locate(x,y,row,col);
    std::lock_guard<std::mutex> lock(mutex_);
    if (map_ < 0) return TileStatus::Disabled;
    auto pos = entries_.find(key);
    return pos == entries_.end() ? TileStatus::Unknown : pos->second.state;
  }
  TerrainSample sample(float x, float y) const {
    double row, col;
    const int key = locate(x,y,row,col);
    if (key < 0) return {};
    std::shared_ptr<const TerrainTile> tile;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      auto pos = entries_.find(key);
      if (pos == entries_.end()) return {};
      pos->second.use = ++clock_;
      tile = pos->second.tile;
    }
    return tile ? tile->at(row,col) : TerrainSample{};
  }
  TileStatus wait(float x, float y, int timeoutMs = 1500) {
    prewarm(x, y);
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(std::max(0, timeoutMs));
    for (;;) {
      const auto state = status(x, y);
      if (state != TileStatus::Loading && state != TileStatus::Unknown)
        return state;
      if (state == TileStatus::Unknown)
        prewarm(x, y);
      if (std::chrono::steady_clock::now() >= deadline)
        return status(x, y);
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }
};
} // namespace spatial
