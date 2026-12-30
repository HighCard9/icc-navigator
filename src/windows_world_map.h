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
