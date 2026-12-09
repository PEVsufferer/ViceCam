#include "config.h"

#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <fstream>
#include <string>

namespace vc {

namespace {

constexpr char kDefaultIni[] =
    "; ViceCam configuration (Standalone DirectX 12 FreeCam & Benchmark).\n"
    "; Edits are hot-reloaded while the game runs.\n"
    "; Key names: A-Z, 0-9, F1-F24, Space, Shift, Ctrl, Alt, Tab, Insert, Plus, Minus,\n"
    ";            LBracket, RBracket, Up, Down, Left, Right, or hex (0x41).\n"
    "\n"
    "[hotkeys]\n"
    "require_ctrl=1      ; modifiers for toggle_cam / toggle_hud / inspector / corner\n"
    "require_shift=0\n"
    "require_alt=0\n"
    "toggle_cam=F2\n"
    "toggle_cam_alt=Insert ; pressed alone, no modifiers. Empty = disabled\n"
    "toggle_hud=F1\n"
    "inspector=F3\n"
    "corner=F4\n"
    "\n"
    "[hud]\n"
    "mode=minimal        ; minimal|hidden\n"
    "corner=top_right    ; top_left|top_right|bottom_right|bottom_left\n"
    "opacity=0.8\n"
    "menu_scale=1.20     ; 0.75 - 1.75 trainer & pill UI scale\n"
    "\n"
    "[mouse]\n"
    "sens=0.08           ; degrees per raw count\n"
    "invert_y=0\n"
    "wheel_mode=speed    ; speed|fov\n"
    "\n"
    "[gamepad]\n"
    "look_rate=120       ; degrees/s at full deflection\n"
    "dz_left=7849\n"
    "dz_right=8689\n"
    "dz_trigger=30\n"
    "response_expo=0.6   ; 0 = linear, 1 = cubic\n"
    "invert_y=0\n"
    "\n"
    "[camera]\n"
    "base_speed=18       ; meters/s at 1.0x\n"
    "speed_default=1     ; 0.05 - 50\n"
    "speed_step=1.25     ; multiplier per wheel notch, +/- press, D-pad up/down\n"
    "boost_mult=4\n"
    "slow_mult=0.2\n"
    "move_damping=8      ; exponential velocity damping (0 = instant)\n"
    "roll_rate=45        ; degrees/s\n"
    "fov_rate=30         ; degrees/s for Z/X and D-pad left/right\n"
    "fov_default=50      ; degrees when gameplay FOV is unavailable\n"
    "fov_min=10\n"
    "fov_max=130\n"
    "fov_step=2          ; degrees per wheel notch with wheel_mode=fov\n"
    "freeze_player=1     ; freeze protagonist while FreeCam is active\n"
    "update_streaming_focus=1 ; stream world around FreeCam\n"
    "teleport_ground_snap=1   ; probe ground Z when teleporting player\n"
    "\n"
    "[keys]\n"
    "forward=W\n"
    "back=S\n"
    "left=A\n"
    "right=D\n"
    "up=Space\n"
    "down=C\n"
    "roll_left=Q\n"
    "roll_right=E\n"
    "boost=Shift\n"
    "slow=Alt\n"
    "fov_in=Z\n"
    "fov_out=X\n"
    "reset=R\n"
    "teleport=T\n"
    "speed_up=Plus\n"
    "speed_down=Minus\n"
    "\n"
    "[controls]\n"
    "key_toggle_freecam=0x71\n"
    "key_toggle_menu=0x72\n"
    "key_teleport=0x54\n"
    "key_move_forward=0x57\n"
    "key_move_back=0x53\n"
    "key_move_left=0x41\n"
    "key_move_right=0x44\n"
    "key_move_up=0x20\n"
    "key_move_down=0x43\n"
    "key_speed_fast=0xA0\n"
    "key_speed_slow=0xA4\n"
    "pad_chord_mod1=0x0100\n"
    "pad_chord_mod2=0x0200\n"
    "pad_toggle_freecam=0x8000\n"
    "pad_toggle_menu=0x4000\n"
    "pad_teleport=0x1000\n"
    "pad_move_up=0xFF01\n"
    "pad_move_down=0xFF02\n"
    "pad_speed_boost=0x0040\n";

void ReadFloat(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, float& out, float lo, float hi) {
    const std::wstring s = ReadIniString(ini, sec, key);
    wchar_t* end = nullptr;
    const float v = std::wcstof(s.c_str(), &end);
    if (!s.empty() && end != s.c_str()) {
        out = std::clamp(v, lo, hi);
    }
}

void ReadInt(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, int& out, int lo, int hi) {
    const std::wstring s = ReadIniString(ini, sec, key);
    wchar_t* end = nullptr;
    const long v = std::wcstol(s.c_str(), &end, 10);
    if (!s.empty() && end != s.c_str()) {
        out = std::clamp(static_cast<int>(v), lo, hi);
    }
}

void ReadBool(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, bool& out) {
    const std::wstring s = ReadIniString(ini, sec, key);
    if (!s.empty()) {
        out = (s == L"1" || _wcsicmp(s.c_str(), L"true") == 0);
    }
}

void ReadKey(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, uint32_t& out) {
    if (const uint32_t vk = ParseKey(ReadIniString(ini, sec, key)); vk != 0) {
        out = vk;
    }
}

void ReadHexOrKey(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, uint32_t& out) {
    const std::wstring s = ReadIniString(ini, sec, key);
    if (s.empty()) {
        return;
    }
    if (const uint32_t vk = ParseKey(s); vk != 0) {
        out = vk;
        return;
    }
    wchar_t* end = nullptr;
    const unsigned long v = std::wcstoul(s.c_str(), &end, 0);
    if (end != s.c_str() && v > 0 && v <= 0xFFFFu) {
        out = static_cast<uint32_t>(v);
    }
}

void ReadPadCode(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, uint32_t& out) {
    const std::wstring s = ReadIniString(ini, sec, key);
    if (s.empty()) {
        return;
    }
    wchar_t* end = nullptr;
    const unsigned long v = std::wcstoul(s.c_str(), &end, 0);
    if (end != s.c_str() && v > 0 && v <= 0xFFFFu) {
        out = static_cast<uint32_t>(v);
    }
}

bool ReadChoice(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, const wchar_t* value) {
    return _wcsicmp(ReadIniString(ini, sec, key).c_str(), value) == 0;
}

constexpr const wchar_t* kCornerNames[] = { L"top_left", L"top_right", L"bottom_right", L"bottom_left" };

struct NamedKey {
    const wchar_t* name;
    uint32_t vk;
};
constexpr NamedKey kNamedKeys[] = {
    { L"Space", VK_SPACE }, { L"Shift", VK_SHIFT }, { L"Ctrl", VK_CONTROL }, { L"Control", VK_CONTROL },
    { L"Alt", VK_MENU }, { L"Tab", VK_TAB }, { L"Insert", VK_INSERT }, { L"Ins", VK_INSERT },
    { L"Plus", VK_OEM_PLUS }, { L"Minus", VK_OEM_MINUS }, { L"LBracket", VK_OEM_4 }, { L"RBracket", VK_OEM_6 },
    { L"Up", VK_UP }, { L"Down", VK_DOWN }, { L"Left", VK_LEFT }, { L"Right", VK_RIGHT },
};

} // namespace

std::wstring ReadIniString(const std::wstring& iniPath, const wchar_t* section, const wchar_t* key) {
    wchar_t buf[1024]{};
    GetPrivateProfileStringW(section, key, L"", buf, static_cast<DWORD>(std::size(buf)), iniPath.c_str());
    std::wstring s(buf);
    // GetPrivateProfileString keeps trailing "; comment" text: strip it and whitespace.
    if (const size_t semi = s.find(L';'); semi != std::wstring::npos) {
        s.resize(semi);
    }
    while (!s.empty() && std::iswspace(s.back())) {
        s.pop_back();
    }
    return s;
}

std::filesystem::path GetModuleDirectory(HMODULE hModule) {
    wchar_t path[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(hModule, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return std::filesystem::current_path();
    }
    return std::filesystem::path(path).parent_path();
}

std::filesystem::path GetIniPath(const std::filesystem::path& moduleDir) {
    return moduleDir / L"ViceCam.ini";
}

uint32_t ParseKey(std::wstring_view name) {
    if (name.empty()) {
        return 0;
    }
    if (name.size() == 1) {
        const wchar_t c = static_cast<wchar_t>(std::towupper(name[0]));
        if ((c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9')) {
            return c;
        }
        switch (c) {
            case L'+': return VK_OEM_PLUS;
            case L'-': return VK_OEM_MINUS;
            case L'[': return VK_OEM_4;
            case L']': return VK_OEM_6;
            default: return 0;
        }
    }
    const std::wstring s(name);
    if ((s[0] == L'F' || s[0] == L'f') && std::iswdigit(s[1])) {
        const int n = _wtoi(s.c_str() + 1);
        return (n >= 1 && n <= 24) ? static_cast<uint32_t>(VK_F1 + n - 1) : 0;
    }
    if (s.size() > 2 && s[0] == L'0' && (s[1] == L'x' || s[1] == L'X')) {
        const unsigned long v = std::wcstoul(s.c_str() + 2, nullptr, 16);
        return (v > 0 && v < 0xFF) ? static_cast<uint32_t>(v) : 0;
    }
    for (const NamedKey& n : kNamedKeys) {
        if (_wcsicmp(s.c_str(), n.name) == 0) {
            return n.vk;
        }
    }
    return 0;
}

std::wstring KeyName(uint32_t vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    if (vk >= VK_F1 && vk <= VK_F24) {
        return L"F" + std::to_wstring(vk - VK_F1 + 1);
    }
    for (const NamedKey& n : kNamedKeys) {  // first entry per code is the canonical name
        if (n.vk == vk) {
            return n.name;
        }
    }
    wchar_t hex[8]{};
    swprintf_s(hex, L"0x%02X", vk & 0xFF);
    return hex;
}

std::wstring FriendlyKeyName(uint32_t vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    if (vk >= VK_F1 && vk <= VK_F24) {
        return L"F" + std::to_wstring(vk - VK_F1 + 1);
    }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) {
        return L"Num " + std::to_wstring(vk - VK_NUMPAD0);
    }
    switch (vk) {
        case VK_SPACE: return L"Space";
        case VK_LSHIFT: return L"LShift";
        case VK_RSHIFT: return L"RShift";
        case VK_SHIFT: return L"Shift";
        case VK_LCONTROL: return L"Left Ctrl";
        case VK_RCONTROL: return L"Right Ctrl";
        case VK_CONTROL: return L"Ctrl";
        case VK_LMENU: return L"LAlt";
        case VK_RMENU: return L"RAlt";
        case VK_MENU: return L"Alt";
        case VK_TAB: return L"Tab";
        case VK_RETURN: return L"Enter";
        case VK_BACK: return L"Backspace";
        case VK_DELETE: return L"Delete";
        case VK_INSERT: return L"Insert";
        case VK_ESCAPE: return L"Esc";
        case VK_CAPITAL: return L"Caps Lock";
        case VK_UP: return L"Up";
        case VK_DOWN: return L"Down";
        case VK_LEFT: return L"Left";
        case VK_RIGHT: return L"Right";
        case VK_HOME: return L"Home";
        case VK_END: return L"End";
        case VK_PRIOR: return L"Page Up";
        case VK_NEXT: return L"Page Down";
        case VK_OEM_PLUS: return L"+";
        case VK_OEM_MINUS: return L"-";
        case VK_OEM_4: return L"[";
        case VK_OEM_6: return L"]";
        case VK_OEM_3: return L"~";
        case 0: return L"Unbound";
        default: break;
    }
    wchar_t hex[8]{};
    swprintf_s(hex, L"0x%02X", vk & 0xFFu);
    return hex;
}

std::wstring FriendlyPadName(uint32_t code) {
    switch (code) {
        case kPadTriggerRT: return L"RT";
        case kPadTriggerLT: return L"LT";
        case 0x0001u: return L"D-Up";
        case 0x0002u: return L"D-Down";
        case 0x0004u: return L"D-Left";
        case 0x0008u: return L"D-Right";
        case 0x0010u: return L"Start";
        case 0x0020u: return L"Back";
        case 0x0040u: return L"LS";
        case 0x0080u: return L"RS";
        case 0x0100u: return L"LB";
        case 0x0200u: return L"RB";
        case 0x1000u: return L"A";
        case 0x2000u: return L"B";
        case 0x4000u: return L"X";
        case 0x8000u: return L"Y";
        case 0: return L"Unbound";
        default: break;
    }
    wchar_t hex[10]{};
    swprintf_s(hex, L"0x%04X", code & 0xFFFFu);
    return hex;
}

Config LoadOrCreateConfig(const std::filesystem::path& moduleDir) {
    const std::filesystem::path iniPath = GetIniPath(moduleDir);
    std::error_code ec;
    if (!std::filesystem::exists(iniPath, ec)) {
        std::ofstream(iniPath, std::ios::binary) << kDefaultIni;
    }

    Config c{};
    const std::wstring ini = iniPath.wstring();

    ReadBool(ini, L"hotkeys", L"require_ctrl", c.requireCtrl);
    ReadBool(ini, L"hotkeys", L"require_shift", c.requireShift);
    ReadBool(ini, L"hotkeys", L"require_alt", c.requireAlt);
    ReadKey(ini, L"hotkeys", L"toggle_cam", c.toggleCamVk);
    {
        // Unlike other keys, an explicitly empty value disables the alternate toggle.
        wchar_t probe[8]{};
        GetPrivateProfileStringW(L"hotkeys", L"toggle_cam_alt", L"\x1", probe, 8, ini.c_str());
        if (probe[0] != L'\x1') {  // key present (possibly empty)
            c.toggleCamAltVk = ParseKey(ReadIniString(ini, L"hotkeys", L"toggle_cam_alt"));
        }
    }
    ReadKey(ini, L"hotkeys", L"toggle_hud", c.toggleHudVk);
    ReadKey(ini, L"hotkeys", L"inspector", c.inspectorVk);
    ReadKey(ini, L"hotkeys", L"corner", c.cornerVk);

    c.hudMode = ReadChoice(ini, L"hud", L"mode", L"hidden") ? HudMode::Hidden : HudMode::Minimal;
    const std::wstring corner = ReadIniString(ini, L"hud", L"corner");
    for (uint8_t i = 0; i < 4; ++i) {
        if (_wcsicmp(corner.c_str(), kCornerNames[i]) == 0) {
            c.hudCorner = static_cast<HudCorner>(i);
        }
    }
    ReadFloat(ini, L"hud", L"opacity", c.hudOpacity, 0.15f, 1.0f);
    ReadFloat(ini, L"hud", L"menu_scale", c.menuScale, 0.75f, 1.75f);

    ReadFloat(ini, L"mouse", L"sens", c.mouseSens, 0.001f, 10.0f);
    ReadBool(ini, L"mouse", L"invert_y", c.mouseInvertY);
    c.wheelAdjustsFov = ReadChoice(ini, L"mouse", L"wheel_mode", L"fov");

    ReadFloat(ini, L"gamepad", L"look_rate", c.padLookRate, 1.0f, 1000.0f);
    ReadInt(ini, L"gamepad", L"dz_left", c.dzLeft, 0, 32000);
    ReadInt(ini, L"gamepad", L"dz_right", c.dzRight, 0, 32000);
    ReadInt(ini, L"gamepad", L"dz_trigger", c.dzTrigger, 0, 250);
    ReadFloat(ini, L"gamepad", L"response_expo", c.responseExpo, 0.0f, 1.0f);
    ReadBool(ini, L"gamepad", L"invert_y", c.padInvertY);

    ReadFloat(ini, L"camera", L"base_speed", c.baseSpeed, 0.001f, 100000.0f);
    ReadFloat(ini, L"camera", L"speed_default", c.speedDefault, kSpeedMin, kSpeedMax);
    ReadFloat(ini, L"camera", L"speed_step", c.speedStep, 1.01f, 10.0f);
    ReadFloat(ini, L"camera", L"boost_mult", c.boostMult, 1.0f, 100.0f);
    ReadFloat(ini, L"camera", L"slow_mult", c.slowMult, 0.001f, 1.0f);
    ReadFloat(ini, L"camera", L"move_damping", c.moveDamping, 0.0f, 60.0f);
    ReadFloat(ini, L"camera", L"roll_rate", c.rollRate, 0.0f, 720.0f);
    ReadFloat(ini, L"camera", L"fov_rate", c.fovRate, 0.0f, 720.0f);
    ReadFloat(ini, L"camera", L"fov_min", c.fovMin, 1.0f, 130.0f);
    ReadFloat(ini, L"camera", L"fov_max", c.fovMax, c.fovMin, 130.0f);
    ReadFloat(ini, L"camera", L"fov_default", c.fovDefault, c.fovMin, c.fovMax);
    c.fovDefault = std::clamp(c.fovDefault, c.fovMin, c.fovMax);
    ReadFloat(ini, L"camera", L"fov_step", c.fovStep, 0.1f, 30.0f);
    ReadBool(ini, L"camera", L"freeze_player", c.freezePlayer);
    ReadBool(ini, L"camera", L"update_streaming_focus", c.updateStreamingFocus);
    ReadBool(ini, L"camera", L"teleport_ground_snap", c.teleportGroundSnap);

    FlightKeys& k = c.keys;
    ReadKey(ini, L"keys", L"forward", k.forward);
    ReadKey(ini, L"keys", L"back", k.back);
    ReadKey(ini, L"keys", L"left", k.left);
    ReadKey(ini, L"keys", L"right", k.right);
    ReadKey(ini, L"keys", L"up", k.up);
    ReadKey(ini, L"keys", L"down", k.down);
    ReadKey(ini, L"keys", L"roll_left", k.rollLeft);
    ReadKey(ini, L"keys", L"roll_right", k.rollRight);
    ReadKey(ini, L"keys", L"boost", k.boost);
    ReadKey(ini, L"keys", L"slow", k.slow);
    ReadKey(ini, L"keys", L"fov_in", k.fovIn);
    ReadKey(ini, L"keys", L"fov_out", k.fovOut);
    ReadKey(ini, L"keys", L"reset", k.reset);
    ReadKey(ini, L"keys", L"teleport", k.teleport);
    ReadKey(ini, L"keys", L"speed_up", k.speedUp);
    ReadKey(ini, L"keys", L"speed_down", k.speedDown);

    ControlsConfig& ctrl = c.controls;
    ReadHexOrKey(ini, L"controls", L"key_toggle_freecam", ctrl.keyToggleFreecam);
    ReadHexOrKey(ini, L"controls", L"key_toggle_menu", ctrl.keyToggleMenu);
    ReadHexOrKey(ini, L"controls", L"key_teleport", ctrl.keyTeleport);
    ReadHexOrKey(ini, L"controls", L"key_move_forward", ctrl.keyMoveForward);
    ReadHexOrKey(ini, L"controls", L"key_move_back", ctrl.keyMoveBack);
    ReadHexOrKey(ini, L"controls", L"key_move_left", ctrl.keyMoveLeft);
    ReadHexOrKey(ini, L"controls", L"key_move_right", ctrl.keyMoveRight);
    ReadHexOrKey(ini, L"controls", L"key_move_up", ctrl.keyMoveUp);
    ReadHexOrKey(ini, L"controls", L"key_move_down", ctrl.keyMoveDown);
    ReadHexOrKey(ini, L"controls", L"key_speed_fast", ctrl.keySpeedFast);
    ReadHexOrKey(ini, L"controls", L"key_speed_slow", ctrl.keySpeedSlow);
    ReadPadCode(ini, L"controls", L"pad_chord_mod1", ctrl.padChordMod1);
    ReadPadCode(ini, L"controls", L"pad_chord_mod2", ctrl.padChordMod2);
    ReadPadCode(ini, L"controls", L"pad_toggle_freecam", ctrl.padToggleFreecam);
    ReadPadCode(ini, L"controls", L"pad_toggle_menu", ctrl.padToggleMenu);
    ReadPadCode(ini, L"controls", L"pad_teleport", ctrl.padTeleport);
    ReadPadCode(ini, L"controls", L"pad_move_up", ctrl.padMoveUp);
    ReadPadCode(ini, L"controls", L"pad_move_down", ctrl.padMoveDown);
    ReadPadCode(ini, L"controls", L"pad_speed_boost", ctrl.padSpeedBoost);

    return c;
}

void SaveHudMode(const std::filesystem::path& moduleDir, HudMode mode) {
    WritePrivateProfileStringW(
        L"hud", L"mode", mode == HudMode::Hidden ? L"hidden" : L"minimal", GetIniPath(moduleDir).c_str());
}

void SaveHudCorner(const std::filesystem::path& moduleDir, HudCorner corner) {
    WritePrivateProfileStringW(
        L"hud", L"corner", kCornerNames[static_cast<uint8_t>(corner) & 3], GetIniPath(moduleDir).c_str());
}

void SaveMenuScale(const std::filesystem::path& moduleDir, float scale) {
    const float clamped = std::clamp(scale, 0.75f, 1.75f);
    wchar_t buf[16]{};
    swprintf_s(buf, L"%.2f", static_cast<double>(clamped));
    WritePrivateProfileStringW(L"hud", L"menu_scale", buf, GetIniPath(moduleDir).c_str());
}

bool SaveControls(const std::filesystem::path& moduleDir, const ControlsConfig& ctrl) {
    const std::filesystem::path iniPath = GetIniPath(moduleDir);
    std::error_code ec;
    if (!std::filesystem::exists(iniPath, ec)) {
        std::ofstream(iniPath, std::ios::binary) << kDefaultIni;
    }
    const std::wstring ini = iniPath.wstring();
    auto writeHex = [&](const wchar_t* key, uint32_t val, bool wide4) -> bool {
        wchar_t buf[12]{};
        swprintf_s(buf, wide4 ? L"0x%04X" : L"0x%02X", val);
        return WritePrivateProfileStringW(L"controls", key, buf, ini.c_str()) != FALSE;
    };
    bool ok = true;
    ok = writeHex(L"key_toggle_freecam", ctrl.keyToggleFreecam, false) && ok;
    ok = writeHex(L"key_toggle_menu", ctrl.keyToggleMenu, false) && ok;
    ok = writeHex(L"key_teleport", ctrl.keyTeleport, false) && ok;
    ok = writeHex(L"key_move_forward", ctrl.keyMoveForward, false) && ok;
    ok = writeHex(L"key_move_back", ctrl.keyMoveBack, false) && ok;
    ok = writeHex(L"key_move_left", ctrl.keyMoveLeft, false) && ok;
    ok = writeHex(L"key_move_right", ctrl.keyMoveRight, false) && ok;
    ok = writeHex(L"key_move_up", ctrl.keyMoveUp, false) && ok;
    ok = writeHex(L"key_move_down", ctrl.keyMoveDown, false) && ok;
    ok = writeHex(L"key_speed_fast", ctrl.keySpeedFast, false) && ok;
    ok = writeHex(L"key_speed_slow", ctrl.keySpeedSlow, false) && ok;
    ok = writeHex(L"pad_chord_mod1", ctrl.padChordMod1, true) && ok;
    ok = writeHex(L"pad_chord_mod2", ctrl.padChordMod2, true) && ok;
    ok = writeHex(L"pad_toggle_freecam", ctrl.padToggleFreecam, true) && ok;
    ok = writeHex(L"pad_toggle_menu", ctrl.padToggleMenu, true) && ok;
    ok = writeHex(L"pad_teleport", ctrl.padTeleport, true) && ok;
    ok = writeHex(L"pad_move_up", ctrl.padMoveUp, true) && ok;
    ok = writeHex(L"pad_move_down", ctrl.padMoveDown, true) && ok;
    ok = writeHex(L"pad_speed_boost", ctrl.padSpeedBoost, true) && ok;
    return ok;
}

} // namespace vc
