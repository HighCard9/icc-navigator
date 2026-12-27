ICC NAVIGATOR 0.22.1 EXPERIMENTAL -- DLL CORPSE RUN AND WATER FLIGHT FLOOR
Outdoor gathering can release, walk the ghost back, retrieve the corpse, and
rejoin through ICCInput32.dll. No recovery addon, macro, or keybind is used.
MAPS v10 liquid tiles raise the cruise floor to the water surface plus eight
yards. Enable Corpse run on the Gather tab before starting a DLL route.

ICC NAVIGATOR 0.19.3 EXPERIMENTAL -- LEVELED FLIGHT Z AND NODE CONTEST SKIP
Flying GathererProfile loads level camera-recorded Z into flat cruise
plateaus. Level flight Z defaults on, and Save leveled XML writes the
converted route. A node with another player within 14 yards is skipped.
Close node combat exits Flight Form before startattack. Takeoff climbs
vertically before moving forward, and a flight stall backs out and climbs.

ICC NAVIGATOR 0.19.2 EXPERIMENTAL -- SMOOTH CRUISE AND SAFE NODE APPROACH
Cruise uses vertical hysteresis instead of single-tick Space/X taps. Node
approach stays at cruise altitude until close, climbs VMap obstacles, and
takes off again if flight ends far from the node. Flight ticks log the real
3D aim point. Distant aggro beyond 10 yards does not stop a node harvest.
In-air pathing probes VMaps and terrain, climbs or sidesteps trees, and
lands on a clear drop-in point. Mining a vein exits Flight Form first;
herbs stay in Flight Form, then mining re-enters the form to take off.

ICC NAVIGATOR 0.19.1 EXPERIMENTAL -- FLIGHT FORM AND FLYING REJOIN
Flight Form counts as flight-ready even when mounted is false. Remount does
not press the form key again. After harvest the navigator takes off toward
the nearest forward waypoint and holds descend through landing.

ICC NAVIGATOR 0.19.0 EXPERIMENTAL -- FLYING GATHER ROUTES
Load a GathererProfile XML flying route or click Sholazar fly. Bind a flying
mount to the mount key. Space ascends and X descends. Flying gather takes
off, cruises the 3D loop, descends to harvest through the DLL, then remounts
and rejoins. Ground routes are unchanged.

ICC NAVIGATOR 0.18.0 EXPERIMENTAL -- 3D HARVEST RANGE AND RETRY BACKOFF
Harvest arrival uses 3D distance and approach points sit 2.0-3.0 yards from
the node. An out-of-range DLL harvest steps closer instead of standing still.
DLL retries wait for movement or 500 ms, and leaving a node clears guid=0
retries. Jump/airborne ticks keep the current route. Diagnostics log 3D
range, node/player XYZ, and movement-loop tick gaps over 1.5 seconds.

ICC NAVIGATOR 0.17.0 EXPERIMENTAL -- HARVEST COMPLETION AND TRAVEL REMOUNT
A successful harvest leaves Harvest even if a vein re-tap cleared the cast
flag. Patrol starts from the live position when the character is off the
loop. Unmounted travel remounts when a mount key is set, with backoff after
a failed mount. Harvest diagnostics count completed nodes separately from
DLL harvest calls.

ICC NAVIGATOR 0.16.0 EXPERIMENTAL -- OUTDOOR GATHER ROUTING STABILITY
Gather node selection rejects huge navmesh detours, committed nodes stay
targeted when they leave the nearby scan, arrival at the approach point
stops per-tick repaths, on-route travel no longer trips false "no forward
progress" replans, and the harvest stop gate does not time out while the
character is already stationary.

ICC NAVIGATOR 0.15.0 EXPERIMENTAL -- GATHER TYPES AND MOB AVOIDANCE
Herbs, mining, treasure chests, and skinning each have a toggle. Nodes and
corpses are filtered by Herbalism, Mining, and Skinning when those skills can
be read. Avoid mobs is on by default: hostile or neutral units raise the cost
of nearby ground, the map draws their aggro circles, and a detour is kept only
when it stays within 1.6x the direct path or 60 extra yards.

ICC NAVIGATOR 0.14.0 EXPERIMENTAL -- FENCES, LOOP POINTS, AND IN-GAME PATH
In-game path discovery runs off the harvest thread and backs off instead of
rescanning every pulse. Harvest steps are written to navigator.log. A patrol
point that is off the mesh is moved to nearby walkable ground, and a leg that
still cannot be routed stays as a dashed segment. After a route is pulled,
each segment is raycast against vmaps at knee height. A low fence raises the
cost of the polys it crosses, and the route goes around when the detour is
under 3x the original length. The log records fence crossings found and avoided.

ICC NAVIGATOR 0.13.0 EXPERIMENTAL -- EXPLORED WORLD MAP OVERLAYS
Re-run ExtractWowMaps.exe on your 3.3.5a client so data\worldmaps PNGs include
WorldMapOverlay.dbc terrain, roads, and towns. The GUI still loads the same
worldmaps.json and map<id>_<Zone>.png paths.

ICC NAVIGATOR 0.13.0 EXPERIMENTAL -- OUTDOOR MOTION CONTROLLER
Click-to-move and gathering share one outdoor controller. Gathering routes
the whole closed patrol loop through Detour, then walks that cached path.
Jump only fires after W has been held and the character stays stuck. Export
diagnostics writes a timestamped movement summary, and logs/ keeps a rolling
navigator log beside the executable.

ICC NAVIGATOR 0.12.1 EXPERIMENTAL -- OUTDOOR WASD RELIABILITY
Straight outdoor walking no longer rebuilds the route every 1.2 seconds.
Tree-trunk cutouts snap back onto nearby ground instead of hard-stopping.
A snag taps jump, then sidesteps if still stuck. Extra Navigator copies keep
Start Move available and poll F8 even when another process owns the hotkey.

ICC NAVIGATOR 0.12.0 EXPERIMENTAL -- WOW WORLD MAP ARTWORK
Run ExtractWowMaps.exe on your 3.3.5a Data folder to fill data\worldmaps.
The outdoor canvas then shows continent and zone maps under routes and markers.
Auto / Continent Only / Off and Show Navmesh Wireframe are on the map toolbar.
If worldmaps are missing, the navmesh canvas remains and a hint is shown.

ICC NAVIGATOR 0.11.0 EXPERIMENTAL -- BACKGROUND WASD AND OUTDOOR RECOVERY
Choose Background WASD (PostMessage) to steer unfocused WoW clients with W/A/D.
Outdoor trips replan after hill slips. Distant outdoor clicks snap up to 20 yards
onto walkable ground after loading destination and corridor tiles. F8 stops.

ICC NAVIGATOR 0.10.0 EXPERIMENTAL -- OUTDOOR GATHERING
Load the Hillsbrad loop or draw a closed patrol on maps 0/1/530/571.
Start gathering to scan herb/ore GameObjects, walk with Background WASD,
and harvest through the DLL. Camera right-click harvesting is not used.
No Click-to-Move. F8 stops.

ICC NAVIGATOR 0.9.0 EXPERIMENTAL -- OUTDOOR CONTINENT NAVIGATION
Select maps 0, 1, 530, 571 or 631. Click the map to place a destination and
Start move from the live player position. Outdoor tiles load around the route.
W + right-mouse steering remains; CTM is not used. No 90-second trip cap.

ICC NAVIGATOR 0.8.2 EXPERIMENTAL -- FASTER TURNING IN 0.8.2
Large calibrated turns use bigger mouse pulses, then small final corrections.
W stays released while a significant pulse awaits settled facing feedback.
Background startup still calibrates both directions. No setting change needed.
The working input helper/DLL, pre-turn brake, obstacle checks and F8 stop remain.
Test a short route with a 90-degree corner first, then Marrowgar.
If it overshoots, stalls or resumes W too early, press F8 and export diagnostics.
Synthetic stationary turns took about 350 ms for 90 degrees and 650 ms for
180 degrees at 0.006 rad/pixel and 50 ms updates (braking/startup excluded).
This is not a guaranteed live timing or a single-frame snap.

WINDOW LOOKUP FIX IN 0.8.1
Recognizes D3d/D3d9Ex/OpenGl renderer window names and falls back to one
visible main window for the selected PID. Missing, hidden and minimized
windows now have distinct messages; exports include window lookup details.

WORLD OVERLAY
Windows 10/11 x64; exact inspected 32-bit WoW 3.3.5a 12340 client

EXTRACT THE WHOLE ZIP
Keep ICCNavigator.exe, ICCInputHost32.exe, ICCInput32.dll, ExtractWowMaps.exe and data/ together.
Run ICCNavigator.exe, not the helper. Close old Navigator copies first.
Restart WoW before upgrading this bridge after a previous bridge test.
CTM is not included or used. Leave CTM disabled in WoW.

WORLD OVERLAY
1. Put WoW in windowed or borderless mode and attach/select your character.
2. Tick In-game overlay (selected client). You do not need to start movement.
3. Choose a player range guide: 5, 8, 10, 20, 30 or 40 yards.
4. Enable Show nearby NPC IDs for dashed estimated NPC melee boundaries.
5. In ICC, look for blue Coldflame boundaries with fading lifetime labels,
   a dashed Marrowgar melee estimate, and the green active movement path.
6. Turn/zoom the camera and resize/move WoW. The small white ring should stay
   at your character's feet. If it drifts, export diagnostics and send a screenshot.
Untick the overlay to hide it; F8 still stops movement independently.

Range rings are guides/estimates, not proof an attack can land. Blue trails use
an estimated 3-yard radius; movement uses its separate larger safety margin.
Only Marrowgar hazards are supported initially. No depth occlusion or sloped-ground
conformance; shapes can draw over walls/models. Requires the standard WorldFrame.
Exclusive fullscreen is unsupported. The selected client must remain unminimized.
The status line below the overlay controls explains missing-camera failures.
See docs/overlay-testing.md. Windows runtime testing is still needed.

REACTION FIXES IN 0.7.2
Emergency escape takes priority over attack range. Expect ESCAPE in the status
when a flame reaches you or Marrowgar gets too close during Bone Storm.
The controller keeps its exit while usable, instead of repeatedly changing turns.
Active scans are requested every 50 ms; actual delay includes scan completion
and mouse-turn response. Routine repositioning checks every 200 ms.
Brief partial scans no longer restart the five-second observation window.
Same-emitter flame sections are grouped, fixing false barriers at crossing trails.
The input helper/DLL are unchanged. F8 still stops. New behavior needs a live test.

STARTUP FIXES IN 0.7.1
A failed DPS start now shows the specific reason in a dialog and the status log.
If your character is attached to a vehicle/transport (possibly a Bone Spike),
free it or reset the encounter first. Raw coordinates such as 0,0,4 are relative
in that state and cannot be used as the character's position in the room.
Confirmed unrelated NPC read failures no longer block the Marrowgar profile.
Unknown objects or missing boss/flame data still block it. Export diagnostics
if it refuses to start while you are freely standing on the floor near the boss.

MARROWGAR DPS TEST
1. Attach/select the DPS account and select Icecrown Citadel in the map dropdown.
2. Stand still behind/near Marrowgar, within 40 yards, on the same floor.
3. Target him manually. Your rotation handles attacks; this profile moves only.
4. Choose background native W + mouse and click Start Marrowgar DPS (5s).
5. Keep the desktop mouse still through the initial bidirectional turn check.
   Keep the DPS window unminimized and in the background. Then use the other
   account to tank. Do not bring the controlled DPS client to the foreground.
6. The controller waits for combat and five seconds of flame observation.
   Normal: stack close behind and face the boss. Storm: seek clear nearby spots.
7. Press F8 to stop. Export diagnostics after a problem or phase-transition test.

No destination capture is needed for DPS mode. One account moves at a time.
Avoidance uses estimated trails, at least 5 seconds of history and a 4-yard
exclusion radius. It may pause or sacrifice attack range when no clear path fits.
It does not prevent Bone Storm damage itself or handle Bone Spikes/rotations.
Read docs/marrowgar-dps-testing.md. This controller still needs in-game testing.

COLDFLAME TRAIL PREVIEW
Moving emitters now leave fading lines on the map, retained after they disappear.
Trail history offers off / 3 / 5 / 8 / 12 / 20 seconds. Default 5 seconds follows
the user's visual PTR test; it still needs checking on Warmane.
Each section expires separately; stationary emitters do not refresh old trails.
Select your attached character, choose its map, then click Centre on player.
Tick Show nearby NPC IDs to test the scanner beside Stormwind guards.
In ICC, Coldflame trigger NPCs (36672) are blue and Marrowgar is purple.
Bright blue points show emitters and facing; darker lines show estimated history.
No fire damage radius is measured. Compare the history with visible flames in game.
DPS mode avoids estimated trails. Zero markers does not prove safety.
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
The user has confirmed basic background movement. This release adds the DPS movement controller; the native bridge is unchanged. The user confirmed moving-emitter detection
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
Background WASD is the only movement mode. WoW may stay unfocused.
This retains the previous SendInput W/right-mouse implementation.
F8 or focus loss requests release. Leave your mouse alone during foreground control.

MAPS AND LIMITS
Choose Eastern Kingdoms/Stormwind (map 0), Kalimdor (map 1), Outland (map 530),
Northrend (map 571) or ICC (map 631) manually; live map ID is not read.
Put outdoor 000/001/530/571.mmap files and their .mmtile files in data\world,
data\mmaps, or mmaps. Click the map to place a destination. Start move replans
from the live player position and walks with W + right-mouse steering. No CTM.
One moving client at a time; ten telemetry clients. ICC and the Stormwind subset
keep 150-yard routes. Outdoor continents allow longer ground routes. There is no
90-second trip cap. Stall, off-route, F8 and mesh checks still stop movement.
No combat, raid coordination, swimming, jumping, or moving obstacles.

DIAGNOSTICS
The JSON includes client position/facing, bridge readiness/status, native event
count, cumulative mouse input, control flags, mouse mode, Windows errors and
pending release status. Character names are included; credentials are not.
See VALIDATION.txt for the distinction between completed checks and live testing.
