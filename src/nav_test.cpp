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
