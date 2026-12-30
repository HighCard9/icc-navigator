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
#pragma once
#include <cstdint>
#include <cstring>

// Allowed Wow.exe SHA-256 digests. The first is the client inspected in 2026-10.
// The second is the owner's running 3.3.5a client, verified on that machine.
inline constexpr uint8_t kAllowedClientHashes[][32] = {
    {0x60, 0x72, 0x54, 0x84, 0x51, 0xb2, 0x47, 0x36, 0x88, 0xe6, 0x6a,
     0x3c, 0x55, 0x3b, 0xd7, 0xce, 0x80, 0xf3, 0xf3, 0x1f, 0xa9, 0x51,
     0x79, 0x4a, 0x63, 0x37, 0x12, 0xd8, 0xf0, 0x54, 0xe6, 0xb1},
    {0xbf, 0x64, 0x48, 0x76, 0x70, 0x9c, 0x59, 0x1a, 0xcc, 0x17, 0xc0,
     0xda, 0x8c, 0xdf, 0x18, 0x14, 0xed, 0xcc, 0x9f, 0x1e, 0x6b, 0xc1,
     0x09, 0xa8, 0xc0, 0xd5, 0xc3, 0x8c, 0x79, 0xdc, 0x95, 0x3c},
};

inline bool clientHashAllowed(const uint8_t digest[32]) {
  for (const auto &allowed : kAllowedClientHashes)
    if (!std::memcmp(digest, allowed, 32))
      return true;
  return false;
}

// Live-process prologues read from the owner's Wow.exe, image base 0x00400000.
inline constexpr uint8_t kOnRightClickPrologue[] = {
    0x57, 0x8b, 0xf9, 0x8b, 0x8f, 0xa0, 0x01, 0x00, 0x00, 0x8b, 0x01,
    0x8b, 0x50, 0x18, 0xff, 0xd2, 0x84, 0xc0, 0x74, 0x43, 0x56, 0x6a,
    0x00, 0x6a, 0x00, 0x6a, 0x01, 0xe8, 0xe0, 0x24, 0xe1, 0xff};
inline constexpr uint8_t kObjectPtrPrologue[] = {
    0x55, 0x8b, 0xec, 0x64, 0x8b, 0x0d, 0x2c, 0x00, 0x00, 0x00, 0xa1,
    0xbc, 0x39, 0xd4, 0x00, 0x8b, 0x14, 0x81, 0x8b, 0x8a, 0x08, 0x00,
    0x00, 0x00, 0x83, 0xec, 0x08, 0x85, 0xc9, 0x74, 0x2d, 0x8b};

inline bool prologueMatches(const uint8_t *got, const uint8_t *want, size_t n) {
  return got && want && !std::memcmp(got, want, n);
}
