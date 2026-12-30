#include "flight_level.h"
#include <cassert>
#include <cmath>
#include <iostream>

static std::vector<Position> pointsOf(const GathererProfile &profile) {
  std::vector<Position> points;
  for (const auto &wp : profile.waypoints)
    points.push_back(wp.position);
  return points;
}

int main() {
  {
    std::vector<Position> xy{{0,0,0},{20,0,0},{40,0,0},{60,0,0}};
    std::vector<float> z{30,10,10,30};
    bridgeFlightDips(xy,z,false,[](Position,Position b){ return b.x != 40; });
    assert(z[1] == 10 && z[2] == 10);
    bridgeFlightDips(xy,z,false,{});
    assert(z[1] == 18 && z[2] == 18);
    z = {5,10,10,5};
    bridgeFlightDips(xy,z,false,{});
    assert(z.front() == 5 && z.back() == 5);
    bridgeFlightDips(xy,z,true,{});
    assert(z.front() == 10 && z.back() == 10);
  }
  auto raw = loadGathererProfileFile("data/routes/sholazar_flying.xml");
  assert(raw.valid && raw.flying && raw.waypoints.size() == 307);
  auto leveled = levelFlyingRoute(raw);
  assert(leveled.profile.waypoints.size() == raw.waypoints.size());
  const auto rawPts = pointsOf(raw);
  const auto levelPts = pointsOf(leveled.profile);
  assert(leveled.stats.originalTravel > 1000.f);
  assert(leveled.stats.leveledTravel < leveled.stats.originalTravel * 0.7f);
  assert(leveled.stats.leveledReversals < leveled.stats.originalReversals);
  assert(leveled.stats.plateaus >= 4);
  assert(leveled.stats.transitions >= 2);

  int flat = 0;
  int longest = 0, run = 0;
  for (size_t i = 0; i < levelPts.size(); ++i) {
    const size_t j = (i + 1) % levelPts.size();
    if (std::abs(levelPts[j].z - levelPts[i].z) <= kFlightLevelFlatYards) {
      ++flat;
      ++run;
      longest = std::max(longest, run);
    } else {
      run = 0;
    }
    assert(levelPts[i].z + 0.01f >= rawPts[i].z);
    assert(levelPts[i].z + 0.01f >= leveled.floors[i]);
  }
  assert(flat > int(levelPts.size()) * 3 / 4);
  assert(longest >= 12);

  // Where the leveled route steps up, the higher cruise is already in place
  // before the following waypoint, so the climb lead-in finished first.
  int climbs = 0;
  for (size_t i = 0; i < levelPts.size(); ++i) {
    const size_t j = (i + 1) % levelPts.size();
    if (levelPts[j].z <= levelPts[i].z + 8.f)
      continue;
    const size_t next = (j + 1) % levelPts.size();
    assert(levelPts[j].z + 0.05f >= levelPts[next].z - 8.f);
    ++climbs;
  }
  assert(climbs >= 1);

  auto xml = writeGathererProfileXml(leveled.profile);
  auto roundTrip = parseGathererProfileXml(xml);
  assert(roundTrip.valid && roundTrip.flying && !roundTrip.notLoop);
  assert(roundTrip.waypoints.size() == leveled.profile.waypoints.size());
  for (size_t i = 0; i < roundTrip.waypoints.size(); ++i) {
    assert(std::abs(roundTrip.waypoints[i].position.z -
                    leveled.profile.waypoints[i].position.z) < 0.05f);
    assert(roundTrip.waypoints[i].type == leveled.profile.waypoints[i].type);
  }

  GathererProfile bump;
  bump.valid = true;
  bump.flying = true;
  bump.notLoop = true;
  for (int i = 0; i < 8; ++i) {
    GathererWaypoint wp;
    wp.position = {float(i) * 20.f, 0.f, 10.f};
    wp.type = GathererWaypointType::Flying;
    bump.waypoints.push_back(wp);
  }
  auto raised = levelFlyingRoute(bump, [](Position p) {
    return (p.x > 70.f && p.x < 110.f) ? 40.f : p.z;
  });
  assert(raised.profile.waypoints[4].position.z >= 40.f);
  assert(raised.floors[4] >= 40.f);
  int firstHigh = -1;
  for (int i = 0; i < 8; ++i) {
    if (raised.profile.waypoints[i].position.z >= 40.f) {
      firstHigh = i;
      break;
    }
  }
  assert(firstHigh >= 0 && firstHigh < 4);

  GathererProfile high = bump;
  for (auto &wp : high.waypoints)
    wp.position.z = 80.f;
  auto hugged = levelFlyingRoute(high, [](Position) { return 12.f; });
  for (const auto &wp : hugged.profile.waypoints)
    assert(wp.position.z <= 12.05f);

  auto bent = reshapeFlyingRoute(bump, [](Position a, Position b) {
    return a.x < 50.f && b.x > 50.f && std::abs(a.y) < 1.f && std::abs(b.y) < 1.f;
  });
  bool detoured = false;
  for (const auto &wp : bent.waypoints)
    detoured = detoured || std::abs(wp.position.y) > 1.f;
  assert(detoured);
  assert(bent.waypoints.size() > bump.waypoints.size());

  std::cout << "PASS: Sholazar flight Z leveling, flat plateaus, obstacle floor, "
               "prior climbs, and GathererProfile XML round-trip. "
            << leveled.summary << "\n";
  std::cout << "original travel=" << leveled.stats.originalTravel
            << " reversals=" << leveled.stats.originalReversals
            << " leveled travel=" << leveled.stats.leveledTravel
            << " reversals=" << leveled.stats.leveledReversals
            << " plateaus=" << leveled.stats.plateaus
            << " transitions=" << leveled.stats.transitions << "\n";
}
