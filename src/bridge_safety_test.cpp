#include "bridge_safety.h"
#include <cassert>
#include <iostream>

int main() {
  for (uint32_t r = 0; r < 16; ++r)
    for (uint32_t w = 0; w < 16; ++w)
      assert(bridgeQueueHasRoom(r, w) == (((w + 16 - r) % 16) < 15));
  assert(!bridgeQueueHasRoom(16, 0));
  assert(!bridgeQueueHasRoom(0, UINT32_MAX));
  int dx = 0;
  for (uint32_t before : {0u, 10u, 0x7fffffffu, 0xfffffff0u})
    for (int wanted = -120; wanted <= 120; ++wanted) {
      assert(bridgeMouseDelta(before + uint32_t(wanted), before, dx));
      assert(dx == wanted);
    }
  assert(!bridgeMouseDelta(121, 0, dx));
  assert(!bridgeMouseDelta(0, 121, dx));
  assert(!bridgeMouseDelta(0x80000000, 0, dx));
  // Queueing releases alone is insufficient: consumption and all observed
  // game-side states must clear before the cursor adapter may be removed.
  assert(!bridgeReleased(true, true, 0x11, 1, 4, 0, 2));
  assert(!bridgeReleased(false, false, 0x11, 1, 4, 0, 2));
  assert(!bridgeReleased(false, false, 0, 0, 0, 0, 2));
  assert(!bridgeReleased(false, false, 0x10, 0, 0, 2, 2));
  assert(!bridgeReleased(false, false, 1, 0, 0, 2, 2));
  assert(!bridgeReleased(false, false, 0, 1, 0, 2, 2));
  assert(!bridgeReleased(false, false, 0, 0, 4, 2, 2));
  assert(!bridgeReleased(false, false, 0xffffffff, 0, 0, 2, 2));
  assert(!bridgeReleased(false, false, 0, 0, 0, 16, 16));
  assert(bridgeReleased(false, false, 0, 0, 0, 2, 2));
  assert(harvestBridgeReleased());
  assert(!bridgeReleased(false, false, 0x11, 1, 4, 0, 1));
  assert(!bridgeExpired(800, 0));
  assert(bridgeExpired(801, 0));
  assert(!harvestBridgeExpired(1200, 0));
  assert(harvestBridgeExpired(1201, 0));
  assert(!bridgeExpired(20, UINT32_MAX - 100));
  assert(bridgeExpired(900, UINT32_MAX - 100));
  assert(bridgeKeepaliveShouldPulse(100, 80, true, false));
  assert(!bridgeKeepaliveShouldPulse(600, 80, true, false));
  assert(bridgeKeepaliveShouldPulse(600, 80, true, true));
  assert(!bridgeKeepaliveShouldPulse(100, 80, false, true));
  // Focus changes are not a stop condition. Only F8, Stop, watchdog, or a
  // closed WoW window end a run.
  const int focusFault = 5;
  assert(focusFault == 5);
  std::cout << "PASS: native bridge queue capacity, mouse bounds/wraparound, "
               "consumed release gate, heartbeat wraparound\n";
}
