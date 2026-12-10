# ViceCam — Architecture

A DX12 free-camera `.asi` plugin. User-facing controls and installation are in [`README.md`](../README.md).

## 1. Components

| File | Role |
|---|---|
| `dllmain.cpp` | `InitializeASI` export; pins the module and waits for Direct3D 12 and a window before hooking |
| `backend.{h,cpp}` | `IGameBackend`: VISE and Standalone ASI runtimes, `DetectRuntime`, the `vise_plugin_init` / `vise_plugin_shutdown` exports |
| `dxgi_hook.{h,cpp}` | DXGI/D3D12 hooks, ImGui render path, hotkeys, per-frame tick, device-lost recovery |
| `input.{h,cpp}` | WndProc subclass, user32 + XInput hooks, input suppression, polling |
| `camera.{h,cpp}` | 6-DoF flight integration (pure) |
| `freecam.{h,cpp}` | Mailbox between the render thread and the script thread; waypoints and tours |
| `rage_cam_session.{h,cpp}` | Scripted camera, player freeze, streaming focus and teleport, all through natives on a `vise_host_api_v1` |
| `rage/` | Standalone runtime: image discovery, native table, chain-safe script-thread hook, fault guard |
| `inspector.{h,cpp}`, `overlay.{h,cpp}` | Trainer menu and status pill |
| `config.{h,cpp}`, `waypoints.{h,cpp}` | `ViceCam.ini` and `ViceCamWaypoints.ini` |

## 2. Startup and runtimes

`DllMain` only disables thread notifications and starts a thread that calls `InitializeASI`. ASI loaders call the same export; a `std::once_flag` makes the second call a no-op. It never blocks its caller: a separate thread waits until `d3d12.dll`, `dxgi.dll` and a visible window of at least 320×200 exist (both DLLs are delay-loaded), then installs the DXGI hooks. If `vise_core.dll` is loaded, that thread first waits up to 10 s for `vise_plugin_init`.

On the first frame `DetectRuntime` picks the backend:

- **VISE:** `vise_plugin_init` registered a tick with a host that has `invoke_native`. The camera session runs on VISE's ticks and calls through VISE's host table. ViceCam installs no script hook.
- **Standalone ASI:** `rage_runtime` finds the supported image by PE fingerprint, scans its natives and installs the script-thread hook, chaining any hook already there.

## 3. Hooks

| Purpose | Hook |
|---|---|
| Frame tick, overlay | `IDXGISwapChain::Present` / `Present1` |
| Resize | `ResizeBuffers` / `ResizeBuffers1` |
| Queue capture | `ID3D12CommandQueue::ExecuteCommandLists` (first DIRECT queue) |
| Script thread (standalone) | Inline hook on `scrThread_interp` |
| Input blocking | `GetAsyncKeyState`, `GetKeyState`, `GetKeyboardState`, raw input, `SetCursorPos`, `ClipCursor`, `XInputGetState*`, and a WndProc subclass |

`vtable_check.c` statically asserts each vtable slot against the SDK headers.

## 4. Threads and lifetime

- **Render thread (`Present`):** INI hot reload, hotkeys, input polling, then the pill and menu. Input and menu actions go into the `FreeCam` mailbox.
- **Script thread:** each tick drains the mailbox, runs `RageCamSession::Tick` and publishes a snapshot.
- **Device lost:** `ResetForDeviceLost` releases every D3D12/DXGI object and lets the next swap chain re-initialize.
- **Exit:** the module is pinned, so `DLL_PROCESS_DETACH` happens only at process exit, under the loader lock. It disables the hooks and restores the script hook bytes. It never waits on threads or fences and never releases D3D12 objects.

## 5. Build and tests

C++20, static CRT, `/W4 /permissive- /utf-8`, warnings as errors. Dependencies: MinHook 1.3.4 and Dear ImGui 1.93.1 via `FetchContent`.

`vicecam_tests` (ctest) covers input curves and menu navigation, camera math, the PE and pdata parsers, the scheduler, fault guard and inline-hook chaining, the camera session against a mock native host, config and waypoint persistence, and runtime detection against a mock VISE host. `ViceCamTestHost.exe --load-asi` is a local DX12 window for live checks.

CI builds and tests every push, and publishes `ViceCam-v<version>-win64.zip` on `v*` tags.

## 6. Known limits

- Standalone mode supports one game build.
- Input routed through DirectInput, Windows.Gaming.Input, GameInput or Steam Input isn't blocked.
- The queue capture assumes the first DIRECT queue on the device is the presenting queue.
- Single-player only: the input hooks and engine calls would trip anti-cheat systems.
