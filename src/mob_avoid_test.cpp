// Mob aggro circles raise navmesh cost and the planner detours when the
// extra path stays within 1.6x or +60 yd.
#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"
#include "mob_avoid.h"
#include "navigation.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <vector>

namespace fs = std::filesystem;
static int gFails = 0;
static void expect(bool ok, const std::string &msg) {
  if (!ok) {
    std::cerr << "FAIL: " << msg << "\n";
    ++gFails;
  } else {
    std::cout << "OK: " << msg << "\n";
  }
}

static void writeOpenField(const fs::path &dir) {
  fs::create_directories(dir);
  const int nx = 60, ny = 40;
  std::vector<unsigned short> verts, polys, flags;
  std::vector<unsigned char> areas;
  std::map<std::pair<int, int>, int> cells;
  for (int z = 0; z < ny; ++z)
    for (int x = 0; x < nx; ++x)
      cells[{x, z}] = int(cells.size());
  for (int z = 0; z <= ny; ++z)
    for (int x = 0; x <= nx; ++x) {
      verts.push_back(static_cast<unsigned short>(z));
      verts.push_back(0);
      verts.push_back(static_cast<unsigned short>(x));
    }
  polys.resize(cells.size() * 8, 0xffff);
  const int stride = nx + 1;
  for (const auto &e : cells) {
    int x = e.first.first, z = e.first.second, id = e.second;
    unsigned short v[] = {static_cast<unsigned short>(z * stride + x),
                          static_cast<unsigned short>(z * stride + x + 1),
                          static_cast<unsigned short>((z + 1) * stride + x + 1),
                          static_cast<unsigned short>((z + 1) * stride + x)};
    std::pair<int, int> nb[] = {{x, z - 1}, {x + 1, z}, {x, z + 1}, {x - 1, z}};
    for (int k = 0; k < 4; ++k) {
      polys[id * 8 + k] = v[k];
      if (cells.count(nb[k]))
        polys[id * 8 + 4 + k] = cells.at(nb[k]);
    }
  }
  flags.resize(cells.size(), 1);
  areas.resize(cells.size(), 0);
  dtNavMeshCreateParams p{};
  p.verts = verts.data();
  p.vertCount = int(verts.size() / 3);
  p.polys = polys.data();
  p.polyCount = int(cells.size());
  p.nvp = 4;
  p.polyFlags = flags.data();
  p.polyAreas = areas.data();
  p.bmax[0] = float(ny);
  p.bmax[1] = 2;
  p.bmax[2] = float(nx);
  p.cs = p.ch = 1;
  p.walkableHeight = 2;
  p.walkableClimb = 1;
  p.buildBvTree = true;
  unsigned char *data = nullptr;
  int size = 0;
  dtCreateNavMeshData(&p, &data, &size);
  dtNavMeshParams config{};
  config.tileWidth = config.tileHeight = 64;
  config.maxTiles = 1;
  config.maxPolys = p.polyCount + 8;
  std::ofstream(dir / "000.mmap", std::ios::binary)
      .write(reinterpret_cast<char *>(&config), sizeof(config));
  uint32_t header[] = {0x4d4d4150, DT_NAVMESH_VERSION, 5, uint32_t(size), 0};
  std::ofstream file(dir / "0000000.mmtile", std::ios::binary);
  file.write(reinterpret_cast<char *>(header), sizeof(header));
  file.write(reinterpret_cast<char *>(data), size);
  dtFree(data);
}

int main() {
  auto root = fs::temp_directory_path() / "icc-mob-avoid";
  fs::remove_all(root);
  writeOpenField(root / "maps");
  Navigation nav;
  std::string error;
  if (!nav.load(root / "maps", error, 0)) {
    std::cerr << error << "\n";
    return 1;
  }
  auto direct = nav.route({6.f, 20.f, 0.f}, {42.f, 20.f, 0.f});
  expect(direct.complete, "direct route exists");
  MobThreat mob;
  mob.guid = 9;
  mob.position = {24.f, 20.f, 0.f};
  mob.radius = 8.f;
  mob.level = 20;
  nav.setMobThreats({mob}, true);
  auto detour = nav.route({6.f, 20.f, 0.f}, {42.f, 20.f, 0.f});
  expect(detour.complete, "mob detour stays complete");
  expect(detour.mobsAvoided >= 1, "route avoids the mob whose circle covers the direct path");
  expect(detour.message.find("mobs_avoided=") != std::string::npos,
         "route log records mobs avoided");
  expect(!pathHitsMob(detour.points, mob), "accepted detour leaves the aggro circle");
  expect(detour.distance <= std::max(direct.distance * 1.6f, direct.distance + 60.f) + 0.1f,
         "detour stays within the accepted length");
  nav.setMobThreats({mob}, false);
  auto ignored = nav.route({6.f, 20.f, 0.f}, {42.f, 20.f, 0.f});
  expect(pathHitsMob(ignored.points, mob), "avoid mobs off keeps the direct route");
  fs::remove_all(root);
  if (gFails) {
    std::cerr << gFails << " mob avoid checks failed\n";
    return 1;
  }
  std::cout << "PASS: mob aggro cost detour\n";
  return 0;
}
