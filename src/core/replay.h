#pragma once
#include <cstdint>
#include <istream>
#include <string>

namespace nav {
using Millis = std::uint64_t;
struct WorldSnapshot {
  Millis time{};
  std::string phase;
  double x{}, y{}, z{}, facing{}, pitch{};
  unsigned flags{}; // flying, mounted, casting, channeling, target present
};
struct Report {
  Millis ticks{}, changes{}, gaps{}, maxGap{}, stopGap{}, overdue{}, stalls{};
  Millis longestCombat{}, longestTakeoff{}, attacks{}, harvests{}, phaseTimeouts{};
  std::string stop;
  double distance{};
};
Report replay(std::istream &input);
}
