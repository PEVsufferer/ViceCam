# ViceCam — Architecture

ViceCam 1.0.0: a DX12 free-camera / photo-mode `.asi` plugin, an injector, and a local test host. This document describes the code as built. User-facing controls and configuration are covered in [`README.md`](../README.md).

## 1. Approach: move the game's own camera (Option A)

Two generic approaches were considered for a 6-DOF camera override:

| | **A — profile-driven transform write** (chosen) | **B — intercept view/projection matrices in GPU uploads** |
|---|---|---|
| Mechanism | A per-game INI locates the camera object. ViceCam disables the instructions that write it and writes its own transform every frame. | Hooks on resource creation, `Map` and root CBV binds track upload memory, guess which 4×4s are the scene camera, and patch them in flight. |
| Culling, LOD, streaming | Correct: the engine culls against the new camera. | Broken: the CPU culls against the original camera, so the world has holes behind you. |
| TAA, motion vectors | Correct: the engine builds its own jitter and previous-frame matrices. | Ghosting: `PrevViewProj` and jitter don't match. |
| Shadows, reflections, HUD | Untouched (separate engine cameras). | Fragile heuristics: shadow cascades, probes, oblique planes, inverse matrices. |
| Per-frame cost | A few memory writes plus input polling (µs). | Scales with draw calls (roughly 0.3–2 ms of CPU). |
| Cost to the user | One profile per game. | None in theory, unreliable in practice. D3D12 persistent mapping makes `Map` almost invisible. |

Writing the camera at `Present` alone does not work: the game rewrites its camera every update tick. Profiles therefore include **code patches** that pause the game's camera writers while FreeCam is on. Option B survives only as an authoring aid: the inspector's memory probe helps locate a camera, but nothing intercepts GPU traffic.

## 2. Components

```
ViceCam/
├─ CMakeLists.txt              targets: ViceCam (.asi), ViceCamLauncher, ViceCamTestHost, vicecam_tests
├─ assets/vicecam_asi.rc       version resource
├─ profiles/_template.ini      the only shipped profile: commented schema reference
├─ launcher/                   ViceCamLauncher.exe
│  ├─ main.cpp                 CLI, plus the immediate-mode GUI (Games / Running / Settings tabs)
│  ├─ ui.{h,cpp}               Direct2D + DirectWrite canvas, palette, shell-icon cache (WIC)
│  ├─ targets.{h,cpp}          saved games (ViceCamLauncher.ini, UTF-16), profile detection + template copy
│  ├─ processes.{h,cpp}        process snapshot (windows, d3d12/dxgi/ViceCam modules) + filter/sort
│  ├─ inject.{h,cpp}           CreateProcess(SUSPENDED) / OpenProcess + CreateRemoteThread(LoadLibraryW)
│  ├─ cli.h                    raw command-line splitting (args passed through verbatim)
│  └─ launcher.manifest        PerMonitorV2 DPI, Common Controls 6
├─ src/
│  ├─ dllmain.cpp              pins the module, starts the init thread; non-blocking detach
│  ├─ dxgi_hook.{h,cpp}        DXGI/D3D12 hooks, ImGui render path, hotkeys, per-frame tick
│  ├─ vtable_indices.h         hooked COM slots ...
│  ├─ vtable_check.c           ... proven at compile time against the SDK's C vtable structs
│  ├─ input.{h,cpp}            WndProc subclass, user32 + XInput hooks, input suppression, polling
│  ├─ camera.{h,cpp}           6-DOF integration and conversions to and from every game layout (pure)
│  ├─ patcher.{h,cpp}          AOB parse/scan, RIP resolve, SEH-safe memory, pointer chains, CodePatch
│  ├─ profile.{h,cpp}          profile parser/validator, BoundProfile (binding to the live process)
│  ├─ freecam.{h,cpp}          toggle, snapshot, per-frame write, restore, profile hot reload
│  ├─ overlay.{h,cpp}          status pill
│  ├─ inspector.{h,cpp}        Ctrl+F3 window: status, live values, memory/matrix probe, export
│  ├─ config.{h,cpp}           ViceCam.ini (Win32 private-profile API)
│  └─ version.h
├─ tests/
│  ├─ vicecam_tests.cpp        self-tests (ctest)
│  └─ dx12_test_host.cpp       ViceCamTestHost.exe, local only
└─ .github/workflows/build.yml build, test, package, release on v* tags
```

## 3. Hooks

| Purpose | Hook | Notes |
|---|---|---|
| Frame tick, HUD | `IDXGISwapChain::Present` (slot 8), `IDXGISwapChain1::Present1` (22) | One shared handler with a single thread-local reentrancy guard |
| Resize | `IDXGISwapChain::ResizeBuffers` (13), `IDXGISwapChain3::ResizeBuffers1` (39) | Shared handler |
| Queue capture | `ID3D12CommandQueue::ExecuteCommandLists` (10) | First DIRECT queue on the swap chain's device, then disabled |
| Keyboard polling | `GetAsyncKeyState`, `GetKeyState`, `GetKeyboardState` | Return "up" while blocked |
| Raw input | `GetRawInputData`, `GetRawInputBuffer` | Accumulate ViceCam's mouse deltas, zero movement for the game |
| Cursor | `SetCursorPos`, `ClipCursor` | Neutralised only while the inspector is open |
| Gamepad | `XInputGetState` in xinput1_4/1_3/9_1_0/1_2/1_1, plus ordinal 100 (`GetStateEx`) | Late-loaded DLLs picked up every 2 s |
| Window messages | `SetWindowLongPtrW/A(GWLP_WNDPROC)` subclass | Matches the window's ANSI/Unicode type |
| Camera writers | Profile code patches (`VirtualProtect` + `FlushInstructionCache`) | Verified, all-or-nothing, restored on toggle-off and at exit |

Vtable slots come from `vtable_indices.h`, and `vtable_check.c` `_Static_assert`s each one against `offsetof` in the SDK's `IDXGISwapChain3Vtbl` / `ID3D12CommandQueueVtbl`. A wrong slot fails the build. This check caught `ResizeBuffers1` being 39, not 33.

## 4. Threading and lifetime

- **Init:** `DllMain` pins the module (`GET_MODULE_HANDLE_EX_FLAG_PIN`) and starts an init thread. That thread resolves vtables from a dummy device and swap chain, then installs the DXGI hooks.
- **First `Present`:** creates the ImGui and D3D12 objects, installs the input hooks, then loads and binds the profile. Binding is deferred to this point because packed or DRM exes are only fully unpacked by then.
- **Every `Present`** (render thread, under `g_renderMutex`): INI hot reload → hotkeys → `FreeCam::Tick` (profile hot reload, `Input::Poll`, `Integrate`, game write) → ImGui frame (pill, inspector).
- **Window thread:** the WndProc subclass only touches atomics and a mutex-protected message queue. ImGui is never called from it, because its input queue isn't thread-safe. Messages are replayed into `ImGui_ImplWin32_WndProcHandler` on the render thread.
- **Exit:** the module is pinned, so `DLL_PROCESS_DETACH` happens only at process exit, under the loader lock. It sets the shutdown flag, disables the MinHook hooks and restores code patches. It never waits on GPU fences or threads and never releases D3D12 objects; the OS reclaims them.

## 5. Input

**Principle:** ViceCam reads the physical state itself (through trampolines), and the game sees nothing while FreeCam or the inspector is active ("blocked").

**Keyboard:**
- ViceCam polls keys through the `GetAsyncKeyState` trampoline. This works even for games that use `RIDEV_NOLEGACY`.
- The game's `WM_KEYDOWN`/`WM_CHAR` messages are swallowed, and its polling APIs return "up".

**Mouse:**
- Deltas come from raw input, either through the subclass's `WM_INPUT` or through the `GetRawInputData`/`GetRawInputBuffer` hooks. Each `HRAWINPUT` is counted once.
- The game receives records with movement zeroed.
- `EnsureRawMouse` registers the mouse **only if nothing in the process has**. Raw input allows one registration per usage per process, so registering over the game's would replace it.

**Never blocked:**
- key, button and raw-break *releases* (no stuck keys);
- `WM_SYSKEY*`, focus and activation messages, so Alt+Tab and the Windows key keep working;
- `SC_KEYMENU` is the one exception: it's swallowed while blocked, so Alt (slow crawl) doesn't open the window menu.

**Hotkeys:**
- They're polled through the trampoline with edge detection, and their key-down messages are swallowed.
- `Ctrl` + `F2`/`F1`/`F3`/`F4` (the modifiers are configurable), plus `Insert` alone as an alternate FreeCam toggle.

**XInput:**
- While blocked, the game gets a zeroed `XINPUT_STATE`, a never-seen packet number (`0x80000000 | counter`, bumped on every block edge) and `ERROR_SUCCESS`. The controller looks connected and idle, so the game shows no "disconnected" pause screen.
- While not blocked, ViceCam strips the `L3+R3` toggle chord from what the game sees.
- ViceCam's own reads set a thread-local flag that the detour honours.
- Only the connected slot is polled every frame. Empty slots are probed every 2 s, because XInput can stall on them.

**Inspector mode:** game input is blocked, ImGui receives mouse and keyboard, and ImGui draws its own cursor. `ScopedPassthrough` lets ImGui's own `GetKeyState` calls see real modifiers, so Ctrl+V works.

**Sticks:** radial deadzone, then the curve `c = e·n³ + (1−e)·n`. Triggers use a threshold plus a linear ramp.

## 6. Camera math

**Internal state:** `pos`, `yaw/pitch/roll` in degrees, `fov`, `baseFov`, and `speed` (0.05–50×). The convention follows DirectXMath: left-handed, Y-up, row vectors (`v·M`), and rotation order roll (Z) → pitch (X) → yaw (Y). +yaw turns right and +pitch looks down. `Integrate` clamps `dt` to [0.0001, 0.1] s, so a hitch never teleports the camera. Planar movement follows yaw and pitch, and vertical movement is world-up.

**Game layouts** (`CameraLayout`, from the profile's `[Camera]` section):
- Up axis and handedness define one orthonormal basis matrix `C` with `v_game = v_int · C`:
  - Y/LH: identity
  - Y/RH: Z flipped
  - Z/LH: (right, up, fwd) → (+Y, +Z, +X)
  - Z/RH: (right, up, fwd) → (−Y, +Z, +X)
- `R_game = Cᵀ · R_int · C`, so a camera's local axes follow the game's own convention: identity means identity in every layout.
- Formats:
  - `RowMajor4x4`: row vectors, translation in floats 12–14
  - `ColMajor4x4`: the transpose
  - `MatrixType=View`: the inverse of the world transform
  - `PosPlusQuat`: xyzw
  - `PosPlusEuler{Deg,Rad}`: pitch, yaw, roll × `EulerSign`
- FOV is stored as `Deg`, `Rad` or `HalfTan` (= tan(fov/2)) and stays on the game's own axis.

**Decode:** decoding a game layout back to internal state strips scale from the matrix rows and rejects non-finite or degenerate data. Angles are recovered from the internal rotation: yaw = atan2(R20, R22), pitch = asin(−R21), roll = atan2(R01, R11).

**Tests:** the self-tests cover 160 encode→decode round trips (5 formats × up axis × handedness × world/view × 4 poses), with a worst error below 1e-6.

## 7. Profiles and the FreeCam lifecycle

**Loading:**
- The profile is `profiles\<exe stem>.ini`, or `[profile] ActiveProfile=` in `ViceCam.ini`. It's hot-reloaded: patches are restored before any swap.
- Sections: `[Meta]`, `[Camera]`, `[Pointers]` and `[Patches]`. The full schema is in `profiles/_template.ini`.
- Validation is strict, and errors are one line: unknown enum values, malformed hex, patch and original bytes of different lengths, missing required fields.

**Binding:**
1. Resolve the base: a unique AOB in the exe's executable sections (optionally RIP-resolved) or an RVA.
2. Resolve each patch location.
3. Verify every patch's original bytes.

Any mismatch, such as 0 or 2+ AOB matches or changed bytes, refuses the profile with the reason shown, and FreeCam is then input lock only.

**FreeCam on:**
1. Block input.
2. Resolve the pointer chain (it's re-resolved every frame).
3. Read the live camera and decode it, so the view never snaps.
4. Apply all patches (all-or-nothing).
5. Write the encoded transform and FOV every frame.

**FreeCam off:** restore patches → write back the original camera values → unblock.

**Exit:** code patches are restored by `DLL_PROCESS_DETACH`.

## 8. Inspector (`Ctrl+F3`)

The inspector shows:
- live camera values,
- the profile status (`Loaded: …`, `No Profile — Input Lock Only`, or the bind/read error),
- the resolved base, object and field addresses with their live floats,
- the patch count.

The **Quick Memory / Matrix Probe** works like this:
1. It takes `Module.exe+0xOFFSET` or an absolute hex address.
2. It shows 16 live floats.
3. It decodes them in the chosen layout.
4. **Test-inject** writes ViceCam's transform once.
5. **Export** writes `profiles\<exe>.ini`, or `<exe>_probe.ini` if a profile already exists (it never overwrites one). Addresses outside the exe image are refused with advice to find a static pointer path first.

## 9. Launcher and test host

**ViceCamLauncher:**
- **Launch:** `CreateProcessW(CREATE_SUSPENDED)` → remote `LoadLibraryW(<launcher dir>\ViceCam.asi)` → `ResumeThread`. The game's folder is the working directory. If injection fails, the suspended process is terminated, so it never runs half-configured.
- **Attach:** `OpenProcess` + the same injection. It refuses a target that already has ViceCam loaded and refuses 32-bit targets (`IsWow64Process2`).
- **CLI:** arguments after the exe go to the game verbatim. Output goes to a piped stdout or to the parent console, and the exit code is 0 or 1.
- **GUI:** there are no third-party dependencies; it uses Win32, DWM (dark caption), Direct2D, DirectWrite (Segoe UI Variable when present), WIC (exe icons) and shell drag-and-drop. It is a ~420 KB static-CRT binary.
  - **Drawing:** each frame is drawn in immediate mode in DIPs at the window's DPI (PerMonitorV2; `WM_DPICHANGED` rescales). Widgets hit-test the same rectangles they draw. Clicks are consumed by one widget, and a double click never fires a button twice.
  - **Deferred actions:** side effects (launching, file dialogs, INI writes) run after the frame through a posted message, never inside `BeginDraw`/`EndDraw`.
  - **Text input:** uses native EDIT controls (dark via `WM_CTLCOLOREDIT`), placed over frames drawn on the canvas. That gives typing, paste and IME for free.
  - **Process list:** snapshots run on a worker thread every 2.5 s while the Running tab is visible. Module scans run only for processes with a visible window.
  - **Saved games:** `ViceCamLauncher.ini` is written whole, as UTF-16 with quoted values, through a temp file and an atomic replace.
  - **Settings:** these write the plugin's existing keys, so nothing changes for ViceCam:
    - ToggleKey → `toggle_cam`
    - InspectorKey → `inspector`
    - HudHideKey → `toggle_hud`
    - HudCycleKey → `corner`
    - MoveSpeed → `[camera] base_speed`
    - LookSensitivity → `[mouse] sens`
    - HudCorner → `[hud] corner`

**ViceCamTestHost** (local only, never packaged):
- A DX12 window that renders a horizon and pillars using only `ClearRenderTargetView` rects, projected from a static `SimCamera` (4×4 world matrix + FOV).
- It writes that memory only in response to its own input. ViceCam can therefore drive it without code patches, and the input blocking is visible in the title.
- At startup it writes `profiles\ViceCamTestHost.ini` with the camera's RVA.
- `--load-asi` loads ViceCam itself instead of using the launcher.

## 10. Build, tests, CI

- **Build:** C++20, static CRT, `/W4 /permissive- /utf-8`. Warnings are errors on all ViceCam targets (not on MinHook or ImGui). Dependencies are MinHook 1.3.4 and Dear ImGui 1.93.1 via `FetchContent`; ImGui's own gamepad polling is compiled out (`IMGUI_IMPL_WIN32_DISABLE_GAMEPAD`).
- **Self-tests** (`ctest`) cover:
  - stick and trigger curves,
  - camera basis and game-axis semantics,
  - layout round trips,
  - integration (dt clamp, speed range, reset),
  - AOB parse and match, RIP, pointer chains, SEH guards,
  - `CodePatch` apply/restore/RAII on executable memory,
  - the profile parser (valid, missing, 10 malformed cases, the shipped template),
  - INI config, and launcher argument splitting.
- **CI** builds and tests every push. On a `v*` tag it publishes a zip (`ViceCam.asi`, `ViceCamLauncher.exe`, `profiles/_template.ini`, `README.md`, `LICENSE`), the two binaries as standalone assets, and `SHA256SUMS.txt`.

## 11. Known limits

- Code patches are written without pausing the game's threads. A thread executing the exact instruction mid-write could see a torn instruction. This is marked `shortcut:` in `patcher.cpp`; upgrade to a thread freeze if needed.
- Input routed through DirectInput, Windows.Gaming.Input, GameInput or Steam Input isn't blocked yet.
- The queue capture assumes the first DIRECT queue on the device is the presenting queue.
- Single-player only: input hooks and code patches will trip anti-cheat systems.
