# ICC Navigator

Windows navigation prototype for the 32-bit WoW 3.3.5a build 12340 client.
Current application version: **0.4.0**.

## Current features

- Read character position, facing and health from attached clients.
- Preview Detour routes in the Stormwind region and Icecrown Citadel.
- Follow short ground routes using W and right-mouse input, with faster large turns.
- Experimental background Click-to-Move mode.
- Global F8 stop and movement watchdogs.

Up to ten clients can be attached for telemetry, but only **one movement job**
can run at a time. Background movement without CTM is a proposed next step;
it is not implemented. There is no combat or raid encounter automation.

See [the user guide](README.txt) for controls, testing and limitations.

## Build on Windows

Install Zig **0.13.0** and put `zig.exe` on PATH, then run:

```bat
build-windows.cmd
```

This creates `ICCNavigator.exe`. No Python, .NET or WRobot installation is
required to run the application.

## Map data

Copy `data/mmaps/` from the existing complete Navigator package into this
checkout's `data/` directory before running the app or full navigation tests.
Keep that directory beside the built EXE. Map binaries are excluded from Git;
the original provenance manifests remain in `data/`. See [data setup](data/README.md).

## Native tests

With GCC and the map data installed, run:

```sh
bash check-linux.sh
```

The checks exercise route generation on both maps, client-state reading,
105 mouse-steering simulations and CTM command failures. Linux tests do not
validate live Windows input or the client's response to CTM.
See [validation](VALIDATION.txt) for what has actually been tested.

## Development priorities

- Test background forward/turn key messages without CTM.
- Verify movement and stopping in the live client.
- Add independent movement jobs for multiple clients after single-client validation.
- Develop encounter state and combat coordination separately from navigation.

## Source and license

Original source and documentation retain the existing [MIT license](LICENSE.txt).
Vendored Detour retains its own license. Game-derived map data is outside the
program's license. WRobot executables and libraries are not included or needed.
See [source provenance](SOURCES.md).
