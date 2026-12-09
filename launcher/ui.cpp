#include "ui.h"

#include <shellapi.h>

namespace vcl::ui {

using Microsoft::WRL::ComPtr;

namespace {

// Segoe UI Variable (Windows 11) when installed, else Segoe UI.
std::wstring PickFamily(IDWriteFactory* dw) {
    ComPtr<IDWriteFontCollection> fonts;
    if (SUCCEEDED(dw->GetSystemFontCollection(&fonts))) {
        UINT32 index = 0;
        BOOL exists = FALSE;
        if (SUCCEEDED(fonts->FindFamilyName(L"Segoe UI Variable Text", &index, &exists)) && exists) {
            return L"Segoe UI Variable Text";
        }
    }
    return L"Segoe UI";
}

} // namespace

bool Canvas::Init(HWND hwnd) {
    hwnd_ = hwnd;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf())) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf())))) {
        return false;
    }
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic_));

    struct Spec { float size; DWRITE_FONT_WEIGHT weight; };
    const Spec specs[] = {
        { 20.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD },  // Title
        { 15.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD },  // Heading
        { 13.5f, DWRITE_FONT_WEIGHT_NORMAL },     // Body
        { 13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD },  // BodySemi
        { 12.0f, DWRITE_FONT_WEIGHT_NORMAL },     // Small
        { 11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD },  // Badge
    };
    const std::wstring family = PickFamily(dwrite_.Get());
    DWRITE_TRIMMING trim{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
    for (int i = 0; i < static_cast<int>(Font::Count); ++i) {
        if (FAILED(dwrite_->CreateTextFormat(family.c_str(), nullptr, specs[i].weight, DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL, specs[i].size, L"en-us", fonts_[i].GetAddressOf()))) {
            return false;
        }
        fonts_[i]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        fonts_[i]->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        ComPtr<IDWriteInlineObject> ellipsis;
        if (SUCCEEDED(dwrite_->CreateEllipsisTrimmingSign(fonts_[i].Get(), &ellipsis))) {
            fonts_[i]->SetTrimming(&trim, ellipsis.Get());
        }
    }
    return true;
}

void Canvas::SetDpi(float dpi) {
    dpi_ = dpi;
    if (target_) {
        target_->SetDpi(dpi, dpi);
    }
}

void Canvas::Resize() {
    if (target_) {
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        target_->Resize(D2D1::SizeU(static_cast<UINT32>(rc.right), static_cast<UINT32>(rc.bottom)));
    }
}

bool Canvas::CreateTarget() {
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi_, dpi_);
    const auto hwndProps = D2D1::HwndRenderTargetProperties(
        hwnd_, D2D1::SizeU(static_cast<UINT32>(rc.right), static_cast<UINT32>(rc.bottom)));
    if (FAILED(factory_->CreateHwndRenderTarget(props, hwndProps, &target_)) ||
        FAILED(target_->CreateSolidColorBrush(col::Text, &brush_))) {
        target_.Reset();
        return false;
    }
    target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    return true;
}

bool Canvas::Begin() {
    if (!target_ && !CreateTarget()) {
        return false;
    }
    target_->BeginDraw();
    target_->Clear(col::Bg);
    return true;
}

void Canvas::End() {
    if (target_ && target_->EndDraw() == D2DERR_RECREATE_TARGET) {
        target_.Reset();
        brush_.Reset();
        icons_.clear();  // bitmaps belong to the lost target
    }
}

float Canvas::Width() const {
    return target_ ? target_->GetSize().width : 0.0f;
}

float Canvas::Height() const {
    return target_ ? target_->GetSize().height : 0.0f;
}

void Canvas::Fill(const D2D1_RECT_F& r, const D2D1_COLOR_F& c, float radius) {
    brush_->SetColor(c);
    if (radius > 0.0f) {
        target_->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), brush_.Get());
    } else {
        target_->FillRectangle(r, brush_.Get());
    }
}

void Canvas::FillGradientH(const D2D1_RECT_F& r, const D2D1_COLOR_F& left, const D2D1_COLOR_F& right) {
    if (!target_) {
        return;
    }
    const D2D1_GRADIENT_STOP stops[2] = {
        { 0.0f, left },
        { 1.0f, right },
    };
    ComPtr<ID2D1GradientStopCollection> coll;
    ComPtr<ID2D1LinearGradientBrush> grad;
    if (SUCCEEDED(target_->CreateGradientStopCollection(stops, 2, &coll)) &&
        SUCCEEDED(target_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.right, r.top)),
            coll.Get(), &grad))) {
        target_->FillRectangle(r, grad.Get());
    } else {
        Fill(r, left);
    }
}

void Canvas::Stroke(const D2D1_RECT_F& r, const D2D1_COLOR_F& c, float radius, float width) {
    brush_->SetColor(c);
    const float h = width * 0.5f;  // keep the stroke inside the rect
    const D2D1_RECT_F in{ r.left + h, r.top + h, r.right - h, r.bottom - h };
    target_->DrawRoundedRectangle(D2D1::RoundedRect(in, radius, radius), brush_.Get(), width);
}

void Canvas::Line(float x0, float y0, float x1, float y1, const D2D1_COLOR_F& c, float width) {
    brush_->SetColor(c);
    target_->DrawLine(D2D1::Point2F(x0, y0), D2D1::Point2F(x1, y1), brush_.Get(), width);
}

void Canvas::Triangle(float x, float y, float w, float h, const D2D1_COLOR_F& c) {
    ComPtr<ID2D1PathGeometry> geo;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(factory_->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) {
        return;
    }
    sink->BeginFigure(D2D1::Point2F(x, y), D2D1_FIGURE_BEGIN_FILLED);
    const D2D1_POINT_2F pts[] = { D2D1::Point2F(x + w, y), D2D1::Point2F(x + w * 0.5f, y + h) };
    sink->AddLines(pts, 2);
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
    brush_->SetColor(c);
    target_->FillGeometry(geo.Get(), brush_.Get());
}

void Canvas::Text(const std::wstring& s, const D2D1_RECT_F& r, Font f, const D2D1_COLOR_F& c, DWRITE_TEXT_ALIGNMENT align) {
    IDWriteTextFormat* fmt = fonts_[static_cast<int>(f)].Get();
    fmt->SetTextAlignment(align);
    brush_->SetColor(c);
    target_->DrawText(s.c_str(), static_cast<UINT32>(s.size()), fmt, r, brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

float Canvas::Measure(const std::wstring& s, Font f) {
    IDWriteTextFormat* fmt = fonts_[static_cast<int>(f)].Get();
    fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    ComPtr<IDWriteTextLayout> layout;
    DWRITE_TEXT_METRICS m{};
    if (FAILED(dwrite_->CreateTextLayout(s.c_str(), static_cast<UINT32>(s.size()), fmt, 10000.0f, 100.0f, &layout)) ||
        FAILED(layout->GetMetrics(&m))) {
        return 0.0f;
    }
    return m.widthIncludingTrailingWhitespace;
}

void Canvas::Icon(const std::wstring& exePath, const D2D1_RECT_F& r) {
    auto it = icons_.find(exePath);
    if (it == icons_.end()) {
        ComPtr<ID2D1Bitmap> bitmap;
        SHFILEINFOW sfi{};
        if (wic_ && SHGetFileInfoW(exePath.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON) && sfi.hIcon) {
            ComPtr<IWICBitmap> wicIcon;
            ComPtr<IWICFormatConverter> conv;
            if (SUCCEEDED(wic_->CreateBitmapFromHICON(sfi.hIcon, &wicIcon)) &&
                SUCCEEDED(wic_->CreateFormatConverter(&conv)) &&
                SUCCEEDED(conv->Initialize(wicIcon.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                    nullptr, 0.0f, WICBitmapPaletteTypeCustom))) {
                target_->CreateBitmapFromWicBitmap(conv.Get(), nullptr, &bitmap);
            }
            DestroyIcon(sfi.hIcon);
        }
        it = icons_.emplace(exePath, bitmap).first;  // cache misses too
    }
    if (it->second) {
        target_->DrawBitmap(it->second.Get(), r, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    } else {
        Fill(r, col::Hover, 6.0f);
        Triangle(r.left + (r.right - r.left) * 0.3f, r.top + (r.bottom - r.top) * 0.38f, (r.right - r.left) * 0.4f,
            (r.bottom - r.top) * 0.3f, col::Faint);
    }
}

void Canvas::PushClip(const D2D1_RECT_F& r) {
    target_->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_ALIASED);
}

void Canvas::PopClip() {
    target_->PopAxisAlignedClip();
}

} // namespace vcl::ui
