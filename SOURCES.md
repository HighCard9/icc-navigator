# Source and data provenance

## Program

The files in src/ are a new implementation of a read-only client connector and
Stormwind/ICC navigation and movement prototype, now with optional CTM writes. WRobot executables and DLLs are not linked or
required. WRobot's inspected architecture informed the separation between path
queries and movement, but this build uses an editable Detour implementation.

## Detour

Vendored from AzerothCore's RecastNavigation dependency at commit:
`bb48eefd76986289cd24db6f75ce4f00d96493c4`.

https://github.com/azerothcore/azerothcore-wotlk/tree/bb48eefd76986289cd24db6f75ce4f00d96493c4/deps/recastnavigation

License: vendor/License.txt. Source notices are retained. This build uses
Detour mesh version 7, 64-bit polygon references and the upstream AzerothCore
virtual-query-filter configuration. One local modification marks dtLink as
4-byte packed: the legacy serialized tile sections have 4-byte alignment, while
an unmodified 64-bit build assumes 8-byte alignment for this structure. The
change preserves its 16-byte serialized size and is marked in DetourNavMesh.h.

## Navigation datasets

Files are from the public Torrer/TrinityCore-3.3.5-data repository, pinned to:
`ac753a9b849e578ce2295d15125c8eb17e1b22c0`.

https://github.com/Torrer/TrinityCore-3.3.5-data/tree/ac753a9b849e578ce2295d15125c8eb17e1b22c0/mmaps

Included: 631.mmap with 70 ICC tiles, plus 000.mmap with 30 Stormwind-area
tiles (first filename index 46..50, second 28..33). This is a regional map-0
subset, not all Eastern Kingdoms. Each download's Git blob SHA-1 was checked
against the pinned repository tree. data/provenance.json and
data/stormwind-provenance.json record sizes and SHA-256 hashes. This is an older generator-v5 dataset, not
the current AzerothCore data-v20 release. The loader explicitly checks its
format, Detour version, binary layout and counts. Do not mix other mesh packs
into data/mmaps. Dataset presence is not a claim of original ownership or an
open-source license for underlying game assets; the program's code license
does not relicense those assets.

The geometry's coordinate convention is navigation (Y,Z,X) for world (X,Y,Z),
matching TrinityCore/AzerothCore. It differs from the inspected WRobot wrapper.
The loader's maximum vertical search extent is 2.5 world units, to reduce
accidental selection of a different floor. It does not handle moving objects.

## Client layout references

Address constants were cross-checked against publicly published 12340 code.
No injection or anti-cheat functionality from these projects is used.

- Object-manager pointer chain and descriptor offsets:
  https://github.com/johnmoore/WoW-Object-Manager/blob/master/WoWObjMgr/PlayerScan.cs
- Position ordering (X at 0x798, Y at 0x79C, Z at 0x7A0), facing and character-name address:
  https://github.com/TheRaven-dev/AmeisenBot-3.3.5a/tree/dbdfa2bfda48c8ed32573931a8682d2a961ebda1/AmeisenBot.Utilities
- Health and maximum-health descriptor offsets:
  https://github.com/DrewKestell/BloogBot/blob/a9be5e8750064bb159edc4796b4e5e8c7c5e7d3f/BloogBot/Game/MemoryAddresses.cs

The reader is independently implemented with failure checks, bounded traversal,
cycle detection, pointer caching with GUID/type checks and snapshot consistency
checks. Version/architecture verification precedes these game-specific reads.

## Build

Built with Zig 0.13.0's C++ cross-compiler for x86_64-windows-gnu. Build scripts
are supplied. Linux checks use GCC and the same navigation/client-state source.
See VALIDATION.txt for actual completed checks and remaining live tests.

## Stormwind sample

The sample start uses the Stormwind teleport location from the pinned
AzerothCore game_tele table. Its map ID is 0. The sample end is a nearby point
validated against the bundled mesh, not a named landmark.

https://github.com/azerothcore/azerothcore-wotlk/blob/bb48eefd76986289cd24db6f75ce4f00d96493c4/data/sql/base/db_world/game_tele.sql

## Foreground movement (0.3.0)

Original movement controller uses read-only position/facing feedback and ordinary
Win32 SendInput: physical W, right-button down/up and relative mouse X. No game
code injection or process writes. A separate input worker enforces a heartbeat
lease and stops on focus loss/F8. RouteFollower and MouseSteering are platform
independent and covered by the included simulation tests. These simulations do
not validate actual WoW input handling.

World orientation convention (X += distance*cos(facing), Y += distance*sin(facing)):
https://github.com/azerothcore/azerothcore-wotlk/blob/bb48eefd76986289cd24db6f75ce4f00d96493c4/src/server/game/Entities/Object/Position.cpp

Win32 input and hotkey documentation:
https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-sendinput
https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerhotkey

## Experimental background Click-to-Move (0.4.0)

The CTM writer is independently implemented from published 12340 field values.
It uses WriteProcessMemory on four allowlisted data fields only. No code injection,
hooks, remote threads or anti-cheat functionality is included. Foreground mouse
mode remains available and large heading errors now permit larger mouse pulses.

Pinned layout and action references, commit dbdfa2bfda48c8ed32573931a8682d2a961ebda1:
https://github.com/TheRaven-dev/AmeisenBot-3.3.5a/blob/dbdfa2bfda48c8ed32573931a8682d2a961ebda1/AmeisenBot.Utilities/Offsets.cs
https://github.com/TheRaven-dev/AmeisenBot-3.3.5a/blob/dbdfa2bfda48c8ed32573931a8682d2a961ebda1/AmeisenBot.Utilities/Enums/InteractionType.cs
https://github.com/TheRaven-dev/AmeisenBot-3.3.5a/blob/dbdfa2bfda48c8ed32573931a8682d2a961ebda1/AmeisenBot.Core/AmeisenCore.cs

At the stock image base 0x400000: stopping distance is at 0xCA11E4, action at
0xCA11F4, target GUID at 0xCA11F8, and XYZ at 0xCA1264. The implementation
rebases these addresses. STOP is 3 and MOVE is 4. Each move transaction writes
STOP, then destination/distance/GUID, then MOVE last; failed writes request STOP.
A separate worker monitors the heartbeat/F8 without requiring window focus.
A successful memory write is not an acknowledgment from the game that movement
has stopped. Actual background movement and stopping still require live testing.
