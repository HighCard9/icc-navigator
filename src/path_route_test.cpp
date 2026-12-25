#include "path_route.h"
#include <cassert>
#include <iostream>

int main() {
  PathRoutePoint ok{1.f, 2.f, 3.f, PathRouteActive};
  PathRoutePoint bad{1.f, 2.f, 3.f, 9};
  assert(pathRoutePointFinite(ok));
  assert(!pathRoutePointFinite(bad));
  volatile long seq = 0;
  pathRouteBeginWrite(seq);
  assert((seq & 1) == 1);
  pathRouteEndWrite(seq);
  assert((seq & 1) == 0);
  assert(seq == 2);
  assert(pathDiscoverDelayMs(0) == 0);
  assert(pathDiscoverDelayMs(1) == 5000);
  assert(pathDiscoverDelayMs(2) == 15000);
  assert(pathDiscoverDelayMs(3) == 60000);
  assert(pathDiscoverStopped(4));
  std::cout << "PASS: path route point validation, sequence publish, and "
               "discovery backoff\n";
}
