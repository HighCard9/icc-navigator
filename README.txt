ICC NAVIGATOR 0.4.0 -- FASTER TURNING + EXPERIMENTAL BACKGROUND MOVEMENT
Windows 10/11 x64; WoW 3.3.5a build 12340 (32-bit client)

UPGRADING
Close Navigator and replace ICCNavigator.exe in your existing working folder.
Keep the existing data/ folder beside it. A full source/maps ZIP is also supplied.
No Python, .NET, WRobot installation or runtime internet is required.

FIRST BACKGROUND TEST -- STORMWIND
1. Enable Click-to-Move in WoW's mouse settings. Keep WoW running and unminimized
   for the first test. Dismount, disable autorun, and close chat and dialogs.
2. In Navigator, click Refresh and Attach client. Select your character's row.
   Check its health and coordinates. Use one client for this first test.
3. Stand at a destination on an open street. Under DESTINATION, click
   Use selected client's position. Then manually walk about 10-20 yards away.
4. Select Movement: background CTM (experimental) from the movement dropdown.
5. Click Start move (5s). You can leave Navigator focused: this mode sends
   waypoint targets to the selected client without holding your mouse or W.
6. Press F8 to stop at any time. The app requests a CTM stop on completion,
   stale readings, failure, or lack of progress. If it reports a failed stop,
   stop manually inside WoW before continuing.

Background CTM is newly implemented and has NOT been tested in a live client.
It writes only the selected client's CTM action, destination, stopping-distance
and target-GUID fields. There is no injected DLL or remote code execution.
Read-only attachment is unchanged; write access is opened when CTM movement starts.
It supports one active movement job, not simultaneous movement on ten clients.
If it will not move, confirm Click-to-Move is enabled and Export diagnostics.

FOREGROUND MOUSE MODE
Movement: foreground mouse (faster turns) remains the default. Large turns use
larger mouse pulses; smaller corrections retain their finer limit. W must be
bound to Move Forward and right-mouse turning must work normally. After Start
move (5s), switch to the same selected WoW window before the countdown ends.
Leave the mouse alone. Losing focus stops this mode. F8 stops and releases the
inputs held by Navigator. Mouse mode uses read-only game memory access.

CONTROLS AND LIMITS
- Start move replans from your live position to DESTINATION at startup and again
  after the countdown. You do not need to recapture START.
- Up to ten clients may be attached for reading, with one movement job at a time.
- F8 must be available as a global stop key. Close other Navigator copies if not.
- Movement updates run every 50 ms. Separate workers stop their control if the
  update heartbeat is absent for 250 ms. The background worker also checks F8.
- Invalid readings, changed character, zero health, ground-route deviation,
  unexpected jumps, or three seconds without progress stop the test.
- Tests are limited to a 150-yard route and 90 seconds.
- Static paths do not account for doors, encounter hazards or moving obstacles.
- There is no combat, spells, PQR, following, jumping, swimming or raid control.
- A forcibly terminated Navigator cannot run its watchdog: CTM may continue
  toward the current waypoint. Stop manually in WoW if necessary. In mouse
  mode, tap/release W and right mouse if an input remains held.

MAPS AND PREVIEW
Select Stormwind area (map 0) or ICC (map 631) manually; live map ID is not read.
The package includes 30 regional Stormwind tiles and 70 ICC tiles. It does not
include all Eastern Kingdoms. Cyan is the route, amber the destination, and
white the live position. The view is a height slice, so some slopes can disappear.
Sample route clears captured endpoints and requires a fresh destination before
movement. Use nearby open ground for testing, not the built-in sample as a goal.

TROUBLESHOOTING
- Start disabled: attach/select a valid living character, capture a destination,
  and check the status for an unavailable hotkey or movement worker.
- CTM validation fails: this build requires the exact 32-bit 3.3.5.12340 client;
  check privilege level. Foreground mouse mode remains available.
- CTM does not move: enable Click-to-Move; leave WoW unminimized for the first test.
- Mouse mode stops immediately: make the selected WoW window foreground and
  release physical keys/buttons before countdown completion.
- No route: check the selected map and use nearby ground-level street positions.
- Missing maps: keep data/ beside the EXE or extract the complete package.
- Export diagnostics after unexpected movement. It contains character names,
  positions and recent commands, not credentials.

VALIDATION
Native map, client-state, steering and CTM command tests passed. The Windows
EXE cross-compiled successfully. The prior mouse version worked in your live
test; this update's actual CTM execution, stopping, background behavior and GUI
still require a live Windows test. See VALIDATION.txt and SOURCES.md.
