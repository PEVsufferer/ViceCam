// SPDX-License-Identifier: GPL-3.0-or-later
#include "overlay.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

namespace vc {

namespace {

ImFont* g_fontRegular = nullptr;
ImFont* g_fontBold = nullptr;
ULONGLONG g_cornerFlashUntilTick = 0;
std::string g_cornerFlashText;
constexpr float kFontRegularSize = 15.0f;
constexpr float kFontBoldSize = 17.0f;

// Outrun / Vice Neon palette
constexpr ImU32 kColCyan = IM_COL32(41, 194, 255, 255);        // ViceSuite sky #29C2FF
constexpr ImU32 kColHotPink = IM_COL32(255, 42, 133, 255);     // ViceSuite magenta #FF2A85
constexpr ImU32 kColSunsetGold = IM_COL32(255, 176, 46, 255);  // ViceSuite gold #FFB02E
constexpr ImU32 kColWhite = IM_COL32(255, 255, 255, 255);
constexpr ImU32 kColMuted = IM_COL32(150, 155, 175, 255);
constexpr ImU32 kColSeparator = IM_COL32(120, 128, 148, 165);
constexpr ImU32 kColBorder = IM_COL32(255, 255, 255, 31);
constexpr ImU32 kColShadow = IM_COL32(0, 0, 0, 215);

const char* CornerDisplayLabel(HudCorner corner) {
    switch (corner) {
        case HudCorner::TopRight: return "CORNER: TOP-RIGHT";
        case HudCorner::BottomRight: return "CORNER: BOTTOM-RIGHT";
        case HudCorner::BottomLeft: return "CORNER: BOTTOM-LEFT";
        case HudCorner::TopLeft:
        default: return "CORNER: TOP-LEFT";
    }
}

ImVec2 TextSize(ImFont* font, float size, const char* text) {
    return font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
}

struct Segment {
    const char* text;
    ImU32 color;
    ImFont* font;
};

} // namespace

void InitOverlayStyle() {
    ImGui::StyleColorsDark();
}

void LoadOverlayFonts() {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();

    std::error_code ec;
    constexpr char kConsolaRegular[] = "C:\\Windows\\Fonts\\consola.ttf";
    constexpr char kConsolaBold[] = "C:\\Windows\\Fonts\\consolab.ttf";

    if (std::filesystem::exists(kConsolaRegular, ec)) {
        g_fontRegular = io.Fonts->AddFontFromFileTTF(kConsolaRegular, kFontRegularSize);
    }
    if (!g_fontRegular) {
        g_fontRegular = io.Fonts->AddFontDefault();
    }
    if (std::filesystem::exists(kConsolaBold, ec)) {
        g_fontBold = io.Fonts->AddFontFromFileTTF(kConsolaBold, kFontBoldSize);
    }
    if (!g_fontBold) {
        g_fontBold = g_fontRegular;
    }
    io.FontDefault = g_fontRegular;
}

void ShutdownOverlay() {
    g_fontRegular = nullptr;
    g_fontBold = nullptr;
    g_cornerFlashUntilTick = 0;
    g_cornerFlashText.clear();
}

void NotifyCornerChanged(HudCorner corner) {
    g_cornerFlashText = CornerDisplayLabel(corner);
    g_cornerFlashUntilTick = GetTickCount64() + 2000ULL;
}

// ▼ VC | FREE CAM | SPD 1.0x | FOV 65° | ROLL 0°   (or ▼ VC | STANDBY)
void RenderOverlay(const PillStatus& st, const Config& config, uint32_t backbufferWidth, uint32_t backbufferHeight) {
    if (config.hudMode == HudMode::Hidden || backbufferWidth == 0 || backbufferHeight == 0) {
        return;
    }
    const float uiScale = std::max(0.5f, (static_cast<float>(backbufferHeight) / 1080.0f) * config.menuScale);
    const float pillScale = 1.30f * uiScale;
    auto S = [pillScale](float v) { return v * pillScale; };

    ImFont* bold = g_fontBold ? g_fontBold : ImGui::GetFont();
    ImFont* reg = g_fontRegular ? g_fontRegular : ImGui::GetFont();
    const float fontSize = S(14.5f);

    char spd[24]{};
    char fov[24]{};
    char roll[24]{};
    std::snprintf(spd, sizeof(spd), st.speed < 1.0f ? "SPD %.2fx" : "SPD %.1fx", st.speed);
    std::snprintf(fov, sizeof(fov), "FOV %.0f\xC2\xB0", st.fov);
    const float rollShown = std::round(st.roll);
    std::snprintf(roll, sizeof(roll), "ROLL %.0f\xC2\xB0", rollShown == 0.0f ? 0.0f : rollShown);  // no "-0"

    Segment segs[5]{};
    int count = 0;
    segs[count++] = { "VC", kColWhite, bold };
    if (st.freeCam) {
        segs[count++] = { "FREE CAM", kColHotPink, bold };
        segs[count++] = { spd, kColCyan, bold };
        segs[count++] = { fov, kColCyan, bold };
        segs[count++] = { roll, kColCyan, bold };
    } else {
        segs[count++] = { "STANDBY", kColMuted, reg };
    }

    const float padX = S(12.0f);
    const float padY = S(5.0f);
    const float triW = S(8.0f);
    const float triH = S(6.5f);
    const float triGap = S(5.0f);
    const float sepGap = S(7.0f);
    const float sepW = TextSize(reg, fontSize, "|").x;

    float pillW = padX * 2.0f + triW + triGap + static_cast<float>(count - 1) * (sepGap * 2.0f + sepW);
    for (int i = 0; i < count; ++i) {
        pillW += TextSize(segs[i].font, fontSize, segs[i].text).x;
    }
    const float pillH = fontSize + padY * 2.0f;

    const bool showFlash = !g_cornerFlashText.empty() && GetTickCount64() < g_cornerFlashUntilTick;
    const float flashSize = S(13.0f);
    const float flashGap = S(4.0f);
    const ImVec2 flashSz = showFlash ? TextSize(reg, flashSize, g_cornerFlashText.c_str()) : ImVec2(0.0f, 0.0f);

    // Whole block (pill + flash line) is placed inside the margin, so no corner clips.
    const float boxW = std::max(pillW, flashSz.x);
    const float boxH = pillH + (showFlash ? flashGap + flashSz.y : 0.0f);
    const bool right = config.hudCorner == HudCorner::TopRight || config.hudCorner == HudCorner::BottomRight;
    const bool bottom = config.hudCorner == HudCorner::BottomLeft || config.hudCorner == HudCorner::BottomRight;
    const float margin = S(18.0f);
    const float boxX = right ? static_cast<float>(backbufferWidth) - margin - boxW : margin;
    const float boxY = bottom ? static_cast<float>(backbufferHeight) - margin - boxH : margin;

    const float pillX = right ? boxX + boxW - pillW : boxX;
    const float pillY = bottom ? boxY + boxH - pillH : boxY;

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const int bgAlpha = std::clamp(static_cast<int>(std::lround(config.hudOpacity * 255.0f)), 38, 255);
    const ImVec2 pillMin(pillX, pillY);
    const ImVec2 pillMax(pillX + pillW, pillY + pillH);
    dl->AddRectFilled(pillMin, pillMax, IM_COL32(10, 13, 24, bgAlpha), pillH * 0.5f);
    dl->AddRect(pillMin, pillMax, kColBorder, pillH * 0.5f, 0, S(1.0f));

    const float midY = pillY + pillH * 0.5f;
    const float textY = midY - fontSize * 0.5f;
    float cx = pillX + padX;

    dl->AddTriangleFilled(
        ImVec2(cx, midY - triH * 0.5f),
        ImVec2(cx + triW, midY - triH * 0.5f),
        ImVec2(cx + triW * 0.5f, midY + triH * 0.5f),
        kColHotPink);
    cx += triW + triGap;

    for (int i = 0; i < count; ++i) {
        if (i > 0) {
            cx += sepGap;
            dl->AddText(reg, fontSize, ImVec2(cx, textY), kColSeparator, "|");
            cx += sepW + sepGap;
        }
        dl->AddText(segs[i].font, fontSize, ImVec2(cx, textY), segs[i].color, segs[i].text);
        cx += TextSize(segs[i].font, fontSize, segs[i].text).x;
    }

    if (showFlash) {
        const float fx = right ? boxX + boxW - flashSz.x : boxX;
        const float fy = bottom ? boxY : pillY + pillH + flashGap;
        const float sh = std::max(1.0f, std::round(uiScale));
        dl->AddText(reg, flashSize, ImVec2(fx + sh, fy + sh), kColShadow, g_cornerFlashText.c_str());
        dl->AddText(reg, flashSize, ImVec2(fx, fy), kColSunsetGold, g_cornerFlashText.c_str());
    }
}

} // namespace vc
