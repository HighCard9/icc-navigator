#include "navigation.h"
#include "map_profiles.h"
#include <cassert>
#include <iostream>
#include <limits>
int main(int argc, char **argv) {
  Navigation n;
  std::string e;
  const auto &profile =
      *findMapProfile(argc > 2 && std::string(argv[2]) == "0" ? 0 : 631);
  const std::filesystem::path directory = argc > 1 ? argv[1] : "data/mmaps";
  if (!n.load(directory, e, profile.id)) {
    std::cerr << e << "\n";
    return 1;
  }
  std::cout << profile.name << ": loaded " << n.tileCount() << " tiles, "
            << n.polygonCount() << " polygons\n";
  Position a = profile.sampleStart, b = profile.sampleEnd;
  auto r = n.route(a, b);
  std::cout << r.complete << " " << r.message << " points=" << r.points.size()
            << " length=" << r.distance << " snap=" << r.startSnap << ","
            << r.endSnap << "\n";
  if (!r.complete)
    return 2;
  for (auto p : r.points)
    std::cout << p.x << "," << p.y << "," << p.z << "\n";
  assert(!n.route(a, {90000, 90000, 90000}).complete);
  assert(!n.route(a, {a.x, a.y, a.z + 200}).complete);
  assert(!n.route(a, {std::numeric_limits<float>::quiet_NaN(), 0, 0}).complete);
  auto back = n.route(b, a);
  assert(back.complete);
  if (profile.id == 0) {
    auto live =
        n.route({-8855.94f, 598.531f, 92.052f}, {-8935.92f, 549.063f, 94.346f});
    if (!live.complete)
      std::cerr << "Reported Stormwind route: " << live.message << '\n';
    assert(live.complete);
  }
  auto same = n.route(a, a);
  assert(same.complete);
  int crossings = 0;
  const auto *mesh = n.mesh();
  auto center = [](const dtMeshTile *tile, const dtPoly *poly) {
    float xyz[3]{};
    for (int k = 0; k < poly->vertCount; ++k)
      for (int j = 0; j < 3; ++j)
        xyz[j] += tile->verts[poly->verts[k] * 3 + j] / poly->vertCount;
    return Navigation::toWorld(xyz);
  };
  for (int i = 0; i < mesh->getMaxTiles() && crossings < 20; ++i) {
    const auto *tile = mesh->getTile(i);
    if (!tile || !tile->header)
      continue;
    bool tested = false;
    for (int j = 0; j < tile->header->polyCount && !tested; ++j) {
      const auto *poly = &tile->polys[j];
      if (poly->getType() != DT_POLYTYPE_GROUND)
        continue;
      for (auto link = poly->firstLink; link != DT_NULL_LINK;
           link = tile->links[link].next) {
        const dtMeshTile *other;
        const dtPoly *target;
        if (dtStatusFailed(mesh->getTileAndPolyByRef(tile->links[link].ref,
                                                     &other, &target)) ||
            other == tile || target->getType() != DT_POLYTYPE_GROUND)
          continue;
        auto cross = n.route(center(tile, poly), center(other, target));
        if (cross.complete) {
          ++crossings;
          tested = true;
          break;
        }
      }
    }
  }
  assert(crossings >= 10);
  std::cout << "PASS: " << crossings
            << " distinct-tile boundary route checks\n";
  std::cout << "PASS: route, reverse, same-point, unreachable, wrong-height "
               "and non-finite checks\n";
  const auto &other = *findMapProfile(profile.id == 0 ? 631 : 0);
  assert(n.load(directory, e, other.id));
  assert(n.route(other.sampleStart, other.sampleEnd).complete);
  assert(!n.route(a, b).complete);
  assert(!n.load(directory, e, 999));
  assert(!n.route(other.sampleStart, other.sampleEnd).complete);
  assert(n.load(directory, e, profile.id));
  assert(n.route(a, b).complete);
  std::cout << "PASS: map switching, wrong-map coordinates, unsupported map "
               "and reload\n";
}
