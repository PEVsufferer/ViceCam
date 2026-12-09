**FreeCam, Teleport & Benchmarker** — a lightweight, standalone DirectX 12 camera utility with a Vice-Neon trainer overlay, simultaneous Controller + Keyboard/Mouse navigation, and persisted waypoint tours.

# ViceCam

![ViceCam Trainer Menu — Main Page](github%20screenshots/Screenshot%20%28121%29.png)
*In-game Vice-Neon trainer menu (`MAIN MENU`) with the compact top-right status pill.*

## Features

- **Fully Customizable Controls:** Rebind every keyboard key and controller button/trigger — including `F1`–`F4` hotkeys, flight axes, speed modifiers, and XInput chords — directly inside `ViceCamLauncher.exe`'s **CONTROLS** tab or via `ViceCam.ini` (`[controls]`), with live hot-reload in-game.
- **Standalone Native Bridge:** No external runtime or profile setup required. Native calls are dispatched cleanly on the hooked script thread.
- **Smooth 6-DoF FreeCam:** Damped exponential flight, mouse / stick look, roll, FOV (`10°–130°`), and speed control (`0.05x–50x`).
- **Teleport Player Here:** Warp the player (or current vehicle) to the camera position, with optional ground-Z snap.
- **Benchmark Tours:** Save named waypoints (`x, y, z, pitch, yaw, roll, fov`), fly to them, and auto-cycle on a configurable hold timer (`ViceCamWaypoints.ini`).
- **Vice-Neon Trainer Overlay:** DirectX 12 + Dear ImGui with resolution-aware scaling, adjustable `Menu Scale` (`0.75x–1.75x`), and a compact status pill.
- **Simultaneous Dual Input:** Controller (`D-Pad` / `A` / `B` / `X` / `Y`) and Keyboard/Mouse work at the same time.
- **DX12-Filtered Launcher:** `ViceCamLauncher.exe` lists active DirectX 12 (x64) processes, injects `ViceCam.asi`, and supports Auto-Attach on launch.

![FreeCam Active with Status Pill](github%20screenshots/Screenshot%20%28122%29.png)
*FreeCam active in-game, showing live speed, FOV, and roll in the top-right status pill.*

## Launcher & Controls Configurator

![ViceCam Launcher — INJECT Tab](github%20screenshots/Screenshot%202026-12-09%20155611.png)
*`ViceCamLauncher.exe` **INJECT** tab with DirectX 12 (x64) process filtering and Auto-Attach.*

![ViceCam Launcher — CONTROLS Tab](github%20screenshots/Screenshot%202026-12-09%20155449.png)
*`ViceCamLauncher.exe` **CONTROLS** tab with click-to-rebind Keyboard & Controller bindings.*

## Fully Customizable Controls

Every binding can be customized without restarting the game:

- **In `ViceCamLauncher.exe`:** Switch to the **CONTROLS** tab, click any Keyboard or Controller cell, and press the key, button, or trigger (`LT` / `RT`) you want (`Esc` cancels). Every change auto-saves to `ViceCam.ini`.
- **In `ViceCam.ini`:** Edit `[controls]` (VK codes and XInput bitmasks / trigger codes) or `[hotkeys]` (`F1`–`F4` toggles and modifiers).
- **Live Hot-Reload:** `ViceCam.asi` watches `ViceCam.ini` for timestamp changes and applies updated bindings immediately in-game.

| Group | Customizable Bindings |
|---|---|
| Hotkeys | FreeCam toggle (`F2`), Trainer menu toggle (`F3` / `Insert`), Teleport (`T`), HUD pill (`F1`), Pill corner (`F4`) |
| Flight & Speed | Forward / Back / Left / Right (`WASD`), Ascend / Descend (`Space` / `C`), Fast / Slow (`LShift` / `LAlt`) |
| Controller | Chord modifiers (`LB + RB`), Chord actions (`Y` / `X` / `A`), Ascend / Descend (`RT` / `LT`), Speed boost (`LS` click) |

On-screen legends inside both the trainer and the launcher update dynamically to match your active bindings.

## Default Controls

| Keyboard | Controller | Action |
|---|---|---|
| `F2` | `LB + RB + Y` | Toggle FreeCam |
| `F3` / `Insert` | `LB + RB + X` | Toggle trainer menu |
| `T` | `LB + RB + A` | Teleport player to camera |
| `W` `A` `S` `D` | Left Stick | Fly |
| `Space` / `C` | `RT` / `LT` | Ascend / Descend |
| Mouse | Right Stick | Look |
| `LShift` / `LAlt` | `LS` click | Fast / Slow |
| `Ctrl+F1` / `Ctrl+F4` | — | Toggle / move status pill |

In the trainer: `Up`/`Down` or `D-Pad` navigates, `Left`/`Right` adjusts values, `Enter` or `A` selects, `Backspace` or `B` goes back.

## Install

1. Extract `ViceCam-v1.0.1-win64.zip` anywhere.
2. Run `ViceCamLauncher.exe`, select a running DirectX 12 (x64) application, and click **INJECT VICECAM**.
3. Keep `ViceCam.asi` in the same folder as `ViceCamLauncher.exe`.

## Configuration

`ViceCam.ini` and `ViceCamWaypoints.ini` are created beside `ViceCam.asi`. Edits to `ViceCam.ini` apply live.

## Compatibility & Troubleshooting

- **External VISE Compatibility (`v1.0.1+`):** ViceCam automatically chains its script-thread hook alongside an external VISE core `.asi` regardless of load order. If you run external VISE at the same time, disable any separate camera script loaded inside VISE (such as `freecam.luau`) so it does not compete with ViceCam for `RENDER_SCRIPT_CAMS` camera control.
- **`0x887A0005` (`DXGI_ERROR_DEVICE_REMOVED`):** ViceCam (`v1.0.1+`) cleanly releases its DirectX 12 overlay resources if the host GPU device is suspended or removed and re-initializes if the host recreates its swap chain. If the host application hits `0x887A0005` due to NVIDIA driver shader heap exhaustion, raise the shader heap size from an **Administrator** terminal before launching:

```powershell
nv-profile --mb 2048
```

## Security & Checksum Verification

Because `ViceCamLauncher.exe` uses standard Windows process injection (`LoadLibraryW`) to load `ViceCam.asi` into a running DirectX 12 application, Windows Defender or third-party antivirus heuristics can occasionally flag unsigned injectors as false positives.

### Architectural Transparency (APIs Used)

- **`ViceCamLauncher.exe`:** Enumerates running processes and loads `ViceCam.asi` via standard Windows APIs (`OpenProcess`, `VirtualAllocEx`, `WriteProcessMemory`, `CreateRemoteThread` + `LoadLibraryW`).
- **`ViceCam.asi`:** Hooks DirectX 12 (`IDXGISwapChain::Present`, `ResizeBuffers`, and `ID3D12CommandQueue::ExecuteCommandLists`) for the Dear ImGui overlay and updates camera matrices in user-mode memory.
- **Zero Network / Telemetry / Kernel Access:** 100% offline, user-mode only, no kernel drivers, no sockets, and no files written outside `ViceCam.ini` and `ViceCamWaypoints.ini` in the working directory.

### Checksum Verification

Every release includes `SHA256SUMS.txt` covering `ViceCam-v1.0.1-win64.zip`, `ViceCamLauncher.exe`, and `ViceCam.asi`. Verify your downloaded files in PowerShell before running:

```powershell
Get-FileHash .\ViceCam-v1.0.1-win64.zip, .\ViceCamLauncher.exe, .\ViceCam.asi -Algorithm SHA256 | Format-Table Algorithm, Hash, Path -AutoSize
```

Compare the output against `SHA256SUMS.txt` on the release page, or compile `ViceCamLauncher.exe` and `ViceCam.asi` locally from source:

```powershell
cmake -B build -A x64
cmake --build build --config Release
```

## Build

```powershell
cmake -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\package_release.ps1
```

## Credits & Licenses

ViceCam is licensed under the GNU GPL v3 (see [LICENSE](LICENSE)).

- Scripted-camera lifecycle, flight math, player freeze, streaming focus, and teleport design derived from **[CaullenOmdahl/vi-spectator-cam](https://github.com/CaullenOmdahl/vi-spectator-cam)** (MIT).
- Native bridge (native discovery, invoker, fault guard, script-thread hook, SDK headers) derived from **[letilav0/VISE](https://github.com/letilav0/VISE)** (MIT).
- Full MIT texts: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
