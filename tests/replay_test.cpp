#include "replay.h"
#include <sstream>
#include <stdexcept>
#include <string>

nav::Report run(const std::string &data) {
  std::istringstream input(data);
  return nav::replay(input);
}
int main() {
  std::string data = "NAV1\n";
  for (int t = 0; t <= 12500; t += 250)
    data += "T " + std::to_string(t) + " Takeoff 0 0 -120 0 0 1\n";
  auto result = run(data + "S 12501 other\n");
  if (result.overdue != 1 || result.stalls != 1 || result.gaps != 0)
    return 1;
  result = run(data + "T 12751 Takeoff 0 0 0 0 0 1\nS 12752 other\n");
  if (result.gaps != 1 || result.maxGap != 251) return 2;
  for (auto suffix : {"", "S 0 other\n", "T 12600 Patrol 1 2\n",
                      "S 12501 other\nS 12502 other\n"}) {
    try {
      run(data + suffix);
      return 3;
    } catch (const std::runtime_error &) {}
  }
}
