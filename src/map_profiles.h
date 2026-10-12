#pragma once
#include "navigation.h"

struct MapProfile {
  int id;
  const wchar_t *label;
  const char *name;
  Position sampleStart, sampleEnd;
};
inline constexpr MapProfile mapProfiles[] = {{0,
                                              L"Stormwind area (map 0)",
                                              "Stormwind area",
                                              {-8833.38f, 628.628f, 94.0066f},
                                              {-8850, 660, 97}},
                                             {631,
                                              L"Icecrown Citadel (map 631)",
                                              "Icecrown Citadel",
                                              {-350, 2211, 42},
                                              {-420, 2222, 42}}};
