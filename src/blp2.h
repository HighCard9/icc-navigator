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
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

struct BlpImage {
  int width = 0, height = 0;
  std::vector<unsigned char> rgba; // width * height * 4
};

inline uint32_t blpU32(const unsigned char *p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return v;
}

inline void blpRgb565(uint16_t c, int &r, int &g, int &b) {
  r = ((c >> 11) & 31) * 255 / 31;
  g = ((c >> 5) & 63) * 255 / 63;
  b = (c & 31) * 255 / 31;
}

inline void decodeDxtColorBlock(const unsigned char *block, bool dxt1,
                                unsigned char *out, int outStride) {
  const uint16_t c0 = uint16_t(block[0] | (block[1] << 8));
  const uint16_t c1 = uint16_t(block[2] | (block[3] << 8));
  int r[4], g[4], b[4], a[4] = {255, 255, 255, 255};
  blpRgb565(c0, r[0], g[0], b[0]);
  blpRgb565(c1, r[1], g[1], b[1]);
  if (!dxt1 || c0 > c1) {
    r[2] = (2 * r[0] + r[1]) / 3;
    g[2] = (2 * g[0] + g[1]) / 3;
    b[2] = (2 * b[0] + b[1]) / 3;
    r[3] = (r[0] + 2 * r[1]) / 3;
    g[3] = (g[0] + 2 * g[1]) / 3;
    b[3] = (b[0] + 2 * b[1]) / 3;
  } else {
    r[2] = (r[0] + r[1]) / 2;
    g[2] = (g[0] + g[1]) / 2;
    b[2] = (b[0] + b[1]) / 2;
    r[3] = g[3] = b[3] = 0;
    a[3] = 0;
  }
  uint32_t bits = uint32_t(block[4] | (block[5] << 8) | (block[6] << 16) |
                           (block[7] << 24));
  for (int y = 0; y < 4; ++y) {
    for (int x = 0; x < 4; ++x) {
      const int idx = int(bits & 3);
      bits >>= 2;
      unsigned char *p = out + y * outStride + x * 4;
      p[0] = (unsigned char)r[idx];
      p[1] = (unsigned char)g[idx];
      p[2] = (unsigned char)b[idx];
      p[3] = (unsigned char)a[idx];
    }
  }
}

inline void decodeDxt3Alpha(const unsigned char *block, unsigned char *out,
                            int outStride) {
  for (int i = 0; i < 16; ++i) {
    const int nibble = (block[i / 2] >> ((i & 1) * 4)) & 0xF;
    const int x = i & 3, y = i >> 2;
    out[y * outStride + x * 4 + 3] = (unsigned char)(nibble * 17);
  }
}

inline void decodeDxt5Alpha(const unsigned char *block, unsigned char *out,
                            int outStride) {
  int a[8];
  a[0] = block[0];
  a[1] = block[1];
  if (a[0] > a[1]) {
    for (int i = 1; i <= 6; ++i)
      a[i + 1] = ((7 - i) * a[0] + i * a[1]) / 7;
  } else {
    for (int i = 1; i <= 4; ++i)
      a[i + 1] = ((5 - i) * a[0] + i * a[1]) / 5;
    a[6] = 0;
    a[7] = 255;
  }
  uint64_t bits = 0;
  for (int i = 0; i < 6; ++i)
    bits |= uint64_t(block[2 + i]) << (8 * i);
  for (int i = 0; i < 16; ++i) {
    const int idx = int(bits & 7);
    bits >>= 3;
    const int x = i & 3, y = i >> 2;
    out[y * outStride + x * 4 + 3] = (unsigned char)a[idx];
  }
}

inline bool decodeBlp2(const unsigned char *data, size_t size, BlpImage &out,
                       std::string &error) {
  out = {};
  if (!data || size < 148) {
    error = "BLP2 header is truncated";
    return false;
  }
  if (std::memcmp(data, "BLP2", 4) != 0) {
    error = "Not a BLP2 file";
    return false;
  }
  const uint32_t type = blpU32(data + 4);
  const unsigned char encoding = data[8];
  const unsigned char alphaDepth = data[9];
  const unsigned char alphaEncoding = data[10];
  const uint32_t width = blpU32(data + 12);
  const uint32_t height = blpU32(data + 16);
  if (type != 1) {
    error = "JPEG BLP textures are not used by 3.3.5a world maps";
    return false;
  }
  if (width == 0 || height == 0 || width > 4096 || height > 4096) {
    error = "BLP2 dimensions are invalid";
    return false;
  }
  const uint32_t mipOffset = blpU32(data + 20);
  const uint32_t mipSize = blpU32(data + 84);
  if (mipOffset == 0 || mipOffset >= size) {
    error = "BLP2 mip 0 is missing";
    return false;
  }
  const unsigned char *mip = data + mipOffset;
  const size_t avail = size - mipOffset;
  const size_t pixels = size_t(width) * height;
  out.width = int(width);
  out.height = int(height);
  out.rgba.assign(pixels * 4, 255);

  if (encoding == 1) {
    if (size < 148 + 256 * 4) {
      error = "BLP2 palette is truncated";
      return false;
    }
    if (mipSize < pixels || avail < pixels) {
      error = "BLP2 palettized mip is truncated";
      return false;
    }
    const unsigned char *palette = data + 148;
    const size_t alphaBytes =
        alphaDepth == 0 ? 0
                        : (alphaDepth == 1 ? (pixels + 7) / 8
                                           : (alphaDepth == 4 ? (pixels + 1) / 2
                                                              : pixels));
    if (avail < pixels + alphaBytes) {
      error = "BLP2 palette alpha is truncated";
      return false;
    }
    for (size_t i = 0; i < pixels; ++i) {
      const unsigned char *p = palette + size_t(mip[i]) * 4;
      out.rgba[i * 4 + 0] = p[2];
      out.rgba[i * 4 + 1] = p[1];
      out.rgba[i * 4 + 2] = p[0];
      out.rgba[i * 4 + 3] = 255;
    }
    if (alphaDepth == 8) {
      for (size_t i = 0; i < pixels; ++i)
        out.rgba[i * 4 + 3] = mip[pixels + i];
    } else if (alphaDepth == 4) {
      for (size_t i = 0; i < pixels; ++i) {
        const unsigned char packed = mip[pixels + i / 2];
        const int nibble = (i & 1) ? (packed >> 4) : (packed & 0xF);
        out.rgba[i * 4 + 3] = (unsigned char)(nibble * 17);
      }
    } else if (alphaDepth == 1) {
      for (size_t i = 0; i < pixels; ++i) {
        const int bit = (mip[pixels + i / 8] >> (i & 7)) & 1;
        out.rgba[i * 4 + 3] = bit ? 255 : 0;
      }
    }
    return true;
  }

  if (encoding == 2) {
    const int blockBytes = alphaEncoding == 0 ? 8 : 16;
    const int blocksX = int((width + 3) / 4);
    const int blocksY = int((height + 3) / 4);
    const size_t need = size_t(blocksX) * blocksY * blockBytes;
    if (avail < need) {
      error = "BLP2 DXT mip is truncated";
      return false;
    }
    std::vector<unsigned char> tile(4 * 4 * 4);
    for (int by = 0; by < blocksY; ++by) {
      for (int bx = 0; bx < blocksX; ++bx) {
        const unsigned char *block =
            mip + (size_t(by) * blocksX + bx) * blockBytes;
        std::fill(tile.begin(), tile.end(), 255);
        if (alphaEncoding == 7) {
          decodeDxtColorBlock(block + 8, false, tile.data(), 16);
          decodeDxt5Alpha(block, tile.data(), 16);
        } else if (alphaEncoding == 1) {
          decodeDxtColorBlock(block + 8, false, tile.data(), 16);
          decodeDxt3Alpha(block, tile.data(), 16);
        } else {
          decodeDxtColorBlock(block, true, tile.data(), 16);
          if (alphaDepth == 0) {
            for (int i = 0; i < 16; ++i)
              tile[i * 4 + 3] = 255;
          }
        }
        for (int y = 0; y < 4; ++y) {
          const int py = by * 4 + y;
          if (py >= int(height))
            break;
          for (int x = 0; x < 4; ++x) {
            const int px = bx * 4 + x;
            if (px >= int(width))
              break;
            std::memcpy(&out.rgba[(size_t(py) * width + px) * 4],
                        &tile[(y * 4 + x) * 4], 4);
          }
        }
      }
    }
    return true;
  }

  if (encoding == 3) {
    if (avail < pixels * 4) {
      error = "BLP2 BGRA mip is truncated";
      return false;
    }
    for (size_t i = 0; i < pixels; ++i) {
      out.rgba[i * 4 + 0] = mip[i * 4 + 2];
      out.rgba[i * 4 + 1] = mip[i * 4 + 1];
      out.rgba[i * 4 + 2] = mip[i * 4 + 0];
      out.rgba[i * 4 + 3] = mip[i * 4 + 3];
    }
    return true;
  }

  error = "Unsupported BLP2 encoding";
  return false;
}

inline constexpr int kWorldMapTile = 256;
inline constexpr int kWorldMapCols = 4;
inline constexpr int kWorldMapRows = 3;
inline constexpr int kWorldMapWidth = 1002;
inline constexpr int kWorldMapHeight = 668;

inline bool stitchWorldMapTiles(const BlpImage tiles[12], BlpImage &out,
                                std::string &error) {
  const int rawW = kWorldMapCols * kWorldMapTile;
  const int rawH = kWorldMapRows * kWorldMapTile;
  std::vector<unsigned char> raw(size_t(rawW) * rawH * 4, 0);
  for (int i = 0; i < 12; ++i) {
    if (tiles[i].width != kWorldMapTile || tiles[i].height != kWorldMapTile ||
        tiles[i].rgba.size() != size_t(kWorldMapTile) * kWorldMapTile * 4) {
      error = "World map tile is not 256x256";
      return false;
    }
    const int col = i % kWorldMapCols;
    const int row = i / kWorldMapCols;
    for (int y = 0; y < kWorldMapTile; ++y) {
      std::memcpy(&raw[(size_t(row * kWorldMapTile + y) * rawW +
                        col * kWorldMapTile) *
                       4],
                  &tiles[i].rgba[size_t(y) * kWorldMapTile * 4],
                  kWorldMapTile * 4);
    }
  }
  out.width = kWorldMapWidth;
  out.height = kWorldMapHeight;
  out.rgba.assign(size_t(kWorldMapWidth) * kWorldMapHeight * 4, 0);
  for (int y = 0; y < kWorldMapHeight; ++y) {
    std::memcpy(&out.rgba[size_t(y) * kWorldMapWidth * 4],
                &raw[size_t(y) * rawW * 4], kWorldMapWidth * 4);
  }
  return true;
}

inline int worldMapOverlayTilesWide(int textureWidth) {
  return textureWidth <= 0 ? 0 : (textureWidth + kWorldMapTile - 1) / kWorldMapTile;
}

inline int worldMapOverlayTilesTall(int textureHeight) {
  return textureHeight <= 0 ? 0
                            : (textureHeight + kWorldMapTile - 1) / kWorldMapTile;
}

inline int worldMapOverlayTilePixels(int textureSize, int tileIndex,
                                     int tileCount) {
  if (textureSize <= 0 || tileCount <= 0 || tileIndex < 0 ||
      tileIndex >= tileCount)
    return 0;
  if (tileIndex + 1 < tileCount)
    return kWorldMapTile;
  const int rem = textureSize % kWorldMapTile;
  return rem == 0 ? kWorldMapTile : rem;
}

// Alpha-over composite. copyW/copyH crop padded last-column/row tiles to the
// DBC pixel size. Destination is the already cropped 1002x668 map.
inline void compositeWorldMapTile(BlpImage &base, const BlpImage &tile, int destX,
                                  int destY, int copyW, int copyH) {
  if (base.width <= 0 || base.height <= 0 || tile.width <= 0 || tile.height <= 0)
    return;
  if (base.rgba.size() != size_t(base.width) * base.height * 4)
    return;
  if (tile.rgba.size() != size_t(tile.width) * tile.height * 4)
    return;
  const int srcW = std::min(copyW, tile.width);
  const int srcH = std::min(copyH, tile.height);
  for (int y = 0; y < srcH; ++y) {
    const int dy = destY + y;
    if (dy < 0 || dy >= base.height)
      continue;
    for (int x = 0; x < srcW; ++x) {
      const int dx = destX + x;
      if (dx < 0 || dx >= base.width)
        continue;
      const unsigned char *src =
          &tile.rgba[(size_t(y) * tile.width + x) * 4];
      unsigned char *dst = &base.rgba[(size_t(dy) * base.width + dx) * 4];
      const int a = src[3];
      if (a <= 0)
        continue;
      if (a >= 255) {
        dst[0] = src[0];
        dst[1] = src[1];
        dst[2] = src[2];
        dst[3] = 255;
        continue;
      }
      const int ia = 255 - a;
      dst[0] = (unsigned char)((src[0] * a + dst[0] * ia + 127) / 255);
      dst[1] = (unsigned char)((src[1] * a + dst[1] * ia + 127) / 255);
      dst[2] = (unsigned char)((src[2] * a + dst[2] * ia + 127) / 255);
      dst[3] = 255;
    }
  }
}
