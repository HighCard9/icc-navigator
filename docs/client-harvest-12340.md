# DLL harvest: 3.3.5.12340 interact call

The input helper accepts either allowed `Wow.exe` SHA-256:

- `6072548451b2473688e66a3c553bd7ce80f3f31fa951794a633712d8f054e6b1`, inspected 2026-10-12
- `bf644876709c591acc17c0da8cdf1814edcc9f1e6bc109a8c0d5c38c79dc953c`, the owner's running client, image base `0x00400000`

Any other hash is refused before the DLL is injected. Harvest then stays on the camera right-click path.

## Verified functions

Both addresses are in `.text`. The bytes below were read from the owner's `Wow.exe` on disk through PE section mapping.

| Address | Function | Bytes at the address |
| --- | --- | --- |
| `0x00711140` | `CGGameObject_C::OnRightClick` | `57 8B F9 8B 8F A0 01 00 00 8B 01 8B 50 18 FF D2 84 C0 74 43 56 6A 00 6A 00 6A 01 E8 E0 24 E1 FF` |
| `0x004D4DB0` | `ClntObjMgrObjectPtr` | `55 8B EC 64 8B 0D 2C 00 00 00 A1 BC 39 D4 00 8B 14 81 8B 8A 08 00 00 00 83 EC 08 85 C9 74 2D 8B` |

`OnRightClick` starts with `push edi; mov edi, ecx`, which fits a thiscall entry. The object lookup starts with a standard frame and a TLS read. A 2019 decompilation of this same 12340 address describes `int __cdecl GetObjectByGuid(__int64 guid, int typemask)`. The DLL calls it as cdecl with the GameObject typemask `0x20`.

Before each call, the DLL compares those live bytes in the process. A mismatch returns `live prologue did not match` and Navigator falls back to right-click.

## Runtime path

The harvest command runs on the existing window-thread timer. The DLL checks that the GUID exists, is type 5, and is within 5.5 yards, resolves the object with `ClntObjMgrObjectPtr`, confirms the returned pointer is that GameObject, and calls `OnRightClick`. Navigator waits briefly for loot or despawn. If that does not happen, or the toggle is off, it uses the camera right-click. Diagnostics record the method and the reason.

## Safety

- The helper hash check still gates injection.
- F8, the 350 ms heartbeat watchdog, and pointer restoration are unchanged.
- Harvest-only attachment does not replace cursor or key pointers and does not swallow window messages.
- No protected Lua call and no disk patch.
