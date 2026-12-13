// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <Windows.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace vc {

enum class HudMode : uint8_t { Minimal = 0, Hidden = 1 };
// Ctrl+F4 cycles clockwise through the corners.
enum class HudCorner : uint8_t { TopLeft = 0, TopRight = 1, BottomRight = 2, BottomLeft = 3 };

constexpr float kSpeedMin = 0.05f;
constexpr float kSpeedMax = 50.0f;

constexpr uint32_t kPadTriggerRT = 0xFF01u;
constexpr uint32_t kPadTriggerLT = 0xFF02u;

struct ControlsConfig {
    // Keyboard bindings (VK_*)
    uint32_t keyToggleFreecam = 0x7B;   // F12, no modifiers
    uint32_t keyToggleMenu = 0x7A;      // F11, no modifiers
    uint32_t keyTeleport = 0x54;        // T, held with keyTeleportMods, freecam only
    int keyTeleportMods = 1;            // exact modifiers: 1 Ctrl + 2 Shift + 4 Alt
    uint32_t keyMoveForward = 0x57;     // W
    uint32_t keyMoveBack = 0x53;        // S
    uint32_t keyMoveLeft = 0x41;        // A
    uint32_t keyMoveRight = 0x44;       // D
    uint32_t keyMoveUp = 0x20;          // Space
    uint32_t keyMoveDown = 0x43;        // C (secondary VK_LCONTROL also supported)
    uint32_t keySpeedFast = 0xA0;       // LShift
    uint32_t keySpeedSlow = 0xA4;       // LAlt
    // Controller bindings (XINPUT_GAMEPAD_* bitmasks + virtual trigger codes)
    uint32_t padChordMod1 = 0x0100;     // LB
    uint32_t padChordMod2 = 0x0200;     // RB
    uint32_t padToggleFreecam = 0;      // off: L3 + R3 toggles freecam
    uint32_t padToggleMenu = 0x8000;    // Y (LB + RB + X belongs to VImenu)
    uint32_t padTeleport = 0x1000;      // A
    uint32_t padMoveUp = kPadTriggerRT;   // RT
    uint32_t padMoveDown = kPadTriggerLT; // LT
    uint32_t padSpeedBoost = 0x0040;    // LS click
};

struct FlightKeys {
    uint32_t forward = 'W';
    uint32_t back = 'S';
    uint32_t left = 'A';
    uint32_t right = 'D';
    uint32_t up = VK_SPACE;
    uint32_t down = 'C';
    uint32_t rollLeft = 'Q';
    uint32_t rollRight = 'E';
    uint32_t boost = VK_SHIFT;
    uint32_t slow = VK_MENU;
    uint32_t fovIn = 'Z';
    uint32_t fovOut = 'X';
    uint32_t reset = 'R';
    uint32_t teleport = 'T';
    uint32_t speedUp = VK_OEM_PLUS;     // numpad + also works
    uint32_t speedDown = VK_OEM_MINUS;  // numpad - also works
};

struct Config {
    // [hotkeys]
    bool requireCtrl = true;
    bool requireShift = false;
    bool requireAlt = false;
    uint32_t toggleHudVk = VK_F1;
    uint32_t cornerVk = VK_F4;
    // [hud]
    HudMode hudMode = HudMode::Minimal;
    HudCorner hudCorner = HudCorner::TopRight;
    float hudOpacity = 0.8f;
    float menuScale = 1.20f;  // 0.75 - 1.75 trainer & HUD scale multiplier
    // [mouse]
    float mouseSens = 0.08f;  // degrees per raw count
    bool mouseInvertY = false;
    bool wheelAdjustsFov = false;  // wheel_mode=speed|fov
    // [gamepad]
    float padLookRate = 120.0f;  // degrees/s at full deflection
    int dzLeft = 7849;           // XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE
    int dzRight = 8689;          // XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE
    int dzTrigger = 30;          // XINPUT_GAMEPAD_TRIGGER_THRESHOLD
    float responseExpo = 0.6f;   // 0 = linear, 1 = cubic
    bool padInvertY = false;
    // [camera]
    float baseSpeed = 18.0f;   // meters/s at 1.0x
    float speedDefault = 1.0f;
    float speedStep = 1.25f;   // multiplier per wheel notch / +- press / D-pad press
    float boostMult = 4.0f;
    float slowMult = 0.2f;
    float moveDamping = 8.0f;  // exponential smoothing rate (0 = instant)
    float rollRate = 45.0f;    // degrees/s
    float fovRate = 30.0f;     // degrees/s (Z/X, D-pad left/right)
    float fovDefault = 50.0f;  // fallback FOV in degrees
    float fovMin = 10.0f;
    float fovMax = 130.0f;     // SET_CAM_FOV cap
    float fovStep = 2.0f;      // degrees per wheel notch (wheel_mode=fov)
    bool freezePlayer = true;
    bool updateStreamingFocus = true;
    bool teleportGroundSnap = true;
    // [keys]
    FlightKeys keys{};
    // [controls]
    ControlsConfig controls{};
};

std::filesystem::path GetModuleDirectory(HMODULE hModule);
std::filesystem::path GetIniPath(const std::filesystem::path& moduleDir);
// Writes a commented default ViceCam.ini when none exists, then loads it. Missing or
// invalid keys keep their defaults; numbers are clamped to sane ranges.
Config LoadOrCreateConfig(const std::filesystem::path& moduleDir);
void SaveHudMode(const std::filesystem::path& moduleDir, HudMode mode);
void SaveHudCorner(const std::filesystem::path& moduleDir, HudCorner corner);
void SaveMenuScale(const std::filesystem::path& moduleDir, float scale);

// "W", "f2", "Space", "Insert", "Plus", "0x41" ... -> virtual-key code; 0 when unknown.
uint32_t ParseKey(std::wstring_view name);
// Inverse of ParseKey: the INI name for a virtual-key code ("F2", "Insert", "0x6A").
std::wstring KeyName(uint32_t vk);
// Friendly human-readable display names for UI badges/legends.
std::wstring FriendlyKeyName(uint32_t vk);
std::wstring FriendlyPadName(uint32_t code);

// Reads one key from an INI file, with a trailing "; comment" and whitespace stripped.
std::wstring ReadIniString(const std::wstring& iniPath, const wchar_t* section, const wchar_t* key);

} // namespace vc
