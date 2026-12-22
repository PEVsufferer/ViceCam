<p align="center"><img src="assets/banner.png" alt="ViceCam — part of ViceSuite" width="100%"></p>

> Part of **[ViceSuite](https://github.com/PEVsufferer/ViceSuite)**: [ViceASI](https://github.com/PEVsufferer/ViceASI) · [ViceCrash](https://github.com/PEVsufferer/ViceCrash) · [ViceMon](https://github.com/PEVsufferer/ViceMon) · **ViceCam** · [VImenu](https://github.com/PEVsufferer/VImenu) · [ViceDrive](https://github.com/PEVsufferer/ViceDrive). Settings and logs live in `%LOCALAPPDATA%\ViceSuite\ViceCam\`.

**FreeCam, Teleport & Benchmarker** — a lightweight DirectX 12 camera `.asi` plugin with a Vice-Neon trainer overlay, simultaneous Controller + Keyboard/Mouse navigation, and persisted waypoint tours.

# ViceCam

![ViceCam Trainer Menu — Main Page](github%20screenshots/Screenshot%20%28121%29.png)
*In-game Vice-Neon trainer menu (`MAIN MENU`) with the compact top-right status pill.*

**Single-player, offline only.** ViceCam has no networking code. Do not use it online or alongside anti-cheat software.

## Features

- **Smooth 6-DoF FreeCam:** Damped exponential flight, mouse / stick look, roll, FOV (`10°–130°`), and speed control (`0.05x–50x`).
- **Teleport Player Here:** Warp the player (or current vehicle) to the camera position, with optional ground-Z snap.
- **Benchmark Tours:** Save named waypoints (`x, y, z, pitch, yaw, roll, fov`), fly to them, and auto-cycle on a configurable hold timer (`ViceCamWaypoints.ini`).
- **Vice-Neon Trainer Overlay:** DirectX 12 + Dear ImGui with resolution-aware scaling, adjustable `Menu Scale` (`0.75x–1.75x`), and a compact status pill.
- **Simultaneous Dual Input:** Controller (`D-Pad` / `A` / `B` / `X` / `Y`) and Keyboard/Mouse work at the same time.
- **Rebindable:** Every keyboard key and controller button / trigger can be changed in `ViceCam.ini`, with live hot-reload.

![FreeCam Active with Status Pill](docs/screenshots/freecam.png)
*FreeCam active in-game, showing live speed, FOV, and roll in the top-right status pill.*

## Installation

Download `ViceCam-v<version>-win64.zip` from [Releases](https://github.com/PEVsufferer/ViceCam/releases).

### Standard ASI loader

1. Put [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) (x64) in the game's root folder, named `dinput8.dll`, `winmm.dll` or `version.dll`.
2. Put `ViceCam.asi` in the root folder, `plugins/` or `scripts/`.
3. Start the game and press `F11` for the menu.

### VISE

1. Install VISE.
2. Put `ViceCam.asi` in `plugins/`, or install it with your mod manager.
3. Start the game and press `F11` for the menu.

`ViceCam.ini` and `ViceCamWaypoints.ini` live in `%LOCALAPPDATA%\ViceSuite\ViceCam\` (nothing is written to the game folder). An existing `ViceCam.ini` beside `ViceCam.asi` is copied there once on first run and otherwise only read.

## Runtime compatibility

ViceCam picks its runtime at startup. The **Settings & System** page shows which one is active.

| Runtime | When | How the camera runs | Game build |
|---|---|---|---|
| `VISE` | VISE loads `ViceCam.asi` and calls its `vise_plugin_init` export | Script ticks and natives come from the VISE host | Whatever your VISE install supports |
| `Standalone ASI` | Any other loader, or a VISE host without natives / ticks | ViceCam finds the natives itself and hooks the script thread | **One build only** |

**Standalone mode depends on a single game build.** It identifies the game by its PE header (image size and timestamp) and hooks the script thread at a fixed offset. On any other build the overlay opens but the native bridge never attaches, so the camera does nothing.

ViceCam never checks executable names or window titles.

## Default Controls

| Keyboard | Controller | Action |
|---|---|---|
| `F12` | `L3 + R3` | Toggle FreeCam |
| `F11` | `LB + RB + Y` | Toggle trainer menu |
| `Ctrl+T` | `LB + RB + A` | Teleport player to camera (FreeCam only) |
| `W` `A` `S` `D` | Left Stick | Fly |
| `Space` / `C` | `RT` / `LT` | Ascend / Descend |
| Mouse | Right Stick | Look |
| `LShift` / `LAlt` | `LS` click | Fast / Slow |
| `Ctrl+F1` / `Ctrl+F4` | — | Toggle / move status pill |

In the trainer: `Up`/`Down` or `D-Pad` navigates, `Left`/`Right` adjusts values, `Enter` or `A` selects, `Backspace` or `B` goes back.

To rebind, edit `ViceCam.ini`: `[controls]` takes VK codes and XInput bitmasks / trigger codes, `[hotkeys]` the status-pill keys and their modifiers. Every bind fires only on its exact modifier set, so `Ctrl+F12` is not `F12`. Changes apply while the game runs, and on-screen legends follow your bindings.

## Troubleshooting

- **No status pill:** check that your loader actually loads `ViceCam.asi` (it writes `%LOCALAPPDATA%\ViceSuite\ViceCam\ViceCam.ini` once the game window is up).
- **VISE camera scripts:** disable any separate camera script in VISE (such as `freecam.luau`) so it does not compete with ViceCam for `RENDER_SCRIPT_CAMS`.
- **`0x887A0005` (`DXGI_ERROR_DEVICE_REMOVED`):** ViceCam releases its DirectX 12 overlay resources and re-initializes if the game recreates its swap chain. If the game hits this because of NVIDIA driver shader heap exhaustion, raise the shader heap size from an **Administrator** terminal before launching:

```powershell
nv-profile --mb 2048
```

## Security & Verification

- **Offline, single-player only:** ViceCam is user-mode only: no kernel drivers, no networking libraries or sockets, and no telemetry. The only files it writes are its two INI files in `%LOCALAPPDATA%\ViceSuite\ViceCam\`. It hooks DirectX 12 (`Present`, `ResizeBuffers`, `ExecuteCommandLists`) and the input APIs. Do not use it online or alongside anti-cheat software.
- **License:** Licensed under **GPL-3.0-or-later** (see [LICENSE](LICENSE)); third-party attributions are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
- **Verify downloads:** Every release includes `SHA256SUMS.txt` and GitHub build-provenance attestations:

```powershell
Get-FileHash .\ViceCam-v<version>-win64.zip -Algorithm SHA256
gh attestation verify .\ViceCam-v<version>-win64.zip --owner PEVsufferer
```

## Building from source

Requires Windows, Visual Studio 2022 or newer with the C++ workload, and CMake 3.20+. Build `Release | x64`; it uses `/W4` with warnings as errors.

```powershell
cmake -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\package_release.ps1
```

Design notes are in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## More DirectX 12 & .asi Tools by PEVsufferer

| Tool | What it does |
| --- | --- |
| [ViceASI](https://github.com/PEVsufferer/ViceASI) | Small, auditable x64 `.asi` loader with a Setup & Plugin Manager. |
| **[ViceCam](https://github.com/PEVsufferer/ViceCam)** (this repo) | DirectX 12 freecam, teleport and benchmark-tour overlay for controller and keyboard/mouse. |
| [ViceCrash](https://github.com/PEVsufferer/ViceCrash) | Crash catcher, D3D12 DRED GPU-fault analyzer and diagnostic viewer. |
| [ViceMon](https://github.com/PEVsufferer/ViceMon) | In-process DirectX 12 performance overlay and FrameView-compatible CSV benchmarker. |
| [VImenu](https://github.com/PEVsufferer/VImenu) | Single-player, offline mod menu and trainer overlay for DirectX 12. |
| [ViceDrive](https://github.com/PEVsufferer/ViceDrive) | Digital vehicle dash and custom car radio overlay for DirectX 12. |
| [ViceSuite](https://github.com/PEVsufferer/ViceSuite) | Hub for all six: unified keymap, `%LOCALAPPDATA%\ViceSuite\` layout and the all-in-one bundle. |

## Credits & Licenses

ViceCam is licensed under the GNU GPL v3 (see [LICENSE](LICENSE)).

- Scripted-camera lifecycle, flight math, player freeze, streaming focus, and teleport design derived from **[CaullenOmdahl/vi-spectator-cam](https://github.com/CaullenOmdahl/vi-spectator-cam)** (MIT).
- Native bridge (native discovery, invoker, fault guard, script-thread hook, SDK headers) derived from **[letilav0/VISE](https://github.com/letilav0/VISE)** (MIT).
- Full MIT texts: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Free & open source forever — if you'd like to help cover dev costs or buy me a coffee, [Ko-fi](https://ko-fi.com/devsott) is open (totally optional!).
