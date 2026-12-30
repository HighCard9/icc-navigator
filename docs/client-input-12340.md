# Input investigation: supplied 3.3.5.12340 executable

Inspected 2026-10-12. PE32 i386, preferred base `0x400000`, 7,704,216 bytes.
SHA-256: `6072548451b2473688e66a3c553bd7ce80f3f31fa951794a633712d8f054e6b1`.
The binary is user supplied and is not committed or redistributed.

## Evidence and interpretation

The 0.5.0 report showed four successfully queued window messages, unchanged facing
(2.412207 radians), and no W start. This demonstrates failure of that mouse probe;
it does not independently test whether background keyboard messages work.

Static disassembly shows the mouse handler at `0x86a619` obtains cursor position
itself instead of using the posted WM_MOUSEMOVE coordinates. In relative mode it
subtracts a saved center and enqueues type 12. In absolute mode it obtains cursor
position and converts to client coordinates. This explains why posting coordinates
alone is not a reliable source of independent mouse movement.

| Observed address | Role |
| --- | --- |
| `0x868d40` | cdecl event enqueue, five arguments at call sites; first four stored and current timestamp generated |
| `0xd41400`, `0xd41404`, `0xd41408` | read index, write index, 16 slots of 20 bytes |
| `0x868db0` | event dequeue |
| `0x869e00` | native input poll/message pump, called by `0x480410` |
| `0x868c10`, `0xd41590` | dynamic GetPhysicalCursorPos, falling back to GetCursorPos, and cached pointer |
| `0x868c70`, `0xd41594` | dynamic SetPhysicalCursorPos, falling back to SetCursorPos, and cached pointer |
| `0x86a020`, `0xd4156c` | relative-mode transition and mode state |
| `0x869db0` | calculates center, saves it, invokes cursor setter |
| `0xb41834` | higher-level mouse button state |
| `0xc24954` | control object pointer; control flags at object + 4 |

Event kinds observed at native producer and consumer sites: 7 key down, 8 key up,
9 mouse down, 12 relative mouse delta, 13 mouse up. The right mouse button is **4**
in this internal representation (not Win32 MK_RBUTTON=2). W maps through
MapVirtualKey(VK_TO_CHAR) to 0x57. The enqueue function has no synchronization and
updates its write index before finishing the entry; concurrent remote-thread calls
or external ring writes would be invalid. The bridge calls it on the window pump
thread and declines to enqueue into a full ring.

Mouselook uses the physical cursor setter dynamically, so replacing only the
GetCursorPos import or posting more WM_MOUSEMOVE messages would be incomplete.
The prototype replaces the inspected main-image cursor/capture/key imports and
the two dynamic cursor slots, saving the prior pointers for restoration. No
foreground-window spoofing or CTM fallback is used.

The public offset 0x9606e0 advertised as SetFacing in one reference is a Lua/UI
model operation in this executable, not a verified player-facing API. It is not
used. Protected Lua wrappers are not called or modified.

## Native adapter lifecycle

Navigator owns fixed-width shared commands. The 32-bit host validates the exact
on-disk SHA-256 and installs a WH_GETMESSAGE hook only on the selected WoW window
thread. The DLL validates selected in-memory instructions before changing pointers.
Its window-thread timer enqueues input and checks the controller heartbeat/F8/focus.
Native key/button release, zero relevant control/mouse state and an empty event
queue are required before normal pointer restoration is reported complete. Failed
restoration or a delayed release stays pending; no movement flags are forcibly reset.

The DLL is pinned for the client's lifetime to prevent a timer/hook race with
unloading. It becomes dormant after cleanup. Restart the client to load a different
bridge DLL. No game code bytes or disk executable are patched.

## Unresolved live questions

This environment has no Windows/WoW runtime. Native event delivery, mouse-look
activation, physical-cursor isolation, exact thread behavior under load, and release
handling have not been demonstrated live. The bidirectional heading probe is the
first acceptance gate; independent desktop mouse movement and F8/stop tests are
also required. Low background FPS may delay native processing. A frozen window
thread cannot execute its watchdog until it resumes. Ten-client control is not
implemented.

Windows API references: [SetWindowsHookExW](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowshookexw),
[SetTimer](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-settimer),
[GetModuleHandleExW](https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-getmodulehandleexw).
