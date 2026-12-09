#pragma once

#include <Windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <string>
#include <unordered_map>

namespace vcl::ui {

constexpr D2D1_COLOR_F Hex(uint32_t rgb, float a = 1.0f) {
    return D2D1_COLOR_F{ static_cast<float>((rgb >> 16) & 0xFF) / 255.0f, static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
                         static_cast<float>(rgb & 0xFF) / 255.0f, a };
}

// Palette: dark Vice-Neon glass, shared with the in-game trainer & status pill.
namespace col {
constexpr D2D1_COLOR_F Bg = Hex(0x0B0D15);
constexpr D2D1_COLOR_F Card = Hex(0x131724);
constexpr D2D1_COLOR_F Hover = Hex(0x1E2438);
constexpr D2D1_COLOR_F Border = Hex(0x262C42);
constexpr D2D1_COLOR_F Input = Hex(0x0E111B);
constexpr D2D1_COLOR_F Text = Hex(0xF0F4FF);
constexpr D2D1_COLOR_F Muted = Hex(0x8E97B0);
constexpr D2D1_COLOR_F Faint = Hex(0x5E667D);
constexpr D2D1_COLOR_F Accent = Hex(0xFF2E93);       // Vice magenta
constexpr D2D1_COLOR_F AccentHover = Hex(0xFF5AA9);
constexpr D2D1_COLOR_F Cyan = Hex(0x00F5D4);         // Vice cyan
constexpr D2D1_COLOR_F CyanHover = Hex(0x38FFE4);
constexpr D2D1_COLOR_F Green = Hex(0x2EE59D);
constexpr D2D1_COLOR_F Amber = Hex(0xFFB020);
constexpr D2D1_COLOR_F Red = Hex(0xFF4D6D);
} // namespace col

enum class Font { Title, Heading, Body, BodySemi, Small, Badge, Count };

inline D2D1_RECT_F Rect(float x, float y, float w, float h) {
    return D2D1::RectF(x, y, x + w, y + h);
}
inline bool Contains(const D2D1_RECT_F& r, float x, float y) {
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

// Direct2D + DirectWrite drawing in DIPs on an HWND.
class Canvas {
public:
    bool Init(HWND hwnd);
    void SetDpi(float dpi);
    void Resize();
    bool Begin();
    void End();  // presents; drops device resources when the target is lost

    float Width() const;
    float Height() const;

    void Fill(const D2D1_RECT_F& r, const D2D1_COLOR_F& c, float radius = 0.0f);
    void FillGradientH(const D2D1_RECT_F& r, const D2D1_COLOR_F& left, const D2D1_COLOR_F& right);
    void Stroke(const D2D1_RECT_F& r, const D2D1_COLOR_F& c, float radius = 0.0f, float width = 1.0f);
    void Line(float x0, float y0, float x1, float y1, const D2D1_COLOR_F& c, float width = 1.0f);
    void Triangle(float x, float y, float w, float h, const D2D1_COLOR_F& c);  // pointing down
    void Text(const std::wstring& s, const D2D1_RECT_F& r, Font f, const D2D1_COLOR_F& c,
        DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);
    float Measure(const std::wstring& s, Font f);
    void Icon(const std::wstring& exePath, const D2D1_RECT_F& r);  // shell icon, cached
    void PushClip(const D2D1_RECT_F& r);
    void PopClip();

private:
    bool CreateTarget();

    HWND hwnd_ = nullptr;
    float dpi_ = 96.0f;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwrite_;
    Microsoft::WRL::ComPtr<IWICImagingFactory> wic_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fonts_[static_cast<int>(Font::Count)];
    std::unordered_map<std::wstring, Microsoft::WRL::ComPtr<ID2D1Bitmap>> icons_;
};

} // namespace vcl::ui
