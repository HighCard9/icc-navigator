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
#include "world_map_image.h"
#include "world_maps.h"
#include <filesystem>
#include <unordered_map>
#include <windows.h>

class WorldMapBitmaps {
  struct Cached {
    HBITMAP bitmap = nullptr;
    int width = 0, height = 0;
  };
  std::unordered_map<std::string, Cached> cache_;

  static HBITMAP makeBitmap(const BlpImage &image) {
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = image.width;
    info.bmiHeader.biHeight = -image.height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP bmp =
        CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits)
      return nullptr;
    auto *dst = static_cast<unsigned char *>(bits);
    for (int i = 0; i < image.width * image.height; ++i) {
      dst[i * 4 + 0] = image.rgba[i * 4 + 2];
      dst[i * 4 + 1] = image.rgba[i * 4 + 1];
      dst[i * 4 + 2] = image.rgba[i * 4 + 0];
      dst[i * 4 + 3] = image.rgba[i * 4 + 3];
    }
    return bmp;
  }

public:
  ~WorldMapBitmaps() { clear(); }
  void clear() {
    for (auto &entry : cache_)
      if (entry.second.bitmap)
        DeleteObject(entry.second.bitmap);
    cache_.clear();
  }
  const Cached *get(const std::filesystem::path &directory,
                    const std::string &image) {
    auto it = cache_.find(image);
    if (it != cache_.end())
      return it->second.bitmap ? &it->second : nullptr;
    BlpImage decoded;
    std::string error;
    Cached cached;
    if (loadWorldMapImage(directory / image, decoded, error)) {
      cached.bitmap = makeBitmap(decoded);
      cached.width = decoded.width;
      cached.height = decoded.height;
    }
    cache_[image] = cached;
    return cached.bitmap ? &cache_[image] : nullptr;
  }
};

inline void drawWorldMapLayer(HDC dc, HDC src, HBITMAP bitmap, int srcW,
                              int srcH, const WorldMapScreenRect &rect) {
  auto old = SelectObject(src, bitmap);
  const int destW = rect.right - rect.left;
  const int destH = rect.bottom - rect.top;
  SetStretchBltMode(dc, HALFTONE);
  SetBrushOrgEx(dc, 0, 0, nullptr);
  if (rect.flipX)
    StretchBlt(dc, rect.right, rect.top, -destW, destH, src, 0, 0, srcW, srcH,
               SRCCOPY);
  else
    StretchBlt(dc, rect.left, rect.top, destW, destH, src, 0, 0, srcW, srcH,
               SRCCOPY);
  SelectObject(src, old);
}
