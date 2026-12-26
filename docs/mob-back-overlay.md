# Mob back overlay

Standalone visuals for WoW 3.3.5a build 12340. `MobBackOverlay.exe` attaches to a running client and loads `MobBackVisuals32.dll`. The DLL reads nearby unit position and facing, then draws a semi-transparent red annular sector on the ground behind each selected mob.

This tool does not move the character, post keys, harvest, attack, or change combat state.

## Use

1. Keep `MobBackOverlay.exe` and `MobBackVisuals32.dll` in the same folder.
2. Start the 12340 client in windowed or borderless mode and enter the world.
3. Run `MobBackOverlay.exe`, refresh the client list, and click **Attach**.
4. Leave **Overlay on** checked. Choose **All nearby mobs** or **Current target only**.
5. Adjust range (8–80 yards) and rear arc (90–180 degrees). The default arc is 160 degrees behind the mob.
6. Click **Stop** or close the window to unhook EndScene and release the message hook.

The red cutout is the rear melee wedge: inner edge near the mob's bounding radius, outer edge at combat reach plus about 2 yards. Points behind the camera are clipped so lines do not stretch across the screen.

## Limits

The overlay draws on the back buffer and does not use the game depth buffer, so the wedge can appear over models or walls. Exclusive fullscreen is not supported. Live 12340 drawing still needs a Windows client test.
