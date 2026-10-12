# ICC Navigator

Windows navigation prototype for WoW 3.3.5a build 12340.
Version **0.6.0 experimental** adds a native background input bridge for the exact inspected client executable. **Live Windows/WoW operation has not been verified.**

## What changed

The user tested 0.5.0: four window messages were queued, facing did not change, and the turn check correctly prevented W. Inspection of the supplied executable found that its mouse handler reads the physical cursor instead of posted coordinates.

The new background mode loads `ICCInput32.dll` into the selected client's window thread using `ICCInputHost32.exe`. It queues W and relative mouse events on that thread, and temporarily substitutes the client's cursor/key API pointers with virtual state. This is in-process input control and changes pointers in the running client; character telemetry remains read-only. The game executable on disk is not modified. The helper rejects executables whose SHA-256 differs from the inspected file.

**CTM remains removed.** Foreground W/right-mouse movement remains available. Background mode still requires both turn directions to respond before W starts. A successful build or turn check does not establish cursor isolation or reliable native cleanup; those need the live test in [README.txt](README.txt).

The adapter holds a reference to its DLL until WoW exits, so callbacks cannot point into unloaded code. After normal stop, it restores its pointer substitutions and becomes dormant. Restart WoW before replacing the DLL with a newer build. It does not attempt to bypass blocked DLL loading or alter security checks.

## Build

Install Zig **0.13.0**, put it on PATH, and run `build-windows.cmd`.
The three required outputs are `ICCNavigator.exe` (64-bit), `ICCInputHost32.exe` (32-bit), and `ICCInput32.dll` (32-bit). Keep all three together with `data/`. No Python, .NET, or WRobot runtime is required.

Copy `data/mmaps/` from the complete package when building a fresh checkout. Map binaries are excluded from Git; provenance is in `data/`.

Run `bash check-linux.sh` with GCC and map data to exercise both meshes, client-state reading, 105 steering simulations, and the existing turn-response probe. These tests do not execute the Windows bridge. See [VALIDATION.txt](VALIDATION.txt) and [client input findings](docs/client-input-12340.md).

## Limits

One movement job at a time; up to ten clients for telemetry. Short ground routes only, at most 150 yards and 90 seconds. No combat, encounter automation, swimming, jumping, transport support, or dynamic obstacle avoidance. Background tests stop when the target becomes foreground or minimized. F8 and heartbeat checks request release; a frozen game thread cannot execute a release until it resumes.

Original source retains the [MIT license](LICENSE.txt); Detour retains its own license. Game-derived maps are outside that license. The uploaded game executable and WRobot binaries are not distributed. See [SOURCES.md](SOURCES.md).
