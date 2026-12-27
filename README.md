# ICC Navigator

Windows navigation prototype for WoW 3.3.5a build 12340.
Version **0.22.1** adds outdoor corpse-run recovery and a water-surface flight floor. Release Spirit and Accept Revive run only through `ICCInput32.dll`. No in-game addon, macro, or recovery keybind is used.

## Outdoor corpse run in 0.22.1

Enable **Corpse run** on the Gather tab, then start a DLL-steered outdoor route. On death Navigator records the corpse position, asks the injected 32-bit DLL to call `RepopMe()`, walks the ghost back on the navmesh, and asks the DLL to call `RetrieveCorpse()` within 15 yards. After 700 ms of living health it rejoins the nearest route point. F8 or Stop gathering ends recovery and detaches the bridge. The DLL stays attached through death, release, ghost walk, and revive, and reattaches if the mapping drops.

Release waits 800 ms so the death position can be recorded, then retries up to four times. Retrieval retries every 2 seconds while the ghost is near the corpse. Navigator stops after 20 seconds awaiting release, 30 seconds without walking progress, 150 seconds near the corpse, or 10 minutes overall.

Install matching MAPS v10 terrain tiles with liquid data. With those tiles the cruise floor is eight yards above the higher of the ground and the liquid surface. A separate two-yard minimum protects node approaches.

Version **0.20.1** keeps the flying gather loop and adds a spatial world over TrinityCore `maps/*.map` terrain plus VMaps. Flight uses a bounded local corridor, takeoff stall escape starts before the flying flag, landing columns reject holes and liquid, and ground pursuit refuses cliff and hole chords. Diagnostics record `spatial_probe`, `spatial_source`, `terrain_status`, and `terrain_z`.

## Flying routes in 0.19.0

Load a WRobot `<GathererProfile>` XML file, or click **Sholazar fly** for the bundled Northrend loop in `data/routes/sholazar_flying.xml`. Waypoints tagged `Flying` or `CanFlyTo` switch gathering into flight mode and keep the original XYZ path instead of snapping it onto the ground mesh. Bind a flying mount to the mount key. Space is Jump/Ascend and X is Sit/Descend. The navigator mounts, takes off, climbs clear of trees, then yaws and ascends/descends toward lookahead waypoints. Ground Detour replans, airborne jump holds, and jump-unstick loops stay off while flying. A snag backs off and climbs, then resumes. Nodes under the cruise path are scanned by horizontal range. Gathering descends to a safe hover, lands, harvests through the DLL, remounts, takes off, and rejoins the forward flying loop. Diagnostics record `flying`, pitch, flight sub-state, 3D waypoint distance, and takeoff/descent/stuck events.

## Gathering in 0.18.0

Approach points sit 2.0–3.0 yards from the node, with a 3.5–4.5 yard fallback only when closer ground is unwalkable. Node arrival requires 3D distance ≤ 4.5 yards, matching the DLL interact check that already uses 3D range. `HarvestOutOfRange` starts a short step-closer walk toward the node instead of standing still. DLL harvest retries wait until the character has moved closer or about 500 ms have elapsed, and a dropped target clears the retry so guid=0 calls cannot fire. Harvest watchdogs use wall-clock progress and still expire if a cast or loot flag stays set. Replans wait until the character is grounded after a jump. Node combat steps toward an attacker who is outside melee range. Diagnostics record player/node XYZ, 3D distance, DLL measured range, and any movement-update gap over 1.5 seconds.

## Outdoor movement in 0.13.0

Click-to-move and gather now share one 50 ms controller: bend-aware lookahead, along-track waypoint progress, WASD holds instead of sub-tick pulses, and unstick that can jump again after a later snag. Outdoor routes keep about 1.25 yards of wall clearance on wide sections and narrow only at a local pinch. Loading nearby tiles no longer evicts the rest of the active corridor.

Gathering routes the entire closed patrol loop through the same Detour + clearance pipeline as click-to-move, then walks that cached navmesh polyline. Node detours and rejoins are full routes onto the routed loop, planned once per phase. Jump fires only after W has been held and the character stays aligned without moving for about 0.9 seconds. Export diagnostics writes a timestamped JSON file with a movement summary, 60 seconds of ticks, events, and per-route/loop planning details. A rolling log is kept in `logs/navigator-YYYYMMDD.log` next to the executable.

## VMap obstacle detection

Fences, posts, and many M2 doodads are absent from the outdoor navmesh. When
TrinityCore 3.3.5a vmaps are in `data/vmaps/` or `vmaps/`, each movement tick
raycasts at knee and waist height about 3 yards ahead. A tall hit steers around
the obstacle and replans. A low hit is jumpable only after the existing stall
rule: W held, facing the aim point, and less than 0.5 yards of movement for
0.9 seconds. Route segments are also rejected when they cross a vmap obstacle.
Missing vmaps leave a status hint and fall back to navmesh movement.

Produce the vmaps with TrinityCore `vmap4extractor` and `vmap4assembler` from
the owner's 3.3.5a `Data` folder, then copy the `vmaps` directory next to the
executable. See `data/README.md`.

Part 2, not shipped here: regenerate outdoor `.mmtile` files with doodad
collision baked in. Use TrinityCore 3.3.5 `mmaps_generator` with the matching
vmaps so Recast voxelizes those models, and keep the generator-v5 `.mmap` /
`.mmtile` layout Navigator already loads. Until that dataset exists, the
runtime raycast is the fence check.

## Outdoor WASD reliability in 0.12.1

- Live outdoor replans no longer fire every 1.2 seconds while the character is already on-route. Recovery still runs for off-route slips, hill/ledge Z-drops, sustained forward-guard blocks, and genuine stalls. A 1.5 second replan cooldown and a multi-second stuck window stop false `"still stuck after multiple live replans"` trips while sprinting.
- `follower.replace` skips leading waypoints that sit behind or within about 4 yards of a moving character, so a freshly snapped Detour path cannot reverse pursuit.
- Background WASD waits about 100 ms after releasing A/D before another pulse, uses a wider deadband, and ignores a single >90° noisy reverse frame.
- Brushing a tree-trunk navmesh cutout outdoors no longer hard-stops immediately. Nearby walkable ground is snapped and the route is rebuilt; ICC still stops at once if the live position leaves the indoor mesh.
- Jump is reserved for a real stall: W held, facing within about 25° of the aim point, and less than 0.5 yards of movement for 0.9 seconds. One jump per stall, then a sidestep, with a cooldown between jumps. Turning in place, withheld W, harvest, and mesh-edge blocks alone do not hop.
- Extra `ICCNavigator.exe` copies can still Start Move / Start Gather when F8 `RegisterHotKey` is already owned; every instance polls F8 on the movement timer.

## WoW world map artwork in 0.12.0

Run `ExtractWowMaps.exe` against a 3.3.5a `Data` folder to stitch the client's world-map BLP tiles into `data/worldmaps/`. Each PNG composites the `WorldMapOverlay.dbc` explored terrain, roads, and towns onto the base zone art. Navigator then draws the active continent map first and, when zoomed in or the player is inside a zone, overlays the matching zone maps using `WorldMapArea.dbc` bounds. The existing canvas still puts north (`+X`) up and west (`+Y`) right, so the artwork is mirrored to keep Stormwind, Tarren Mill, Orgrimmar, Shattrath, Dalaran, routes, and gather nodes aligned with clicks.

Use **WoW map: Auto (Continent + Zone)**, **Continent Only**, or **Off**, and **Show Navmesh Wireframe** to keep or hide the gray mesh. If `data/worldmaps/` is missing, the navmesh canvas stays available and a status hint is shown. Click-to-move and patrol loops still convert screen coordinates through the same world transform.

## Background WASD and outdoor recovery in 0.11.0

Choose **Movement: Background WASD (PostMessage)** to walk with posted `W`/`A`/`D` keys. This mode never calls `SetForegroundWindow` or `SendInput`, so the selected WoW window can stay unfocused while other clients run. The gather interact key (default `G`) is posted the same way. Foreground W + mouse remains available.

Background WASD is the only movement mode. Keyboard turning estimates the live A/D turn rate, uses timed pulses with stop anticipation, and keeps `W` held through gentle curves. `F8`, arrival, stop, and client disconnect release every held key.

On outdoor continents, movement toward a clicked destination or gather leg replans from the live position about every 1.2 seconds, and immediately after an off-route slip, Z-drop, brief stall, or forward-guard block. Waypoints are replaced in place so `W` can stay down when the new heading is still aligned. Hard-stop happens only after repeated replan failures, a stuck recovery loop, or `F8`.

Outdoor destination clicks load tiles around the goal and along the start-to-goal corridor first. Clicks up to about 20 yards from walkable ground, including roofs, canals, trees, and steep banks, snap to the nearest street or terrain instead of failing with `Endpoint is too far from walkable ground`.

## Herb and ore gathering in 0.10.0

Attach a character on map 0, 1, 530 or 571. Load the **Hillsbrad loop** preset or click **Draw loop** and place a closed waypoint loop on the map. Choose Herbalism, Mining, or Both, set the interact key (default `G`, bound in WoW to Interact with Mouseover), and optionally set the mount key to the same key bound in WoW. Leave the mount key empty to disable auto-mounting. Then **Start gathering**. If a mount key is set, gathering dismounts on arrival, harvests, then remounts after loot and any extra vein taps before rejoining the loop. Mount and dismount use the configured key through the same PostMessage/key-input path as interact.

Harvest via DLL asks the injected bridge to find the GameObject on the client window thread and call OnRightClick on that object pointer, but only when the live prologues match. Gathering loads that harvest bridge automatically, including during the start countdown, and retries attach if the helper, mapping, or hook is not ready. Harvest-only attachment stays up when WoW is focused. Harvesting uses that DLL path only; a failed, mismatched, or unconfirmed call is retried through the DLL and never falls back to a camera or mouse right-click. The scanner reads Type 5 GameObjects from the 12340 object manager, filters Peacebloom through Frost Lotus / Lichbloom / Icethorn and Copper Vein through Titanium Vein, and walks to a point 2.0–3.0 yards from the node. Click-to-Move is not used. Mining veins are re-tapped up to four times while they remain usable. If combat starts at a node, gathering dismounts, startattacks the unit hitting the player, faces that unit, waits for combat to end, then harvests the node again through the DLL.

The patrol is a closed loop parameterized by arc length. After a harvest the character rejoins on a forward diagonal, never by snapping back to the leave point. F8 stops gathering.

## Outdoor continents in 0.9.0

Select Eastern Kingdoms (map 0), Kalimdor (map 1), Outland (map 530), Northrend (map 571), or Icecrown Citadel (map 631). Attach a character, click the map to place a destination marker, then **Start move**. The route is planned from the live player position and walked with Background WASD. Click-to-Move is not used. Outdoor map clicks snap to the walkable height at that `(x, y)`, preferring the layer nearest the player. Narrow outdoor passes fall back from 1.25-yard clearance to 0.6 yards and then the walkable centerline.

Outdoor meshes load tiles around the player, the visible map, and the current route so a full continent does not have to sit in memory at once. The bundled Stormwind subset in `data/mmaps` still works when a full Eastern Kingdoms drop is absent. If both exist, the dataset with more map-0 tiles is used.

There is no total trip-time cap. Movement still stops on F8, a 3-second stall or failed turn, leaving the planned route, or losing the selected mesh. ICC and the Stormwind subset keep the 150-yard movement limit. Outdoor continents allow routes up to 4000 yards.

## Faster turning in 0.8.2

- Calibrated turns over about 20 degrees request 90% of the remaining angle, capped at 1.2 radians and the existing bridge limit of 120 mouse pixels per pulse. Large turns therefore use a few larger corrections instead of many small ones.
- Small-angle corrections remain conservative. Background mode uses its existing bidirectional startup calibration; foreground mode starts small and learns sensitivity from responses.
- Only one pulse may await facing feedback. A changing response must settle before gain is updated or another pulse is issued; W remains blocked while a significant turn is unconfirmed, even if the target changes.
- Existing pre-turn braking, path/obstacle checks and F8 stop remain. Input helper/DLL are unchanged.
- In synthetic tests at 0.006 radians/pixel with 50 ms updates, stationary 90/180-degree turns settled in 350/650 ms, excluding startup and pre-turn braking. Live performance depends on sensitivity, input latency and frame rate.

## Window lookup fix in 0.8.1

Fixes a false minimized message caused by matching only the exact `GxWindowClass` name. Stock 12340 uses renderer suffixes such as `D3d`, `D3d9Ex` and `OpenGl`. The lookup is scoped to the selected PID, supports these names and falls back to a unique visible main window. Missing, hidden and genuinely minimized windows get distinct messages; diagnostics record the enumerated classes and states.

## In-game overlay in 0.8.0

Use windowed or borderless WoW, attach/select your character, and tick **In-game overlay (selected client)**. You can test visuals without starting movement. See [overlay testing](docs/overlay-testing.md).

- Camera-aligned player range guides: 5, 8, 10, 20, 30 or 40 yards. These are reference distances, not a spell-range detector.
- Dashed estimated melee boundaries around Marrowgar; enable **Show nearby NPC IDs** for up to 12 nearby ordinary NPCs with readable combat reach. NPC rings do not indicate hostility or aggro range.
- Fading Coldflame side boundaries, faint fill and estimated remaining trail time. Width is an estimated 3-yard radius; the movement controller separately uses its larger avoidance margin.
- Green active movement path and destination; Bone Storm phase label from the observed boss aura.
- Transparent antialiased rendering at a requested 33 ms interval, following the game client area. It passes mouse input through, does not take focus, and stays below other windows covering WoW.
- Missing/invalid camera or character data, minimized/hidden WoW and mismatched viewport aspect hide the graphics. A status line below the controls explains failures; diagnostics include overlay status and camera parameters.
- This version displays one selected client. Standard full-window WorldFrame required; exclusive fullscreen and modified/cropped WorldFrames are not supported. Shapes do not use the game's depth buffer or conform to sloped terrain, so they can draw over models/walls. Best initial test is the flat Marrowgar room.
- Boss spell profiles beyond Marrowgar are not implemented; dynamic-object positions remain undecoded. A lack of blue marks does not mean a position is safe.


## Emergency reactions in 0.7.2

- Emergency exit selection runs before attack-position planning on every movement tick. It may move out of attack range to get clear.
- When Bone Storm brings Marrowgar within 4.5 yards, it picks and keeps a usable exit; directly under his centre it avoids chasing an unstable facing angle. Normal storm routes avoid cutting through his centre.
- A single emitter's trail sections are treated as one hazard. Overlapping flames already containing the character can be exited without permitting entry into a new flame or re-entry into a trail after leaving it.
- Active DPS requests scans every 50 ms (previously 200 ms); actual availability depends on scan completion. Routine planning runs about every 200 ms. Map repainting stays at 200 ms.
- Brief partial scans pause movement without restarting five seconds of observation. Initial startup and genuinely lost history still require the observation window.
- Escape goals have clearance hysteresis and favour less turning. Emergency turn settling is 80 ms; normal turning remains 180 ms.
- Faster sampling preserves the actual elapsed time between recorded flame positions, preventing inflated velocity predictions. Diagnostic history now holds up to 400 frames / 20 seconds.

## Startup fixes in 0.7.1

- Startup failures now show a readable reason, rather than one combined condition.
- A nonzero transport GUID means the raw unit coordinates are relative; movement is refused with an instruction to leave the vehicle or free the character from a possible Bone Spike. The app does not invent world coordinates or attempt to move an impaled character.
- A malformed, stably identified unrelated NPC no longer blocks the encounter. Unknown identities and missing boss/Coldflame data still block movement.
- Diagnostics retain Marrowgar beyond the ordinary range filter and include transport GUIDs, scan origin, out-of-range counts and individual read failures.
- After a failed start, reset/free the DPS and begin while standing on the floor within 40 yards of Marrowgar. A new export will show the precise remaining blocker if any.

## Marrowgar DPS movement in 0.7.0

Attach the DPS client, select ICC, stand within 40 yards of Marrowgar and click **Start Marrowgar DPS (5s)**. Keep the DPS window unminimized and in the background; manually control your tank in the other client after the initial turn check. **F8 stops both DPS mode and ordinary route movement.**

- Normal phase: find a close position behind Marrowgar, hold and face him.
- Bone Storm: detect his live aura 69076, choose reachable positions between estimated trails near his combat reach, and face him while holding.
- Local paths check flames along the route, navmesh boundaries and a forward movement lookahead. Normal-phase planning excludes the frontal area.
- Avoidance uses at least five seconds of inferred trail history (or your longer selected history), an estimated 4-yard exclusion radius, and a short prediction from observed emitter motion. Displaying less history does not disable avoidance.
- Missing/stale/incomplete boss or Coldflame data releases W. Recovery waits five seconds only when history has been lost. Boss death/combat exit, F8, input faults or stalled movement stop the test.
- Target Marrowgar and handle abilities yourself or with your existing rotation. This build does not select targets, cast spells, free spikes, coordinate tanks, or move multiple clients.

Read [the two-account test instructions](docs/marrowgar-dps-testing.md). The new controller has compiled and passed synthetic/ICC mesh checks, but still needs live Windows and server testing. The existing input bridge is unchanged.

## Coldflame trail history in 0.6.3

- Each emitter leaves its own fading line from observed positions, including after it disappears.
- **Trail history** selects off, 3, 5, 8, 12 or 20 seconds; default 5 seconds follows the user's PTR observation and remains adjustable.
- Individual sections age out independently. A stationary emitter does not keep renewing its old trail.
- Different emitters are never joined. Long observation gaps, large jumps and floor changes break the line.
- Capture export includes the selected history setting and estimated segments.
- In 0.6.3 this was a map preview; 0.7.0 adds estimated avoidance in the opt-in DPS profile. The world overlay is added in 0.8.1.

## Coldflame map preview in 0.6.2

- Select an attached character; **Centre on player** frames its position without changing the route.
- **Show nearby NPC IDs** allows a basic scanner check in Stormwind before ICC access.
- Blue markers show Coldflame trigger NPC 36672 and its facing; purple marks Marrowgar.
- Background scans do not block the movement timer. Stale markers expire after one second.
- **Export diagnostics** includes up to 20 seconds of object observations for the selected client.
- This is detection only: trails show history, not a verified ground-damage footprint or four-ray prediction.
- Dynamic-object spell metadata is recorded, but its coordinates are not yet decoded.

See [Coldflame testing and test-server options](docs/coldflame-testing.md).

## Steering and wall clearance in 0.6.1

- Routes target **1.25 yards of extra clearance from navmesh boundaries**, tapering near captured endpoints. Offset segments are refined and checked; a corner shortcut is accepted only after its whole segment passes. This is sampled mesh clearance, not an exact offset from every visible wall.
- Routes that cannot fit this margin are rejected; no silent wall-hugging fallback is used. Endpoints remain where they were captured.
- Steering uses sensitivity measured by the startup probe and waits for each outstanding correction to show up in facing feedback. Smaller pulses and W hysteresis reduce oscillation.
- Sharp turns release W and allow 180 ms to settle before steering. A forward mesh ray stops movement when the current heading crosses a boundary within 1.1 yards.
- The working 0.6.0 native helper and DLL are unchanged.

## Background input backend

The user tested 0.5.0: four window messages were queued, facing did not change, and the turn check correctly prevented W. Inspection of the supplied executable found that its mouse handler reads the physical cursor instead of posted coordinates.

The new background mode loads `ICCInput32.dll` into the selected client's window thread using `ICCInputHost32.exe`. It queues W and relative mouse events on that thread, and temporarily substitutes the client's cursor/key API pointers with virtual state. This is in-process input control and changes pointers in the running client; character telemetry remains read-only. The game executable on disk is not modified. The helper rejects executables whose SHA-256 differs from the inspected file.

**CTM remains removed.** Foreground W/right-mouse movement remains available. Background mode still requires both turn directions to respond before W starts. A successful build or turn check does not establish cursor isolation or reliable native cleanup; those need the live test in [README.txt](README.txt).

The adapter holds a reference to its DLL until WoW exits, so callbacks cannot point into unloaded code. After normal stop, it restores its pointer substitutions and becomes dormant. Restart WoW before replacing the DLL with a newer build. It does not attempt to bypass blocked DLL loading or alter security checks.

## Build

Install Zig **0.13.0**, put `zig.exe` on PATH, and run `build-windows.cmd` from the repository root. The script needs no extra flags or manual compile steps.
The required outputs are `ICCNavigator.exe` (64-bit), `ICCInputHost32.exe` (32-bit), `ICCInput32.dll` (32-bit), and `ExtractWowMaps.exe` (64-bit). Keep them together with `data/`. No Python, .NET, or WRobot runtime is required. Extract world-map artwork with `ExtractWowMaps.exe` and a 3.3.5a `Data` directory; see `data/worldmaps/README.md`.

Copy `data/mmaps/` from the complete package when building a fresh checkout. Map binaries are excluded from Git; provenance is in `data/`.

### Outdoor mmap files

Drop the TrinityCore 3.3.5a generator-v5 outdoor dataset next to the executable, using one of these folders:

- `data/world/` (preferred)
- `data/mmaps/`
- `mmaps/`

Required files:

- `000.mmap` plus Eastern Kingdoms `000YYXX.mmtile` files
- `001.mmap` plus Kalimdor `001YYXX.mmtile` files
- `530.mmap` plus Outland `530YYXX.mmtile` files
- `571.mmap` plus Northrend `571YYXX.mmtile` files

Keep `631.mmap` and the ICC `.mmtile` files in `data/mmaps/` for Icecrown Citadel. A generator-v15 tile in `data/mmaps` replaces the same tile from `data/world`. Other tiles still load from `data/world` when the two `.mmap` headers share origin, tile size, and maxPolys. After copying the files, start `ICCNavigator.exe`, choose the matching map, attach the character, and click the destination on the canvas.

Run `bash check-linux.sh` with GCC to exercise outdoor profile resolution, lazy tile loading, coordinate conversion, synthetic continent pathfinding, client-state reading, herb/ore filtering, patrol-loop rejoin geometry, gather state-machine transitions, camera-projected harvest clicks, steering simulations, wall/corner driving tests, WorldMapArea.dbc and WorldMapOverlay.dbc parsing, overlay compositing, world-to-screen landmark alignment, BLP2 decoding/stitching, and worldmaps.json fallback. Bundled ICC/Stormwind mesh checks run when `data/mmaps` is present. These tests do not execute the Windows bridge. See [VALIDATION.txt](VALIDATION.txt) and [client input findings](docs/client-input-12340.md).

## Limits

One movement job at a time; up to ten clients for telemetry. ICC and the Stormwind subset keep 150-yard routes. Outdoor continents allow longer ground routes. There is no 90-second trip cap; stall, off-route, F8, and mesh checks still stop movement. Gathering fights only when combat starts at a harvest node: dismount, startattack the attacker, face it, then harvest again after combat. No encounter automation, swimming, jumping, transport support, or dynamic obstacle avoidance. Background tests stop when the target becomes foreground or minimized. F8 and heartbeat checks request release; a frozen game thread cannot execute a release until it resumes.

Original source retains the [MIT license](LICENSE.txt); Detour retains its own license. Game-derived maps are outside that license. The uploaded game executable and WRobot binaries are not distributed. See [SOURCES.md](SOURCES.md).
