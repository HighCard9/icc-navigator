# Source and license notes

The [Common Public Attribution License 1.0](LICENSE) covers original Navigator and RouteForge code, build scripts, tests and documentation. Third-party files retain their own terms.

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

## Map extraction

- blast by Mark Adler retains its license in vendor/blast/blast.h.
- bzip2 retains its [license](vendor/bzip2/LICENSE).
- miniz retains its notices in vendor/miniz.
- stb_image and stb_image_write include their license terms in vendor/stb.

## External data

Game files, navigation tiles, observations and zone databases are excluded. The optional importer targets AzerothCore WotLK gameobject data from [AzerothCore contributors](https://github.com/azerothcore/azerothcore-wotlk). See the [upstream license](RouteForge/AzerothCore-LICENSE.txt). The reference SQL dump had SHA-256 `17c17d749ba85da458f21c1bd1679d810ea75d2ea8fc9838150a3f64bfe2d5cc`.

## Earlier repository data and credits

The source package excludes local data. The following notes describe the original repository datasets.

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

## Map artwork helpers

World-map extraction vendors these third-party sources:

- stb_image and stb_image_write (public domain / MIT) for PNG/BMP load and PNG write
- miniz 2.2.0 (MIT / Unlicense) for zlib inflate of MPQ sectors
- zlib contrib blast 1.3 (zlib-style notice) for PKWARE DCL explode
- bzip2 1.0.8 (BSD-like) for MPQ bzip2 sectors

Extracted BLP/PNG map artwork comes from the user's own 3.3.5a client and is
not distributed with this repository.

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

## Historical background W and mouse messages (0.5.0)

CTM was removed after a user-reported game crash in 0.4.0. Its controller,
worker, command tests and memory-write code are no longer in the current build.
The cause of the crash is not established. Historical code remains in Git history.

The new original transport posts WM_KEYDOWN/WM_KEYUP for W (scan code 0x11),
WM_RBUTTONDOWN/UP and WM_MOUSEMOVE to the selected client's window. Mouse movement
uses signed client coordinates with MK_RBUTTON. It does not change the physical
cursor, synthesize global input, claim a foreground window, or write game memory.
The client itself may still consult or capture the desktop cursor; live testing
is required. There are no injected components or input API hooks.

A small bidirectional mouse probe requires observed facing changes before W is
requested. A separate worker requests releases on F8, stale heartbeat, foreground
activation, minimization, a hung window, or transport errors. Failed releases
retain ownership for retry. A successful PostMessage means queued, not consumed.

Primary Windows documentation:
https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-postmessagew
https://learn.microsoft.com/en-us/windows/win32/inputdev/wm-keydown
https://learn.microsoft.com/en-us/windows/win32/inputdev/wm-keyup
https://learn.microsoft.com/en-us/windows/win32/inputdev/wm-rbuttondown
https://learn.microsoft.com/en-us/windows/win32/inputdev/wm-mousemove
https://devblogs.microsoft.com/oldnewthing/20250319-00/?p=110979

## Native background bridge (0.6.0 experimental)

The 0.5.0 posted-message transport failed the user's turn probe. The new original
bridge is based on static inspection of the supplied wow.exe, identified by SHA-256
in docs/client-input-12340.md. That binary is not redistributed. The bridge uses a
32-bit, window-thread-specific Windows hook, native input queue calls on that thread,
and temporary substitutions of cursor/capture/key API pointers in the running client.
Unlike the historical transport above, this mode loads a DLL and changes in-process
pointers. It does not modify the file on disk or use CTM. Windows execution and
cursor isolation remain unverified. See the investigation and validation documents.

https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowshookexw
https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-settimer
https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-getmodulehandleexw

## Marrowgar movement profile (0.7.0)

- Supplied exact 12340 executable: disassembly at 0x4F8850 (aura count), 0x4F8870 (spell ID) and 0x556E10 (aura entry) establishes inline table +0xC50, count +0xDD0, alternate count +0xC54/pointer +0xC58, 24-byte records and spell ID +8. The implementation only reads memory.
- https://www.azerothcore.org/doxygen/d4/dac/boss__lord__marrowgar_8cpp.html — boss aura SPELL_BONE_STORM 69076.
- https://335.trinitycore.net/df/d21/updatefields_8h_source — 12340 public unit health, flags and combat-reach descriptor fields.
- https://www.azerothcore.org/doxygen/da/d90/classSpellMgr.html — Coldflame damage spell correction uses 3-yard radius. Profile adds 1 yard; this is a configurable-in-source test assumption, not a measured server footprint.
- User's PTR visual observation supplies the five-second trail lifetime assumption. No guarantee of Warmane behavior is inferred.

## Relative-position guard (0.7.1)

- Supplied 12340 disassembly: 0x71582C passes unit+0x788 as CMovement; 0x4F4230 and 0x4F42A0 inspect CMovement+8/+0xC (unit+0x790 64-bit transport GUID). The position at CMovement+0x10 (unit+0x798) and angle at unit+0x7A8 are relative when that GUID is nonzero. The patch refuses movement in this state; it does not call client functions or approximate a world transform.
- User-provided ICC_Navigator_diagnostics(1).json: 0.7.0 startup refusal, player XYZ (0,0,4), one skipped NPC and no retained positioned NPCs. The capture lacks a transport GUID, so Bone Spike is a hypothesis rather than a confirmed diagnosis.
