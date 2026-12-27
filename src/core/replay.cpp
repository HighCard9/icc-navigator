#include "replay.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace nav {
namespace {
Millis budget(const std::string &phase) {
  if (phase == "Takeoff") return 12000;
  if (phase == "Land") return 10000;
  if (phase == "Dismount") return 5000;
  if (phase == "Remount") return 8000;
  if (phase == "Harvest") return 15000;
  if (phase == "Combat") return 45000;
  return 0;
}
double distance(const WorldSnapshot &a, const WorldSnapshot &b) {
  return std::hypot(a.x-b.x, a.y-b.y, a.z-b.z);
}
void require(bool ok) {
  if (!ok) throw std::runtime_error("Invalid or incomplete NAV observation stream");
}
}
Report replay(std::istream &input) {
  Report report;
  WorldSnapshot previous, anchor;
  Millis entered = 0;
  bool exceeded = false, stalled = false;
  std::string line;
  require(bool(std::getline(input, line)) && (line == "NAV1" || line == "NAV2"));
  const bool timeline = line == "NAV2";
  Millis lastRecord = 0, phaseStart = 0;
  std::string phase;
  while (std::getline(input, line)) {
    std::istringstream row(line);
    std::string type, extra;
    long long stamp;
    require(bool(row >> type >> stamp) && stamp >= 0);
    const auto now = Millis(stamp);
    require(now >= lastRecord && report.stop.empty());
    lastRecord = now;
    if (timeline && (type == "A" || type == "H")) {
      require(!(row >> extra));
      if (type == "A") ++report.attacks;
      else ++report.harvests;
      continue;
    }
    if (timeline && (type == "P" || type == "S")) {
      const auto duration = now - phaseStart;
      if (phase == "Combat")
        report.longestCombat = std::max(report.longestCombat, duration);
      if (phase == "Takeoff")
        report.longestTakeoff = std::max(report.longestTakeoff, duration);
      if (budget(phase) && duration >= budget(phase)) ++report.phaseTimeouts;
      if (type == "P") {
        require(bool(row >> phase) && !(row >> extra));
        phaseStart = now;
        continue;
      }
    }
    const auto dt = now - previous.time;
    if (type == "S") {
      require(bool(row >> report.stop) && !(row >> extra));
      if (report.ticks) report.stopGap = dt;
      continue;
    }
    WorldSnapshot s;
    s.time = now;
    require(type == "T" && bool(row >> s.phase >> s.x >> s.y >> s.z >>
                                s.facing >> s.pitch >> s.flags) &&
            s.flags <= 31 && !(row >> extra));
    require(std::isfinite(s.x) && std::isfinite(s.y) && std::isfinite(s.z) &&
            std::isfinite(s.pitch) && std::isfinite(s.facing));
    if (report.ticks) {
      report.distance += distance(previous, s);
      report.maxGap = std::max(report.maxGap, dt);
      report.gaps += dt > 250;
      report.changes += s.phase != previous.phase;
    }
    // A missing interval is not evidence of a continuous stall.
    if (!report.ticks || previous.phase != s.phase || dt > 250) {
      entered = now;
      anchor = s;
      exceeded = stalled = false;
    }
    const Millis limit = budget(s.phase);
    if (limit && !exceeded && now - entered >= limit) {
      ++report.overdue;
      exceeded = true;
    }
    if (distance(anchor, s) >= 1.5) {
      anchor = s;
      stalled = false;
    }
    if (!stalled && now - anchor.time >= 3000 &&
        (s.phase == "Takeoff" || s.phase == "Patrol" ||
         s.phase == "Descend" || s.phase == "Rejoin")) {
      ++report.stalls;
      stalled = true;
    }
    previous = std::move(s);
    ++report.ticks;
  }
  require(!report.stop.empty());
  return report;
}
}
