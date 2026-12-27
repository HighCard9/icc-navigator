# DLL corpse recovery: 3.3.5.12340 Release Spirit and Accept Revive

Navigator 0.22.1 recovers an outdoor gathering death without an addon, macro, or recovery keybind. `ICCInput32.dll` runs the client calls on the hooked WoW window thread, using the same mailbox pattern as DLL harvest.

## Commands

| Mailbox | Value | Client call |
| --- | --- | --- |
| `recoverCmd` | 1 | `RepopMe()` |
| `recoverCmd` | 2 | `RetrieveCorpse()` |

Navigator increments `recoverSeq`. The DLL writes `recoverResult` and copies the sequence into `recoverApplied`.

## Verified function

| Address | Function | Bytes at the address |
| --- | --- | --- |
| `0x00819210` | `FrameScript_Execute` | `55 8B EC 51 83 05 A0 13 D4 00 01 A1 9C 13 D4 00` |

The call is `void __cdecl FrameScript_Execute(const char *script, const char *name, int tainted)`. The DLL passes the script, `"ICCInput32"`, and `0`.

Before each call the DLL:

1. Confirms it is on the window/timer thread.
2. Walks the local player with the same 12340 object-manager offsets Navigator already reads.
3. Requires health 0 and no ghost flag for release, or `PLAYER_FLAGS` ghost bit `0x10` at descriptor `+0x258` for retrieval.
4. Compares the live `FrameScript_Execute` prologue. A mismatch returns `FrameScript_Execute not verified on this client` and does not call into the process.

A missing player, a living character, or a call with no death/recover dialog returns a result code. The DLL does not crash the client in those cases; the Lua functions themselves no-op when the client refuses the action.

## Runtime path

Gathering keeps the DLL steering bridge attached. On death, `CorpseRun` owns steering. Release and retrieve requests are logged with the command, result, player health, flags, thread check, and live prologue bytes. F8, Stop gathering, a closed WoW window, and the heartbeat watchdog still end the bridge.

The helper hash check still gates injection. No disk patch is used.
