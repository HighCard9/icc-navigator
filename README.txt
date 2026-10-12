ICC NAVIGATOR 0.6.3 EXPERIMENTAL -- COLDFLAME TRAIL PREVIEW
Windows 10/11 x64; exact inspected 32-bit WoW 3.3.5a 12340 client

EXTRACT THE WHOLE ZIP
Keep ICCNavigator.exe, ICCInputHost32.exe, ICCInput32.dll and data/ together.
Run ICCNavigator.exe, not the helper. Close old Navigator copies first.
Restart WoW before upgrading this bridge after a previous bridge test.
CTM is not included or used. Leave CTM disabled in WoW.

COLDFLAME TRAIL PREVIEW
Moving emitters now leave fading lines on the map, retained after they disappear.
Trail history offers off / 3 / 8 / 12 / 20 seconds. Default 8 seconds is an
unverified display estimate, NOT the server's confirmed fire lifetime.
Each section expires separately; stationary emitters do not refresh old trails.
Select your attached character, choose its map, then click Centre on player.
Tick Show nearby NPC IDs to test the scanner beside Stormwind guards.
In ICC, Coldflame trigger NPCs (36672) are blue and Marrowgar is purple.
Bright blue points show emitters and facing; darker lines show estimated history.
No fire damage radius is measured. Compare the history with visible flames in game.
No automatic flame avoidance is enabled. Zero markers does not prove safety.
Export diagnostics during/just after flames to save up to 20 seconds of readings.
Read docs/coldflame-testing.md for details and test-server options.

STEERING AND CLEARANCE UPDATE
0.6.0 background movement was confirmed working by the user. This update targets
1.25 yards of extra clearance from mesh edges and checks the adjusted path segments.
The margin tapers near your captured start and destination. Very narrow passages
are rejected. It is not a guarantee against walls missing from the map data.
Steering now calibrates from the startup test and waits for turn feedback before
sending another correction. Sharp turns pause W for 180 ms; small corrections use
W hysteresis to avoid rapid stop/start behavior. A forward mesh check also stops
movement if the current heading would cross a boundary within 1.1 yards.
The native helper and DLL are identical to 0.6.0. Test the changes on a short route
with a street corner first; F8 remains the stop key.

WHAT THIS BUILD DOES
The previous posted-mouse-message test failed in the supplied diagnostics.
This build loads a small helper DLL into the selected client. It sends W and
relative mouse events through the client's input queue and substitutes virtual
cursor/key state inside that client. It temporarily changes in-process API
pointers; it does not modify wow.exe on disk. Normal stop restores those pointers.
The DLL remains dormant in memory until WoW exits to keep callbacks valid.
The user has confirmed basic background movement. This release leaves movement
logic and the native bridge unchanged. The user confirmed moving-emitter detection
on the test server; the new trail display still needs comparison in game.
Ten-client control is not implemented.

FIRST TEST IN STORMWIND
1. Keep one WoW window visible and unminimized. Disable autorun, dismount,
   close chat/dialogs, and check W is bound to Move Forward.
2. Attach your character. Check that position and health update correctly.
3. Stand at a destination on a clear street and capture it under DESTINATION.
   Walk only 10-20 yards away, then stand still and release keys/buttons.
4. Select Movement: background native W + mouse (test).
5. Click Start move (5s), keeping Navigator in front. Keep the desktop mouse
   still for the first brief turn-response check.
6. The character should turn a little in both directions before W is allowed.
   If the check fails, movement stops; export diagnostics and send the JSON.
7. If walking starts, press F8 to verify stopping. On another short run, move
   the desktop mouse over Navigator to test that it does not steer the character
   and that WoW does not pull/capture the desktop cursor. Stop if it does.

ERRORS AND RECOVERY
Error 1306: wow.exe differs from the exact inspected file. Do not bypass the check.
Error 126: the DLL or one of its dependencies could not be loaded; extract the
full package. Run WoW and Navigator at the same privilege level.
A blocked hook/load is reported, not bypassed. Export diagnostics for any failure.
If releases remain pending, stop the test and close that WoW client before retrying.
Do not replace a DLL while its client is still running.

The native watchdog requests release after a 350 ms controller heartbeat gap,
F8, controller exit, minimization, or WoW becoming foreground. Game-side release
must be observed before pointer restoration is acknowledged. A stalled game thread
cannot process its timer or release events while stalled. If input remains held,
stop manually in WoW or close that client. Native calls and cursor isolation still
need live Windows validation; compile checks cannot establish crash-free behavior.

FOREGROUND MODE
Select foreground mouse (faster turns), start the countdown, then focus WoW.
This retains the previous SendInput W/right-mouse implementation.
F8 or focus loss requests release. Leave your mouse alone during foreground control.

MAPS AND LIMITS
Choose Stormwind area (map 0) or ICC (map 631) manually; live map ID is not read.
30 Stormwind tiles and 70 ICC tiles are included. Sample route clears a captured
live goal. Start move replans from your current position.
One moving client at a time; ten telemetry clients. Ground routes at most 150 yards
and 90 seconds. No combat, raid coordination, swimming, jumping, or moving obstacles.

DIAGNOSTICS
The JSON includes client position/facing, bridge readiness/status, native event
count, cumulative mouse input, control flags, mouse mode, Windows errors and
pending release status. Character names are included; credentials are not.
See VALIDATION.txt for the distinction between completed checks and live testing.
