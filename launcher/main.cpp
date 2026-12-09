// ViceCamLauncher: Dark-mode Vice-Neon DX12-filtered injector & CLI.
//   GUI:  ViceCamLauncher.exe
//   CLI:  ViceCamLauncher.exe <path\to\game.exe> [game args...]
//         ViceCamLauncher.exe --pid <pid>
//         ViceCamLauncher.exe --pick
#include "cli.h"
#include "inject.h"
#include "processes.h"
#include "ui.h"
#include "../src/config.h"
#include "../src/version.h"

#include <Windows.h>
#include <Xinput.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cwchar>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace {

// ------------------------------------------------------------------ CLI

void Print(const std::wstring& text) {
    const std::wstring line = text + L"\r\n";
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    bool console = false;
    if (out == nullptr || out == INVALID_HANDLE_VALUE) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            out = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            console = out != INVALID_HANDLE_VALUE;
        }
    }
    if (out == nullptr || out == INVALID_HANDLE_VALUE) {
        MessageBoxW(nullptr, text.c_str(), L"ViceCam Launcher", MB_OK);
        return;
    }
    DWORD written = 0;
    if (console || GetFileType(out) == FILE_TYPE_CHAR) {
        WriteConsoleW(out, line.c_str(), static_cast<DWORD>(line.size()), &written, nullptr);
    } else {
        const int n = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), nullptr, 0, nullptr, nullptr);
        std::string utf8(static_cast<size_t>(n), '\0');
        WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), utf8.data(), n, nullptr, nullptr);
        WriteFile(out, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
    }
    if (console) {
        CloseHandle(out);
    }
}

int RunConsolePicker() {
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) {
        AllocConsole();
    }
    HANDLE out = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    HANDLE in = CreateFileW(L"CONIN$", GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    auto writeLine = [&](const std::wstring& s) {
        const std::wstring line = s + L"\r\n";
        if (out != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteConsoleW(out, line.c_str(), static_cast<DWORD>(line.size()), &written, nullptr);
        }
    };
    auto pauseExit = [&](int code) {
        writeLine(L"\r\nPress Enter to exit...");
        if (in != INVALID_HANDLE_VALUE) {
            wchar_t buf[8]{};
            DWORD read = 0;
            ReadConsoleW(in, buf, 8, &read, nullptr);
        }
        if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
        if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
        return code;
    };

    const std::wstring dll = vcl::DefaultDllPath();
    const std::vector<vcl::ProcessInfo> all = vcl::SnapshotProcesses();
    const std::vector<size_t> rows = vcl::FilterProcesses(all, L"", true);
    const size_t preferred = vcl::FindPreferredTarget(all);

    writeLine(L"ViceCam Launcher v1.0 - Detected DirectX 12 Processes:");
    if (rows.empty()) {
        writeLine(L"  No active DirectX 12 processes found.");
        return pauseExit(1);
    }

    size_t defaultChoice = 1;
    for (size_t i = 0; i < rows.size(); ++i) {
        const vcl::ProcessInfo& p = all[rows[i]];
        if (rows[i] == preferred) {
            defaultChoice = i + 1;
        }
        std::wstring line = L"  [" + std::to_wstring(i + 1) + L"] " + p.name +
                            L" (PID " + std::to_wstring(p.pid) + L") - DirectX 12";
        if (p.vicecam) {
            line += L" [already loaded]";
        }
        writeLine(line);
    }
    writeLine(L"\r\nSelect number (Enter = " + std::to_wstring(defaultChoice) + L"):");

    wchar_t input[32]{};
    DWORD read = 0;
    if (in != INVALID_HANDLE_VALUE) {
        ReadConsoleW(in, input, 31, &read, nullptr);
    }
    while (read > 0 && (input[read - 1] == L'\r' || input[read - 1] == L'\n' || input[read - 1] == L' ')) {
        input[--read] = L'\0';
    }

    size_t choice = 0;
    if (read == 0) {
        choice = defaultChoice;
    } else {
        wchar_t* end = nullptr;
        choice = static_cast<size_t>(std::wcstoul(input, &end, 10));
        if (end == input || *end != L'\0') {
            choice = 0;
        }
    }
    if (choice == 0 || choice > rows.size()) {
        writeLine(L"Invalid selection.");
        return pauseExit(1);
    }

    const vcl::ProcessInfo& target = all[rows[choice - 1]];
    std::wstring message;
    const bool ok = vcl::InjectIntoProcess(target.pid, dll, message);
    writeLine(target.name + L": " + message);
    if (!ok) {
        return pauseExit(1);
    }
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
    return 0;
}

int RunCli(int argc, wchar_t** argv) {
    const std::wstring first = argv[1];
    if (first == L"--help" || first == L"-h" || first == L"/?") {
        Print(L"ViceCamLauncher v1.0\r\n"
              L"  ViceCamLauncher.exe                          open the Vice-Neon launcher\r\n"
              L"  ViceCamLauncher.exe --pick                   interactive DX12 process picker\r\n"
              L"  ViceCamLauncher.exe <game.exe> [args...]     start a game with ViceCam\r\n"
              L"  ViceCamLauncher.exe --pid <pid>              load ViceCam into a running process\r\n"
              L"ViceCam.asi must be next to ViceCamLauncher.exe.");
        return 0;
    }
    if (first == L"--pick") {
        return RunConsolePicker();
    }
    const std::wstring dll = vcl::DefaultDllPath();
    std::wstring message;
    bool ok = false;
    if (first == L"--pid") {
        wchar_t* end = nullptr;
        const unsigned long pid = argc >= 3 ? std::wcstoul(argv[2], &end, 10) : 0;
        if (pid == 0 || (end && *end != L'\0')) {
            Print(L"Usage: ViceCamLauncher.exe --pid <pid>");
            return 2;
        }
        ok = vcl::InjectIntoProcess(static_cast<DWORD>(pid), dll, message);
    } else {
        DWORD pid = 0;
        const std::wstring args(vcl::SkipArgs(GetCommandLineW(), 2));
        ok = vcl::LaunchWithDll(first, args, dll, pid, message);
    }
    Print(message);
    return ok ? 0 : 1;
}

// ------------------------------------------------------------------ Vice-Neon GUI

namespace fs = std::filesystem;
namespace col = vcl::ui::col;
using vcl::ui::Contains;
using vcl::ui::Font;
using vcl::ui::Hex;
using vcl::ui::Rect;

enum class Tone { Info, Ok, Warn, Error };
enum class Tab { Inject, Controls };
enum class CaptureKind { None, Keyboard, Gamepad };

constexpr UINT kMsgProcs = WM_APP + 1;
constexpr UINT kMsgActions = WM_APP + 2;
constexpr UINT_PTR kProcTimer = 1;
constexpr UINT_PTR kPadCaptureTimer = 2;
constexpr float kPad = 20.0f;

using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);

struct ControlRow {
    const wchar_t* action;
    uint32_t vc::ControlsConfig::* keyField;
    uint32_t vc::ControlsConfig::* padField;
    bool isChordPad;
    const wchar_t* fixedPadLabel;
};

constexpr ControlRow kControlRows[] = {
    { L"Toggle FreeCam",      &vc::ControlsConfig::keyToggleFreecam, &vc::ControlsConfig::padToggleFreecam, true,  nullptr },
    { L"Toggle Trainer Menu", &vc::ControlsConfig::keyToggleMenu,    &vc::ControlsConfig::padToggleMenu,    true,  nullptr },
    { L"Teleport Player",     &vc::ControlsConfig::keyTeleport,      &vc::ControlsConfig::padTeleport,      true,  nullptr },
    { L"Chord Modifier 1",    nullptr,                               &vc::ControlsConfig::padChordMod1,     false, nullptr },
    { L"Chord Modifier 2",    nullptr,                               &vc::ControlsConfig::padChordMod2,     false, nullptr },
    { L"Move Forward",        &vc::ControlsConfig::keyMoveForward,   nullptr,                               false, L"Left Stick" },
    { L"Move Backward",       &vc::ControlsConfig::keyMoveBack,      nullptr,                               false, L"Left Stick" },
    { L"Move Left",           &vc::ControlsConfig::keyMoveLeft,      nullptr,                               false, L"Left Stick" },
    { L"Move Right",          &vc::ControlsConfig::keyMoveRight,     nullptr,                               false, L"Left Stick" },
    { L"Ascend / Move Up",    &vc::ControlsConfig::keyMoveUp,        &vc::ControlsConfig::padMoveUp,        false, nullptr },
    { L"Descend / Move Down", &vc::ControlsConfig::keyMoveDown,      &vc::ControlsConfig::padMoveDown,      false, nullptr },
    { L"Speed Boost (Fast)",  &vc::ControlsConfig::keySpeedFast,     &vc::ControlsConfig::padSpeedBoost,    false, nullptr },
    { L"Speed Crawl (Slow)",  &vc::ControlsConfig::keySpeedSlow,     nullptr,                               false, L"—" },
};

struct Mouse {
    float x = -1e6f;
    float y = -1e6f;
    bool clicked = false;
    bool dbl = false;
    bool ignoreNextUp = false;
    float wheel = 0.0f;
};

struct App {
    HWND hwnd = nullptr;
    float dpi = 96.0f;
    vcl::ui::Canvas canvas;
    Mouse mouse;
    bool hand = false;
    D2D1_RECT_F hitClip{};

    std::wstring dllPath;
    fs::path moduleDir;
    vc::ControlsConfig controls{};
    Tab activeTab = Tab::Inject;
    CaptureKind captureKind = CaptureKind::None;
    int captureRow = -1;
    float controlsScroll = 0.0f;
    std::wstring controlsSavedBadge;
    XInputGetStateFn xiGetState = nullptr;
    uint16_t padCaptureBaseline = 0;

    std::vector<vcl::ProcessInfo> procs;
    bool procBusy = false;
    bool procLoaded = false;
    DWORD selectedPid = 0;
    float listScroll = 0.0f;
    bool autoAttach = false;
    std::unordered_set<DWORD> autoAttachedPids;

    std::wstring status = L"Scanning for active DirectX 12 games...";
    Tone tone = Tone::Info;
    std::vector<std::function<void()>> actions;
};
App g;

float Scale() {
    return g.dpi / 96.0f;
}

void SetStatus(std::wstring text, Tone tone) {
    g.status = std::move(text);
    g.tone = tone;
}

void Defer(std::function<void()> f) {
    g.actions.push_back(std::move(f));
}

bool FileExists(const std::wstring& path) {
    std::error_code ec;
    return fs::is_regular_file(path, ec);
}

bool Hot(const D2D1_RECT_F& r) {
    return Contains(r, g.mouse.x, g.mouse.y) && Contains(g.hitClip, g.mouse.x, g.mouse.y);
}

bool TakeClick(const D2D1_RECT_F& r) {
    if (g.mouse.clicked && Hot(r)) {
        g.mouse.clicked = false;
        return true;
    }
    return false;
}

bool CyanButton(const D2D1_RECT_F& r, const std::wstring& label, bool enabled) {
    const bool hot = enabled && Hot(r);
    g.hand = g.hand || hot;
    const D2D1_COLOR_F bg = enabled ? (hot ? col::CyanHover : col::Cyan) : Hex(0x1B2030);
    const D2D1_COLOR_F fg = enabled ? Hex(0x061016) : col::Faint;
    g.canvas.Fill(r, bg, 8.0f);
    g.canvas.Text(label, r, Font::Heading, fg, DWRITE_TEXT_ALIGNMENT_CENTER);
    return enabled && TakeClick(r);
}

bool SecondaryButton(const D2D1_RECT_F& r, const std::wstring& label, bool enabled = true) {
    const bool hot = enabled && Hot(r);
    g.hand = g.hand || hot;
    const D2D1_COLOR_F bg = enabled ? (hot ? Hex(0x283049) : col::Hover) : Hex(0x171B28);
    const D2D1_COLOR_F fg = enabled ? col::Text : col::Faint;
    g.canvas.Fill(r, bg, 6.0f);
    g.canvas.Stroke(r, hot ? col::Cyan : col::Border, 6.0f);
    g.canvas.Text(label, r, Font::BodySemi, fg, DWRITE_TEXT_ALIGNMENT_CENTER);
    return enabled && TakeClick(r);
}

bool ToggleSwitch(float x, float y, bool on, const std::wstring& label) {
    const float labelW = g.canvas.Measure(label, Font::BodySemi);
    const D2D1_RECT_F hit = Rect(x, y, 48.0f + labelW + 4.0f, 34.0f);
    const bool hot = Hot(hit);
    g.hand = g.hand || hot;
    const D2D1_RECT_F track = Rect(x, y + 7.0f, 38.0f, 20.0f);
    g.canvas.Fill(track, on ? col::Cyan : (hot ? Hex(0x2A324A) : col::Hover), 10.0f);
    const float knobX = on ? track.right - 17.0f : track.left + 3.0f;
    g.canvas.Fill(Rect(knobX, y + 10.0f, 14.0f, 14.0f), on ? Hex(0x061016) : Hex(0xE8EAF0), 7.0f);
    g.canvas.Text(label, Rect(x + 48.0f, y, labelW + 8.0f, 34.0f), Font::BodySemi, on ? col::Text : col::Muted);
    return TakeClick(hit);
}

void RefreshProcesses() {
    if (g.procBusy) {
        return;
    }
    g.procBusy = true;
    const HWND hwnd = g.hwnd;
    std::thread([hwnd] {
        auto* result = new std::vector<vcl::ProcessInfo>(vcl::SnapshotProcesses());
        if (!PostMessageW(hwnd, kMsgProcs, 0, reinterpret_cast<LPARAM>(result))) {
            delete result;
        }
    }).detach();
}

const vcl::ProcessInfo* FindSelectedProcess(const std::vector<size_t>& dx12Rows) {
    for (const size_t idx : dx12Rows) {
        if (g.procs[idx].pid == g.selectedPid) {
            return &g.procs[idx];
        }
    }
    if (!dx12Rows.empty()) {
        return &g.procs[dx12Rows[0]];
    }
    return nullptr;
}

void InjectIntoSelected(DWORD pid, const std::wstring& name) {
    std::wstring message;
    const bool ok = vcl::InjectIntoProcess(pid, g.dllPath, message);
    Tone tone = ok ? Tone::Ok : Tone::Error;
    if (!ok && (message.find(L"already loaded") != std::wstring::npos ||
                message.find(L"OpenProcess") != std::wstring::npos)) {
        tone = Tone::Warn;
    }
    SetStatus(name + L" (PID " + std::to_wstring(pid) + L"): " + message, tone);
    RefreshProcesses();
}

void CancelCapture() {
    if (g.captureKind == CaptureKind::Gamepad && g.hwnd) {
        KillTimer(g.hwnd, kPadCaptureTimer);
    }
    g.captureKind = CaptureKind::None;
    g.captureRow = -1;
}

void EnsureLauncherXInput() {
    if (g.xiGetState) {
        return;
    }
    constexpr const wchar_t* kDlls[] = { L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll" };
    for (const wchar_t* dll : kDlls) {
        if (const HMODULE mod = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
            if (auto* fn = reinterpret_cast<XInputGetStateFn>(GetProcAddress(mod, "XInputGetState"))) {
                g.xiGetState = fn;
                return;
            }
        }
    }
}

uint16_t SnapshotLauncherPadButtons() {
    EnsureLauncherXInput();
    if (!g.xiGetState) {
        return 0;
    }
    uint16_t mask = 0;
    for (DWORD slot = 0; slot < XUSER_MAX_COUNT; ++slot) {
        XINPUT_STATE st{};
        if (g.xiGetState(slot, &st) == ERROR_SUCCESS) {
            mask = static_cast<uint16_t>(mask | st.Gamepad.wButtons);
        }
    }
    return mask;
}

void SaveControlsNow(const std::wstring& badgeText = L"Saved to ViceCam.ini") {
    if (vc::SaveControls(g.moduleDir, g.controls)) {
        g.controlsSavedBadge = badgeText;
    } else {
        g.controlsSavedBadge = L"Failed to write ViceCam.ini";
    }
}

uint32_t ResolveExtendedVk(WPARAM w, LPARAM l) {
    if (w == VK_SHIFT) {
        const UINT scancode = static_cast<UINT>((l >> 16) & 0xFF);
        const UINT mapped = MapVirtualKeyW(scancode, MAPVK_VSC_TO_VK_EX);
        return (mapped == VK_RSHIFT) ? VK_RSHIFT : VK_LSHIFT;
    }
    if (w == VK_CONTROL) {
        return (l & (1LL << 24)) ? VK_RCONTROL : VK_LCONTROL;
    }
    if (w == VK_MENU) {
        return (l & (1LL << 24)) ? VK_RMENU : VK_LMENU;
    }
    return static_cast<uint32_t>(w);
}

void PollPadCapture() {
    if (g.captureKind != CaptureKind::Gamepad || g.captureRow < 0 ||
        g.captureRow >= static_cast<int>(std::size(kControlRows))) {
        CancelCapture();
        return;
    }
    EnsureLauncherXInput();
    if (!g.xiGetState) {
        return;
    }
    uint32_t captured = 0;
    for (DWORD slot = 0; slot < XUSER_MAX_COUNT && captured == 0; ++slot) {
        XINPUT_STATE st{};
        if (g.xiGetState(slot, &st) != ERROR_SUCCESS) {
            continue;
        }
        if (st.Gamepad.bRightTrigger > 120) {
            captured = vc::kPadTriggerRT;
            break;
        }
        if (st.Gamepad.bLeftTrigger > 120) {
            captured = vc::kPadTriggerLT;
            break;
        }
        const uint16_t newlyPressed = static_cast<uint16_t>(st.Gamepad.wButtons & ~g.padCaptureBaseline);
        if (newlyPressed != 0) {
            // Isolate lowest set bit so a single button code is stored.
            captured = static_cast<uint32_t>(newlyPressed & static_cast<uint16_t>(-static_cast<int16_t>(newlyPressed)));
            break;
        }
    }
    if (captured != 0) {
        const ControlRow& row = kControlRows[g.captureRow];
        if (row.padField) {
            g.controls.*(row.padField) = captured;
            SaveControlsNow();
        }
        CancelCapture();
        if (g.hwnd) {
            InvalidateRect(g.hwnd, nullptr, FALSE);
        }
    }
}

void PaintControlsTab(float y, float W, float H) {
    vcl::ui::Canvas& c = g.canvas;

    // Header row + Saved badge
    c.Text(L"Click any Keyboard or Controller cell to rebind (Esc cancels)",
           Rect(kPad, y + 2.0f, W - kPad * 2.0f - 180.0f, 22.0f), Font::Small, col::Muted);
    if (!g.controlsSavedBadge.empty()) {
        const bool isErr = g.controlsSavedBadge.find(L"Failed") != std::wstring::npos;
        c.Text(g.controlsSavedBadge, Rect(W - kPad - 220.0f, y + 2.0f, 220.0f, 22.0f),
               Font::Badge, isErr ? col::Red : col::Green, DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    y += 28.0f;

    // Table container
    const float tableH = std::max(180.0f, H - y - 104.0f);
    const D2D1_RECT_F tableRect = Rect(kPad, y, W - kPad * 2.0f, tableH);
    c.Fill(tableRect, col::Input, 8.0f);
    c.Stroke(tableRect, col::Border, 8.0f);

    const float colW = tableRect.right - tableRect.left;
    const float actionW = colW * 0.40f;
    const float kbW = colW * 0.30f;
    const float padW = colW - actionW - kbW;
    constexpr float kHdrH = 30.0f;
    constexpr float kRowH = 36.0f;

    // Column header bar
    const D2D1_RECT_F hdrRect = Rect(tableRect.left, tableRect.top, colW, kHdrH);
    c.Fill(hdrRect, col::Card, 8.0f);
    c.Line(tableRect.left, hdrRect.bottom, tableRect.right, hdrRect.bottom, col::Border);
    c.Text(L"ACTION", Rect(tableRect.left + 14.0f, hdrRect.top, actionW - 14.0f, kHdrH), Font::Badge, col::Cyan);
    c.Text(L"KEYBOARD BINDING", Rect(tableRect.left + actionW + 6.0f, hdrRect.top, kbW - 12.0f, kHdrH),
           Font::Badge, col::Cyan, DWRITE_TEXT_ALIGNMENT_CENTER);
    c.Text(L"CONTROLLER BINDING", Rect(tableRect.left + actionW + kbW + 6.0f, hdrRect.top, padW - 12.0f, kHdrH),
           Font::Badge, col::Cyan, DWRITE_TEXT_ALIGNMENT_CENTER);

    const D2D1_RECT_F bodyRect = D2D1::RectF(tableRect.left, hdrRect.bottom, tableRect.right, tableRect.bottom);
    const float bodyH = bodyRect.bottom - bodyRect.top;
    const float contentH = static_cast<float>(std::size(kControlRows)) * kRowH + 8.0f;
    const float maxScroll = std::max(0.0f, contentH - bodyH);
    if (g.mouse.wheel != 0.0f && Hot(bodyRect)) {
        g.controlsScroll -= g.mouse.wheel;
        g.mouse.wheel = 0.0f;
    }
    g.controlsScroll = std::clamp(g.controlsScroll, 0.0f, maxScroll);

    const std::wstring modPrefix = vc::FriendlyPadName(g.controls.padChordMod1) + L" + " +
                                   vc::FriendlyPadName(g.controls.padChordMod2) + L" + ";

    c.PushClip(bodyRect);
    g.hitClip = bodyRect;
    float ry = bodyRect.top + 4.0f - g.controlsScroll;
    for (int i = 0; i < static_cast<int>(std::size(kControlRows)); ++i) {
        const ControlRow& row = kControlRows[i];
        if ((i & 1) == 1) {
            c.Fill(Rect(bodyRect.left + 2.0f, ry, colW - 4.0f, kRowH - 2.0f), Hex(0x121624, 0.65f), 4.0f);
        }
        c.Text(row.action, Rect(bodyRect.left + 14.0f, ry, actionW - 18.0f, kRowH - 2.0f), Font::Body, col::Text);

        // Keyboard cell
        const D2D1_RECT_F kbCell = Rect(bodyRect.left + actionW + 6.0f, ry + 3.0f, kbW - 12.0f, kRowH - 8.0f);
        if (row.keyField) {
            const bool capKb = (g.captureKind == CaptureKind::Keyboard && g.captureRow == i);
            const bool hotKb = Hot(kbCell);
            g.hand = g.hand || hotKb;
            c.Fill(kbCell, capKb ? D2D1_COLOR_F{ col::Accent.r, col::Accent.g, col::Accent.b, 0.22f }
                                 : (hotKb ? col::Hover : col::Card), 6.0f);
            c.Stroke(kbCell, capKb ? col::Accent : (hotKb ? col::Cyan : col::Border), 6.0f);
            const std::wstring kbText = capKb ? L"Press any key... (Esc)"
                                              : vc::FriendlyKeyName(g.controls.*(row.keyField));
            c.Text(kbText, kbCell, capKb ? Font::Small : Font::BodySemi, capKb ? col::Accent : col::Text,
                   DWRITE_TEXT_ALIGNMENT_CENTER);
            if (TakeClick(kbCell)) {
                CancelCapture();
                g.captureKind = CaptureKind::Keyboard;
                g.captureRow = i;
            }
        } else {
            c.Text(L"—", kbCell, Font::Small, col::Faint, DWRITE_TEXT_ALIGNMENT_CENTER);
        }

        // Controller cell
        const D2D1_RECT_F padCell = Rect(bodyRect.left + actionW + kbW + 6.0f, ry + 3.0f, padW - 12.0f, kRowH - 8.0f);
        if (row.padField) {
            const bool capPad = (g.captureKind == CaptureKind::Gamepad && g.captureRow == i);
            const bool hotPad = Hot(padCell);
            g.hand = g.hand || hotPad;
            c.Fill(padCell, capPad ? D2D1_COLOR_F{ col::Cyan.r, col::Cyan.g, col::Cyan.b, 0.20f }
                                   : (hotPad ? col::Hover : col::Card), 6.0f);
            c.Stroke(padCell, capPad ? col::Cyan : (hotPad ? col::Cyan : col::Border), 6.0f);
            std::wstring padText;
            if (capPad) {
                padText = L"Press pad btn... (Esc)";
            } else {
                const std::wstring btnName = vc::FriendlyPadName(g.controls.*(row.padField));
                padText = row.isChordPad ? (modPrefix + btnName) : btnName;
            }
            c.Text(padText, padCell, capPad ? Font::Small : Font::BodySemi, capPad ? col::Cyan : col::Text,
                   DWRITE_TEXT_ALIGNMENT_CENTER);
            if (TakeClick(padCell)) {
                CancelCapture();
                g.captureKind = CaptureKind::Gamepad;
                g.captureRow = i;
                g.padCaptureBaseline = SnapshotLauncherPadButtons();
                if (g.hwnd) {
                    SetTimer(g.hwnd, kPadCaptureTimer, 30, nullptr);
                }
            }
        } else {
            c.Text(row.fixedPadLabel ? row.fixedPadLabel : L"—", padCell, Font::Small, col::Muted,
                   DWRITE_TEXT_ALIGNMENT_CENTER);
        }

        ry += kRowH;
    }
    c.PopClip();
    g.hitClip = D2D1::RectF(0.0f, 0.0f, W, H);

    // Bottom action row: Save Controls + Reset Defaults
    const float btnY = tableRect.bottom + 14.0f;
    if (CyanButton(Rect(kPad, btnY, 180.0f, 38.0f), L"Save Controls", true)) {
        CancelCapture();
        SaveControlsNow(L"Saved to ViceCam.ini");
    }
    if (SecondaryButton(Rect(kPad + 194.0f, btnY, 160.0f, 38.0f), L"Reset Defaults", true)) {
        CancelCapture();
        g.controls = vc::ControlsConfig{};
        SaveControlsNow(L"Defaults saved to ViceCam.ini");
    }
}

void Paint() {
    if (!g.canvas.Begin()) {
        return;
    }
    const float W = g.canvas.Width();
    const float H = g.canvas.Height();
    g.hitClip = D2D1::RectF(0.0f, 0.0f, W, H);
    g.hand = false;

    vcl::ui::Canvas& c = g.canvas;
    const std::vector<size_t> dx12Rows = vcl::FilterProcesses(g.procs, L"", true);
    const vcl::ProcessInfo* selProc = FindSelectedProcess(dx12Rows);
    if (selProc) {
        g.selectedPid = selProc->pid;
    } else {
        g.selectedPid = 0;
    }

    // 1. Cyan-to-magenta top accent strip
    c.FillGradientH(Rect(0.0f, 0.0f, W, 4.0f), col::Cyan, col::Accent);

    // 2. Header + INJECT | CONTROLS tab switcher
    float y = 18.0f;
    c.Triangle(kPad, y + 10.0f, 15.0f, 11.0f, col::Cyan);
    c.Text(L"VICECAM LAUNCHER v1.0", Rect(kPad + 24.0f, y, W - kPad * 2.0f - 230.0f, 28.0f), Font::Title, col::Text);
    c.Text(L"Standalone DirectX 12 FreeCam & Benchmark Suite",
           Rect(kPad + 24.0f, y + 27.0f, W - kPad * 2.0f - 230.0f, 20.0f), Font::Small, col::Muted);

    const float tabW = 92.0f;
    const float tabH = 32.0f;
    const float tabX = W - kPad - tabW * 2.0f - 6.0f;
    const float tabY = y + 8.0f;
    auto drawTab = [&](float tx, const wchar_t* label, Tab t) {
        const D2D1_RECT_F r = Rect(tx, tabY, tabW, tabH);
        const bool active = (g.activeTab == t);
        const bool hot = Hot(r);
        g.hand = g.hand || hot;
        c.Fill(r, active ? D2D1_COLOR_F{ col::Cyan.r, col::Cyan.g, col::Cyan.b, 0.22f }
                         : (hot ? col::Hover : col::Card), 7.0f);
        c.Stroke(r, active ? col::Cyan : col::Border, 7.0f);
        c.Text(label, r, Font::Badge, active ? col::Cyan : col::Muted, DWRITE_TEXT_ALIGNMENT_CENTER);
        if (TakeClick(r) && !active) {
            CancelCapture();
            g.activeTab = t;
        }
    };
    drawTab(tabX, L"INJECT", Tab::Inject);
    drawTab(tabX + tabW + 6.0f, L"CONTROLS", Tab::Controls);
    y += 58.0f;

    if (g.activeTab == Tab::Controls) {
        PaintControlsTab(y, W, H);
    } else {

    // 3. Target Status Card
    const bool asiOk = FileExists(g.dllPath);
    const D2D1_RECT_F statusCard = Rect(kPad, y, W - kPad * 2.0f, 70.0f);
    c.Fill(statusCard, col::Card, 10.0f);
    c.Stroke(statusCard, selProc ? col::Cyan : col::Border, 10.0f);

    D2D1_COLOR_F dotCol = col::Amber;
    std::wstring targetLine = L"Waiting for DX12 Game...";
    if (selProc) {
        if (selProc->vicecam) {
            dotCol = col::Cyan;
            targetLine = L"Target: " + selProc->name + L" (PID " + std::to_wstring(selProc->pid) + L") — INJECTED";
        } else {
            dotCol = col::Green;
            targetLine = L"Target: " + selProc->name + L" (PID " + std::to_wstring(selProc->pid) + L") — READY";
        }
    }
    c.Fill(Rect(statusCard.left + 16.0f, statusCard.top + 19.0f, 10.0f, 10.0f), dotCol, 5.0f);
    c.Text(targetLine, Rect(statusCard.left + 34.0f, statusCard.top + 11.0f, statusCard.right - statusCard.left - 50.0f, 26.0f),
           Font::Heading, col::Text);

    const std::wstring payloadText = asiOk ? (L"Payload Ready: " + g.dllPath)
                                           : (L"Payload Missing: " + g.dllPath);
    c.Text(payloadText, Rect(statusCard.left + 16.0f, statusCard.top + 40.0f, statusCard.right - statusCard.left - 32.0f, 20.0f),
           Font::Small, asiOk ? col::Muted : col::Red);
    y += 84.0f;

    // 4. Detected DX12 Games & Applications (Filtered) header + Refresh button
    c.Text(L"Detected DX12 Games & Applications (Filtered)", Rect(kPad, y + 4.0f, W - kPad * 2.0f - 104.0f, 24.0f),
           Font::BodySemi, col::Cyan);
    if (SecondaryButton(Rect(W - kPad - 92.0f, y, 92.0f, 28.0f), g.procBusy ? L"Scanning..." : L"Refresh", !g.procBusy)) {
        Defer(RefreshProcesses);
    }
    y += 36.0f;

    // 5. Scrollable DX12 Process List
    const float listH = std::max(140.0f, H - y - 224.0f);
    const D2D1_RECT_F listRect = Rect(kPad, y, W - kPad * 2.0f, listH);
    c.Fill(listRect, col::Input, 8.0f);
    c.Stroke(listRect, col::Border, 8.0f);

    constexpr float kRowH = 40.0f;
    const float contentH = static_cast<float>(dx12Rows.size()) * kRowH + 8.0f;
    const float maxScroll = std::max(0.0f, contentH - listH);
    if (g.mouse.wheel != 0.0f && Hot(listRect)) {
        g.listScroll -= g.mouse.wheel;
        g.mouse.wheel = 0.0f;
    }
    g.listScroll = std::clamp(g.listScroll, 0.0f, maxScroll);

    c.PushClip(listRect);
    g.hitClip = listRect;
    if (dx12Rows.empty()) {
        const std::wstring emptyMsg = g.procLoaded
            ? L"No active DirectX 12 applications detected. Start your DX12 (x64) app and click Refresh."
            : L"Scanning 64-bit processes for DirectX 12 modules...";
        c.Text(emptyMsg, Rect(listRect.left + 16.0f, listRect.top + listH * 0.5f - 14.0f,
                              listRect.right - listRect.left - 32.0f, 28.0f),
               Font::Body, col::Muted, DWRITE_TEXT_ALIGNMENT_CENTER);
    } else {
        float ry = listRect.top + 4.0f - g.listScroll;
        for (const size_t idx : dx12Rows) {
            const vcl::ProcessInfo& p = g.procs[idx];
            const D2D1_RECT_F rr = Rect(listRect.left + 4.0f, ry, listRect.right - listRect.left - 8.0f, kRowH - 2.0f);
            const bool selected = (p.pid == g.selectedPid);
            const bool hot = Hot(rr);
            g.hand = g.hand || hot;

            if (selected) {
                c.Fill(rr, D2D1_COLOR_F{ col::Cyan.r, col::Cyan.g, col::Cyan.b, 0.16f }, 6.0f);
                c.Fill(Rect(rr.left, rr.top + 4.0f, 3.0f, rr.bottom - rr.top - 8.0f), col::Cyan, 1.5f);
                c.Stroke(rr, D2D1_COLOR_F{ col::Cyan.r, col::Cyan.g, col::Cyan.b, 0.65f }, 6.0f);
            } else if (hot) {
                c.Fill(rr, col::Hover, 6.0f);
            }

            const std::wstring rowText =
                L"[ " + p.name + L" (PID " + std::to_wstring(p.pid) + L") - DirectX 12 ]";
            c.Text(rowText, Rect(rr.left + 14.0f, rr.top, rr.right - rr.left - 110.0f, rr.bottom - rr.top),
                   selected ? Font::BodySemi : Font::Body, selected ? col::Text : col::Muted);

            const std::wstring tag = p.vicecam ? L"LOADED" : L"DX12";
            const D2D1_COLOR_F tagCol = p.vicecam ? col::Cyan : col::Muted;
            c.Text(tag, Rect(rr.right - 92.0f, rr.top, 80.0f, rr.bottom - rr.top),
                   Font::Badge, tagCol, DWRITE_TEXT_ALIGNMENT_TRAILING);

            if (TakeClick(rr)) {
                g.selectedPid = p.pid;
            }
            if (g.mouse.dbl && Hot(rr)) {
                g.mouse.dbl = false;
                g.selectedPid = p.pid;
                if (asiOk && !p.vicecam) {
                    const DWORD pid = p.pid;
                    const std::wstring name = p.name;
                    Defer([pid, name] { InjectIntoSelected(pid, name); });
                }
            }
            ry += kRowH;
        }
    }
    c.PopClip();
    g.hitClip = D2D1::RectF(0.0f, 0.0f, W, H);
    y += listH + 14.0f;

    // 6. Primary Action Row: INJECT VICECAM [Enter] + Auto-Attach toggle
    const bool canInject = asiOk && selProc != nullptr && !selProc->vicecam;
    const float btnW = 260.0f;
    if (CyanButton(Rect(kPad, y, btnW, 42.0f), L"INJECT VICECAM  [Enter]", canInject)) {
        const DWORD pid = selProc->pid;
        const std::wstring name = selProc->name;
        Defer([pid, name] { InjectIntoSelected(pid, name); });
    }
    if (ToggleSwitch(kPad + btnW + 22.0f, y + 4.0f, g.autoAttach, L"Auto-Attach on Launch")) {
        g.autoAttach = !g.autoAttach;
        if (g.autoAttach) {
            SetStatus(L"Auto-Attach enabled — will inject automatically when a DX12 target launches.", Tone::Ok);
            Defer(RefreshProcesses);
        } else {
            SetStatus(L"Auto-Attach disabled.", Tone::Info);
        }
    }
    y += 56.0f;

    // 7. Compact Runtime Info Card
    const D2D1_RECT_F rtCard = Rect(kPad, y, W - kPad * 2.0f, 68.0f);
    c.Fill(rtCard, col::Card, 8.0f);
    c.Stroke(rtCard, col::Border, 8.0f);
    c.Text(L"Native Bridge: Standalone   •   Hook Method: Script-Thread Tick",
           Rect(rtCard.left + 14.0f, rtCard.top + 10.0f, rtCard.right - rtCard.left - 28.0f, 20.0f),
           Font::Small, col::Cyan);

    const D2D1_COLOR_F toneCols[] = { col::Muted, col::Green, col::Amber, col::Red };
    c.Fill(Rect(rtCard.left + 14.0f, rtCard.top + 42.0f, 8.0f, 8.0f), toneCols[static_cast<int>(g.tone)], 4.0f);
    c.Text(g.status, Rect(rtCard.left + 28.0f, rtCard.top + 35.0f, rtCard.right - rtCard.left - 42.0f, 22.0f),
           Font::Body, col::Text);
    y += 80.0f;
    } // end Tab::Inject

    // 8. Bottom Hotkey Cheat-Sheet Bar (dynamic from g.controls)
    const D2D1_RECT_F cheatBar = Rect(0.0f, H - 36.0f, W, 36.0f);
    c.Fill(cheatBar, Hex(0x0E111B));
    c.Line(0.0f, cheatBar.top, W, cheatBar.top, col::Border);
    const std::wstring padMod = vc::FriendlyPadName(g.controls.padChordMod1) + L"+" +
                                vc::FriendlyPadName(g.controls.padChordMod2);
    const std::wstring cheatText =
        L"[" + vc::FriendlyKeyName(g.controls.keyToggleFreecam) + L" / " + padMod + L"+" +
        vc::FriendlyPadName(g.controls.padToggleFreecam) + L"] FreeCam   •   [" +
        vc::FriendlyKeyName(g.controls.keyToggleMenu) + L" / " + padMod + L"+" +
        vc::FriendlyPadName(g.controls.padToggleMenu) + L"] Trainer Menu   •   [" +
        vc::FriendlyKeyName(g.controls.keyTeleport) + L" / " + padMod + L"+" +
        vc::FriendlyPadName(g.controls.padTeleport) + L"] Teleport";
    c.Text(cheatText, cheatBar, Font::Small, col::Muted, DWRITE_TEXT_ALIGNMENT_CENTER);

    c.End();
    g.mouse.clicked = false;
    g.mouse.dbl = false;
    g.mouse.wheel = 0.0f;

    if (!g.actions.empty()) {
        PostMessageW(g.hwnd, kMsgActions, 0, 0);
    }
}

void OnCreate(HWND hwnd) {
    g.hwnd = hwnd;
    g.dpi = static_cast<float>(GetDpiForWindow(hwnd));
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    g.canvas.Init(hwnd);
    g.canvas.SetDpi(g.dpi);
    SetTimer(hwnd, kProcTimer, 2000, nullptr);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
        case WM_CREATE:
            OnCreate(hwnd);
            return 0;
        case WM_PAINT:
            ValidateRect(hwnd, nullptr);
            Paint();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            g.canvas.Resize();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_DPICHANGED: {
            g.dpi = static_cast<float>(HIWORD(w));
            g.canvas.SetDpi(g.dpi);
            const RECT* r = reinterpret_cast<const RECT*>(l);
            SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(l);
            mmi->ptMinTrackSize.x = static_cast<LONG>(580.0f * Scale());
            mmi->ptMinTrackSize.y = static_cast<LONG>(540.0f * Scale());
            return 0;
        }
        case WM_MOUSEMOVE: {
            g.mouse.x = static_cast<float>(GET_X_LPARAM(l)) / Scale();
            g.mouse.y = static_cast<float>(GET_Y_LPARAM(l)) / Scale();
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSELEAVE:
            g.mouse.x = g.mouse.y = -1e6f;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_LBUTTONUP:
            if (g.mouse.ignoreNextUp) {
                g.mouse.ignoreNextUp = false;
            } else {
                g.mouse.clicked = true;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_LBUTTONDBLCLK:
            g.mouse.dbl = true;
            g.mouse.ignoreNextUp = true;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_MOUSEWHEEL:
            g.mouse.wheel += static_cast<float>(GET_WHEEL_DELTA_WPARAM(w)) / WHEEL_DELTA * 48.0f;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(l) == HTCLIENT && reinterpret_cast<HWND>(w) == hwnd) {
                SetCursor(LoadCursorW(nullptr, g.hand ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (g.captureKind != CaptureKind::None) {
                if (w == VK_ESCAPE) {
                    CancelCapture();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (g.captureKind == CaptureKind::Keyboard && g.captureRow >= 0 &&
                    g.captureRow < static_cast<int>(std::size(kControlRows))) {
                    const uint32_t vk = ResolveExtendedVk(w, l);
                    const ControlRow& row = kControlRows[g.captureRow];
                    if (row.keyField && vk != 0) {
                        g.controls.*(row.keyField) = vk;
                        SaveControlsNow();
                    }
                    CancelCapture();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                return 0;
            }
            if (msg == WM_KEYDOWN && g.activeTab == Tab::Inject && w == VK_RETURN) {
                const std::vector<size_t> dx12Rows = vcl::FilterProcesses(g.procs, L"", true);
                if (const vcl::ProcessInfo* p = FindSelectedProcess(dx12Rows)) {
                    if (FileExists(g.dllPath) && !p->vicecam) {
                        InjectIntoSelected(p->pid, p->name);
                    } else if (p->vicecam) {
                        SetStatus(p->name + L": ViceCam.asi is already loaded.", Tone::Warn);
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            } else if (msg == WM_KEYDOWN && w == VK_F5) {
                RefreshProcesses();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        case WM_TIMER:
            if (w == kProcTimer && !IsIconic(hwnd)) {
                RefreshProcesses();
            } else if (w == kPadCaptureTimer) {
                PollPadCapture();
            }
            return 0;
        case kMsgProcs: {
            std::unique_ptr<std::vector<vcl::ProcessInfo>> result(
                reinterpret_cast<std::vector<vcl::ProcessInfo>*>(l));
            g.procs = std::move(*result);
            g.procBusy = false;
            g.procLoaded = true;

            const size_t prefIdx = vcl::FindPreferredTarget(g.procs);
            if (prefIdx != SIZE_MAX) {
                const vcl::ProcessInfo& pref = g.procs[prefIdx];
                if (g.selectedPid == 0) {
                    g.selectedPid = pref.pid;
                }
                if (g.autoAttach && !pref.vicecam && FileExists(g.dllPath) &&
                    g.autoAttachedPids.insert(pref.pid).second) {
                    InjectIntoSelected(pref.pid, pref.name);
                }
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case kMsgActions: {
            std::vector<std::function<void()>> actions;
            actions.swap(g.actions);
            for (auto& a : actions) {
                a();
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_DESTROY:
            KillTimer(hwnd, kProcTimer);
            KillTimer(hwnd, kPadCaptureTimer);
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, w, l);
}

int RunGui(HINSTANCE inst) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    g.dllPath = vcl::DefaultDllPath();
    g.moduleDir = fs::path(g.dllPath).parent_path();
    g.controls = vc::LoadOrCreateConfig(g.moduleDir).controls;
    if (!FileExists(g.dllPath)) {
        SetStatus(L"ViceCam.asi missing — place it beside ViceCamLauncher.exe.", Tone::Error);
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.lpszClassName = L"ViceCamLauncher";
    RegisterClassExW(&wc);

    const float s = static_cast<float>(GetDpiForSystem()) / 96.0f;
    const DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    RECT rc{ 0, 0, static_cast<LONG>(640.0f * s), static_cast<LONG>(610.0f * s) };
    AdjustWindowRectExForDpi(&rc, style, FALSE, 0, GetDpiForSystem());
    const HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"ViceCam Launcher v1.0", style, CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, inst, nullptr);
    if (!hwnd) {
        return 1;
    }

    RefreshProcesses();
    ShowWindow(hwnd, SW_SHOW);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CoUninitialize();
    return static_cast<int>(msg.wParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    int rc = 0;
    if (argv && argc > 1) {
        rc = RunCli(argc, argv);
    } else {
        rc = RunGui(inst);
    }
    LocalFree(argv);
    return rc;
}
