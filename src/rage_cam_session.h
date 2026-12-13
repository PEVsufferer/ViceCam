// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// DirectX 12 Native Bridge scripted spectator camera & teleport session.
// Camera lifecycle, gameplay seeding, and player freeze/streaming focus adapted from
// CaullenOmdahl/vi-spectator-cam (Copyright (c) 2026 CaullenOmdahl - MIT License) and
// letilav0/VISE SDK helpers (Copyright (c) 2026 letilav0 - MIT License).

#include "camera.h"
#include "config.h"
#include "rage/vise_sdk.h"
#include "waypoints.h"

#include <cstdint>
#include <string>

namespace vc {

struct SessionSnapshot {
    bool active = false;
    bool playerValid = false;
    bool inVehicle = false;
    bool teleportPending = false;
    int32_t camHandle = 0;
    bool camExists = false;
    bool camIsActive = false;
    bool camIsRendering = false;
    int32_t lastCreateStatus = VISE_OK;
    int32_t lastRenderStatus = VISE_OK;
    std::string camType = "NONE";
    CamState cam{};
    float playerPos[3]{};
    std::string lastStatus = "Standby";
};

// Executes strictly on the hooked script thread (or a mock host in unit tests).
class RageCamSession {
public:
    static constexpr uint32_t kCamDefaultScripted = vise::game::joaat32("DEFAULT_SCRIPTED_CAMERA");
    static constexpr uint32_t kCamDefaultAnimated = vise::game::Camera::kCamDefaultAnimated;

    void InitFromConfig(const Config& cfg) noexcept;

    bool Activate(const vise_host_api_v1* host, const Config& cfg) noexcept;
    void Deactivate(const vise_host_api_v1* host, const Config& cfg) noexcept;
    void Toggle(const vise_host_api_v1* host, const Config& cfg) noexcept;
    void ResetToPlayer(const vise_host_api_v1* host, const Config& cfg) noexcept;

    void JumpToWaypoint(const vise_host_api_v1* host, const Config& cfg, const Waypoint& wp) noexcept;
    void BeginTeleport(const vise_host_api_v1* host,
                       const Config& cfg,
                       float x,
                       float y,
                       float z,
                       float yawDeg,
                       bool snapGround) noexcept;

    void SetSpeed(float speed) noexcept;
    void SetFov(const vise_host_api_v1* host, const Config& cfg, float fovDeg) noexcept;
    void SetRoll(const vise_host_api_v1* host, float rollDeg) noexcept;
    void ApplyFreezeSetting(const vise_host_api_v1* host, bool freeze) noexcept;

    void Tick(const vise_host_api_v1* host, const CamInput& in, const Config& cfg, float dt) noexcept;

    SessionSnapshot Snapshot() const noexcept;

private:
    struct PendingTeleport {
        bool active = false;
        bool isVehicle = false;
        bool snapGround = true;
        bool loadSceneActive = false;
        vise::NativeHandle target{};
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        float yawDeg = 0.0f;
        float elapsedSec = 0.0f;
    };

    void SeedFromPlayer(const vise_host_api_v1* host, const Config& cfg) noexcept;
    bool CreateAndActivateCam(const vise_host_api_v1* host) noexcept;
    void AssertCamActiveAndRendering(const vise_host_api_v1* host) noexcept;
    void QueryCamState(const vise_host_api_v1* host) noexcept;
    void ApplyPoseToCam(const vise_host_api_v1* host) noexcept;
    void StepTeleport(const vise_host_api_v1* host, const Config& cfg, float dt) noexcept;
    void FinishTeleport(const vise_host_api_v1* host, const Config& cfg) noexcept;
    void CancelTeleport(const vise_host_api_v1* host, const Config& cfg) noexcept;

    CamState cam_{};
    bool defaultsInitialized_ = false;
    bool active_ = false;
    int32_t camHandle_ = 0;
    bool camExists_ = false;
    bool camIsActive_ = false;
    bool camIsRendering_ = false;
    int32_t lastCreateStatus_ = VISE_OK;
    int32_t lastRenderStatus_ = VISE_OK;
    std::string camType_ = "NONE";
    vise::NativeHandle frozenPed_{};
    PendingTeleport teleport_{};

    bool playerValid_ = false;
    bool inVehicle_ = false;
    float playerPos_[3]{};
    std::string lastStatus_ = "Standby";
};

} // namespace vc
