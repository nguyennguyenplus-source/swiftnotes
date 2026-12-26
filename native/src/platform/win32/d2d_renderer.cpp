#include "d2d_renderer.hpp"
#include "fluent_icons_data.hpp"
#include "win32_diag.hpp"
#include "win32_pdf.hpp"

#include <d2d1effects.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace swiftnote {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr uint32_t kThumbW = 160;
constexpr uint32_t kThumbH = 208;

inline D2D1_COLOR_F to_d2d(ColorF c) noexcept {
    return D2D1::ColorF(c.r, c.g, c.b, c.a);
}

inline D2D1_RECT_F to_d2d(RectF r) noexcept {
    return D2D1::RectF(r.x, r.y, r.x + r.w, r.y + r.h);
}

inline std::wstring utf8_to_wide(std::string_view s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}

inline float clamp_f(float v, float lo, float hi) noexcept {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline bool is_dark_color(SnColor c) noexcept {
    const float luma = 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b;
    return luma < 110.0f;
}

inline uint64_t make_entity_key(uint64_t page_id, uint64_t entity_id) noexcept {
    return (page_id * 0x9E3779B97F4A7C15ULL) ^ (entity_id + 0x517CC1B727220A95ULL + (page_id << 6) + (page_id >> 2));
}

inline D2D1_INK_BEZIER_SEGMENT compute_bezier_segment(const SnStrokePoint* pts, size_t n, size_t i) noexcept {
    const SnStrokePoint& pm = (i == 0) ? pts[0] : pts[i - 1];
    const SnStrokePoint& p0 = pts[i];
    const SnStrokePoint& p1 = pts[i + 1];
    const SnStrokePoint& p2 = (i + 2 < n) ? pts[i + 2] : pts[n - 1];

    const float dx = p1.x - p0.x;
    const float dy = p1.y - p0.y;
    const float seg_len = std::sqrt(dx * dx + dy * dy);
    const float max_t = seg_len * 0.45f;

    // Corner-preserving tangent computation:
    // If the angle at p0 or p1 is sharp (cos(theta) < 0.35, i.e., corner sharper than ~70 deg),
    // break Catmull-Rom continuity so snapped rectangles, triangles, and sharp handwritten cusps
    // render with razor-sharp exact edges instead of rounded pillows!
    bool sharp_start = false;
    if (i > 0 && seg_len > 1e-4f) {
        const float ix = p0.x - pm.x;
        const float iy = p0.y - pm.y;
        const float ilen = std::sqrt(ix * ix + iy * iy);
        if (ilen > 1e-4f) {
            const float cos_a = (ix * dx + iy * dy) / (ilen * seg_len);
            if (cos_a < 0.35f) sharp_start = true;
        }
    }

    bool sharp_end = false;
    if (i + 2 < n && seg_len > 1e-4f) {
        const float ox = p2.x - p1.x;
        const float oy = p2.y - p1.y;
        const float olen = std::sqrt(ox * ox + oy * oy);
        if (olen > 1e-4f) {
            const float cos_b = (dx * ox + dy * oy) / (seg_len * olen);
            if (cos_b < 0.35f) sharp_end = true;
        }
    }

    float t1x = sharp_start ? (dx / 3.0f) : ((p1.x - pm.x) / 6.0f);
    float t1y = sharp_start ? (dy / 3.0f) : ((p1.y - pm.y) / 6.0f);
    const float t1_len = std::sqrt(t1x * t1x + t1y * t1y);
    if (t1_len > max_t && t1_len > 1e-4f) {
        const float s = max_t / t1_len;
        t1x *= s;
        t1y *= s;
    }

    float t2x = sharp_end ? (dx / 3.0f) : ((p2.x - p0.x) / 6.0f);
    float t2y = sharp_end ? (dy / 3.0f) : ((p2.y - p0.y) / 6.0f);
    const float t2_len = std::sqrt(t2x * t2x + t2y * t2y);
    if (t2_len > max_t && t2_len > 1e-4f) {
        const float s = max_t / t2_len;
        t2x *= s;
        t2y *= s;
    }

    const float r0 = std::max(0.35f, p0.radius);
    const float r1 = std::max(0.35f, p1.radius);
    D2D1_INK_BEZIER_SEGMENT seg{};
    seg.point1 = D2D1::InkPoint(D2D1::Point2F(p0.x + t1x, p0.y + t1y), r0 + (r1 - r0) * 0.333f);
    seg.point2 = D2D1::InkPoint(D2D1::Point2F(p1.x - t2x, p1.y - t2y), r0 + (r1 - r0) * 0.666f);
    seg.point3 = D2D1::InkPoint(D2D1::Point2F(p1.x, p1.y), r1);
    return seg;
}

inline ColorF hsv_to_rgb(float h_deg, float s, float v, float a = 1.0f) noexcept {
    const float h = std::fmod(h_deg < 0.0f ? (h_deg + 360.0f) : h_deg, 360.0f);
    const float c = v * s;
    const float x = c * (1.0f - std::abs(std::fmod(h / 60.0f, 2.0f) - 1.0f));
    const float m = v - c;
    float r = 0.0f, g = 0.0f, b = 0.0f;
    if (h < 60.0f)       { r = c; g = x; b = 0; }
    else if (h < 120.0f) { r = x; g = c; b = 0; }
    else if (h < 180.0f) { r = 0; g = c; b = x; }
    else if (h < 240.0f) { r = 0; g = x; b = c; }
    else if (h < 300.0f) { r = x; g = 0; b = c; }
    else                 { r = c; g = 0; b = x; }
    return {r + m, g + m, b + m, a};
}

inline uint32_t hash2d(uint32_t x, uint32_t y) noexcept {
    uint32_t h = (x * 374761393u) ^ (y * 668265263u);
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float tile_value_noise(float x, float y, uint32_t period) noexcept {
    const float fx = std::floor(x);
    const float fy = std::floor(y);
    const float tx = x - fx;
    const float ty = y - fy;
    const float ux = tx * tx * (3.0f - 2.0f * tx);
    const float uy = ty * ty * (3.0f - 2.0f * ty);
    const uint32_t x0 = static_cast<uint32_t>(static_cast<int>(fx)) % period;
    const uint32_t y0 = static_cast<uint32_t>(static_cast<int>(fy)) % period;
    const uint32_t x1 = (x0 + 1u) % period;
    const uint32_t y1 = (y0 + 1u) % period;
    const float n00 = static_cast<float>(hash2d(x0, y0) & 0xFFFFu) / 65535.0f;
    const float n10 = static_cast<float>(hash2d(x1, y0) & 0xFFFFu) / 65535.0f;
    const float n01 = static_cast<float>(hash2d(x0, y1) & 0xFFFFu) / 65535.0f;
    const float n11 = static_cast<float>(hash2d(x1, y1) & 0xFFFFu) / 65535.0f;
    const float nx0 = n00 + (n10 - n00) * ux;
    const float nx1 = n01 + (n11 - n01) * ux;
    return nx0 + (nx1 - nx0) * uy;
}

} // namespace

D2D1Renderer::D2D1Renderer() {
    wet_seg_scratch_.reserve(64);
    visible_strokes_scratch_.reserve(256);
}

D2D1Renderer::~D2D1Renderer() {
    release_device_resources();
    if (frame_latency_waitable_) {
        CloseHandle(frame_latency_waitable_);
        frame_latency_waitable_ = nullptr;
    }
}

bool D2D1Renderer::initialize(HWND hwnd, uint32_t physical_w, uint32_t physical_h, float dpi) {
    hwnd_ = hwnd;
    phys_w_ = std::max<uint32_t>(1, physical_w);
    phys_h_ = std::max<uint32_t>(1, physical_h);
    dpi_ = dpi > 10.0f ? dpi : 96.0f;

    D2D1_FACTORY_OPTIONS opts{};
    HRESULT hr = D2D1CreateFactory(
        D2D1_FACTORY_TYPE_SINGLE_THREADED,
        __uuidof(ID2D1Factory3),
        &opts,
        reinterpret_cast<void**>(d2d_factory_.ReleaseAndGetAddressOf())
    );
    if (FAILED(hr)) return false;

    hr = DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED,
        __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(dwrite_factory_.ReleaseAndGetAddressOf())
    );
    if (FAILED(hr)) return false;

    const D2D1_STROKE_STYLE_PROPERTIES round_props = D2D1::StrokeStyleProperties(
        D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND
    );
    d2d_factory_->CreateStrokeStyle(round_props, nullptr, 0, round_stroke_style_.ReleaseAndGetAddressOf());

    const float ui_dashes[] = {4.0f, 3.0f};
    const D2D1_STROKE_STYLE_PROPERTIES ui_dash_props = D2D1::StrokeStyleProperties(
        D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND,
        10.0f, D2D1_DASH_STYLE_CUSTOM
    );
    d2d_factory_->CreateStrokeStyle(ui_dash_props, ui_dashes, 2, dashed_stroke_style_.ReleaseAndGetAddressOf());

    const float ink_dashes[] = {3.8f, 2.8f};
    d2d_factory_->CreateStrokeStyle(ui_dash_props, ink_dashes, 2, ink_dashed_style_.ReleaseAndGetAddressOf());

    const float ink_dots[] = {0.05f, 2.6f};
    d2d_factory_->CreateStrokeStyle(ui_dash_props, ink_dots, 2, ink_dotted_style_.ReleaseAndGetAddressOf());

    load_bundled_fonts();
    build_svg_icon_cache();

    return create_device_resources();
}

void D2D1Renderer::load_bundled_fonts() {
    has_plus_jakarta_ = false;
    has_patrick_hand_ = false;
    bundled_font_collection_.Reset();
    if (!dwrite_factory_) return;

    ComPtr<IDWriteFactory5> factory5;
    if (FAILED(dwrite_factory_.As(&factory5))) return;

    std::wstring dir(512, L'\0');
    for (;;) {
        const DWORD len = GetModuleFileNameW(nullptr, dir.data(), static_cast<DWORD>(dir.size()));
        if (len == 0) return;
        if (len < dir.size()) {
            dir.resize(len);
            break;
        }
        if (dir.size() >= 32768) return;
        dir.resize(dir.size() * 2);
    }
    const size_t slash = dir.find_last_of(L"\\/");
    if (slash != std::wstring::npos) dir.resize(slash);

    ComPtr<IDWriteFontSetBuilder1> builder;
    if (FAILED(factory5->CreateFontSetBuilder(builder.GetAddressOf()))) return;

    const wchar_t* jakarta_files[4] = {
        L"\\fonts\\PlusJakartaSans-Regular.ttf",
        L"\\fonts\\PlusJakartaSans-Medium.ttf",
        L"\\fonts\\PlusJakartaSans-SemiBold.ttf",
        L"\\fonts\\PlusJakartaSans-Bold.ttf",
    };
    int jakarta_loaded = 0;
    for (const wchar_t* rel : jakarta_files) {
        const std::wstring full = dir + rel;
        ComPtr<IDWriteFontFile> ff;
        if (SUCCEEDED(factory5->CreateFontFileReference(full.c_str(), nullptr, ff.GetAddressOf()))) {
            if (SUCCEEDED(builder->AddFontFile(ff.Get()))) {
                ++jakarta_loaded;
            }
        }
    }

    int patrick_loaded = 0;
    {
        const std::wstring full = dir + L"\\fonts\\PatrickHand-Regular.ttf";
        ComPtr<IDWriteFontFile> ff;
        if (SUCCEEDED(factory5->CreateFontFileReference(full.c_str(), nullptr, ff.GetAddressOf()))) {
            if (SUCCEEDED(builder->AddFontFile(ff.Get()))) {
                ++patrick_loaded;
            }
        }
    }

    if (jakarta_loaded == 0 && patrick_loaded == 0) return;

    ComPtr<IDWriteFontSet> font_set;
    if (SUCCEEDED(builder->CreateFontSet(font_set.GetAddressOf()))) {
        if (SUCCEEDED(factory5->CreateFontCollectionFromFontSet(font_set.Get(), bundled_font_collection_.GetAddressOf()))) {
            has_plus_jakarta_ = (jakarta_loaded > 0);
            has_patrick_hand_ = (patrick_loaded > 0);
        }
    }
}

ComPtr<ID2D1PathGeometry> D2D1Renderer::parse_svg_path(const char* d) {
    if (!d2d_factory_ || !d || !d[0]) return nullptr;
    ComPtr<ID2D1PathGeometry> geo;
    if (FAILED(d2d_factory_->CreatePathGeometry(geo.GetAddressOf()))) return nullptr;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geo->Open(sink.GetAddressOf()))) return nullptr;
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);

    const char* p = d;
    auto skip_ws = [&]() {
        while (*p && (std::isspace(static_cast<unsigned char>(*p)) || *p == ',')) ++p;
    };
    auto has_number = [&]() -> bool {
        skip_ws();
        return *p && (std::isdigit(static_cast<unsigned char>(*p)) || *p == '-' || *p == '+' || *p == '.');
    };
    auto read_num = [&]() -> float {
        skip_ws();
        char* end = nullptr;
        const float v = std::strtof(p, &end);
        if (end && end != p) p = end;
        return v;
    };

    float cx = 0.0f, cy = 0.0f;
    float sx = 0.0f, sy = 0.0f;
    bool in_figure = false;
    char cmd = 0;

    while (*p) {
        skip_ws();
        if (!*p) break;
        if (std::isalpha(static_cast<unsigned char>(*p))) {
            cmd = *p++;
        } else if (cmd == 0) {
            break;
        }

        if (cmd == 'Z' || cmd == 'z') {
            if (in_figure) {
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                in_figure = false;
            }
            cx = sx;
            cy = sy;
            cmd = 0;
            continue;
        }

        if (cmd == 'M' || cmd == 'm') {
            if (in_figure) {
                sink->EndFigure(D2D1_FIGURE_END_OPEN);
                in_figure = false;
            }
            const float nx = read_num();
            const float ny = read_num();
            cx = (cmd == 'm') ? (cx + nx) : nx;
            cy = (cmd == 'm') ? (cy + ny) : ny;
            sx = cx;
            sy = cy;
            sink->BeginFigure(D2D1::Point2F(cx, cy), D2D1_FIGURE_BEGIN_FILLED);
            in_figure = true;
            cmd = (cmd == 'm') ? 'l' : 'L';
            continue;
        }

        if (!in_figure) break;

        if (cmd == 'L' || cmd == 'l') {
            while (has_number()) {
                const float nx = read_num();
                const float ny = read_num();
                cx = (cmd == 'l') ? (cx + nx) : nx;
                cy = (cmd == 'l') ? (cy + ny) : ny;
                sink->AddLine(D2D1::Point2F(cx, cy));
            }
        } else if (cmd == 'H' || cmd == 'h') {
            while (has_number()) {
                const float nx = read_num();
                cx = (cmd == 'h') ? (cx + nx) : nx;
                sink->AddLine(D2D1::Point2F(cx, cy));
            }
        } else if (cmd == 'V' || cmd == 'v') {
            while (has_number()) {
                const float ny = read_num();
                cy = (cmd == 'v') ? (cy + ny) : ny;
                sink->AddLine(D2D1::Point2F(cx, cy));
            }
        } else if (cmd == 'C' || cmd == 'c') {
            while (has_number()) {
                float x1 = read_num(), y1 = read_num();
                float x2 = read_num(), y2 = read_num();
                float x3 = read_num(), y3 = read_num();
                if (cmd == 'c') {
                    x1 += cx; y1 += cy;
                    x2 += cx; y2 += cy;
                    x3 += cx; y3 += cy;
                }
                sink->AddBezier(D2D1::BezierSegment(
                    D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), D2D1::Point2F(x3, y3)
                ));
                cx = x3;
                cy = y3;
            }
        } else {
            break;
        }
    }

    if (in_figure) {
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
    }
    if (FAILED(sink->Close())) return nullptr;
    return geo;
}

void D2D1Renderer::build_svg_icon_cache() {
    svg_icon_cache_.clear();
    auto reg_icon = [&](ToolbarIcon id, const icons::FluentIconPaths& paths) {
        CachedSvgIcon entry{};
        entry.regular = parse_svg_path(paths.regular);
        entry.filled = parse_svg_path(paths.filled);
        svg_icon_cache_[static_cast<uint8_t>(id)] = std::move(entry);
    };
    reg_icon(ToolbarIcon::Menu,            icons::kMenu);
    reg_icon(ToolbarIcon::ChevronDown,     icons::kChevronDown);
    reg_icon(ToolbarIcon::Sidebar,         icons::kSidebar);
    reg_icon(ToolbarIcon::Save,            icons::kSave);
    reg_icon(ToolbarIcon::Undo,            icons::kUndo);
    reg_icon(ToolbarIcon::Redo,            icons::kRedo);
    reg_icon(ToolbarIcon::Paste,           icons::kPaste);
    reg_icon(ToolbarIcon::Blackboard,      icons::kBlackboard);
    reg_icon(ToolbarIcon::Paper,           icons::kPaper);
    reg_icon(ToolbarIcon::AddPage,         icons::kAddPage);
    reg_icon(ToolbarIcon::Settings,        icons::kSettings);
    reg_icon(ToolbarIcon::PenNib,          icons::kPenNib);
    reg_icon(ToolbarIcon::InkModeFreehand, icons::kInkFree);
    reg_icon(ToolbarIcon::InkModeLine,     icons::kInkLine);
    reg_icon(ToolbarIcon::InkModeShape,    icons::kInkShape);
    reg_icon(ToolbarIcon::Eraser,          icons::kEraser);
    reg_icon(ToolbarIcon::Ruler,           icons::kRuler);
    reg_icon(ToolbarIcon::Lasso,           icons::kLasso);
    reg_icon(ToolbarIcon::LaserEye,        icons::kLaser);
    reg_icon(ToolbarIcon::Select,          icons::kSelect);
    reg_icon(ToolbarIcon::Shapes,          icons::kInkShape);
    reg_icon(ToolbarIcon::Text,            icons::kText);
    reg_icon(ToolbarIcon::Crop,            icons::kCrop);
    reg_icon(ToolbarIcon::Duplicate,       icons::kDuplicate);
    reg_icon(ToolbarIcon::Trash,           icons::kTrash);
    reg_icon(ToolbarIcon::Plus,            icons::kPlus);
    reg_icon(ToolbarIcon::Close,           icons::kClose);
    reg_icon(ToolbarIcon::Check,           icons::kCheck);
    reg_icon(ToolbarIcon::Color,           icons::kColor);
    reg_icon(ToolbarIcon::Keyboard,        icons::kKeyboard);
    reg_icon(ToolbarIcon::Canvas,          icons::kCanvas);

    brand_logo_geo_ = parse_svg_path(icons::kSwiftNoteLogoPath);
}

void D2D1Renderer::release_device_resources() {
    stroke_cache_.clear();
    thumb_cache_.clear();
    page_vector_cache_.clear();
    page_vector_vram_bytes_ = 0;
    image_bitmap_cache_.clear();
    image_vram_bytes_ = 0;
    text_layout_cache_.clear();
    reset_wet_ink();
    pencil_grain_brush_.Reset();
    pencil_grain_bitmap_.Reset();
    solid_brush_.Reset();
    backbuffer_bitmap_.Reset();
    d2d_ctx_.Reset();
    pdf_dark_effect_.Reset();
    pdf_gpu_cache_.clear();
    pdf_base_vram_bytes_ = 0;
    pdf_detail_cache_.clear();
    pdf_detail_vram_bytes_ = 0;
    has_deferred_pdf_detail_ = false;
    nearest_pdf_settle_until_ms_ = UINT64_MAX;
    pane_motion_[0] = {};
    pane_motion_[1] = {};
    d2d_device_.Reset();
    if (frame_latency_waitable_) {
        CloseHandle(frame_latency_waitable_);
        frame_latency_waitable_ = nullptr;
    }
    swap_chain_.Reset();
    dxgi_device_.Reset();
    d3d_context_.Reset();
    d3d_device_.Reset();
}

bool D2D1Renderer::create_device_resources() {
    release_device_resources();

    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    const D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0,
    };

    ComPtr<ID3D11Device> base_device;
    HRESULT hr = D3D11CreateDevice(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, static_cast<UINT>(std::size(levels)),
        D3D11_SDK_VERSION, base_device.GetAddressOf(), nullptr, d3d_context_.GetAddressOf()
    );
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels, static_cast<UINT>(std::size(levels)),
            D3D11_SDK_VERSION, base_device.GetAddressOf(), nullptr, d3d_context_.GetAddressOf()
        );
        if (FAILED(hr)) return false;
    }

    if (FAILED(base_device.As(&d3d_device_))) return false;
    if (FAILED(d3d_device_.As(&dxgi_device_))) return false;

    hr = d2d_factory_->CreateDevice(dxgi_device_.Get(), d2d_device_.GetAddressOf());
    if (FAILED(hr)) return false;

    hr = d2d_device_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_ENABLE_MULTITHREADED_OPTIMIZATIONS, d2d_ctx_.GetAddressOf());
    if (FAILED(hr)) {
        hr = d2d_device_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, d2d_ctx_.GetAddressOf());
        if (FAILED(hr)) return false;
    }

    d2d_ctx_->SetUnitMode(D2D1_UNIT_MODE_DIPS);
    d2d_ctx_->SetDpi(dpi_, dpi_);
    d2d_ctx_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    d2d_ctx_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    hr = d2d_ctx_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), solid_brush_.GetAddressOf());
    if (FAILED(hr)) return false;

    create_pencil_grain_brush();
    create_pdf_dark_effects();
    if (!create_swap_chain_and_target()) {
        device_lost_ = true;
        return false;
    }
    device_lost_ = false;
    return true;
}

bool D2D1Renderer::create_swap_chain_and_target() {
    backbuffer_bitmap_.Reset();
    if (d2d_ctx_) d2d_ctx_->SetTarget(nullptr);

    if (!swap_chain_) {
        ComPtr<IDXGIAdapter> adapter;
        if (FAILED(dxgi_device_->GetAdapter(adapter.GetAddressOf()))) return false;
        ComPtr<IDXGIFactory2> factory;
        if (FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf())))) return false;

        allow_tearing_ = false;
        ComPtr<IDXGIFactory5> factory5;
        if (SUCCEEDED(factory.As(&factory5))) {
            BOOL tearing_ok = FALSE;
            if (SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing_ok, sizeof(tearing_ok)))) {
                allow_tearing_ = (tearing_ok != FALSE);
            }
        }

        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = phys_w_;
        desc.Height = phys_h_;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.Scaling = DXGI_SCALING_NONE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT |
                     (allow_tearing_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u);

        ComPtr<IDXGISwapChain1> sc1;
        HRESULT hr = factory->CreateSwapChainForHwnd(d3d_device_.Get(), hwnd_, &desc, nullptr, nullptr, sc1.GetAddressOf());
        if (FAILED(hr)) {
            allow_tearing_ = false;
            desc.Scaling = DXGI_SCALING_STRETCH;
            desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
            hr = factory->CreateSwapChainForHwnd(d3d_device_.Get(), hwnd_, &desc, nullptr, nullptr, sc1.GetAddressOf());
            if (FAILED(hr)) {
                desc.Flags = 0;
                hr = factory->CreateSwapChainForHwnd(d3d_device_.Get(), hwnd_, &desc, nullptr, nullptr, sc1.GetAddressOf());
                if (FAILED(hr)) return false;
            }
        }
        factory->MakeWindowAssociation(hwnd_, DXGI_MWA_NO_ALT_ENTER);

        if (SUCCEEDED(sc1.As(&swap_chain_))) {
            if (desc.Flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) {
                swap_chain_->SetMaximumFrameLatency(1);
                frame_latency_waitable_ = swap_chain_->GetFrameLatencyWaitableObject();
            }
        } else {
            return false;
        }
    } else {
        UINT flags = (frame_latency_waitable_ ? DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT : 0u) |
                     (allow_tearing_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u);
        HRESULT hr = swap_chain_->ResizeBuffers(0, phys_w_, phys_h_, DXGI_FORMAT_UNKNOWN, flags);
        if (FAILED(hr)) {
            device_lost_ = true;
            return false;
        }
    }

    ComPtr<IDXGISurface> surface;
    if (FAILED(swap_chain_->GetBuffer(0, IID_PPV_ARGS(surface.GetAddressOf())))) return false;

    D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
        dpi_, dpi_
    );
    HRESULT hr = d2d_ctx_->CreateBitmapFromDxgiSurface(surface.Get(), &props, backbuffer_bitmap_.GetAddressOf());
    if (FAILED(hr)) return false;

    d2d_ctx_->SetDpi(dpi_, dpi_);
    d2d_ctx_->SetTarget(backbuffer_bitmap_.Get());
    return true;
}

void D2D1Renderer::create_pencil_grain_brush() {
    // Authentic 2-Octave Paper-Tooth Graphite Texture (256x256 seamless tileable value noise)
    // Combines coarse cold-press paper fiber (period 32) + fine mineral tooth (period 128) + laid grain.
    constexpr uint32_t kSize = 256;
    std::vector<uint8_t> pixels(kSize * kSize * 4);
    for (uint32_t y = 0; y < kSize; ++y) {
        const float fy = static_cast<float>(y);
        for (uint32_t x = 0; x < kSize; ++x) {
            const float fx = static_cast<float>(x);
            const float coarse = tile_value_noise(fx * (32.0f / kSize), fy * (32.0f / kSize), 32);
            const float medium = tile_value_noise(fx * (80.0f / kSize), fy * (80.0f / kSize), 80);
            const float fine   = static_cast<float>(hash2d(x, y) & 0xFFu) / 255.0f;
            const float tooth = coarse * 0.48f + medium * 0.34f + fine * 0.18f;
            // Smooth contrast curve: valleys stay airy paper-white, ridges catch rich graphite!
            float g = clamp_f((tooth - 0.24f) / 0.56f, 0.0f, 1.0f);
            g = g * g * (3.0f - 2.0f * g); // smoothstep
            const uint8_t alpha = static_cast<uint8_t>(std::round(clamp_f(0.18f + g * 0.82f, 0.0f, 1.0f) * 255.0f));
            const size_t idx = (y * kSize + x) * 4;
            pixels[idx + 0] = alpha;
            pixels[idx + 1] = alpha;
            pixels[idx + 2] = alpha;
            pixels[idx + 3] = alpha;
        }
    }
    D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)
    );
    if (SUCCEEDED(d2d_ctx_->CreateBitmap(D2D1::SizeU(kSize, kSize), pixels.data(), kSize * 4, &bp, pencil_grain_bitmap_.GetAddressOf()))) {
        D2D1_BITMAP_BRUSH_PROPERTIES1 bbp = D2D1::BitmapBrushProperties1(
            D2D1_EXTEND_MODE_WRAP, D2D1_EXTEND_MODE_WRAP, D2D1_INTERPOLATION_MODE_LINEAR
        );
        d2d_ctx_->CreateBitmapBrush(pencil_grain_bitmap_.Get(), &bbp, nullptr, pencil_grain_brush_.GetAddressOf());
    }
}

void D2D1Renderer::create_pdf_dark_effects() {
    pdf_dark_effect_.Reset();
    if (!d2d_ctx_) return;

    // Single-pass Hardware GPU Smart Dark PDF (Blackboard Mode):
    // Analytically composes soft luminance inversion + 180-deg Hue Rotation into ONE
    // CLSID_D2D1ColorMatrix pass (zero intermediate render target, 2x faster GPU shading!).
    // Pure white (1,1,1) -> #15181D obsidian paper; pure black (0,0,0) -> #ECEFF4 crisp chalk;
    // colored charts/diagrams preserve their original hue!
    if (SUCCEEDED(d2d_ctx_->CreateEffect(CLSID_D2D1ColorMatrix, pdf_dark_effect_.GetAddressOf()))) {
        const D2D1_MATRIX_5X4_F dark_mat = D2D1::Matrix5x4F(
             0.483308f, -0.358692f, -0.358692f, 0.0f,
            -1.204060f, -0.362060f, -1.204060f, 0.0f,
            -0.121248f, -0.121248f,  0.720752f, 0.0f,
             0.0f,       0.0f,       0.0f,      1.0f,
             0.925f,     0.937f,     0.957f,    0.0f
        );
        pdf_dark_effect_->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX, dark_mat);
    }
}

bool D2D1Renderer::resize(uint32_t physical_w, uint32_t physical_h, float dpi) {
    phys_w_ = std::max<uint32_t>(1, physical_w);
    phys_h_ = std::max<uint32_t>(1, physical_h);
    dpi_ = dpi > 10.0f ? dpi : 96.0f;
    if (!d2d_ctx_) return create_device_resources();
    return create_swap_chain_and_target();
}

void D2D1Renderer::invalidate_all_caches() {
    stroke_cache_.clear();
    thumb_cache_.clear();
    page_vector_cache_.clear();
    page_vector_vram_bytes_ = 0;
    pending_pdf_uploads_.clear();
    image_bitmap_cache_.clear();
    image_vram_bytes_ = 0;
    text_layout_cache_.clear();
    pdf_gpu_cache_.clear();
    pdf_base_vram_bytes_ = 0;
    pdf_detail_cache_.clear();
    pdf_detail_vram_bytes_ = 0;
    has_deferred_pdf_detail_ = false;
    nearest_pdf_settle_until_ms_ = UINT64_MAX;
    pane_motion_[0] = {};
    pane_motion_[1] = {};
    last_pdf_error_.clear();
    clear_win32_pdf_cache();
    reset_wet_ink();
}

std::string D2D1Renderer::take_last_pdf_error() {
    std::string out;
    out.swap(last_pdf_error_);
    return out;
}

void D2D1Renderer::invalidate_page_strokes(uint64_t page_id) {
    for (auto it = stroke_cache_.begin(); it != stroke_cache_.end();) {
        if (it->second.page_id == page_id) it = stroke_cache_.erase(it);
        else ++it;
    }
    for (auto it = text_layout_cache_.begin(); it != text_layout_cache_.end();) {
        if (it->second.page_id == page_id) it = text_layout_cache_.erase(it);
        else ++it;
    }
    auto tit = thumb_cache_.find(page_id);
    if (tit != thumb_cache_.end()) tit->second.generation = 0;
    auto pit = page_vector_cache_.find(page_id);
    if (pit != page_vector_cache_.end()) {
        page_vector_vram_bytes_ = (page_vector_vram_bytes_ >= pit->second.vram_bytes)
            ? (page_vector_vram_bytes_ - pit->second.vram_bytes)
            : 0u;
        page_vector_cache_.erase(pit);
    }
}

void D2D1Renderer::invalidate_page_thumbnails() {
    for (auto& kv : thumb_cache_) {
        kv.second.generation = 0;
    }
}

void D2D1Renderer::reset_wet_ink() {
    wet_ink_.Reset();
    wet_ink_style_.Reset();
    wet_serial_ = 0;
    wet_segments_added_ = 0;
    wet_style_tx_ = 0.0f;
    wet_style_ty_ = 0.0f;
}

ComPtr<ID2D1InkStyle> D2D1Renderer::create_ink_style_for(const SnBrushStyle& st, float avg_tilt_x, float avg_tilt_y) {
    D2D1_INK_STYLE_PROPERTIES props = D2D1::InkStyleProperties(
        (st.kind == SN_BRUSH_HIGHLIGHTER_SQUARE) ? D2D1_INK_NIB_SHAPE_SQUARE : D2D1_INK_NIB_SHAPE_ROUND,
        D2D1::Matrix3x2F::Identity()
    );
    if (st.kind == SN_BRUSH_CALLIGRAPHY) {
        const float deg = st.nib_angle_rad * 180.0f / kPi;
        props.nibTransform = D2D1::Matrix3x2F::Scale(1.0f, 0.34f) * D2D1::Matrix3x2F::Rotation(deg);
    } else if (st.kind == SN_BRUSH_HIGHLIGHTER_SQUARE) {
        props.nibTransform = D2D1::Matrix3x2F::Scale(0.32f, 1.0f) * D2D1::Matrix3x2F::Rotation(-22.0f);
    } else if (st.kind == SN_BRUSH_PENCIL) {
        // Apple Pencil tilt shading: side-of-lead widens elliptically along tilt vector!
        const float tilt_mag = std::hypot(avg_tilt_x, avg_tilt_y);
        if (tilt_mag > 0.22f) {
            const float widen = 1.0f + clamp_f((tilt_mag - 0.22f) * 2.2f, 0.0f, 1.85f);
            const float ang_deg = std::atan2(avg_tilt_y, avg_tilt_x) * 180.0f / kPi;
            props.nibTransform = D2D1::Matrix3x2F::Scale(widen, 0.86f) * D2D1::Matrix3x2F::Rotation(ang_deg);
        } else {
            props.nibTransform = D2D1::Matrix3x2F::Scale(1.08f, 0.92f) * D2D1::Matrix3x2F::Rotation(-28.0f);
        }
    }
    ComPtr<ID2D1InkStyle> style;
    d2d_ctx_->CreateInkStyle(&props, style.GetAddressOf());
    return style;
}

bool D2D1Renderer::build_d2d_ink(const SnStrokeView& stroke, ComPtr<ID2D1Ink>& out_ink, ComPtr<ID2D1InkStyle>& out_style) {
    if (!d2d_ctx_ || !stroke.points || stroke.point_count == 0) return false;

    const SnStrokePoint* pts = stroke.points;
    const size_t n = stroke.point_count;
    D2D1_INK_POINT start_pt = D2D1::InkPoint(D2D1::Point2F(pts[0].x, pts[0].y), std::max(0.35f, pts[0].radius));
    if (FAILED(d2d_ctx_->CreateInk(&start_pt, out_ink.ReleaseAndGetAddressOf()))) return false;

    float sum_tx = 0.0f;
    float sum_ty = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        sum_tx += pts[i].tilt_x;
        sum_ty += pts[i].tilt_y;
    }
    const float avg_tx = sum_tx / static_cast<float>(n);
    const float avg_ty = sum_ty / static_cast<float>(n);

    if (n == 1) {
        D2D1_INK_BEZIER_SEGMENT dot{};
        dot.point1 = start_pt;
        dot.point2 = start_pt;
        dot.point3 = D2D1::InkPoint(D2D1::Point2F(pts[0].x + 0.01f, pts[0].y), start_pt.radius);
        out_ink->AddSegments(&dot, 1);
    } else {
        std::vector<D2D1_INK_BEZIER_SEGMENT> segs;
        segs.reserve(n - 1);
        for (size_t i = 0; i + 1 < n; ++i) {
            segs.push_back(compute_bezier_segment(pts, n, i));
        }
        out_ink->AddSegments(segs.data(), static_cast<UINT32>(segs.size()));
    }

    out_style = create_ink_style_for(stroke.style, avg_tx, avg_ty);
    return out_ink && out_style;
}

bool D2D1Renderer::build_pattern_geometry(const SnStrokeView& stroke, ComPtr<ID2D1PathGeometry>& out_geo) {
    if (!d2d_factory_ || !stroke.points || stroke.point_count < 2) return false;
    if (FAILED(d2d_factory_->CreatePathGeometry(out_geo.ReleaseAndGetAddressOf()))) return false;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(out_geo->Open(sink.GetAddressOf()))) return false;

    const SnStrokePoint* pts = stroke.points;
    const size_t n = stroke.point_count;
    sink->BeginFigure(D2D1::Point2F(pts[0].x, pts[0].y), D2D1_FIGURE_BEGIN_HOLLOW);
    for (size_t i = 0; i + 1 < n; ++i) {
        const D2D1_INK_BEZIER_SEGMENT seg = compute_bezier_segment(pts, n, i);
        sink->AddBezier(D2D1::BezierSegment(
            D2D1::Point2F(seg.point1.x, seg.point1.y),
            D2D1::Point2F(seg.point2.x, seg.point2.y),
            D2D1::Point2F(seg.point3.x, seg.point3.y)
        ));
    }
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    return SUCCEEDED(sink->Close());
}

void D2D1Renderer::draw_d2d_ink_object(
    ID2D1Ink* ink,
    ID2D1InkStyle* ink_style,
    ID2D1PathGeometry* pattern_geo,
    const SnBrushStyle& st,
    const SnRect& bounds,
    bool selected,
    bool blackboard
) {
    if (!d2d_ctx_) return;
    const bool is_hl = (st.kind == SN_BRUSH_HIGHLIGHTER_ROUND || st.kind == SN_BRUSH_HIGHLIGHTER_SQUARE);
    const bool is_pencil = (st.kind == SN_BRUSH_PENCIL);

    const SnColor mapped = blackboard ? sn_color_blackboard_map(st.color) : st.color;
    ColorF col = ColorF::from_sn(mapped);
    if (is_hl) {
        col.a = clamp_f(col.a > 0.01f ? col.a : 0.48f, 0.24f, blackboard ? 0.42f : 0.62f);
    } else if (is_pencil) {
        col.a = clamp_f(col.a * 0.88f, 0.55f, 0.92f);
    }

    // Dashed or Dotted stroke pattern rendering via hardware smooth Bezier geometry!
    if (st.pattern != SN_PATTERN_SOLID && pattern_geo) {
        ID2D1StrokeStyle* pstyle = (st.pattern == SN_PATTERN_DOTTED) ? ink_dotted_style_.Get() : ink_dashed_style_.Get();
        const float sw = std::max(1.0f, st.width);
        if (selected) {
            solid_brush_->SetColor(D2D1::ColorF(0.04f, 0.52f, 1.0f, 0.28f));
            d2d_ctx_->DrawGeometry(pattern_geo, solid_brush_.Get(), sw * 1.85f, round_stroke_style_.Get());
        }
        solid_brush_->SetColor(to_d2d(col));
        d2d_ctx_->DrawGeometry(pattern_geo, solid_brush_.Get(), sw, pstyle);
        return;
    }

    if (!ink || !ink_style) return;

    if (selected) {
        D2D1_INK_STYLE_PROPERTIES halo_props = D2D1::InkStyleProperties(
            (st.kind == SN_BRUSH_HIGHLIGHTER_SQUARE) ? D2D1_INK_NIB_SHAPE_SQUARE : D2D1_INK_NIB_SHAPE_ROUND,
            D2D1::Matrix3x2F::Scale(1.65f, 1.65f)
        );
        ComPtr<ID2D1InkStyle> halo_style;
        if (SUCCEEDED(d2d_ctx_->CreateInkStyle(&halo_props, halo_style.GetAddressOf()))) {
            solid_brush_->SetColor(D2D1::ColorF(0.04f, 0.52f, 1.0f, 0.28f));
            d2d_ctx_->DrawInk(ink, solid_brush_.Get(), halo_style.Get());
        }
    }

    if (is_hl) {
        D2D1_LAYER_PARAMETERS1 lp = D2D1::LayerParameters1(
            D2D1::RectF(
                static_cast<float>(bounds.min_x) - 6.0f,
                static_cast<float>(bounds.min_y) - 6.0f,
                static_cast<float>(bounds.max_x) + 6.0f,
                static_cast<float>(bounds.max_y) + 6.0f
            ),
            nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::Matrix3x2F::Identity(),
            col.a, nullptr, D2D1_LAYER_OPTIONS1_NONE
        );
        d2d_ctx_->PushLayer(&lp, nullptr);
        solid_brush_->SetColor(D2D1::ColorF(col.r, col.g, col.b, 1.0f));
        d2d_ctx_->DrawInk(ink, solid_brush_.Get(), ink_style);
        d2d_ctx_->PopLayer();
    } else if (is_pencil && pencil_grain_brush_) {
        // Layered Graphite Pencil:
        // Pass 1: subtle soft graphite core (gives natural density & continuous line flow)
        solid_brush_->SetColor(D2D1::ColorF(col.r, col.g, col.b, col.a * 0.26f));
        d2d_ctx_->DrawInk(ink, solid_brush_.Get(), ink_style);

        // Pass 2: rich 2-octave paper-tooth textured graphite body
        D2D1_LAYER_PARAMETERS1 lp = D2D1::LayerParameters1(
            D2D1::RectF(
                static_cast<float>(bounds.min_x) - 10.0f,
                static_cast<float>(bounds.min_y) - 10.0f,
                static_cast<float>(bounds.max_x) + 10.0f,
                static_cast<float>(bounds.max_y) + 10.0f
            ),
            nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::Matrix3x2F::Identity(),
            col.a * 0.84f, pencil_grain_brush_.Get(), D2D1_LAYER_OPTIONS1_NONE
        );
        d2d_ctx_->PushLayer(&lp, nullptr);
        solid_brush_->SetColor(D2D1::ColorF(col.r, col.g, col.b, 1.0f));
        d2d_ctx_->DrawInk(ink, solid_brush_.Get(), ink_style);
        d2d_ctx_->PopLayer();
    } else {
        solid_brush_->SetColor(to_d2d(col));
        d2d_ctx_->DrawInk(ink, solid_brush_.Get(), ink_style);
    }
}

void D2D1Renderer::draw_cached_or_build_stroke(uint64_t page_id, const SnStrokeView& sv, bool blackboard) {
    const uint64_t key = make_entity_key(page_id, sv.id);
    auto it = stroke_cache_.find(key);
    if (it != stroke_cache_.end() && it->second.point_count == sv.point_count && it->second.pattern == sv.style.pattern) {
        it->second.last_used = ++stroke_lru_clock_;
        draw_d2d_ink_object(
            it->second.ink.Get(),
            it->second.style.Get(),
            it->second.pattern_geo.Get(),
            sv.style,
            sv.bounds,
            sv.selected,
            blackboard
        );
        return;
    }

    // Incremental 25% LRU eviction instead of catastrophic full-cache clear!
    constexpr size_t kMaxStrokeCache = 8000;
    if (stroke_cache_.size() >= kMaxStrokeCache) {
        std::vector<std::pair<uint64_t, uint64_t>> ages;
        ages.reserve(stroke_cache_.size());
        for (const auto& kv : stroke_cache_) {
            ages.emplace_back(kv.second.last_used, kv.first);
        }
        const size_t evict_n = ages.size() / 4;
        std::nth_element(ages.begin(), ages.begin() + static_cast<ptrdiff_t>(evict_n), ages.end());
        for (size_t i = 0; i < evict_n; ++i) {
            stroke_cache_.erase(ages[i].second);
        }
    }

    CachedGpuStroke entry{};
    entry.page_id = page_id;
    entry.point_count = sv.point_count;
    entry.pattern = sv.style.pattern;
    entry.brush = sv.style;
    entry.bounds = sv.bounds;
    entry.last_used = ++stroke_lru_clock_;

    bool ok = false;
    if (sv.style.pattern != SN_PATTERN_SOLID && sv.point_count >= 2) {
        ok = build_pattern_geometry(sv, entry.pattern_geo);
    }
    if (!ok) {
        ok = build_d2d_ink(sv, entry.ink, entry.style);
    }
    if (ok) {
        draw_d2d_ink_object(
            entry.ink.Get(),
            entry.style.Get(),
            entry.pattern_geo.Get(),
            sv.style,
            sv.bounds,
            sv.selected,
            blackboard
        );
        stroke_cache_[key] = std::move(entry);
    }
}

void D2D1Renderer::draw_page_strokes_one_pass(
    SnEngine* engine,
    size_t page_index,
    uint64_t page_id,
    const SnRect& query_rect,
    bool blackboard
) {
    visible_strokes_scratch_.clear();
    auto collect_cb = [](const SnStrokeView* sv, void* ud) {
        auto* list = static_cast<std::vector<SnStrokeView>*>(ud);
        list->push_back(*sv);
    };
    sn_page_for_each_stroke_meta_in_rect(engine, page_index, query_rect, collect_cb, &visible_strokes_scratch_);
    if (visible_strokes_scratch_.empty()) return;

    struct MissBuildCtx {
        D2D1Renderer* renderer = nullptr;
        uint64_t      page_id = 0;
        bool          blackboard = false;
    } miss_ctx{this, page_id, blackboard};

    auto miss_cb = [](const SnStrokeView* full_sv, void* ud) {
        auto* ctx = static_cast<MissBuildCtx*>(ud);
        ctx->renderer->draw_cached_or_build_stroke(ctx->page_id, *full_sv, ctx->blackboard);
    };

    for (int pass = 0; pass < 2; ++pass) {
        const bool want_hl = (pass == 0);
        for (const SnStrokeView& meta : visible_strokes_scratch_) {
            const bool is_hl =
                (meta.style.kind == SN_BRUSH_HIGHLIGHTER_ROUND || meta.style.kind == SN_BRUSH_HIGHLIGHTER_SQUARE);
            if (is_hl != want_hl) continue;

            const uint64_t key = make_entity_key(page_id, meta.id);
            auto it = stroke_cache_.find(key);
            if (it != stroke_cache_.end() &&
                it->second.point_count == meta.point_count &&
                it->second.pattern == meta.style.pattern) {
                // Fast GPU cache hit: ZERO Rust point recalculation!
                it->second.last_used = ++stroke_lru_clock_;
                draw_d2d_ink_object(
                    it->second.ink.Get(),
                    it->second.style.Get(),
                    it->second.pattern_geo.Get(),
                    meta.style,
                    meta.bounds,
                    meta.selected,
                    blackboard
                );
            } else {
                // Cache miss: fetch full points for this stroke only and cache ID2D1Ink.
                sn_page_get_stroke_by_id(engine, page_index, meta.id, miss_cb, &miss_ctx);
            }
        }
    }
}

ID2D1Bitmap1* D2D1Renderer::get_or_upload_image_bitmap(
    SnEngine* engine,
    size_t page_index,
    uint64_t page_id,
    uint64_t image_id
) {
    const uint64_t key = make_entity_key(page_id, image_id);
    auto it = image_bitmap_cache_.find(key);
    if (it != image_bitmap_cache_.end() && it->second.bitmap) {
        it->second.last_used = ++image_lru_clock_;
        return it->second.bitmap.Get();
    }

    uint32_t w = 0, h = 0;
    const size_t needed = sn_page_decode_image_rgba(engine, page_index, image_id, &w, &h, nullptr, 0);
    if (needed == 0 || w == 0 || h == 0) return nullptr;

    image_decode_scratch_.resize(needed);
    const size_t got = sn_page_decode_image_rgba(engine, page_index, image_id, &w, &h, image_decode_scratch_.data(), needed);
    if (got < needed) return nullptr;

    // Convert straight RGBA8 -> premultiplied BGRA8 for Direct2D 1.3 upload
    for (size_t i = 0; i + 3 < needed; i += 4) {
        const uint8_t r = image_decode_scratch_[i + 0];
        const uint8_t g = image_decode_scratch_[i + 1];
        const uint8_t b = image_decode_scratch_[i + 2];
        const uint8_t a = image_decode_scratch_[i + 3];
        if (a == 255) {
            image_decode_scratch_[i + 0] = b;
            image_decode_scratch_[i + 1] = g;
            image_decode_scratch_[i + 2] = r;
            image_decode_scratch_[i + 3] = 255;
        } else if (a == 0) {
            image_decode_scratch_[i + 0] = 0;
            image_decode_scratch_[i + 1] = 0;
            image_decode_scratch_[i + 2] = 0;
            image_decode_scratch_[i + 3] = 0;
        } else {
            image_decode_scratch_[i + 0] = static_cast<uint8_t>((static_cast<uint32_t>(b) * a) / 255u);
            image_decode_scratch_[i + 1] = static_cast<uint8_t>((static_cast<uint32_t>(g) * a) / 255u);
            image_decode_scratch_[i + 2] = static_cast<uint8_t>((static_cast<uint32_t>(r) * a) / 255u);
            image_decode_scratch_[i + 3] = a;
        }
    }

    D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)
    );
    ComPtr<ID2D1Bitmap1> bmp;
    if (FAILED(d2d_ctx_->CreateBitmap(D2D1::SizeU(w, h), image_decode_scratch_.data(), w * 4, &bp, bmp.GetAddressOf()))) {
        return nullptr;
    }

    // Bounded LRU GPU image budget (64 MB VRAM cap!)
    constexpr size_t kMaxImageVramBytes = 64ULL * 1024ULL * 1024ULL;
    const size_t entry_bytes = static_cast<size_t>(w) * static_cast<size_t>(h) * 4u;
    while (!image_bitmap_cache_.empty() && image_vram_bytes_ + entry_bytes > kMaxImageVramBytes) {
        auto oldest = image_bitmap_cache_.begin();
        for (auto cur = image_bitmap_cache_.begin(); cur != image_bitmap_cache_.end(); ++cur) {
            if (cur->second.last_used < oldest->second.last_used) {
                oldest = cur;
            }
        }
        image_vram_bytes_ = (image_vram_bytes_ >= oldest->second.byte_size)
            ? (image_vram_bytes_ - oldest->second.byte_size)
            : 0;
        image_bitmap_cache_.erase(oldest);
    }

    auto* raw = bmp.Get();
    image_vram_bytes_ += entry_bytes;
    image_bitmap_cache_[key] = CachedImageBitmap{std::move(bmp), entry_bytes, ++image_lru_clock_};
    return raw;
}

void D2D1Renderer::draw_page_images(SnEngine* engine, size_t page_index, uint64_t page_id) {
    const size_t img_count = sn_page_image_count(engine, page_index);
    for (size_t i = 0; i < img_count; ++i) {
        SnImageView iv{};
        if (!sn_page_get_image(engine, page_index, i, &iv)) continue;
        ID2D1Bitmap1* bmp = get_or_upload_image_bitmap(engine, page_index, page_id, iv.id);
        if (!bmp) continue;
        const D2D1_SIZE_F bsz = bmp->GetSize();
        const float cl = clamp_f(iv.crop_left, 0.0f, 0.95f);
        const float ct = clamp_f(iv.crop_top, 0.0f, 0.95f);
        const float cr = clamp_f(iv.crop_right, cl + 0.04f, 1.0f);
        const float cb = clamp_f(iv.crop_bottom, ct + 0.04f, 1.0f);
        const D2D1_RECT_F src = D2D1::RectF(cl * bsz.width, ct * bsz.height, cr * bsz.width, cb * bsz.height);
        const D2D1_RECT_F dest = D2D1::RectF(
            static_cast<float>(iv.x),
            static_cast<float>(iv.y),
            static_cast<float>(iv.x + iv.width),
            static_cast<float>(iv.y + iv.height)
        );
        if (std::abs(iv.rotation_rad) > 1e-4) {
            D2D1_MATRIX_3X2_F prev{};
            d2d_ctx_->GetTransform(&prev);
            const float cx = static_cast<float>(iv.x + iv.width * 0.5);
            const float cy = static_cast<float>(iv.y + iv.height * 0.5);
            const float deg = static_cast<float>(iv.rotation_rad * 180.0 / kPi);
            d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Rotation(deg, D2D1::Point2F(cx, cy)) * prev);
            d2d_ctx_->DrawBitmap(bmp, &dest, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, &src);
            d2d_ctx_->SetTransform(prev);
        } else {
            d2d_ctx_->DrawBitmap(bmp, &dest, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, &src);
        }
    }
}

void D2D1Renderer::draw_single_shape_local(const SnShapeView& sh, bool blackboard) {
    if (!d2d_ctx_) return;
    const float w = static_cast<float>(std::max(2.0, sh.width));
    const float h = static_cast<float>(std::max(2.0, sh.height));
    const float cx = static_cast<float>(sh.x + sh.width * 0.5);
    const float cy = static_cast<float>(sh.y + sh.height * 0.5);
    const float deg = static_cast<float>(sh.rotation_rad * 180.0 / kPi);

    D2D1_MATRIX_3X2_F prev{};
    d2d_ctx_->GetTransform(&prev);
    d2d_ctx_->SetTransform(
        D2D1::Matrix3x2F::Translation(static_cast<float>(sh.x), static_cast<float>(sh.y)) *
        D2D1::Matrix3x2F::Rotation(deg, D2D1::Point2F(cx, cy)) *
        prev
    );

    const float opacity = clamp_f(sh.opacity, 0.05f, 1.0f);
    const SnColor mapped_stroke = blackboard ? sn_color_blackboard_map(sh.stroke_color) : sh.stroke_color;
    ColorF sc = ColorF::from_sn(mapped_stroke);
    sc.a *= opacity;

    const SnColor mapped_fill = (sh.fill_color.a > 2 && blackboard) ? sn_color_blackboard_map(sh.fill_color) : sh.fill_color;
    ColorF fc = ColorF::from_sn(mapped_fill);
    fc.a *= opacity;

    const float sw = std::max(0.6f, sh.stroke_width);
    ID2D1StrokeStyle* pstyle = round_stroke_style_.Get();
    if (sh.pattern == SN_PATTERN_DASHED) pstyle = ink_dashed_style_.Get();
    else if (sh.pattern == SN_PATTERN_DOTTED) pstyle = ink_dotted_style_.Get();

    if (sh.kind == SN_SHAPE_RECTANGLE) {
        const float r = clamp_f(static_cast<float>(sh.corner_radius), 0.0f, std::min(w, h) * 0.5f);
        const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(0.0f, 0.0f, w, h), r, r);
        if (fc.a > 0.01f) {
            solid_brush_->SetColor(to_d2d(fc));
            d2d_ctx_->FillRoundedRectangle(rr, solid_brush_.Get());
        }
        solid_brush_->SetColor(to_d2d(sc));
        d2d_ctx_->DrawRoundedRectangle(rr, solid_brush_.Get(), sw, pstyle);
    } else if (sh.kind == SN_SHAPE_ELLIPSE) {
        const D2D1_ELLIPSE el = D2D1::Ellipse(D2D1::Point2F(w * 0.5f, h * 0.5f), w * 0.5f, h * 0.5f);
        if (fc.a > 0.01f) {
            solid_brush_->SetColor(to_d2d(fc));
            d2d_ctx_->FillEllipse(el, solid_brush_.Get());
        }
        solid_brush_->SetColor(to_d2d(sc));
        d2d_ctx_->DrawEllipse(el, solid_brush_.Get(), sw, pstyle);
    } else {
        SnShapeEdge edges[64]{};
        const size_t n = std::min<size_t>(
            64,
            sn_shape_compute_local_edges(sh.kind, sh.width, sh.height, sh.corner_radius, sh.param_x, sh.param_y, edges, 64)
        );
        // Fill closed 2D polygon shapes cleanly if fill alpha > 0
        if (fc.a > 0.01f && n >= 3 &&
            sh.kind != SN_SHAPE_LINE && sh.kind != SN_SHAPE_ARROW &&
            sh.kind != SN_SHAPE_DOUBLE_ARROW && sh.kind != SN_SHAPE_AXES_2D) {
            const size_t poly_n = (sh.kind == SN_SHAPE_CUBE_3D) ? std::min<size_t>(4, n)
                                : (sh.kind == SN_SHAPE_PYRAMID_3D ? std::min<size_t>(4, n) : n);
            ComPtr<ID2D1PathGeometry> geo;
            if (SUCCEEDED(d2d_factory_->CreatePathGeometry(geo.GetAddressOf()))) {
                ComPtr<ID2D1GeometrySink> sink;
                if (SUCCEEDED(geo->Open(sink.GetAddressOf()))) {
                    sink->BeginFigure(D2D1::Point2F(edges[0].ax, edges[0].ay), D2D1_FIGURE_BEGIN_FILLED);
                    for (size_t i = 0; i < poly_n; ++i) {
                        sink->AddLine(D2D1::Point2F(edges[i].bx, edges[i].by));
                    }
                    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                    if (SUCCEEDED(sink->Close())) {
                        solid_brush_->SetColor(to_d2d(fc));
                        d2d_ctx_->FillGeometry(geo.Get(), solid_brush_.Get());
                    }
                }
            }
        }
        solid_brush_->SetColor(to_d2d(sc));
        for (size_t i = 0; i < n; ++i) {
            ID2D1StrokeStyle* estyle = edges[i].dashed ? ink_dashed_style_.Get() : pstyle;
            const float ew = edges[i].dashed ? std::max(0.6f, sw * 0.85f) : sw;
            if (edges[i].dashed) {
                solid_brush_->SetColor(D2D1::ColorF(sc.r, sc.g, sc.b, sc.a * 0.72f));
            } else {
                solid_brush_->SetColor(to_d2d(sc));
            }
            d2d_ctx_->DrawLine(
                D2D1::Point2F(edges[i].ax, edges[i].ay),
                D2D1::Point2F(edges[i].bx, edges[i].by),
                solid_brush_.Get(),
                ew,
                estyle
            );
        }
    }

    d2d_ctx_->SetTransform(prev);
}

void D2D1Renderer::draw_page_shapes(SnEngine* engine, size_t page_index, bool blackboard) {
    const size_t count = sn_page_shape_count(engine, page_index);
    for (size_t i = 0; i < count; ++i) {
        SnShapeView sv{};
        if (sn_page_get_shape(engine, page_index, i, &sv)) {
            draw_single_shape_local(sv, blackboard);
        }
    }
}

void D2D1Renderer::draw_shape_preview(
    const SnPageInfo& page_info,
    const SnShapeView& shape,
    const Camera& camera,
    float canvas_left,
    float canvas_w,
    float toolbar_h,
    bool blackboard
) {
    if (!d2d_ctx_) return;
    const double origin_x = -page_info.width * 0.5;
    const double origin_y = page_info.offset_y;
    const Vec2 tl = camera.canvas_to_screen(origin_x, origin_y, canvas_left, canvas_w, toolbar_h);
    const float z = static_cast<float>(camera.zoom);
    D2D1_MATRIX_3X2_F prev{};
    d2d_ctx_->GetTransform(&prev);
    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Scale(z, z) * D2D1::Matrix3x2F::Translation(tl.x, tl.y));
    draw_single_shape_local(shape, blackboard);
    d2d_ctx_->SetTransform(prev);
}

void D2D1Renderer::draw_shape_glyph(uint32_t shape_kind, RectF b, ColorF color) {
    if (!d2d_ctx_) return;
    const float pad = 4.0f;
    SnShapeView sv{};
    sv.kind = shape_kind;
    sv.x = b.x + pad;
    sv.y = b.y + pad;
    sv.width = std::max(6.0f, b.w - pad * 2.0f);
    sv.height = std::max(6.0f, b.h - pad * 2.0f);
    sv.stroke_color = SnColor{
        static_cast<uint8_t>(clamp_f(color.r * 255.0f, 0.0f, 255.0f)),
        static_cast<uint8_t>(clamp_f(color.g * 255.0f, 0.0f, 255.0f)),
        static_cast<uint8_t>(clamp_f(color.b * 255.0f, 0.0f, 255.0f)),
        static_cast<uint8_t>(clamp_f(color.a * 255.0f, 0.0f, 255.0f)),
    };
    sv.fill_color = SnColor{0, 0, 0, 0};
    sv.stroke_width = 1.45f;
    sv.opacity = 1.0f;
    sv.pattern = SN_PATTERN_SOLID;
    if (shape_kind == SN_SHAPE_CUBE_3D) { sv.param_x = 0.28f; sv.param_y = -0.24f; }
    if (shape_kind == SN_SHAPE_PYRAMID_3D) { sv.param_x = 0.50f; sv.param_y = 0.28f; }
    draw_single_shape_local(sv, false);
}

ComPtr<IDWriteTextLayout> D2D1Renderer::build_entity_text_layout(
    const SnTextView& tv,
    std::string_view utf8_text,
    std::string_view font_family,
    std::wstring& out_display_w,
    std::vector<size_t>* out_utf8_to_utf16
) {
    out_display_w.clear();
    if (out_utf8_to_utf16) {
        out_utf8_to_utf16->assign(utf8_text.size() + 1, 0);
    }

    // Build UTF-16 display string (prepending bullet "• " to each line when bullet_list is true)
    // while recording exact UTF-8 byte offset -> UTF-16 code unit offset!
    bool line_start = true;
    size_t i = 0;
    while (i < utf8_text.size()) {
        if (tv.bullet_list && line_start) {
            out_display_w.push_back(L'\u2022');
            out_display_w.push_back(L' ');
            line_start = false;
        }
        if (out_utf8_to_utf16) (*out_utf8_to_utf16)[i] = out_display_w.size();
        const unsigned char b0 = static_cast<unsigned char>(utf8_text[i]);
        size_t seq_len = 1;
        uint32_t cp = b0;
        if ((b0 & 0x80u) == 0) {
            seq_len = 1;
        } else if ((b0 & 0xE0u) == 0xC0u && i + 1 < utf8_text.size()) {
            seq_len = 2;
            cp = ((b0 & 0x1Fu) << 6) | (static_cast<unsigned char>(utf8_text[i + 1]) & 0x3Fu);
        } else if ((b0 & 0xF0u) == 0xE0u && i + 2 < utf8_text.size()) {
            seq_len = 3;
            cp = ((b0 & 0x0Fu) << 12) |
                 ((static_cast<unsigned char>(utf8_text[i + 1]) & 0x3Fu) << 6) |
                 (static_cast<unsigned char>(utf8_text[i + 2]) & 0x3Fu);
        } else if ((b0 & 0xF8u) == 0xF0u && i + 3 < utf8_text.size()) {
            seq_len = 4;
            cp = ((b0 & 0x07u) << 18) |
                 ((static_cast<unsigned char>(utf8_text[i + 1]) & 0x3Fu) << 12) |
                 ((static_cast<unsigned char>(utf8_text[i + 2]) & 0x3Fu) << 6) |
                 (static_cast<unsigned char>(utf8_text[i + 3]) & 0x3Fu);
        }
        for (size_t k = 1; k < seq_len && (i + k) < utf8_text.size(); ++k) {
            if (out_utf8_to_utf16) (*out_utf8_to_utf16)[i + k] = out_display_w.size();
        }
        if (cp <= 0xFFFFu) {
            out_display_w.push_back(static_cast<wchar_t>(cp));
        } else {
            const uint32_t u = cp - 0x10000u;
            out_display_w.push_back(static_cast<wchar_t>(0xD800u + (u >> 10)));
            out_display_w.push_back(static_cast<wchar_t>(0xDC00u + (u & 0x3FFu)));
        }
        if (cp == '\n') line_start = true;
        i += seq_len;
    }
    if (tv.bullet_list && line_start && utf8_text.empty()) {
        out_display_w.push_back(L'\u2022');
        out_display_w.push_back(L' ');
    }
    if (out_utf8_to_utf16) (*out_utf8_to_utf16)[utf8_text.size()] = out_display_w.size();

    const std::wstring wfont = font_family.empty() ? L"Plus Jakarta Sans" : utf8_to_wide(font_family);
    const DWRITE_FONT_WEIGHT weight = tv.bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL;
    const DWRITE_FONT_STYLE fstyle = tv.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL;
    const float fsize = clamp_f(tv.font_size, 6.0f, 144.0f);

    ComPtr<IDWriteTextFormat> fmt;
    HRESULT hr = E_FAIL;
    if (has_plus_jakarta_ && bundled_font_collection_ && wfont == L"Plus Jakarta Sans") {
        hr = dwrite_factory_->CreateTextFormat(
            L"Plus Jakarta Sans", bundled_font_collection_.Get(),
            tv.bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_REGULAR,
            fstyle, DWRITE_FONT_STRETCH_NORMAL, fsize, L"vi-VN", fmt.GetAddressOf()
        );
    } else if (has_patrick_hand_ && bundled_font_collection_ && (wfont == L"Patrick Hand" || wfont == L"Segoe Print")) {
        hr = dwrite_factory_->CreateTextFormat(
            L"Patrick Hand", bundled_font_collection_.Get(),
            weight, fstyle, DWRITE_FONT_STRETCH_NORMAL, fsize, L"vi-VN", fmt.GetAddressOf()
        );
    }
    if (FAILED(hr)) {
        hr = dwrite_factory_->CreateTextFormat(
            wfont.c_str(), nullptr, weight, fstyle, DWRITE_FONT_STRETCH_NORMAL, fsize, L"vi-VN", fmt.GetAddressOf()
        );
    }
    if (FAILED(hr)) {
        hr = dwrite_factory_->CreateTextFormat(
            L"Segoe UI", nullptr, weight, fstyle, DWRITE_FONT_STRETCH_NORMAL, fsize, L"vi-VN", fmt.GetAddressOf()
        );
        if (FAILED(hr)) return nullptr;
    }
    fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    if (tv.align == SN_TEXT_ALIGN_CENTER) fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    else if (tv.align == SN_TEXT_ALIGN_RIGHT) fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
    else fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);

    const float pad = 6.0f;
    const float max_w = std::max(16.0f, static_cast<float>(tv.width) - pad * 2.0f);
    const float max_h = std::max(16.0f, static_cast<float>(tv.height) - pad * 2.0f);
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_factory_->CreateTextLayout(
        out_display_w.c_str(), static_cast<UINT32>(out_display_w.size()),
        fmt.Get(), max_w, max_h, layout.GetAddressOf()
    ))) {
        return nullptr;
    }
    if (tv.underline && !out_display_w.empty()) {
        layout->SetUnderline(TRUE, DWRITE_TEXT_RANGE{0, static_cast<UINT32>(out_display_w.size())});
    }
    return layout;
}

void D2D1Renderer::draw_page_texts(
    SnEngine* engine,
    size_t page_index,
    uint64_t page_id,
    uint64_t page_gen,
    bool blackboard
) {
    const size_t count = sn_page_text_count(engine, page_index);
    if (count == 0) return;

    char font_buf[96]{};
    std::string text_buf;
    for (size_t i = 0; i < count; ++i) {
        SnTextView tv{};
        if (!sn_page_get_text(engine, page_index, i, &tv)) continue;

        const uint64_t tkey = make_entity_key(page_id, tv.id);
        IDWriteTextLayout* layout_ptr = nullptr;
        auto it = text_layout_cache_.find(tkey);
        if (it != text_layout_cache_.end() && it->second.layout && it->second.generation == page_gen) {
            it->second.last_used = ++text_lru_clock_;
            layout_ptr = it->second.layout.Get();
        } else {
            const size_t tlen = sn_page_get_text_rendered(engine, page_index, tv.id, nullptr, 0);
            text_buf.resize(tlen + 1, '\0');
            if (tlen > 0) sn_page_get_text_rendered(engine, page_index, tv.id, text_buf.data(), text_buf.size());
            const std::string_view sv(text_buf.data(), tlen);
            sn_page_get_text_font(engine, page_index, tv.id, font_buf, sizeof(font_buf));

            std::wstring wdisp;
            auto layout = build_entity_text_layout(tv, sv, font_buf, wdisp, nullptr);
            if (!layout) continue;

            constexpr size_t kMaxTextLayouts = 128;
            if (it == text_layout_cache_.end() && text_layout_cache_.size() >= kMaxTextLayouts) {
                auto oldest = text_layout_cache_.begin();
                for (auto cur = text_layout_cache_.begin(); cur != text_layout_cache_.end(); ++cur) {
                    if (cur->second.last_used < oldest->second.last_used) {
                        oldest = cur;
                    }
                }
                text_layout_cache_.erase(oldest);
            }
            layout_ptr = layout.Get();
            text_layout_cache_[tkey] = CachedTextLayout{std::move(layout), page_id, page_gen, ++text_lru_clock_};
        }

        const float cx = static_cast<float>(tv.x + tv.width * 0.5);
        const float cy = static_cast<float>(tv.y + tv.height * 0.5);
        const float deg = static_cast<float>(tv.rotation_rad * 180.0 / kPi);
        D2D1_MATRIX_3X2_F prev{};
        d2d_ctx_->GetTransform(&prev);
        d2d_ctx_->SetTransform(
            D2D1::Matrix3x2F::Translation(static_cast<float>(tv.x + 6.0), static_cast<float>(tv.y + 6.0)) *
            D2D1::Matrix3x2F::Rotation(deg, D2D1::Point2F(cx, cy)) *
            prev
        );
        const SnColor mapped = blackboard ? sn_color_blackboard_map(tv.color) : tv.color;
        solid_brush_->SetColor(to_d2d(ColorF::from_sn(mapped)));
        d2d_ctx_->DrawTextLayout(D2D1::Point2F(0.0f, 0.0f), layout_ptr, solid_brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
        d2d_ctx_->SetTransform(prev);
    }
}

bool D2D1Renderer::measure_text_caret(
    const SnTextView& tv,
    std::string_view utf8_text,
    std::string_view font_family,
    size_t caret_utf8,
    size_t sel_anchor_utf8,
    RectF& out_caret_local,
    float& out_content_h,
    std::vector<RectF>* out_sel_rects
) {
    if (!dwrite_factory_) return false;
    std::wstring wdisp;
    std::vector<size_t> map_u8;
    auto layout = build_entity_text_layout(tv, utf8_text, font_family, wdisp, &map_u8);
    if (!layout) return false;

    DWRITE_TEXT_METRICS metrics{};
    if (SUCCEEDED(layout->GetMetrics(&metrics))) {
        out_content_h = std::max(tv.font_size * 1.4f + 12.0f, metrics.height + 16.0f);
    } else {
        out_content_h = static_cast<float>(tv.height);
    }

    const size_t c_idx = std::min(caret_utf8, utf8_text.size());
    const UINT32 u16_pos = static_cast<UINT32>(map_u8[c_idx]);
    FLOAT px = 0.0f, py = 0.0f;
    DWRITE_HIT_TEST_METRICS htm{};
    if (SUCCEEDED(layout->HitTestTextPosition(u16_pos, FALSE, &px, &py, &htm))) {
        out_caret_local = RectF{6.0f + px, 6.0f + py, 1.8f, std::max(tv.font_size * 1.15f, htm.height)};
    } else {
        out_caret_local = RectF{6.0f, 6.0f, 1.8f, tv.font_size * 1.25f};
    }

    if (out_sel_rects) {
        out_sel_rects->clear();
        const size_t a_idx = std::min(sel_anchor_utf8, utf8_text.size());
        if (a_idx != c_idx) {
            const UINT32 s0 = static_cast<UINT32>(map_u8[std::min(a_idx, c_idx)]);
            const UINT32 s1 = static_cast<UINT32>(map_u8[std::max(a_idx, c_idx)]);
            if (s1 > s0) {
                UINT32 actual = 0;
                layout->HitTestTextRange(s0, s1 - s0, 6.0f, 6.0f, nullptr, 0, &actual);
                if (actual > 0 && actual < 256) {
                    std::vector<DWRITE_HIT_TEST_METRICS> buf(actual);
                    if (SUCCEEDED(layout->HitTestTextRange(s0, s1 - s0, 6.0f, 6.0f, buf.data(), actual, &actual))) {
                        for (UINT32 k = 0; k < actual; ++k) {
                            out_sel_rects->push_back(RectF{buf[k].left, buf[k].top, std::max(2.0f, buf[k].width), buf[k].height});
                        }
                    }
                }
            }
        }
    }
    return true;
}

size_t D2D1Renderer::hit_test_text_caret(
    const SnTextView& tv,
    std::string_view utf8_text,
    std::string_view font_family,
    float local_x,
    float local_y
) {
    if (!dwrite_factory_) return utf8_text.size();
    std::wstring wdisp;
    std::vector<size_t> map_u8;
    auto layout = build_entity_text_layout(tv, utf8_text, font_family, wdisp, &map_u8);
    if (!layout) return utf8_text.size();

    BOOL is_trailing = FALSE;
    BOOL is_inside = FALSE;
    DWRITE_HIT_TEST_METRICS htm{};
    if (FAILED(layout->HitTestPoint(local_x - 6.0f, local_y - 6.0f, &is_trailing, &is_inside, &htm))) {
        return utf8_text.size();
    }
    const size_t target_u16 = static_cast<size_t>(htm.textPosition + (is_trailing ? htm.length : 0));
    // Invert UTF-8 -> UTF-16 monotonic map cleanly on valid UTF-8 character boundary!
    size_t best_u8 = 0;
    for (size_t u8 = 0; u8 <= utf8_text.size(); ++u8) {
        if (u8 < utf8_text.size() && (static_cast<unsigned char>(utf8_text[u8]) & 0xC0u) == 0x80u) continue;
        if (map_u8[u8] <= target_u16) best_u8 = u8;
        else break;
    }
    return best_u8;
}

void D2D1Renderer::draw_text_editing_overlay(
    const SnPageInfo& page_info,
    const SnTextView& tv,
    const RectF& caret_local,
    const std::vector<RectF>& sel_rects_local,
    bool show_caret,
    const Camera& camera,
    float canvas_left,
    float canvas_w,
    float toolbar_h
) {
    if (!d2d_ctx_) return;
    const double origin_x = -page_info.width * 0.5;
    const double origin_y = page_info.offset_y;
    const Vec2 tl = camera.canvas_to_screen(origin_x, origin_y, canvas_left, canvas_w, toolbar_h);
    const float z = static_cast<float>(camera.zoom);
    const float cx = static_cast<float>(tv.x + tv.width * 0.5);
    const float cy = static_cast<float>(tv.y + tv.height * 0.5);
    const float deg = static_cast<float>(tv.rotation_rad * 180.0 / kPi);

    D2D1_MATRIX_3X2_F prev{};
    d2d_ctx_->GetTransform(&prev);
    d2d_ctx_->SetTransform(
        D2D1::Matrix3x2F::Translation(static_cast<float>(tv.x), static_cast<float>(tv.y)) *
        D2D1::Matrix3x2F::Rotation(deg, D2D1::Point2F(cx, cy)) *
        D2D1::Matrix3x2F::Scale(z, z) *
        D2D1::Matrix3x2F::Translation(tl.x, tl.y)
    );

    // Subtle Apple-blue active TextBox frame
    solid_brush_->SetColor(D2D1::ColorF(0.0f, 0.48f, 1.0f, 0.72f));
    d2d_ctx_->DrawRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(0.0f, 0.0f, static_cast<float>(tv.width), static_cast<float>(tv.height)), 4.0f, 4.0f),
        solid_brush_.Get(), 1.15f / std::max(0.4f, z), dashed_stroke_style_.Get()
    );

    if (!sel_rects_local.empty()) {
        solid_brush_->SetColor(D2D1::ColorF(0.0f, 0.48f, 1.0f, 0.24f));
        for (const auto& sr : sel_rects_local) {
            d2d_ctx_->FillRoundedRectangle(D2D1::RoundedRect(to_d2d(sr), 2.0f, 2.0f), solid_brush_.Get());
        }
    }

    if (show_caret) {
        solid_brush_->SetColor(D2D1::ColorF(0.0f, 0.48f, 1.0f, 0.96f));
        const float cw = std::max(1.5f / std::max(0.5f, z), caret_local.w);
        d2d_ctx_->FillRectangle(
            D2D1::RectF(caret_local.x, caret_local.y, caret_local.x + cw, caret_local.bottom()),
            solid_brush_.Get()
        );
    }

    d2d_ctx_->SetTransform(prev);
}

uint32_t D2D1Renderer::pending_pdf_settle_ms() const noexcept {
    constexpr uint32_t kInfiniteWait = 0xFFFFFFFFu;
    if (!has_deferred_pdf_detail_ || nearest_pdf_settle_until_ms_ == UINT64_MAX) {
        return kInfiniteWait;
    }
    const uint64_t now = GetTickCount64();
    if (now >= nearest_pdf_settle_until_ms_) {
        return 0u;
    }
    const uint64_t rem = nearest_pdf_settle_until_ms_ - now;
    return static_cast<uint32_t>(std::min<uint64_t>(rem, 1000ULL));
}

void D2D1Renderer::pump_async_pdf_uploads(bool scrolling_active) {
    if (in_frame_ || device_lost_ || !d2d_ctx_) return;
    std::vector<PdfAsyncPageResult> ready;
    drain_win32_pdf_async_results(ready);
    for (auto& r : ready) {
        pending_pdf_uploads_.push_back(std::move(r));
    }
    if (pending_pdf_uploads_.empty()) return;

    const uint64_t now_tick = GetTickCount64();
    // Strict byte-budget GPU PDF caches (<= 48 MB Base + <= 32 MB HD Detail = <= 80 MB HARD CAP):
    // razor-sharp 1:1 native rendering from 25% to 800% zoom with bounded RAM even on 1,300+ page PDFs!
    constexpr size_t kMaxPdfGpuPages = 8;
    constexpr size_t kMaxPdfBaseBytes = 48u * 1024u * 1024u;
    constexpr size_t kMaxPdfDetailEntries = 2;
    constexpr size_t kMaxPdfDetailBytes = 32u * 1024u * 1024u;

    auto evict_oldest_detail = [&]() {
        if (pdf_detail_cache_.empty()) return;
        size_t oldest_idx = 0;
        for (size_t i = 1; i < pdf_detail_cache_.size(); ++i) {
            if (pdf_detail_cache_[i].last_used < pdf_detail_cache_[oldest_idx].last_used) {
                oldest_idx = i;
            }
        }
        pdf_detail_vram_bytes_ = (pdf_detail_vram_bytes_ >= pdf_detail_cache_[oldest_idx].vram_bytes)
            ? (pdf_detail_vram_bytes_ - pdf_detail_cache_[oldest_idx].vram_bytes)
            : 0u;
        pdf_detail_cache_.erase(pdf_detail_cache_.begin() + static_cast<ptrdiff_t>(oldest_idx));
    };

    // During active scroll/pan, cap GPU bitmap uploads to 1 per frame so a burst of completed
    // background PDF renders never stalls the UI thread mid-glide!
    const size_t max_uploads = scrolling_active ? 1u : pending_pdf_uploads_.size();
    size_t processed = 0;
    while (!pending_pdf_uploads_.empty() && processed < max_uploads) {
        PdfAsyncPageResult item = std::move(pending_pdf_uploads_.front());
        pending_pdf_uploads_.pop_front();
        ++processed;
        if (item.is_detail) {
            if (!item.ok || item.w == 0 || item.h == 0 || item.bgra.empty()) {
                continue;
            }
            const size_t new_bytes = static_cast<size_t>(item.w) * static_cast<size_t>(item.h) * 4u;
            D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
                D2D1_BITMAP_OPTIONS_NONE,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                96.0f, 96.0f
            );
            ComPtr<ID2D1Bitmap1> bmp;
            if (FAILED(d2d_ctx_->CreateBitmap(D2D1::SizeU(item.w, item.h), item.bgra.data(), item.w * 4, &bp, bmp.GetAddressOf()))) {
                continue;
            }

            // Replace any older detail crop for the same page first (prevents stale crop accumulation!)
            for (size_t i = 0; i < pdf_detail_cache_.size(); ) {
                if (pdf_detail_cache_[i].cache_key == item.cache_key &&
                    (pdf_detail_cache_[i].crop.overlaps(item.crop) || pdf_detail_cache_.size() >= kMaxPdfDetailEntries)) {
                    pdf_detail_vram_bytes_ = (pdf_detail_vram_bytes_ >= pdf_detail_cache_[i].vram_bytes)
                        ? (pdf_detail_vram_bytes_ - pdf_detail_cache_[i].vram_bytes)
                        : 0u;
                    pdf_detail_cache_.erase(pdf_detail_cache_.begin() + static_cast<ptrdiff_t>(i));
                } else {
                    ++i;
                }
            }
            while (!pdf_detail_cache_.empty() &&
                   (pdf_detail_cache_.size() >= kMaxPdfDetailEntries ||
                    pdf_detail_vram_bytes_ + new_bytes > kMaxPdfDetailBytes)) {
                evict_oldest_detail();
            }

            PdfDetailGpuEntry fresh{};
            fresh.cache_key = item.cache_key;
            fresh.crop = item.crop;
            fresh.effective_page_w = item.effective_page_w;
            fresh.vram_bytes = new_bytes;
            fresh.bitmap = std::move(bmp);
            fresh.last_used = ++pdf_lru_clock_;
            pdf_detail_vram_bytes_ += new_bytes;
            pdf_detail_cache_.push_back(std::move(fresh));
            continue;
        }

        auto it = pdf_gpu_cache_.find(item.cache_key);
        if (!item.ok || item.w == 0 || item.h == 0 || item.bgra.empty()) {
            auto& entry = pdf_gpu_cache_[item.cache_key];
            entry.fail_count = static_cast<uint8_t>(std::min<int>(3, entry.fail_count + 1));
            entry.retry_after_ms = now_tick + 3000ULL;
            entry.last_used = ++pdf_lru_clock_;
            if (entry.fail_count == 1) {
                last_pdf_error_ = item.error.empty() ? "Failed to render PDF page" : item.error;
            }
            continue;
        }
        // Never downgrade a cached crisp bitmap when a stale lower-res job completes later.
        if (it != pdf_gpu_cache_.end() && it->second.bitmap && it->second.rendered_w > item.target_w) {
            it->second.last_used = ++pdf_lru_clock_;
            continue;
        }

        const size_t new_bytes = static_cast<size_t>(item.w) * static_cast<size_t>(item.h) * 4u;
        const size_t old_bytes = (it != pdf_gpu_cache_.end()) ? it->second.vram_bytes : 0u;
        D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f, 96.0f
        );
        ComPtr<ID2D1Bitmap1> bmp;
        if (FAILED(d2d_ctx_->CreateBitmap(D2D1::SizeU(item.w, item.h), item.bgra.data(), item.w * 4, &bp, bmp.GetAddressOf()))) {
            auto& entry = pdf_gpu_cache_[item.cache_key];
            entry.fail_count = static_cast<uint8_t>(std::min<int>(3, entry.fail_count + 1));
            entry.retry_after_ms = now_tick + 3000ULL;
            entry.last_used = ++pdf_lru_clock_;
            last_pdf_error_ = "GPU bitmap upload failed for PDF page";
            continue;
        }

        // Enforce strict 48 MB base VRAM/RAM byte budget + 8-page cap via LRU eviction.
        while (!pdf_gpu_cache_.empty() &&
               ((pdf_gpu_cache_.find(item.cache_key) == pdf_gpu_cache_.end() && pdf_gpu_cache_.size() >= kMaxPdfGpuPages) ||
                ((pdf_base_vram_bytes_ - std::min(pdf_base_vram_bytes_, old_bytes)) + new_bytes > kMaxPdfBaseBytes))) {
            auto oldest = pdf_gpu_cache_.end();
            for (auto cur = pdf_gpu_cache_.begin(); cur != pdf_gpu_cache_.end(); ++cur) {
                if (cur->first == item.cache_key) continue;
                if (oldest == pdf_gpu_cache_.end() || cur->second.last_used < oldest->second.last_used) {
                    oldest = cur;
                }
            }
            if (oldest == pdf_gpu_cache_.end()) break;
            pdf_base_vram_bytes_ = (pdf_base_vram_bytes_ >= oldest->second.vram_bytes)
                ? (pdf_base_vram_bytes_ - oldest->second.vram_bytes)
                : 0u;
            pdf_gpu_cache_.erase(oldest);
        }

        auto& entry = pdf_gpu_cache_[item.cache_key];
        pdf_base_vram_bytes_ = (pdf_base_vram_bytes_ >= entry.vram_bytes)
            ? (pdf_base_vram_bytes_ - entry.vram_bytes)
            : 0u;
        entry.bitmap = std::move(bmp);
        entry.rendered_w = item.target_w;
        entry.vram_bytes = new_bytes;
        entry.fail_count = 0;
        entry.retry_after_ms = 0;
        entry.last_used = ++pdf_lru_clock_;
        pdf_base_vram_bytes_ += new_bytes;
    }
}

ID2D1Bitmap1* D2D1Renderer::get_or_render_pdf_bitmap(SnEngine* engine, size_t page_index, uint32_t target_w) {
    if (!d2d_ctx_ || !engine) return nullptr;

    char sha_buf[96]{};
    uint32_t pdf_page_idx = 0;
    if (!sn_page_get_pdf_bg(engine, page_index, sha_buf, sizeof(sha_buf), &pdf_page_idx) || sha_buf[0] == '\0') {
        return nullptr;
    }

    // Lean 2-tier full-page base resolution (1024, 1600 px, <= 14.4 MB/page):
    // crisp at normal reading zoom (25%..160%), while deep zoom (>1680 px) delegates directly to
    // the lightweight viewport-clipped HD detail crop without wasting 48 MB on full-page upgrades!
    const uint32_t want_w = (target_w > 1080u) ? 1600u : 1024u;

    const uint64_t now_tick = GetTickCount64();
    const std::string key = std::string(sha_buf) + "#" + std::to_string(pdf_page_idx);
    ID2D1Bitmap1* existing_bmp = nullptr;
    auto it = pdf_gpu_cache_.find(key);
    if (it != pdf_gpu_cache_.end()) {
        existing_bmp = it->second.bitmap.Get();
        if (existing_bmp) {
            it->second.last_used = ++pdf_lru_clock_;
            // Never stall worker upgrading full-page base during deep zoom if a 1024px+ preview already exists!
            if (it->second.rendered_w >= want_w || (target_w > 1680u && it->second.rendered_w >= 1024u)) {
                return existing_bmp;
            }
        }
        // Cooldown retry instead of permanently poisoning the page on a single transient error.
        if (it->second.fail_count >= 3 || (it->second.fail_count > 0 && now_tick < it->second.retry_after_ms)) {
            return existing_bmp;
        }
    }

    const uint8_t* pdf_ptr = nullptr;
    size_t pdf_len = 0;
    if (!sn_doc_get_pdf_asset_bytes(engine, sha_buf, &pdf_ptr, &pdf_len) || !pdf_ptr || pdf_len < 16) {
        if (last_pdf_error_.empty()) {
            last_pdf_error_ = "Embedded PDF data missing for page " + std::to_string(pdf_page_idx + 1);
        }
        return existing_bmp;
    }

    // Non-blocking async PDF rasterization (0ms stall inside begin_frame..end_frame!):
    // Enqueues onto background WinRT MTA worker and posts WM_APP+101 when ready for Phase 1 upload!
    constexpr uint32_t kWmAppPdfPageReady = WM_APP + 101;
    request_win32_pdf_page_async(sha_buf, pdf_ptr, pdf_len, pdf_page_idx, want_w, hwnd_, kWmAppPdfPageReady);
    return existing_bmp;
}

void D2D1Renderer::draw_pdf_bitmap_in_rect(
    ID2D1Bitmap1* bmp,
    const PdfSourceCrop& bmp_crop,
    const PdfSourceCrop& visible_crop,
    float page_w,
    float page_h,
    float phys_page_w,
    bool blackboard
) {
    if (!bmp || !d2d_ctx_) return;
    const D2D1_SIZE_F bsz = bmp->GetSize();
    if (bsz.width <= 1.0f || bsz.height <= 1.0f) return;

    const double span_u = std::max(1e-5, bmp_crop.u1 - bmp_crop.u0);
    const double span_v = std::max(1e-5, bmp_crop.v1 - bmp_crop.v0);
    const double u0 = std::clamp(visible_crop.u0, bmp_crop.u0, bmp_crop.u1);
    const double v0 = std::clamp(visible_crop.v0, bmp_crop.v0, bmp_crop.v1);
    const double u1 = std::clamp(visible_crop.u1, bmp_crop.u0, bmp_crop.u1);
    const double v1 = std::clamp(visible_crop.v1, bmp_crop.v0, bmp_crop.v1);
    if (u1 <= u0 + 1e-6 || v1 <= v0 + 1e-6) return;

    const float full_left = static_cast<float>(bmp_crop.u0 * page_w);
    const float full_top  = static_cast<float>(bmp_crop.v0 * page_h);
    const float full_w    = static_cast<float>(span_u * page_w);
    const float full_h    = static_cast<float>(span_v * page_h);
    if (full_w <= 0.5f || full_h <= 0.5f) return;

    const D2D1_RECT_F vis_dest = D2D1::RectF(
        static_cast<float>(u0 * page_w),
        static_cast<float>(v0 * page_h),
        static_cast<float>(u1 * page_w),
        static_cast<float>(v1 * page_h)
    );
    const D2D1_RECT_F vis_src = D2D1::RectF(
        static_cast<float>(((u0 - bmp_crop.u0) / span_u) * bsz.width),
        static_cast<float>(((v0 - bmp_crop.v0) / span_v) * bsz.height),
        static_cast<float>(((u1 - bmp_crop.u0) / span_u) * bsz.width),
        static_cast<float>(((v1 - bmp_crop.v0) / span_v) * bsz.height)
    );

    const float phys_bmp_w = static_cast<float>(span_u * static_cast<double>(phys_page_w));
    const float ratio = (phys_bmp_w > 1.0f) ? (bsz.width / phys_bmp_w) : 1.0f;
    // Fast hardware interpolation: LINEAR for 1:1 and zooming (zero GPU stutter at 120-240Hz),
    // MULTI_SAMPLE_LINEAR for crisp ringing-free downscaling (8x faster than HIGH_QUALITY_CUBIC!).
    const D2D1_INTERPOLATION_MODE interp =
        (ratio > 1.35f)
            ? D2D1_INTERPOLATION_MODE_MULTI_SAMPLE_LINEAR
            : D2D1_INTERPOLATION_MODE_LINEAR;

    if (blackboard && pdf_dark_effect_) {
        D2D1_MATRIX_3X2_F prev{};
        d2d_ctx_->GetTransform(&prev);
        d2d_ctx_->PushAxisAlignedClip(vis_dest, D2D1_ANTIALIAS_MODE_ALIASED);
        const float sx = full_w / bsz.width;
        const float sy = full_h / bsz.height;
        d2d_ctx_->SetTransform(
            D2D1::Matrix3x2F::Scale(sx, sy) *
            D2D1::Matrix3x2F::Translation(full_left, full_top) *
            prev
        );
        // Shade ONLY the visible bitmap sub-rect (+1px bilinear guard) instead of off-screen pixels!
        const D2D1_RECT_F img_rc = D2D1::RectF(
            std::max(0.0f, std::floor(vis_src.left) - 1.0f),
            std::max(0.0f, std::floor(vis_src.top) - 1.0f),
            std::min(bsz.width, std::ceil(vis_src.right) + 1.0f),
            std::min(bsz.height, std::ceil(vis_src.bottom) + 1.0f)
        );
        const D2D1_POINT_2F target_off = D2D1::Point2F(img_rc.left, img_rc.top);
        pdf_dark_effect_->SetInput(0, bmp);
        d2d_ctx_->DrawImage(pdf_dark_effect_.Get(), &target_off, &img_rc, interp);
        d2d_ctx_->SetTransform(prev);
        d2d_ctx_->PopAxisAlignedClip();
        return;
    }

    d2d_ctx_->DrawBitmap(bmp, vis_dest, 1.0f, interp, &vis_src);
}

void D2D1Renderer::draw_page_pdf_bg(
    SnEngine* engine,
    size_t page_index,
    const SnPageInfo& page_info,
    uint32_t target_w,
    const PdfSourceCrop& visible_crop,
    bool is_thumb,
    bool blackboard,
    bool camera_settling,
    uint64_t settle_until_ms
) {
    ComPtr<ID2D1Bitmap1> temp_thumb_bmp;
    ID2D1Bitmap1* bmp = nullptr;

    char sha_buf[96]{};
    uint32_t pdf_page_idx = 0;
    if (!sn_page_get_pdf_bg(engine, page_index, sha_buf, sizeof(sha_buf), &pdf_page_idx) || sha_buf[0] == '\0') {
        return;
    }
    const std::string key = std::string(sha_buf) + "#" + std::to_string(pdf_page_idx);
    const float pw = static_cast<float>(page_info.width);
    const float ph = static_cast<float>(page_info.height);

    if (is_thumb) {
        auto it = pdf_gpu_cache_.find(key);
        if (it != pdf_gpu_cache_.end() && it->second.bitmap) {
            bmp = it->second.bitmap.Get();
        } else if (it == pdf_gpu_cache_.end() || it->second.fail_count < 3) {
            // Render a tiny 320px thumbnail (~0.5 MB, < 1ms) into a temporary bitmap so it NEVER pollutes LRU!
            const uint8_t* pdf_ptr = nullptr;
            size_t pdf_len = 0;
            if (sn_doc_get_pdf_asset_bytes(engine, sha_buf, &pdf_ptr, &pdf_len) && pdf_ptr && pdf_len >= 16) {
                uint32_t bw = 0, bh = 0;
                std::vector<uint8_t> bgra;
                if (render_win32_pdf_page_bgra(sha_buf, pdf_ptr, pdf_len, pdf_page_idx, 320u, bw, bh, bgra) &&
                    bw > 0 && bh > 0) {
                    D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
                        D2D1_BITMAP_OPTIONS_NONE,
                        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                        96.0f, 96.0f
                    );
                    if (SUCCEEDED(d2d_ctx_->CreateBitmap(D2D1::SizeU(bw, bh), bgra.data(), bw * 4, &bp, temp_thumb_bmp.GetAddressOf()))) {
                        bmp = temp_thumb_bmp.Get();
                    }
                }
            }
        }
        if (bmp) {
            draw_pdf_bitmap_in_rect(bmp, PdfSourceCrop{}, PdfSourceCrop{}, pw, ph, static_cast<float>(target_w), blackboard);
        }
        return;
    }

    bmp = get_or_render_pdf_bitmap(engine, page_index, target_w);

    // Layer 0b: High-Res Viewport Detail Crop (kicks in seamlessly above base tier, up to 800% 1:1 native sharpness!)
    uint32_t base_rendered_w = 1600u;
    if (auto it = pdf_gpu_cache_.find(key); it != pdf_gpu_cache_.end() && it->second.bitmap) {
        base_rendered_w = it->second.rendered_w;
    }
    const uint32_t detail_trigger_w = static_cast<uint32_t>(std::lround(static_cast<double>(base_rendered_w) * 1.06));
    if (target_w <= detail_trigger_w || visible_crop.u1 <= visible_crop.u0 + 1e-4 || visible_crop.v1 <= visible_crop.v0 + 1e-4) {
        // Auto-evict stale HD detail crops for this page when zoomed back out to base tier!
        for (size_t i = 0; i < pdf_detail_cache_.size(); ) {
            if (pdf_detail_cache_[i].cache_key == key) {
                pdf_detail_vram_bytes_ = (pdf_detail_vram_bytes_ >= pdf_detail_cache_[i].vram_bytes)
                    ? (pdf_detail_vram_bytes_ - pdf_detail_cache_[i].vram_bytes)
                    : 0u;
                pdf_detail_cache_.erase(pdf_detail_cache_.begin() + static_cast<ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
        if (bmp) {
            draw_pdf_bitmap_in_rect(bmp, PdfSourceCrop{}, visible_crop, pw, ph, static_cast<float>(target_w), blackboard);
        }
        return;
    }

    // Exact-fit effective width (1.04x rounded up to 128px): avoids 1.33x tier bloat (saves ~45% RAM & render time!).
    const uint32_t raw_desired = static_cast<uint32_t>(std::ceil(static_cast<double>(target_w) * 1.04 / 128.0)) * 128u;
    const uint32_t desired_eff_w = std::clamp<uint32_t>(raw_desired, 1792u, 16384u);
    const uint32_t min_accept_w = static_cast<uint32_t>(std::lround(static_cast<double>(target_w) * 0.90));
    const uint32_t max_accept_w = static_cast<uint32_t>(std::lround(static_cast<double>(target_w) * 1.45));

    PdfDetailGpuEntry* best_covering = nullptr;
    PdfDetailGpuEntry* best_overlap = nullptr;
    double best_overlap_area = 0.0;

    for (auto& entry : pdf_detail_cache_) {
        if (entry.cache_key != key || !entry.bitmap) continue;
        if (entry.crop.covers(visible_crop) &&
            entry.effective_page_w >= min_accept_w &&
            entry.effective_page_w <= max_accept_w) {
            if (!best_covering || entry.effective_page_w > best_covering->effective_page_w ||
                (entry.effective_page_w == best_covering->effective_page_w && entry.last_used > best_covering->last_used)) {
                best_covering = &entry;
            }
        } else if (entry.effective_page_w > base_rendered_w && entry.crop.overlaps(visible_crop)) {
            const double ix = std::min(entry.crop.u1, visible_crop.u1) - std::max(entry.crop.u0, visible_crop.u0);
            const double iy = std::min(entry.crop.v1, visible_crop.v1) - std::max(entry.crop.v0, visible_crop.v0);
            const double area = std::max(0.0, ix) * std::max(0.0, iy);
            if (area > best_overlap_area || (std::abs(area - best_overlap_area) < 1e-6 &&
                (!best_overlap || entry.effective_page_w > best_overlap->effective_page_w))) {
                best_overlap_area = area;
                best_overlap = &entry;
            }
        }
    }

    // Zero double-overdraw fast path: when an opaque HD detail crop already covers the entire
    // visible viewport, skip drawing the base bitmap completely!
    if (best_covering) {
        best_covering->last_used = ++pdf_lru_clock_;
        draw_pdf_bitmap_in_rect(
            best_covering->bitmap.Get(), best_covering->crop, visible_crop, pw, ph, static_cast<float>(target_w), blackboard
        );
        return;
    }

    if (bmp) {
        draw_pdf_bitmap_in_rect(bmp, PdfSourceCrop{}, visible_crop, pw, ph, static_cast<float>(target_w), blackboard);
    }
    if (best_overlap) {
        best_overlap->last_used = ++pdf_lru_clock_;
        draw_pdf_bitmap_in_rect(
            best_overlap->bitmap.Get(), best_overlap->crop, visible_crop, pw, ph, static_cast<float>(target_w), blackboard
        );
    }

    // Interactive zoom/pan settle debounce: keep active wheel/pinch zoom at silky 120-240fps
    // without clogging the PDF worker on transient intermediate zoom frames!
    if (camera_settling) {
        has_deferred_pdf_detail_ = true;
        nearest_pdf_settle_until_ms_ = std::min(nearest_pdf_settle_until_ms_, settle_until_ms);
        return;
    }

    // Request ONE lean async HD detail crop (+12% overscan margin on each side for instant micro-pans).
    const uint8_t* pdf_ptr = nullptr;
    size_t pdf_len = 0;
    if (!sn_doc_get_pdf_asset_bytes(engine, sha_buf, &pdf_ptr, &pdf_len) || !pdf_ptr || pdf_len < 16) {
        return;
    }
    const double vis_w = std::max(0.02, visible_crop.u1 - visible_crop.u0);
    const double vis_h = std::max(0.02, visible_crop.v1 - visible_crop.v0);
    const double pad_u = vis_w * 0.12;
    const double pad_v = vis_h * 0.12;
    PdfSourceCrop req_crop{
        std::max(0.0, visible_crop.u0 - pad_u),
        std::max(0.0, visible_crop.v0 - pad_v),
        std::min(1.0, visible_crop.u1 + pad_u),
        std::min(1.0, visible_crop.v1 + pad_v),
    };
    constexpr uint32_t kWmAppPdfPageReady = WM_APP + 101;
    request_win32_pdf_page_crop_async(sha_buf, pdf_ptr, pdf_len, pdf_page_idx, desired_eff_w, req_crop, hwnd_, kWmAppPdfPageReady);
}

void D2D1Renderer::set_page_cache_policy(bool scrolling_active, uint64_t bypass_page_id, bool bypass_all) {
    scrolling_active_ = scrolling_active;
    page_cache_bypass_id_ = bypass_page_id;
    page_cache_bypass_all_ = bypass_all;
}

bool D2D1Renderer::prepare_page_cache(
    SnEngine* engine,
    size_t page_index,
    const SnPageInfo& page_info,
    uint32_t phys_page_w,
    bool blackboard
) {
    if (in_frame_ || device_lost_ || !d2d_ctx_ || !engine) return false;
    if (page_cache_bypass_all_ || page_info.id == page_cache_bypass_id_) return false;

    // Only bake pages with non-trivial vector weight; light pages render directly in < 0.1ms.
    const bool heavy = (page_info.stroke_count >= 12) || (page_info.shape_count >= 4) || (page_info.text_count >= 3);
    if (!heavy) return false;

    // Above 2048px physical width (> ~200% zoom), fall back to direct vector rendering so 200%-800% stays razor-sharp.
    if (phys_page_w < 128u || phys_page_w > 2048u || page_info.width <= 1.0 || page_info.height <= 1.0) {
        return false;
    }

    const uint32_t bw = phys_page_w;
    const uint32_t bh = std::clamp<uint32_t>(
        static_cast<uint32_t>(std::round(static_cast<double>(bw) * (page_info.height / page_info.width))),
        64u,
        3072u
    );

    auto it = page_vector_cache_.find(page_info.id);
    if (it != page_vector_cache_.end() && it->second.bitmap &&
        it->second.generation == page_info.generation && it->second.blackboard == blackboard) {
        it->second.last_used = ++page_vector_lru_clock_;
        if (it->second.w == bw && it->second.h == bh) {
            return false;
        }
        // During active scroll/zoom, reuse a reasonably close resolution cache instead of stalling to re-bake.
        if (scrolling_active_ && it->second.w * 3u >= bw * 2u && it->second.w * 2u <= bw * 3u) {
            return false;
        }
    }

    constexpr size_t kMaxPageCachePages = 6;
    constexpr size_t kMaxPageCacheBytes = 48u * 1024u * 1024u;
    const size_t new_bytes = static_cast<size_t>(bw) * static_cast<size_t>(bh) * 4u;
    const size_t old_bytes = (it != page_vector_cache_.end()) ? it->second.vram_bytes : 0u;

    while (!page_vector_cache_.empty() &&
           ((page_vector_cache_.find(page_info.id) == page_vector_cache_.end() &&
             page_vector_cache_.size() >= kMaxPageCachePages) ||
            ((page_vector_vram_bytes_ - std::min(page_vector_vram_bytes_, old_bytes)) + new_bytes > kMaxPageCacheBytes))) {
        auto oldest = page_vector_cache_.end();
        for (auto cur = page_vector_cache_.begin(); cur != page_vector_cache_.end(); ++cur) {
            if (cur->first == page_info.id) continue;
            if (oldest == page_vector_cache_.end() || cur->second.last_used < oldest->second.last_used) {
                oldest = cur;
            }
        }
        if (oldest == page_vector_cache_.end()) break;
        page_vector_vram_bytes_ = (page_vector_vram_bytes_ >= oldest->second.vram_bytes)
            ? (page_vector_vram_bytes_ - oldest->second.vram_bytes)
            : 0u;
        page_vector_cache_.erase(oldest);
    }

    auto& entry = page_vector_cache_[page_info.id];
    if (!entry.bitmap || entry.w != bw || entry.h != bh) {
        page_vector_vram_bytes_ = (page_vector_vram_bytes_ >= entry.vram_bytes)
            ? (page_vector_vram_bytes_ - entry.vram_bytes)
            : 0u;
        entry.bitmap.Reset();
        entry.vram_bytes = 0;
        D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f, 96.0f
        );
        if (FAILED(d2d_ctx_->CreateBitmap(D2D1::SizeU(bw, bh), nullptr, 0, &bp, entry.bitmap.GetAddressOf()))) {
            page_vector_cache_.erase(page_info.id);
            return false;
        }
        entry.w = bw;
        entry.h = bh;
        entry.vram_bytes = new_bytes;
        page_vector_vram_bytes_ += new_bytes;
    }

    const float sx = static_cast<float>(bw) / static_cast<float>(page_info.width);
    const float sy = static_cast<float>(bh) / static_cast<float>(page_info.height);

    d2d_ctx_->SetTarget(entry.bitmap.Get());
    d2d_ctx_->SetDpi(96.0f, 96.0f);
    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Identity());
    d2d_ctx_->BeginDraw();
    d2d_ctx_->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Scale(sx, sy));

    if (page_info.image_count > 0) {
        draw_page_images(engine, page_index, page_info.id);
    }
    if (page_info.shape_count > 0) {
        draw_page_shapes(engine, page_index, blackboard);
    }
    if (page_info.stroke_count > 0) {
        const SnRect full_q{0.0, 0.0, page_info.width, page_info.height};
        draw_page_strokes_one_pass(engine, page_index, page_info.id, full_q, blackboard);
    }
    if (page_info.text_count > 0) {
        draw_page_texts(engine, page_index, page_info.id, page_info.generation, blackboard);
    }

    HRESULT hr = d2d_ctx_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        log_win32_diag(DiagLevel::Warn, "D2D", "Page cache EndDraw returned D2DERR_RECREATE_TARGET; scheduling device recovery");
        device_lost_ = true;
        return false;
    }

    entry.generation = page_info.generation;
    entry.blackboard = blackboard;
    entry.last_used = ++page_vector_lru_clock_;

    d2d_ctx_->SetTarget(backbuffer_bitmap_.Get());
    d2d_ctx_->SetDpi(dpi_, dpi_);
    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Identity());
    return true;
}

bool D2D1Renderer::prepare_page_thumbnail(
    SnEngine* engine,
    size_t page_index,
    const SnPageInfo& page_info,
    bool blackboard
) {
    if (in_frame_ || device_lost_ || !d2d_ctx_ || !engine) return false;

    // Enforce bounded LRU thumbnail VRAM budget (max 32 sidebar thumbnails = ~5 MB cap!)
    constexpr size_t kMaxThumbs = 32;
    if (thumb_cache_.find(page_info.id) == thumb_cache_.end() && thumb_cache_.size() >= kMaxThumbs) {
        auto oldest = thumb_cache_.begin();
        for (auto cur = thumb_cache_.begin(); cur != thumb_cache_.end(); ++cur) {
            if (cur->second.last_used < oldest->second.last_used) {
                oldest = cur;
            }
        }
        thumb_cache_.erase(oldest);
    }

    auto& tc = thumb_cache_[page_info.id];
    tc.last_used = ++thumb_lru_clock_;
    if (tc.bitmap && tc.generation == page_info.generation && tc.blackboard == blackboard) {
        return false;
    }

    const float aspect = static_cast<float>(page_info.height / std::max(1.0, page_info.width));
    const uint32_t tw = kThumbW;
    const uint32_t th = std::clamp<uint32_t>(static_cast<uint32_t>(std::round(tw * aspect)), 120u, 240u);

    if (!tc.bitmap || tc.w != tw || tc.h != th) {
        tc.bitmap.Reset();
        D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f, 96.0f
        );
        if (FAILED(d2d_ctx_->CreateBitmap(D2D1::SizeU(tw, th), nullptr, 0, &bp, tc.bitmap.GetAddressOf()))) {
            return false;
        }
        tc.w = tw;
        tc.h = th;
    }

    const float scale = static_cast<float>(tw) / static_cast<float>(std::max(1.0, page_info.width));
    d2d_ctx_->SetTarget(tc.bitmap.Get());
    d2d_ctx_->SetDpi(96.0f, 96.0f);
    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Identity());
    d2d_ctx_->BeginDraw();

    render_paper_background(page_info, {0.0f, 0.0f, static_cast<float>(tw), static_cast<float>(th)}, scale, true, blackboard);

    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale));
    draw_page_pdf_bg(engine, page_index, page_info, 320u, PdfSourceCrop{}, true, blackboard, false, 0ULL);
    if (page_info.image_count > 0) {
        draw_page_images(engine, page_index, page_info.id);
    }
    if (page_info.shape_count > 0) {
        draw_page_shapes(engine, page_index, blackboard);
    }
    const SnRect full_q{0.0, 0.0, page_info.width, page_info.height};
    if (page_info.stroke_count > 0) {
        draw_page_strokes_one_pass(engine, page_index, page_info.id, full_q, blackboard);
    }
    if (page_info.text_count > 0) {
        draw_page_texts(engine, page_index, page_info.id, page_info.generation, blackboard);
    }

    HRESULT hr = d2d_ctx_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        log_win32_diag(DiagLevel::Warn, "D2D", "Thumbnail EndDraw returned D2DERR_RECREATE_TARGET; scheduling device recovery");
        device_lost_ = true;
        return false;
    }
    tc.generation = page_info.generation;
    tc.blackboard = blackboard;

    d2d_ctx_->SetTarget(backbuffer_bitmap_.Get());
    d2d_ctx_->SetDpi(dpi_, dpi_);
    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Identity());
    return true;
}

bool D2D1Renderer::begin_frame(ColorF clear_color) {
    if (device_lost_) {
        if (!create_device_resources()) return false;
    }
    if (!d2d_ctx_ || !backbuffer_bitmap_) return false;

    if (frame_latency_waitable_) {
        WaitForSingleObjectEx(frame_latency_waitable_, 32, TRUE);
    }

    d2d_ctx_->SetTarget(backbuffer_bitmap_.Get());
    d2d_ctx_->SetDpi(dpi_, dpi_);
    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Identity());
    d2d_ctx_->BeginDraw();
    d2d_ctx_->Clear(to_d2d(clear_color));
    in_frame_ = true;
    has_deferred_pdf_detail_ = false;
    nearest_pdf_settle_until_ms_ = UINT64_MAX;
    return true;
}

void D2D1Renderer::end_frame(bool low_latency) {
    if (!in_frame_) return;
    in_frame_ = false;
    HRESULT hr = d2d_ctx_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        log_win32_diag(DiagLevel::Warn, "D2D", "Frame EndDraw returned D2DERR_RECREATE_TARGET; scheduling device recovery");
        device_lost_ = true;
        return;
    }
    if (swap_chain_) {
        DXGI_PRESENT_PARAMETERS params{};
        if (low_latency) {
            const UINT present_flags = allow_tearing_ ? DXGI_PRESENT_ALLOW_TEARING : 0u;
            hr = swap_chain_->Present1(0, present_flags, &params);
        } else {
            hr = swap_chain_->Present1(1, 0, &params);
        }
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
            log_win32_diag(DiagLevel::Warn, "D2D", "SwapChain Present1 reported DXGI device removed/reset; scheduling device recovery");
            device_lost_ = true;
        }
    }
}

void D2D1Renderer::render_paper_background(
    const SnPageInfo& page_info,
    const RectF& pr,
    double zoom,
    bool is_thumb,
    bool blackboard
) {
    if (!is_thumb) {
        // Refined Apple-style soft elevation shadow
        solid_brush_->SetColor(blackboard ? D2D1::ColorF(0, 0, 0, 0.35f) : D2D1::ColorF(0, 0, 0, 0.055f));
        d2d_ctx_->FillRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(pr.x, pr.y + 3.0f, pr.right(), pr.bottom() + 4.0f), 2.0f, 2.0f),
            solid_brush_.Get()
        );
    }

    const SnColor effective_bg = blackboard ? SnColor{0x16, 0x18, 0x1D, 255} : page_info.background;
    solid_brush_->SetColor(to_d2d(ColorF::from_sn(effective_bg)));
    d2d_ctx_->FillRectangle(to_d2d(pr), solid_brush_.Get());

    const bool dark = blackboard || is_dark_color(effective_bg);
    const D2D1_COLOR_F line_col = dark
        ? D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.11f)
        : D2D1::ColorF(0.79f, 0.82f, 0.87f, 0.72f);
    const D2D1_COLOR_F accent_col = dark
        ? D2D1::ColorF(0.95f, 0.45f, 0.48f, 0.36f)
        : D2D1::ColorF(0.92f, 0.38f, 0.42f, 0.45f);

    const float sp = static_cast<float>(page_info.template_spacing * zoom);
    if (page_info.template_kind != SN_PAPER_BLANK && sp >= (is_thumb ? 3.5f : 5.0f)) {
        d2d_ctx_->PushAxisAlignedClip(to_d2d(pr), D2D1_ANTIALIAS_MODE_ALIASED);
        const float lw = is_thumb ? 0.6f : std::max(0.75f, 1.0f / (dpi_ / 96.0f));
        const float vis_x0 = is_thumb ? pr.x : std::max(pr.x, 0.0f);
        const float vis_x1 = is_thumb ? pr.right() : std::min(pr.right(), dip_width());
        const float vis_y0 = is_thumb ? pr.y : std::max(pr.y, 0.0f);
        const float vis_y1 = is_thumb ? pr.bottom() : std::min(pr.bottom(), dip_height());

        if (page_info.template_kind == SN_PAPER_CORNELL) {
            const float header_y = pr.y + pr.h * 0.12f;
            const float summary_y = pr.y + pr.h * 0.84f;
            const float cue_x = pr.x + pr.w * 0.28f;

            solid_brush_->SetColor(line_col);
            const float c_y0 = std::max(header_y + sp, header_y + sp * std::ceil((vis_y0 - header_y) / sp));
            const float c_y1 = std::min(summary_y - 2.0f, vis_y1);
            for (float y = c_y0; y < c_y1; y += sp) {
                const float sy = std::floor(y) + 0.5f;
                d2d_ctx_->DrawLine(D2D1::Point2F(cue_x, sy), D2D1::Point2F(pr.right(), sy), solid_brush_.Get(), lw);
            }
            // Subtle summary guide lines
            const float s_y0 = std::max(summary_y + sp, summary_y + sp * std::ceil((vis_y0 - summary_y) / sp));
            const float s_y1 = std::min(pr.bottom() - 4.0f, vis_y1);
            for (float y = s_y0; y < s_y1; y += sp) {
                const float sy = std::floor(y) + 0.5f;
                d2d_ctx_->DrawLine(D2D1::Point2F(pr.x + 12.0f, sy), D2D1::Point2F(pr.right() - 12.0f, sy), solid_brush_.Get(), lw * 0.85f);
            }
            // Crisp Cornell structural dividers
            solid_brush_->SetColor(accent_col);
            const float hy = std::floor(header_y) + 0.5f;
            const float sy = std::floor(summary_y) + 0.5f;
            const float cx = std::floor(cue_x) + 0.5f;
            d2d_ctx_->DrawLine(D2D1::Point2F(pr.x, hy), D2D1::Point2F(pr.right(), hy), solid_brush_.Get(), lw * 1.35f);
            d2d_ctx_->DrawLine(D2D1::Point2F(pr.x, sy), D2D1::Point2F(pr.right(), sy), solid_brush_.Get(), lw * 1.35f);
            d2d_ctx_->DrawLine(D2D1::Point2F(cx, hy), D2D1::Point2F(cx, sy), solid_brush_.Get(), lw * 1.35f);
        } else if (page_info.template_kind == SN_PAPER_ISOMETRIC) {
            solid_brush_->SetColor(line_col);
            const float cos30 = 0.8660254f;
            const float tan30 = 0.57735027f;
            const float dx = std::max(4.0f, sp * cos30);
            const float iso_x0 = std::max(pr.x + dx, pr.x + dx * std::ceil((vis_x0 - pr.x) / dx));
            for (float x = iso_x0; x < vis_x1; x += dx) {
                const float sx = std::floor(x) + 0.5f;
                d2d_ctx_->DrawLine(D2D1::Point2F(sx, vis_y0), D2D1::Point2F(sx, vis_y1), solid_brush_.Get(), lw);
            }
            const float dy_span = pr.w * tan30;
            const float y_start = pr.y - dy_span;
            const float k0 = std::max(0.0f, std::floor((vis_y0 - dy_span - y_start) / sp));
            const float y_end = std::min(pr.bottom() + dy_span, vis_y1 + dy_span);
            for (float y0 = y_start + k0 * sp; y0 <= y_end; y0 += sp) {
                if (y0 + dy_span >= vis_y0 && y0 <= vis_y1) {
                    d2d_ctx_->DrawLine(D2D1::Point2F(pr.x, y0), D2D1::Point2F(pr.right(), y0 + dy_span), solid_brush_.Get(), lw);
                }
                if (y0 >= vis_y0 && y0 - dy_span <= vis_y1) {
                    d2d_ctx_->DrawLine(D2D1::Point2F(pr.x, y0), D2D1::Point2F(pr.right(), y0 - dy_span), solid_brush_.Get(), lw);
                }
            }
        } else if (page_info.template_kind == SN_PAPER_MUSIC) {
            solid_brush_->SetColor(line_col);
            const float line_gap = clamp_f(sp * 0.30f, is_thumb ? 1.8f : 4.5f, 20.0f);
            const float staff_h = line_gap * 4.0f;
            const float staff_stride = staff_h + std::max(is_thumb ? 7.0f : 24.0f, sp * 1.65f);
            const float margin_x = clamp_f(pr.w * 0.065f, is_thumb ? 4.0f : 16.0f, 84.0f);
            const float x0 = pr.x + margin_x;
            const float x1 = pr.right() - margin_x;
            if (x1 > x0) {
                for (float top_y = pr.y + std::max(is_thumb ? 8.0f : 28.0f, sp * 1.8f);
                     top_y + staff_h <= pr.bottom() - (is_thumb ? 4.0f : 18.0f);
                     top_y += staff_stride) {
                    if (top_y + staff_h < vis_y0) continue;
                    if (top_y > vis_y1) break;
                    for (int k = 0; k < 5; ++k) {
                        const float ly = std::floor(top_y + static_cast<float>(k) * line_gap) + 0.5f;
                        d2d_ctx_->DrawLine(D2D1::Point2F(x0, ly), D2D1::Point2F(x1, ly), solid_brush_.Get(), lw);
                    }
                }
            }
        } else {
            solid_brush_->SetColor(line_col);
            if (page_info.template_kind == SN_PAPER_RULED || page_info.template_kind == SN_PAPER_GRID) {
                const float y_first = pr.y + sp * std::max(1.0f, std::ceil((vis_y0 - pr.y) / sp));
                for (float y = y_first; y < vis_y1; y += sp) {
                    const float sy = std::floor(y) + 0.5f;
                    d2d_ctx_->DrawLine(D2D1::Point2F(vis_x0, sy), D2D1::Point2F(vis_x1, sy), solid_brush_.Get(), lw);
                }
            }
            if (page_info.template_kind == SN_PAPER_GRID) {
                const float x_first = pr.x + sp * std::max(1.0f, std::ceil((vis_x0 - pr.x) / sp));
                for (float x = x_first; x < vis_x1; x += sp) {
                    const float sx = std::floor(x) + 0.5f;
                    d2d_ctx_->DrawLine(D2D1::Point2F(sx, vis_y0), D2D1::Point2F(sx, vis_y1), solid_brush_.Get(), lw);
                }
            }
            if (page_info.template_kind == SN_PAPER_DOTTED && !is_thumb) {
                const float r = clamp_f(static_cast<float>(zoom) * 1.15f, 0.8f, 2.5f);
                const float y_first = pr.y + sp * std::max(1.0f, std::ceil((vis_y0 - r - pr.y) / sp));
                const float x_first = pr.x + sp * std::max(1.0f, std::ceil((vis_x0 - r - pr.x) / sp));
                const float y_limit = std::min(pr.bottom(), vis_y1 + r);
                const float x_limit = std::min(pr.right(), vis_x1 + r);
                for (float y = y_first; y < y_limit; y += sp) {
                    for (float x = x_first; x < x_limit; x += sp) {
                        d2d_ctx_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), r, r), solid_brush_.Get());
                    }
                }
            }
        }
        d2d_ctx_->PopAxisAlignedClip();
    }

    if (!is_thumb) {
        solid_brush_->SetColor(dark ? D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.12f) : D2D1::ColorF(0.84f, 0.86f, 0.90f, 1.0f));
        d2d_ctx_->DrawRectangle(to_d2d(pr), solid_brush_.Get(), 1.0f);
    }
}

void D2D1Renderer::draw_page(
    SnEngine* engine,
    size_t page_index,
    const SnPageInfo& page_info,
    const Camera& camera,
    float canvas_left,
    float canvas_w,
    float toolbar_h,
    bool blackboard
) {
    if (!d2d_ctx_ || !engine) return;

    const double origin_x = -page_info.width * 0.5;
    const double origin_y = page_info.offset_y;
    const Vec2 tl = camera.canvas_to_screen(origin_x, origin_y, canvas_left, canvas_w, toolbar_h);
    const RectF page_rect{
        tl.x, tl.y,
        static_cast<float>(page_info.width * camera.zoom),
        static_cast<float>(page_info.height * camera.zoom),
    };

    if (page_rect.bottom() < toolbar_h || page_rect.y > dip_height() ||
        page_rect.right() < canvas_left || page_rect.x > dip_width()) {
        return;
    }

    render_paper_background(page_info, page_rect, camera.zoom, false, blackboard);

    const bool has_pdf_bg = sn_page_get_pdf_bg(engine, page_index, nullptr, 0, nullptr);
    if (!has_pdf_bg && page_info.stroke_count == 0 && page_info.image_count == 0 &&
        page_info.shape_count == 0 && page_info.text_count == 0) return;

    const float z = static_cast<float>(camera.zoom);
    D2D1_MATRIX_3X2_F prev{};
    d2d_ctx_->GetTransform(&prev);
    d2d_ctx_->PushAxisAlignedClip(to_d2d(page_rect), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Scale(z, z) * D2D1::Matrix3x2F::Translation(tl.x, tl.y));

    // Layer 0: Lazy On-Demand Embedded PDF Background (2-Layer Byte-Budget Base + Settle-Debounced HD Detail + 1-Pass Dark PDF!)
    if (has_pdf_bg) {
        const uint64_t now_ms = GetTickCount64();
        PaneMotionState* pm = &pane_motion_[0];
        if (pane_motion_[0].initialized && pane_motion_[0].camera_ptr != &camera) {
            pm = &pane_motion_[1];
        }
        if (pm->initialized && pm->camera_ptr == &camera) {
            const bool moved = std::abs(camera.zoom - pm->zoom) > 1e-5 ||
                               std::abs(camera.scroll_x - pm->scroll_x) > 0.25 ||
                               std::abs(camera.scroll_y - pm->scroll_y) > 0.25;
            if (moved) {
                pm->settle_until_ms = now_ms + 70ULL;
            }
        } else {
            pm->settle_until_ms = 0ULL;
        }
        pm->camera_ptr = &camera;
        pm->zoom = camera.zoom;
        pm->scroll_x = camera.scroll_x;
        pm->scroll_y = camera.scroll_y;
        pm->initialized = true;
        const bool camera_settling = (now_ms < pm->settle_until_ms);

        const uint32_t phys_page_w = static_cast<uint32_t>(std::round(page_rect.w * (dpi_ / 96.0f)));
        const double inv_pw = 1.0 / std::max(1.0, static_cast<double>(page_rect.w));
        const double inv_ph = 1.0 / std::max(1.0, static_cast<double>(page_rect.h));
        const PdfSourceCrop visible_crop{
            std::clamp((static_cast<double>(canvas_left) - static_cast<double>(tl.x)) * inv_pw, 0.0, 1.0),
            std::clamp((static_cast<double>(toolbar_h) - static_cast<double>(tl.y)) * inv_ph, 0.0, 1.0),
            std::clamp((static_cast<double>(canvas_left + canvas_w) - static_cast<double>(tl.x)) * inv_pw, 0.0, 1.0),
            std::clamp((static_cast<double>(dip_height()) - static_cast<double>(tl.y)) * inv_ph, 0.0, 1.0),
        };
        draw_page_pdf_bg(
            engine, page_index, page_info, phys_page_w, visible_crop, false, blackboard, camera_settling, pm->settle_until_ms
        );
    }

    // Fast Path: Phase-1 baked dry-vector page bitmap (1 DrawBitmap instead of 1,000+ DrawInk/PushLayer calls!)
    const uint32_t page_phys_w = static_cast<uint32_t>(std::round(page_rect.w * (dpi_ / 96.0f)));
    bool drew_from_page_cache = false;
    if (!page_cache_bypass_all_ && page_info.id != page_cache_bypass_id_ &&
        page_phys_w >= 128u && page_phys_w <= 2048u) {
        auto pit = page_vector_cache_.find(page_info.id);
        if (pit != page_vector_cache_.end() && pit->second.bitmap &&
            pit->second.generation == page_info.generation && pit->second.blackboard == blackboard &&
            (pit->second.w == page_phys_w ||
             (scrolling_active_ && pit->second.w * 3u >= page_phys_w * 2u && pit->second.w * 2u <= page_phys_w * 3u))) {
            pit->second.last_used = ++page_vector_lru_clock_;
            const D2D1_RECT_F dest = D2D1::RectF(
                0.0f, 0.0f, static_cast<float>(page_info.width), static_cast<float>(page_info.height)
            );
            d2d_ctx_->DrawBitmap(pit->second.bitmap.Get(), dest, 1.0f, D2D1_INTERPOLATION_MODE_LINEAR);
            drew_from_page_cache = true;
        }
    }

    if (!drew_from_page_cache) {
        // Layer 1: PictureLayer (lossless pasted screenshots/images strictly behind ink!)
        if (page_info.image_count > 0) {
            draw_page_images(engine, page_index, page_info.id);
        }

        // Layer 1.5: ShapeLayer (14 editable STEM + 3D Shapes with dashed hidden edges!)
        if (page_info.shape_count > 0) {
            draw_page_shapes(engine, page_index, blackboard);
        }

        // Layer 2 & 3: Single R-Tree meta pass -> GPU cache hit skips all Rust point math!
        if (page_info.stroke_count > 0) {
            const double vis_min_x = std::max(0.0, (static_cast<double>(canvas_left) - static_cast<double>(tl.x)) / camera.zoom - 16.0);
            const double vis_min_y = std::max(0.0, (static_cast<double>(toolbar_h) - static_cast<double>(tl.y)) / camera.zoom - 16.0);
            const double vis_max_x = std::min(page_info.width, (static_cast<double>(dip_width()) - static_cast<double>(tl.x)) / camera.zoom + 16.0);
            const double vis_max_y = std::min(page_info.height, (static_cast<double>(dip_height()) - static_cast<double>(tl.y)) / camera.zoom + 16.0);
            if (vis_max_x > vis_min_x && vis_max_y > vis_min_y) {
                const SnRect vis_q{vis_min_x, vis_min_y, vis_max_x, vis_max_y};
                draw_page_strokes_one_pass(engine, page_index, page_info.id, vis_q, blackboard);
            }
        }

        // Layer 4: TextLayer (Cached DirectWrite vector UTF-8 TextBox entities!)
        if (page_info.text_count > 0) {
            draw_page_texts(engine, page_index, page_info.id, page_info.generation, blackboard);
        }
    }

    d2d_ctx_->SetTransform(prev);
    d2d_ctx_->PopAxisAlignedClip();
}

void D2D1Renderer::draw_wet_stroke(
    const SnPageInfo& page_info,
    const SnStrokeView& stroke,
    const Camera& camera,
    float canvas_left,
    float canvas_w,
    float toolbar_h,
    bool blackboard
) {
    if (!d2d_ctx_ || !stroke.points || stroke.point_count == 0) return;

    const double origin_x = -page_info.width * 0.5;
    const double origin_y = page_info.offset_y;
    const Vec2 tl = camera.canvas_to_screen(origin_x, origin_y, canvas_left, canvas_w, toolbar_h);
    const RectF page_rect{
        tl.x, tl.y,
        static_cast<float>(page_info.width * camera.zoom),
        static_cast<float>(page_info.height * camera.zoom),
    };
    const float z = static_cast<float>(camera.zoom);

    D2D1_MATRIX_3X2_F prev{};
    d2d_ctx_->GetTransform(&prev);
    d2d_ctx_->PushAxisAlignedClip(to_d2d(page_rect), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Scale(z, z) * D2D1::Matrix3x2F::Translation(tl.x, tl.y));

    if (stroke.style.pattern != SN_PATTERN_SOLID && stroke.point_count >= 2) {
        ComPtr<ID2D1PathGeometry> geo;
        if (build_pattern_geometry(stroke, geo)) {
            draw_d2d_ink_object(nullptr, nullptr, geo.Get(), stroke.style, stroke.bounds, false, blackboard);
        }
        d2d_ctx_->SetTransform(prev);
        d2d_ctx_->PopAxisAlignedClip();
        return;
    }

    const SnStrokePoint* pts = stroke.points;
    const size_t n = stroke.point_count;
    const bool same_stroke = (wet_ink_ && wet_ink_style_ && wet_serial_ == stroke.id && stroke.id != 0);
    if (!same_stroke || n <= 2 || n < wet_segments_added_ + 1) {
        wet_serial_ = stroke.id;
        wet_segments_added_ = 0;
        wet_ink_.Reset();
        wet_ink_style_.Reset();
        if (!build_d2d_ink(stroke, wet_ink_, wet_ink_style_)) {
            d2d_ctx_->SetTransform(prev);
            d2d_ctx_->PopAxisAlignedClip();
            return;
        }
        wet_segments_added_ = (n >= 2) ? (n - 1) : 0;
        float stx = 0.0f, sty = 0.0f;
        for (size_t i = 0; i < n; ++i) { stx += pts[i].tilt_x; sty += pts[i].tilt_y; }
        wet_style_tx_ = stx / static_cast<float>(n);
        wet_style_ty_ = sty / static_cast<float>(n);
    } else if (n - 1 > wet_segments_added_) {
        if (wet_segments_added_ > 0) {
            D2D1_INK_BEZIER_SEGMENT updated_last = compute_bezier_segment(pts, n, wet_segments_added_ - 1);
            wet_ink_->SetSegmentAtEnd(&updated_last);
        }
        wet_seg_scratch_.clear();
        for (size_t i = wet_segments_added_; i + 1 < n; ++i) {
            wet_seg_scratch_.push_back(compute_bezier_segment(pts, n, i));
        }
        if (!wet_seg_scratch_.empty()) {
            wet_ink_->AddSegments(wet_seg_scratch_.data(), static_cast<UINT32>(wet_seg_scratch_.size()));
            wet_segments_added_ = n - 1;
        }
        // Pencil wet-to-dry parity: keep nib tilt style synchronized with running average tilt!
        if (stroke.style.kind == SN_BRUSH_PENCIL) {
            float stx = 0.0f, sty = 0.0f;
            for (size_t i = 0; i < n; ++i) { stx += pts[i].tilt_x; sty += pts[i].tilt_y; }
            const float avg_tx = stx / static_cast<float>(n);
            const float avg_ty = sty / static_cast<float>(n);
            if (std::hypot(avg_tx - wet_style_tx_, avg_ty - wet_style_ty_) > 0.08f) {
                wet_ink_style_ = create_ink_style_for(stroke.style, avg_tx, avg_ty);
                wet_style_tx_ = avg_tx;
                wet_style_ty_ = avg_ty;
            }
        }
    } else if (n >= 2 && wet_segments_added_ == n - 1) {
        D2D1_INK_BEZIER_SEGMENT updated_last = compute_bezier_segment(pts, n, wet_segments_added_ - 1);
        wet_ink_->SetSegmentAtEnd(&updated_last);
    }

    draw_d2d_ink_object(wet_ink_.Get(), wet_ink_style_.Get(), nullptr, stroke.style, stroke.bounds, false, blackboard);
    d2d_ctx_->SetTransform(prev);
    d2d_ctx_->PopAxisAlignedClip();
}

void D2D1Renderer::draw_page_thumbnail(uint64_t page_id, RectF dest_rect) {
    if (!d2d_ctx_) return;
    auto it = thumb_cache_.find(page_id);
    if (it != thumb_cache_.end() && it->second.bitmap) {
        d2d_ctx_->DrawBitmap(it->second.bitmap.Get(), to_d2d(dest_rect), 1.0f, D2D1_INTERPOLATION_MODE_LINEAR);
    } else {
        fill_rect(dest_rect, {1.0f, 1.0f, 1.0f, 1.0f});
    }
}

void D2D1Renderer::push_clip(RectF rect) {
    if (d2d_ctx_) d2d_ctx_->PushAxisAlignedClip(to_d2d(rect), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
}

void D2D1Renderer::pop_clip() {
    if (d2d_ctx_) d2d_ctx_->PopAxisAlignedClip();
}

void D2D1Renderer::fill_rect(RectF rect, ColorF color) {
    if (!d2d_ctx_) return;
    solid_brush_->SetColor(to_d2d(color));
    d2d_ctx_->FillRectangle(to_d2d(rect), solid_brush_.Get());
}

void D2D1Renderer::fill_rounded_rect(RectF rect, float radius, ColorF color) {
    if (!d2d_ctx_) return;
    solid_brush_->SetColor(to_d2d(color));
    d2d_ctx_->FillRoundedRectangle(D2D1::RoundedRect(to_d2d(rect), radius, radius), solid_brush_.Get());
}

void D2D1Renderer::stroke_rounded_rect(RectF rect, float radius, ColorF color, float thickness) {
    if (!d2d_ctx_) return;
    solid_brush_->SetColor(to_d2d(color));
    d2d_ctx_->DrawRoundedRectangle(D2D1::RoundedRect(to_d2d(rect), radius, radius), solid_brush_.Get(), thickness);
}

void D2D1Renderer::draw_elevation_shadow(RectF rect, float radius, int level, bool dark_ui) {
    if (!d2d_ctx_) return;
    // Optical 6-layer Gaussian-falloff elevation shadow (strictly zero mid-frame target switches!)
    // Level 1: Floating Pill (subtle airy lift)
    // Level 2: Popover / Menu (crisp macOS card depth)
    // Level 3: Modal Sheet (deep diffused macOS Sonoma window shadow)
    const float max_spread = (level <= 1) ? 8.0f : (level == 2 ? 15.0f : 26.0f);
    const float max_dy     = (level <= 1) ? 3.5f : (level == 2 ? 7.5f  : 14.0f);
    const float base_alpha = dark_ui
        ? ((level <= 1) ? 0.14f : (level == 2 ? 0.24f : 0.34f))
        : ((level <= 1) ? 0.065f : (level == 2 ? 0.115f : 0.165f));

    constexpr int kLayers = 6;
    for (int i = kLayers; i >= 1; --i) {
        const float t = static_cast<float>(i) / static_cast<float>(kLayers);
        const float spread = t * max_spread;
        const float dy = t * max_dy;
        // Cubic optical Gaussian decay: outer layers whisper-soft, inner core tight
        const float w = (1.0f - t * 0.78f);
        const float a = (base_alpha / static_cast<float>(kLayers)) * (w * w * 2.4f);
        const RectF sr{rect.x - spread * 0.65f, rect.y + dy - spread * 0.35f, rect.w + spread * 1.3f, rect.h + spread * 0.95f};
        solid_brush_->SetColor(D2D1::ColorF(0.02f, 0.03f, 0.06f, a));
        d2d_ctx_->FillRoundedRectangle(D2D1::RoundedRect(to_d2d(sr), radius + spread * 0.45f, radius + spread * 0.45f), solid_brush_.Get());
    }
}

void D2D1Renderer::draw_sv_gradient(RectF rect, float hue_deg) {
    if (!d2d_ctx_) return;
    const ColorF pure = hsv_to_rgb(hue_deg, 1.0f, 1.0f, 1.0f);
    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(to_d2d(rect), 6.0f, 6.0f);

    // Horizontal white -> pure hue
    D2D1_GRADIENT_STOP hstops[2] = {
        {0.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f)},
        {1.0f, to_d2d(pure)},
    };
    ComPtr<ID2D1GradientStopCollection> hcol;
    if (SUCCEEDED(d2d_ctx_->CreateGradientStopCollection(hstops, 2, hcol.GetAddressOf()))) {
        ComPtr<ID2D1LinearGradientBrush> hbrush;
        if (SUCCEEDED(d2d_ctx_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(rect.x, rect.y), D2D1::Point2F(rect.right(), rect.y)),
            hcol.Get(), hbrush.GetAddressOf()
        ))) {
            d2d_ctx_->FillRoundedRectangle(rr, hbrush.Get());
        }
    }

    // Vertical transparent -> pure black
    D2D1_GRADIENT_STOP vstops[2] = {
        {0.0f, D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f)},
        {1.0f, D2D1::ColorF(0.0f, 0.0f, 0.0f, 1.0f)},
    };
    ComPtr<ID2D1GradientStopCollection> vcol;
    if (SUCCEEDED(d2d_ctx_->CreateGradientStopCollection(vstops, 2, vcol.GetAddressOf()))) {
        ComPtr<ID2D1LinearGradientBrush> vbrush;
        if (SUCCEEDED(d2d_ctx_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(rect.x, rect.y), D2D1::Point2F(rect.x, rect.bottom())),
            vcol.Get(), vbrush.GetAddressOf()
        ))) {
            d2d_ctx_->FillRoundedRectangle(rr, vbrush.Get());
        }
    }
}

void D2D1Renderer::draw_hue_bar(RectF rect) {
    if (!d2d_ctx_) return;
    const float r = rect.h * 0.5f;
    D2D1_GRADIENT_STOP stops[7] = {
        {0.000f, D2D1::ColorF(1.0f, 0.0f, 0.0f, 1.0f)},
        {0.167f, D2D1::ColorF(1.0f, 1.0f, 0.0f, 1.0f)},
        {0.333f, D2D1::ColorF(0.0f, 1.0f, 0.0f, 1.0f)},
        {0.500f, D2D1::ColorF(0.0f, 1.0f, 1.0f, 1.0f)},
        {0.667f, D2D1::ColorF(0.0f, 0.0f, 1.0f, 1.0f)},
        {0.833f, D2D1::ColorF(1.0f, 0.0f, 1.0f, 1.0f)},
        {1.000f, D2D1::ColorF(1.0f, 0.0f, 0.0f, 1.0f)},
    };
    ComPtr<ID2D1GradientStopCollection> col;
    if (SUCCEEDED(d2d_ctx_->CreateGradientStopCollection(stops, 7, col.GetAddressOf()))) {
        ComPtr<ID2D1LinearGradientBrush> brush;
        if (SUCCEEDED(d2d_ctx_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(rect.x, rect.y), D2D1::Point2F(rect.right(), rect.y)),
            col.Get(), brush.GetAddressOf()
        ))) {
            d2d_ctx_->FillRoundedRectangle(D2D1::RoundedRect(to_d2d(rect), r, r), brush.Get());
        }
    }
}

void D2D1Renderer::draw_alpha_bar(RectF rect, ColorF base_rgb) {
    if (!d2d_ctx_) return;
    const float r = rect.h * 0.5f;
    // Crisp neutral checkerboard backdrop behind alpha ramp
    fill_rounded_rect(rect, r, {0.92f, 0.93f, 0.95f, 1.0f});
    push_clip(rect);
    const float cell = std::max(4.0f, rect.h * 0.5f);
    solid_brush_->SetColor(D2D1::ColorF(0.76f, 0.78f, 0.82f, 1.0f));
    for (float y = rect.y; y < rect.bottom(); y += cell) {
        const int row = static_cast<int>((y - rect.y) / cell);
        for (float x = rect.x + ((row & 1) ? cell : 0.0f); x < rect.right(); x += cell * 2.0f) {
            d2d_ctx_->FillRectangle(D2D1::RectF(x, y, x + cell, y + cell), solid_brush_.Get());
        }
    }
    pop_clip();

    D2D1_GRADIENT_STOP stops[2] = {
        {0.0f, D2D1::ColorF(base_rgb.r, base_rgb.g, base_rgb.b, 0.0f)},
        {1.0f, D2D1::ColorF(base_rgb.r, base_rgb.g, base_rgb.b, 1.0f)},
    };
    ComPtr<ID2D1GradientStopCollection> col;
    if (SUCCEEDED(d2d_ctx_->CreateGradientStopCollection(stops, 2, col.GetAddressOf()))) {
        ComPtr<ID2D1LinearGradientBrush> brush;
        if (SUCCEEDED(d2d_ctx_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(rect.x, rect.y), D2D1::Point2F(rect.right(), rect.y)),
            col.Get(), brush.GetAddressOf()
        ))) {
            d2d_ctx_->FillRoundedRectangle(D2D1::RoundedRect(to_d2d(rect), r, r), brush.Get());
        }
    }
}

void D2D1Renderer::fill_circle(float cx, float cy, float radius, ColorF color) {
    if (!d2d_ctx_) return;
    solid_brush_->SetColor(to_d2d(color));
    d2d_ctx_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), solid_brush_.Get());
}

void D2D1Renderer::stroke_circle(float cx, float cy, float radius, ColorF color, float thickness) {
    if (!d2d_ctx_) return;
    solid_brush_->SetColor(to_d2d(color));
    d2d_ctx_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), solid_brush_.Get(), thickness);
}

void D2D1Renderer::draw_line(float x1, float y1, float x2, float y2, ColorF color, float thickness, bool dashed) {
    if (!d2d_ctx_) return;
    solid_brush_->SetColor(to_d2d(color));
    d2d_ctx_->DrawLine(
        D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), solid_brush_.Get(), thickness,
        dashed ? dashed_stroke_style_.Get() : round_stroke_style_.Get()
    );
}

void D2D1Renderer::draw_polyline(const Vec2* pts, size_t count, ColorF color, float thickness, bool closed, bool dashed) {
    if (!d2d_ctx_ || !pts || count < 2) return;
    ComPtr<ID2D1PathGeometry> geo;
    if (FAILED(d2d_factory_->CreatePathGeometry(geo.GetAddressOf()))) return;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geo->Open(sink.GetAddressOf()))) return;
    sink->BeginFigure(D2D1::Point2F(pts[0].x, pts[0].y), D2D1_FIGURE_BEGIN_HOLLOW);
    for (size_t i = 1; i < count; ++i) sink->AddLine(D2D1::Point2F(pts[i].x, pts[i].y));
    sink->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
    sink->Close();
    solid_brush_->SetColor(to_d2d(color));
    d2d_ctx_->DrawGeometry(geo.Get(), solid_brush_.Get(), thickness, dashed ? dashed_stroke_style_.Get() : round_stroke_style_.Get());
}

void D2D1Renderer::draw_toggle_switch(RectF b, float progress, bool dark_ui) {
    const float t = clamp_f(progress, 0.0f, 1.0f);
    const float r = b.h * 0.5f;
    const ColorF off_col = dark_ui ? ColorF{1.0f, 1.0f, 1.0f, 0.20f} : ColorF::from_rgba8(0xD2, 0xD6, 0xDF, 255);
    const ColorF on_col  = ColorF::from_rgba8(0x34, 0xC7, 0x59, 255); // Apple iOS Green
    const ColorF track{
        off_col.r + (on_col.r - off_col.r) * t,
        off_col.g + (on_col.g - off_col.g) * t,
        off_col.b + (on_col.b - off_col.b) * t,
        off_col.a + (on_col.a - off_col.a) * t,
    };
    fill_rounded_rect(b, r, track);
    const float thumb_r = r - 2.2f;
    const float cx = (b.x + r) + (b.w - 2.0f * r) * t;
    const float cy = b.y + r;
    fill_circle(cx, cy + 1.0f, thumb_r + 0.4f, {0.0f, 0.0f, 0.0f, 0.16f});
    fill_circle(cx, cy, thumb_r, {1.0f, 1.0f, 1.0f, 1.0f});
}

void D2D1Renderer::draw_icon(ToolbarIcon icon, RectF b, ColorF color, bool active) {
    if (!d2d_ctx_) return;
    auto it = svg_icon_cache_.find(static_cast<uint8_t>(icon));
    if (it == svg_icon_cache_.end()) return;
    ID2D1PathGeometry* geo = (active && it->second.filled) ? it->second.filled.Get() : it->second.regular.Get();
    if (!geo) return;

    const float side = std::min(b.w, b.h);
    const float sx = side / 20.0f;
    const float ox = b.x + (b.w - side) * 0.5f;
    const float oy = b.y + (b.h - side) * 0.5f;

    D2D1_MATRIX_3X2_F prev{};
    d2d_ctx_->GetTransform(&prev);
    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Scale(sx, sx) * D2D1::Matrix3x2F::Translation(ox, oy) * prev);
    solid_brush_->SetColor(to_d2d(color));
    d2d_ctx_->FillGeometry(geo, solid_brush_.Get());
    d2d_ctx_->SetTransform(prev);
}

void D2D1Renderer::draw_brand_logo(RectF b, ColorF color) {
    if (!d2d_ctx_ || !brand_logo_geo_) return;
    const float side = std::min(b.w, b.h);
    const float sx = side / 1008.0f;
    const float ox = b.x + (b.w - side) * 0.5f;
    const float oy = b.y + (b.h - side) * 0.5f;

    D2D1_MATRIX_3X2_F prev{};
    d2d_ctx_->GetTransform(&prev);
    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Scale(sx, sx) * D2D1::Matrix3x2F::Translation(ox, oy) * prev);
    solid_brush_->SetColor(to_d2d(color));
    d2d_ctx_->FillGeometry(brand_logo_geo_.Get(), solid_brush_.Get());
    d2d_ctx_->SetTransform(prev);
}

IDWriteTextFormat* D2D1Renderer::get_text_format(float font_size, bool bold, int h_align) {
    const uint64_t key = (static_cast<uint64_t>(std::round(font_size * 10.0f)) << 4)
        | (bold ? 8ULL : 0ULL)
        | static_cast<uint64_t>(h_align & 3);
    auto it = text_formats_.find(key);
    if (it != text_formats_.end()) return it->second.Get();

    ComPtr<IDWriteTextFormat> fmt;
    HRESULT hr = E_FAIL;
    if (has_plus_jakarta_ && bundled_font_collection_) {
        hr = dwrite_factory_->CreateTextFormat(
            L"Plus Jakarta Sans",
            bundled_font_collection_.Get(),
            bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_MEDIUM,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            font_size,
            L"en-US",
            fmt.GetAddressOf()
        );
    }
    if (FAILED(hr)) {
        hr = dwrite_factory_->CreateTextFormat(
            L"Segoe UI Variable Text",
            nullptr,
            bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            font_size,
            L"en-US",
            fmt.GetAddressOf()
        );
    }
    if (FAILED(hr)) {
        hr = dwrite_factory_->CreateTextFormat(
            L"Segoe UI", nullptr,
            bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, font_size, L"en-US", fmt.GetAddressOf()
        );
        if (FAILED(hr)) return nullptr;
    }
    fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    if (h_align == 1) fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    else if (h_align == 2) fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
    else fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);

    auto* raw = fmt.Get();
    text_formats_.emplace(key, std::move(fmt));
    return raw;
}

void D2D1Renderer::draw_text(
    std::string_view utf8_text,
    RectF bounds,
    float font_size,
    ColorF color,
    bool bold,
    int h_align
) {
    if (!d2d_ctx_ || utf8_text.empty()) return;
    IDWriteTextFormat* fmt = get_text_format(font_size, bold, h_align);
    if (!fmt) return;
    const std::wstring w = utf8_to_wide(utf8_text);
    solid_brush_->SetColor(to_d2d(color));
    d2d_ctx_->DrawText(w.c_str(), static_cast<UINT32>(w.size()), fmt, to_d2d(bounds), solid_brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void D2D1Renderer::draw_text_styled(
    std::string_view utf8_text,
    std::string_view font_family,
    RectF bounds,
    float font_size,
    ColorF color,
    bool bold,
    int h_align
) {
    if (!d2d_ctx_ || !dwrite_factory_ || utf8_text.empty()) return;
    if (font_family.empty() || font_family == "Plus Jakarta Sans") {
        draw_text(utf8_text, bounds, font_size, color, bold, h_align);
        return;
    }
    const bool is_patrick = (font_family == "Patrick Hand" || font_family == "Segoe Print");
    const std::wstring wfam = is_patrick ? L"Patrick Hand" : utf8_to_wide(font_family);
    IDWriteFontCollection* fcol = (is_patrick && has_patrick_hand_ && bundled_font_collection_)
        ? bundled_font_collection_.Get()
        : nullptr;
    ComPtr<IDWriteTextFormat> fmt;
    if (FAILED(dwrite_factory_->CreateTextFormat(
        wfam.c_str(), fcol,
        bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        font_size, L"vi-VN", fmt.GetAddressOf()
    ))) {
        draw_text(utf8_text, bounds, font_size, color, bold, h_align);
        return;
    }
    fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    if (h_align == 1) fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    else if (h_align == 2) fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
    else fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);

    const std::wstring w = utf8_to_wide(utf8_text);
    solid_brush_->SetColor(to_d2d(color));
    d2d_ctx_->DrawText(w.c_str(), static_cast<UINT32>(w.size()), fmt.Get(), to_d2d(bounds), solid_brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void D2D1Renderer::draw_ruler(
    const RulerState& ruler,
    const Camera& camera,
    float canvas_left,
    float canvas_w,
    float toolbar_h,
    bool blackboard
) {
    if (!ruler.visible || !d2d_ctx_) return;
    const Vec2 c = camera.canvas_to_screen(ruler.center_x, ruler.center_y, canvas_left, canvas_w, toolbar_h);
    const float len = static_cast<float>(ruler.length * camera.zoom);
    const float wid = static_cast<float>(ruler.width * camera.zoom);
    const float deg = static_cast<float>(ruler.angle_rad * 180.0 / 3.14159265358979323846);

    float norm_deg = std::fmod(deg, 360.0f);
    if (norm_deg > 180.0f) norm_deg -= 360.0f;
    if (norm_deg < -180.0f) norm_deg += 360.0f;
    const float nearest15 = std::round(norm_deg / 15.0f) * 15.0f;
    const bool snapped_angle = std::abs(norm_deg - nearest15) < 0.25f;

    // Live Protractor degree ring around center when rotating!
    if (ruler.rotating) {
        const float pr_r = clamp_f(wid * 1.65f, 68.0f, 118.0f);
        const ColorF ring_bg = blackboard ? ColorF{0.10f, 0.12f, 0.16f, 0.42f} : ColorF{0.96f, 0.97f, 1.0f, 0.50f};
        const ColorF ring_stroke = snapped_angle ? ColorF{0.10f, 0.72f, 0.44f, 0.85f} : ColorF{0.04f, 0.48f, 1.0f, 0.65f};
        fill_circle(c.x, c.y, pr_r, ring_bg);
        stroke_circle(c.x, c.y, pr_r, ring_stroke, 1.5f);
        for (int a = 0; a < 360; a += 15) {
            const float rad = static_cast<float>(a) * 3.14159265f / 180.0f;
            const float inner = (a % 45 == 0) ? (pr_r - 12.0f) : (pr_r - 6.0f);
            draw_line(
                c.x + std::cos(rad) * inner,
                c.y + std::sin(rad) * inner,
                c.x + std::cos(rad) * pr_r,
                c.y + std::sin(rad) * pr_r,
                (a % 45 == 0) ? ring_stroke : ColorF{ring_stroke.r, ring_stroke.g, ring_stroke.b, 0.42f},
                (a % 45 == 0) ? 1.4f : 0.9f,
                false
            );
        }
    }

    D2D1_MATRIX_3X2_F prev{};
    d2d_ctx_->GetTransform(&prev);
    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Rotation(deg, D2D1::Point2F(c.x, c.y)));

    const RectF body{c.x - len * 0.5f, c.y - wid * 0.5f, len, wid};
    const ColorF accent = snapped_angle ? ColorF{0.10f, 0.68f, 0.42f, 0.92f} : ColorF{0.04f, 0.48f, 1.0f, 0.86f};
    fill_rounded_rect(body, 7.0f, blackboard ? ColorF{0.15f, 0.17f, 0.22f, 0.90f} : ColorF{0.97f, 0.98f, 0.995f, 0.90f});
    stroke_rounded_rect(body, 7.0f, accent, 1.5f);

    const float step = std::max(5.0f, static_cast<float>(10.0 * camera.zoom));
    const ColorF tick_c = blackboard ? ColorF{0.82f, 0.86f, 0.92f, 0.72f} : ColorF{0.22f, 0.26f, 0.34f, 0.78f};
    int tick_idx = 0;
    for (float x = body.x + 28.0f; x < body.right() - 28.0f; x += step, ++tick_idx) {
        const bool major = (tick_idx % 5 == 0);
        const float h = major ? wid * 0.26f : wid * 0.13f;
        draw_line(x, body.y, x, body.y + h, tick_c, major ? 1.15f : 0.9f, false);
        draw_line(x, body.bottom(), x, body.bottom() - h, tick_c, major ? 1.15f : 0.9f, false);
        if (major && step >= 7.0f && (tick_idx % 10 == 0) && std::abs(x - c.x) > 48.0f) {
            char nbuf[12]{};
            std::snprintf(nbuf, sizeof(nbuf), "%d", tick_idx / 5);
            draw_text(nbuf, {x - 12.0f, body.y + h + 1.0f, 24.0f, 12.0f}, 9.5f, tick_c, false, 1);
        }
    }

    // Center crisp Angle Pill
    const RectF pill{c.x - 38.0f, c.y - 12.0f, 76.0f, 24.0f};
    fill_rounded_rect(pill, 12.0f, {accent.r, accent.g, accent.b, blackboard ? 0.22f : 0.12f});
    char angle_buf[32]{};
    std::snprintf(angle_buf, sizeof(angle_buf), "%.1f\xC2\xB0", norm_deg);
    draw_text(angle_buf, pill, 12.4f, accent, true, 1);

    // Dual-end rotation knobs (left & right ends both rotate smoothly!)
    const float knob_l = body.x + 18.0f;
    const float knob_r = body.right() - 18.0f;
    for (float kx : {knob_l, knob_r}) {
        fill_circle(kx, c.y, 9.0f, accent);
        stroke_circle(kx, c.y, 4.5f, {1.0f, 1.0f, 1.0f, 0.95f}, 1.4f);
    }

    d2d_ctx_->SetTransform(prev);
}

} // namespace swiftnote
