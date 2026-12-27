#include "replay.h"
#include <fstream>
#include <iostream>
int main(int argc, char **argv) {
  if (argc != 2) {
    std::cerr << "Usage: navlog FILE.nav\n";
    return 2;
  }
  try {
    std::ifstream input(argv[1]);
    auto r = nav::replay(input);
    std::cout << "ticks=" << r.ticks << " changes=" << r.changes
              << " gaps=" << r.gaps << " max_gap_ms=" << r.maxGap
              << " stop_gap_ms=" << r.stopGap << " stop=" << r.stop
              << " overdue=" << r.overdue << " stalls=" << r.stalls
              << " distance_yd=" << r.distance
              << " combat_ms=" << r.longestCombat << " takeoff_ms=" << r.longestTakeoff
              << " attacks=" << r.attacks << " harvests=" << r.harvests
              << " phase_timeouts=" << r.phaseTimeouts << '\n';
  } catch (const std::exception &e) {
    std::cerr << argv[1] << ": " << e.what() << '\n';
    return 1;
  }
}
