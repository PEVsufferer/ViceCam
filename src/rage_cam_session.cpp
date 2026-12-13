// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from CaullenOmdahl/vi-spectator-cam (src/main.cpp) & letilav0/VISE (sdk/include/vise_game.hpp & scripts/examples/freecam.luau)
// Copyright (c) 2026 CaullenOmdahl, Copyright (c) 2026 letilav0 - Licensed under the MIT License.

#include "rage_cam_session.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace vc {

namespace {

inline vise::Vec3 ToVise(const float v[3]) noexcept {
    return { v[0], v[1], v[2] };
}

inline bool SameHandle(vise::NativeHandle a, vise::NativeHandle b) noexcept {
    return a.lo == b.lo && a.hi == b.hi;
}

int32_t TryCreateCamWithParams(const vise_host_api_v1* host,
                               uint32_t camHash,
                               vise::Vec3 pos,
                               vise::Vec3 rotRad,
                               float fovDeg,
                               vise_status_t& outStatus) noexcept {
    vise::NativeCall nc{};
    nc.push_u32(camHash);
    nc.push_vec3(pos);
    nc.push_vec3(rotRad);
    nc.push_f32(std::clamp(fovDeg, 1.0f, 130.0f));
    nc.push_bool(true);
    nc.push_i32(2);
    outStatus = host->invoke_native(host->ctx, vise::natives::CAMERA::CREATE_CAMERA_WITH_PARAMS, &nc.ctx);
    return (outStatus == VISE_OK) ? nc.return_i32() : 0;
}

int32_t TryCreateCamBasic(const vise_host_api_v1* host,
                          uint32_t camHash,
                          vise_status_t& outStatus) noexcept {
    vise::NativeCall nc{};
    nc.push_u32(camHash);
    nc.push_bool(true);
    outStatus = host->invoke_native(host->ctx, vise::natives::CAMERA::CREATE_CAMERA, &nc.ctx);
    return (outStatus == VISE_OK) ? nc.return_i32() : 0;
}

bool QueryCamBool(const vise_host_api_v1* host, uint64_t hash, int32_t camHandle) noexcept {
    if (!host || !host->invoke_native || camHandle == 0) {
        return false;
    }
    vise::NativeCall nc{};
    nc.push_i32(camHandle);
    if (host->invoke_native(host->ctx, hash, &nc.ctx) != VISE_OK) {
        return false;
    }
    return nc.return_bool();
}

} // namespace

void RageCamSession::InitFromConfig(const Config& cfg) noexcept {
    if (!defaultsInitialized_) {
        cam_ = MakeInitialCamState(cfg);
        defaultsInitialized_ = true;
    }
}

void RageCamSession::SeedFromPlayer(const vise_host_api_v1* host, const Config& cfg) noexcept {
    InitFromConfig(cfg);
    vise::game::Camera cam(host);
    vise::Vec3 pos = cam.coords();
    const vise::Vec3 rotRad = cam.cam_rot_rad(2);
    const float fov = cam.fov();

    if (!vise::game::is_finite(pos) || (pos.x == 0.0f && pos.y == 0.0f && pos.z == 0.0f)) {
        const auto ped = vise::game::Player::local(host).ped();
        if (ped.valid()) {
            pos = ped.coords(true);
            pos.z += 1.0f;
        }
    }

    if (vise::game::is_finite(pos)) {
        cam_.pos[0] = pos.x;
        cam_.pos[1] = pos.y;
        cam_.pos[2] = pos.z;
    }
    cam_.vel[0] = cam_.vel[1] = cam_.vel[2] = 0.0f;
    cam_.pitch = std::isfinite(rotRad.x) ? ClampPitchDeg(RadToDeg(rotRad.x)) : 0.0f;
    cam_.roll = 0.0f;
    cam_.yaw = std::isfinite(rotRad.z) ? WrapDeg(RadToDeg(rotRad.z)) : 0.0f;
    const float validFov = (std::isfinite(fov) && fov >= cfg.fovMin && fov <= cfg.fovMax)
        ? fov
        : std::clamp(cfg.fovDefault, cfg.fovMin, cfg.fovMax);
    cam_.fov = validFov;
    cam_.baseFov = validFov;
}

void RageCamSession::QueryCamState(const vise_host_api_v1* host) noexcept {
    if (!host || camHandle_ == 0) {
        camExists_ = false;
        camIsActive_ = false;
        camIsRendering_ = false;
        return;
    }
    camExists_ = QueryCamBool(host, vise::natives::CAMERA::DOES_CAM_EXIST, camHandle_);
    camIsActive_ = QueryCamBool(host, vise::natives::CAMERA::IS_CAM_ACTIVE, camHandle_);
    camIsRendering_ = QueryCamBool(host, vise::natives::CAMERA::IS_CAM_RENDERING, camHandle_);
}

void RageCamSession::AssertCamActiveAndRendering(const vise_host_api_v1* host) noexcept {
    if (!host || !host->invoke_native || camHandle_ == 0) {
        return;
    }
    {
        vise::NativeCall nc{};
        nc.push_i32(camHandle_);
        nc.push_bool(true);
        (void)host->invoke_native(host->ctx, vise::natives::CAMERA::SET_CAM_ACTIVE, &nc.ctx);
    }
    {
        vise::NativeCall nc{};
        nc.push_bool(true);   // bRender
        nc.push_bool(false);  // bEase
        nc.push_i32(0);       // easeTimeMs
        nc.push_bool(true);   // bForceRelativeIfPaused
        nc.push_bool(false);  // bUseBlendOutStruct
        nc.push_i32(0);       // renderingOptions
        const vise_status_t st =
            host->invoke_native(host->ctx, vise::natives::CAMERA::RENDER_SCRIPT_CAMS, &nc.ctx);
        lastRenderStatus_ = static_cast<int32_t>(st);
    }
}

void RageCamSession::ApplyPoseToCam(const vise_host_api_v1* host) noexcept {
    if (!host || camHandle_ == 0) {
        return;
    }
    vise::game::Camera cam(host);
    const vise::Vec3 pos = ToVise(cam_.pos);
    const vise::Vec3 rotRad{
        DegToRad(cam_.pitch),
        DegToRad(cam_.roll),
        DegToRad(cam_.yaw),
    };
    (void)cam.set_cam_coord(camHandle_, pos, true);
    (void)cam.set_cam_rot(camHandle_, rotRad, 2, true);
    (void)cam.set_cam_fov(camHandle_, cam_.fov);
}

bool RageCamSession::CreateAndActivateCam(const vise_host_api_v1* host) noexcept {
    if (!host || !host->invoke_native) {
        lastCreateStatus_ = VISE_ERR_UNAVAILABLE;
        camType_ = "NONE";
        camHandle_ = 0;
        return false;
    }

    const vise::Vec3 pos = ToVise(cam_.pos);
    const vise::Vec3 rotRad{
        DegToRad(cam_.pitch),
        DegToRad(cam_.roll),
        DegToRad(cam_.yaw),
    };

    vise_status_t createSt = VISE_ERR_INTERNAL;
    int32_t handle = TryCreateCamWithParams(host, kCamDefaultScripted, pos, rotRad, cam_.fov, createSt);
    if (handle != 0) {
        camType_ = "SCRIPTED";
    } else {
        handle = TryCreateCamWithParams(host, kCamDefaultAnimated, pos, rotRad, cam_.fov, createSt);
        if (handle != 0) {
            camType_ = "ANIMATED";
        } else {
            handle = TryCreateCamBasic(host, kCamDefaultScripted, createSt);
            if (handle != 0) {
                camType_ = "SCRIPTED_BASIC";
            } else {
                handle = TryCreateCamBasic(host, kCamDefaultAnimated, createSt);
                if (handle != 0) {
                    camType_ = "ANIMATED_BASIC";
                }
            }
        }
    }

    lastCreateStatus_ = static_cast<int32_t>(createSt);
    camHandle_ = handle;
    if (camHandle_ == 0) {
        camType_ = "NONE";
        camExists_ = false;
        camIsActive_ = false;
        camIsRendering_ = false;
        return false;
    }

    ApplyPoseToCam(host);
    AssertCamActiveAndRendering(host);
    QueryCamState(host);
    return true;
}

bool RageCamSession::Activate(const vise_host_api_v1* host, const Config& cfg) noexcept {
    if (!host) {
        lastStatus_ = "RAGE runtime host unavailable";
        return false;
    }
    InitFromConfig(cfg);

    const auto ped = vise::game::Player::local(host).ped();
    if (!ped.valid()) {
        lastStatus_ = "Player ped unavailable yet";
        return false;
    }

    SeedFromPlayer(host, cfg);
    if (camHandle_ != 0) {
        vise::game::Camera cam(host);
        if (cam.does_cam_exist(camHandle_)) {
            (void)cam.set_active(camHandle_, false);
            (void)cam.destroy_cam(camHandle_, false);
        }
        camHandle_ = 0;
    }

    if (!CreateAndActivateCam(host)) {
        active_ = false;
        char buf[96]{};
        std::snprintf(buf, sizeof(buf), "CREATE_CAM returned 0 (status=%d)", lastCreateStatus_);
        lastStatus_ = buf;
        return false;
    }

    active_ = true;

    if (cfg.freezePlayer) {
        frozenPed_ = ped.handle();
        (void)ped.freeze_entity_position(true);
    }

    if (cfg.updateStreamingFocus) {
        vise::game::Streaming streaming(host);
        (void)streaming.set_focus_pos_and_vel(ToVise(cam_.pos), {});
    }

    char buf[96]{};
    std::snprintf(buf, sizeof(buf), "FreeCam active (%.1f, %.1f, %.1f)", cam_.pos[0], cam_.pos[1], cam_.pos[2]);
    lastStatus_ = buf;
    return true;
}

void RageCamSession::Deactivate(const vise_host_api_v1* host, const Config& cfg) noexcept {
    CancelTeleport(host, cfg);

    if (host && host->invoke_native && (active_ || camHandle_ != 0)) {
        vise::NativeCall nc{};
        nc.push_bool(false);
        nc.push_bool(false);
        nc.push_i32(0);
        nc.push_bool(true);
        nc.push_bool(false);
        nc.push_i32(0);
        lastRenderStatus_ = static_cast<int32_t>(
            host->invoke_native(host->ctx, vise::natives::CAMERA::RENDER_SCRIPT_CAMS, &nc.ctx));
    }

    if (host && camHandle_ != 0) {
        vise::game::Camera cam(host);
        if (cam.does_cam_exist(camHandle_)) {
            (void)cam.set_active(camHandle_, false);
            (void)cam.destroy_cam(camHandle_, false);
        }
    }
    camHandle_ = 0;
    camExists_ = false;
    camIsActive_ = false;
    camIsRendering_ = false;
    camType_ = "NONE";
    active_ = false;

    if (host && cfg.updateStreamingFocus) {
        vise::game::Streaming streaming(host);
        (void)streaming.clear_focus();
    }
    if (frozenPed_.valid() && host) {
        (void)vise::game::Entity(host, frozenPed_).freeze_entity_position(false);
        frozenPed_ = {};
    }
    cam_.vel[0] = cam_.vel[1] = cam_.vel[2] = 0.0f;
    lastStatus_ = "Standby";
}

void RageCamSession::Toggle(const vise_host_api_v1* host, const Config& cfg) noexcept {
    if (active_) {
        Deactivate(host, cfg);
    } else {
        (void)Activate(host, cfg);
    }
}

void RageCamSession::ResetToPlayer(const vise_host_api_v1* host, const Config& cfg) noexcept {
    if (!host) {
        return;
    }
    SeedFromPlayer(host, cfg);
    if (active_ && camHandle_ != 0) {
        ApplyPoseToCam(host);
        if (cfg.updateStreamingFocus) {
            vise::game::Streaming streaming(host);
            (void)streaming.set_focus_pos_and_vel(ToVise(cam_.pos), {});
        }
    }
    lastStatus_ = "Reset camera to player viewpoint";
}

void RageCamSession::JumpToWaypoint(const vise_host_api_v1* host,
                                    const Config& cfg,
                                    const Waypoint& wp) noexcept {
    if (!host) {
        return;
    }
    if (!active_ && !Activate(host, cfg)) {
        return;
    }
    cam_.pos[0] = wp.x;
    cam_.pos[1] = wp.y;
    cam_.pos[2] = wp.z;
    cam_.vel[0] = cam_.vel[1] = cam_.vel[2] = 0.0f;
    cam_.pitch = ClampPitchDeg(wp.pitch);
    cam_.yaw = WrapDeg(wp.yaw);
    cam_.roll = WrapDeg(wp.roll);
    cam_.fov = std::clamp(wp.fov, cfg.fovMin, cfg.fovMax);

    ApplyPoseToCam(host);
    if (cfg.updateStreamingFocus) {
        vise::game::Streaming streaming(host);
        (void)streaming.set_focus_pos_and_vel(ToVise(cam_.pos), {});
    }
    lastStatus_ = "Jumped to " + wp.name;
}

void RageCamSession::BeginTeleport(const vise_host_api_v1* host,
                                   const Config& cfg,
                                   float x,
                                   float y,
                                   float z,
                                   float yawDeg,
                                   bool snapGround) noexcept {
    if (!host || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
        return;
    }

    CancelTeleport(host, cfg);

    const auto player = vise::game::Player::local(host);
    const auto ped = player.ped();
    if (!ped.valid()) {
        lastStatus_ = "Teleport unavailable: player ped invalid";
        return;
    }

    vise::game::Streaming streaming(host);
    if (streaming.is_player_switch_in_progress()) {
        lastStatus_ = "Teleport skipped: player switch in progress";
        return;
    }

    const auto veh = player.current_vehicle(false);
    const bool useVeh = veh.valid() && veh.exists();
    const vise::NativeHandle target = useVeh ? veh.handle() : ped.handle();
    const vise::Vec3 cur = vise::game::Entity(host, target).coords(true);

    teleport_.active = true;
    teleport_.isVehicle = useVeh;
    teleport_.snapGround = snapGround;
    teleport_.target = target;
    teleport_.x = x;
    teleport_.y = y;
    teleport_.z = z;
    teleport_.yawDeg = WrapDeg(yawDeg);
    teleport_.elapsedSec = 0.0f;
    teleport_.loadSceneActive = false;

    const vise::Vec3 dst{ x, y, z };
    (void)streaming.request_collision_at_coord(dst);
    (void)streaming.set_focus_pos_and_vel(dst, {});

    const float dx = x - cur.x;
    const float dy = y - cur.y;
    const float dz = z - cur.z;
    const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);

    if (dist > 80.0f) {
        (void)vise::game::Entity(host, target).freeze_entity_position(true);
        if (streaming.is_load_scene_active()) {
            (void)streaming.load_scene_stop();
        }
        teleport_.loadSceneActive = streaming.load_scene_start_sphere(dst, 60.0f, 0);
        lastStatus_ = "Streaming collision for teleport...";
        if (!teleport_.loadSceneActive) {
            FinishTeleport(host, cfg);
        }
        return;
    }

    FinishTeleport(host, cfg);
}

void RageCamSession::StepTeleport(const vise_host_api_v1* host, const Config& cfg, float dt) noexcept {
    if (!teleport_.active || !host) {
        return;
    }
    teleport_.elapsedSec += dt;

    vise::game::Entity targetEnt(host, teleport_.target);
    if (!targetEnt.exists()) {
        CancelTeleport(host, cfg);
        lastStatus_ = "Teleport canceled: entity no longer exists";
        return;
    }

    vise::game::Streaming streaming(host);
    const vise::Vec3 dst{ teleport_.x, teleport_.y, teleport_.z };
    (void)streaming.request_collision_at_coord(dst);
    (void)streaming.set_focus_pos_and_vel(dst, {});

    const bool sceneLoaded = !teleport_.loadSceneActive || streaming.is_load_scene_loaded();
    if ((sceneLoaded && teleport_.elapsedSec >= 0.05f) || teleport_.elapsedSec >= 2.0f) {
        FinishTeleport(host, cfg);
    }
}

void RageCamSession::FinishTeleport(const vise_host_api_v1* host, const Config& cfg) noexcept {
    if (!teleport_.active || !host) {
        return;
    }

    float finalZ = teleport_.z;
    if (teleport_.snapGround) {
        vise::game::World world(host);
        auto hit = world.get_ground_z_and_normal({ teleport_.x, teleport_.y, teleport_.z + 2.0f });
        if (!hit.has_value()) {
            hit = world.get_ground_z_and_normal({ teleport_.x, teleport_.y, teleport_.z + 50.0f });
        }
        if (hit.has_value() && std::isfinite(hit->z)) {
            finalZ = hit->z + (teleport_.isVehicle ? 0.5f : 1.0f);
        }
    }

    const vise::Vec3 finalPos{ teleport_.x, teleport_.y, finalZ };
    vise::game::Entity targetEnt(host, teleport_.target);
    (void)targetEnt.set_coords_and_heading(finalPos, DegToRad(teleport_.yawDeg), false, false, 0.0f);
    if (teleport_.isVehicle) {
        (void)vise::game::Vehicle(host, teleport_.target).set_on_ground_properly();
    }

    const bool keepFrozen =
        active_ && cfg.freezePlayer && SameHandle(teleport_.target, frozenPed_);
    if (!keepFrozen) {
        (void)targetEnt.freeze_entity_position(false);
    }

    vise::game::Streaming streaming(host);
    if (teleport_.loadSceneActive) {
        (void)streaming.load_scene_stop();
    }
    if (active_ && cfg.updateStreamingFocus) {
        (void)streaming.set_focus_pos_and_vel(ToVise(cam_.pos), {});
    } else {
        (void)streaming.clear_focus();
    }

    playerPos_[0] = finalPos.x;
    playerPos_[1] = finalPos.y;
    playerPos_[2] = finalPos.z;

    char buf[96]{};
    std::snprintf(buf, sizeof(buf), "Teleported %s to (%.1f, %.1f, %.1f)",
                  teleport_.isVehicle ? "vehicle" : "player",
                  finalPos.x, finalPos.y, finalPos.z);
    lastStatus_ = buf;
    teleport_ = {};
}

void RageCamSession::CancelTeleport(const vise_host_api_v1* host, const Config& cfg) noexcept {
    if (!teleport_.active) {
        return;
    }
    if (host) {
        vise::game::Streaming streaming(host);
        if (teleport_.loadSceneActive) {
            (void)streaming.load_scene_stop();
        }
        const bool keepFrozen =
            active_ && cfg.freezePlayer && SameHandle(teleport_.target, frozenPed_);
        if (!keepFrozen && teleport_.target.valid()) {
            (void)vise::game::Entity(host, teleport_.target).freeze_entity_position(false);
        }
        if (active_ && cfg.updateStreamingFocus) {
            (void)streaming.set_focus_pos_and_vel(ToVise(cam_.pos), {});
        } else {
            (void)streaming.clear_focus();
        }
    }
    teleport_ = {};
}

void RageCamSession::SetSpeed(float speed) noexcept {
    cam_.speed = std::clamp(speed, kSpeedMin, kSpeedMax);
}

void RageCamSession::SetFov(const vise_host_api_v1* host, const Config& cfg, float fovDeg) noexcept {
    cam_.fov = std::clamp(fovDeg, cfg.fovMin, cfg.fovMax);
    if (active_ && host && camHandle_ != 0) {
        (void)vise::game::Camera(host).set_cam_fov(camHandle_, cam_.fov);
    }
}

void RageCamSession::SetRoll(const vise_host_api_v1* host, float rollDeg) noexcept {
    cam_.roll = WrapDeg(rollDeg);
    if (active_ && host && camHandle_ != 0) {
        (void)vise::game::Camera(host).set_cam_rot(
            camHandle_, { DegToRad(cam_.pitch), DegToRad(cam_.roll), DegToRad(cam_.yaw) }, 2, true);
    }
}

void RageCamSession::ApplyFreezeSetting(const vise_host_api_v1* host, bool freeze) noexcept {
    if (!active_ || !host) {
        return;
    }
    if (freeze) {
        if (!frozenPed_.valid()) {
            const auto ped = vise::game::Player::local(host).ped();
            if (ped.valid()) {
                frozenPed_ = ped.handle();
                (void)ped.freeze_entity_position(true);
            }
        }
    } else if (frozenPed_.valid()) {
        (void)vise::game::Entity(host, frozenPed_).freeze_entity_position(false);
        frozenPed_ = {};
    }
}

void RageCamSession::Tick(const vise_host_api_v1* host,
                          const CamInput& in,
                          const Config& cfg,
                          float dt) noexcept {
    if (!host) {
        return;
    }
    InitFromConfig(cfg);

    if (in.toggleCam) {
        Toggle(host, cfg);
    }

    if (teleport_.active) {
        StepTeleport(host, cfg, dt);
    }

    const auto player = vise::game::Player::local(host);
    const auto ped = player.ped();
    playerValid_ = ped.valid();
    if (playerValid_) {
        const vise::Vec3 ppos = ped.coords(true);
        if (vise::game::is_finite(ppos)) {
            playerPos_[0] = ppos.x;
            playerPos_[1] = ppos.y;
            playerPos_[2] = ppos.z;
        }
        const auto veh = player.current_vehicle(false);
        inVehicle_ = veh.valid() && veh.exists();
    } else {
        inVehicle_ = false;
    }

    if (!active_) {
        return;
    }

    QueryCamState(host);
    if (!camExists_) {
        (void)CreateAndActivateCam(host);
        if (camHandle_ == 0) {
            return;
        }
    } else if (!camIsActive_ || !camIsRendering_) {
        AssertCamActiveAndRendering(host);
        QueryCamState(host);
    }

    Integrate(cam_, in, cfg, dt);
    ApplyPoseToCam(host);

    if (cfg.updateStreamingFocus && !teleport_.active) {
        vise::game::Streaming streaming(host);
        (void)streaming.set_focus_pos_and_vel(ToVise(cam_.pos), ToVise(cam_.vel));
    }
}

SessionSnapshot RageCamSession::Snapshot() const noexcept {
    SessionSnapshot s{};
    s.active = active_;
    s.playerValid = playerValid_;
    s.inVehicle = inVehicle_;
    s.teleportPending = teleport_.active;
    s.camHandle = camHandle_;
    s.camExists = camExists_;
    s.camIsActive = camIsActive_;
    s.camIsRendering = camIsRendering_;
    s.lastCreateStatus = lastCreateStatus_;
    s.lastRenderStatus = lastRenderStatus_;
    s.camType = camType_;
    s.cam = cam_;
    s.playerPos[0] = playerPos_[0];
    s.playerPos[1] = playerPos_[1];
    s.playerPos[2] = playerPos_[2];
    s.lastStatus = lastStatus_;
    return s;
}

} // namespace vc
