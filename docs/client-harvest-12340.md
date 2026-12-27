# DLL harvest: 3.3.5.12340 interact call

The input helper accepts either allowed `Wow.exe` SHA-256:

- `6072548451b2473688e66a3c553bd7ce80f3f31fa951794a633712d8f054e6b1`, inspected 2026-10-12
- `bf644876709c591acc17c0da8cdf1814edcc9f1e6bc109a8c0d5c38c79dc953c`, the owner's running client, image base `0x00400000`

Any other hash is refused before the DLL is injected. Harvest then stays unavailable; gathering does not fall back to a camera right-click.

## Verified functions

Both addresses are in `.text`. The bytes below were read from the owner's `Wow.exe` on disk through PE section mapping.

| Address | Function | Bytes at the address |
| --- | --- | --- |
| `0x00711140` | `CGGameObject_C::OnRightClick` | `57 8B F9 8B 8F A0 01 00 00 8B 01 8B 50 18 FF D2 84 C0 74 43 56 6A 00 6A 00 6A 01 E8 E0 24 E1 FF` |
| `0x004D4DB0` | `ClntObjMgrObjectPtr` | `55 8B EC 64 8B 0D 2C 00 00 00 A1 BC 39 D4 00 8B 14 81 8B 8A 08 00 00 00 83 EC 08 85 C9 74 2D 8B` |

`OnRightClick` starts with `push edi; mov edi, ecx`, which fits a thiscall entry. The object lookup starts with a standard frame and a TLS read of the current object manager. The 12340 signature is `CGObject_C* __cdecl ClntObjMgrObjectPtr(uint64 guid, uint32 typemask, const char* file, int line)`. Call sites in this client push `0x14` bytes. A reconstructed body of the same address does not read `file` or `line`, and a two-argument call can still return the object, but the DLL passes a file string and line so the stack matches the client call sites.

The live harvest no longer depends on that lookup. After the object-manager walk finds the GUID, confirms type 5, and checks the 5.5 yard range, the DLL calls `OnRightClick` on that walked pointer. The lookup is still invoked and its returned pointer is logged.

Before each call, the DLL compares those live bytes in the process. A mismatch returns `live prologue did not match` and Navigator retries the DLL harvest.

## Runtime path

The harvest command runs on the existing window-thread timer. Gathering attaches the harvest bridge as soon as Start gathering is pressed and retries with backoff if the helper, mapping, window lookup, or hook is not ready. A pinned DLL from an earlier session accepts the new mapping instead of ignoring the init message. Harvest-only attachment stays alive through warmup and route planning by refreshing the heartbeat on the movement tick, and a harvest-only stop finishes immediately because that attach never owns mouse or key state. Harvest-only attachment does not stop when WoW is the foreground window. The DLL checks that the GUID exists, is type 5, and is within 5.5 yards, then calls `OnRightClick` on the walked object pointer. Navigator waits briefly for loot or despawn. If that does not happen, it retries the DLL harvest. Camera and mouse right-click harvesting are not used. Diagnostics record the GUID, walked pointer, `ClntObjMgrObjectPtr` result, live prologue bytes, thread check, and the sub-step that failed.

Combat at a harvest node uses a separate DLL command. The navigator picks the living unit whose `UNIT_FIELD_TARGET` is the player, the bridge walks that GUID, verifies the unit `OnRightClick` vtable slot already used for skinning, and calls it so the client targets the attacker and starts auto-attack.

## Safety

- The helper hash check still gates injection.
- F8, the 350 ms heartbeat watchdog, and pointer restoration are unchanged.
- Harvest-only attachment does not replace cursor or key pointers and does not swallow window messages.
- Harvest and attack still use native object clicks, not Lua.
- Corpse recovery is a separate mailbox documented in `docs/client-recovery-12340.md`.
- No disk patch.
