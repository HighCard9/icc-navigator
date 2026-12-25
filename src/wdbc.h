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
