ICC NAVIGATOR 0.6.0 EXPERIMENTAL -- NATIVE BACKGROUND W + MOUSE
Windows 10/11 x64; exact inspected 32-bit WoW 3.3.5a 12340 client

EXTRACT THE WHOLE ZIP
Keep ICCNavigator.exe, ICCInputHost32.exe, ICCInput32.dll and data/ together.
Run ICCNavigator.exe, not the helper. Close old Navigator copies first.
Restart WoW before upgrading this bridge after a previous bridge test.
CTM is not included or used. Leave CTM disabled in WoW.

WHAT THIS BUILD DOES
The previous posted-mouse-message test failed in the supplied diagnostics.
This build loads a small helper DLL into the selected client. It sends W and
relative mouse events through the client's input queue and substitutes virtual
cursor/key state inside that client. It temporarily changes in-process API
pointers; it does not modify wow.exe on disk. Normal stop restores those pointers.
The DLL remains dormant in memory until WoW exits to keep callbacks valid.
This is an experimental native adapter, not proven working background support.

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
