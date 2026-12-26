#pragma once
#include <cstdint>
#include <cwchar>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

// Shared memory between MobBackOverlay.exe and MobBackVisuals32.dll.
// Visuals only: overlay enable, target filter, range, and arc. No movement
// or input fields.
struct MobBackShared {
  uint32_t magic = 0, version = 0, bytes = 0, owner = 0, target = 0, window = 0,
           nonce = 0;
  volatile int32_t run = 0;
  volatile int32_t overlayWanted = 0;
  volatile int32_t targetOnly = 0;
  volatile int32_t rangeYards = 40;
  volatile int32_t arcDegrees = 160;
  volatile int32_t hookReady = 0;
  volatile int32_t heartbeat = 0;
  volatile int32_t status = 0;
  volatile int32_t fault = 0;
  volatile int32_t hookStatus = 0;
  volatile int32_t mobsDrawn = 0;
  volatile int32_t attachSig = 0;
  char statusText[96]{};
};

constexpr uint32_t kMobBackMagic = 0x4D424F56; // MBOV
constexpr uint32_t kMobBackVersion = 1;
constexpr const wchar_t *kMobBackMessage = L"MobBackOverlay.Visuals.1";

inline int32_t mobBackRead(volatile int32_t &v) {
#if defined(_WIN32)
  return InterlockedCompareExchange(reinterpret_cast<volatile LONG *>(&v), 0, 0);
#else
  return __atomic_load_n(&v, __ATOMIC_ACQUIRE);
#endif
}

inline void mobBackWrite(volatile int32_t &v, int32_t value) {
#if defined(_WIN32)
  InterlockedExchange(reinterpret_cast<volatile LONG *>(&v), value);
#else
  __atomic_store_n(&v, value, __ATOMIC_RELEASE);
#endif
}

inline void mobBackMapName(wchar_t *out, size_t n, uint32_t owner,
                           uint32_t target) {
#if defined(_WIN32)
  swprintf(out, n, L"Local\\MobBackOverlay.%lu.%lu", owner, target);
#else
  (void)out;
  (void)n;
  (void)owner;
  (void)target;
#endif
}

inline bool mobBackSharedValid(const MobBackShared &s, uint32_t owner,
                               uint32_t target, uint32_t nonce) {
  return s.magic == kMobBackMagic && s.version == kMobBackVersion &&
         s.bytes == sizeof(MobBackShared) && s.owner == owner &&
         s.target == target && s.nonce == nonce;
}
