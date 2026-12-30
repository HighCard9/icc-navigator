# Coldflame trail preview — 0.6.4

The user confirmed the blue markers follow the moving flame emitters on the
ChromieCraft test server. Version 0.6.3 adds a separate fading trail reconstructed
from their observed paths. This is a visual estimate, not direct detection of
all burning patches. Damage width and expiry still need validation; zero markers
or expired history never establishes that the floor is safe.

The **Trail history** dropdown has off / 3 / 5 / 8 / 12 / 20 second options. The
5-second default in 0.6.4 follows the user's visual PTR observation: they report
that dissipation works well and estimate a five-second burn. It is still a
provisional display estimate, not verified Warmane timing or damage geometry.
Compare the trail with visible fire and choose the closest window for testing.
Each section fades and expires according to its own observation time, rather
than holding an entire line alive until the emitter disappears. Stationary
emitters do not continually renew old sections.

Tracks are separated by emitter GUID. No connection is made across a sample gap
over 1.2 seconds, a jump over 12 yards or a vertical change over 3 yards. Joining
samples assumes the short intervening path; no positions before first observation
are invented. The display retains at most 20 seconds, 128 emitter records and
4,096 segments. Invalid snapshots, client/map changes and detected large player
teleports clear the estimate. Fresh scanning is required to display it.

Version 0.7.0 adds opt-in estimated avoidance through the Marrowgar DPS profile. See marrowgar-dps-testing.md. No in-game overlay has been added.

## Quick check in Stormwind

1. Extract the complete ZIP into a new folder and run `ICCNavigator.exe`.
2. Attach the logged-in character, select its row and select Stormwind in the map list.
3. Click **Centre on player**, then tick **Show nearby NPC IDs**.
4. Nearby NPCs should appear as grey points labelled with creature entry IDs.
   Walk past a guard to compare its location with the display. No movement job
   or injected input bridge is needed for detection.
5. An empty view with `Scan OK` is different from `No fresh scan` or `PARTIAL`.
   Export diagnostics if known nearby NPCs are missing or appear in wrong places.

## Marrowgar capture

1. Enter ICC, select the ICC map, select the attached character and centre the map.
2. Observe a real Marrowgar pull, including normal Coldflame and Bone Storm.
3. Marrowgar (entry 36612) is purple. Observed Coldflame emitters are bright blue, even
   when ordinary NPC labels are switched off. The count distinguishes captured
   triggers from those visible in the current map view/floor. Darker blue lines
   show the estimated trail history; check how its disappearance compares to fire.
4. Export diagnostics during or immediately after the flames. A rolling capture
   retains up to 20 seconds / 100 frames for the selected client. A screen capture
   alongside the JSON would help compare markers against the actual fire.
5. On Warmane, verify the entry ID, positions, facing and appearance/disappearance
   against the visible effects. Test-server results alone do not validate Warmane.

Scans run asynchronously, requested every 200 ms. Each scan is bounded at 100 ms,
5,000 visited objects and 512 retained records. The scanner continues after the
record cap to favour later Coldflame triggers. Skipped/capped scans are labelled
partial. NPC records are limited to 150 yards in 3D; map rendering also filters
to within 8 yards of the selected floor. No fresh result within one second hides
live markers. Invalid state, character changes and large teleports invalidate
live observations. Changing selected client resets the capture.

Dynamic objects are also captured with GUID, caster, spell ID and radius for
diagnosis. Their coordinates are **not decoded** and they are not map markers.
The unit position layout must not be applied to other object types. The capture
records all loaded dynamic-object metadata, which has no distance filter without
verified coordinates. It deliberately does not infer four fixed world-axis rays
or a confirmed damaging fire area from a lone trigger. The separate visual trail
only reconstructs a recent observed path and uses a user-selected history window.

Map choice remains manual. This build cannot prove the client's map/instance ID;
select the correct map and floor. Client state and objects are sampled separately,
not as an atomic game snapshot. The scanner validates identity before/after reads,
but this is a diagnostic preview, not a movement-safety guarantee.

## Testing server options (checked 12 October 2026 UTC)

**ChromieCraft PTR** is a documented public option for GM-assisted testing.
Their contribution page explicitly describes testing on the PTR using GM
commands. Their connection page uses a clean 3.3.5a client and the realmlist
`logon.chromiecraft.com`. Create an account and select the PTR rather than the
progression realm. Check their support channel if PTR access is not offered.
The live realm is currently at Ulduar; public documentation checked here did not
establish unrestricted ICC access on the PTR or permission for third-party input
automation. Treat this as a candidate for manual detection captures, not a
verified ready-to-go ICC automation environment.

- https://chromiecraft.com/en/how-to-contribute/
- https://chromiecraft.com/en/

**A local AzerothCore 3.3.5a server is the recommended controlled test environment.**
You administer the accounts, grant GM permissions and choose encounter/reset
settings. The officially supported installation is from source, including Windows;
Docker alternatives are documented as experimental. Installation is not included
in this Navigator ZIP and no server has been provisioned by this change.

- https://www.azerothcore.org/wiki/installation
- https://www.azerothcore.org/wiki/getting-started
- https://www.azerothcore.org/wiki/gm-commands

Use the documented GM commands for teleporting, equipment, resurrection and test
setup. Use the actual instance encounter for flame captures: manually spawning
entry 36672 alone need not run the Marrowgar-owned summon script.
Use a separate client folder/realmlist for testing. This detector requires build
12340; background movement additionally retains its exact executable hash check.

## Implementation references

These are primary implementation references, not claims about Warmane's source:

- TrinityCore 3.3.5 Marrowgar script: Coldflame NPC 36672; moves and emits effects.
  https://335.trinitycore.net/d4/dac/boss__lord__marrowgar_8cpp_source
- Build 12340 update fields: OBJECT_FIELD_ENTRY index 3; dynamic caster index 6,
  spell index 9, radius index 10. Field indices are multiplied by four bytes.
  https://335.trinitycore.net/df/d21/updatefields_8h_source

New reader code is independently implemented. The existing validated player/unit
object-manager and position layout is reused. No game data or WRobot binaries
are embedded in this implementation.
