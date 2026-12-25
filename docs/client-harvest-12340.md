# DLL harvest investigation: supplied 3.3.5.12340 executable

The input helper already refuses any `wow.exe` whose SHA-256 is not
`6072548451b2473688e66a3c553bd7ce80f3f31fa951794a633712d8f054e6b1`.
That binary was inspected on 2026-10-12 and is not redistributed. See
[client-input-12340.md](client-input-12340.md).

## What this build verified

This environment did not contain the inspected `wow.exe`. The harvest command
therefore does **not** call a client interact function. Public 12340 maps name
`CGGameObject_C::OnRightClick` at `0x00711140` (`thiscall`, object pointer in
ECX) and `ClntObjMgrObjectPtr` at `0x004D4DB0`. Those addresses were not
re-read from the hash-checked executable here, so they are not used.

The DLL still accepts a harvest GUID on the window-thread timer, walks the
object manager with the offsets Navigator already uses for the inspected
client, and checks that the GUID exists, is type 5, and is within 5.5 yards.
Because the interact prologue was not verified, a target that passes those
checks returns `interact call not verified on this client`. Navigator then
falls back to the camera right-click path.

## Safety

- The helper hash check still gates injection.
- F8, the 350 ms heartbeat watchdog, and pointer restoration are unchanged.
- Harvest-only attachment does not replace cursor or key pointers and does not
  swallow window messages, so Background WASD can keep posting input.
- No protected Lua call and no disk patch.
