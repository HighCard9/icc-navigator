# World overlay test — 0.8.0

1. Close old Navigator copies, extract this whole package to a new folder, and run ICCNavigator.exe.
2. Use WoW windowed or borderless with the default WorldFrame. Attach/select the desired PID. Check the character name/position first.
3. Enable **In-game overlay (selected client)**. Movement can remain stopped. The overlay controls and status appear directly above the map.
4. A small white ring marks the character feet; a cyan ring is the selected 5–40 yard reference distance. Turn the camera left/right, pitch up/down, zoom in/out, then resize and move the game window. Both rings should stay anchored to the character. Check on flat ground first.
5. In Stormwind, enable **Show nearby NPC IDs** to show estimated melee boundaries for up to 12 NPCs within 45 yards. Friendly guards are included: these are not hostile/aggro indicators.
6. In ICC, Marrowgar has a dashed orange melee estimate and a phase label when his state is readable. Blue rails/faint fill reconstruct the estimated Coldflame footprint. Trail labels count down the newest displayed section of each labeled emitter; older sections expire sooner. Bright small circles identify current emitters, not a continuously refreshed damage footprint.
7. When movement runs, green indicates its current planned route and destination. Background movement still requires the controlled game to stay in the background; you can watch the overlay without activating that window. F8 stops movement; untick the overlay separately to hide graphics.
8. Alt-tab to an unrelated app over WoW: graphics should remain below that app. Minimize WoW: they should disappear. Restore: they should return. Click and right-drag through visible graphics to confirm normal mouse control when movement is stopped.
9. If alignment or visibility is wrong, export diagnostics and send a screenshot including the game window and Navigator overlay status. Include display resolution and Windows scaling if alignment changes between monitors.

## What the graphics mean

Cyan is a world-distance reference, independent of class, talents, hitbox or spell selection. Dashed orange estimates stationary melee reach using observed NPC combat reach plus 2.8333 yards for a standard-size player, with a 5-yard minimum. It does not account for changed player size, movement leeway, line of sight, facing or individual abilities. Estimated Coldflame has a 3-yard half-width and the selected trail lifetime (default 5 seconds). The movement planner uses its own larger margin; these controls do not change avoidance. Bone Storm still deals damage between flames.

No profiles for other bosses, spell-cast telegraphs, terrain occlusion, arbitrary spell targeting circles, custom WorldFrame layouts, exclusive fullscreen, or simultaneous multi-client overlays are included. Only observed/inferred Marrowgar hazards are drawn. Overlays can appear on top of game menus and models; turn the overlay off when unwanted. Rendering work is bounded to 512 recent trail sections and approximately 12 ms of trail drawing per frame; very dense history may be incomplete. No displayed shapes is not evidence of safety.

## Read-only camera implementation

Offsets were checked against the supplied 12340 executable. 0x4F5960 resolves [0xB7436C]+0x7E20. 0x4F6650 reads camera position at +8. Base camera virtuals 0x5FEE70/80/A0/C0 expose FOV +0x40 and forward/left/up at +0x14/+0x20/+0x2C. Derived camera getters 0x600C20/CC0/D60 use those axes when its transport GUID at +0xA0 is zero; transported cameras are suppressed. Derived FOV 0x5FF500 adds +0x138. 0x607CB0 supplies FOV*0.6, near +0x38, far +0x3C and aspect +0x44 to 0x6BF370; the projection then uses tan(verticalFOV/2).

Reads check supported camera vtables, pointer stability, finite values and orthonormal axes. The projection clips lines against the near and four side planes before division. Rendering uses a separate owned WS_EX_LAYERED/TRANSPARENT/NOACTIVATE window with a reusable premultiplied-alpha surface. No client renderer hook, projection write or game function call is added. Window placement and camera alignment require live Windows verification.
