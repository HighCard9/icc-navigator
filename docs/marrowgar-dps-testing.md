# Marrowgar DPS movement test — 0.7.2

This is the first movement-only single-DPS controller. Use your existing two-account PTR setup: manually tank on the god-mode account and attach Navigator to the DPS account. The user reports 0.7.1 mostly works, with problems when the boss overlaps the DPS during Bone Storm and slow flame reactions. This patch targets those cases and still needs live verification. The working native W/mouse input bridge is unchanged; CTM is not used.

## 0.7.2 reaction changes

The emergency controller runs before attack-position planning, using the freshest completed scan. A predicted/observed trail within 4.25 yards or a storm boss within 4.5 yards triggers it. It searches short exits with at least 4.75 yards of trail clearance and, during storm, at least 7 yards from the boss. It favours estimated travel plus turning time and keeps the selected goal while its path remains usable. It can give up attack range. A 250 ms clear-state hold prevents immediate oscillation back into routine positioning.

Inside 2 yards of the boss centre, tiny server position changes must not flip the escape bearing. The character commits to its validated exit; it also does not continually face the boss while almost coincident with him. Outside that centre region, paths avoid cutting closer through the storm boss.

Trail sections belonging to the same emitter now form one hazard. Previously, movement out of one section could look like entry into a different section of the same continuous flame, blocking an otherwise valid exit. An emergency escape can leave overlapping flames that already contain the character. It cannot enter a new emitter's flame or re-enter one after leaving it. Endpoint and route still require ground-mesh checks.

Scans are requested at 50 ms intervals while DPS is active; routine planning uses 200 ms and emergency decisions use each movement tick. These are requested scheduling intervals, not guaranteed end-to-end reaction times. Reads and background mouse response add latency. Map repaint stays at 200 ms. The five-second initial/lost-history observation window remains; a short partial scan now pauses only until trustworthy observations return. Diagnostic history holds up to 400 frames and 20 seconds, including scan-age and emergency status in the movement log.

For testing, let Marrowgar move onto the DPS once and observe whether ESCAPE produces a stable outward movement. Then watch one flame reach a holding DPS: ESCAPE should take priority without waiting for a new attack position. If either case fails, stop and export diagnostics immediately so the short event remains in the capture.

## Startup rejection found in the first export

The 0.7.0 export showed a healthy DPS character at (0,0,4), 113 nearby NPCs visited but all positioned NPCs filtered out, and one skipped NPC. Startup was rejected before the input bridge started. The coordinates are consistent with a relative position while attached to a Bone Spike/vehicle; the old export did not include a transport GUID, so that cause cannot be confirmed from that capture alone.

0.7.1 checks the transport GUID before accepting world coordinates. Free the character or reset the fight and start on the floor. This patch does not make an impaled character able to walk. If the same refusal occurs on the floor, export again: transport state, scan origin, rejected NPC details and a retained boss observation now identify the actual failing check.

Startup failures have a specific dialog. A known stable unrelated NPC with invalid positioning no longer invalidates boss/flame coverage. Unreadable or changing identities and failures reading Marrowgar or Coldflame still block control.

## Run

1. Extract the whole ZIP to a new folder and run ICCNavigator.exe. Close older Navigator copies.
2. Attach the DPS client's PID, select its roster row and choose Icecrown Citadel.
3. Stand still on Marrowgar's floor, preferably behind him, within 40 yards. Disable autorun and close chat. Keep W bound to Move Forward.
4. Target Marrowgar manually. Use your rotation or manual abilities; Navigator does not target or cast.
5. Select background native W + mouse, then Start Marrowgar DPS (5s). No captured destination is required.
6. Keep the desktop mouse still until the turn-response check finishes. Then control the tank account. Keep the controlled DPS client in the background and unminimized. Focusing that DPS client stops background input.
7. The status should progress from waiting for combat/history to Normal or Bone Storm. Allow five seconds after combat begins or interrupted observations. The cyan route and destination show the current plan.
8. Press F8 or Stop to release control. After an unexpected pause, stop and export diagnostics; send the JSON with a short description of the boss phase.

Start by checking F8, normal positioning, one Bone Storm transition, flame avoidance and the return to normal positioning. Damage abilities and spike handling are separate from this test.

## Behavior

Normal positions are 1.5–4.5 yards behind the boss's centre, with a 5-yard holding tolerance. The normal planner excludes the nearby frontal sector. If starting in front leaves no permitted route, it holds; manually place the DPS behind the boss and retry.

Storm positions begin 4.5 yards from his centre, with an outer search radius derived from his reported combat reach plus 2 yards, capped at 12. The score prefers about 8 yards when reach permits. These are positioning estimates, not verified spell/melee range checks. Safety takes priority over remaining in attack range. Holding faces the boss; movement faces its next waypoint. Boss movement can take him out of range temporarily.

The planner searches a bounded 64-yard local grid and re-evaluates about every 200 ms. Each edge must pass the navmesh and estimated flame checks. The emergency controller can leave flames already containing the character; the controller never intentionally crosses a clear-to-burning path to reach a clear destination. If no suitable path exists, W stays released.

Estimated Coldflame exclusion is 4 yards from observed trail segments (3-yard footprint assumption plus 1-yard buffer). The 3-yard baseline matches AzerothCore's spell correction; it is not a measurement of this server or Warmane. At least five seconds of history is retained for avoidance, even if the display is off or set to three seconds. Longer display history also lengthens avoidance. Recently moving emitters add a 0.6-second extrapolation, capped at 6 yards, using movement rather than facing. Unobserved/teleported emissions cannot be reconstructed; visual agreement is still required.

Bone Storm is detected from aura 69076 on Marrowgar. There is no cast-warning anticipation. Aura reads must be coherent; unknown state is never treated as normal. This build's layout was checked against the supplied exact 12340 executable, not guessed from another client.

## Stops and pauses

- Invalid player, death, changed character, unexpected position jump, input failure, F8 or ten minutes of operation stops control.
- No forward or turning progress after three seconds of commanded activity stops control. Replanning does not reset those watchdogs.
- Boss death, identity change or observed combat exit stops control.
- Missing boss state, scans older than 750 ms, incomplete boss/flame scans, excess range or another floor pauses movement. After lost history or a long gap, five seconds of observation rebuilds history; brief partial scans preserve it. Out-of-combat waits before the pull are expected.
- Failed dynamic-object metadata can leave the overall scan PARTIAL while the NPC scan is complete. DPS requires complete traversal and boss/flame coverage; diagnostics separately record overall, NPC and encounter completeness.
- Bone Storm itself still does damage. Flame avoidance is not immunity and this profile does not react to health loss, Bone Spikes or rotation requirements.

## Validation available before your live test

Linux fixtures cover inline/indirect aura tables, corrupt counts, changing aura reads, fresh/stale observations, normal stacking, storm positions, crossing rejection, escape direction, flame prediction, blocked paths and persistent motion watchdogs. A route is also checked against the actual bundled ICC navmesh with estimated crossing trails. Windows x64 cross-compilation succeeds. No Windows/WoW runtime is available in the build environment.
