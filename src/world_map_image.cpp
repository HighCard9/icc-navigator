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
#include "world_map_image.h"
#include <fstream>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_NO_STDIO
#include "../vendor/stb/stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../vendor/stb/stb_image_write.h"

namespace {
std::vector<unsigned char> readAll(const std::filesystem::path &path) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in)
    return {};
  const auto size = in.tellg();
  if (size <= 0 || size > 64 * 1024 * 1024)
    return {};
  std::vector<unsigned char> bytes(static_cast<size_t>(size));
  in.seekg(0);
  in.read(reinterpret_cast<char *>(bytes.data()), size);
  return in ? bytes : std::vector<unsigned char>{};
}
} // namespace

bool loadWorldMapImage(const std::filesystem::path &path, BlpImage &out,
                       std::string &error) {
  out = {};
  auto bytes = readAll(path);
  if (bytes.empty()) {
    error = "Could not read " + path.filename().string();
    return false;
  }
  int w = 0, h = 0, n = 0;
  unsigned char *pixels =
      stbi_load_from_memory(bytes.data(), int(bytes.size()), &w, &h, &n, 4);
  if (!pixels) {
    error = std::string("Could not decode ") + path.filename().string();
    return false;
  }
  out.width = w;
  out.height = h;
  out.rgba.assign(pixels, pixels + size_t(w) * h * 4);
  stbi_image_free(pixels);
  return w > 0 && h > 0;
}

bool writeWorldMapPng(const std::filesystem::path &path, const BlpImage &image,
                      std::string &error) {
  if (image.width <= 0 || image.height <= 0 ||
      image.rgba.size() != size_t(image.width) * image.height * 4) {
    error = "PNG write received an empty image";
    return false;
  }
  std::filesystem::create_directories(path.parent_path());
  if (!stbi_write_png(path.string().c_str(), image.width, image.height, 4,
                      image.rgba.data(), image.width * 4)) {
    error = "Could not write " + path.filename().string();
    return false;
  }
  return true;
}
