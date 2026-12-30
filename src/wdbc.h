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
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

struct WorldMapAreaRecord {
  int id = 0;
  int mapId = 0;
  int areaId = 0;
  std::string areaName;
  float locLeft = 0, locRight = 0, locTop = 0, locBottom = 0;
  int displayMapId = -1;
  int defaultDungeonFloor = 0;
  int parentWorldMapId = 0;
};

inline uint32_t wdbcU32(const unsigned char *p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return v;
}

inline int32_t wdbcI32(const unsigned char *p) {
  int32_t v;
  std::memcpy(&v, p, 4);
  return v;
}

inline float wdbcF32(const unsigned char *p) {
  float v;
  std::memcpy(&v, p, 4);
  return v;
}

// WoW 3.3.5a WDBC: 11 fields, 44-byte records.
// ID, mapID, areaID, areaName, locLeft, locRight, locTop, locBottom,
// displayMapID, defaultDungeonFloor, parentWorldMapID.
inline bool parseWorldMapAreaDbc(const unsigned char *data, size_t size,
                                 std::vector<WorldMapAreaRecord> &out,
                                 std::string &error) {
  out.clear();
  if (!data || size < 20) {
    error = "WorldMapArea.dbc is truncated";
    return false;
  }
  if (std::memcmp(data, "WDBC", 4) != 0) {
    error = "WorldMapArea.dbc is not a WDBC file";
    return false;
  }
  const uint32_t records = wdbcU32(data + 4);
  const uint32_t fields = wdbcU32(data + 8);
  const uint32_t recSize = wdbcU32(data + 12);
  const uint32_t strSize = wdbcU32(data + 16);
  if (fields < 11 || recSize < 44) {
    error = "WorldMapArea.dbc layout is not 3.3.5a (need 11 fields / 44 bytes)";
    return false;
  }
  const uint64_t recBytes = uint64_t(records) * recSize;
  if (20 + recBytes + strSize > size) {
    error = "WorldMapArea.dbc record or string block is truncated";
    return false;
  }
  const unsigned char *rec = data + 20;
  const unsigned char *strings = rec + recBytes;
  out.reserve(records);
  for (uint32_t i = 0; i < records; ++i) {
    const unsigned char *row = rec + i * recSize;
    WorldMapAreaRecord r;
    r.id = int(wdbcU32(row + 0));
    r.mapId = int(wdbcU32(row + 4));
    r.areaId = int(wdbcU32(row + 8));
    const uint32_t nameOff = wdbcU32(row + 12);
    if (nameOff < strSize) {
      const char *s = reinterpret_cast<const char *>(strings + nameOff);
      const size_t maxLen = strSize - nameOff;
      r.areaName.assign(s, strnlen(s, maxLen));
    }
    r.locLeft = wdbcF32(row + 16);
    r.locRight = wdbcF32(row + 20);
    r.locTop = wdbcF32(row + 24);
    r.locBottom = wdbcF32(row + 28);
    r.displayMapId = int(wdbcI32(row + 32));
    r.defaultDungeonFloor = int(wdbcI32(row + 36));
    r.parentWorldMapId = int(wdbcU32(row + 40));
    out.push_back(std::move(r));
  }
  return true;
}

inline bool worldMapAreaHasBounds(const WorldMapAreaRecord &r) {
  return r.locLeft != r.locRight && r.locTop != r.locBottom;
}

inline int worldMapDisplayContinent(const WorldMapAreaRecord &r) {
  return r.displayMapId >= 0 ? r.displayMapId : r.mapId;
}

inline bool outdoorContinentId(int mapId) {
  return mapId == 0 || mapId == 1 || mapId == 530 || mapId == 571;
}

// WoW 3.3.5a build 12340 WorldMapOverlay.dbc: 17 fields, 68-byte records.
// ID, MapAreaID, AreaID[4], MapPointX, MapPointY, TextureName,
// TextureWidth, TextureHeight, OffsetX, OffsetY,
// HitRectTop, HitRectLeft, HitRectBottom, HitRectRight.
// Layout D73DE991 (wowdev WoWDBDefs, builds 3.0.1.8303-3.3.5.12340).
struct WorldMapOverlayRecord {
  int id = 0;
  int mapAreaId = 0;
  int areaId[4] = {};
  int mapPointX = 0;
  int mapPointY = 0;
  std::string textureName;
  int textureWidth = 0;
  int textureHeight = 0;
  int offsetX = 0;
  int offsetY = 0;
  int hitRectTop = 0;
  int hitRectLeft = 0;
  int hitRectBottom = 0;
  int hitRectRight = 0;
};

inline bool parseWorldMapOverlayDbc(const unsigned char *data, size_t size,
                                    std::vector<WorldMapOverlayRecord> &out,
                                    std::string &error) {
  out.clear();
  if (!data || size < 20) {
    error = "WorldMapOverlay.dbc is truncated";
    return false;
  }
  if (std::memcmp(data, "WDBC", 4) != 0) {
    error = "WorldMapOverlay.dbc is not a WDBC file";
    return false;
  }
  const uint32_t records = wdbcU32(data + 4);
  const uint32_t fields = wdbcU32(data + 8);
  const uint32_t recSize = wdbcU32(data + 12);
  const uint32_t strSize = wdbcU32(data + 16);
  if (fields < 17 || recSize < 68) {
    error = "WorldMapOverlay.dbc layout is not 3.3.5a 12340 "
            "(need 17 fields / 68 bytes)";
    return false;
  }
  const uint64_t recBytes = uint64_t(records) * recSize;
  if (20 + recBytes + strSize > size) {
    error = "WorldMapOverlay.dbc record or string block is truncated";
    return false;
  }
  const unsigned char *rec = data + 20;
  const unsigned char *strings = rec + recBytes;
  out.reserve(records);
  for (uint32_t i = 0; i < records; ++i) {
    const unsigned char *row = rec + i * recSize;
    WorldMapOverlayRecord r;
    r.id = int(wdbcU32(row + 0));
    r.mapAreaId = int(wdbcU32(row + 4));
    for (int a = 0; a < 4; ++a)
      r.areaId[a] = int(wdbcU32(row + 8 + a * 4));
    r.mapPointX = int(wdbcI32(row + 24));
    r.mapPointY = int(wdbcI32(row + 28));
    const uint32_t nameOff = wdbcU32(row + 32);
    if (nameOff < strSize) {
      const char *s = reinterpret_cast<const char *>(strings + nameOff);
      const size_t maxLen = strSize - nameOff;
      r.textureName.assign(s, strnlen(s, maxLen));
    }
    r.textureWidth = int(wdbcI32(row + 36));
    r.textureHeight = int(wdbcI32(row + 40));
    r.offsetX = int(wdbcI32(row + 44));
    r.offsetY = int(wdbcI32(row + 48));
    r.hitRectTop = int(wdbcI32(row + 52));
    r.hitRectLeft = int(wdbcI32(row + 56));
    r.hitRectBottom = int(wdbcI32(row + 60));
    r.hitRectRight = int(wdbcI32(row + 64));
    out.push_back(std::move(r));
  }
  return true;
}
