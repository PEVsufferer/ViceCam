// SPDX-License-Identifier: GPL-3.0-or-later
#include "inspector.h"
#include "pev_identity.hpp"

#include "version.h"

#include "camera.h"
#include "freecam.h"
#include "version.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace vc::Inspector {

namespace {

enum class Page : uint8_t {
    MainMenu = 0,
    BenchmarkTour = 1,
    SettingsSystem = 2,
};

struct RowDef {
    std::string label;
    std::string value;
    std::string desc;
    bool isNumeric = false;
    bool isUserWaypoint = false;
};

constexpr float kSpeedPresets[] = { 0.25f, 1.0f, 5.0f, 20.0f };
constexpr char kFooterLegend[] =
    "[D-Pad / Arrows] Navigate & Adjust   [A / Enter] Select   [B / Backspace] Back/Close\n" PEV_BANNER;

// ViceSuite palette: navy #0A0D18 panels, magenta #FF2A85 selection, sky #29C2FF bars, coral #FF708F warm accents.
constexpr ImU32 kColBg = IM_COL32(10, 13, 24, 248);  // near-opaque: no other overlay bleeds through
constexpr ImU32 kColSubBar = IM_COL32(14, 18, 33, 235);
constexpr ImU32 kColRowAlt = IM_COL32(18, 23, 40, 140);
constexpr ImU32 kColCyan = IM_COL32(41, 194, 255, 255);     // sky: sliders, counters, selection edge
constexpr ImU32 kColMagenta = IM_COL32(255, 42, 133, 255);
constexpr ImU32 kColCoral = IM_COL32(255, 112, 143, 255);
constexpr ImU32 kColWhite = IM_COL32(244, 248, 255, 255);
constexpr ImU32 kColMuted = IM_COL32(154, 162, 184, 255);
constexpr ImU32 kColSelectFill = IM_COL32(255, 42, 133, 70);
constexpr ImU32 kColSelectBorder = IM_COL32(255, 42, 133, 230);
constexpr ImU32 kColCardBg = IM_COL32(10, 13, 24, 230);
constexpr ImU32 kColCardBorder = IM_COL32(41, 194, 255, 64);

Page g_page = Page::MainMenu;
int g_sel[3]{ 0, 0, 0 };
char g_customWpName[64] = "";
bool g_isOpen = false;

float NextSpeedPreset(float current) noexcept {
    for (float p : kSpeedPresets) {
        if (p > current + 0.02f) {
            return p;
        }
    }
    return kSpeedPresets[0];
}

std::string FmtSpeed(float spd) {
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), spd < 1.0f ? "< %.2fx >" : "< %.1fx >", spd);
    return buf;
}

std::string FmtFov(float fov) {
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), "< %.0f\xC2\xB0 >", fov);
    return buf;
}

std::string FmtRoll(float roll) {
    const float clean = (std::fabs(roll) < 0.05f) ? 0.0f : roll;
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), "< %.1f\xC2\xB0 >", clean);
    return buf;
}

std::string FmtFloat(float v, const char* suffix) {
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), "< %.1f%s >", v, suffix);
    return buf;
}

std::string FmtScale(float v) {
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), "< %.2fx >", v);
    return buf;
}

std::string WideToAscii(const std::wstring& ws) {
    std::string out;
    out.reserve(ws.size());
    for (wchar_t ch : ws) {
        out.push_back((ch >= 32 && ch < 127) ? static_cast<char>(ch) : '?');
    }
    return out;
}

const char* PageTitle(Page p) noexcept {
    switch (p) {
        case Page::BenchmarkTour: return "BENCHMARK TOUR";
        case Page::SettingsSystem: return "SETTINGS & SYSTEM";
        case Page::MainMenu:
        default: return "MAIN MENU";
    }
}

std::string EllipsizeText(ImFont* font, float fontSize, const std::string& text, float maxWidth) {
    if (maxWidth <= 0.0f || text.empty()) {
        return {};
    }
    if (font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.c_str()).x <= maxWidth) {
        return text;
    }
    constexpr const char* kEllipsis = "...";
    const float ellW = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, kEllipsis).x;
    if (ellW >= maxWidth) {
        return kEllipsis;
    }
    std::string out = text;
    while (!out.empty()) {
        // Trim one UTF-8 codepoint from the end cleanly.
        do {
            out.pop_back();
        } while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0u) == 0x80u);
        if (font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, out.c_str()).x + ellW <= maxWidth) {
            out += kEllipsis;
            return out;
        }
    }
    return kEllipsis;
}

void DrawTrainerHeader(ImDrawList* dl,
                       ImVec2 origin,
                       float width,
                       float uiScale,
                       float titleFontSize,
                       float subFontSize,
                       float padX,
                       float cornerRadius,
                       const char* pageName,
                       int curIdx,
                       int totalRows) {
    const float gradH = std::round(5.0f * uiScale);
    const float titleH = std::round(56.0f * uiScale);
    const float subH = std::round(31.0f * uiScale);
    const float totalH = gradH + titleH + subH; // ~92px * uiScale

    // Magenta-to-coral sunset accent bar
    dl->AddRectFilledMultiColor(
        origin,
        ImVec2(origin.x + width, origin.y + gradH),
        kColMagenta, kColCoral, kColCoral, kColMagenta);

    // Title band
    const ImVec2 tMin(origin.x, origin.y + gradH);
    const ImVec2 tMax(origin.x + width, origin.y + gradH + titleH);
    dl->AddRectFilledMultiColor(
        tMin, tMax,
        IM_COL32(52, 14, 44, 240), IM_COL32(20, 22, 48, 240),
        IM_COL32(10, 13, 24, 240), IM_COL32(40, 16, 40, 240));

    ImFont* font = ImGui::GetFont();
    dl->AddText(font, titleFontSize,
                ImVec2(tMin.x + padX, tMin.y + (titleH - titleFontSize) * 0.5f),
                kColWhite, "VICECAM");

    char counter[24]{};
    std::snprintf(counter, sizeof(counter), "%d / %d", totalRows > 0 ? (curIdx + 1) : 0, totalRows);
    const ImVec2 cntSz = font->CalcTextSizeA(subFontSize, FLT_MAX, 0.0f, counter);
    dl->AddText(font, subFontSize,
                ImVec2(tMax.x - padX - cntSz.x, tMin.y + (titleH - subFontSize) * 0.5f),
                kColCyan, counter);

    // Sub-header bar
    const ImVec2 sMin(origin.x, tMax.y);
    const ImVec2 sMax(origin.x + width, tMax.y + subH);
    dl->AddRectFilled(sMin, sMax, kColSubBar);
    dl->AddLine(ImVec2(sMin.x, sMax.y - 1.0f), ImVec2(sMax.x, sMax.y - 1.0f), kColCardBorder, std::max(1.0f, uiScale));
    dl->AddText(font, subFontSize,
                ImVec2(sMin.x + padX, sMin.y + (subH - subFontSize) * 0.5f),
                kColCyan, pageName);

    (void)cornerRadius;
    ImGui::Dummy(ImVec2(width, totalH));
}

} // namespace

bool IsOpen() {
    return g_isOpen;
}

void Render(bool* open, Config& config, const std::filesystem::path& moduleDir) {
    g_isOpen = (open != nullptr && *open);
    if (!g_isOpen) {
        Input::ResetMenuState();
        return;
    }

    const ImGuiIO& io = ImGui::GetIO();
    const float frameDt = std::clamp(io.DeltaTime, 0.001f, 0.1f);
    const MenuInput nav = Input::PollMenu(frameDt, io.WantTextInput);

    if (nav.quickTeleport) {
        FreeCam::TeleportPlayerHere(FreeCam::TeleportGroundSnap());
    }

    const SessionSnapshot snap = FreeCam::GetSnapshot();
    const rage::RuntimeStatus rt = FreeCam::GetRuntimeStatus();
    const auto& waypoints = FreeCam::Waypoints();

    const ControlsConfig& ctrl = config.controls;
    const std::string keyCam = WideToAscii(FriendlyKeyName(ctrl.keyToggleFreecam));
    const std::string keyMenu = WideToAscii(FriendlyKeyName(ctrl.keyToggleMenu));
    std::string keyTp = WideToAscii(FriendlyKeyName(ctrl.keyTeleport));
    if (ctrl.keyTeleportMods & 4) keyTp = "Alt+" + keyTp;
    if (ctrl.keyTeleportMods & 2) keyTp = "Shift+" + keyTp;
    if (ctrl.keyTeleportMods & 1) keyTp = "Ctrl+" + keyTp;
    const std::string padMod = WideToAscii(FriendlyPadName(ctrl.padChordMod1)) + "+" +
                               WideToAscii(FriendlyPadName(ctrl.padChordMod2));
    const std::string padCam = ctrl.padToggleFreecam ? padMod + "+" + WideToAscii(FriendlyPadName(ctrl.padToggleFreecam))
                                                     : std::string("L3+R3");
    const std::string padMenu = padMod + "+" + WideToAscii(FriendlyPadName(ctrl.padToggleMenu));
    const std::string padTp = padMod + "+" + WideToAscii(FriendlyPadName(ctrl.padTeleport));

    std::vector<RowDef> rows;
    if (g_page == Page::MainMenu) {
        rows.reserve(10);
        rows.push_back({ "FreeCam Mode", snap.active ? "< ON >" : "< OFF >",
                         "Detach scripted camera from the player ped (" + keyCam + " / " + padCam + ").", false, false });
        rows.push_back({ "Teleport Player to Cam", "[" + WideToAscii(FriendlyPadName(ctrl.padTeleport)) + " / " + keyTp + "]",
                         "Warp protagonist or current vehicle to the camera position (" + keyTp + " / " + padTp + ", FreeCam only).", false, false });
        rows.push_back({ "Reset Camera to Player", "[X / R]",
                         "Re-center FreeCam onto the gameplay camera behind the player.", false, false });
        rows.push_back({ "Flight Speed", FmtSpeed(snap.cam.speed),
                         "A/Click cycles 0.25x, 1.0x, 5.0x, 20.0x; Left/Right fine-tunes; X resets to 1.0x.", true, false });
        rows.push_back({ "Field of View", FmtFov(snap.cam.fov),
                         "Adjust lens FOV (10-130 deg). Press X to reset to 50 deg.", true, false });
        rows.push_back({ "Camera Roll", FmtRoll(snap.cam.roll),
                         "Tilt horizon (-90 to +90 deg). Press X to level to 0.0 deg.", true, false });
        rows.push_back({ "Velocity Damping", FmtFloat(FreeCam::Damping(), ""),
                         "Exponential flight smoothing (0 = instant, higher = tighter). X resets to 8.0.", true, false });
        rows.push_back({ "Freeze Player", FreeCam::FreezePlayer() ? "< ON >" : "< OFF >",
                         "Keep protagonist frozen in place while flying in FreeCam.", false, false });
        char tourLbl[64]{};
        std::snprintf(tourLbl, sizeof(tourLbl), "Benchmark Tour (%zu Saved)", waypoints.size());
        rows.push_back({ tourLbl, ">",
                         "Manage saved benchmark viewpoints and run automated camera tours.", false, false });
        rows.push_back({ "Settings & System", ">",
                         "Streaming, ground-snap, Menu Scale, HUD pill, and Native Bridge status.", false, false });
    } else if (g_page == Page::BenchmarkTour) {
        rows.reserve(4 + waypoints.size());
        rows.push_back({ "+ Save Current View", "[A / Enter]",
                         "Save current camera coordinates, angles, and FOV as a benchmark waypoint.", false, false });
        rows.push_back({ "Tour Hold Duration", FmtFloat(FreeCam::AutoCycleInterval(), "s"),
                         "Seconds to hold at each waypoint during an automated benchmark tour.", true, false });
        rows.push_back({ "Hide Menu During Tour", FreeCam::HideMenuDuringTour() ? "< ON >" : "< OFF >",
                         "Automatically hide this trainer menu when starting a benchmark tour.", false, false });
        const bool tourOn = FreeCam::IsAutoCycleEnabled();
        rows.push_back({ tourOn ? "Stop Benchmark Tour" : "Start Benchmark Tour",
                         tourOn ? "[STOP]" : "[PLAY]",
                         "Cycle smoothly across all saved benchmark waypoints on the hold timer.", false, false });
        for (size_t i = 0; i < waypoints.size(); ++i) {
            const Waypoint& wp = waypoints[i];
            char lbl[128]{};
            std::snprintf(lbl, sizeof(lbl), "%zu. %s (%.0f\xC2\xB0)", i + 1, wp.name.c_str(), wp.fov);
            char desc[160]{};
            std::snprintf(desc, sizeof(desc),
                          "Pos (%.1f, %.1f, %.1f)  |  Yaw %.0f  Pitch %.0f  |  A/Click: Fly  |  X/Del: Delete",
                          wp.x, wp.y, wp.z, wp.yaw, wp.pitch);
            rows.push_back({ lbl, "[Go / X]", desc, false, true });
        }
    } else {
        rows.reserve(4);
        rows.push_back({ "Stream World Around Cam", FreeCam::UpdateStreamingFocus() ? "< ON >" : "< OFF >",
                         "Calls STREAMING::SET_FOCUS_POS_AND_VEL so LODs stay sharp far from the player.", false, false });
        rows.push_back({ "Snap Teleport to Ground", FreeCam::TeleportGroundSnap() ? "< ON >" : "< OFF >",
                         "Probes ground Z via GET_GROUND_Z_AND_NORMAL before placing player/vehicle.", false, false });
        rows.push_back({ "Menu Scale", FmtScale(config.menuScale),
                         "Adjust trainer & HUD pill size (0.75x - 1.75x in 0.05x steps). X resets to 1.20x.", true, false });
        rows.push_back({ "Show Top-Right HUD Pill", config.hudMode == HudMode::Minimal ? "< ON >" : "< OFF >",
                         "Show or hide the compact VC FREE CAM status pill (Ctrl+F1).", false, false });
    }

    const int pageIdx = static_cast<int>(g_page);
    const int rowCount = static_cast<int>(rows.size());
    int& sel = g_sel[pageIdx];
    if (rowCount <= 0) {
        sel = 0;
    } else {
        if (nav.navY != 0) {
            sel = (sel + nav.navY + rowCount) % rowCount;
        }
        sel = std::clamp(sel, 0, rowCount - 1);
    }

    bool goBack = nav.back;

    // Resolution-responsive scaling driven by display height and config.menuScale
    const float displayW = (io.DisplaySize.x > 0.0f) ? io.DisplaySize.x : 1920.0f;
    const float displayH = (io.DisplaySize.y > 0.0f) ? io.DisplaySize.y : 1080.0f;
    const float uiScale = std::max(0.5f, (displayH / 1080.0f) * config.menuScale);

    ImFont* font = ImGui::GetFont();
    const float currentFontPx = ImGui::GetFontSize();
    const float baseFontPx = (currentFontPx > 0.0f) ? currentFontPx : 15.0f;
    const float bodyFontSize = baseFontPx * 1.60f * uiScale;
    const float titleFontSize = baseFontPx * 1.95f * uiScale;
    const float subFontSize = baseFontPx * 1.35f * uiScale;

    const float padX = std::round(18.0f * uiScale);
    const float minRowGap = std::round(36.0f * uiScale);
    const float horizontalPadding = padX * 2.0f;
    const float rowH = std::round(46.0f * uiScale);
    const float rowSpacing = std::round(3.0f * uiScale);
    const float cornerRadius = std::round(3.0f * uiScale);
    const float cardRadius = std::round(3.0f * uiScale);
    const float selBorderW = std::max(1.5f, 2.5f * uiScale);

    // Zero-clipping dynamic width calculation:
    // Base ~30% of viewport width clamped to [560, 880], expanded to fit widest row & footer.
    const float baseWidth = std::clamp(displayW * 0.30f, 560.0f, 880.0f);
    float measuredMaxRowWidth = 0.0f;
    for (const RowDef& rd : rows) {
        if (rd.isUserWaypoint) {
            continue; // unusually long user-typed waypoint names ellipsize cleanly instead of blowing up width
        }
        const float lw = font->CalcTextSizeA(bodyFontSize, FLT_MAX, 0.0f, rd.label.c_str()).x;
        const float vw = rd.value.empty() ? 0.0f : font->CalcTextSizeA(bodyFontSize, FLT_MAX, 0.0f, rd.value.c_str()).x;
        measuredMaxRowWidth = std::max(measuredMaxRowWidth, lw + minRowGap + vw);
    }
    // Also ensure header title + counter fit comfortably without collision
    {
        const float tw = font->CalcTextSizeA(titleFontSize, FLT_MAX, 0.0f, "VICECAM").x;
        const float cw = font->CalcTextSizeA(subFontSize, FLT_MAX, 0.0f, "99 / 99").x;
        measuredMaxRowWidth = std::max(measuredMaxRowWidth, tw + minRowGap + cw);
    }
    // Measure footer legend so single-line fits whenever viewport allows
    const float footerSingleW = font->CalcTextSizeA(subFontSize, FLT_MAX, 0.0f, kFooterLegend).x;
    const float maxAllowedWidth = std::max(560.0f, displayW - 64.0f * uiScale);
    const float desiredWidth = std::max(baseWidth, std::max(measuredMaxRowWidth, footerSingleW) + horizontalPadding);
    const float panelWidth = std::min(maxAllowedWidth, desiredWidth);

    // ViceSuite layout: top-right, under the status pill (VImenu owns top-left, ViceMon bottom-right).
    ImGui::SetNextWindowPos(ImVec2(displayW - 32.0f * uiScale, 80.0f * uiScale), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(panelWidth, 0.0f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, cornerRadius);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, std::max(1.0f, 1.5f * uiScale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::ColorConvertU32ToFloat4(kColBg));
    ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(kColCardBorder));

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar;

    const bool visible = ImGui::Begin("##ViceCamTrainer", open, flags);
    if (visible) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 winPos = ImGui::GetWindowPos();
        const float w = panelWidth;

        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
            ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            goBack = true;
        }

        DrawTrainerHeader(dl, winPos, w, uiScale, titleFontSize, subFontSize, padX, cornerRadius,
                          PageTitle(g_page), sel, rowCount);

        bool triggeredSelect = nav.select;
        int adjustDir = nav.adjustX;
        float adjustAccel = nav.adjustAccel;
        bool triggeredResetDel = nav.resetOrDelete;

        const float wheel = io.MouseWheel;
        const bool mouseMoved = (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f);

        ImGui::Dummy(ImVec2(w, std::round(4.0f * uiScale)));

        for (int i = 0; i < rowCount; ++i) {
            if (i > 0) {
                ImGui::Dummy(ImVec2(w, rowSpacing));
            }
            const ImVec2 rMin = ImGui::GetCursorScreenPos();
            const ImVec2 rMax(rMin.x + w, rMin.y + rowH);
            ImGui::PushID(i);
            ImGui::InvisibleButton("##row", ImVec2(w, rowH));
            const bool hovered = ImGui::IsItemHovered();
            const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
            ImGui::PopID();

            if (hovered && ImGui::IsMousePosValid()) {
                if (mouseMoved && sel != i) {
                    sel = i;
                }
                if (rows[static_cast<size_t>(i)].isNumeric && wheel != 0.0f) {
                    sel = i;
                    adjustDir = (wheel > 0.0f) ? 1 : -1;
                    adjustAccel = 1.0f;
                }
            }
            if (clicked) {
                sel = i;
                triggeredSelect = true;
            }

            const bool isSel = (sel == i);
            const ImVec2 innerMin(rMin.x + std::round(6.0f * uiScale), rMin.y);
            const ImVec2 innerMax(rMax.x - std::round(6.0f * uiScale), rMax.y);
            if (isSel) {
                dl->AddRectFilled(innerMin, innerMax, kColSelectFill, cardRadius);
                dl->AddRect(innerMin, innerMax, kColSelectBorder, cardRadius, 0, selBorderW);
                dl->AddRectFilled(innerMin,
                                  ImVec2(innerMin.x + std::round(5.0f * uiScale), innerMax.y),
                                  kColCyan, cardRadius, ImDrawFlags_RoundCornersLeft);
            } else if ((i & 1) == 1) {
                dl->AddRectFilled(innerMin, innerMax, kColRowAlt, cardRadius);
            }

            const float textY = rMin.y + (rowH - bodyFontSize) * 0.5f;
            const ImU32 lblCol = isSel ? kColWhite : IM_COL32(216, 222, 236, 255);
            const ImU32 valCol = isSel ? kColCyan : kColMuted;

            const RowDef& rd = rows[static_cast<size_t>(i)];
            float valW = 0.0f;
            if (!rd.value.empty()) {
                valW = font->CalcTextSizeA(bodyFontSize, FLT_MAX, 0.0f, rd.value.c_str()).x;
                dl->AddText(font, bodyFontSize, ImVec2(rMax.x - padX - valW, textY), valCol, rd.value.c_str());
            }

            const float maxLabelW = std::max(40.0f, w - horizontalPadding - valW - (valW > 0.0f ? minRowGap * 0.6f : 0.0f));
            const std::string displayLabel = rd.isUserWaypoint
                ? EllipsizeText(font, bodyFontSize, rd.label, maxLabelW)
                : rd.label;
            dl->AddText(font, bodyFontSize, ImVec2(rMin.x + padX, textY), lblCol, displayLabel.c_str());
        }

        // Optional KBM custom waypoint name input on Benchmark Tour page
        if (g_page == Page::BenchmarkTour) {
            ImGui::Dummy(ImVec2(w, std::round(10.0f * uiScale)));
            ImGui::SetCursorPosX(padX);
            ImGui::SetNextItemWidth(w - padX * 2.0f);
            ImGui::SetWindowFontScale(1.35f * uiScale);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f * uiScale, 7.0f * uiScale));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, cardRadius);
            ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(18, 22, 34, 240));
            ImGui::InputTextWithHint("##wp_custom", "Optional name (blank = Waypoint #N)",
                                     g_customWpName, sizeof(g_customWpName));
            ImGui::PopStyleColor();
            ImGui::PopStyleVar(2);
            ImGui::SetWindowFontScale(1.0f);
        }

        // Settings & System read-only runtime status & MIT credits card
        if (g_page == Page::SettingsSystem) {
            ImGui::Dummy(ImVec2(w, std::round(10.0f * uiScale)));
            const float diagFont = subFontSize * 0.90f;
            const float cardPad = std::round(12.0f * uiScale);
            const float cardInnerW = w - (padX + cardPad) * 2.0f;

            char line1[128]{};
            std::snprintf(line1, sizeof(line1), "Runtime: %s | %s | Ticks: %llu",
                          FreeCam::RuntimeName(),
                          rt.state == rage::RuntimeStatus::State::Attached ? "ATTACHED" : "SCANNING",
                          static_cast<unsigned long long>(rt.scriptTicks));
            char line2[128]{};
            std::snprintf(line2, sizeof(line2), "CamHandle: %d (%s) | Exists:%c Act:%c Rnd:%c",
                          snap.camHandle,
                          snap.camType.c_str(),
                          snap.camExists ? 'Y' : 'N',
                          snap.camIsActive ? 'Y' : 'N',
                          snap.camIsRendering ? 'Y' : 'N');
            const std::string line3 = "Binds: [" + keyCam + " / " + padCam + "] Cam | [" + keyMenu + " / " + padMenu + "] Menu | [" + keyTp + "] TP";
            const char* line4 = "ViceCam v" VICECAM_VERSION_STRING " | MIT Credits: CaullenOmdahl/vi-spectator-cam & letilav0/VISE";

            const float h1 = font->CalcTextSizeA(diagFont, cardInnerW, cardInnerW, line1).y;
            const float h2 = font->CalcTextSizeA(diagFont, cardInnerW, cardInnerW, line2).y;
            const float h3 = font->CalcTextSizeA(diagFont, cardInnerW, cardInnerW, line3.c_str()).y;
            const float h4 = font->CalcTextSizeA(diagFont, cardInnerW, cardInnerW, line4).y;
            const float lineGap = std::round(6.0f * uiScale);
            const float cardH = cardPad * 2.0f + h1 + h2 + h3 + h4 + lineGap * 3.0f;

            const ImVec2 cPos = ImGui::GetCursorScreenPos();
            const ImVec2 cMin(cPos.x + padX * 0.7f, cPos.y);
            const ImVec2 cMax(cPos.x + w - padX * 0.7f, cPos.y + cardH);
            dl->AddRectFilled(cMin, cMax, kColCardBg, cardRadius);
            dl->AddRect(cMin, cMax, kColCardBorder, cardRadius, 0, std::max(1.0f, uiScale));

            float cy = cMin.y + cardPad;
            dl->AddText(font, diagFont, ImVec2(cMin.x + cardPad, cy),
                        rt.state == rage::RuntimeStatus::State::Attached ? kColCyan : kColMagenta,
                        line1, nullptr, cardInnerW);
            cy += h1 + lineGap;
            dl->AddText(font, diagFont, ImVec2(cMin.x + cardPad, cy), kColWhite, line2, nullptr, cardInnerW);
            cy += h2 + lineGap;
            dl->AddText(font, diagFont, ImVec2(cMin.x + cardPad, cy), kColCyan, line3.c_str(), nullptr, cardInnerW);
            cy += h3 + lineGap;
            dl->AddText(font, diagFont, ImVec2(cMin.x + cardPad, cy), kColMuted, line4, nullptr, cardInnerW);

            ImGui::Dummy(ImVec2(w, cardH));
        }

        // Execute actions for the highlighted row
        if (rowCount > 0) {
            if (g_page == Page::MainMenu) {
                switch (sel) {
                    case 0:
                        if (triggeredSelect || adjustDir != 0) FreeCam::Toggle();
                        break;
                    case 1:
                        if (triggeredSelect) FreeCam::TeleportPlayerHere(FreeCam::TeleportGroundSnap());
                        break;
                    case 2:
                        if (triggeredSelect || triggeredResetDel) FreeCam::ResetToPlayer();
                        break;
                    case 3:
                        if (triggeredSelect) {
                            FreeCam::SetSpeed(NextSpeedPreset(snap.cam.speed));
                        } else if (adjustDir != 0) {
                            const float step = std::pow(1.12f, static_cast<float>(adjustDir) * adjustAccel);
                            FreeCam::SetSpeed(snap.cam.speed * step);
                        } else if (triggeredResetDel) {
                            FreeCam::SetSpeed(1.0f);
                        }
                        break;
                    case 4:
                        if (adjustDir != 0) {
                            FreeCam::SetFov(snap.cam.fov + static_cast<float>(adjustDir) * 2.0f * adjustAccel);
                        } else if (triggeredResetDel || triggeredSelect) {
                            FreeCam::SetFov(50.0f);
                        }
                        break;
                    case 5:
                        if (adjustDir != 0) {
                            const float next = std::clamp(
                                snap.cam.roll + static_cast<float>(adjustDir) * 2.5f * adjustAccel, -90.0f, 90.0f);
                            FreeCam::SetRoll(next);
                        } else if (triggeredResetDel || triggeredSelect) {
                            FreeCam::SetRoll(0.0f);
                        }
                        break;
                    case 6:
                        if (adjustDir != 0) {
                            FreeCam::SetDamping(
                                std::clamp(FreeCam::Damping() + static_cast<float>(adjustDir) * 1.0f * adjustAccel,
                                           0.0f, 30.0f));
                        } else if (triggeredResetDel || triggeredSelect) {
                            FreeCam::SetDamping(8.0f);
                        }
                        break;
                    case 7:
                        if (triggeredSelect || adjustDir != 0) FreeCam::SetFreezePlayer(!FreeCam::FreezePlayer());
                        break;
                    case 8:
                        if (triggeredSelect) {
                            g_page = Page::BenchmarkTour;
                            g_sel[static_cast<int>(g_page)] = 0;
                        }
                        break;
                    case 9:
                        if (triggeredSelect) {
                            g_page = Page::SettingsSystem;
                            g_sel[static_cast<int>(g_page)] = 0;
                        }
                        break;
                    default:
                        break;
                }
            } else if (g_page == Page::BenchmarkTour) {
                if (sel == 0 && triggeredSelect) {
                    std::string wpName(g_customWpName);
                    if (wpName.empty()) {
                        wpName = "Waypoint #" + std::to_string(waypoints.size() + 1);
                    }
                    (void)FreeCam::SaveCurrentAsWaypoint(wpName);
                    g_customWpName[0] = '\0';
                } else if (sel == 1) {
                    if (adjustDir != 0) {
                        const float next = std::clamp(
                            FreeCam::AutoCycleInterval() + static_cast<float>(adjustDir) * 0.5f * adjustAccel,
                            2.0f, 30.0f);
                        FreeCam::SetAutoCycle(FreeCam::IsAutoCycleEnabled(), next);
                    } else if (triggeredResetDel) {
                        FreeCam::SetAutoCycle(FreeCam::IsAutoCycleEnabled(), 5.0f);
                    }
                } else if (sel == 2 && (triggeredSelect || adjustDir != 0)) {
                    FreeCam::SetHideMenuDuringTour(!FreeCam::HideMenuDuringTour());
                } else if (sel == 3 && triggeredSelect) {
                    const bool nextTour = !FreeCam::IsAutoCycleEnabled();
                    FreeCam::SetAutoCycle(nextTour, FreeCam::AutoCycleInterval());
                    if (nextTour && FreeCam::HideMenuDuringTour() && !waypoints.empty()) {
                        *open = false;
                    }
                } else if (sel >= 4) {
                    const size_t wpIdx = static_cast<size_t>(sel - 4);
                    if (wpIdx < waypoints.size()) {
                        if (triggeredSelect) {
                            FreeCam::JumpToWaypoint(waypoints[wpIdx]);
                        } else if (triggeredResetDel) {
                            (void)FreeCam::DeleteWaypoint(wpIdx);
                        }
                    }
                }
            } else if (g_page == Page::SettingsSystem) {
                if (sel == 0 && (triggeredSelect || adjustDir != 0)) {
                    FreeCam::SetUpdateStreamingFocus(!FreeCam::UpdateStreamingFocus());
                } else if (sel == 1 && (triggeredSelect || adjustDir != 0)) {
                    FreeCam::SetTeleportGroundSnap(!FreeCam::TeleportGroundSnap());
                } else if (sel == 2) {
                    if (adjustDir != 0) {
                        const float stepped = std::round((config.menuScale + static_cast<float>(adjustDir) * 0.05f) * 20.0f) / 20.0f;
                        config.menuScale = std::clamp(stepped, 0.75f, 1.75f);
                        SaveMenuScale(moduleDir, config.menuScale);
                    } else if (triggeredResetDel || triggeredSelect) {
                        config.menuScale = 1.20f;
                        SaveMenuScale(moduleDir, config.menuScale);
                    }
                } else if (sel == 3 && (triggeredSelect || adjustDir != 0)) {
                    config.hudMode = (config.hudMode == HudMode::Minimal) ? HudMode::Hidden : HudMode::Minimal;
                    SaveHudMode(moduleDir, config.hudMode);
                }
            }
        }

        // Wrapped description card sized dynamically to content height
        ImGui::Dummy(ImVec2(w, std::round(10.0f * uiScale)));
        const float descPad = std::round(12.0f * uiScale);
        const float descInnerW = w - (padX * 0.7f + descPad) * 2.0f;
        const std::string& descText = (rowCount > 0) ? rows[static_cast<size_t>(sel)].desc : std::string{};
        const ImVec2 descSz = font->CalcTextSizeA(subFontSize, FLT_MAX, descInnerW, descText.c_str());
        const float descBoxH = std::max(std::round(48.0f * uiScale), descSz.y + descPad * 2.0f);

        const ImVec2 dPos = ImGui::GetCursorScreenPos();
        const ImVec2 dMin(dPos.x + padX * 0.7f, dPos.y);
        const ImVec2 dMax(dPos.x + w - padX * 0.7f, dPos.y + descBoxH);
        dl->AddRectFilled(dMin, dMax, kColCardBg, cardRadius);
        dl->AddRect(dMin, dMax, kColCardBorder, cardRadius, 0, std::max(1.0f, uiScale));
        dl->AddText(font, subFontSize, ImVec2(dMin.x + descPad, dMin.y + descPad), kColWhite,
                    descText.c_str(), nullptr, descInnerW);
        ImGui::Dummy(ImVec2(w, descBoxH + std::round(10.0f * uiScale)));

        // Wrapped dual-input footer legend sized dynamically so nothing ever clips
        const float footPadX = padX;
        const float footPadY = std::round(9.0f * uiScale);
        const float footInnerW = w - footPadX * 2.0f;
        // max_width must be FLT_MAX: the panel is exactly as wide as the legend, and a finite max_width stops
        // measuring at line 1, which cut the credit line off.
        const ImVec2 footSz = font->CalcTextSizeA(subFontSize, FLT_MAX, footInnerW, kFooterLegend);
        const float footH = footSz.y + footPadY * 2.0f;

        const ImVec2 fPos = ImGui::GetCursorScreenPos();
        const ImVec2 fMax(fPos.x + w, fPos.y + footH);
        dl->AddRectFilled(fPos, fMax, kColSubBar, cornerRadius, ImDrawFlags_RoundCornersBottom);
        dl->AddLine(ImVec2(fPos.x, fPos.y), ImVec2(fMax.x, fPos.y), kColCardBorder, std::max(1.0f, uiScale));
        dl->AddText(font, subFontSize, ImVec2(fPos.x + footPadX, fPos.y + footPadY), kColMuted,
                    kFooterLegend, nullptr, footInnerW);
        ImGui::Dummy(ImVec2(w, footH));
    }
    ImGui::End();

    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(4);

    if (goBack) {
        if (g_page != Page::MainMenu) {
            g_page = Page::MainMenu;
        } else {
            *open = false;
        }
    }
    if (!*open) {
        g_isOpen = false;
        Input::ResetMenuState();
    }
}

} // namespace vc::Inspector
