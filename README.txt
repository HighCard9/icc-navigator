ICC NAVIGATOR 0.5.0 -- BACKGROUND W + MOUSE COMPATIBILITY TEST
Windows 10/11 x64; WoW 3.3.5a build 12340 (32-bit client)

CTM REMOVED
The user reported that the 0.4.0 CTM mode crashes the game. Its controller,
worker and memory-write code have been removed. This version reads character
state and sends window messages or foreground input; it does not write WoW
memory. Do not use the old CTM build. The crash cause has not been diagnosed.

UPGRADE
Close older Navigator copies and replace ICCNavigator.exe in the working
folder. Keep the existing data/ folder beside it. No extra runtime is needed.

FIRST BACKGROUND TEST -- STORMWIND
1. Keep WoW open in windowed mode and unminimized. Disable autorun, dismount,
   close chat/dialogs, and check W is bound to Move Forward. Leave CTM disabled.
2. Attach and select your character in Navigator. Check its position and health.
3. Stand at a destination on a clear street. Under DESTINATION, click
   Use selected client's position. Walk 10-20 yards away and stand still.
4. Select Movement: background W + mouse (test). This is the new default.
5. Click Start move (5s). Keep Navigator in front of WoW and release physical
   keys/buttons. Leave the mouse still during the brief turn-response check.
6. The app sends small right/left mouse movements while holding right mouse
   through window messages. W stays off unless facing responds both ways.
7. If that check passes, route following starts using W and mouse corrections.
   If there is no forward progress, it stops and reports it.
8. F8 stops at any time. Export diagnostics after failure or unexpected behavior.

THIS IS A COMPATIBILITY TEST, NOT VERIFIED BACKGROUND SUPPORT
Queued Windows messages are not real keyboard/mouse state. A game can ignore
these messages or consult the physical cursor instead. No live Windows/WoW
execution was available here. If the mouse check fails, sending more identical
messages is not a proven fix: export the report so we can choose the next approach.
Even passing the check does not prove physical cursor isolation. If the real
cursor moves, becomes captured, or affects the character, stop with F8 and report
that. The goal is independent background control; it is not established yet.

The app does not call SetCursorPos or SendInput in background mode, steal focus,
or switch to CTM. It sends only to the selected process's retained window.
For this test, bringing WoW to the foreground or minimizing it stops control.
If release messages fail, the app reports that and retries them. Successful
queueing does not prove the game processed a stop; stop manually in WoW if needed.

FOREGROUND MODE
Movement: foreground mouse (faster turns) retains the working W/right-mouse
method. After Start move, focus the selected WoW window before countdown ends.
Leave the mouse alone. F8 or losing focus releases Navigator's held inputs.
Large heading errors use larger mouse pulses, with finer small corrections.

LIMITS
- One movement job at a time; up to ten clients can be attached for telemetry.
- F8 must be available globally. Close other Navigator copies if registration fails.
- Updates run every 50 ms; workers stop their input if updates stall for 250 ms.
- Character changes, death, invalid readings, jumps, route deviation or no
  progress stop the test. Each route is limited to 150 yards and 90 seconds.
- The static mesh does not model doors or moving obstacles. There is no combat,
  encounter automation, party following, swimming, jumping or transport support.
- If Navigator is forcibly terminated, its worker cannot release input. If
  movement remains held, press/release W and right mouse inside WoW manually.

MAPS
Select Stormwind area (map 0) or ICC (map 631) manually; live map ID is not read.
The existing package has 30 Stormwind regional tiles and 70 ICC tiles. Keep those
files unchanged. Cyan is the route, amber the goal, white the live position.
Start move always replans from the current position. Sample route clears the
captured goal: capture a real destination again before starting movement.

DIAGNOSTICS AND VALIDATION
Export diagnostics records positions, facing, mouse pulses, queued-message count,
Windows errors, pending releases and stop reasons. It includes character names
but no credentials. Source, build scripts and test details are in the GitHub
repository. See VALIDATION.txt for completed tests and live-test limitations.
