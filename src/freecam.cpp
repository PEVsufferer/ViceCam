#include "freecam.h"

#include "backend.h"
#include "input.h"

#include <algorithm>
#include <mutex>
#include <vector>

namespace vc::FreeCam {

namespace {

enum class CmdType : uint8_t {
    Toggle,
    SetActive,
    ResetToPlayer,
    TeleportPlayerHere,
    JumpToWaypoint,
    TeleportToWaypoint,
    SetSpeed,
    SetFov,
    SetRoll,
    ApplyFreeze,
};

struct Command {
    CmdType type = CmdType::Toggle;
    bool flag = false;
    float value = 0.0f;
    Waypoint wp{};
};

std::filesystem::path g_moduleDir;
std::filesystem::path g_waypointsPath;
std::vector<Waypoint> g_waypoints;
int g_activeWaypointIdx = -1;
bool g_autoCycle = false;
float g_autoCycleIntervalSec = 5.0f;
float g_autoCycleElapsedSec = 0.0f;
bool g_hideMenuDuringTour = true;

std::mutex g_mailboxMutex;
Config g_sharedCfg{};
float g_heldMove[3]{};
float g_heldSpeedMul = 1.0f;
CamInput g_pendingDeltas{};
CamInput g_lastInput{};
std::vector<Command> g_pendingCmds;
SessionSnapshot g_snapshot{};

RageCamSession g_scriptSession;
IGameBackend* g_backend = nullptr;  // set once in Initialize (render thread)

void MergeLiveOverrides(Config& dst, const Config& incoming) {
    dst.requireCtrl = incoming.requireCtrl;
    dst.requireShift = incoming.requireShift;
    dst.requireAlt = incoming.requireAlt;
    dst.toggleCamVk = incoming.toggleCamVk;
    dst.toggleCamAltVk = incoming.toggleCamAltVk;
    dst.toggleHudVk = incoming.toggleHudVk;
    dst.inspectorVk = incoming.inspectorVk;
    dst.cornerVk = incoming.cornerVk;
    dst.hudMode = incoming.hudMode;
    dst.hudCorner = incoming.hudCorner;
    dst.hudOpacity = incoming.hudOpacity;
    dst.mouseSens = incoming.mouseSens;
    dst.mouseInvertY = incoming.mouseInvertY;
    dst.wheelAdjustsFov = incoming.wheelAdjustsFov;
    dst.padLookRate = incoming.padLookRate;
    dst.dzLeft = incoming.dzLeft;
    dst.dzRight = incoming.dzRight;
    dst.dzTrigger = incoming.dzTrigger;
    dst.responseExpo = incoming.responseExpo;
    dst.padInvertY = incoming.padInvertY;
    dst.baseSpeed = incoming.baseSpeed;
    dst.speedDefault = incoming.speedDefault;
    dst.speedStep = incoming.speedStep;
    dst.boostMult = incoming.boostMult;
    dst.slowMult = incoming.slowMult;
    dst.moveDamping = incoming.moveDamping;
    dst.rollRate = incoming.rollRate;
    dst.fovRate = incoming.fovRate;
    dst.fovDefault = incoming.fovDefault;
    dst.fovMin = incoming.fovMin;
    dst.fovMax = incoming.fovMax;
    dst.fovStep = incoming.fovStep;
    dst.freezePlayer = incoming.freezePlayer;
    dst.updateStreamingFocus = incoming.updateStreamingFocus;
    dst.teleportGroundSnap = incoming.teleportGroundSnap;
    dst.keys = incoming.keys;
    dst.controls = incoming.controls;
}

void PushCommand(Command cmd) {
    std::lock_guard<std::mutex> lock(g_mailboxMutex);
    g_pendingCmds.push_back(std::move(cmd));
}

void VISE_CALL OnScriptTick(const vise_host_api_v1* host, float dtSeconds) {
    Config cfg{};
    CamInput in{};
    std::vector<Command> cmds;
    {
        std::lock_guard<std::mutex> lock(g_mailboxMutex);
        cfg = g_sharedCfg;
        in = g_pendingDeltas;
        g_pendingDeltas = {};
        // Held movement axes & boost/slow multiplier stay active across script ticks until updated by TickRender.
        in.move[0] = g_heldMove[0];
        in.move[1] = g_heldMove[1];
        in.move[2] = g_heldMove[2];
        in.speedMul = g_heldSpeedMul;
        cmds.swap(g_pendingCmds);
    }

    for (const Command& cmd : cmds) {
        switch (cmd.type) {
            case CmdType::Toggle:
                g_scriptSession.Toggle(host, cfg);
                break;
            case CmdType::SetActive:
                if (cmd.flag) {
                    (void)g_scriptSession.Activate(host, cfg);
                } else {
                    g_scriptSession.Deactivate(host, cfg);
                }
                break;
            case CmdType::ResetToPlayer:
                g_scriptSession.ResetToPlayer(host, cfg);
                break;
            case CmdType::TeleportPlayerHere: {
                const SessionSnapshot cur = g_scriptSession.Snapshot();
                g_scriptSession.BeginTeleport(
                    host, cfg, cur.cam.pos[0], cur.cam.pos[1], cur.cam.pos[2], cur.cam.yaw, cmd.flag);
                break;
            }
            case CmdType::JumpToWaypoint:
                g_scriptSession.JumpToWaypoint(host, cfg, cmd.wp);
                break;
            case CmdType::TeleportToWaypoint:
                g_scriptSession.BeginTeleport(
                    host, cfg, cmd.wp.x, cmd.wp.y, cmd.wp.z, cmd.wp.yaw, cmd.flag);
                break;
            case CmdType::SetSpeed:
                g_scriptSession.SetSpeed(cmd.value);
                break;
            case CmdType::SetFov:
                g_scriptSession.SetFov(host, cfg, cmd.value);
                break;
            case CmdType::SetRoll:
                g_scriptSession.SetRoll(host, cmd.value);
                break;
            case CmdType::ApplyFreeze:
                g_scriptSession.ApplyFreezeSetting(host, cmd.flag);
                break;
        }
    }

    g_scriptSession.Tick(host, in, cfg, dtSeconds);
    const SessionSnapshot updated = g_scriptSession.Snapshot();
    {
        std::lock_guard<std::mutex> lock(g_mailboxMutex);
        g_snapshot = updated;
    }
}

} // namespace

void Initialize(const std::filesystem::path& moduleDir, const Config& cfg) {
    g_moduleDir = moduleDir;
    g_waypointsPath = GetWaypointsPath(moduleDir);
    g_waypoints = LoadWaypoints(g_waypointsPath);
    g_activeWaypointIdx = g_waypoints.empty() ? -1 : 0;

    {
        std::lock_guard<std::mutex> lock(g_mailboxMutex);
        g_sharedCfg = cfg;
        g_snapshot.cam = MakeInitialCamState(cfg);
    }

    g_backend = &DetectRuntime();
    g_backend->Start(&OnScriptTick);
}

void OnConfigReloaded(const Config& cfg) {
    std::lock_guard<std::mutex> lock(g_mailboxMutex);
    MergeLiveOverrides(g_sharedCfg, cfg);
}

void TickRender(const Config& cfg, float dt, bool focused, bool textInputActive) {
    const CamInput in = Input::Poll(cfg, dt, focused, textInputActive);

    bool snapActive = false;
    bool snapTeleportHere = false;
    bool snapGround = true;

    {
        std::lock_guard<std::mutex> lock(g_mailboxMutex);
        g_lastInput = in;
        g_heldMove[0] = in.move[0];
        g_heldMove[1] = in.move[1];
        g_heldMove[2] = in.move[2];
        g_heldSpeedMul = in.speedMul;

        g_pendingDeltas.lookDeg[0] += in.lookDeg[0];
        g_pendingDeltas.lookDeg[1] += in.lookDeg[1];
        g_pendingDeltas.lookDeg[2] += in.lookDeg[2];
        g_pendingDeltas.fovDeltaDeg += in.fovDeltaDeg;
        g_pendingDeltas.speedSteps += in.speedSteps;
        g_pendingDeltas.reset = g_pendingDeltas.reset || in.reset;
        g_pendingDeltas.toggleCam = g_pendingDeltas.toggleCam || in.toggleCam;

        snapActive = g_snapshot.active;
        snapGround = g_sharedCfg.teleportGroundSnap;
        snapTeleportHere = in.teleportHere && snapActive;
    }

    if (snapTeleportHere) {
        Command cmd{};
        cmd.type = CmdType::TeleportPlayerHere;
        cmd.flag = snapGround;
        PushCommand(std::move(cmd));
    }

    if (g_autoCycle && !g_waypoints.empty()) {
        g_autoCycleElapsedSec += std::clamp(dt, 0.0f, 0.25f);
        if (g_autoCycleElapsedSec >= g_autoCycleIntervalSec) {
            g_autoCycleElapsedSec = 0.0f;
            StepWaypoint(1);
        }
    } else {
        g_autoCycleElapsedSec = 0.0f;
    }

    Input::SetCaptured(snapActive);
}

void Toggle() {
    PushCommand(Command{ CmdType::Toggle });
}

void SetActive(bool active) {
    Command cmd{};
    cmd.type = CmdType::SetActive;
    cmd.flag = active;
    PushCommand(std::move(cmd));
}

void ResetToPlayer() {
    PushCommand(Command{ CmdType::ResetToPlayer });
}

void TeleportPlayerHere(bool snapGround) {
    Command cmd{};
    cmd.type = CmdType::TeleportPlayerHere;
    cmd.flag = snapGround;
    PushCommand(std::move(cmd));
}

void JumpToWaypoint(const Waypoint& wp) {
    Command cmd{};
    cmd.type = CmdType::JumpToWaypoint;
    cmd.wp = wp;
    PushCommand(std::move(cmd));
}

void TeleportToWaypoint(const Waypoint& wp, bool snapGround) {
    Command cmd{};
    cmd.type = CmdType::TeleportToWaypoint;
    cmd.flag = snapGround;
    cmd.wp = wp;
    PushCommand(std::move(cmd));
}

void SetSpeed(float speed) {
    Command cmd{};
    cmd.type = CmdType::SetSpeed;
    cmd.value = speed;
    PushCommand(std::move(cmd));
}

void SetFov(float fovDeg) {
    Command cmd{};
    cmd.type = CmdType::SetFov;
    cmd.value = fovDeg;
    PushCommand(std::move(cmd));
}

void SetRoll(float rollDeg) {
    Command cmd{};
    cmd.type = CmdType::SetRoll;
    cmd.value = rollDeg;
    PushCommand(std::move(cmd));
}

void SetDamping(float damping) {
    std::lock_guard<std::mutex> lock(g_mailboxMutex);
    g_sharedCfg.moveDamping = std::clamp(damping, 0.0f, 60.0f);
}

float Damping() {
    std::lock_guard<std::mutex> lock(g_mailboxMutex);
    return g_sharedCfg.moveDamping;
}

void SetFreezePlayer(bool freeze) {
    {
        std::lock_guard<std::mutex> lock(g_mailboxMutex);
        g_sharedCfg.freezePlayer = freeze;
    }
    Command cmd{};
    cmd.type = CmdType::ApplyFreeze;
    cmd.flag = freeze;
    PushCommand(std::move(cmd));
}

bool FreezePlayer() {
    std::lock_guard<std::mutex> lock(g_mailboxMutex);
    return g_sharedCfg.freezePlayer;
}

void SetUpdateStreamingFocus(bool enabled) {
    std::lock_guard<std::mutex> lock(g_mailboxMutex);
    g_sharedCfg.updateStreamingFocus = enabled;
}

bool UpdateStreamingFocus() {
    std::lock_guard<std::mutex> lock(g_mailboxMutex);
    return g_sharedCfg.updateStreamingFocus;
}

void SetTeleportGroundSnap(bool enabled) {
    std::lock_guard<std::mutex> lock(g_mailboxMutex);
    g_sharedCfg.teleportGroundSnap = enabled;
}

bool TeleportGroundSnap() {
    std::lock_guard<std::mutex> lock(g_mailboxMutex);
    return g_sharedCfg.teleportGroundSnap;
}

const std::vector<Waypoint>& Waypoints() {
    return g_waypoints;
}

bool SaveCurrentAsWaypoint(const std::string& name) {
    const SessionSnapshot snap = GetSnapshot();
    Waypoint wp{};
    wp.name = name.empty() ? ("Benchmark " + std::to_string(g_waypoints.size() + 1)) : name;
    wp.x = snap.cam.pos[0];
    wp.y = snap.cam.pos[1];
    wp.z = snap.cam.pos[2];
    wp.pitch = snap.cam.pitch;
    wp.yaw = snap.cam.yaw;
    wp.roll = snap.cam.roll;
    wp.fov = snap.cam.fov;
    g_waypoints.push_back(std::move(wp));
    g_activeWaypointIdx = static_cast<int>(g_waypoints.size()) - 1;
    return SaveWaypoints(g_waypointsPath, g_waypoints);
}

bool OverwriteWaypoint(size_t index) {
    if (index >= g_waypoints.size()) {
        return false;
    }
    const SessionSnapshot snap = GetSnapshot();
    Waypoint& wp = g_waypoints[index];
    wp.x = snap.cam.pos[0];
    wp.y = snap.cam.pos[1];
    wp.z = snap.cam.pos[2];
    wp.pitch = snap.cam.pitch;
    wp.yaw = snap.cam.yaw;
    wp.roll = snap.cam.roll;
    wp.fov = snap.cam.fov;
    return SaveWaypoints(g_waypointsPath, g_waypoints);
}

bool DeleteWaypoint(size_t index) {
    if (index >= g_waypoints.size()) {
        return false;
    }
    g_waypoints.erase(g_waypoints.begin() + static_cast<std::ptrdiff_t>(index));
    if (g_waypoints.empty()) {
        g_activeWaypointIdx = -1;
        g_autoCycle = false;
    } else if (g_activeWaypointIdx >= static_cast<int>(g_waypoints.size())) {
        g_activeWaypointIdx = static_cast<int>(g_waypoints.size()) - 1;
    }
    return SaveWaypoints(g_waypointsPath, g_waypoints);
}

void StepWaypoint(int delta) {
    if (g_waypoints.empty()) {
        return;
    }
    const int n = static_cast<int>(g_waypoints.size());
    if (g_activeWaypointIdx < 0) {
        g_activeWaypointIdx = 0;
    } else {
        g_activeWaypointIdx = ((g_activeWaypointIdx + delta) % n + n) % n;
    }
    JumpToWaypoint(g_waypoints[static_cast<size_t>(g_activeWaypointIdx)]);
}

void SetAutoCycle(bool enabled, float intervalSec) {
    g_autoCycle = enabled && !g_waypoints.empty();
    g_autoCycleIntervalSec = std::clamp(intervalSec, 1.0f, 120.0f);
    if (!g_autoCycle) {
        g_autoCycleElapsedSec = 0.0f;
    } else if (g_activeWaypointIdx < 0 && !g_waypoints.empty()) {
        g_activeWaypointIdx = 0;
        JumpToWaypoint(g_waypoints[0]);
    }
}

bool IsAutoCycleEnabled() {
    return g_autoCycle;
}

float AutoCycleInterval() {
    return g_autoCycleIntervalSec;
}

int ActiveWaypointIndex() {
    return g_activeWaypointIdx;
}

void SetHideMenuDuringTour(bool hide) {
    g_hideMenuDuringTour = hide;
}

bool HideMenuDuringTour() {
    return g_hideMenuDuringTour;
}

SessionSnapshot GetSnapshot() {
    std::lock_guard<std::mutex> lock(g_mailboxMutex);
    return g_snapshot;
}

CamInput GetLastInput() {
    std::lock_guard<std::mutex> lock(g_mailboxMutex);
    return g_lastInput;
}

rage::RuntimeStatus GetRuntimeStatus() {
    return g_backend ? g_backend->Status() : rage::RuntimeStatus{};
}

const char* RuntimeName() {
    return g_backend ? g_backend->Name() : "Starting";
}

bool IsActive() {
    std::lock_guard<std::mutex> lock(g_mailboxMutex);
    return g_snapshot.active;
}

void RestoreForProcessExit() {
    if (g_backend) {
        g_backend->ShutdownForProcessExit();
    }
}

} // namespace vc::FreeCam
