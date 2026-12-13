// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Thread-safe FreeCam orchestration bridging DX12 render/UI thread and script thread.

#include "config.h"
#include "rage/rage_runtime.h"
#include "rage_cam_session.h"
#include "waypoints.h"

#include <filesystem>
#include <string>
#include <vector>

namespace vc::FreeCam {

void Initialize(const std::filesystem::path& moduleDir, const Config& cfg);
void OnConfigReloaded(const Config& cfg);

// Called each frame on the DX12 render thread: gathers input, updates benchmark tour timer,
// pushes frame deltas + held state to the script-thread mailbox, and updates Input::SetCaptured().
void TickRender(const Config& cfg, float dt, bool focused, bool textInputActive = false);

// Last sampled input snapshot for live HUD telemetry diagnostics.
CamInput GetLastInput();

// Async commands queued for execution on the active RAGE script thread.
void Toggle();
void SetActive(bool active);
void ResetToPlayer();
void TeleportPlayerHere(bool snapGround);
void JumpToWaypoint(const Waypoint& wp);
void TeleportToWaypoint(const Waypoint& wp, bool snapGround);

void SetSpeed(float speed);
void SetFov(float fovDeg);
void SetRoll(float rollDeg);

// Live runtime toggles (initialized from Config, editable in UI and preserved across ticks).
void SetDamping(float damping);
float Damping();
void SetFreezePlayer(bool freeze);
bool FreezePlayer();
void SetUpdateStreamingFocus(bool enabled);
bool UpdateStreamingFocus();
void SetTeleportGroundSnap(bool enabled);
bool TeleportGroundSnap();

// Benchmark waypoints management (render thread).
const std::vector<Waypoint>& Waypoints();
bool SaveCurrentAsWaypoint(const std::string& name);
bool OverwriteWaypoint(size_t index);
bool DeleteWaypoint(size_t index);
void StepWaypoint(int delta);
void SetAutoCycle(bool enabled, float intervalSec);
bool IsAutoCycleEnabled();
float AutoCycleInterval();
int ActiveWaypointIndex();
void SetHideMenuDuringTour(bool hide);
bool HideMenuDuringTour();

SessionSnapshot GetSnapshot();
rage::RuntimeStatus GetRuntimeStatus();
const char* RuntimeName();  // "VISE" or "Standalone ASI"
bool IsActive();

// DLL_PROCESS_DETACH: loader-lock safe teardown.
void RestoreForProcessExit();

} // namespace vc::FreeCam
