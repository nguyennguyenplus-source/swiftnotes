#include "platform/linux/linux_renderer.hpp"
#include "platform/linux/linux_pdf.hpp"
#include "platform/win32/fluent_icons_data.hpp"

#include <fontconfig/fontconfig.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace swiftnote {

namespace {

uint64_t steady_now_ms_linux() noexcept {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

constexpr double kPi = 3.14159265358979323846;

inline float clamp_f(float v, float lo, float hi) noexcept {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline void set_color(cairo_t* cr, ColorF c) noexcept {
    cairo_set_source_rgba(cr, c.r, c.g, c.b, c.a);
}

ColorF adapt_color_for_blackboard(SnColor c, bool blackboard) noexcept {
    ColorF f = ColorF::from_sn(c);
    if (!blackboard) return f;
    const float lum = 0.299f * f.r + 0.587f * f.g + 0.114f * f.b;
    const float max_c = std::max({f.r, f.g, f.b});
    const float min_c = std::min({f.r, f.g, f.b});
    const float sat = max_c - min_c;
    if (lum < 0.36f && sat < 0.22f) {
        return {0.95f, 0.96f, 0.98f, f.a};
    }
    if (lum < 0.42f) {
        const float boost = 0.34f;
        return {
            std::min(1.0f, f.r + boost),
            std::min(1.0f, f.g + boost),
            std::min(1.0f, f.b + boost),
            f.a,
        };
    }
    return f;
}

void rounded_rect_path(cairo_t* cr, RectF r, float radius) noexcept {
    const double rad = std::min<double>(radius, std::min(r.w, r.h) * 0.5);
    const double x = r.x;
    const double y = r.y;
    const double w = r.w;
    const double h = r.h;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - rad, y + rad, rad, -kPi * 0.5, 0.0);
    cairo_arc(cr, x + w - rad, y + h - rad, rad, 0.0, kPi * 0.5);
    cairo_arc(cr, x + rad, y + h - rad, rad, kPi * 0.5, kPi);
    cairo_arc(cr, x + rad, y + rad, rad, kPi, kPi * 1.5);
    cairo_close_path(cr);
}

ColorF hsv_to_rgb(float h_deg, float s, float v) noexcept {
    const float h = std::fmod(std::max(0.0f, h_deg), 360.0f) / 60.0f;
    const float c = v * s;
    const float x = c * (1.0f - std::abs(std::fmod(h, 2.0f) - 1.0f));
    const float m = v - c;
    float r = 0, g = 0, b = 0;
    if (h < 1.0f)      { r = c; g = x; b = 0; }
    else if (h < 2.0f) { r = x; g = c; b = 0; }
    else if (h < 3.0f) { r = 0; g = c; b = x; }
    else if (h < 4.0f) { r = 0; g = x; b = c; }
    else if (h < 5.0f) { r = x; g = 0; b = c; }
    else               { r = c; g = 0; b = x; }
    return {r + m, g + m, b + m, 1.0f};
}

cairo_surface_t* create_surface_from_bgra(uint32_t w, uint32_t h, const std::vector<uint8_t>& bgra, bool invert_smart_dark) {
    if (w == 0 || h == 0 || bgra.size() < static_cast<size_t>(w) * h * 4u) return nullptr;
    cairo_surface_t* surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, static_cast<int>(w), static_cast<int>(h));
    if (cairo_surface_status(surf) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surf);
        return nullptr;
    }
    const int stride = cairo_image_surface_get_stride(surf);
    unsigned char* dst = cairo_image_surface_get_data(surf);
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* src_row = bgra.data() + static_cast<size_t>(y) * w * 4u;
        uint8_t* dst_row = dst + static_cast<size_t>(y) * static_cast<size_t>(stride);
        if (!invert_smart_dark) {
            std::memcpy(dst_row, src_row, static_cast<size_t>(w) * 4u);
        } else {
            // Smart Dark blackboard inversion: soft charcoal paper (#181B22) preserving ink contrast!
            for (uint32_t x = 0; x < w; ++x) {
                const uint8_t b = src_row[x * 4 + 0];
                const uint8_t g = src_row[x * 4 + 1];
                const uint8_t r = src_row[x * 4 + 2];
                const uint8_t a = src_row[x * 4 + 3];
                dst_row[x * 4 + 0] = static_cast<uint8_t>(std::min<int>(255, 28 + (255 - b) * 212 / 255));
                dst_row[x * 4 + 1] = static_cast<uint8_t>(std::min<int>(255, 25 + (255 - g) * 214 / 255));
                dst_row[x * 4 + 2] = static_cast<uint8_t>(std::min<int>(255, 22 + (255 - r) * 216 / 255));
                dst_row[x * 4 + 3] = a;
            }
        }
    }
    cairo_surface_mark_dirty(surf);
    return surf;
}

cairo_surface_t* create_dark_surface_from_light(cairo_surface_t* light) {
    if (!light) return nullptr;
    const int w = cairo_image_surface_get_width(light);
    const int h = cairo_image_surface_get_height(light);
    if (w <= 0 || h <= 0) return nullptr;
    cairo_surface_flush(light);
    cairo_surface_t* dark = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (cairo_surface_status(dark) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(dark);
        return nullptr;
    }
    const int s_stride = cairo_image_surface_get_stride(light);
    const int d_stride = cairo_image_surface_get_stride(dark);
    const unsigned char* src = cairo_image_surface_get_data(light);
    unsigned char* dst = cairo_image_surface_get_data(dark);
    for (int y = 0; y < h; ++y) {
        const uint8_t* src_row = src + static_cast<size_t>(y) * static_cast<size_t>(s_stride);
        uint8_t* dst_row = dst + static_cast<size_t>(y) * static_cast<size_t>(d_stride);
        for (int x = 0; x < w; ++x) {
            const uint8_t b = src_row[x * 4 + 0];
            const uint8_t g = src_row[x * 4 + 1];
            const uint8_t r = src_row[x * 4 + 2];
            const uint8_t a = src_row[x * 4 + 3];
            dst_row[x * 4 + 0] = static_cast<uint8_t>(std::min<int>(255, 28 + (255 - b) * 212 / 255));
            dst_row[x * 4 + 1] = static_cast<uint8_t>(std::min<int>(255, 25 + (255 - g) * 214 / 255));
            dst_row[x * 4 + 2] = static_cast<uint8_t>(std::min<int>(255, 22 + (255 - r) * 216 / 255));
            dst_row[x * 4 + 3] = a;
        }
    }
    cairo_surface_mark_dirty(dark);
    return dark;
}

const char* pick_icon_path(ToolbarIcon icon, bool active) noexcept {
    using namespace swiftnote::icons;
    const auto pick = [active](const FluentIconPaths& p) -> const char* {
        return active ? p.filled : p.regular;
    };
    switch (icon) {
    case ToolbarIcon::Menu:            return pick(kMenu);
    case ToolbarIcon::ChevronDown:     return pick(kChevronDown);
    case ToolbarIcon::Sidebar:         return pick(kSidebar);
    case ToolbarIcon::Save:            return pick(kSave);
    case ToolbarIcon::Undo:            return pick(kUndo);
    case ToolbarIcon::Redo:            return pick(kRedo);
    case ToolbarIcon::Paste:           return pick(kPaste);
    case ToolbarIcon::Blackboard:      return pick(kBlackboard);
    case ToolbarIcon::Paper:           return pick(kPaper);
    case ToolbarIcon::AddPage:         return pick(kAddPage);
    case ToolbarIcon::Settings:        return pick(kSettings);
    case ToolbarIcon::PenNib:          return pick(kPenNib);
    case ToolbarIcon::InkModeFreehand: return pick(kInkFree);
    case ToolbarIcon::InkModeLine:     return pick(kInkLine);
    case ToolbarIcon::InkModeShape:    return pick(kInkShape);
    case ToolbarIcon::Eraser:          return pick(kEraser);
    case ToolbarIcon::Ruler:           return pick(kRuler);
    case ToolbarIcon::Lasso:           return pick(kLasso);
    case ToolbarIcon::LaserEye:        return pick(kLaser);
    case ToolbarIcon::Select:          return pick(kSelect);
    case ToolbarIcon::Shapes:          return pick(kInkShape);
    case ToolbarIcon::Text:            return pick(kText);
    case ToolbarIcon::Crop:            return pick(kCrop);
    case ToolbarIcon::Duplicate:       return pick(kDuplicate);
    case ToolbarIcon::Trash:           return pick(kTrash);
    case ToolbarIcon::Plus:            return pick(kPlus);
    case ToolbarIcon::Close:           return pick(kClose);
    case ToolbarIcon::Check:           return pick(kCheck);
    case ToolbarIcon::Color:           return pick(kColor);
    case ToolbarIcon::Keyboard:        return pick(kKeyboard);
    case ToolbarIcon::Canvas:          return pick(kCanvas);
    }
    return nullptr;
}

std::string build_bullet_prefix_text(std::string_view utf8_text, bool bullet_list) {
    if (!bullet_list) return std::string(utf8_text);
    std::string out;
    out.reserve(utf8_text.size() + 32);
    out += "\xE2\x80\xA2 ";
    for (char c : utf8_text) {
        out.push_back(c);
        if (c == '\n') out += "\xE2\x80\xA2 ";
    }
    return out;
}

// Locale-independent ASCII decimal float parser (immune to LC_NUMERIC=vi_VN.UTF-8 / de_DE / fr_FR).
bool parse_ascii_double(const char*& p, double& out) noexcept {
    while (*p && (*p == ' ' || *p == ',' || *p == '\t' || *p == '\n' || *p == '\r')) ++p;
    const char* start = p;
    bool neg = false;
    if (*p == '-') {
        neg = true;
        ++p;
    } else if (*p == '+') {
        ++p;
    }

    bool any_digit = false;
    double val = 0.0;
    while (*p >= '0' && *p <= '9') {
        val = val * 10.0 + static_cast<double>(*p - '0');
        any_digit = true;
        ++p;
    }
    if (*p == '.') {
        ++p;
        double frac = 0.1;
        while (*p >= '0' && *p <= '9') {
            val += static_cast<double>(*p - '0') * frac;
            frac *= 0.1;
            any_digit = true;
            ++p;
        }
    }
    if (!any_digit) {
        p = start;
        return false;
    }
    if (*p == 'e' || *p == 'E') {
        const char* exp_start = p;
        ++p;
        bool exp_neg = false;
        if (*p == '-') {
            exp_neg = true;
            ++p;
        } else if (*p == '+') {
            ++p;
        }
        int exp_val = 0;
        bool exp_digits = false;
        while (*p >= '0' && *p <= '9') {
            if (exp_val < 308) exp_val = exp_val * 10 + (*p - '0');
            exp_digits = true;
            ++p;
        }
        if (exp_digits) {
            val *= std::pow(10.0, exp_neg ? -exp_val : exp_val);
        } else {
            p = exp_start;
        }
    }
    out = neg ? -val : val;
    return true;
}

struct CubicInkSeg {
    double c1x, c1y, c1r;
    double c2x, c2y, c2r;
    double p1x, p1y, p1r;
};

// Exact port of Windows D2D1Renderer::compute_bezier_segment() for 100% cross-platform ink parity:
// Corner-preserving Catmull-Rom cubic Bezier with sharp cusp detection (cos < 0.35) and tangent clamping.
inline CubicInkSeg compute_catmull_rom_segment(const SnStrokePoint* pts, size_t n, size_t i) noexcept {
    const SnStrokePoint& pm = (i == 0) ? pts[0] : pts[i - 1];
    const SnStrokePoint& p0 = pts[i];
    const SnStrokePoint& p1 = pts[i + 1];
    const SnStrokePoint& p2 = (i + 2 < n) ? pts[i + 2] : pts[n - 1];

    const double dx = p1.x - p0.x;
    const double dy = p1.y - p0.y;
    const double seg_len = std::sqrt(dx * dx + dy * dy);
    const double max_t = seg_len * 0.45;

    bool sharp_start = false;
    if (i > 0 && seg_len > 1e-4) {
        const double ix = p0.x - pm.x;
        const double iy = p0.y - pm.y;
        const double ilen = std::sqrt(ix * ix + iy * iy);
        if (ilen > 1e-4) {
            const double cos_a = (ix * dx + iy * dy) / (ilen * seg_len);
            if (cos_a < 0.35) sharp_start = true;
        }
    }

    bool sharp_end = false;
    if (i + 2 < n && seg_len > 1e-4) {
        const double ox = p2.x - p1.x;
        const double oy = p2.y - p1.y;
        const double olen = std::sqrt(ox * ox + oy * oy);
        if (olen > 1e-4) {
            const double cos_b = (dx * ox + dy * oy) / (seg_len * olen);
            if (cos_b < 0.35) sharp_end = true;
        }
    }

    double t1x = sharp_start ? (dx / 3.0) : ((p1.x - pm.x) / 6.0);
    double t1y = sharp_start ? (dy / 3.0) : ((p1.y - pm.y) / 6.0);
    const double t1_len = std::sqrt(t1x * t1x + t1y * t1y);
    if (t1_len > max_t && t1_len > 1e-4) {
        const double s = max_t / t1_len;
        t1x *= s;
        t1y *= s;
    }

    double t2x = sharp_end ? (dx / 3.0) : ((p2.x - p0.x) / 6.0);
    double t2y = sharp_end ? (dy / 3.0) : ((p2.y - p0.y) / 6.0);
    const double t2_len = std::sqrt(t2x * t2x + t2y * t2y);
    if (t2_len > max_t && t2_len > 1e-4) {
        const double s = max_t / t2_len;
        t2x *= s;
        t2y *= s;
    }

    const double r0 = std::max(0.35, static_cast<double>(p0.radius));
    const double r1 = std::max(0.35, static_cast<double>(p1.radius));
    const double r_min = std::min(r0, r1);
    const double r_max = std::max(r0, r1);
    const double tr1 = sharp_start ? ((r1 - r0) / 3.0) : ((static_cast<double>(p1.radius) - static_cast<double>(pm.radius)) / 6.0);
    const double tr2 = sharp_end ? ((r1 - r0) / 3.0) : ((static_cast<double>(p2.radius) - static_cast<double>(p0.radius)) / 6.0);

    CubicInkSeg seg{};
    seg.c1x = p0.x + t1x;
    seg.c1y = p0.y + t1y;
    seg.c1r = std::clamp(r0 + tr1, r_min, r_max);
    seg.c2x = p1.x - t2x;
    seg.c2y = p1.y - t2y;
    seg.c2r = std::clamp(r1 - tr2, r_min, r_max);
    seg.p1x = p1.x;
    seg.p1y = p1.y;
    seg.p1r = r1;
    return seg;
}

} // namespace

LinuxRenderer::LinuxRenderer(std::function<void()> on_async_ready)
    : on_async_ready_(std::move(on_async_ready)) {
    measure_surf_ = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 4, 4);
    measure_cr_ = cairo_create(measure_surf_);
    register_bundled_fonts();
}

LinuxRenderer::~LinuxRenderer() {
    invalidate_all_caches();
    if (measure_cr_) cairo_destroy(measure_cr_);
    if (measure_surf_) cairo_surface_destroy(measure_surf_);
}

void LinuxRenderer::register_bundled_fonts() {
    std::vector<std::filesystem::path> dirs;
    char exe_buf[1024]{};
    const ssize_t n = readlink("/proc/self/exe", exe_buf, sizeof(exe_buf) - 1);
    if (n > 0) {
        exe_buf[n] = '\0';
        const auto exe_dir = std::filesystem::path(exe_buf).parent_path();
        dirs.push_back(exe_dir / "fonts");
        dirs.push_back(exe_dir / ".." / "share" / "swiftnote" / "fonts");
    }
    dirs.push_back(std::filesystem::path("/usr/share/swiftnote/fonts"));
    dirs.push_back(std::filesystem::path("fonts"));
    dirs.push_back(std::filesystem::path("native/assets/fonts"));

    static constexpr const char* kFontFiles[] = {
        "PlusJakartaSans-Regular.ttf",
        "PlusJakartaSans-Medium.ttf",
        "PlusJakartaSans-SemiBold.ttf",
        "PlusJakartaSans-Bold.ttf",
        "PatrickHand-Regular.ttf",
    };

    for (const auto& dir : dirs) {
        if (!std::filesystem::exists(dir)) continue;
        for (const char* f : kFontFiles) {
            const auto full = dir / f;
            if (std::filesystem::exists(full)) {
                FcConfigAppFontAddFile(nullptr, reinterpret_cast<const FcChar8*>(full.c_str()));
            }
        }
        break;
    }
}

void LinuxRenderer::set_frame_cairo(cairo_t* cr, float dip_w, float dip_h, float dpi) noexcept {
    cr_ = cr;
    dip_w_ = std::max(1.0f, dip_w);
    dip_h_ = std::max(1.0f, dip_h);
    dpi_ = std::max(72.0f, dpi);
}

bool LinuxRenderer::resize(uint32_t physical_w, uint32_t physical_h, float dpi) {
    dpi_ = std::max(72.0f, dpi);
    const float scale = dpi_ / 96.0f;
    dip_w_ = std::max(1.0f, static_cast<float>(physical_w) / scale);
    dip_h_ = std::max(1.0f, static_cast<float>(physical_h) / scale);
    return true;
}

void LinuxRenderer::invalidate_all_caches() {
    thumb_cache_.clear();
    image_cache_.clear();
    pdf_surface_cache_.clear();
    pdf_dark_cache_.clear();
    pdf_base_bytes_ = 0;
    pdf_detail_cache_.clear();
    pdf_detail_bytes_ = 0;
    has_deferred_pdf_detail_ = false;
    nearest_pdf_settle_until_ms_ = UINT64_MAX;
    pane_motion_[0] = {};
    pane_motion_[1] = {};
    dry_page_cache_.clear();
    ui_text_cache_.clear();
    wet_cache_ = WetInkCache{};
    clear_linux_pdf_cache();
}

void LinuxRenderer::invalidate_page_strokes(uint64_t page_id) {
    thumb_cache_.erase(page_id);
    for (auto& [k, entry] : dry_page_cache_) {
        (void)k;
        if (entry.page_id == page_id) {
            entry.dirty = true;
        }
    }
}

void LinuxRenderer::invalidate_page_thumbnails() {
    thumb_cache_.clear();
}

void LinuxRenderer::reset_wet_ink() {
    if (wet_cache_.holder.surf && wet_cache_.has_dirty_rect) {
        cairo_t* wcr = cairo_create(wet_cache_.holder.surf);
        cairo_set_operator(wcr, CAIRO_OPERATOR_CLEAR);
        const double x0 = std::floor(std::max(0.0, wet_cache_.dirty_min_x));
        const double y0 = std::floor(std::max(0.0, wet_cache_.dirty_min_y));
        const double x1 = std::ceil(std::min(static_cast<double>(wet_cache_.holder.w), wet_cache_.dirty_max_x));
        const double y1 = std::ceil(std::min(static_cast<double>(wet_cache_.holder.h), wet_cache_.dirty_max_y));
        if (x1 > x0 && y1 > y0) {
            cairo_rectangle(wcr, x0, y0, x1 - x0, y1 - y0);
            cairo_fill(wcr);
        }
        cairo_destroy(wcr);
    }
    wet_cache_.page_id = 0;
    wet_cache_.stroke_id = 0;
    wet_cache_.points_drawn = 0;
    wet_cache_.has_dirty_rect = false;
}

std::string LinuxRenderer::take_last_pdf_error() {
    std::string out = std::move(last_pdf_error_);
    last_pdf_error_.clear();
    return out;
}

uint32_t LinuxRenderer::pending_pdf_settle_ms() const noexcept {
    constexpr uint32_t kInfiniteWait = 0xFFFFFFFFu;
    if (!has_deferred_pdf_detail_ || nearest_pdf_settle_until_ms_ == UINT64_MAX) {
        return kInfiniteWait;
    }
    const uint64_t now = steady_now_ms_linux();
    if (now >= nearest_pdf_settle_until_ms_) {
        return 0u;
    }
    const uint64_t rem = nearest_pdf_settle_until_ms_ - now;
    return static_cast<uint32_t>(std::min<uint64_t>(rem, 1000ULL));
}

void LinuxRenderer::pump_async_pdf_uploads() {
    std::vector<LinuxPdfAsyncResult> ready;
    drain_linux_pdf_async_results(ready);
    constexpr size_t kMaxBaseEntries = 8;
    constexpr size_t kMaxBaseBytes = 48u * 1024u * 1024u;
    constexpr size_t kMaxDetailEntries = 2;
    constexpr size_t kMaxDetailBytes = 32u * 1024u * 1024u;

    auto evict_oldest_detail = [&]() {
        if (pdf_detail_cache_.empty()) return;
        size_t oldest = 0;
        for (size_t i = 1; i < pdf_detail_cache_.size(); ++i) {
            if (pdf_detail_cache_[i].last_used < pdf_detail_cache_[oldest].last_used) {
                oldest = i;
            }
        }
        pdf_detail_bytes_ = (pdf_detail_bytes_ >= pdf_detail_cache_[oldest].bytes)
            ? (pdf_detail_bytes_ - pdf_detail_cache_[oldest].bytes)
            : 0u;
        pdf_detail_cache_.erase(pdf_detail_cache_.begin() + static_cast<ptrdiff_t>(oldest));
    };

    for (auto& res : ready) {
        if (!res.ok) {
            if (!res.is_detail && !res.error.empty()) last_pdf_error_ = res.error;
            continue;
        }
        const std::string key = res.sha256 + "#" + std::to_string(res.page_index);
        if (res.is_detail) {
            const uint64_t stamp = ++dry_lru_clock_;
            const size_t new_bytes = static_cast<size_t>(res.w) * static_cast<size_t>(res.h) * 4u;
            PdfDetailEntry fresh{};
            fresh.key = key;
            fresh.crop = res.crop;
            fresh.effective_page_w = res.effective_page_w;
            fresh.bytes = new_bytes;
            fresh.light.surf = create_surface_from_bgra(res.w, res.h, res.bgra, false);
            fresh.light.w = res.w;
            fresh.light.h = res.h;
            fresh.light.gen = stamp;
            fresh.last_used = stamp;
            if (!fresh.light.surf) continue;

            for (size_t i = 0; i < pdf_detail_cache_.size(); ) {
                if (pdf_detail_cache_[i].key == key &&
                    (pdf_detail_cache_[i].crop.overlaps(res.crop) || pdf_detail_cache_.size() >= kMaxDetailEntries)) {
                    pdf_detail_bytes_ = (pdf_detail_bytes_ >= pdf_detail_cache_[i].bytes)
                        ? (pdf_detail_bytes_ - pdf_detail_cache_[i].bytes)
                        : 0u;
                    pdf_detail_cache_.erase(pdf_detail_cache_.begin() + static_cast<ptrdiff_t>(i));
                } else {
                    ++i;
                }
            }
            while (!pdf_detail_cache_.empty() &&
                   (pdf_detail_cache_.size() >= kMaxDetailEntries ||
                    pdf_detail_bytes_ + new_bytes > kMaxDetailBytes)) {
                evict_oldest_detail();
            }
            pdf_detail_bytes_ += new_bytes;
            pdf_detail_cache_.push_back(std::move(fresh));
            dry_page_cache_.clear();
            continue;
        }

        if (auto it = pdf_surface_cache_.find(key); it != pdf_surface_cache_.end() && it->second.surf && it->second.w > res.w) {
            it->second.gen = ++dry_lru_clock_;
            continue;
        }

        const size_t new_bytes = static_cast<size_t>(res.w) * static_cast<size_t>(res.h) * 4u;
        size_t old_bytes = 0u;
        if (auto it = pdf_surface_cache_.find(key); it != pdf_surface_cache_.end()) {
            old_bytes += static_cast<size_t>(it->second.w) * static_cast<size_t>(it->second.h) * 4u;
        }
        if (auto itd = pdf_dark_cache_.find(key); itd != pdf_dark_cache_.end()) {
            old_bytes += static_cast<size_t>(itd->second.w) * static_cast<size_t>(itd->second.h) * 4u;
        }
        while (!pdf_surface_cache_.empty() &&
               ((pdf_surface_cache_.find(key) == pdf_surface_cache_.end() && pdf_surface_cache_.size() >= kMaxBaseEntries) ||
                ((pdf_base_bytes_ - std::min(pdf_base_bytes_, old_bytes)) + new_bytes > kMaxBaseBytes))) {
            auto victim = pdf_surface_cache_.end();
            for (auto cur = pdf_surface_cache_.begin(); cur != pdf_surface_cache_.end(); ++cur) {
                if (cur->first == key) continue;
                if (victim == pdf_surface_cache_.end() || cur->second.gen < victim->second.gen) {
                    victim = cur;
                }
            }
            if (victim == pdf_surface_cache_.end()) break;
            const std::string victim_key = victim->first;
            size_t drop_bytes = static_cast<size_t>(victim->second.w) * static_cast<size_t>(victim->second.h) * 4u;
            if (auto vd = pdf_dark_cache_.find(victim_key); vd != pdf_dark_cache_.end()) {
                drop_bytes += static_cast<size_t>(vd->second.w) * static_cast<size_t>(vd->second.h) * 4u;
                pdf_dark_cache_.erase(vd);
            }
            pdf_base_bytes_ = (pdf_base_bytes_ >= drop_bytes) ? (pdf_base_bytes_ - drop_bytes) : 0u;
            pdf_surface_cache_.erase(victim);
        }

        const uint64_t stamp = ++dry_lru_clock_;
        SurfaceHolder light{};
        light.surf = create_surface_from_bgra(res.w, res.h, res.bgra, false);
        light.w = res.w;
        light.h = res.h;
        light.gen = stamp;
        if (!light.surf) continue;
        pdf_base_bytes_ = (pdf_base_bytes_ >= old_bytes) ? (pdf_base_bytes_ - old_bytes) : 0u;
        pdf_dark_cache_.erase(key); // Lazy dark surface synthesized only when blackboard mode is drawn!
        pdf_surface_cache_[key] = std::move(light);
        pdf_base_bytes_ += new_bytes;
        dry_page_cache_.clear();
    }
}

bool LinuxRenderer::prepare_page_thumbnail(
    SnEngine* engine,
    size_t page_index,
    const SnPageInfo& page_info,
    bool blackboard
) {
    if (!engine) return false;
    auto it = thumb_cache_.find(page_info.id);
    if (it != thumb_cache_.end() && it->second.surf &&
        it->second.gen == page_info.generation && it->second.blackboard == blackboard) {
        return false;
    }

    constexpr int kThumbW = 168;
    const double aspect = (page_info.width > 1.0) ? (page_info.height / page_info.width) : 1.414;
    const int kThumbH = std::clamp<int>(static_cast<int>(std::lround(kThumbW * aspect)), 96, 260);

    cairo_surface_t* surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, kThumbW, kThumbH);
    if (cairo_surface_status(surf) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surf);
        return false;
    }
    cairo_t* tcr = cairo_create(surf);
    cairo_scale(tcr, static_cast<double>(kThumbW) / std::max(1.0, page_info.width),
                     static_cast<double>(kThumbH) / std::max(1.0, page_info.height));
    const SnRect full_page{0.0, 0.0, page_info.width, page_info.height};
    draw_page_content_to(tcr, engine, page_index, page_info, full_page, 256u, blackboard, true);
    cairo_destroy(tcr);

    SurfaceHolder holder{};
    holder.surf = surf;
    holder.w = static_cast<uint32_t>(kThumbW);
    holder.h = static_cast<uint32_t>(kThumbH);
    holder.gen = page_info.generation;
    holder.blackboard = blackboard;
    thumb_cache_[page_info.id] = std::move(holder);
    return true;
}

bool LinuxRenderer::begin_frame(ColorF clear_color) {
    if (!cr_) return false;
    has_deferred_pdf_detail_ = false;
    nearest_pdf_settle_until_ms_ = UINT64_MAX;
    cairo_save(cr_);
    cairo_set_operator(cr_, CAIRO_OPERATOR_SOURCE);
    set_color(cr_, clear_color);
    cairo_paint(cr_);
    cairo_set_operator(cr_, CAIRO_OPERATOR_OVER);
    return true;
}

void LinuxRenderer::end_frame(bool /*low_latency*/) {
    if (!cr_) return;
    cairo_restore(cr_);
}

void LinuxRenderer::draw_paper_template(cairo_t* cr, const SnPageInfo& pi, bool blackboard) {
    const double w = pi.width;
    const double h = pi.height;
    const double sp = std::clamp(pi.template_spacing, 14.0, 72.0);

    const ColorF bg = blackboard
        ? ColorF::from_rgba8(0x18, 0x1B, 0x22, 255)
        : ColorF::from_sn(pi.background);
    set_color(cr, bg);
    cairo_rectangle(cr, 0.0, 0.0, w, h);
    cairo_fill(cr);

    const ColorF line_col = blackboard
        ? ColorF{0.78f, 0.84f, 0.94f, 0.14f}
        : ColorF{0.34f, 0.45f, 0.62f, 0.18f};
    const ColorF accent_col = blackboard
        ? ColorF{0.96f, 0.44f, 0.48f, 0.34f}
        : ColorF{0.92f, 0.36f, 0.40f, 0.42f};

    cairo_save(cr);
    cairo_rectangle(cr, 0.0, 0.0, w, h);
    cairo_clip(cr);
    cairo_set_line_width(cr, 1.0);

    switch (pi.template_kind) {
    case SN_PAPER_RULED:
        set_color(cr, line_col);
        for (double y = sp; y < h; y += sp) {
            cairo_move_to(cr, 0.0, y);
            cairo_line_to(cr, w, y);
        }
        cairo_stroke(cr);
        break;
    case SN_PAPER_GRID:
        set_color(cr, line_col);
        for (double x = sp; x < w; x += sp) {
            cairo_move_to(cr, x, 0.0);
            cairo_line_to(cr, x, h);
        }
        for (double y = sp; y < h; y += sp) {
            cairo_move_to(cr, 0.0, y);
            cairo_line_to(cr, w, y);
        }
        cairo_stroke(cr);
        break;
    case SN_PAPER_DOTTED:
        set_color(cr, line_col);
        for (double y = sp; y < h; y += sp) {
            for (double x = sp; x < w; x += sp) {
                cairo_arc(cr, x, y, 1.3, 0.0, 2.0 * kPi);
                cairo_fill(cr);
            }
        }
        break;
    case SN_PAPER_CORNELL: {
        const double header_y = std::min(h * 0.14, 110.0);
        const double footer_y = h - std::min(h * 0.16, 130.0);
        const double cue_x = std::min(w * 0.28, 220.0);
        set_color(cr, line_col);
        for (double y = header_y + sp; y < footer_y; y += sp) {
            cairo_move_to(cr, cue_x, y);
            cairo_line_to(cr, w, y);
        }
        cairo_stroke(cr);
        set_color(cr, accent_col);
        cairo_set_line_width(cr, 1.4);
        cairo_move_to(cr, 0.0, header_y);
        cairo_line_to(cr, w, header_y);
        cairo_move_to(cr, 0.0, footer_y);
        cairo_line_to(cr, w, footer_y);
        cairo_move_to(cr, cue_x, header_y);
        cairo_line_to(cr, cue_x, footer_y);
        cairo_stroke(cr);
        break;
    }
    case SN_PAPER_ISOMETRIC: {
        set_color(cr, line_col);
        const double tan30 = 0.57735026919;
        const double vx = sp * 0.86602540378;
        for (double x = vx; x < w; x += vx) {
            cairo_move_to(cr, x, 0.0);
            cairo_line_to(cr, x, h);
        }
        const double dy_span = w * tan30;
        for (double y = -dy_span; y <= h + dy_span; y += sp) {
            cairo_move_to(cr, 0.0, y);
            cairo_line_to(cr, w, y + dy_span);
            cairo_move_to(cr, 0.0, y);
            cairo_line_to(cr, w, y - dy_span);
        }
        cairo_stroke(cr);
        break;
    }
    case SN_PAPER_MUSIC: {
        set_color(cr, line_col);
        const double line_gap = std::max(5.0, sp * 0.25);
        const double staff_step = line_gap * 4.0 + std::max(28.0, sp * 1.45);
        for (double sy = std::max(44.0, sp * 1.4); sy + line_gap * 4.0 < h - 32.0; sy += staff_step) {
            for (int k = 0; k < 5; ++k) {
                cairo_move_to(cr, 36.0, sy + k * line_gap);
                cairo_line_to(cr, w - 36.0, sy + k * line_gap);
            }
        }
        cairo_stroke(cr);
        break;
    }
    default:
        break;
    }
    cairo_restore(cr);
}

cairo_surface_t* LinuxRenderer::get_or_upload_image(SnEngine* engine, size_t page_index, uint64_t image_id) {
    auto it = image_cache_.find(image_id);
    if (it != image_cache_.end() && it->second.surf) {
        return it->second.surf;
    }
    uint32_t pw = 0, ph = 0;
    const size_t needed = sn_page_decode_image_rgba(engine, page_index, image_id, &pw, &ph, nullptr, 0);
    if (needed == 0 || pw == 0 || ph == 0) return nullptr;
    std::vector<uint8_t> rgba(needed);
    if (sn_page_decode_image_rgba(engine, page_index, image_id, &pw, &ph, rgba.data(), rgba.size()) == 0) {
        return nullptr;
    }

    cairo_surface_t* surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, static_cast<int>(pw), static_cast<int>(ph));
    if (cairo_surface_status(surf) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surf);
        return nullptr;
    }
    const int stride = cairo_image_surface_get_stride(surf);
    unsigned char* dst = cairo_image_surface_get_data(surf);
    for (uint32_t y = 0; y < ph; ++y) {
        const uint8_t* srow = rgba.data() + static_cast<size_t>(y) * pw * 4u;
        uint8_t* drow = dst + static_cast<size_t>(y) * static_cast<size_t>(stride);
        for (uint32_t x = 0; x < pw; ++x) {
            const uint32_t a = srow[x * 4 + 3];
            drow[x * 4 + 0] = static_cast<uint8_t>((srow[x * 4 + 2] * a + 127u) / 255u);
            drow[x * 4 + 1] = static_cast<uint8_t>((srow[x * 4 + 1] * a + 127u) / 255u);
            drow[x * 4 + 2] = static_cast<uint8_t>((srow[x * 4 + 0] * a + 127u) / 255u);
            drow[x * 4 + 3] = static_cast<uint8_t>(a);
        }
    }
    cairo_surface_mark_dirty(surf);
    SurfaceHolder h{};
    h.surf = surf;
    h.w = pw;
    h.h = ph;
    auto [ins, inserted] = image_cache_.emplace(image_id, std::move(h));
    (void)inserted;
    return ins->second.surf;
}

cairo_surface_t* LinuxRenderer::get_or_request_pdf_surface(
    SnEngine* engine,
    const std::string& sha,
    uint32_t pdf_page_idx,
    uint32_t target_w,
    bool blackboard
) {
    uint32_t want_w = 1024u;
    if (target_w <= 384u) want_w = 256u;
    else if (target_w > 1080u) want_w = 1600u;

    const std::string key = sha + "#" + std::to_string(pdf_page_idx);
    cairo_surface_t* existing = nullptr;
    auto it_light = pdf_surface_cache_.find(key);
    if (it_light != pdf_surface_cache_.end() && it_light->second.surf) {
        it_light->second.gen = ++dry_lru_clock_;
        if (blackboard) {
            auto it_dark = pdf_dark_cache_.find(key);
            if (it_dark == pdf_dark_cache_.end() || !it_dark->second.surf || it_dark->second.w != it_light->second.w) {
                SurfaceHolder dark{};
                dark.surf = create_dark_surface_from_light(it_light->second.surf);
                dark.w = it_light->second.w;
                dark.h = it_light->second.h;
                dark.gen = it_light->second.gen;
                if (dark.surf) {
                    if (it_dark != pdf_dark_cache_.end()) {
                        const size_t old_d = static_cast<size_t>(it_dark->second.w) * static_cast<size_t>(it_dark->second.h) * 4u;
                        pdf_base_bytes_ = (pdf_base_bytes_ >= old_d) ? (pdf_base_bytes_ - old_d) : 0u;
                    }
                    pdf_base_bytes_ += static_cast<size_t>(dark.w) * static_cast<size_t>(dark.h) * 4u;
                    pdf_dark_cache_[key] = std::move(dark);
                    existing = pdf_dark_cache_[key].surf;
                }
            } else {
                it_dark->second.gen = it_light->second.gen;
                existing = it_dark->second.surf;
            }
        } else {
            existing = it_light->second.surf;
        }
        if (it_light->second.w >= want_w || (target_w > 1680u && it_light->second.w >= 1024u)) {
            return existing;
        }
    }
    const uint8_t* ptr = nullptr;
    size_t len = 0;
    if (sn_doc_get_pdf_asset_bytes(engine, sha.c_str(), &ptr, &len) && ptr && len > 0) {
        request_linux_pdf_page_async(sha, ptr, len, pdf_page_idx, want_w, on_async_ready_);
    }
    return existing;
}

void LinuxRenderer::draw_stroke_on(cairo_t* cr, const SnStrokeView& view, bool blackboard) {
    if (!view.points || view.point_count == 0) return;

    const SnStrokePoint* pts = view.points;
    const size_t n = view.point_count;

    ColorF col = adapt_color_for_blackboard(view.style.color, blackboard);
    const bool is_hl = (view.style.kind == SN_BRUSH_HIGHLIGHTER_ROUND ||
                        view.style.kind == SN_BRUSH_HIGHLIGHTER_SQUARE);
    const bool is_pencil = (view.style.kind == SN_BRUSH_PENCIL);
    if (is_pencil) col.a *= 0.84f;

    cairo_save(cr);
    set_color(cr, col);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_set_line_cap(
        cr,
        (view.style.kind == SN_BRUSH_HIGHLIGHTER_SQUARE) ? CAIRO_LINE_CAP_SQUARE : CAIRO_LINE_CAP_ROUND
    );

    if (view.style.pattern == SN_PATTERN_DASHED) {
        const double d[2] = {std::max(6.0, view.style.width * 3.5), std::max(4.0, view.style.width * 2.2)};
        cairo_set_dash(cr, d, 2, 0.0);
    } else if (view.style.pattern == SN_PATTERN_DOTTED) {
        const double d[2] = {0.5, std::max(4.0, view.style.width * 2.4)};
        cairo_set_dash(cr, d, 2, 0.0);
    }

    if (n == 1) {
        const auto& p = pts[0];
        const double r = std::max(0.5, static_cast<double>(p.radius));
        cairo_new_path(cr);
        cairo_arc(cr, p.x, p.y, r, 0.0, 2.0 * kPi);
        cairo_fill(cr);
        cairo_restore(cr);
        return;
    }

    // Check if stroke radius is effectively uniform (mouse / non-pressure pen / highlighter / pattern).
    double min_r = std::max(0.35, static_cast<double>(pts[0].radius));
    double max_r = min_r;
    for (size_t i = 1; i < n; ++i) {
        const double r = std::max(0.35, static_cast<double>(pts[i].radius));
        if (r < min_r) min_r = r;
        if (r > max_r) max_r = r;
    }
    const bool uniform_width = is_hl || view.style.pattern != SN_PATTERN_SOLID || ((max_r - min_r) <= 0.12);

    if (uniform_width) {
        // Single-path Catmull-Rom cubic Bezier stroke: 100% identical trajectory to Windows ID2D1Ink,
        // zero overlapping alpha seams, and ~10x faster than per-segment cairo_stroke!
        const double lw = (is_hl || view.style.pattern != SN_PATTERN_SOLID)
            ? std::max(0.8, static_cast<double>(view.style.width))
            : std::max(0.7, min_r + max_r);
        cairo_set_line_width(cr, lw);
        cairo_new_path(cr);
        cairo_move_to(cr, pts[0].x, pts[0].y);
        for (size_t i = 0; i + 1 < n; ++i) {
            const CubicInkSeg seg = compute_catmull_rom_segment(pts, n, i);
            cairo_curve_to(cr, seg.c1x, seg.c1y, seg.c2x, seg.c2y, seg.p1x, seg.p1y);
        }
        cairo_stroke(cr);
    } else {
        // Smooth variable-width Catmull-Rom cubic ribbon rendered in ONE cairo_fill() call:
        // continuous pressure taper matching Windows ID2D1Ink + zero double-alpha overlap blobs.
        ribbon_samples_.clear();
        ribbon_samples_.push_back({pts[0].x, pts[0].y, std::max(0.35, static_cast<double>(pts[0].radius))});

        for (size_t i = 0; i + 1 < n; ++i) {
            const CubicInkSeg seg = compute_catmull_rom_segment(pts, n, i);
            const double x0 = pts[i].x;
            const double y0 = pts[i].y;
            const double r0 = std::max(0.35, static_cast<double>(pts[i].radius));
            const double chord = std::hypot(seg.p1x - x0, seg.p1y - y0);
            const int steps = std::clamp<int>(static_cast<int>(std::ceil(chord / 3.0)), 2, 8);
            for (int s = 1; s <= steps; ++s) {
                const double t = static_cast<double>(s) / static_cast<double>(steps);
                const double u = 1.0 - t;
                const double u2 = u * u;
                const double u3 = u2 * u;
                const double t2 = t * t;
                const double t3 = t2 * t;
                const double b1 = 3.0 * u2 * t;
                const double b2 = 3.0 * u * t2;
                const double sx = u3 * x0 + b1 * seg.c1x + b2 * seg.c2x + t3 * seg.p1x;
                const double sy = u3 * y0 + b1 * seg.c1y + b2 * seg.c2y + t3 * seg.p1y;
                const double sr = std::max(0.35, u3 * r0 + b1 * seg.c1r + b2 * seg.c2r + t3 * seg.p1r);
                const auto& prev = ribbon_samples_.back();
                const double d2 = (sx - prev.x) * (sx - prev.x) + (sy - prev.y) * (sy - prev.y);
                if (d2 >= 0.04 || (i + 2 == n && s == steps)) {
                    ribbon_samples_.push_back({sx, sy, sr});
                }
            }
        }

        const size_t m = ribbon_samples_.size();
        if (m < 2) {
            cairo_new_path(cr);
            cairo_arc(cr, pts[0].x, pts[0].y, std::max(0.5, static_cast<double>(pts[0].radius)), 0.0, 2.0 * kPi);
            cairo_fill(cr);
        } else {
            ribbon_left_.clear();
            ribbon_right_.clear();
            ribbon_left_.reserve(m);
            ribbon_right_.reserve(m);

            double last_tx = 1.0, last_ty = 0.0;
            double first_tx = 1.0, first_ty = 0.0;
            for (size_t k = 0; k < m; ++k) {
                double dx = 0.0, dy = 0.0;
                if (k == 0) {
                    dx = ribbon_samples_[1].x - ribbon_samples_[0].x;
                    dy = ribbon_samples_[1].y - ribbon_samples_[0].y;
                } else if (k + 1 == m) {
                    dx = ribbon_samples_[m - 1].x - ribbon_samples_[m - 2].x;
                    dy = ribbon_samples_[m - 1].y - ribbon_samples_[m - 2].y;
                } else {
                    dx = ribbon_samples_[k + 1].x - ribbon_samples_[k - 1].x;
                    dy = ribbon_samples_[k + 1].y - ribbon_samples_[k - 1].y;
                }
                const double len = std::hypot(dx, dy);
                double tx = last_tx;
                double ty = last_ty;
                if (len > 1e-5) {
                    tx = dx / len;
                    ty = dy / len;
                }
                if (k == 0) {
                    first_tx = tx;
                    first_ty = ty;
                }
                last_tx = tx;
                last_ty = ty;

                const double nx = -ty;
                const double ny = tx;
                const double r = ribbon_samples_[k].r;
                ribbon_left_.push_back({
                    static_cast<float>(ribbon_samples_[k].x + nx * r),
                    static_cast<float>(ribbon_samples_[k].y + ny * r),
                });
                ribbon_right_.push_back({
                    static_cast<float>(ribbon_samples_[k].x - nx * r),
                    static_cast<float>(ribbon_samples_[k].y - ny * r),
                });
            }

            cairo_new_path(cr);
            cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
            cairo_move_to(cr, ribbon_left_[0].x, ribbon_left_[0].y);
            for (size_t k = 1; k < m; ++k) {
                cairo_line_to(cr, ribbon_left_[k].x, ribbon_left_[k].y);
            }

            // Outward semicircular end cap (left -> tip -> right)
            constexpr int kCapSteps = 6;
            const auto& end_s = ribbon_samples_[m - 1];
            const double enx = -last_ty;
            const double eny = last_tx;
            for (int c = 1; c <= kCapSteps; ++c) {
                const double theta = static_cast<double>(c) * (kPi / static_cast<double>(kCapSteps + 1));
                const double cs = std::cos(theta);
                const double sn = std::sin(theta);
                cairo_line_to(
                    cr,
                    end_s.x + (enx * cs + last_tx * sn) * end_s.r,
                    end_s.y + (eny * cs + last_ty * sn) * end_s.r
                );
            }

            for (size_t k = m; k-- > 0;) {
                cairo_line_to(cr, ribbon_right_[k].x, ribbon_right_[k].y);
            }

            // Outward semicircular start cap (right -> tail -> left)
            const auto& start_s = ribbon_samples_[0];
            const double snx = -first_ty;
            const double sny = first_tx;
            for (int c = 1; c <= kCapSteps; ++c) {
                const double theta = static_cast<double>(c) * (kPi / static_cast<double>(kCapSteps + 1));
                const double cs = std::cos(theta);
                const double sn = std::sin(theta);
                cairo_line_to(
                    cr,
                    start_s.x + (-snx * cs - first_tx * sn) * start_s.r,
                    start_s.y + (-sny * cs - first_ty * sn) * start_s.r
                );
            }

            cairo_close_path(cr);
            cairo_fill(cr);
        }
    }

    if (view.selected) {
        cairo_set_dash(cr, nullptr, 0, 0.0);
        cairo_set_source_rgba(cr, 0.0, 0.48, 1.0, 0.32);
        cairo_set_line_width(cr, std::max(3.0, static_cast<double>(view.style.width) + 3.0));
        cairo_new_path(cr);
        cairo_move_to(cr, pts[0].x, pts[0].y);
        for (size_t i = 0; i + 1 < n; ++i) {
            const CubicInkSeg seg = compute_catmull_rom_segment(pts, n, i);
            cairo_curve_to(cr, seg.c1x, seg.c1y, seg.c2x, seg.c2y, seg.p1x, seg.p1y);
        }
        cairo_stroke(cr);
    }
    cairo_restore(cr);
}

// O(new segments) incremental Catmull-Rom Bezier tail renderer for opaque active wet strokes.
void LinuxRenderer::draw_stroke_segment_range(
    cairo_t* cr,
    const SnStrokeView& view,
    size_t seg_start,
    size_t seg_end,
    bool blackboard
) {
    if (!view.points || view.point_count == 0) return;
    const SnStrokePoint* pts = view.points;
    const size_t n = view.point_count;

    ColorF col = adapt_color_for_blackboard(view.style.color, blackboard);
    cairo_save(cr);
    set_color(cr, col);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);

    if (n == 1) {
        const double r = std::max(0.5, static_cast<double>(pts[0].radius));
        cairo_new_path(cr);
        cairo_arc(cr, pts[0].x, pts[0].y, r, 0.0, 2.0 * kPi);
        cairo_fill(cr);
        cairo_restore(cr);
        return;
    }

    const size_t s0 = std::min(seg_start, n - 1);
    const size_t s1 = std::min(seg_end, n - 1);
    if (s1 <= s0) {
        cairo_restore(cr);
        return;
    }

    double min_r = std::max(0.35, static_cast<double>(pts[s0].radius));
    double max_r = min_r;
    for (size_t i = s0 + 1; i <= s1; ++i) {
        const double r = std::max(0.35, static_cast<double>(pts[i].radius));
        if (r < min_r) min_r = r;
        if (r > max_r) max_r = r;
    }

    if ((max_r - min_r) <= 0.12) {
        cairo_set_line_width(cr, std::max(0.7, min_r + max_r));
        cairo_new_path(cr);
        cairo_move_to(cr, pts[s0].x, pts[s0].y);
        for (size_t i = s0; i < s1; ++i) {
            const CubicInkSeg seg = compute_catmull_rom_segment(pts, n, i);
            cairo_curve_to(cr, seg.c1x, seg.c1y, seg.c2x, seg.c2y, seg.p1x, seg.p1y);
        }
        cairo_stroke(cr);
    } else {
        ribbon_samples_.clear();
        ribbon_samples_.push_back({pts[s0].x, pts[s0].y, std::max(0.35, static_cast<double>(pts[s0].radius))});
        for (size_t i = s0; i < s1; ++i) {
            const CubicInkSeg seg = compute_catmull_rom_segment(pts, n, i);
            const double x0 = pts[i].x;
            const double y0 = pts[i].y;
            const double r0 = std::max(0.35, static_cast<double>(pts[i].radius));
            const double chord = std::hypot(seg.p1x - x0, seg.p1y - y0);
            const int steps = std::clamp<int>(static_cast<int>(std::ceil(chord / 3.5)), 2, 6);
            for (int s = 1; s <= steps; ++s) {
                const double t = static_cast<double>(s) / static_cast<double>(steps);
                const double u = 1.0 - t;
                const double u2 = u * u;
                const double u3 = u2 * u;
                const double t2 = t * t;
                const double t3 = t2 * t;
                const double b1 = 3.0 * u2 * t;
                const double b2 = 3.0 * u * t2;
                const double sx = u3 * x0 + b1 * seg.c1x + b2 * seg.c2x + t3 * seg.p1x;
                const double sy = u3 * y0 + b1 * seg.c1y + b2 * seg.c2y + t3 * seg.p1y;
                const double sr = std::max(0.35, u3 * r0 + b1 * seg.c1r + b2 * seg.c2r + t3 * seg.p1r);
                const auto& prev = ribbon_samples_.back();
                const double d2 = (sx - prev.x) * (sx - prev.x) + (sy - prev.y) * (sy - prev.y);
                if (d2 >= 0.04 || (i + 1 == s1 && s == steps)) {
                    ribbon_samples_.push_back({sx, sy, sr});
                }
            }
        }
        const size_t m = ribbon_samples_.size();
        if (m >= 2) {
            ribbon_left_.clear();
            ribbon_right_.clear();
            ribbon_left_.reserve(m);
            ribbon_right_.reserve(m);
            double last_tx = 1.0, last_ty = 0.0;
            double first_tx = 1.0, first_ty = 0.0;
            for (size_t k = 0; k < m; ++k) {
                double dx = (k == 0) ? (ribbon_samples_[1].x - ribbon_samples_[0].x)
                          : (k + 1 == m) ? (ribbon_samples_[m - 1].x - ribbon_samples_[m - 2].x)
                          : (ribbon_samples_[k + 1].x - ribbon_samples_[k - 1].x);
                double dy = (k == 0) ? (ribbon_samples_[1].y - ribbon_samples_[0].y)
                          : (k + 1 == m) ? (ribbon_samples_[m - 1].y - ribbon_samples_[m - 2].y)
                          : (ribbon_samples_[k + 1].y - ribbon_samples_[k - 1].y);
                const double len = std::hypot(dx, dy);
                double tx = last_tx, ty = last_ty;
                if (len > 1e-5) { tx = dx / len; ty = dy / len; }
                if (k == 0) { first_tx = tx; first_ty = ty; }
                last_tx = tx; last_ty = ty;
                const double nx = -ty, ny = tx, r = ribbon_samples_[k].r;
                ribbon_left_.push_back({static_cast<float>(ribbon_samples_[k].x + nx * r), static_cast<float>(ribbon_samples_[k].y + ny * r)});
                ribbon_right_.push_back({static_cast<float>(ribbon_samples_[k].x - nx * r), static_cast<float>(ribbon_samples_[k].y - ny * r)});
            }
            cairo_new_path(cr);
            cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
            cairo_move_to(cr, ribbon_left_[0].x, ribbon_left_[0].y);
            for (size_t k = 1; k < m; ++k) cairo_line_to(cr, ribbon_left_[k].x, ribbon_left_[k].y);
            constexpr int kCapSteps = 5;
            const auto& end_s = ribbon_samples_[m - 1];
            const double enx = -last_ty, eny = last_tx;
            for (int c = 1; c <= kCapSteps; ++c) {
                const double theta = static_cast<double>(c) * (kPi / static_cast<double>(kCapSteps + 1));
                cairo_line_to(cr, end_s.x + (enx * std::cos(theta) + last_tx * std::sin(theta)) * end_s.r,
                                  end_s.y + (eny * std::cos(theta) + last_ty * std::sin(theta)) * end_s.r);
            }
            for (size_t k = m; k-- > 0;) cairo_line_to(cr, ribbon_right_[k].x, ribbon_right_[k].y);
            const auto& start_s = ribbon_samples_[0];
            const double snx = -first_ty, sny = first_tx;
            for (int c = 1; c <= kCapSteps; ++c) {
                const double theta = static_cast<double>(c) * (kPi / static_cast<double>(kCapSteps + 1));
                cairo_line_to(cr, start_s.x + (-snx * std::cos(theta) - first_tx * std::sin(theta)) * start_s.r,
                                  start_s.y + (-sny * std::cos(theta) - first_ty * std::sin(theta)) * start_s.r);
            }
            cairo_close_path(cr);
            cairo_fill(cr);
        }
    }
    cairo_restore(cr);
}

void LinuxRenderer::draw_shape_on(cairo_t* cr, SnEngine* engine, size_t page_index, const SnShapeView& sh, bool blackboard) {
    cairo_save(cr);
    const double cx = sh.x + sh.width * 0.5;
    const double cy = sh.y + sh.height * 0.5;
    cairo_translate(cr, cx, cy);
    cairo_rotate(cr, sh.rotation_rad);
    cairo_translate(cr, -sh.width * 0.5, -sh.height * 0.5);

    ColorF sc = adapt_color_for_blackboard(sh.stroke_color, blackboard);
    sc.a *= sh.opacity;
    ColorF fc = ColorF::from_sn(sh.fill_color);
    fc.a *= sh.opacity;

    if (sh.pattern == SN_PATTERN_DASHED) {
        const double d[2] = {std::max(6.0, sh.stroke_width * 3.2), std::max(4.0, sh.stroke_width * 2.0)};
        cairo_set_dash(cr, d, 2, 0.0);
    } else if (sh.pattern == SN_PATTERN_DOTTED) {
        const double d[2] = {0.5, std::max(4.0, sh.stroke_width * 2.2)};
        cairo_set_dash(cr, d, 2, 0.0);
    }

    cairo_set_line_width(cr, std::max(0.8, static_cast<double>(sh.stroke_width)));
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);

    if (sh.kind == SN_SHAPE_RECTANGLE) {
        rounded_rect_path(cr, {0.0f, 0.0f, static_cast<float>(sh.width), static_cast<float>(sh.height)}, static_cast<float>(sh.corner_radius));
        if (fc.a > 0.01f) { set_color(cr, fc); cairo_fill_preserve(cr); }
        set_color(cr, sc);
        cairo_stroke(cr);
    } else if (sh.kind == SN_SHAPE_ELLIPSE) {
        cairo_save(cr);
        cairo_translate(cr, sh.width * 0.5, sh.height * 0.5);
        cairo_scale(cr, std::max(1.0, sh.width * 0.5), std::max(1.0, sh.height * 0.5));
        cairo_arc(cr, 0.0, 0.0, 1.0, 0.0, 2.0 * kPi);
        cairo_restore(cr);
        if (fc.a > 0.01f) { set_color(cr, fc); cairo_fill_preserve(cr); }
        set_color(cr, sc);
        cairo_stroke(cr);
    } else {
        (void)engine;
        (void)page_index;
        SnShapeEdge edges[32]{};
        const size_t n = sn_shape_compute_local_edges(
            sh.kind,
            sh.width,
            sh.height,
            sh.corner_radius,
            sh.param_x,
            sh.param_y,
            edges,
            32
        );
        set_color(cr, sc);
        for (size_t i = 0; i < n; ++i) {
            cairo_save(cr);
            if (edges[i].dashed) {
                const double hd[2] = {5.0, 4.0};
                cairo_set_dash(cr, hd, 2, 0.0);
                cairo_set_source_rgba(cr, sc.r, sc.g, sc.b, sc.a * 0.58);
            }
            cairo_move_to(cr, edges[i].ax, edges[i].ay);
            cairo_line_to(cr, edges[i].bx, edges[i].by);
            cairo_stroke(cr);
            cairo_restore(cr);
        }
    }
    cairo_restore(cr);
}

PangoLayout* LinuxRenderer::create_text_layout(
    cairo_t* cr,
    const SnTextView& tv,
    std::string_view utf8_text,
    std::string_view font_family
) {
    PangoLayout* layout = pango_cairo_create_layout(cr);
    std::string fam = font_family.empty() ? "Plus Jakarta Sans" : std::string(font_family);
    PangoFontDescription* desc = pango_font_description_new();
    pango_font_description_set_family(desc, fam.c_str());
    pango_font_description_set_weight(desc, tv.bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
    pango_font_description_set_style(desc, tv.italic ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL);
    pango_font_description_set_absolute_size(desc, std::max(6.0, static_cast<double>(tv.font_size)) * PANGO_SCALE);
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);

    pango_layout_set_width(layout, static_cast<int>(std::max(16.0, tv.width - 12.0) * PANGO_SCALE));
    pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
    if (tv.align == SN_TEXT_ALIGN_CENTER) pango_layout_set_alignment(layout, PANGO_ALIGN_CENTER);
    else if (tv.align == SN_TEXT_ALIGN_RIGHT) pango_layout_set_alignment(layout, PANGO_ALIGN_RIGHT);
    else pango_layout_set_alignment(layout, PANGO_ALIGN_LEFT);

    if (tv.underline) {
        PangoAttrList* attrs = pango_attr_list_new();
        pango_attr_list_insert(attrs, pango_attr_underline_new(PANGO_UNDERLINE_SINGLE));
        pango_layout_set_attributes(layout, attrs);
        pango_attr_list_unref(attrs);
    }

    const std::string display = build_bullet_prefix_text(utf8_text, tv.bullet_list);
    pango_layout_set_text(layout, display.data(), static_cast<int>(display.size()));
    return layout;
}

void LinuxRenderer::draw_text_entity_on(cairo_t* cr, SnEngine* engine, size_t page_index, const SnTextView& tv, bool blackboard) {
    char fbuf[96]{};
    sn_page_get_text_font(engine, page_index, tv.id, fbuf, sizeof(fbuf));
    const size_t tlen = sn_page_get_text_rendered(engine, page_index, tv.id, nullptr, 0);
    std::string content(tlen + 1, '\0');
    if (tlen > 0) {
        sn_page_get_text_rendered(engine, page_index, tv.id, content.data(), content.size());
    }
    content.resize(tlen);

    cairo_save(cr);
    const double cx = tv.x + tv.width * 0.5;
    const double cy = tv.y + tv.height * 0.5;
    cairo_translate(cr, cx, cy);
    cairo_rotate(cr, tv.rotation_rad);
    cairo_translate(cr, -tv.width * 0.5 + 6.0, -tv.height * 0.5 + 4.0);

    PangoLayout* layout = create_text_layout(cr, tv, content, fbuf);
    set_color(cr, adapt_color_for_blackboard(tv.color, blackboard));
    pango_cairo_show_layout(cr, layout);
    g_object_unref(layout);
    cairo_restore(cr);
}

void LinuxRenderer::draw_page_content_to(
    cairo_t* cr,
    SnEngine* engine,
    size_t page_index,
    const SnPageInfo& pi,
    SnRect clip_page_rect,
    uint32_t phys_page_w,
    bool blackboard,
    bool thumb_mode,
    bool camera_settling,
    uint64_t settle_until_ms
) {
    draw_paper_template(cr, pi, blackboard);

    // 1. Lazy PDF background layer (2-Layer Byte-Budget Base + Settle-Debounced HD Detail Crop via Poppler-GLib)
    char sha_buf[80]{};
    uint32_t pdf_pidx = 0;
    if (sn_page_get_pdf_bg(engine, page_index, sha_buf, sizeof(sha_buf), &pdf_pidx) && sha_buf[0] != '\0') {
        const uint32_t target_w = thumb_mode ? 256u : std::max<uint32_t>(1024u, phys_page_w);
        cairo_surface_t* pdf_surf = get_or_request_pdf_surface(engine, sha_buf, pdf_pidx, target_w, blackboard);
        auto draw_base = [&]() {
            if (!pdf_surf) return;
            const int sw = cairo_image_surface_get_width(pdf_surf);
            const int sh = cairo_image_surface_get_height(pdf_surf);
            if (sw > 0 && sh > 0) {
                cairo_save(cr);
                cairo_scale(cr, pi.width / static_cast<double>(sw), pi.height / static_cast<double>(sh));
                cairo_set_source_surface(cr, pdf_surf, 0.0, 0.0);
                cairo_paint(cr);
                cairo_restore(cr);
            }
        };

        if (thumb_mode || pi.width <= 1.0 || pi.height <= 1.0) {
            draw_base();
        } else {
            const std::string key = std::string(sha_buf) + "#" + std::to_string(pdf_pidx);
            uint32_t base_w = 1600u;
            if (auto it = pdf_surface_cache_.find(key); it != pdf_surface_cache_.end() && it->second.surf) {
                base_w = it->second.w;
            }
            const uint32_t trigger_w = static_cast<uint32_t>(std::lround(static_cast<double>(base_w) * 1.06));
            const LinuxPdfCrop vis_crop{
                std::clamp(clip_page_rect.min_x / pi.width, 0.0, 1.0),
                std::clamp(clip_page_rect.min_y / pi.height, 0.0, 1.0),
                std::clamp(clip_page_rect.max_x / pi.width, 0.0, 1.0),
                std::clamp(clip_page_rect.max_y / pi.height, 0.0, 1.0),
            };
            if (phys_page_w <= trigger_w || vis_crop.u1 <= vis_crop.u0 + 1e-4 || vis_crop.v1 <= vis_crop.v0 + 1e-4) {
                // Auto-evict stale HD detail crops when zoomed back out to base tier!
                for (size_t i = 0; i < pdf_detail_cache_.size(); ) {
                    if (pdf_detail_cache_[i].key == key) {
                        pdf_detail_bytes_ = (pdf_detail_bytes_ >= pdf_detail_cache_[i].bytes)
                            ? (pdf_detail_bytes_ - pdf_detail_cache_[i].bytes)
                            : 0u;
                        pdf_detail_cache_.erase(pdf_detail_cache_.begin() + static_cast<ptrdiff_t>(i));
                    } else {
                        ++i;
                    }
                }
                draw_base();
            } else {
                const uint32_t raw_desired = static_cast<uint32_t>(std::ceil(static_cast<double>(phys_page_w) * 1.04 / 128.0)) * 128u;
                const uint32_t desired_eff_w = std::clamp<uint32_t>(raw_desired, 1792u, 16384u);
                const uint32_t min_accept_w = static_cast<uint32_t>(std::lround(static_cast<double>(phys_page_w) * 0.90));
                const uint32_t max_accept_w = static_cast<uint32_t>(std::lround(static_cast<double>(phys_page_w) * 1.45));
                PdfDetailEntry* best_covering = nullptr;
                PdfDetailEntry* best_overlap = nullptr;
                double best_area = 0.0;
                for (auto& e : pdf_detail_cache_) {
                    if (e.key != key || !e.light.surf) continue;
                    if (e.crop.covers(vis_crop) &&
                        e.effective_page_w >= min_accept_w &&
                        e.effective_page_w <= max_accept_w) {
                        if (!best_covering || e.effective_page_w > best_covering->effective_page_w) {
                            best_covering = &e;
                        }
                    } else if (e.effective_page_w > base_w && e.crop.overlaps(vis_crop)) {
                        const double ix = std::min(e.crop.u1, vis_crop.u1) - std::max(e.crop.u0, vis_crop.u0);
                        const double iy = std::min(e.crop.v1, vis_crop.v1) - std::max(e.crop.v0, vis_crop.v0);
                        const double area = std::max(0.0, ix) * std::max(0.0, iy);
                        if (area > best_area) {
                            best_area = area;
                            best_overlap = &e;
                        }
                    }
                }
                auto draw_detail = [&](PdfDetailEntry& e) {
                    e.last_used = ++dry_lru_clock_;
                    cairo_surface_t* s = e.light.surf;
                    if (blackboard) {
                        if (!e.dark.surf && e.light.surf) {
                            e.dark.surf = create_dark_surface_from_light(e.light.surf);
                            e.dark.w = e.light.w;
                            e.dark.h = e.light.h;
                            if (e.dark.surf) {
                                const size_t extra = static_cast<size_t>(e.dark.w) * static_cast<size_t>(e.dark.h) * 4u;
                                e.bytes += extra;
                                pdf_detail_bytes_ += extra;
                            }
                        }
                        if (e.dark.surf) s = e.dark.surf;
                    }
                    if (!s) return;
                    const int dsw = cairo_image_surface_get_width(s);
                    const int dsh = cairo_image_surface_get_height(s);
                    if (dsw <= 0 || dsh <= 0) return;
                    const double dx = e.crop.u0 * pi.width;
                    const double dy = e.crop.v0 * pi.height;
                    const double dw = (e.crop.u1 - e.crop.u0) * pi.width;
                    const double dh = (e.crop.v1 - e.crop.v0) * pi.height;
                    cairo_save(cr);
                    cairo_rectangle(cr, dx, dy, dw, dh);
                    cairo_clip(cr);
                    cairo_translate(cr, dx, dy);
                    cairo_scale(cr, dw / static_cast<double>(dsw), dh / static_cast<double>(dsh));
                    cairo_set_source_surface(cr, s, 0.0, 0.0);
                    cairo_paint(cr);
                    cairo_restore(cr);
                };
                if (best_covering) {
                    // Zero double-overdraw: skip base paint when HD detail covers viewport!
                    draw_detail(*best_covering);
                } else {
                    draw_base();
                    if (best_overlap) draw_detail(*best_overlap);
                    if (camera_settling) {
                        has_deferred_pdf_detail_ = true;
                        nearest_pdf_settle_until_ms_ = std::min(nearest_pdf_settle_until_ms_, settle_until_ms);
                    } else {
                        const uint8_t* ptr = nullptr;
                        size_t len = 0;
                        if (sn_doc_get_pdf_asset_bytes(engine, sha_buf, &ptr, &len) && ptr && len > 0) {
                            const double pad_u = std::max(0.02, vis_crop.u1 - vis_crop.u0) * 0.12;
                            const double pad_v = std::max(0.02, vis_crop.v1 - vis_crop.v0) * 0.12;
                            LinuxPdfCrop req_crop{
                                std::max(0.0, vis_crop.u0 - pad_u),
                                std::max(0.0, vis_crop.v0 - pad_v),
                                std::min(1.0, vis_crop.u1 + pad_u),
                                std::min(1.0, vis_crop.v1 + pad_v),
                            };
                            request_linux_pdf_page_crop_async(sha_buf, ptr, len, pdf_pidx, desired_eff_w, req_crop, on_async_ready_);
                        }
                    }
                }
            }
        }
    }

    // 2. PictureLayer (images with rotation & non-destructive crop)
    const size_t img_count = sn_page_image_count(engine, page_index);
    for (size_t i = 0; i < img_count; ++i) {
        SnImageView iv{};
        if (!sn_page_get_image(engine, page_index, i, &iv)) continue;
        cairo_surface_t* surf = get_or_upload_image(engine, page_index, iv.id);
        if (!surf) continue;
        const double sw = std::max(1, cairo_image_surface_get_width(surf));
        const double sh = std::max(1, cairo_image_surface_get_height(surf));
        const double cl = std::clamp<double>(iv.crop_left, 0.0, 0.95);
        const double ct = std::clamp<double>(iv.crop_top, 0.0, 0.95);
        const double cr_f = std::clamp<double>(iv.crop_right, cl + 0.02, 1.0);
        const double cb = std::clamp<double>(iv.crop_bottom, ct + 0.02, 1.0);
        const double src_w = sw * (cr_f - cl);
        const double src_h = sh * (cb - ct);

        cairo_save(cr);
        cairo_translate(cr, iv.x + iv.width * 0.5, iv.y + iv.height * 0.5);
        cairo_rotate(cr, iv.rotation_rad);
        cairo_translate(cr, -iv.width * 0.5, -iv.height * 0.5);
        cairo_rectangle(cr, 0.0, 0.0, iv.width, iv.height);
        cairo_clip(cr);
        cairo_scale(cr, iv.width / src_w, iv.height / src_h);
        cairo_set_source_surface(cr, surf, -sw * cl, -sh * ct);
        cairo_paint(cr);
        cairo_restore(cr);
    }

    // 3. Dry vector strokes (via FFI R-Tree spatial query clipped to visible viewport sub-rect)
    struct StrokeDrawCtx {
        LinuxRenderer* self;
        cairo_t*       cr;
        bool           blackboard;
    };
    StrokeDrawCtx sctx{this, cr, blackboard};
    sn_page_for_each_stroke_in_rect(
        engine,
        page_index,
        clip_page_rect,
        [](const SnStrokeView* view, void* ud) {
            auto* c = static_cast<StrokeDrawCtx*>(ud);
            if (view) c->self->draw_stroke_on(c->cr, *view, c->blackboard);
        },
        &sctx
    );

    // 4. Parametric STEM & 3D Shapes
    const size_t shape_count = sn_page_shape_count(engine, page_index);
    for (size_t i = 0; i < shape_count; ++i) {
        SnShapeView sh{};
        if (sn_page_get_shape(engine, page_index, i, &sh)) {
            draw_shape_on(cr, engine, page_index, sh, blackboard);
        }
    }

    // 5. UTF-8 TextBoxes (Pango)
    const size_t text_count = sn_page_text_count(engine, page_index);
    for (size_t i = 0; i < text_count; ++i) {
        SnTextView tv{};
        if (sn_page_get_text(engine, page_index, i, &tv)) {
            draw_text_entity_on(cr, engine, page_index, tv, blackboard);
        }
    }
}

void LinuxRenderer::draw_page(
    SnEngine* engine,
    size_t page_index,
    const SnPageInfo& page_info,
    const Camera& camera,
    float canvas_left,
    float canvas_w,
    float toolbar_h,
    bool blackboard
) {
    if (!cr_ || !engine) return;
    const double ox = -page_info.width * 0.5;
    const double oy = page_info.offset_y;
    const Vec2 tl = camera.canvas_to_screen(ox, oy, canvas_left, canvas_w, toolbar_h);
    const Vec2 br = camera.canvas_to_screen(ox + page_info.width, oy + page_info.height, canvas_left, canvas_w, toolbar_h);
    if (br.y < toolbar_h - 40.0f || tl.y > dip_h_ + 40.0f) return;

    const RectF page_rc{tl.x, tl.y, br.x - tl.x, br.y - tl.y};
    draw_elevation_shadow(page_rc, 2.0f, 1, blackboard);

    // Compute visible page sub-rect intersected with the active canvas viewport.
    const double vp_l = static_cast<double>(canvas_left);
    const double vp_t = static_cast<double>(toolbar_h);
    const double vp_r = static_cast<double>(canvas_left + canvas_w);
    const double vp_b = static_cast<double>(dip_h_);
    const double vis_l = std::max<double>(tl.x, vp_l);
    const double vis_t = std::max<double>(tl.y, vp_t);
    const double vis_r = std::min<double>(br.x, vp_r);
    const double vis_b = std::min<double>(br.y, vp_b);
    if (vis_r <= vis_l || vis_b <= vis_t) {
        stroke_rounded_rect(page_rc, 2.0f, blackboard ? ColorF{1, 1, 1, 0.08f} : ColorF{0, 0, 0, 0.08f}, 1.0f);
        return;
    }

    const double zoom = std::max(0.1, static_cast<double>(camera.zoom));
    const double dpi_scale = std::max(1.0, static_cast<double>(dpi_) / 96.0);
    const double phys_scale = zoom * dpi_scale;

    const uint64_t now_ms = steady_now_ms_linux();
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

    const double vis_px0 = std::clamp((vis_l - tl.x) / zoom, 0.0, page_info.width);
    const double vis_py0 = std::clamp((vis_t - tl.y) / zoom, 0.0, page_info.height);
    const double vis_px1 = std::clamp((vis_r - tl.x) / zoom, 0.0, page_info.width);
    const double vis_py1 = std::clamp((vis_b - tl.y) / zoom, 0.0, page_info.height);

    // Viewport-Clipped 1:1 Native-Device-Pixel Dry Cache (max 6 entries):
    // Always renders at exact (camera.zoom * dpi_scale) with ZERO 2200px page-wide cap ->
    // razor-sharp Dry Ink at 25%..800% zoom with 0.00px Wet-to-Dry shift, RGB24 SIMD blit,
    // and O(1) append-only incremental stroke stamping on pen-up!
    const uint64_t pane_bucket = static_cast<uint64_t>(std::max<long>(0, std::lround(canvas_left / 64.0f)));
    const uint64_t cache_key = page_info.id ^ (pane_bucket << 48);
    const uint32_t bg_rgba = (static_cast<uint32_t>(page_info.background.r) << 24) |
                             (static_cast<uint32_t>(page_info.background.g) << 16) |
                             (static_cast<uint32_t>(page_info.background.b) << 8) |
                             static_cast<uint32_t>(page_info.background.a);

    auto it = dry_page_cache_.find(cache_key);
    const bool geom_match = (it != dry_page_cache_.end() &&
                             it->second.holder.surf != nullptr &&
                             it->second.holder.blackboard == blackboard &&
                             it->second.template_kind == page_info.template_kind &&
                             std::abs(it->second.template_spacing - page_info.template_spacing) <= 1e-3 &&
                             it->second.bg_rgba == bg_rgba &&
                             std::abs(it->second.zoom - zoom) <= 1e-4 &&
                             std::abs(it->second.dpi_scale - dpi_scale) <= 1e-4 &&
                             vis_px0 >= it->second.page_x - 1e-3 &&
                             vis_py0 >= it->second.page_y - 1e-3 &&
                             vis_px1 <= it->second.page_x + it->second.page_w + 1e-3 &&
                             vis_py1 <= it->second.page_y + it->second.page_h + 1e-3);

    bool hit = geom_match && !it->second.dirty && (it->second.holder.gen == page_info.generation);

    // Fast path: O(1) incremental dry-layer stroke stamp on pen-up (avoids re-rendering all strokes!)
    if (!hit && geom_match) {
        const size_t cur_shapes = sn_page_shape_count(engine, page_index);
        const size_t cur_texts = sn_page_text_count(engine, page_index);
        const size_t cur_imgs = sn_page_image_count(engine, page_index);
        if (cur_shapes == 0 && cur_texts == 0 &&
            it->second.shape_count == 0 && it->second.text_count == 0 &&
            cur_imgs == it->second.image_count && !it->second.has_selected) {
            struct MetaCollect {
                std::vector<uint64_t> ids;
                bool                  any_selected = false;
            };
            MetaCollect mc{};
            mc.ids.reserve(it->second.rendered_stroke_ids.size() + 4);
            const double pad = std::max(4.0, 24.0 / zoom);
            const SnRect qrect{
                std::max(0.0, it->second.page_x - pad),
                std::max(0.0, it->second.page_y - pad),
                std::min(page_info.width, it->second.page_x + it->second.page_w + pad),
                std::min(page_info.height, it->second.page_y + it->second.page_h + pad),
            };
            sn_page_for_each_stroke_meta_in_rect(
                engine,
                page_index,
                qrect,
                [](const SnStrokeView* v, void* ud) {
                    auto* m = static_cast<MetaCollect*>(ud);
                    if (!v) return;
                    m->ids.push_back(v->id);
                    if (v->selected) m->any_selected = true;
                },
                &mc
            );

            const auto& old_ids = it->second.rendered_stroke_ids;
            const bool append_only = !mc.any_selected &&
                                     mc.ids.size() >= old_ids.size() &&
                                     std::equal(old_ids.begin(), old_ids.end(), mc.ids.begin());
            if (append_only) {
                if (mc.ids.size() > old_ids.size()) {
                    cairo_t* dc = cairo_create(it->second.holder.surf);
                    cairo_scale(dc, phys_scale, phys_scale);
                    cairo_translate(dc, -it->second.page_x, -it->second.page_y);
                    struct StampCtx {
                        LinuxRenderer* self;
                        cairo_t*       cr;
                        bool           blackboard;
                    };
                    StampCtx sctx{this, dc, blackboard};
                    for (size_t k = old_ids.size(); k < mc.ids.size(); ++k) {
                        sn_page_get_stroke_by_id(
                            engine,
                            page_index,
                            mc.ids[k],
                            [](const SnStrokeView* v, void* ud) {
                                auto* c = static_cast<StampCtx*>(ud);
                                if (v) c->self->draw_stroke_on(c->cr, *v, c->blackboard);
                            },
                            &sctx
                        );
                    }
                    cairo_destroy(dc);
                }
                it->second.rendered_stroke_ids = std::move(mc.ids);
                it->second.holder.gen = page_info.generation;
                it->second.dirty = false;
                it->second.last_used = ++dry_lru_clock_;
                hit = true;
            }
        }
    }

    if (!hit) {
        // Add a modest 48 DIP pan margin so small pans stay 100% cache hits without excess RAM.
        const double margin_page = 48.0 / zoom;
        const double cx0 = std::clamp(vis_px0 - margin_page, 0.0, page_info.width);
        const double cy0 = std::clamp(vis_py0 - margin_page, 0.0, page_info.height);
        const double cx1 = std::clamp(vis_px1 + margin_page, 0.0, page_info.width);
        const double cy1 = std::clamp(vis_py1 + margin_page, 0.0, page_info.height);

        const int sw = std::max(1, static_cast<int>(std::ceil((cx1 - cx0) * phys_scale)));
        const int sh = std::max(1, static_cast<int>(std::ceil((cy1 - cy0) * phys_scale)));

        if (sw <= 4096 && sh <= 4096) {
            if (dry_page_cache_.size() >= 6 && it == dry_page_cache_.end()) {
                auto victim = dry_page_cache_.begin();
                for (auto cur = dry_page_cache_.begin(); cur != dry_page_cache_.end(); ++cur) {
                    if (cur->second.last_used < victim->second.last_used) {
                        victim = cur;
                    }
                }
                dry_page_cache_.erase(victim);
            }

            // Opaque RGB24 surface enables Cairo/Pixman SIMD memcpy fast-path (CAIRO_OPERATOR_SOURCE)!
            cairo_surface_t* surf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, sw, sh);
            if (surf && cairo_surface_status(surf) == CAIRO_STATUS_SUCCESS) {
                cairo_t* dc = cairo_create(surf);
                cairo_scale(dc, phys_scale, phys_scale);
                cairo_translate(dc, -cx0, -cy0);
                const double pad = std::max(4.0, 24.0 / zoom);
                const SnRect query_rect{
                    std::max(0.0, cx0 - pad),
                    std::max(0.0, cy0 - pad),
                    std::min(page_info.width, cx1 + pad),
                    std::min(page_info.height, cy1 + pad),
                };
                const uint32_t phys_page_w = static_cast<uint32_t>(std::max<long>(1, std::lround(page_info.width * phys_scale)));
                draw_page_content_to(dc, engine, page_index, page_info, query_rect, phys_page_w, blackboard, false, camera_settling, pm->settle_until_ms);
                cairo_destroy(dc);

                DryPageEntry entry{};
                entry.holder.surf = surf;
                entry.holder.w = static_cast<uint32_t>(sw);
                entry.holder.h = static_cast<uint32_t>(sh);
                entry.holder.gen = page_info.generation;
                entry.holder.blackboard = blackboard;
                entry.page_id = page_info.id;
                entry.page_x = cx0;
                entry.page_y = cy0;
                entry.page_w = static_cast<double>(sw) / phys_scale;
                entry.page_h = static_cast<double>(sh) / phys_scale;
                entry.zoom = zoom;
                entry.dpi_scale = dpi_scale;
                entry.last_used = ++dry_lru_clock_;
                entry.dirty = false;
                entry.template_kind = page_info.template_kind;
                entry.template_spacing = page_info.template_spacing;
                entry.bg_rgba = bg_rgba;
                entry.shape_count = sn_page_shape_count(engine, page_index);
                entry.text_count = sn_page_text_count(engine, page_index);
                entry.image_count = sn_page_image_count(engine, page_index);
                sn_page_for_each_stroke_meta_in_rect(
                    engine,
                    page_index,
                    query_rect,
                    [](const SnStrokeView* v, void* ud) {
                        auto* e = static_cast<DryPageEntry*>(ud);
                        if (!v) return;
                        e->rendered_stroke_ids.push_back(v->id);
                        if (v->selected) e->has_selected = true;
                    },
                    &entry
                );
                dry_page_cache_[cache_key] = std::move(entry);
                it = dry_page_cache_.find(cache_key);
            } else {
                if (surf) cairo_surface_destroy(surf);
                it = dry_page_cache_.end();
            }
        } else {
            it = dry_page_cache_.end();
        }

        if (it == dry_page_cache_.end()) {
            // Direct vector fallback (always sharp, zero blur)
            cairo_save(cr_);
            cairo_translate(cr_, tl.x, tl.y);
            cairo_scale(cr_, zoom, zoom);
            cairo_rectangle(cr_, vis_px0, vis_py0, vis_px1 - vis_px0, vis_py1 - vis_py0);
            cairo_clip(cr_);
            const SnRect query_rect{vis_px0, vis_py0, vis_px1, vis_py1};
            const uint32_t phys_page_w = static_cast<uint32_t>(std::max<long>(1, std::lround(page_info.width * phys_scale)));
            draw_page_content_to(cr_, engine, page_index, page_info, query_rect, phys_page_w, blackboard, false, camera_settling, pm->settle_until_ms);
            cairo_restore(cr_);
            stroke_rounded_rect(page_rc, 2.0f, blackboard ? ColorF{1, 1, 1, 0.08f} : ColorF{0, 0, 0, 0.08f}, 1.0f);
            return;
        }
    } else {
        it->second.last_used = ++dry_lru_clock_;
    }

    if (it != dry_page_cache_.end() && it->second.holder.surf && it->second.holder.w > 0 && it->second.holder.h > 0) {
        const double dst_x = tl.x + it->second.page_x * zoom;
        const double dst_y = tl.y + it->second.page_y * zoom;
        const double inv_dpi = 1.0 / it->second.dpi_scale;
        cairo_save(cr_);
        cairo_rectangle(cr_, page_rc.x, page_rc.y, page_rc.w, page_rc.h);
        cairo_clip(cr_);
        cairo_set_operator(cr_, CAIRO_OPERATOR_SOURCE);
        cairo_translate(cr_, dst_x, dst_y);
        cairo_scale(cr_, inv_dpi, inv_dpi);
        cairo_set_source_surface(cr_, it->second.holder.surf, 0.0, 0.0);
        cairo_pattern_set_filter(cairo_get_source(cr_), CAIRO_FILTER_FAST);
        cairo_paint(cr_);
        cairo_restore(cr_);
    }

    stroke_rounded_rect(page_rc, 2.0f, blackboard ? ColorF{1, 1, 1, 0.08f} : ColorF{0, 0, 0, 0.08f}, 1.0f);
}

void LinuxRenderer::draw_wet_stroke(
    const SnPageInfo& page_info,
    const SnStrokeView& stroke,
    const Camera& camera,
    float canvas_left,
    float canvas_w,
    float toolbar_h,
    bool blackboard
) {
    if (!cr_ || !stroke.points || stroke.point_count == 0) return;
    const Vec2 tl = camera.canvas_to_screen(-page_info.width * 0.5, page_info.offset_y, canvas_left, canvas_w, toolbar_h);

    const bool is_hl = (stroke.style.kind == SN_BRUSH_HIGHLIGHTER_ROUND ||
                        stroke.style.kind == SN_BRUSH_HIGHLIGHTER_SQUARE);
    const bool is_pencil = (stroke.style.kind == SN_BRUSH_PENCIL);
    const bool can_incremental = !is_hl && !is_pencil &&
                                 stroke.style.pattern == SN_PATTERN_SOLID &&
                                 stroke.style.color.a >= 250 &&
                                 !stroke.selected;

    if (!can_incremental) {
        cairo_save(cr_);
        cairo_translate(cr_, tl.x, tl.y);
        cairo_scale(cr_, camera.zoom, camera.zoom);
        cairo_rectangle(cr_, 0.0, 0.0, page_info.width, page_info.height);
        cairo_clip(cr_);
        draw_stroke_on(cr_, stroke, blackboard);
        cairo_restore(cr_);
        return;
    }

    // O(1) Incremental Wet-Ink Buffer: only rasterizes newly appended tail segments + blits dirty bbox!
    const double dpi_scale = std::max(1.0, static_cast<double>(dpi_) / 96.0);
    const uint32_t target_w = static_cast<uint32_t>(std::max(1, static_cast<int>(std::ceil(dip_w_ * dpi_scale))));
    const uint32_t target_h = static_cast<uint32_t>(std::max(1, static_cast<int>(std::ceil(dip_h_ * dpi_scale))));

    if (target_w > 4096 || target_h > 4096) {
        cairo_save(cr_);
        cairo_translate(cr_, tl.x, tl.y);
        cairo_scale(cr_, camera.zoom, camera.zoom);
        cairo_rectangle(cr_, 0.0, 0.0, page_info.width, page_info.height);
        cairo_clip(cr_);
        draw_stroke_on(cr_, stroke, blackboard);
        cairo_restore(cr_);
        return;
    }

    if (!wet_cache_.holder.surf || wet_cache_.holder.w != target_w || wet_cache_.holder.h != target_h) {
        cairo_surface_t* surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, static_cast<int>(target_w), static_cast<int>(target_h));
        if (!surf || cairo_surface_status(surf) != CAIRO_STATUS_SUCCESS) {
            if (surf) cairo_surface_destroy(surf);
            cairo_save(cr_);
            cairo_translate(cr_, tl.x, tl.y);
            cairo_scale(cr_, camera.zoom, camera.zoom);
            cairo_rectangle(cr_, 0.0, 0.0, page_info.width, page_info.height);
            cairo_clip(cr_);
            draw_stroke_on(cr_, stroke, blackboard);
            cairo_restore(cr_);
            return;
        }
        wet_cache_ = WetInkCache{};
        wet_cache_.holder.surf = surf;
        wet_cache_.holder.w = target_w;
        wet_cache_.holder.h = target_h;
    }

    const bool same_stroke = (wet_cache_.page_id == page_info.id &&
                              wet_cache_.stroke_id == stroke.id &&
                              stroke.id != 0 &&
                              stroke.point_count > 2 &&
                              wet_cache_.blackboard == blackboard &&
                              std::abs(wet_cache_.tl_x - tl.x) <= 0.25 &&
                              std::abs(wet_cache_.tl_y - tl.y) <= 0.25 &&
                              std::abs(wet_cache_.zoom - camera.zoom) <= 1e-4 &&
                              std::abs(wet_cache_.dpi_scale - dpi_scale) <= 1e-4 &&
                              stroke.point_count >= wet_cache_.points_drawn);

    if (!same_stroke) {
        reset_wet_ink();
        wet_cache_.page_id = page_info.id;
        wet_cache_.stroke_id = stroke.id;
        wet_cache_.tl_x = tl.x;
        wet_cache_.tl_y = tl.y;
        wet_cache_.zoom = camera.zoom;
        wet_cache_.dpi_scale = dpi_scale;
        wet_cache_.blackboard = blackboard;
    }

    if (stroke.point_count > wet_cache_.points_drawn) {
        const size_t prev_n = wet_cache_.points_drawn;
        const size_t seg_start = (prev_n >= 2) ? (prev_n - 2) : 0;
        const size_t seg_end = stroke.point_count - 1;

        cairo_t* wcr = cairo_create(wet_cache_.holder.surf);
        cairo_scale(wcr, dpi_scale, dpi_scale);
        cairo_translate(wcr, tl.x, tl.y);
        cairo_scale(wcr, camera.zoom, camera.zoom);
        cairo_rectangle(wcr, 0.0, 0.0, page_info.width, page_info.height);
        cairo_clip(wcr);
        draw_stroke_segment_range(wcr, stroke, seg_start, seg_end, blackboard);
        cairo_destroy(wcr);

        const double phys_scale = camera.zoom * dpi_scale;
        for (size_t i = seg_start; i < stroke.point_count; ++i) {
            const double px = (tl.x + stroke.points[i].x * camera.zoom) * dpi_scale;
            const double py = (tl.y + stroke.points[i].y * camera.zoom) * dpi_scale;
            const double pad = std::max(6.0, static_cast<double>(stroke.points[i].radius) * phys_scale * 1.8 + 6.0);
            if (!wet_cache_.has_dirty_rect) {
                wet_cache_.dirty_min_x = px - pad;
                wet_cache_.dirty_min_y = py - pad;
                wet_cache_.dirty_max_x = px + pad;
                wet_cache_.dirty_max_y = py + pad;
                wet_cache_.has_dirty_rect = true;
            } else {
                wet_cache_.dirty_min_x = std::min(wet_cache_.dirty_min_x, px - pad);
                wet_cache_.dirty_min_y = std::min(wet_cache_.dirty_min_y, py - pad);
                wet_cache_.dirty_max_x = std::max(wet_cache_.dirty_max_x, px + pad);
                wet_cache_.dirty_max_y = std::max(wet_cache_.dirty_max_y, py + pad);
            }
        }
        wet_cache_.points_drawn = stroke.point_count;
    }

    if (wet_cache_.has_dirty_rect) {
        const double inv_dpi = 1.0 / dpi_scale;
        const double x0 = std::floor(std::max(0.0, wet_cache_.dirty_min_x)) * inv_dpi;
        const double y0 = std::floor(std::max(0.0, wet_cache_.dirty_min_y)) * inv_dpi;
        const double x1 = std::ceil(std::min(static_cast<double>(target_w), wet_cache_.dirty_max_x)) * inv_dpi;
        const double y1 = std::ceil(std::min(static_cast<double>(target_h), wet_cache_.dirty_max_y)) * inv_dpi;
        if (x1 > x0 && y1 > y0) {
            cairo_save(cr_);
            cairo_rectangle(cr_, x0, y0, x1 - x0, y1 - y0);
            cairo_clip(cr_);
            cairo_scale(cr_, inv_dpi, inv_dpi);
            cairo_set_source_surface(cr_, wet_cache_.holder.surf, 0.0, 0.0);
            cairo_pattern_set_filter(cairo_get_source(cr_), CAIRO_FILTER_FAST);
            cairo_paint(cr_);
            cairo_restore(cr_);
        }
    }
}

void LinuxRenderer::draw_shape_preview(
    const SnPageInfo& page_info,
    const SnShapeView& shape,
    const Camera& camera,
    float canvas_left,
    float canvas_w,
    float toolbar_h,
    bool blackboard
) {
    if (!cr_) return;
    const Vec2 tl = camera.canvas_to_screen(-page_info.width * 0.5, page_info.offset_y, canvas_left, canvas_w, toolbar_h);
    cairo_save(cr_);
    cairo_translate(cr_, tl.x, tl.y);
    cairo_scale(cr_, camera.zoom, camera.zoom);
    draw_shape_on(cr_, nullptr, 0, shape, blackboard);
    cairo_restore(cr_);
}

void LinuxRenderer::draw_shape_glyph(uint32_t shape_kind, RectF b, ColorF color) {
    if (!cr_) return;
    cairo_save(cr_);
    set_color(cr_, color);
    cairo_set_line_width(cr_, 1.5);
    cairo_set_line_cap(cr_, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr_, CAIRO_LINE_JOIN_ROUND);
    const double x = b.x + 2.0, y = b.y + 2.0, w = std::max(4.0f, b.w - 4.0f), h = std::max(4.0f, b.h - 4.0f);
    switch (shape_kind) {
    case SN_SHAPE_LINE:
        cairo_move_to(cr_, x, y + h); cairo_line_to(cr_, x + w, y); cairo_stroke(cr_); break;
    case SN_SHAPE_ARROW:
    case SN_SHAPE_DOUBLE_ARROW:
        cairo_move_to(cr_, x, y + h * 0.5); cairo_line_to(cr_, x + w, y + h * 0.5);
        cairo_move_to(cr_, x + w - 4, y + h * 0.5 - 3.5); cairo_line_to(cr_, x + w, y + h * 0.5); cairo_line_to(cr_, x + w - 4, y + h * 0.5 + 3.5);
        if (shape_kind == SN_SHAPE_DOUBLE_ARROW) {
            cairo_move_to(cr_, x + 4, y + h * 0.5 - 3.5); cairo_line_to(cr_, x, y + h * 0.5); cairo_line_to(cr_, x + 4, y + h * 0.5 + 3.5);
        }
        cairo_stroke(cr_); break;
    case SN_SHAPE_ELLIPSE:
        cairo_arc(cr_, x + w * 0.5, y + h * 0.5, std::min(w, h) * 0.48, 0, 2 * kPi); cairo_stroke(cr_); break;
    case SN_SHAPE_TRIANGLE_ISO:
        cairo_move_to(cr_, x + w * 0.5, y); cairo_line_to(cr_, x + w, y + h); cairo_line_to(cr_, x, y + h); cairo_close_path(cr_); cairo_stroke(cr_); break;
    case SN_SHAPE_TRIANGLE_RIGHT:
        cairo_move_to(cr_, x, y); cairo_line_to(cr_, x, y + h); cairo_line_to(cr_, x + w, y + h); cairo_close_path(cr_); cairo_stroke(cr_); break;
    case SN_SHAPE_DIAMOND:
        cairo_move_to(cr_, x + w * 0.5, y); cairo_line_to(cr_, x + w, y + h * 0.5); cairo_line_to(cr_, x + w * 0.5, y + h); cairo_line_to(cr_, x, y + h * 0.5); cairo_close_path(cr_); cairo_stroke(cr_); break;
    case SN_SHAPE_AXES_2D:
        cairo_move_to(cr_, x + w * 0.5, y); cairo_line_to(cr_, x + w * 0.5, y + h);
        cairo_move_to(cr_, x, y + h * 0.5); cairo_line_to(cr_, x + w, y + h * 0.5); cairo_stroke(cr_); break;
    case SN_SHAPE_CUBE_3D:
        cairo_rectangle(cr_, x, y + h * 0.25, w * 0.72, h * 0.72);
        cairo_rectangle(cr_, x + w * 0.28, y, w * 0.72, h * 0.72);
        cairo_move_to(cr_, x, y + h * 0.25); cairo_line_to(cr_, x + w * 0.28, y);
        cairo_move_to(cr_, x + w * 0.72, y + h * 0.25); cairo_line_to(cr_, x + w, y);
        cairo_stroke(cr_); break;
    case SN_SHAPE_PYRAMID_3D:
        cairo_move_to(cr_, x + w * 0.5, y); cairo_line_to(cr_, x, y + h * 0.85); cairo_line_to(cr_, x + w * 0.75, y + h); cairo_line_to(cr_, x + w, y + h * 0.72); cairo_line_to(cr_, x + w * 0.5, y);
        cairo_move_to(cr_, x + w * 0.5, y); cairo_line_to(cr_, x + w * 0.75, y + h);
        cairo_stroke(cr_); break;
    default:
        rounded_rect_path(cr_, {static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h)}, 2.0f);
        cairo_stroke(cr_); break;
    }
    cairo_restore(cr_);
}

bool LinuxRenderer::measure_text_caret(
    const SnTextView& tv,
    std::string_view utf8_text,
    std::string_view font_family,
    size_t caret_utf8,
    size_t sel_anchor_utf8,
    RectF& out_caret_local,
    float& out_content_h,
    std::vector<RectF>* out_sel_rects
) {
    if (!measure_cr_) return false;
    PangoLayout* layout = create_text_layout(measure_cr_, tv, utf8_text, font_family);
    int lw = 0, lh = 0;
    pango_layout_get_pixel_size(layout, &lw, &lh);
    out_content_h = std::max(static_cast<float>(lh) + 12.0f, tv.font_size * 1.45f + 8.0f);

    const std::string display = build_bullet_prefix_text(utf8_text, tv.bullet_list);
    const int idx = static_cast<int>(std::min(caret_utf8, display.size()));
    PangoRectangle strong{}, weak{};
    pango_layout_get_cursor_pos(layout, idx, &strong, &weak);
    out_caret_local = {
        6.0f + static_cast<float>(strong.x) / PANGO_SCALE,
        4.0f + static_cast<float>(strong.y) / PANGO_SCALE,
        1.8f,
        std::max(tv.font_size * 1.15f, static_cast<float>(strong.height) / PANGO_SCALE),
    };

    if (out_sel_rects) {
        out_sel_rects->clear();
        const size_t s0 = std::min(caret_utf8, sel_anchor_utf8);
        const size_t s1 = std::max(caret_utf8, sel_anchor_utf8);
        if (s1 > s0 && s1 <= display.size()) {
            PangoRectangle r0{}, r1{};
            pango_layout_get_cursor_pos(layout, static_cast<int>(s0), &r0, nullptr);
            pango_layout_get_cursor_pos(layout, static_cast<int>(s1), &r1, nullptr);
            const float x0 = 6.0f + static_cast<float>(std::min(r0.x, r1.x)) / PANGO_SCALE;
            const float x1 = 6.0f + static_cast<float>(std::max(r0.x, r1.x)) / PANGO_SCALE;
            const float y0 = 4.0f + static_cast<float>(std::min(r0.y, r1.y)) / PANGO_SCALE;
            const float h0 = std::max(tv.font_size * 1.2f, static_cast<float>(std::abs(r1.y - r0.y) + r1.height) / PANGO_SCALE);
            out_sel_rects->push_back({x0, y0, std::max(4.0f, x1 - x0), h0});
        }
    }
    g_object_unref(layout);
    return true;
}

size_t LinuxRenderer::hit_test_text_caret(
    const SnTextView& tv,
    std::string_view utf8_text,
    std::string_view font_family,
    float local_x,
    float local_y
) {
    if (!measure_cr_) return utf8_text.size();
    PangoLayout* layout = create_text_layout(measure_cr_, tv, utf8_text, font_family);
    int index = 0, trailing = 0;
    pango_layout_xy_to_index(
        layout,
        static_cast<int>(std::max(0.0f, local_x - 6.0f) * PANGO_SCALE),
        static_cast<int>(std::max(0.0f, local_y - 4.0f) * PANGO_SCALE),
        &index,
        &trailing
    );
    g_object_unref(layout);
    size_t pos = static_cast<size_t>(std::max(0, index));
    while (trailing > 0 && pos < utf8_text.size()) {
        ++pos;
        while (pos < utf8_text.size() && (static_cast<unsigned char>(utf8_text[pos]) & 0xC0u) == 0x80u) ++pos;
        --trailing;
    }
    return std::min(pos, utf8_text.size());
}

void LinuxRenderer::draw_text_editing_overlay(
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
    if (!cr_) return;
    const Vec2 tl = camera.canvas_to_screen(-page_info.width * 0.5, page_info.offset_y, canvas_left, canvas_w, toolbar_h);
    cairo_save(cr_);
    cairo_translate(cr_, tl.x, tl.y);
    cairo_scale(cr_, camera.zoom, camera.zoom);
    cairo_translate(cr_, tv.x + tv.width * 0.5, tv.y + tv.height * 0.5);
    cairo_rotate(cr_, tv.rotation_rad);
    cairo_translate(cr_, -tv.width * 0.5, -tv.height * 0.5);

    cairo_set_source_rgba(cr_, 0.0, 0.48, 1.0, 0.24);
    for (const auto& sr : sel_rects_local) {
        cairo_rectangle(cr_, sr.x, sr.y, sr.w, sr.h);
        cairo_fill(cr_);
    }
    if (show_caret) {
        cairo_set_source_rgba(cr_, 0.0, 0.48, 1.0, 0.96);
        cairo_rectangle(cr_, caret_local.x, caret_local.y, std::max(1.6f, caret_local.w), caret_local.h);
        cairo_fill(cr_);
    }
    cairo_restore(cr_);
}

void LinuxRenderer::draw_page_thumbnail(uint64_t page_id, RectF dest_rect) {
    if (!cr_) return;
    auto it = thumb_cache_.find(page_id);
    if (it == thumb_cache_.end() || !it->second.surf) {
        fill_rounded_rect(dest_rect, 4.0f, {0.95f, 0.96f, 0.98f, 1.0f});
        return;
    }
    cairo_save(cr_);
    rounded_rect_path(cr_, dest_rect, 4.0f);
    cairo_clip(cr_);
    cairo_translate(cr_, dest_rect.x, dest_rect.y);
    cairo_scale(cr_, dest_rect.w / std::max<double>(1.0, it->second.w), dest_rect.h / std::max<double>(1.0, it->second.h));
    cairo_set_source_surface(cr_, it->second.surf, 0.0, 0.0);
    cairo_paint(cr_);
    cairo_restore(cr_);
}

void LinuxRenderer::push_clip(RectF rect) {
    if (!cr_) return;
    cairo_save(cr_);
    cairo_rectangle(cr_, rect.x, rect.y, rect.w, rect.h);
    cairo_clip(cr_);
}

void LinuxRenderer::pop_clip() {
    if (!cr_) return;
    cairo_restore(cr_);
}

void LinuxRenderer::fill_rect(RectF rect, ColorF color) {
    if (!cr_) return;
    set_color(cr_, color);
    cairo_rectangle(cr_, rect.x, rect.y, rect.w, rect.h);
    cairo_fill(cr_);
}

void LinuxRenderer::fill_rounded_rect(RectF rect, float radius, ColorF color) {
    if (!cr_) return;
    set_color(cr_, color);
    rounded_rect_path(cr_, rect, radius);
    cairo_fill(cr_);
}

void LinuxRenderer::stroke_rounded_rect(RectF rect, float radius, ColorF color, float thickness) {
    if (!cr_) return;
    set_color(cr_, color);
    cairo_set_line_width(cr_, thickness);
    rounded_rect_path(cr_, rect, radius);
    cairo_stroke(cr_);
}

void LinuxRenderer::draw_elevation_shadow(RectF rect, float radius, int level, bool dark_ui) {
    if (!cr_) return;
    // Fast 2-layer elevation shadow (ambient + contact) to avoid 5x full-screen CPU alpha fills!
    const float base_a = dark_ui ? 0.14f : 0.055f;
    const float spread = (level >= 2) ? 5.0f : 2.8f;
    const float dy = (level >= 2) ? 3.5f : 2.0f;
    fill_rounded_rect(
        {rect.x - spread, rect.y - spread * 0.35f + dy, rect.w + spread * 2.0f, rect.h + spread * 1.5f},
        radius + spread * 0.55f,
        {0.0f, 0.0f, 0.0f, base_a * 0.55f}
    );
    fill_rounded_rect(
        {rect.x - 1.2f, rect.y + 1.0f, rect.w + 2.4f, rect.h + 1.8f},
        radius + 0.8f,
        {0.0f, 0.0f, 0.0f, base_a * 0.85f}
    );
}

void LinuxRenderer::fill_circle(float cx, float cy, float radius, ColorF color) {
    if (!cr_) return;
    set_color(cr_, color);
    cairo_arc(cr_, cx, cy, std::max(0.1f, radius), 0.0, 2.0 * kPi);
    cairo_fill(cr_);
}

void LinuxRenderer::stroke_circle(float cx, float cy, float radius, ColorF color, float thickness) {
    if (!cr_) return;
    set_color(cr_, color);
    cairo_set_line_width(cr_, thickness);
    cairo_arc(cr_, cx, cy, std::max(0.1f, radius), 0.0, 2.0 * kPi);
    cairo_stroke(cr_);
}

void LinuxRenderer::draw_line(float x1, float y1, float x2, float y2, ColorF color, float thickness, bool dashed) {
    if (!cr_) return;
    cairo_save(cr_);
    set_color(cr_, color);
    cairo_set_line_width(cr_, thickness);
    cairo_set_line_cap(cr_, CAIRO_LINE_CAP_ROUND);
    if (dashed) {
        const double d[2] = {5.0, 4.0};
        cairo_set_dash(cr_, d, 2, 0.0);
    }
    cairo_move_to(cr_, x1, y1);
    cairo_line_to(cr_, x2, y2);
    cairo_stroke(cr_);
    cairo_restore(cr_);
}

void LinuxRenderer::draw_polyline(const Vec2* pts, size_t count, ColorF color, float thickness, bool closed, bool dashed) {
    if (!cr_ || !pts || count < 2) return;
    cairo_save(cr_);
    set_color(cr_, color);
    cairo_set_line_width(cr_, thickness);
    cairo_set_line_cap(cr_, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr_, CAIRO_LINE_JOIN_ROUND);
    if (dashed) {
        const double d[2] = {5.0, 4.0};
        cairo_set_dash(cr_, d, 2, 0.0);
    }
    cairo_move_to(cr_, pts[0].x, pts[0].y);
    for (size_t i = 1; i < count; ++i) {
        cairo_line_to(cr_, pts[i].x, pts[i].y);
    }
    if (closed) cairo_close_path(cr_);
    cairo_stroke(cr_);
    cairo_restore(cr_);
}

void LinuxRenderer::draw_svg_path(cairo_t* cr, const char* path_str, float view_box, RectF bounds, ColorF color) {
    if (!cr || !path_str || !*path_str) return;

    auto it = svg_path_cache_.find(path_str);
    if (it == svg_path_cache_.end()) {
        std::vector<SvgCmd> cmds;
        cmds.reserve(64);
        const char* p = path_str;
        auto skip_ws = [&]() {
            while (*p && (*p == ' ' || *p == ',' || *p == '\t' || *p == '\n' || *p == '\r')) ++p;
        };

        char cmd = 0;
        double cx = 0.0, cy = 0.0, sx = 0.0, sy = 0.0;
        while (*p) {
            skip_ws();
            if (!*p) break;
            if (std::isalpha(static_cast<unsigned char>(*p))) {
                cmd = *p++;
            } else if (cmd == 0) {
                break;
            }
            if (cmd == 'Z' || cmd == 'z') {
                cmds.push_back({SvgCmd::Op::Close, 0, 0, 0, 0, 0, 0});
                cx = sx;
                cy = sy;
                cmd = 0;
                continue;
            }
            double a = 0, b = 0, c = 0, d = 0, e = 0, f = 0;
            switch (cmd) {
            case 'M':
            case 'm':
                if (parse_ascii_double(p, a) && parse_ascii_double(p, b)) {
                    if (cmd == 'm') { a += cx; b += cy; }
                    cmds.push_back({SvgCmd::Op::MoveTo, a, b, 0, 0, 0, 0});
                    cx = sx = a;
                    cy = sy = b;
                    cmd = (cmd == 'm') ? 'l' : 'L';
                } else {
                    ++p;
                }
                break;
            case 'L':
            case 'l':
                if (parse_ascii_double(p, a) && parse_ascii_double(p, b)) {
                    if (cmd == 'l') { a += cx; b += cy; }
                    cmds.push_back({SvgCmd::Op::LineTo, a, b, 0, 0, 0, 0});
                    cx = a;
                    cy = b;
                } else {
                    ++p;
                }
                break;
            case 'H':
            case 'h':
                if (parse_ascii_double(p, a)) {
                    if (cmd == 'h') { a += cx; }
                    cmds.push_back({SvgCmd::Op::LineTo, a, cy, 0, 0, 0, 0});
                    cx = a;
                } else {
                    ++p;
                }
                break;
            case 'V':
            case 'v':
                if (parse_ascii_double(p, a)) {
                    if (cmd == 'v') { a += cy; }
                    cmds.push_back({SvgCmd::Op::LineTo, cx, a, 0, 0, 0, 0});
                    cy = a;
                } else {
                    ++p;
                }
                break;
            case 'C':
            case 'c':
                if (parse_ascii_double(p, a) && parse_ascii_double(p, b) &&
                    parse_ascii_double(p, c) && parse_ascii_double(p, d) &&
                    parse_ascii_double(p, e) && parse_ascii_double(p, f)) {
                    if (cmd == 'c') {
                        a += cx; b += cy;
                        c += cx; d += cy;
                        e += cx; f += cy;
                    }
                    cmds.push_back({SvgCmd::Op::CurveTo, a, b, c, d, e, f});
                    cx = e;
                    cy = f;
                } else {
                    ++p;
                }
                break;
            default:
                ++p;
                break;
            }
        }
        it = svg_path_cache_.emplace(path_str, std::move(cmds)).first;
    }

    cairo_save(cr);
    cairo_translate(cr, bounds.x, bounds.y);
    cairo_scale(cr, bounds.w / view_box, bounds.h / view_box);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
    set_color(cr, color);
    cairo_new_path(cr);
    for (const auto& cm : it->second) {
        switch (cm.op) {
        case SvgCmd::Op::MoveTo:
            cairo_move_to(cr, cm.a, cm.b);
            break;
        case SvgCmd::Op::LineTo:
            cairo_line_to(cr, cm.a, cm.b);
            break;
        case SvgCmd::Op::CurveTo:
            cairo_curve_to(cr, cm.a, cm.b, cm.c, cm.d, cm.e, cm.f);
            break;
        case SvgCmd::Op::Close:
            cairo_close_path(cr);
            break;
        }
    }
    cairo_fill(cr);
    cairo_restore(cr);
}

void LinuxRenderer::draw_icon(ToolbarIcon icon, RectF bounds, ColorF color, bool active) {
    if (!cr_) return;
    if (const char* path = pick_icon_path(icon, active)) {
        draw_svg_path(cr_, path, 20.0f, bounds, color);
    }
}

void LinuxRenderer::draw_brand_logo(RectF bounds, ColorF color) {
    if (!cr_) return;
    draw_svg_path(cr_, swiftnote::icons::kSwiftNoteLogoPath, 1008.0f, bounds, color);
}

void LinuxRenderer::draw_toggle_switch(RectF bounds, float progress, bool dark_ui) {
    if (!cr_) return;
    const float t = clamp_f(progress, 0.0f, 1.0f);
    const ColorF off_col = dark_ui ? ColorF::from_rgba8(0x3A, 0x3F, 0x4C, 255) : ColorF::from_rgba8(0xD2, 0xD6, 0xDF, 255);
    const ColorF on_col = dark_ui ? ColorF::from_rgba8(0x30, 0xD1, 0x58, 255) : ColorF::from_rgba8(0x34, 0xC7, 0x59, 255);
    const ColorF track{
        off_col.r + (on_col.r - off_col.r) * t,
        off_col.g + (on_col.g - off_col.g) * t,
        off_col.b + (on_col.b - off_col.b) * t,
        1.0f,
    };
    fill_rounded_rect(bounds, bounds.h * 0.5f, track);
    const float knob_r = bounds.h * 0.5f - 2.2f;
    const float kx = bounds.x + knob_r + 2.2f + (bounds.w - 2.0f * (knob_r + 2.2f)) * t;
    const float ky = bounds.y + bounds.h * 0.5f;
    fill_circle(kx, ky + 0.8f, knob_r + 0.5f, {0.0f, 0.0f, 0.0f, 0.16f});
    fill_circle(kx, ky, knob_r, {1.0f, 1.0f, 1.0f, 1.0f});
}

void LinuxRenderer::draw_sv_gradient(RectF rect, float hue_deg) {
    if (!cr_) return;
    const ColorF pure = hsv_to_rgb(hue_deg, 1.0f, 1.0f);
    cairo_save(cr_);
    rounded_rect_path(cr_, rect, 6.0f);
    cairo_clip(cr_);

    cairo_pattern_t* horiz = cairo_pattern_create_linear(rect.x, rect.y, rect.right(), rect.y);
    cairo_pattern_add_color_stop_rgba(horiz, 0.0, 1.0, 1.0, 1.0, 1.0);
    cairo_pattern_add_color_stop_rgba(horiz, 1.0, pure.r, pure.g, pure.b, 1.0);
    cairo_set_source(cr_, horiz);
    cairo_paint(cr_);
    cairo_pattern_destroy(horiz);

    cairo_pattern_t* vert = cairo_pattern_create_linear(rect.x, rect.y, rect.x, rect.bottom());
    cairo_pattern_add_color_stop_rgba(vert, 0.0, 0.0, 0.0, 0.0, 0.0);
    cairo_pattern_add_color_stop_rgba(vert, 1.0, 0.0, 0.0, 0.0, 1.0);
    cairo_set_source(cr_, vert);
    cairo_paint(cr_);
    cairo_pattern_destroy(vert);
    cairo_restore(cr_);
}

void LinuxRenderer::draw_hue_bar(RectF rect) {
    if (!cr_) return;
    cairo_save(cr_);
    rounded_rect_path(cr_, rect, rect.h * 0.5f);
    cairo_clip(cr_);
    cairo_pattern_t* pat = cairo_pattern_create_linear(rect.x, rect.y, rect.right(), rect.y);
    cairo_pattern_add_color_stop_rgb(pat, 0.0 / 6.0, 1.0, 0.0, 0.0);
    cairo_pattern_add_color_stop_rgb(pat, 1.0 / 6.0, 1.0, 1.0, 0.0);
    cairo_pattern_add_color_stop_rgb(pat, 2.0 / 6.0, 0.0, 1.0, 0.0);
    cairo_pattern_add_color_stop_rgb(pat, 3.0 / 6.0, 0.0, 1.0, 1.0);
    cairo_pattern_add_color_stop_rgb(pat, 4.0 / 6.0, 0.0, 0.0, 1.0);
    cairo_pattern_add_color_stop_rgb(pat, 5.0 / 6.0, 1.0, 0.0, 1.0);
    cairo_pattern_add_color_stop_rgb(pat, 1.0,       1.0, 0.0, 0.0);
    cairo_set_source(cr_, pat);
    cairo_paint(cr_);
    cairo_pattern_destroy(pat);
    cairo_restore(cr_);
}

void LinuxRenderer::draw_alpha_bar(RectF rect, ColorF base_rgb) {
    if (!cr_) return;
    cairo_save(cr_);
    rounded_rect_path(cr_, rect, rect.h * 0.5f);
    cairo_clip(cr_);
    fill_rect(rect, {0.88f, 0.89f, 0.92f, 1.0f});
    cairo_pattern_t* pat = cairo_pattern_create_linear(rect.x, rect.y, rect.right(), rect.y);
    cairo_pattern_add_color_stop_rgba(pat, 0.0, base_rgb.r, base_rgb.g, base_rgb.b, 0.0);
    cairo_pattern_add_color_stop_rgba(pat, 1.0, base_rgb.r, base_rgb.g, base_rgb.b, 1.0);
    cairo_set_source(cr_, pat);
    cairo_paint(cr_);
    cairo_pattern_destroy(pat);
    cairo_restore(cr_);
}

void LinuxRenderer::draw_text(
    std::string_view utf8_text,
    RectF bounds,
    float font_size,
    ColorF color,
    bool bold,
    int h_align
) {
    draw_text_styled(utf8_text, "Plus Jakarta Sans", bounds, font_size, color, bold, h_align);
}

void LinuxRenderer::draw_text_styled(
    std::string_view utf8_text,
    std::string_view font_family,
    RectF bounds,
    float font_size,
    ColorF color,
    bool bold,
    int h_align
) {
    if (!cr_ || utf8_text.empty() || bounds.w <= 1.0f || bounds.h <= 1.0f) return;

    const double dpi_scale = std::max(1.0, static_cast<double>(dpi_) / 96.0);
    const int bw_dip = static_cast<int>(std::ceil(bounds.w));
    const int bh_dip = static_cast<int>(std::ceil(bounds.h));
    const int pw = static_cast<int>(std::ceil(bw_dip * dpi_scale));
    const int ph = static_cast<int>(std::ceil(bh_dip * dpi_scale));

    // Bounded 128-entry LRU Pango UI text surface cache: eliminates per-frame Fontconfig/HarfBuzz
    // shaping overhead for toolbar, sidebar, and HUD labels while writing at 60-240Hz!
    if (pw > 0 && ph > 0 && pw <= 1024 && ph <= 256 && utf8_text.size() <= 160) {
        const uint32_t col_key = (static_cast<uint32_t>(clamp_f(color.r * 255.0f, 0.0f, 255.0f)) << 24) |
                                 (static_cast<uint32_t>(clamp_f(color.g * 255.0f, 0.0f, 255.0f)) << 16) |
                                 (static_cast<uint32_t>(clamp_f(color.b * 255.0f, 0.0f, 255.0f)) << 8) |
                                 static_cast<uint32_t>(clamp_f(color.a * 255.0f, 0.0f, 255.0f));
        char hdr[96]{};
        const int hlen = std::snprintf(
            hdr, sizeof(hdr), "%d|%d|%d|%d|%d|%u|%d|",
            bw_dip, bh_dip, static_cast<int>(std::lround(font_size * 4.0f)),
            bold ? 1 : 0, h_align, col_key, static_cast<int>(std::lround(dpi_scale * 100.0))
        );
        std::string key;
        key.reserve(static_cast<size_t>(std::max(0, hlen)) + font_family.size() + utf8_text.size() + 2);
        if (hlen > 0) key.append(hdr, static_cast<size_t>(hlen));
        key.append(font_family.data(), font_family.size());
        key.push_back('|');
        key.append(utf8_text.data(), utf8_text.size());

        auto it = ui_text_cache_.find(key);
        if (it == ui_text_cache_.end()) {
            if (ui_text_cache_.size() >= 128) {
                auto victim = ui_text_cache_.begin();
                for (auto cur = ui_text_cache_.begin(); cur != ui_text_cache_.end(); ++cur) {
                    if (cur->second.last_used < victim->second.last_used) {
                        victim = cur;
                    }
                }
                ui_text_cache_.erase(victim);
            }
            cairo_surface_t* surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pw, ph);
            if (surf && cairo_surface_status(surf) == CAIRO_STATUS_SUCCESS) {
                cairo_t* tcr = cairo_create(surf);
                cairo_scale(tcr, dpi_scale, dpi_scale);
                PangoLayout* layout = pango_cairo_create_layout(tcr);
                std::string fam = font_family.empty() ? "Plus Jakarta Sans" : std::string(font_family);
                PangoFontDescription* desc = pango_font_description_new();
                pango_font_description_set_family(desc, fam.c_str());
                pango_font_description_set_weight(desc, bold ? PANGO_WEIGHT_SEMIBOLD : PANGO_WEIGHT_NORMAL);
                pango_font_description_set_absolute_size(desc, std::max(6.0, static_cast<double>(font_size)) * PANGO_SCALE);
                pango_layout_set_font_description(layout, desc);
                pango_font_description_free(desc);

                pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
                pango_layout_set_width(layout, static_cast<int>(bounds.w * PANGO_SCALE));
                if (h_align == 1) pango_layout_set_alignment(layout, PANGO_ALIGN_CENTER);
                else if (h_align == 2) pango_layout_set_alignment(layout, PANGO_ALIGN_RIGHT);
                else pango_layout_set_alignment(layout, PANGO_ALIGN_LEFT);

                pango_layout_set_text(layout, utf8_text.data(), static_cast<int>(utf8_text.size()));
                int tw = 0, th = 0;
                pango_layout_get_pixel_size(layout, &tw, &th);
                const double ty = (bounds.h - static_cast<double>(th)) * 0.5;
                cairo_move_to(tcr, 0.0, ty);
                set_color(tcr, color);
                pango_cairo_show_layout(tcr, layout);
                g_object_unref(layout);
                cairo_destroy(tcr);

                TextCacheEntry entry{};
                entry.holder.surf = surf;
                entry.holder.w = static_cast<uint32_t>(pw);
                entry.holder.h = static_cast<uint32_t>(ph);
                entry.last_used = ++text_lru_clock_;
                it = ui_text_cache_.emplace(std::move(key), std::move(entry)).first;
            } else {
                if (surf) cairo_surface_destroy(surf);
            }
        } else {
            it->second.last_used = ++text_lru_clock_;
        }

        if (it != ui_text_cache_.end() && it->second.holder.surf) {
            const double inv_dpi = 1.0 / dpi_scale;
            cairo_save(cr_);
            cairo_rectangle(cr_, bounds.x, bounds.y, bounds.w, bounds.h);
            cairo_clip(cr_);
            cairo_translate(cr_, std::round(bounds.x * dpi_scale) * inv_dpi, std::round(bounds.y * dpi_scale) * inv_dpi);
            cairo_scale(cr_, inv_dpi, inv_dpi);
            cairo_set_source_surface(cr_, it->second.holder.surf, 0.0, 0.0);
            cairo_pattern_set_filter(cairo_get_source(cr_), CAIRO_FILTER_FAST);
            cairo_paint(cr_);
            cairo_restore(cr_);
            return;
        }
    }

    cairo_save(cr_);
    cairo_rectangle(cr_, bounds.x, bounds.y, bounds.w, bounds.h);
    cairo_clip(cr_);

    PangoLayout* layout = pango_cairo_create_layout(cr_);
    std::string fam = font_family.empty() ? "Plus Jakarta Sans" : std::string(font_family);
    PangoFontDescription* desc = pango_font_description_new();
    pango_font_description_set_family(desc, fam.c_str());
    pango_font_description_set_weight(desc, bold ? PANGO_WEIGHT_SEMIBOLD : PANGO_WEIGHT_NORMAL);
    pango_font_description_set_absolute_size(desc, std::max(6.0, static_cast<double>(font_size)) * PANGO_SCALE);
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);

    pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
    pango_layout_set_width(layout, static_cast<int>(bounds.w * PANGO_SCALE));
    if (h_align == 1) pango_layout_set_alignment(layout, PANGO_ALIGN_CENTER);
    else if (h_align == 2) pango_layout_set_alignment(layout, PANGO_ALIGN_RIGHT);
    else pango_layout_set_alignment(layout, PANGO_ALIGN_LEFT);

    pango_layout_set_text(layout, utf8_text.data(), static_cast<int>(utf8_text.size()));
    int tw = 0, th = 0;
    pango_layout_get_pixel_size(layout, &tw, &th);
    const double ty = bounds.y + (bounds.h - static_cast<double>(th)) * 0.5;
    cairo_move_to(cr_, bounds.x, ty);
    set_color(cr_, color);
    pango_cairo_show_layout(cr_, layout);
    g_object_unref(layout);
    cairo_restore(cr_);
}

void LinuxRenderer::draw_ruler(
    const RulerState& ruler,
    const Camera& camera,
    float canvas_left,
    float canvas_w,
    float toolbar_h,
    bool blackboard
) {
    if (!cr_ || !ruler.visible) return;
    const Vec2 center = camera.canvas_to_screen(ruler.center_x, ruler.center_y, canvas_left, canvas_w, toolbar_h);
    const float w = static_cast<float>(ruler.length * camera.zoom);
    const float h = static_cast<float>(ruler.width * camera.zoom);

    cairo_save(cr_);
    cairo_translate(cr_, center.x, center.y);
    cairo_rotate(cr_, ruler.angle_rad);

    const RectF body{-w * 0.5f, -h * 0.5f, w, h};
    const ColorF bg = blackboard ? ColorF{0.16f, 0.19f, 0.26f, 0.90f} : ColorF{0.98f, 0.98f, 0.99f, 0.92f};
    const ColorF border = blackboard ? ColorF{0.55f, 0.68f, 0.92f, 0.55f} : ColorF{0.20f, 0.26f, 0.36f, 0.45f};
    const ColorF tick_col = blackboard ? ColorF{0.92f, 0.95f, 1.0f, 0.72f} : ColorF{0.16f, 0.20f, 0.28f, 0.72f};

    fill_rounded_rect(body, 6.0f, bg);
    stroke_rounded_rect(body, 6.0f, border, 1.2f);

    const double step_px = 10.0 * camera.zoom;
    if (step_px >= 4.0) {
        set_color(cr_, tick_col);
        cairo_set_line_width(cr_, 1.0);
        int idx = 0;
        for (double x = -w * 0.5 + 16.0; x < w * 0.5 - 16.0; x += step_px, ++idx) {
            const double len = (idx % 5 == 0) ? 11.0 : 6.0;
            cairo_move_to(cr_, x, -h * 0.5);
            cairo_line_to(cr_, x, -h * 0.5 + len);
            cairo_move_to(cr_, x, h * 0.5);
            cairo_line_to(cr_, x, h * 0.5 - len);
        }
        cairo_stroke(cr_);
    }

    // Dual-end rotation knobs + live degree badge
    const float knob_off = w * 0.5f - 18.0f;
    const ColorF accent{0.0f, 0.48f, 1.0f, 1.0f};
    for (float sx : {-knob_off, knob_off}) {
        fill_circle(sx, 0.0f, 6.0f, accent);
        stroke_circle(sx, 0.0f, 6.0f, {1, 1, 1, 1}, 1.5f);
    }

    // Protractor arc while rotating
    if (ruler.rotating) {
        stroke_circle(0.0f, 0.0f, std::min(w * 0.22f, 52.0f), {0.0f, 0.48f, 1.0f, 0.45f}, 1.6f);
    }

    double deg = std::fmod(ruler.angle_rad * 180.0 / kPi, 360.0);
    if (deg < 0.0) deg += 360.0;
    char abuf[32]{};
    std::snprintf(abuf, sizeof(abuf), "%.1f\xC2\xB0", deg);
    draw_text(abuf, {-42.0f, -11.0f, 84.0f, 22.0f}, 12.0f, accent, true, 1);

    cairo_restore(cr_);
}

} // namespace swiftnote
