#include "swiftnote/app.hpp"
#include "swiftnote/i18n.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace swiftnote {

namespace {

constexpr double kPiD = 3.14159265358979323846;

constexpr std::array<const char*, 7> kCleanFonts = {
    "Plus Jakarta Sans",
    "Segoe UI Variable",
    "Georgia",
    "Cambria Math",
    "Consolas",
    "Patrick Hand",
    "Arial",
};

constexpr std::array<SnColor, 6> kQuickColors = {{
    {0x18, 0x18, 0x1B, 255}, // Graphite Black
    {0x00, 0x7A, 0xFF, 255}, // Apple Blue
    {0xE5, 0x39, 0x35, 255}, // Crimson Red
    {0x2E, 0x7D, 0x32, 255}, // Emerald Green
    {0xF5, 0x9E, 0x0B, 255}, // Warm Amber
    {0x7C, 0x3A, 0xED, 255}, // Royal Violet
}};

constexpr std::array<SnColor, 12> kTextColorPalette = {{
    {0x18, 0x18, 0x1B, 255}, // Charcoal Ink
    {0x00, 0x7A, 0xFF, 255}, // Apple Blue
    {0x12, 0x56, 0x87, 255}, // Deep Ocean
    {0xE5, 0x39, 0x35, 255}, // Crimson Red
    {0xAF, 0x52, 0xDE, 255}, // Apple Purple
    {0x2E, 0x7D, 0x32, 255}, // Forest Green
    {0xFF, 0x95, 0x00, 255}, // Warm Orange
    {0x32, 0xAD, 0xE6, 255}, // Sky Cyan
    {0xEA, 0xB3, 0x08, 255}, // Rich Gold
    {0xEC, 0x48, 0x99, 255}, // Vivid Pink
    {0x64, 0x74, 0x8B, 255}, // Slate Gray
    {0xF5, 0xF7, 0xFA, 255}, // Chalk White
}};

enum CtxHitKind : int {
    kCtxMultiToggle = 1,
    kCtxDuplicate = 2,
    kCtxDelete = 3,
    kCtxGroupColor = 4,
    kCtxGroupWidthDec = 5,
    kCtxGroupWidthInc = 6,
    kCtxShapeStrokeColor = 10,
    kCtxShapeFillToggle = 11,
    kCtxShapeWidthDec = 12,
    kCtxShapeWidthInc = 13,
    kCtxShapePatternCycle = 14,
    kCtxShapeOpacityCycle = 15,
    kCtxTextFontDropdown = 20,
    kCtxTextFontPick = 29,
    kCtxTextSizeEdit = 19,
    kCtxTextSizeDec = 21,
    kCtxTextSizeInc = 22,
    kCtxTextBold = 23,
    kCtxTextItalic = 24,
    kCtxTextUnderline = 25,
    kCtxTextColorToggle = 26,
    kCtxTextAlignCycle = 27,
    kCtxTextBullet = 28,
    kCtxImgCropToggle = 30,
    kCtxImgCropReset = 31,
    kCtxTextColorPreset = 32,
    kCtxTextColorSaved = 33,
    kCtxTextColorSaveCustom = 34,
};

inline double clamp_d(double v, double lo, double hi) noexcept {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline float clamp_f(float v, float lo, float hi) noexcept {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline void rgb_to_hsv_ctx(SnColor c, float& h, float& s, float& v, float& a) noexcept {
    const float r = c.r / 255.0f;
    const float g = c.g / 255.0f;
    const float b = c.b / 255.0f;
    a = c.a / 255.0f;
    const float mx = std::max({r, g, b});
    const float mn = std::min({r, g, b});
    const float d = mx - mn;
    v = mx;
    s = (mx > 1e-5f) ? (d / mx) : 0.0f;
    if (d < 1e-5f) {
        h = 0.0f;
    } else if (mx == r) {
        h = 60.0f * std::fmod((g - b) / d, 6.0f);
    } else if (mx == g) {
        h = 60.0f * ((b - r) / d + 2.0f);
    } else {
        h = 60.0f * ((r - g) / d + 4.0f);
    }
    if (h < 0.0f) h += 360.0f;
}

inline SnColor hsv_to_sn_ctx(float h_deg, float s, float v, float a) noexcept {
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
    return {
        static_cast<uint8_t>(std::round(clamp_f(r + m, 0.0f, 1.0f) * 255.0f)),
        static_cast<uint8_t>(std::round(clamp_f(g + m, 0.0f, 1.0f) * 255.0f)),
        static_cast<uint8_t>(std::round(clamp_f(b + m, 0.0f, 1.0f) * 255.0f)),
        static_cast<uint8_t>(std::round(clamp_f(a, 0.0f, 1.0f) * 255.0f)),
    };
}

inline Vec2 local_to_page_pt(double x, double y, double w, double h, double rot, double lx, double ly) noexcept {
    const double cx = x + w * 0.5;
    const double cy = y + h * 0.5;
    const double dx = lx - w * 0.5;
    const double dy = ly - h * 0.5;
    const double c = std::cos(rot);
    const double s = std::sin(rot);
    return {static_cast<float>(cx + dx * c - dy * s), static_cast<float>(cy + dx * s + dy * c)};
}

inline void page_to_local_pt(double x, double y, double w, double h, double rot, double px, double py, double& out_lx, double& out_ly) noexcept {
    const double cx = x + w * 0.5;
    const double cy = y + h * 0.5;
    const double dx = px - cx;
    const double dy = py - cy;
    const double c = std::cos(-rot);
    const double s = std::sin(-rot);
    out_lx = dx * c - dy * s + w * 0.5;
    out_ly = dx * s + dy * c + h * 0.5;
}

inline void append_utf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

inline size_t utf8_prev_char(const std::string& s, size_t pos) noexcept {
    if (pos == 0) return 0;
    size_t i = std::min(pos, s.size()) - 1;
    while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0u) == 0x80u) --i;
    return i;
}

inline size_t utf8_next_char(const std::string& s, size_t pos) noexcept {
    if (pos >= s.size()) return s.size();
    size_t i = pos + 1;
    while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0u) == 0x80u) ++i;
    return i;
}

inline bool same_rgb(SnColor a, SnColor b) noexcept {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

struct ObjectBox {
    double x = 0.0;
    double y = 0.0;
    double w = 40.0;
    double h = 40.0;
    double rot = 0.0;
};

} // namespace

// ---- Text Editing Lifecycle (DirectWrite UTF-8 + Vietnamese IME) ----

void SwiftNoteApp::begin_text_edit(int32_t page_index, uint64_t text_id, bool place_caret_end) {
    if (!engine_ || page_index < 0 || text_id == 0) return;
    if (text_edit_active_ && (text_edit_page_ != page_index || text_edit_id_ != text_id)) {
        finish_text_edit(true);
    }
    SnTextView tv{};
    if (!sn_page_get_text_by_id(engine_, static_cast<size_t>(page_index), text_id, &tv)) return;

    const size_t len = sn_page_get_text_content(engine_, static_cast<size_t>(page_index), text_id, nullptr, 0);
    text_edit_buf_.assign(len + 1, '\0');
    if (len > 0) sn_page_get_text_content(engine_, static_cast<size_t>(page_index), text_id, text_edit_buf_.data(), text_edit_buf_.size());
    text_edit_buf_.resize(len);
    text_edit_initial_ = text_edit_buf_;

    char fbuf[96]{};
    const size_t flen = sn_page_get_text_font(engine_, static_cast<size_t>(page_index), text_id, fbuf, sizeof(fbuf));
    text_edit_font_ = (flen > 0) ? std::string(fbuf) : std::string("Plus Jakarta Sans");

    text_edit_active_ = true;
    text_edit_page_ = page_index;
    text_edit_id_ = text_id;
    text_edit_caret_ = place_caret_end ? text_edit_buf_.size() : 0;
    text_edit_anchor_ = text_edit_caret_;
    text_caret_reset_ms_ = host_.now_ms ? host_.now_ms() : 0;
    sync_text_edit_layout();
}

void SwiftNoteApp::finish_text_edit(bool commit_undo) {
    if (!text_edit_active_ || !engine_) {
        text_edit_active_ = false;
        return;
    }
    const int32_t pidx = text_edit_page_;
    const uint64_t tid = text_edit_id_;
    text_edit_active_ = false;
    text_edit_sel_rects_.clear();

    if (pidx >= 0 && tid > 0) {
        if (text_edit_buf_.empty()) {
            // Remove empty abandoned TextBox cleanly so canvas stays spotless
            SnSelectionInfo si{};
            if (sn_selection_get_info(engine_, &si) && si.single_kind == SN_SEL_TEXT && si.single_id == tid) {
                sn_selection_delete(engine_);
            }
        } else if (commit_undo && text_edit_buf_ != text_edit_initial_) {
            // Restore initial then commit Undo transaction atomically
            sn_text_set_content(engine_, static_cast<size_t>(pidx), tid, text_edit_initial_.c_str(), 0.0, false);
            sn_text_set_content(engine_, static_cast<size_t>(pidx), tid, text_edit_buf_.c_str(), 0.0, true);
            if (renderer_) renderer_->invalidate_page_thumbnails();
            sync_window_title();
        }
    }
    text_edit_page_ = -1;
    text_edit_id_ = 0;
}

void SwiftNoteApp::sync_text_edit_layout() {
    if (!text_edit_active_ || !engine_ || !renderer_ || text_edit_page_ < 0) return;
    SnTextView tv{};
    SnPageInfo pi{};
    if (!sn_page_get_text_by_id(engine_, static_cast<size_t>(text_edit_page_), text_edit_id_, &tv) ||
        !sn_doc_get_page_info(engine_, static_cast<size_t>(text_edit_page_), &pi)) {
        return;
    }
    float content_h = static_cast<float>(tv.height);
    if (renderer_->measure_text_caret(
            tv, text_edit_buf_, text_edit_font_, text_edit_caret_, text_edit_anchor_,
            text_edit_caret_local_, content_h, &text_edit_sel_rects_)) {
        if (content_h > tv.height + 1.0) {
            sn_text_set_content(engine_, static_cast<size_t>(text_edit_page_), text_edit_id_, text_edit_buf_.c_str(), content_h, false);
        }
        // Keep Win32 Vietnamese IME candidate window anchored right below the live caret!
        if (host_.set_ime_caret_rect) {
            const Vec2 page_pt = local_to_page_pt(
                tv.x, tv.y, tv.width, tv.height, tv.rotation_rad,
                text_edit_caret_local_.x, text_edit_caret_local_.y
            );
            const Vec2 scr = camera_.canvas_to_screen(
                -pi.width * 0.5 + page_pt.x,
                pi.offset_y + page_pt.y,
                canvas_left(), canvas_width(), canvas_top_y()
            );
            host_.set_ime_caret_rect(scr.x, scr.y, static_cast<float>(text_edit_caret_local_.h * camera_.zoom));
        }
    }
}

void SwiftNoteApp::commit_ctx_size_edit() {
    if (!ctx_size_editing_) return;
    ctx_size_editing_ = false;
    if (!engine_ || ctx_size_buf_.empty()) {
        ctx_size_buf_.clear();
        return;
    }
    const float parsed = std::strtof(ctx_size_buf_.c_str(), nullptr);
    ctx_size_buf_.clear();
    if (parsed < 4.0f) return;
    const float clamped = clamp_f(parsed, 6.0f, 144.0f);

    SnSelectionInfo si{};
    if (!sn_selection_get_info(engine_, &si) || si.page_index < 0 || si.single_kind != SN_SEL_TEXT) return;
    SnTextView tv{};
    if (!sn_page_get_text_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &tv)) return;
    char fbuf[96]{};
    sn_page_get_text_font(engine_, static_cast<size_t>(si.page_index), si.single_id, fbuf, sizeof(fbuf));
    const char* font = fbuf[0] ? fbuf : "Plus Jakarta Sans";
    tv.font_size = clamped;
    sn_text_update_style(engine_, static_cast<size_t>(si.page_index), tv, font, true);
    if (text_edit_active_) sync_text_edit_layout();
    if (renderer_) renderer_->invalidate_page_thumbnails();
    sync_window_title();
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::on_text_char(uint32_t codepoint) {
    if (open_flyout_ == FlyoutKind::UnsavedModal) {
        return;
    }
    if (open_flyout_ == FlyoutKind::SecurityModal) {
        handle_security_modal_char(codepoint);
        return;
    }
    if (open_flyout_ == FlyoutKind::RecentNotes) {
        handle_library_char(codepoint);
        return;
    }
    if (open_flyout_ == FlyoutKind::Pages) {
        handle_pages_flyout_char(codepoint);
        return;
    }
    if (find_bar_open_) {
        handle_find_bar_char(codepoint);
        return;
    }
    if (ctx_size_editing_) {
        if (codepoint >= '0' && codepoint <= '9' && ctx_size_buf_.size() < 3) {
            ctx_size_buf_.push_back(static_cast<char>(codepoint));
            if (host_.request_redraw) host_.request_redraw();
        } else if (codepoint == '\r' || codepoint == '\n') {
            commit_ctx_size_edit();
        }
        return;
    }
    if (!text_edit_active_ || !engine_ || text_edit_page_ < 0) return;
    if (codepoint == '\r') codepoint = '\n';
    if (codepoint == '\t') {
        // Insert 4 spaces cleanly
        const size_t s0 = std::min(text_edit_caret_, text_edit_anchor_);
        const size_t s1 = std::max(text_edit_caret_, text_edit_anchor_);
        text_edit_buf_.replace(s0, s1 - s0, "    ");
        text_edit_caret_ = s0 + 4;
        text_edit_anchor_ = text_edit_caret_;
    } else if (codepoint >= 32u || codepoint == '\n') {
        const size_t s0 = std::min(text_edit_caret_, text_edit_anchor_);
        const size_t s1 = std::max(text_edit_caret_, text_edit_anchor_);
        std::string ins;
        append_utf8(ins, codepoint);
        text_edit_buf_.replace(s0, s1 - s0, ins);
        text_edit_caret_ = s0 + ins.size();
        text_edit_anchor_ = text_edit_caret_;
    } else {
        return;
    }
    text_caret_reset_ms_ = host_.now_ms ? host_.now_ms() : 0;
    sn_text_set_content(engine_, static_cast<size_t>(text_edit_page_), text_edit_id_, text_edit_buf_.c_str(), 0.0, false);
    sync_text_edit_layout();
    if (host_.request_redraw) host_.request_redraw();
}

bool SwiftNoteApp::handle_text_edit_key(uint32_t key, bool ctrl, bool shift) {
    if (ctx_size_editing_) {
        constexpr uint32_t kVkBack = 0x08;
        constexpr uint32_t kVkReturn = 0x0D;
        constexpr uint32_t kVkEscape = 0x1B;
        if (key == kVkEscape) {
            ctx_size_editing_ = false;
            ctx_size_buf_.clear();
            if (host_.request_redraw) host_.request_redraw();
            return true;
        }
        if (key == kVkReturn) {
            commit_ctx_size_edit();
            return true;
        }
        if (key == kVkBack) {
            if (!ctx_size_buf_.empty()) ctx_size_buf_.pop_back();
            if (host_.request_redraw) host_.request_redraw();
            return true;
        }
        return true; // Consume number & navigation keys while typing exact font size
    }
    if (!text_edit_active_ || !engine_ || text_edit_page_ < 0) return false;
    constexpr uint32_t kVkBack = 0x08;
    constexpr uint32_t kVkEscape = 0x1B;
    constexpr uint32_t kVkEnd = 0x23;
    constexpr uint32_t kVkHome = 0x24;
    constexpr uint32_t kVkLeft = 0x25;
    constexpr uint32_t kVkRight = 0x27;
    constexpr uint32_t kVkDelete = 0x2E;

    text_caret_reset_ms_ = host_.now_ms ? host_.now_ms() : 0;

    if (key == kVkEscape) {
        finish_text_edit(true);
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }

    auto replace_sel = [&](const std::string& rep) {
        const size_t s0 = std::min(text_edit_caret_, text_edit_anchor_);
        const size_t s1 = std::max(text_edit_caret_, text_edit_anchor_);
        text_edit_buf_.replace(s0, s1 - s0, rep);
        text_edit_caret_ = s0 + rep.size();
        text_edit_anchor_ = text_edit_caret_;
        sn_text_set_content(engine_, static_cast<size_t>(text_edit_page_), text_edit_id_, text_edit_buf_.c_str(), 0.0, false);
        sync_text_edit_layout();
    };

    if (ctrl) {
        if (key == 'A') {
            text_edit_anchor_ = 0;
            text_edit_caret_ = text_edit_buf_.size();
            sync_text_edit_layout();
            if (host_.request_redraw) host_.request_redraw();
            return true;
        }
        if (key == 'C' || key == 'X') {
            const size_t s0 = std::min(text_edit_caret_, text_edit_anchor_);
            const size_t s1 = std::max(text_edit_caret_, text_edit_anchor_);
            if (s1 > s0 && host_.write_clipboard_text) {
                host_.write_clipboard_text(text_edit_buf_.substr(s0, s1 - s0));
                if (key == 'X') replace_sel("");
            }
            if (host_.request_redraw) host_.request_redraw();
            return true;
        }
        if (key == 'V') {
            if (host_.read_clipboard_text) {
                std::string clip = host_.read_clipboard_text();
                clip.erase(std::remove(clip.begin(), clip.end(), '\r'), clip.end());
                if (!clip.empty()) replace_sel(clip);
            }
            if (host_.request_redraw) host_.request_redraw();
            return true;
        }
        if (key == 'B' || key == 'I' || key == 'U') {
            SnTextView tv{};
            if (sn_page_get_text_by_id(engine_, static_cast<size_t>(text_edit_page_), text_edit_id_, &tv)) {
                if (key == 'B') tv.bold = !tv.bold;
                if (key == 'I') tv.italic = !tv.italic;
                if (key == 'U') tv.underline = !tv.underline;
                sn_text_update_style(engine_, static_cast<size_t>(text_edit_page_), tv, text_edit_font_.c_str(), true);
                sync_text_edit_layout();
                if (host_.request_redraw) host_.request_redraw();
            }
            return true;
        }
        return false; // Let Ctrl+Z / Ctrl+S pass through cleanly if needed
    }

    if (key == kVkBack) {
        if (text_edit_caret_ != text_edit_anchor_) {
            replace_sel("");
        } else if (text_edit_caret_ > 0) {
            const size_t prev = utf8_prev_char(text_edit_buf_, text_edit_caret_);
            text_edit_buf_.erase(prev, text_edit_caret_ - prev);
            text_edit_caret_ = prev;
            text_edit_anchor_ = prev;
            sn_text_set_content(engine_, static_cast<size_t>(text_edit_page_), text_edit_id_, text_edit_buf_.c_str(), 0.0, false);
            sync_text_edit_layout();
        }
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (key == kVkDelete) {
        if (text_edit_caret_ != text_edit_anchor_) {
            replace_sel("");
        } else if (text_edit_caret_ < text_edit_buf_.size()) {
            const size_t next = utf8_next_char(text_edit_buf_, text_edit_caret_);
            text_edit_buf_.erase(text_edit_caret_, next - text_edit_caret_);
            sn_text_set_content(engine_, static_cast<size_t>(text_edit_page_), text_edit_id_, text_edit_buf_.c_str(), 0.0, false);
            sync_text_edit_layout();
        }
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (key == kVkLeft) {
        text_edit_caret_ = utf8_prev_char(text_edit_buf_, text_edit_caret_);
        if (!shift) text_edit_anchor_ = text_edit_caret_;
        sync_text_edit_layout();
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (key == kVkRight) {
        text_edit_caret_ = utf8_next_char(text_edit_buf_, text_edit_caret_);
        if (!shift) text_edit_anchor_ = text_edit_caret_;
        sync_text_edit_layout();
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (key == kVkHome) {
        size_t pos = text_edit_caret_;
        while (pos > 0 && text_edit_buf_[pos - 1] != '\n') --pos;
        text_edit_caret_ = pos;
        if (!shift) text_edit_anchor_ = pos;
        sync_text_edit_layout();
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (key == kVkEnd) {
        size_t pos = text_edit_caret_;
        while (pos < text_edit_buf_.size() && text_edit_buf_[pos] != '\n') ++pos;
        text_edit_caret_ = pos;
        if (!shift) text_edit_anchor_ = pos;
        sync_text_edit_layout();
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    // Swallow printable/Enter keys so they go to WM_CHAR instead of triggering single-key tool shortcuts!
    return true;
}

void SwiftNoteApp::on_double_click(float screen_x, float screen_y) {
    if (!engine_ || open_flyout_ != FlyoutKind::None || point_in_toolbar_chrome(screen_x, screen_y)) return;
    double cx = 0.0, cy = 0.0;
    camera_.screen_to_canvas(screen_x, screen_y, canvas_left(), canvas_width(), canvas_top_y(), cx, cy);
    if (sn_select_point(engine_, cx, cy, false)) {
        SnSelectionInfo si{};
        if (sn_selection_get_info(engine_, &si) && si.single_kind == SN_SEL_TEXT && si.page_index >= 0) {
            sn_tool_set_active(engine_, SN_TOOL_SELECT);
            begin_text_edit(si.page_index, si.single_id, true);
            if (host_.request_redraw) host_.request_redraw();
        }
    }
}

// ---- Unified Handle Hit-Testing & Adorner Rendering (Shape / Text / Image + Crop!) ----

namespace {

bool hit_test_single_object_handles(
    const ObjectBox& box,
    const SnPageInfo& pi,
    const Camera& cam,
    float cl,
    float cw,
    float top,
    float sx,
    float sy,
    bool has_corner_radius,
    double corner_radius,
    bool is_cube3d,
    bool is_pyramid3d,
    float param_x,
    float param_y,
    ImageHandle& out_handle
) {
    out_handle = ImageHandle::None;
    const double ox = -pi.width * 0.5;
    const double oy = pi.offset_y;
    auto to_scr = [&](double lx, double ly) -> Vec2 {
        const Vec2 pp = local_to_page_pt(box.x, box.y, box.w, box.h, box.rot, lx, ly);
        return cam.canvas_to_screen(ox + pp.x, oy + pp.y, cl, cw, top);
    };

    constexpr float kHitR = 10.5f;

    // 1. Rotate handle (above top center)
    const double rot_dist = 24.0 / std::max(0.25, cam.zoom);
    const Vec2 rot_s = to_scr(box.w * 0.5, -rot_dist);
    if (std::hypot(sx - rot_s.x, sy - rot_s.y) <= kHitR + 2.0f) {
        out_handle = ImageHandle::Rotate;
        return true;
    }

    // 2. Special parametric handles (orange Corner Radius for Rectangle; cyan 3D Depth/Apex handle for Cube3D & Pyramid3D)
    if (has_corner_radius) {
        const double cr_off = std::clamp(corner_radius, 8.0, std::min(box.w, box.h) * 0.45);
        const Vec2 cr_s = to_scr(cr_off, 10.0 / std::max(0.4, cam.zoom));
        if (std::hypot(sx - cr_s.x, sy - cr_s.y) <= kHitR) {
            out_handle = ImageHandle::CornerRadius;
            return true;
        }
    }
    if (is_cube3d) {
        const double dx = box.w * static_cast<double>(clamp_f(param_x, -0.48f, 0.48f));
        const double dy = box.h * static_cast<double>(clamp_f(param_y, -0.48f, 0.48f));
        const double fx0 = (dx >= 0.0) ? 0.0 : -dx;
        const double fy0 = (dy >= 0.0) ? 0.0 : -dy;
        const Vec2 p3_s = to_scr(fx0 + dx, fy0 + dy);
        if (std::hypot(sx - p3_s.x, sy - p3_s.y) <= kHitR + 1.5f) {
            out_handle = ImageHandle::Param3D;
            return true;
        }
    } else if (is_pyramid3d) {
        const double ax = box.w * static_cast<double>(clamp_f(param_x, 0.05f, 0.95f));
        const Vec2 p3_s = to_scr(ax, 0.0);
        if (std::hypot(sx - p3_s.x, sy - p3_s.y) <= kHitR + 1.5f) {
            out_handle = ImageHandle::Param3D;
            return true;
        }
    }

    // 3. 8 standard resize handles (4 corners + 4 mid-edges)
    const struct { double lx; double ly; ImageHandle h; } handles[8] = {
        {0.0,       0.0,       ImageHandle::TopLeft},
        {box.w*0.5, 0.0,       ImageHandle::Top},
        {box.w,     0.0,       ImageHandle::TopRight},
        {box.w,     box.h*0.5, ImageHandle::Right},
        {box.w,     box.h,     ImageHandle::BottomRight},
        {box.w*0.5, box.h,     ImageHandle::Bottom},
        {0.0,       box.h,     ImageHandle::BottomLeft},
        {0.0,       box.h*0.5, ImageHandle::Left},
    };
    for (const auto& hd : handles) {
        const Vec2 sp = to_scr(hd.lx, hd.ly);
        if (std::hypot(sx - sp.x, sy - sp.y) <= kHitR) {
            out_handle = hd.h;
            return true;
        }
    }
    return false;
}

} // namespace

// ---- Object Pointer Pipeline (Select S, Shape G, Text T, Crop, Transform Handles) ----

bool SwiftNoteApp::handle_object_pointer_down(const PointerPacket& pkt, double cx, double cy) {
    if (!engine_) return false;
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);

    const float cl = canvas_left();
    const float cw = canvas_width();
    const float top = canvas_top_y();

    // 1. Contextual Floating Formatting Bar, Font Picker & Text Color RGBA Popover (highest priority above canvas!)
    const bool in_ctx_color_right = pkt.right_button && ctx_color_picker_open_ &&
                                    ctx_color_picker_rect_.contains(pkt.screen_x, pkt.screen_y);
    if ((!pkt.right_button || in_ctx_color_right) &&
        handle_contextual_bar_click(pkt.screen_x, pkt.screen_y, pkt.right_button)) {
        active_pointer_id_ = pkt.pointer_id;
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (ctx_font_picker_open_ || ctx_color_picker_open_) {
        ctx_font_picker_open_ = false;
        ctx_color_picker_open_ = false;
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (ctx_size_editing_) {
        commit_ctx_size_edit();
    }

    // 2. If currently editing a TextBox: clicking inside moves caret, clicking outside finishes edit!
    if (text_edit_active_ && !pkt.right_button) {
        SnTextView tv{};
        SnPageInfo pi{};
        if (text_edit_page_ >= 0 &&
            sn_page_get_text_by_id(engine_, static_cast<size_t>(text_edit_page_), text_edit_id_, &tv) &&
            sn_doc_get_page_info(engine_, static_cast<size_t>(text_edit_page_), &pi)) {
            const double px = cx - (-pi.width * 0.5);
            const double py = cy - pi.offset_y;
            double lx = 0.0, ly = 0.0;
            page_to_local_pt(tv.x, tv.y, tv.width, tv.height, tv.rotation_rad, px, py, lx, ly);
            if (lx >= 0.0 && lx <= tv.width && ly >= 0.0 && ly <= tv.height && renderer_) {
                text_edit_caret_ = renderer_->hit_test_text_caret(tv, text_edit_buf_, text_edit_font_, static_cast<float>(lx), static_cast<float>(ly));
                if (!shift_held_) text_edit_anchor_ = text_edit_caret_;
                text_caret_reset_ms_ = host_.now_ms ? host_.now_ms() : 0;
                sync_text_edit_layout();
                if (host_.request_redraw) host_.request_redraw();
                return true;
            }
        }
        finish_text_edit(true);
    }

    // 3. Unified Single-Object & Multi-Object Group Transform / Rotate / 3D-Param / Crop Handle Hit-Test
    //    Active in Select (S), Lasso (L), Shape (G), and Text (T) tools (and whenever an Image is selected!)
    SnSelectionInfo si{};
    const bool has_sel = sn_selection_get_info(engine_, &si);
    if (!pkt.right_button && has_sel && si.page_index >= 0 &&
        (ts.active_tool == SN_TOOL_SELECT || ts.active_tool == SN_TOOL_LASSO || ts.active_tool == SN_TOOL_SHAPE || ts.active_tool == SN_TOOL_TEXT || si.single_kind == SN_SEL_IMAGE)) {
        SnPageInfo pi{};
        if (sn_doc_get_page_info(engine_, static_cast<size_t>(si.page_index), &pi)) {
            if (si.single_kind == SN_SEL_SHAPE) {
                SnShapeView sh{};
                if (sn_page_get_shape_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &sh)) {
                    ObjectBox box{sh.x, sh.y, sh.width, sh.height, sh.rotation_rad};
                    ImageHandle hh = ImageHandle::None;
                    if (hit_test_single_object_handles(
                            box, pi, camera_, cl, cw, top, pkt.screen_x, pkt.screen_y,
                            sh.kind == SN_SHAPE_RECTANGLE, sh.corner_radius,
                            sh.kind == SN_SHAPE_CUBE_3D, sh.kind == SN_SHAPE_PYRAMID_3D,
                            sh.param_x, sh.param_y, hh)) {
                        if (sn_shape_transform_begin(engine_, static_cast<size_t>(si.page_index), sh.id)) {
                            active_obj_handle_ = hh;
                            active_obj_kind_ = SN_SEL_SHAPE;
                            active_obj_page_ = si.page_index;
                            active_shape_start_ = sh;
                            obj_drag_start_cx_ = cx;
                            obj_drag_start_cy_ = cy;
                            const double pcx = -pi.width * 0.5 + sh.x + sh.width * 0.5;
                            const double pcy = pi.offset_y + sh.y + sh.height * 0.5;
                            obj_rotate_start_angle_ = std::atan2(cy - pcy, cx - pcx) - sh.rotation_rad;
                            active_pointer_id_ = pkt.pointer_id;
                            return true;
                        }
                    }
                }
            } else if (si.single_kind == SN_SEL_TEXT) {
                SnTextView tv{};
                if (sn_page_get_text_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &tv)) {
                    ObjectBox box{tv.x, tv.y, tv.width, tv.height, tv.rotation_rad};
                    ImageHandle hh = ImageHandle::None;
                    if (hit_test_single_object_handles(
                            box, pi, camera_, cl, cw, top, pkt.screen_x, pkt.screen_y,
                            false, 0.0, false, false, 0.0f, 0.0f, hh)) {
                        if (sn_text_transform_begin(engine_, static_cast<size_t>(si.page_index), tv.id)) {
                            active_obj_handle_ = hh;
                            active_obj_kind_ = SN_SEL_TEXT;
                            active_obj_page_ = si.page_index;
                            active_text_start_ = tv;
                            obj_drag_start_cx_ = cx;
                            obj_drag_start_cy_ = cy;
                            const double pcx = -pi.width * 0.5 + tv.x + tv.width * 0.5;
                            const double pcy = pi.offset_y + tv.y + tv.height * 0.5;
                            obj_rotate_start_angle_ = std::atan2(cy - pcy, cx - pcx) - tv.rotation_rad;
                            active_pointer_id_ = pkt.pointer_id;
                            return true;
                        }
                    }
                }
            } else if (si.single_kind == SN_SEL_IMAGE) {
                int32_t ipidx = -1;
                SnImageView iv{};
                if (sn_image_get_selected(engine_, &ipidx, &iv) && ipidx >= 0) {
                    ObjectBox box{iv.x, iv.y, iv.width, iv.height, iv.rotation_rad};
                    ImageHandle hh = ImageHandle::None;
                    if (hit_test_single_object_handles(
                            box, pi, camera_, cl, cw, top, pkt.screen_x, pkt.screen_y,
                            false, 0.0, false, false, 0.0f, 0.0f, hh)) {
                        if (sn_image_transform_begin(engine_)) {
                            active_obj_handle_ = hh;
                            active_obj_kind_ = SN_SEL_IMAGE;
                            active_obj_page_ = ipidx;
                            active_img_start_ = iv;
                            obj_drag_start_cx_ = cx;
                            obj_drag_start_cy_ = cy;
                            const double pcx = -pi.width * 0.5 + iv.x + iv.width * 0.5;
                            const double pcy = pi.offset_y + iv.y + iv.height * 0.5;
                            obj_rotate_start_angle_ = std::atan2(cy - pcy, cx - pcx) - iv.rotation_rad;
                            active_pointer_id_ = pkt.pointer_id;
                            return true;
                        }
                    }
                }
            } else if (si.single_kind == SN_SEL_MULTI || si.single_kind == SN_SEL_STROKE) {
                const double gw = std::max(12.0, si.bounds.max_x - si.bounds.min_x);
                const double gh = std::max(12.0, si.bounds.max_y - si.bounds.min_y);
                ObjectBox box{si.bounds.min_x, si.bounds.min_y, gw, gh, 0.0};
                ImageHandle hh = ImageHandle::None;
                if (hit_test_single_object_handles(
                        box, pi, camera_, cl, cw, top, pkt.screen_x, pkt.screen_y,
                        false, 0.0, false, false, 0.0f, 0.0f, hh)) {
                    if (sn_selection_transform_begin(engine_)) {
                        active_obj_handle_ = hh;
                        active_obj_kind_ = SN_SEL_MULTI;
                        active_obj_page_ = si.page_index;
                        group_start_bounds_ = si.bounds;
                        group_cur_angle_rad_ = 0.0;
                        obj_drag_start_cx_ = cx;
                        obj_drag_start_cy_ = cy;
                        // Opposite edge/corner anchor for scaling, or center for rotation!
                        const double gcx = (si.bounds.min_x + si.bounds.max_x) * 0.5;
                        const double gcy = (si.bounds.min_y + si.bounds.max_y) * 0.5;
                        group_anchor_px_ = gcx;
                        group_anchor_py_ = gcy;
                        if (hh == ImageHandle::Left || hh == ImageHandle::TopLeft || hh == ImageHandle::BottomLeft) group_anchor_px_ = si.bounds.max_x;
                        else if (hh == ImageHandle::Right || hh == ImageHandle::TopRight || hh == ImageHandle::BottomRight) group_anchor_px_ = si.bounds.min_x;
                        if (hh == ImageHandle::Top || hh == ImageHandle::TopLeft || hh == ImageHandle::TopRight) group_anchor_py_ = si.bounds.max_y;
                        else if (hh == ImageHandle::Bottom || hh == ImageHandle::BottomLeft || hh == ImageHandle::BottomRight) group_anchor_py_ = si.bounds.min_y;
                        const double pcx = -pi.width * 0.5 + gcx;
                        const double pcy = pi.offset_y + gcy;
                        obj_rotate_start_angle_ = std::atan2(cy - pcy, cx - pcx);
                        active_pointer_id_ = pkt.pointer_id;
                        return true;
                    }
                }
            }
        }
    }

    if (pkt.right_button) return false; // Mouse Right-Click always quick-erases!

    // 4. Select Tool (S): Additive Multi-Select + Windows Desktop-Style Marquee + Group Drag!
    if (ts.active_tool == SN_TOOL_SELECT) {
        const bool additive = shift_held_ || multi_select_additive_mode_;
        if (!additive && has_sel && sn_selection_hit_test(engine_, cx, cy)) {
            if (sn_selection_drag_begin(engine_, cx, cy)) {
                active_selection_drag_ = true;
                active_pointer_id_ = pkt.pointer_id;
                if (host_.request_redraw) host_.request_redraw();
                return true;
            }
        }
        // Dragging on the canvas background outside any page -> smoothly scroll/pan
        // while preserving any single or multi-object selection!
        // (Checked BEFORE sn_select_point so background pan never clears selection.)
        if (sn_doc_hit_test_page(engine_, cx, cy) < 0) {
            ctx_font_picker_open_ = false;
            ctx_color_picker_open_ = false;
            return false;
        }
        if (sn_select_point(engine_, cx, cy, additive)) {
            image_crop_mode_ = false;
            if (!additive && sn_selection_drag_begin(engine_, cx, cy)) {
                active_selection_drag_ = true;
            }
            active_pointer_id_ = pkt.pointer_id;
            if (host_.request_redraw) host_.request_redraw();
            return true;
        }
        // Empty space drag inside a page -> Windows Desktop-Style Translucent Blue Marquee Rectangle!
        image_crop_mode_ = false;
        marquee_active_ = true;
        marquee_start_cx_ = cx;
        marquee_start_cy_ = cy;
        marquee_cur_cx_ = cx;
        marquee_cur_cy_ = cy;
        active_pointer_id_ = pkt.pointer_id;
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }

    // 5. Shape Tool (G): Drag to create any of the 14 STEM + 3D Shapes!
    if (ts.active_tool == SN_TOOL_SHAPE) {
        // Clicking inside an already-selected shape drags it effortlessly
        if (has_sel && si.single_kind == SN_SEL_SHAPE && sn_selection_hit_test(engine_, cx, cy)) {
            if (sn_selection_drag_begin(engine_, cx, cy)) {
                active_selection_drag_ = true;
                active_pointer_id_ = pkt.pointer_id;
                return true;
            }
        }
        // Dragging on canvas background outside any page -> pan smoothly without clearing selection!
        const int32_t pidx = sn_doc_hit_test_page(engine_, cx, cy);
        if (pidx < 0) {
            ctx_font_picker_open_ = false;
            ctx_color_picker_open_ = false;
            return false;
        }
        // Clicking empty space inside a page exits selection (just like pressing Esc)
        // instead of immediately creating another shape on the same click!
        if (has_sel) {
            sn_selection_clear(engine_);
            sn_image_clear_selection(engine_);
            image_crop_mode_ = false;
            ctx_font_picker_open_ = false;
            ctx_color_picker_open_ = false;
            if (host_.request_redraw) host_.request_redraw();
            return true;
        }
        SnPageInfo pi{};
        if (!sn_doc_get_page_info(engine_, static_cast<size_t>(pidx), &pi)) return false;

        sn_selection_clear(engine_);
        image_crop_mode_ = false;
        const double px = cx - (-pi.width * 0.5);
        const double py = cy - pi.offset_y;
        shape_creating_ = true;
        shape_create_page_ = pidx;
        shape_create_start_px_ = px;
        shape_create_start_py_ = py;
        shape_create_preview_ = SnShapeView{};
        shape_create_preview_.kind = active_shape_kind_;
        shape_create_preview_.x = px;
        shape_create_preview_.y = py;
        shape_create_preview_.width = 4.0;
        shape_create_preview_.height = 4.0;
        shape_create_preview_.stroke_color = shape_stroke_color_;
        shape_create_preview_.fill_color = shape_fill_color_;
        shape_create_preview_.stroke_width = shape_stroke_width_;
        shape_create_preview_.opacity = shape_opacity_;
        shape_create_preview_.pattern = shape_pattern_;
        if (active_shape_kind_ == SN_SHAPE_CUBE_3D) {
            shape_create_preview_.param_x = 0.28f;
            shape_create_preview_.param_y = -0.24f;
        } else if (active_shape_kind_ == SN_SHAPE_PYRAMID_3D) {
            shape_create_preview_.param_x = 0.50f;
            shape_create_preview_.param_y = 0.26f;
        }
        active_pointer_id_ = pkt.pointer_id;
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }

    // 6. Text Tool (T): Click existing TextBox to edit, or drag a rectangle to create a new TextBox!
    if (ts.active_tool == SN_TOOL_TEXT) {
        const int32_t pidx = sn_doc_hit_test_page(engine_, cx, cy);
        if (pidx < 0) {
            ctx_font_picker_open_ = false;
            ctx_color_picker_open_ = false;
            return false;
        }
        if (sn_select_point(engine_, cx, cy, false)) {
            SnSelectionInfo hit_si{};
            if (sn_selection_get_info(engine_, &hit_si) && hit_si.single_kind == SN_SEL_TEXT && hit_si.page_index >= 0) {
                begin_text_edit(hit_si.page_index, hit_si.single_id, true);
                if (host_.request_redraw) host_.request_redraw();
                return true;
            }
        }
        SnPageInfo pi{};
        if (!sn_doc_get_page_info(engine_, static_cast<size_t>(pidx), &pi)) return false;

        sn_selection_clear(engine_);
        image_crop_mode_ = false;
        text_creating_ = true;
        text_create_page_ = pidx;
        text_create_start_px_ = cx - (-pi.width * 0.5);
        text_create_start_py_ = cy - pi.offset_y;
        text_create_cur_px_ = text_create_start_px_;
        text_create_cur_py_ = text_create_start_py_;
        active_pointer_id_ = pkt.pointer_id;
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }

    return false;
}

bool SwiftNoteApp::handle_object_pointer_move(const PointerPacket& /*pkt*/, double cx, double cy) {
    if (!engine_) return false;

    // 1. Marquee Rectangle drag
    if (marquee_active_) {
        marquee_cur_cx_ = cx;
        marquee_cur_cy_ = cy;
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }

    // 2. Shape (G) live creation drag
    if (shape_creating_ && shape_create_page_ >= 0) {
        SnPageInfo pi{};
        if (sn_doc_get_page_info(engine_, static_cast<size_t>(shape_create_page_), &pi)) {
            const double px = cx - (-pi.width * 0.5);
            const double py = cy - pi.offset_y;
            double dx = px - shape_create_start_px_;
            double dy = py - shape_create_start_py_;

            if (active_shape_kind_ == SN_SHAPE_LINE || active_shape_kind_ == SN_SHAPE_ARROW || active_shape_kind_ == SN_SHAPE_DOUBLE_ARROW) {
                double ang = std::atan2(dy, dx);
                if (shift_held_) {
                    const double step = kPiD / 12.0;
                    ang = std::round(ang / step) * step;
                }
                const double len = std::max(8.0, std::hypot(dx, dy));
                const double ex = shape_create_start_px_ + std::cos(ang) * len;
                const double ey = shape_create_start_py_ + std::sin(ang) * len;
                const double h = 24.0;
                shape_create_preview_.x = (shape_create_start_px_ + ex) * 0.5 - len * 0.5;
                shape_create_preview_.y = (shape_create_start_py_ + ey) * 0.5 - h * 0.5;
                shape_create_preview_.width = len;
                shape_create_preview_.height = h;
                shape_create_preview_.rotation_rad = ang;
            } else {
                if (shift_held_) {
                    const double side = std::max(std::abs(dx), std::abs(dy));
                    dx = (dx >= 0.0) ? side : -side;
                    dy = (dy >= 0.0) ? side : -side;
                }
                shape_create_preview_.x = std::min(shape_create_start_px_, shape_create_start_px_ + dx);
                shape_create_preview_.y = std::min(shape_create_start_py_, shape_create_start_py_ + dy);
                shape_create_preview_.width = std::max(8.0, std::abs(dx));
                shape_create_preview_.height = std::max(8.0, std::abs(dy));
                shape_create_preview_.rotation_rad = 0.0;
            }
            if (host_.request_redraw) host_.request_redraw();
        }
        return true;
    }

    // 3. Text (T) drag frame creation
    if (text_creating_ && text_create_page_ >= 0) {
        SnPageInfo pi{};
        if (sn_doc_get_page_info(engine_, static_cast<size_t>(text_create_page_), &pi)) {
            text_create_cur_px_ = cx - (-pi.width * 0.5);
            text_create_cur_py_ = cy - pi.offset_y;
            if (host_.request_redraw) host_.request_redraw();
        }
        return true;
    }

    // 4. Single-object Transform / Rotate / 3D-Param / Non-Destructive Image Crop
    if (active_obj_handle_ != ImageHandle::None && active_obj_page_ >= 0) {
        SnPageInfo pi{};
        if (!sn_doc_get_page_info(engine_, static_cast<size_t>(active_obj_page_), &pi)) return true;
        const double ox = -pi.width * 0.5;
        const double oy = pi.offset_y;

        auto compute_resized_box = [&](double sx0, double sy0, double sw0, double sh0, double rot, double& nx, double& ny, double& nw, double& nh) {
            const double dcx = cx - obj_drag_start_cx_;
            const double dcy = cy - obj_drag_start_cy_;
            // Project drag delta into object's rotated local axes!
            const double c = std::cos(-rot);
            const double s = std::sin(-rot);
            const double ldx = dcx * c - dcy * s;
            const double ldy = dcx * s + dcy * c;
            nx = sx0; ny = sy0; nw = sw0; nh = sh0;
            constexpr double kMinDim = 18.0;

            bool mod_l = (active_obj_handle_ == ImageHandle::Left || active_obj_handle_ == ImageHandle::TopLeft || active_obj_handle_ == ImageHandle::BottomLeft);
            bool mod_r = (active_obj_handle_ == ImageHandle::Right || active_obj_handle_ == ImageHandle::TopRight || active_obj_handle_ == ImageHandle::BottomRight);
            bool mod_t = (active_obj_handle_ == ImageHandle::Top || active_obj_handle_ == ImageHandle::TopLeft || active_obj_handle_ == ImageHandle::TopRight);
            bool mod_b = (active_obj_handle_ == ImageHandle::Bottom || active_obj_handle_ == ImageHandle::BottomLeft || active_obj_handle_ == ImageHandle::BottomRight);

            if (mod_r) nw = std::max(kMinDim, sw0 + ldx);
            if (mod_l) { nw = std::max(kMinDim, sw0 - ldx); nx = sx0 + (sw0 - nw); }
            if (mod_b) nh = std::max(kMinDim, sh0 + ldy);
            if (mod_t) { nh = std::max(kMinDim, sh0 - ldy); ny = sy0 + (sh0 - nh); }

            // Corner drag with Shift (or Image without Crop mode) locks aspect ratio cleanly
            if ((mod_l || mod_r) && (mod_t || mod_b) && (shift_held_ || (active_obj_kind_ == SN_SEL_IMAGE && !image_crop_mode_))) {
                const double asp = sw0 / std::max(1.0, sh0);
                nh = std::max(kMinDim, nw / asp);
                if (mod_t) ny = sy0 + (sh0 - nh);
            }
        };

        if (active_obj_kind_ == SN_SEL_SHAPE) {
            SnShapeView sh = active_shape_start_;
            if (active_obj_handle_ == ImageHandle::Rotate) {
                const double pcx = ox + sh.x + sh.width * 0.5;
                const double pcy = oy + sh.y + sh.height * 0.5;
                double ang = std::atan2(cy - pcy, cx - pcx) - obj_rotate_start_angle_;
                const double step = kPiD / 12.0; // 15° snap
                const double nearest = std::round(ang / step) * step;
                if (shift_held_ || std::abs(ang - nearest) < 0.045) ang = nearest;
                sh.rotation_rad = ang;
            } else if (active_obj_handle_ == ImageHandle::CornerRadius) {
                double lx = 0.0, ly = 0.0;
                page_to_local_pt(sh.x, sh.y, sh.width, sh.height, sh.rotation_rad, cx - ox, cy - oy, lx, ly);
                sh.corner_radius = clamp_d(lx, 0.0, std::min(sh.width, sh.height) * 0.5);
            } else if (active_obj_handle_ == ImageHandle::Param3D) {
                double lx = 0.0, ly = 0.0;
                page_to_local_pt(sh.x, sh.y, sh.width, sh.height, sh.rotation_rad, cx - ox, cy - oy, lx, ly);
                if (sh.kind == SN_SHAPE_CUBE_3D) {
                    const double dx = clamp_d(lx - sh.width * 0.15, -sh.width * 0.46, sh.width * 0.46);
                    const double dy = clamp_d(ly - sh.height * 0.25, -sh.height * 0.46, sh.height * 0.46);
                    sh.param_x = static_cast<float>(clamp_d(dx / std::max(1.0, sh.width), -0.46, 0.46));
                    sh.param_y = static_cast<float>(clamp_d(dy / std::max(1.0, sh.height), -0.46, 0.46));
                } else if (sh.kind == SN_SHAPE_PYRAMID_3D) {
                    sh.param_x = static_cast<float>(clamp_d(lx / std::max(1.0, sh.width), 0.06, 0.94));
                    sh.param_y = static_cast<float>(clamp_d(0.26 + (ly / std::max(1.0, sh.height)) * 0.35, 0.12, 0.45));
                }
            } else {
                compute_resized_box(
                    active_shape_start_.x, active_shape_start_.y, active_shape_start_.width, active_shape_start_.height,
                    active_shape_start_.rotation_rad, sh.x, sh.y, sh.width, sh.height
                );
            }
            sn_shape_update_live(engine_, static_cast<size_t>(active_obj_page_), sh, false);
            if (host_.request_redraw) host_.request_redraw();
            return true;
        }

        if (active_obj_kind_ == SN_SEL_TEXT) {
            SnTextView tv = active_text_start_;
            if (active_obj_handle_ == ImageHandle::Rotate) {
                const double pcx = ox + tv.x + tv.width * 0.5;
                const double pcy = oy + tv.y + tv.height * 0.5;
                double ang = std::atan2(cy - pcy, cx - pcx) - obj_rotate_start_angle_;
                const double step = kPiD / 12.0;
                const double nearest = std::round(ang / step) * step;
                if (shift_held_ || std::abs(ang - nearest) < 0.045) ang = nearest;
                tv.rotation_rad = ang;
            } else {
                compute_resized_box(
                    active_text_start_.x, active_text_start_.y, active_text_start_.width, active_text_start_.height,
                    active_text_start_.rotation_rad, tv.x, tv.y, tv.width, tv.height
                );
                tv.width = std::max(60.0, tv.width);
                tv.height = std::max(28.0, tv.height);
            }
            sn_text_update_style(engine_, static_cast<size_t>(active_obj_page_), tv, nullptr, false);
            if (host_.request_redraw) host_.request_redraw();
            return true;
        }

        if (active_obj_kind_ == SN_SEL_IMAGE) {
            if (active_obj_handle_ == ImageHandle::Rotate) {
                const double pcx = ox + active_img_start_.x + active_img_start_.width * 0.5;
                const double pcy = oy + active_img_start_.y + active_img_start_.height * 0.5;
                double ang = std::atan2(cy - pcy, cx - pcx) - obj_rotate_start_angle_;
                const double step = kPiD / 12.0;
                const double nearest = std::round(ang / step) * step;
                if (shift_held_ || std::abs(ang - nearest) < 0.045) ang = nearest;
                sn_image_set_rotation(engine_, ang);
            } else if (image_crop_mode_) {
                // Authentic non-destructive Apple Photos-style crop: moves edge AND adjusts UV proportionally!
                const double dcx = cx - obj_drag_start_cx_;
                const double dcy = cy - obj_drag_start_cy_;
                const double span_u = std::max(0.05, static_cast<double>(active_img_start_.crop_right - active_img_start_.crop_left));
                const double span_v = std::max(0.05, static_cast<double>(active_img_start_.crop_bottom - active_img_start_.crop_top));
                const double full_w = active_img_start_.width / span_u;
                const double full_h = active_img_start_.height / span_v;

                float cl_u = active_img_start_.crop_left;
                float ct_v = active_img_start_.crop_top;
                float cr_u = active_img_start_.crop_right;
                float cb_v = active_img_start_.crop_bottom;
                double nx = active_img_start_.x;
                double ny = active_img_start_.y;
                double nw = active_img_start_.width;
                double nh = active_img_start_.height;

                const bool ml = (active_obj_handle_ == ImageHandle::Left || active_obj_handle_ == ImageHandle::TopLeft || active_obj_handle_ == ImageHandle::BottomLeft);
                const bool mr = (active_obj_handle_ == ImageHandle::Right || active_obj_handle_ == ImageHandle::TopRight || active_obj_handle_ == ImageHandle::BottomRight);
                const bool mt = (active_obj_handle_ == ImageHandle::Top || active_obj_handle_ == ImageHandle::TopLeft || active_obj_handle_ == ImageHandle::TopRight);
                const bool mb = (active_obj_handle_ == ImageHandle::Bottom || active_obj_handle_ == ImageHandle::BottomLeft || active_obj_handle_ == ImageHandle::BottomRight);

                if (ml) {
                    const float nu = clamp_f(active_img_start_.crop_left + static_cast<float>(dcx / full_w), 0.0f, cr_u - 0.08f);
                    const double shift_x = static_cast<double>(nu - active_img_start_.crop_left) * full_w;
                    cl_u = nu;
                    nx = active_img_start_.x + shift_x;
                    nw = active_img_start_.width - shift_x;
                }
                if (mr) {
                    const float nu = clamp_f(active_img_start_.crop_right + static_cast<float>(dcx / full_w), cl_u + 0.08f, 1.0f);
                    cr_u = nu;
                    nw = static_cast<double>(cr_u - cl_u) * full_w;
                }
                if (mt) {
                    const float nv = clamp_f(active_img_start_.crop_top + static_cast<float>(dcy / full_h), 0.0f, cb_v - 0.08f);
                    const double shift_y = static_cast<double>(nv - active_img_start_.crop_top) * full_h;
                    ct_v = nv;
                    ny = active_img_start_.y + shift_y;
                    nh = active_img_start_.height - shift_y;
                }
                if (mb) {
                    const float nv = clamp_f(active_img_start_.crop_bottom + static_cast<float>(dcy / full_h), ct_v + 0.08f, 1.0f);
                    cb_v = nv;
                    nh = static_cast<double>(cb_v - ct_v) * full_h;
                }
                sn_image_set_crop(engine_, cl_u, ct_v, cr_u, cb_v);
                sn_image_transform_update(engine_, nx, ny, std::max(24.0, nw), std::max(24.0, nh));
            } else {
                double nx = 0.0, ny = 0.0, nw = 0.0, nh = 0.0;
                compute_resized_box(
                    active_img_start_.x, active_img_start_.y, active_img_start_.width, active_img_start_.height,
                    active_img_start_.rotation_rad, nx, ny, nw, nh
                );
                sn_image_transform_update(engine_, nx, ny, nw, nh);
            }
            if (host_.request_redraw) host_.request_redraw();
            return true;
        }

        if (active_obj_kind_ == SN_SEL_MULTI) {
            const double gw0 = std::max(12.0, group_start_bounds_.max_x - group_start_bounds_.min_x);
            const double gh0 = std::max(12.0, group_start_bounds_.max_y - group_start_bounds_.min_y);
            if (active_obj_handle_ == ImageHandle::Rotate) {
                const double pcx = ox + group_anchor_px_;
                const double pcy = oy + group_anchor_py_;
                double ang = std::atan2(cy - pcy, cx - pcx) - obj_rotate_start_angle_;
                const double step = kPiD / 12.0; // 15-deg snap
                const double near = std::round(ang / step) * step;
                if (shift_held_ || std::abs(ang - near) < 0.055) ang = near;
                group_cur_angle_rad_ = ang;
                sn_selection_transform_update(engine_, group_anchor_px_, group_anchor_py_, 1.0, 1.0, ang);
            } else {
                const double dcx = cx - obj_drag_start_cx_;
                const double dcy = cy - obj_drag_start_cy_;
                const bool mod_l = (active_obj_handle_ == ImageHandle::Left || active_obj_handle_ == ImageHandle::TopLeft || active_obj_handle_ == ImageHandle::BottomLeft);
                const bool mod_r = (active_obj_handle_ == ImageHandle::Right || active_obj_handle_ == ImageHandle::TopRight || active_obj_handle_ == ImageHandle::BottomRight);
                const bool mod_t = (active_obj_handle_ == ImageHandle::Top || active_obj_handle_ == ImageHandle::TopLeft || active_obj_handle_ == ImageHandle::TopRight);
                const bool mod_b = (active_obj_handle_ == ImageHandle::Bottom || active_obj_handle_ == ImageHandle::BottomLeft || active_obj_handle_ == ImageHandle::BottomRight);
                double sx = 1.0, sy = 1.0;
                if (mod_r) sx = clamp_d((gw0 + dcx) / gw0, 0.15, 8.0);
                else if (mod_l) sx = clamp_d((gw0 - dcx) / gw0, 0.15, 8.0);
                if (mod_b) sy = clamp_d((gh0 + dcy) / gh0, 0.15, 8.0);
                else if (mod_t) sy = clamp_d((gh0 - dcy) / gh0, 0.15, 8.0);
                if ((mod_l || mod_r) && (mod_t || mod_b) && shift_held_) {
                    const double uni = (std::abs(sx - 1.0) >= std::abs(sy - 1.0)) ? sx : sy;
                    sx = uni;
                    sy = uni;
                }
                sn_selection_transform_update(engine_, group_anchor_px_, group_anchor_py_, sx, sy, 0.0);
            }
            if (renderer_) renderer_->invalidate_page_strokes(pi.id);
            if (host_.request_redraw) host_.request_redraw();
            return true;
        }
    }

    return false;
}

bool SwiftNoteApp::handle_object_pointer_up(const PointerPacket& /*pkt*/) {
    if (!engine_) return false;

    if (ctx_dragging_sv_ || ctx_dragging_hue_ || ctx_dragging_alpha_) {
        ctx_dragging_sv_ = false;
        ctx_dragging_hue_ = false;
        ctx_dragging_alpha_ = false;
        apply_ctx_text_color(hsv_to_sn_ctx(ctx_hsv_h_, ctx_hsv_s_, ctx_hsv_v_, ctx_hsv_a_), true);
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }

    if (marquee_active_) {
        marquee_active_ = false;
        const bool additive = shift_held_ || multi_select_additive_mode_;
        if (std::hypot(marquee_cur_cx_ - marquee_start_cx_, marquee_cur_cy_ - marquee_start_cy_) >= 4.0) {
            SnRect mr{
                std::min(marquee_start_cx_, marquee_cur_cx_),
                std::min(marquee_start_cy_, marquee_cur_cy_),
                std::max(marquee_start_cx_, marquee_cur_cx_),
                std::max(marquee_start_cy_, marquee_cur_cy_),
            };
            sn_select_rect(engine_, mr, additive);
        } else if (!additive) {
            sn_selection_clear(engine_);
        }
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }

    if (shape_creating_) {
        shape_creating_ = false;
        if (shape_create_page_ >= 0 && (shape_create_preview_.width >= 10.0 || shape_create_preview_.height >= 10.0)) {
            if (shape_create_preview_.width < 12.0 && shape_create_preview_.height < 12.0) {
                shape_create_preview_.width = 120.0;
                shape_create_preview_.height = 120.0;
            }
            sn_shape_create(engine_, static_cast<size_t>(shape_create_page_), shape_create_preview_, true);
            if (renderer_) renderer_->invalidate_page_thumbnails();
            sync_window_title();
        }
        shape_create_page_ = -1;
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }

    if (text_creating_) {
        text_creating_ = false;
        if (text_create_page_ >= 0) {
            const double rx = std::min(text_create_start_px_, text_create_cur_px_);
            const double ry = std::min(text_create_start_py_, text_create_cur_py_);
            double rw = std::abs(text_create_cur_px_ - text_create_start_px_);
            double rh = std::abs(text_create_cur_py_ - text_create_start_py_);
            if (rw < 40.0) rw = 260.0;
            if (rh < 28.0) rh = 38.0;
            const uint64_t tid = sn_text_create(
                engine_, static_cast<size_t>(text_create_page_), rx, ry, rw, rh,
                text_default_color_, "Plus Jakarta Sans", 16.0f
            );
            if (tid > 0) {
                begin_text_edit(text_create_page_, tid, true);
                if (renderer_) renderer_->invalidate_page_thumbnails();
                sync_window_title();
            }
        }
        text_create_page_ = -1;
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }

    if (active_obj_handle_ != ImageHandle::None) {
        const uint32_t kind = active_obj_kind_;
        active_obj_handle_ = ImageHandle::None;
        active_obj_kind_ = SN_SEL_NONE;
        active_obj_page_ = -1;
        SnDirtyResult dr{};
        if (kind == SN_SEL_SHAPE) dr = sn_shape_transform_end(engine_);
        else if (kind == SN_SEL_TEXT) dr = sn_text_transform_end(engine_);
        else if (kind == SN_SEL_IMAGE) dr = sn_image_transform_end(engine_);
        else if (kind == SN_SEL_MULTI) dr = sn_selection_transform_end(engine_);
        if (dr.changed) {
            if (renderer_) {
                if (kind == SN_SEL_MULTI) renderer_->invalidate_all_caches();
                else renderer_->invalidate_page_thumbnails();
            }
            sync_window_title();
        }
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }

    return false;
}

// ---- Canvas Overlays: Windows Marquee, Live Shape Preview, 8-Handle Adorner, Crop & Caret ----

void SwiftNoteApp::render_object_editor_overlays(IGpuRenderer& r) {
    if (!engine_) return;
    const float cl = canvas_left();
    const float cw = canvas_width();
    const float top = canvas_top_y();
    const bool bb = is_blackboard();
    const UiTheme thm = current_ui_theme();
    const uint64_t now = host_.now_ms ? host_.now_ms() : 0;

    // 1. Live Shape Creation Preview (all 14 shapes + Cube3D/Pyramid3D dashed hidden edges!)
    if (shape_creating_ && shape_create_page_ >= 0) {
        SnPageInfo pi{};
        if (sn_doc_get_page_info(engine_, static_cast<size_t>(shape_create_page_), &pi)) {
            r.draw_shape_preview(pi, shape_create_preview_, camera_, cl, cw, top, bb);
        }
    }

    // 2. Live Text Creation Frame Preview
    if (text_creating_ && text_create_page_ >= 0) {
        SnPageInfo pi{};
        if (sn_doc_get_page_info(engine_, static_cast<size_t>(text_create_page_), &pi)) {
            const double ox = -pi.width * 0.5;
            const double oy = pi.offset_y;
            const Vec2 a = camera_.canvas_to_screen(ox + std::min(text_create_start_px_, text_create_cur_px_), oy + std::min(text_create_start_py_, text_create_cur_py_), cl, cw, top);
            const Vec2 b = camera_.canvas_to_screen(ox + std::max(text_create_start_px_, text_create_cur_px_), oy + std::max(text_create_start_py_, text_create_cur_py_), cl, cw, top);
            const RectF fr{a.x, a.y, std::max(4.0f, b.x - a.x), std::max(4.0f, b.y - a.y)};
            r.fill_rounded_rect(fr, 4.0f, {thm.accent.r, thm.accent.g, thm.accent.b, 0.08f});
            r.stroke_rounded_rect(fr, 4.0f, thm.accent, 1.4f);
        }
    }

    // 3. Windows Desktop-Style Translucent Blue Marquee Rectangle!
    if (marquee_active_) {
        const Vec2 a = camera_.canvas_to_screen(std::min(marquee_start_cx_, marquee_cur_cx_), std::min(marquee_start_cy_, marquee_cur_cy_), cl, cw, top);
        const Vec2 b = camera_.canvas_to_screen(std::max(marquee_start_cx_, marquee_cur_cx_), std::max(marquee_start_cy_, marquee_cur_cy_), cl, cw, top);
        const RectF mr{a.x, a.y, std::max(1.0f, b.x - a.x), std::max(1.0f, b.y - a.y)};
        r.fill_rect(mr, {0.0f, 0.48f, 1.0f, 0.14f});
        const Vec2 pts[4] = {{mr.x, mr.y}, {mr.right(), mr.y}, {mr.right(), mr.bottom()}, {mr.x, mr.bottom()}};
        r.draw_polyline(pts, 4, {0.0f, 0.48f, 1.0f, 0.85f}, 1.25f, true, false);
    }

    // 4. Live TextBox Caret & Selection Highlight
    if (text_edit_active_ && text_edit_page_ >= 0) {
        SnTextView tv{};
        SnPageInfo pi{};
        if (sn_page_get_text_by_id(engine_, static_cast<size_t>(text_edit_page_), text_edit_id_, &tv) &&
            sn_doc_get_page_info(engine_, static_cast<size_t>(text_edit_page_), &pi)) {
            const bool blink_on = ((now >= text_caret_reset_ms_ ? (now - text_caret_reset_ms_) : 0) / 530) % 2 == 0;
            r.draw_text_editing_overlay(pi, tv, text_edit_caret_local_, text_edit_sel_rects_, blink_on, camera_, cl, cw, top);
        }
    }

    // 5. Unified Single-Object 8-Handle + Rotate + CornerRadius / 3D-Depth / Crop Adorner!
    SnSelectionInfo si{};
    if (!sn_selection_get_info(engine_, &si) || si.page_index < 0) {
        ctx_bar_rect_ = {};
        ctx_bar_hits_.clear();
        return;
    }

    SnPageInfo pi{};
    if (!sn_doc_get_page_info(engine_, static_cast<size_t>(si.page_index), &pi)) return;
    const double ox = -pi.width * 0.5;
    const double oy = pi.offset_y;

    auto draw_single_adorner = [&](const ObjectBox& box, bool show_cr, double cr, bool is_cube, bool is_pyr, float px, float py, bool crop_visual) {
        auto to_scr = [&](double lx, double ly) -> Vec2 {
            const Vec2 pp = local_to_page_pt(box.x, box.y, box.w, box.h, box.rot, lx, ly);
            return camera_.canvas_to_screen(ox + pp.x, oy + pp.y, cl, cw, top);
        };
        const Vec2 quad[4] = {to_scr(0, 0), to_scr(box.w, 0), to_scr(box.w, box.h), to_scr(0, box.h)};
        const ColorF frame_col = crop_visual ? ColorF::from_rgba8(0xFF, 0x95, 0x00, 255) : thm.accent;
        r.draw_polyline(quad, 4, frame_col, crop_visual ? 2.2f : 1.6f, true, false);

        // Rotate stem + handle
        const Vec2 top_mid = to_scr(box.w * 0.5, 0.0);
        const double rot_dist = 24.0 / std::max(0.25, camera_.zoom);
        const Vec2 rot_s = to_scr(box.w * 0.5, -rot_dist);
        r.draw_line(top_mid.x, top_mid.y, rot_s.x, rot_s.y, frame_col, 1.3f, false);
        r.fill_circle(rot_s.x, rot_s.y, 5.5f, {1.0f, 1.0f, 1.0f, 1.0f});
        r.stroke_circle(rot_s.x, rot_s.y, 5.5f, frame_col, 1.7f);

        // 8 resize / crop handles
        const Vec2 hpts[8] = {
            to_scr(0, 0), to_scr(box.w * 0.5, 0), to_scr(box.w, 0), to_scr(box.w, box.h * 0.5),
            to_scr(box.w, box.h), to_scr(box.w * 0.5, box.h), to_scr(0, box.h), to_scr(0, box.h * 0.5),
        };
        for (int i = 0; i < 8; ++i) {
            const float rad = (i % 2 == 0) ? 5.2f : 4.2f;
            r.fill_circle(hpts[i].x, hpts[i].y + 0.8f, rad + 0.6f, {0, 0, 0, 0.16f});
            r.fill_circle(hpts[i].x, hpts[i].y, rad, crop_visual ? frame_col : ColorF{1, 1, 1, 1});
            r.stroke_circle(hpts[i].x, hpts[i].y, rad, crop_visual ? ColorF{1, 1, 1, 1} : frame_col, 1.6f);
        }

        // Special orange Corner-Radius handle for Rectangle
        if (show_cr) {
            const double cr_off = std::clamp(cr, 8.0, std::min(box.w, box.h) * 0.45);
            const Vec2 cp = to_scr(cr_off, 10.0 / std::max(0.4, camera_.zoom));
            r.fill_circle(cp.x, cp.y, 5.0f, ColorF::from_rgba8(0xFF, 0x95, 0x00, 255));
            r.stroke_circle(cp.x, cp.y, 5.0f, {1, 1, 1, 1}, 1.4f);
        }
        // Special cyan 3D Depth / Apex morph handle for Cube3D & Pyramid3D!
        if (is_cube || is_pyr) {
            Vec2 p3{};
            if (is_cube) {
                const double dx = box.w * static_cast<double>(clamp_f(px, -0.48f, 0.48f));
                const double dy = box.h * static_cast<double>(clamp_f(py, -0.48f, 0.48f));
                const double fx0 = (dx >= 0.0) ? 0.0 : -dx;
                const double fy0 = (dy >= 0.0) ? 0.0 : -dy;
                p3 = to_scr(fx0 + dx, fy0 + dy);
            } else {
                p3 = to_scr(box.w * static_cast<double>(clamp_f(px, 0.05f, 0.95f)), 0.0);
            }
            r.fill_circle(p3.x, p3.y, 5.5f, ColorF::from_rgba8(0x06, 0xB6, 0xD4, 255));
            r.stroke_circle(p3.x, p3.y, 5.5f, {1, 1, 1, 1}, 1.5f);
        }

        // Live rotation angle pill while rotating!
        if (active_obj_handle_ == ImageHandle::Rotate) {
            const double raw_rot = (active_obj_kind_ == SN_SEL_MULTI) ? group_cur_angle_rad_ : box.rot;
            double deg = std::fmod(raw_rot * 180.0 / kPiD, 360.0);
            if (deg > 180.0) deg -= 360.0;
            if (deg < -180.0) deg += 360.0;
            char abuf[24]{};
            std::snprintf(abuf, sizeof(abuf), "%.0f\xC2\xB0", deg);
            const RectF apill{rot_s.x - 24.0f, rot_s.y - 30.0f, 48.0f, 22.0f};
            r.fill_rounded_rect(apill, 11.0f, ColorF::from_rgba8(0x1D, 0x1D, 0x1F, 240));
            r.draw_text(abuf, apill, 11.2f, {1, 1, 1, 1}, true, 1);
        }
    };

    if (si.single_kind == SN_SEL_SHAPE) {
        SnShapeView sh{};
        if (sn_page_get_shape_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &sh)) {
            draw_single_adorner(
                {sh.x, sh.y, sh.width, sh.height, sh.rotation_rad},
                sh.kind == SN_SHAPE_RECTANGLE, sh.corner_radius,
                sh.kind == SN_SHAPE_CUBE_3D, sh.kind == SN_SHAPE_PYRAMID_3D,
                sh.param_x, sh.param_y, false
            );
        }
    } else if (si.single_kind == SN_SEL_TEXT) {
        SnTextView tv{};
        if (sn_page_get_text_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &tv)) {
            draw_single_adorner({tv.x, tv.y, tv.width, tv.height, tv.rotation_rad}, false, 0.0, false, false, 0, 0, false);
        }
    } else if (si.single_kind == SN_SEL_IMAGE) {
        int32_t ipidx = -1;
        SnImageView iv{};
        if (sn_image_get_selected(engine_, &ipidx, &iv)) {
            draw_single_adorner({iv.x, iv.y, iv.width, iv.height, iv.rotation_rad}, false, 0.0, false, false, 0, 0, image_crop_mode_);
        }
    } else {
        // Unified Group / Stroke Selection with soft tint + 8 full resize handles + Rotate handle!
        const double gw = std::max(12.0, si.bounds.max_x - si.bounds.min_x);
        const double gh = std::max(12.0, si.bounds.max_y - si.bounds.min_y);
        const Vec2 tl = camera_.canvas_to_screen(ox + si.bounds.min_x, oy + si.bounds.min_y, cl, cw, top);
        const Vec2 br = camera_.canvas_to_screen(ox + si.bounds.max_x, oy + si.bounds.max_y, cl, cw, top);
        r.fill_rect({tl.x, tl.y, std::max(2.0f, br.x - tl.x), std::max(2.0f, br.y - tl.y)}, {thm.accent.r, thm.accent.g, thm.accent.b, 0.06f});
        draw_single_adorner({si.bounds.min_x, si.bounds.min_y, gw, gh, 0.0}, false, 0.0, false, false, 0, 0, false);
    }

    // 6. Floating Contextual Formatting Bar above selected object(s)
    if (!active_selection_drag_ && active_obj_handle_ == ImageHandle::None && open_flyout_ == FlyoutKind::None) {
        render_contextual_bar(r);
    } else {
        ctx_bar_rect_ = {};
        ctx_bar_hits_.clear();
    }
}

// ---- Apple-Style Floating Contextual Formatting Bar ----

void SwiftNoteApp::render_contextual_bar(IGpuRenderer& r) {
    ctx_bar_hits_.clear();
    ctx_bar_rect_ = {};
    ctx_font_picker_hits_.clear();
    ctx_font_picker_rect_ = {};
    ctx_color_picker_hits_.clear();
    ctx_color_picker_rect_ = {};
    ctx_sv_rect_ = {};
    ctx_hue_rect_ = {};
    ctx_alpha_rect_ = {};
    if (!engine_) return;

    SnSelectionInfo si{};
    if (!sn_selection_get_info(engine_, &si) || si.page_index < 0) {
        ctx_font_picker_open_ = false;
        ctx_color_picker_open_ = false;
        ctx_size_editing_ = false;
        return;
    }
    SnPageInfo pi{};
    if (!sn_doc_get_page_info(engine_, static_cast<size_t>(si.page_index), &pi)) return;

    const bool vi = is_vi();
    const bool dark_ui = effective_dark_ui();
    const UiTheme thm = current_ui_theme();
    const float cl = canvas_left();
    const float cw = canvas_width();
    const float top = canvas_top_y();

    const double ox = -pi.width * 0.5;
    const double oy = pi.offset_y;
    const Vec2 tl = camera_.canvas_to_screen(ox + si.bounds.min_x, oy + si.bounds.min_y, cl, cw, top);
    const Vec2 br = camera_.canvas_to_screen(ox + si.bounds.max_x, oy + si.bounds.max_y, cl, cw, top);

    const bool group_has_width = (si.stroke_count > 0 || si.shape_count > 0);
    const float bar_h = 36.0f;
    float bar_w = 252.0f;
    if (si.single_kind == SN_SEL_SHAPE) bar_w = 506.0f;
    else if (si.single_kind == SN_SEL_TEXT) bar_w = 502.0f;
    else if (si.single_kind == SN_SEL_IMAGE) {
        int32_t ipidx = -1;
        SnImageView iv{};
        const bool has_crop = sn_image_get_selected(engine_, &ipidx, &iv) &&
            (iv.crop_left > 0.005f || iv.crop_top > 0.005f || iv.crop_right < 0.995f || iv.crop_bottom < 0.995f);
        bar_w = has_crop ? 326.0f : 276.0f;
    } else {
        // Multi-Select or Stroke Selection: 6 Quick Swatches + Custom RGBA Picker + optional (- / +) width + (+ Add, Dup, Del)
        bar_w = group_has_width ? 372.0f : 312.0f;
    }

    const float center_x = (tl.x + br.x) * 0.5f;
    const float bx = clamp_f(center_x - bar_w * 0.5f, cl + 12.0f, std::max(cl + 12.0f, viewport_w_ - bar_w - 16.0f));
    float by = tl.y - bar_h - 32.0f;
    if (by < top_chrome_clearance() + 8.0f) {
        by = br.y + 14.0f;
    }
    by = clamp_f(by, top_chrome_clearance() + 8.0f, viewport_h_ - bar_h - 14.0f);

    ctx_bar_rect_ = {bx, by, bar_w, bar_h};
    r.draw_elevation_shadow(ctx_bar_rect_, 18.0f, 2, dark_ui);
    r.fill_rounded_rect(ctx_bar_rect_, 18.0f, thm.card_bg);
    r.stroke_rounded_rect(ctx_bar_rect_, 18.0f, thm.card_border, 1.0f);

    float x = bx + 10.0f;
    const float cy = by + bar_h * 0.5f;

    auto add_pill_btn = [&](float w, const char* label, bool active, int kind, int arg, bool danger = false) {
        const RectF rc{x, by + 5.0f, w, bar_h - 10.0f};
        const bool hov = rc.contains(hover_sx_, hover_sy_);
        if (active) r.fill_rounded_rect(rc, 8.0f, thm.accent);
        else if (hov) r.fill_rounded_rect(rc, 8.0f, danger ? ColorF{thm.danger.r, thm.danger.g, thm.danger.b, 0.16f} : thm.hover_bg);
        const ColorF tc = active ? ColorF{1, 1, 1, 1} : (danger ? thm.danger : thm.text_primary);
        r.draw_text(label, rc, 11.4f, tc, active || danger, 1);
        ctx_bar_hits_.push_back({rc, kind, arg});
        x += w + 4.0f;
    };

    auto add_icon_btn = [&](ToolbarIcon ico, bool active, int kind, int arg, bool danger = false) {
        const RectF rc{x, by + 5.0f, 26.0f, 26.0f};
        const bool hov = rc.contains(hover_sx_, hover_sy_);
        if (active) r.fill_rounded_rect(rc, 8.0f, thm.accent);
        else if (hov) r.fill_rounded_rect(rc, 8.0f, danger ? ColorF{thm.danger.r, thm.danger.g, thm.danger.b, 0.16f} : thm.hover_bg);
        const ColorF tc = active ? ColorF{1, 1, 1, 1} : (danger ? thm.danger : thm.text_primary);
        r.draw_icon(ico, {rc.x + 5.0f, rc.y + 5.0f, 16.0f, 16.0f}, tc, active);
        ctx_bar_hits_.push_back({rc, kind, arg});
        x += 28.0f;
    };

    auto add_div = [&]() {
        r.draw_line(x + 2.0f, by + 8.0f, x + 2.0f, by + bar_h - 8.0f, thm.divider, 1.0f, false);
        x += 7.0f;
    };

    float color_btn_x = bx + 10.0f;
    bool has_color_picker_btn = false;
    SnColor active_picker_color = hsv_to_sn_ctx(ctx_hsv_h_, ctx_hsv_s_, ctx_hsv_v_, ctx_hsv_a_);

    auto add_custom_color_btn = [&](SnColor current_col) {
        color_btn_x = x;
        has_color_picker_btn = true;
        active_picker_color = current_col;
        const RectF crc{x, cy - 10.0f, 22.0f, 20.0f};
        if (ctx_color_picker_open_) {
            r.fill_rounded_rect(crc, 8.0f, thm.active_tint);
        } else if (crc.contains(hover_sx_, hover_sy_)) {
            r.fill_rounded_rect(crc, 8.0f, thm.hover_bg);
        }
        if (current_col.a < 250) {
            r.fill_circle(crc.x + 11.0f, cy, 7.0f, thm.segment_bg);
        }
        r.fill_circle(crc.x + 11.0f, cy, 7.0f, ColorF::from_sn(current_col));
        r.stroke_circle(crc.x + 11.0f, cy, 8.2f, ctx_color_picker_open_ ? thm.accent : thm.card_border, ctx_color_picker_open_ ? 1.6f : 1.1f);
        if (si.single_kind != SN_SEL_TEXT) {
            // Subtle "+" indicator distinguishing the Custom RGBA Picker from fixed quick swatches
            const ColorF plus_col = (static_cast<int>(current_col.r) * 299 + static_cast<int>(current_col.g) * 587 + static_cast<int>(current_col.b) * 114 > 145000)
                ? ColorF{0.10f, 0.11f, 0.14f, 0.92f}
                : ColorF{1.0f, 1.0f, 1.0f, 0.95f};
            r.draw_line(crc.x + 8.0f, cy, crc.x + 14.0f, cy, plus_col, 1.3f, false);
            r.draw_line(crc.x + 11.0f, cy - 3.0f, crc.x + 11.0f, cy + 3.0f, plus_col, 1.3f, false);
        }
        ctx_bar_hits_.push_back({crc, kCtxTextColorToggle, 0});
        x += 25.0f;
    };

    if (si.single_kind == SN_SEL_SHAPE) {
        SnShapeView sh{};
        if (sn_page_get_shape_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &sh)) {
            for (int i = 0; i < static_cast<int>(kQuickColors.size()); ++i) {
                const RectF sw{x, cy - 9.0f, 18.0f, 18.0f};
                const bool sel = same_rgb(sh.stroke_color, kQuickColors[static_cast<size_t>(i)]);
                r.fill_circle(sw.x + 9.0f, cy, sel ? 7.2f : 6.0f, ColorF::from_sn(kQuickColors[static_cast<size_t>(i)]));
                if (sel) r.stroke_circle(sw.x + 9.0f, cy, 8.8f, thm.accent, 1.5f);
                ctx_bar_hits_.push_back({sw, kCtxShapeStrokeColor, i});
                x += 20.0f;
            }
            add_custom_color_btn(sh.stroke_color);
            add_div();
            add_pill_btn(42.0f, tr(vi, "Fill", "Tô"), sh.fill_color.a > 10, kCtxShapeFillToggle, 0);
            add_pill_btn(22.0f, "-", false, kCtxShapeWidthDec, 0);
            char wbuf[16]{};
            std::snprintf(wbuf, sizeof(wbuf), "%.1f", sh.stroke_width);
            r.draw_text(wbuf, {x, by, 26.0f, bar_h}, 11.2f, thm.text_secondary, true, 1);
            x += 28.0f;
            add_pill_btn(22.0f, "+", false, kCtxShapeWidthInc, 0);
            const char* pat_lbl = (sh.pattern == SN_PATTERN_DASHED) ? "- -" : (sh.pattern == SN_PATTERN_DOTTED ? "..." : "___");
            add_pill_btn(34.0f, pat_lbl, sh.pattern != SN_PATTERN_SOLID, kCtxShapePatternCycle, 0);
            char obuf[16]{};
            std::snprintf(obuf, sizeof(obuf), "%d%%", static_cast<int>(std::round(sh.opacity * 100.0f)));
            add_pill_btn(36.0f, obuf, sh.opacity < 0.99f, kCtxShapeOpacityCycle, 0);
            add_div();
        }
    } else if (si.single_kind == SN_SEL_TEXT) {
        SnTextView tv{};
        if (sn_page_get_text_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &tv)) {
            char fbuf[64]{};
            sn_page_get_text_font(engine_, static_cast<size_t>(si.page_index), si.single_id, fbuf, sizeof(fbuf));
            const std::string cur_font = fbuf[0] ? std::string(fbuf) : std::string("Plus Jakarta Sans");
            std::string short_f = cur_font;
            if (short_f.rfind("Plus Jakarta", 0) == 0) short_f = "Jakarta";
            else if (short_f.rfind("Segoe UI", 0) == 0) short_f = "Segoe UI";
            else if (short_f.rfind("Cambria", 0) == 0) short_f = "Cambria";
            else if (short_f.rfind("Patrick Hand", 0) == 0 || short_f.rfind("Segoe Print", 0) == 0) short_f = "Patrick";
            else if (short_f.size() > 10) short_f.resize(10);
            short_f += " \xE2\x96\xBE"; // small down triangle chevron
            const float font_btn_x = x;
            add_pill_btn(88.0f, short_f.c_str(), ctx_font_picker_open_, kCtxTextFontDropdown, 0);
            add_pill_btn(20.0f, "-", false, kCtxTextSizeDec, 0);

            // Clickable inline numeric font size input!
            const RectF sz_rc{x, cy - 12.0f, 36.0f, 24.0f};
            const bool sz_hov = sz_rc.contains(hover_sx_, hover_sy_);
            if (ctx_size_editing_) {
                r.fill_rounded_rect(sz_rc, 6.0f, thm.grouped_bg);
                r.stroke_rounded_rect(sz_rc, 6.0f, thm.accent, 1.5f);
                const std::string live = ctx_size_buf_ + "|";
                r.draw_text(live, sz_rc, 11.4f, thm.text_primary, true, 1);
            } else {
                if (sz_hov) r.fill_rounded_rect(sz_rc, 6.0f, thm.hover_bg);
                r.stroke_rounded_rect(sz_rc, 6.0f, thm.divider, 0.8f);
                char sbuf[16]{};
                std::snprintf(sbuf, sizeof(sbuf), "%.0f", tv.font_size);
                r.draw_text(sbuf, sz_rc, 11.4f, thm.text_primary, true, 1);
            }
            ctx_bar_hits_.push_back({sz_rc, kCtxTextSizeEdit, 0});
            x += 40.0f;

            add_pill_btn(20.0f, "+", false, kCtxTextSizeInc, 0);
            add_div();
            add_pill_btn(24.0f, "B", tv.bold, kCtxTextBold, 0);
            add_pill_btn(24.0f, "I", tv.italic, kCtxTextItalic, 0);
            add_pill_btn(24.0f, "U", tv.underline, kCtxTextUnderline, 0);
            // Color dot -> opens Palette + Custom RGBA Popover!
            add_custom_color_btn(tv.color);
            const char* al_lbl = (tv.align == SN_TEXT_ALIGN_CENTER) ? "C" : (tv.align == SN_TEXT_ALIGN_RIGHT ? "R" : "L");
            add_pill_btn(24.0f, al_lbl, false, kCtxTextAlignCycle, 0);
            add_pill_btn(24.0f, "\xE2\x80\xA2", tv.bullet_list, kCtxTextBullet, 0);
            add_div();

            // Render sleek Apple Font Picker Dropdown Popover when open!
            if (ctx_font_picker_open_) {
                const float pw = 204.0f;
                const float ph = static_cast<float>(kCleanFonts.size()) * 32.0f + 16.0f;
                const float px = clamp_f(font_btn_x, cl + 12.0f, std::max(cl + 12.0f, viewport_w_ - pw - 16.0f));
                float py = ctx_bar_rect_.bottom() + 6.0f;
                if (py + ph > viewport_h_ - 12.0f) {
                    py = std::max(top_chrome_clearance() + 8.0f, ctx_bar_rect_.y - ph - 6.0f);
                }
                ctx_font_picker_rect_ = {px, py, pw, ph};
                r.draw_elevation_shadow(ctx_font_picker_rect_, 12.0f, 2, dark_ui);
                r.fill_rounded_rect(ctx_font_picker_rect_, 12.0f, thm.card_bg);
                r.stroke_rounded_rect(ctx_font_picker_rect_, 12.0f, thm.card_border, 1.0f);

                float fy = py + 8.0f;
                for (size_t fi = 0; fi < kCleanFonts.size(); ++fi) {
                    const RectF frow{px + 6.0f, fy, pw - 12.0f, 30.0f};
                    ctx_font_picker_hits_.push_back({frow, kCtxTextFontPick, static_cast<int>(fi)});
                    const bool is_cur = (cur_font == kCleanFonts[fi]);
                    const bool fhov = frow.contains(hover_sx_, hover_sy_);
                    if (is_cur) r.fill_rounded_rect(frow, 7.0f, thm.active_tint);
                    else if (fhov) r.fill_rounded_rect(frow, 7.0f, thm.hover_bg);
                    r.draw_text_styled(
                        kCleanFonts[fi], kCleanFonts[fi],
                        {frow.x + 10.0f, frow.y, frow.w - 30.0f, frow.h},
                        13.0f, is_cur ? thm.accent : thm.text_primary, is_cur, 0
                    );
                    if (is_cur) {
                        r.draw_text("\xE2\x9C\x93", {frow.right() - 22.0f, frow.y, 18.0f, frow.h}, 12.0f, thm.accent, true, 1);
                    }
                    fy += 32.0f;
                }
            }
        }
    } else if (si.single_kind == SN_SEL_IMAGE) {
        add_pill_btn(68.0f, tr(vi, "Crop", "Cắt ảnh"), image_crop_mode_, kCtxImgCropToggle, 0);
        int32_t ipidx = -1;
        SnImageView iv{};
        if (sn_image_get_selected(engine_, &ipidx, &iv) &&
            (iv.crop_left > 0.005f || iv.crop_top > 0.005f || iv.crop_right < 0.995f || iv.crop_bottom < 0.995f)) {
            add_pill_btn(48.0f, tr(vi, "Reset", "Gốc"), false, kCtxImgCropReset, 0);
        }
        add_div();
    } else {
        // Multi-Select & Stroke Selection: 6 Quick Swatches + Full Custom RGBA Color Picker + Thickness (-/+)!
        SnColor cur_sel_col = hsv_to_sn_ctx(ctx_hsv_h_, ctx_hsv_s_, ctx_hsv_v_, ctx_hsv_a_);
        if (si.single_kind == SN_SEL_STROKE) {
            struct StrokeColorProbe { SnColor col; bool found = false; } probe{cur_sel_col, false};
            auto cb = [](const SnStrokeView* sv, void* ud) {
                auto* p = static_cast<StrokeColorProbe*>(ud);
                if (sv && p) {
                    p->col = sv->style.color;
                    p->found = true;
                }
            };
            if (sn_page_get_stroke_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, cb, &probe) && probe.found) {
                cur_sel_col = probe.col;
            }
        }
        for (int i = 0; i < 6; ++i) {
            const RectF sw{x, cy - 9.0f, 18.0f, 18.0f};
            r.fill_circle(sw.x + 9.0f, cy, 6.8f, ColorF::from_sn(kQuickColors[static_cast<size_t>(i)]));
            if (sw.contains(hover_sx_, hover_sy_)) {
                r.stroke_circle(sw.x + 9.0f, cy, 8.6f, thm.accent, 1.5f);
            }
            ctx_bar_hits_.push_back({sw, kCtxGroupColor, i});
            x += 20.0f;
        }
        add_custom_color_btn(cur_sel_col);
        if (group_has_width) {
            add_div();
            add_pill_btn(22.0f, "-", false, kCtxGroupWidthDec, 0);
            add_pill_btn(22.0f, "+", false, kCtxGroupWidthInc, 0);
        }
        add_div();
    }

    // Shared tactile "+ Multi" additive selection toggle, Duplicate & Delete buttons!
    add_pill_btn(54.0f, tr(vi, "+ Add", "+ Thêm"), multi_select_additive_mode_, kCtxMultiToggle, 0);
    add_icon_btn(ToolbarIcon::Duplicate, false, kCtxDuplicate, 0);
    add_icon_btn(ToolbarIcon::Trash, false, kCtxDelete, 0, true);

    // Unified Palette + Custom RGBA Popover for Strokes, Multi-Select, Shapes, AND TextBoxes!
    if (ctx_color_picker_open_ && has_color_picker_btn) {
        const SnColor live_col = (ctx_dragging_sv_ || ctx_dragging_hue_ || ctx_dragging_alpha_)
            ? hsv_to_sn_ctx(ctx_hsv_h_, ctx_hsv_s_, ctx_hsv_v_, ctx_hsv_a_)
            : active_picker_color;
        const size_t saved_cnt = sn_settings_custom_color_count(engine_);
        const float extra_saved = (saved_cnt > 0) ? 46.0f : 0.0f;
        const float pw = 296.0f;
        const float ph = 294.0f + extra_saved;
        const float px = clamp_f(color_btn_x - pw * 0.45f, cl + 12.0f, std::max(cl + 12.0f, viewport_w_ - pw - 16.0f));
        float py = ctx_bar_rect_.bottom() + 6.0f;
        if (py + ph > viewport_h_ - 12.0f) {
            py = std::max(top_chrome_clearance() + 8.0f, ctx_bar_rect_.y - ph - 6.0f);
        }
        ctx_color_picker_rect_ = {px, py, pw, ph};
        r.draw_elevation_shadow(ctx_color_picker_rect_, 14.0f, 3, dark_ui);
        r.fill_rounded_rect(ctx_color_picker_rect_, 14.0f, thm.card_bg);
        r.stroke_rounded_rect(ctx_color_picker_rect_, 14.0f, thm.card_border, 1.0f);

        const float ix = px + 14.0f;
        const float iw = pw - 28.0f;
        float cy_p = py + 12.0f;

        const char* header = (si.single_kind == SN_SEL_TEXT)
            ? tr(vi, "Text Color", "Màu văn bản")
            : tr(vi, "Object Color", "Màu sắc đối tượng");
        r.draw_text(header, {ix, cy_p, iw, 16.0f}, 11.4f, thm.text_secondary, true, 0);
        cy_p += 22.0f;

        // 12 Crisp Quick Color Swatches
        const float sw = iw / 6.0f;
        for (int i = 0; i < 12; ++i) {
            const int row = i / 6;
            const int col = i % 6;
            const float scx = ix + col * sw + sw * 0.5f;
            const float scy = cy_p + row * 34.0f + 13.0f;
            ctx_color_picker_hits_.push_back({{scx - 15.0f, scy - 15.0f, 30.0f, 30.0f}, kCtxTextColorPreset, i});
            const SnColor pc = kTextColorPalette[static_cast<size_t>(i)];
            r.fill_circle(scx, scy, 11.2f, ColorF::from_sn(pc));
            if (pc.r == live_col.r && pc.g == live_col.g && pc.b == live_col.b && live_col.a >= 250) {
                r.stroke_circle(scx, scy, 13.8f, thm.accent, 2.0f);
            } else {
                r.stroke_circle(scx, scy, 11.2f, thm.divider, 1.0f);
            }
        }
        cy_p += 72.0f;

        // Saved Custom Colors row (shared with Pen Config & persisted!)
        if (saved_cnt > 0) {
            r.draw_text(
                tr(vi, "Saved Colors (right-click to remove)", "Màu đã lưu (chuột phải để xóa)"),
                {ix, cy_p, iw, 15.0f}, 10.2f, thm.text_secondary, false, 0
            );
            cy_p += 17.0f;
            const size_t shown = std::min<size_t>(saved_cnt, SN_MAX_CUSTOM_COLORS);
            for (size_t i = 0; i < shown; ++i) {
                SnColor sc{};
                if (!sn_settings_get_custom_color(engine_, i, &sc)) continue;
                const float scx = ix + static_cast<float>(i) * sw + sw * 0.5f;
                const float scy = cy_p + 12.0f;
                ctx_color_picker_hits_.push_back({{scx - 15.0f, scy - 15.0f, 30.0f, 30.0f}, kCtxTextColorSaved, static_cast<int>(i)});
                if (sc.a < 250) {
                    r.fill_circle(scx, scy, 11.2f, thm.segment_bg);
                }
                r.fill_circle(scx, scy, 11.2f, ColorF::from_sn(sc));
                if (sc.r == live_col.r && sc.g == live_col.g && sc.b == live_col.b && sc.a == live_col.a) {
                    r.stroke_circle(scx, scy, 13.8f, thm.accent, 2.0f);
                } else {
                    r.stroke_circle(scx, scy, 11.2f, thm.divider, 1.0f);
                }
            }
            cy_p += 29.0f;
        }

        // Interactive GPU Custom RGBA Picker (SV Box + Hue + Alpha + Hex + Save)
        r.draw_line(ix, cy_p, ix + iw, cy_p, thm.divider, 0.8f, false);
        cy_p += 8.0f;

        ctx_sv_rect_ = {ix, cy_p, iw, 92.0f};
        r.draw_sv_gradient(ctx_sv_rect_, ctx_hsv_h_);
        r.stroke_rounded_rect(ctx_sv_rect_, 6.0f, thm.divider, 1.0f);
        const float sv_x = ctx_sv_rect_.x + ctx_hsv_s_ * ctx_sv_rect_.w;
        const float sv_y = ctx_sv_rect_.y + (1.0f - ctx_hsv_v_) * ctx_sv_rect_.h;
        r.stroke_circle(sv_x, sv_y, 7.0f, {0, 0, 0, 0.45f}, 2.4f);
        r.stroke_circle(sv_x, sv_y, 6.0f, {1, 1, 1, 1}, 2.0f);
        cy_p += 100.0f;

        ctx_hue_rect_ = {ix, cy_p, iw, 14.0f};
        r.draw_hue_bar(ctx_hue_rect_);
        r.stroke_rounded_rect(ctx_hue_rect_, 7.0f, thm.divider, 0.8f);
        const float hx = ctx_hue_rect_.x + clamp_f(ctx_hsv_h_ / 360.0f, 0.0f, 1.0f) * ctx_hue_rect_.w;
        r.fill_circle(hx, ctx_hue_rect_.y + 7.0f, 7.5f, {1, 1, 1, 1});
        r.stroke_circle(hx, ctx_hue_rect_.y + 7.0f, 7.5f, thm.card_border, 1.8f);
        cy_p += 22.0f;

        ctx_alpha_rect_ = {ix, cy_p, iw, 14.0f};
        const SnColor rgb_only = hsv_to_sn_ctx(ctx_hsv_h_, ctx_hsv_s_, ctx_hsv_v_, 1.0f);
        r.draw_alpha_bar(ctx_alpha_rect_, ColorF::from_sn(rgb_only));
        r.stroke_rounded_rect(ctx_alpha_rect_, 7.0f, thm.divider, 0.8f);
        const float ax = ctx_alpha_rect_.x + clamp_f(ctx_hsv_a_, 0.0f, 1.0f) * ctx_alpha_rect_.w;
        r.fill_circle(ax, ctx_alpha_rect_.y + 7.0f, 7.5f, {1, 1, 1, 1});
        r.stroke_circle(ax, ctx_alpha_rect_.y + 7.0f, 7.5f, thm.card_border, 1.8f);
        cy_p += 22.0f;

        // Live preview swatch + #RRGGBB · Alpha XX% + "+ Save" button
        r.fill_rounded_rect({ix, cy_p + 1.0f, 22.0f, 20.0f}, 5.0f, ColorF::from_sn(live_col));
        r.stroke_rounded_rect({ix, cy_p + 1.0f, 22.0f, 20.0f}, 5.0f, thm.divider, 1.0f);
        char hex_buf[64]{};
        std::snprintf(hex_buf, sizeof(hex_buf), "#%02X%02X%02X · %d%%",
            live_col.r, live_col.g, live_col.b,
            static_cast<int>(std::round(live_col.a * 100.0f / 255.0f)));
        const float save_w = 68.0f;
        r.draw_text(hex_buf, {ix + 28.0f, cy_p, iw - 28.0f - save_w - 6.0f, 22.0f}, 11.0f, thm.text_secondary, true, 0);

        const RectF save_btn{ix + iw - save_w, cy_p, save_w, 22.0f};
        ctx_color_picker_hits_.push_back({save_btn, kCtxTextColorSaveCustom, 0});
        const bool save_hov = save_btn.contains(hover_sx_, hover_sy_);
        r.fill_rounded_rect(save_btn, 11.0f, save_hov ? thm.accent_hover : thm.accent);
        r.draw_text(tr(vi, "+ Save", "+ Lưu"), save_btn, 10.6f, {1, 1, 1, 1}, true, 1);
    }
}

void SwiftNoteApp::sync_ctx_hsv_from_color(SnColor c) {
    rgb_to_hsv_ctx(c, ctx_hsv_h_, ctx_hsv_s_, ctx_hsv_v_, ctx_hsv_a_);
}

void SwiftNoteApp::apply_ctx_text_color(SnColor c, bool push_undo) {
    if (!engine_) return;
    SnSelectionInfo si{};
    if (!sn_selection_get_info(engine_, &si) || si.page_index < 0) return;

    if (si.single_kind == SN_SEL_TEXT) {
        SnTextView tv{};
        if (!sn_page_get_text_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &tv)) return;
        char fbuf[96]{};
        sn_page_get_text_font(engine_, static_cast<size_t>(si.page_index), si.single_id, fbuf, sizeof(fbuf));
        const char* font = fbuf[0] ? fbuf : "Plus Jakarta Sans";
        tv.color = c;
        text_default_color_ = c;
        sn_text_update_style(engine_, static_cast<size_t>(si.page_index), tv, font, push_undo);
        if (text_edit_active_) sync_text_edit_layout();
        if (push_undo && renderer_) renderer_->invalidate_page_thumbnails();
        sync_window_title();
        return;
    }

    if (si.single_kind == SN_SEL_SHAPE) {
        SnShapeView sh{};
        if (!sn_page_get_shape_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &sh)) return;
        sh.stroke_color = c;
        if (sh.fill_color.a > 10) {
            sh.fill_color = SnColor{c.r, c.g, c.b, sh.fill_color.a};
            shape_fill_color_ = sh.fill_color;
        }
        shape_stroke_color_ = c;
        sn_shape_update_live(engine_, static_cast<size_t>(si.page_index), sh, push_undo);
        if (push_undo && renderer_) renderer_->invalidate_page_thumbnails();
        sync_window_title();
        return;
    }

    // Written Strokes & Multi-Select: live preview while dragging SV/Hue/Alpha + single atomic Undo step on release!
    SnDirtyResult dr = sn_selection_set_color_ex(engine_, c, push_undo);
    if (dr.changed) {
        if (renderer_) renderer_->invalidate_all_caches();
        sync_window_title();
    }
}

bool SwiftNoteApp::handle_ctx_color_drag(float sx, float sy) {
    if (ctx_dragging_sv_ && ctx_sv_rect_.w > 1.0f && ctx_sv_rect_.h > 1.0f) {
        ctx_hsv_s_ = clamp_f((sx - ctx_sv_rect_.x) / ctx_sv_rect_.w, 0.0f, 1.0f);
        ctx_hsv_v_ = 1.0f - clamp_f((sy - ctx_sv_rect_.y) / ctx_sv_rect_.h, 0.0f, 1.0f);
        apply_ctx_text_color(hsv_to_sn_ctx(ctx_hsv_h_, ctx_hsv_s_, ctx_hsv_v_, ctx_hsv_a_), false);
        return true;
    }
    if (ctx_dragging_hue_ && ctx_hue_rect_.w > 1.0f) {
        ctx_hsv_h_ = clamp_f((sx - ctx_hue_rect_.x) / ctx_hue_rect_.w, 0.0f, 0.999f) * 360.0f;
        apply_ctx_text_color(hsv_to_sn_ctx(ctx_hsv_h_, ctx_hsv_s_, ctx_hsv_v_, ctx_hsv_a_), false);
        return true;
    }
    if (ctx_dragging_alpha_ && ctx_alpha_rect_.w > 1.0f) {
        ctx_hsv_a_ = clamp_f((sx - ctx_alpha_rect_.x) / ctx_alpha_rect_.w, 0.05f, 1.0f);
        apply_ctx_text_color(hsv_to_sn_ctx(ctx_hsv_h_, ctx_hsv_s_, ctx_hsv_v_, ctx_hsv_a_), false);
        return true;
    }
    return false;
}

bool SwiftNoteApp::handle_contextual_bar_click(float sx, float sy, bool right_click) {
    if (!engine_) return false;

    SnSelectionInfo si{};
    if (!sn_selection_get_info(engine_, &si) || si.page_index < 0) return false;

    // 1. Font Picker Dropdown Popover click (highest priority)
    if (!right_click && ctx_font_picker_open_ && ctx_font_picker_rect_.contains(sx, sy)) {
        for (const auto& h : ctx_font_picker_hits_) {
            if (!h.rect.contains(sx, sy)) continue;
            if (h.kind == kCtxTextFontPick && si.single_kind == SN_SEL_TEXT) {
                const size_t idx = static_cast<size_t>(std::clamp(h.arg, 0, static_cast<int>(kCleanFonts.size()) - 1));
                SnTextView tv{};
                if (sn_page_get_text_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &tv)) {
                    text_edit_font_ = kCleanFonts[idx];
                    sn_text_update_style(engine_, static_cast<size_t>(si.page_index), tv, kCleanFonts[idx], true);
                    if (text_edit_active_) sync_text_edit_layout();
                    if (renderer_) renderer_->invalidate_page_thumbnails();
                    sync_window_title();
                }
                ctx_font_picker_open_ = false;
                return true;
            }
        }
        return true;
    }

    // 1b. Text Color Palette + Custom RGBA Popover click / drag start
    if (ctx_color_picker_open_ && ctx_color_picker_rect_.contains(sx, sy)) {
        if (!right_click) {
            if (ctx_sv_rect_.contains(sx, sy)) {
                ctx_dragging_sv_ = true;
                return handle_ctx_color_drag(sx, sy);
            }
            if (ctx_hue_rect_.contains(sx, sy)) {
                ctx_dragging_hue_ = true;
                return handle_ctx_color_drag(sx, sy);
            }
            if (ctx_alpha_rect_.contains(sx, sy)) {
                ctx_dragging_alpha_ = true;
                return handle_ctx_color_drag(sx, sy);
            }
        }
        for (const auto& h : ctx_color_picker_hits_) {
            if (!h.rect.contains(sx, sy)) continue;
            if (h.kind == kCtxTextColorPreset && !right_click) {
                const size_t idx = static_cast<size_t>(std::clamp(h.arg, 0, static_cast<int>(kTextColorPalette.size()) - 1));
                const SnColor col = kTextColorPalette[idx];
                sync_ctx_hsv_from_color(col);
                apply_ctx_text_color(col, true);
                return true;
            }
            if (h.kind == kCtxTextColorSaved) {
                const size_t idx = static_cast<size_t>(std::max(0, h.arg));
                if (right_click) {
                    if (sn_settings_remove_custom_color(engine_, idx)) {
                        save_settings();
                        show_toast(tr(is_vi(), "Removed saved color", "Đã xóa màu đã lưu"), 1300);
                    }
                } else {
                    SnColor sc{};
                    if (sn_settings_get_custom_color(engine_, idx, &sc)) {
                        sync_ctx_hsv_from_color(sc);
                        apply_ctx_text_color(sc, true);
                    }
                }
                return true;
            }
            if (h.kind == kCtxTextColorSaveCustom && !right_click) {
                const SnColor to_save = hsv_to_sn_ctx(ctx_hsv_h_, ctx_hsv_s_, ctx_hsv_v_, ctx_hsv_a_);
                sn_settings_add_custom_color(engine_, to_save);
                sync_shared_settings_to_tabs();
                save_settings();
                show_toast(tr(is_vi(), "Saved custom color", "Đã lưu màu tùy chỉnh"), 1400);
                return true;
            }
        }
        return true;
    }

    if (right_click || !ctx_bar_rect_.contains(sx, sy)) return false;

    for (const auto& h : ctx_bar_hits_) {
        if (!h.rect.contains(sx, sy)) continue;
        if (h.kind != kCtxTextSizeEdit && ctx_size_editing_) {
            commit_ctx_size_edit();
        }
        if (h.kind != kCtxTextFontDropdown) {
            ctx_font_picker_open_ = false;
        }
        if (h.kind != kCtxTextColorToggle) {
            ctx_color_picker_open_ = false;
        }
        switch (h.kind) {
        case kCtxGroupColor: {
            const SnColor col = kQuickColors[static_cast<size_t>(std::clamp(h.arg, 0, 5))];
            SnDirtyResult dr = sn_selection_set_color(engine_, col);
            if (dr.changed && renderer_) {
                renderer_->invalidate_all_caches();
                sync_window_title();
            }
            return true;
        }
        case kCtxGroupWidthDec:
        case kCtxGroupWidthInc: {
            const float delta = (h.kind == kCtxGroupWidthInc) ? 0.5f : -0.5f;
            SnDirtyResult dr = sn_selection_adjust_width(engine_, delta);
            if (dr.changed && renderer_) {
                renderer_->invalidate_all_caches();
                sync_window_title();
            }
            return true;
        }
        case kCtxMultiToggle:
            multi_select_additive_mode_ = !multi_select_additive_mode_;
            show_toast(
                multi_select_additive_mode_
                    ? tr(is_vi(), "Multi-Select ON · Tap more objects to add", "Chọn nhiều BẬT · Chạm thêm đối tượng để gộp")
                    : tr(is_vi(), "Multi-Select OFF", "Đã tắt chế độ Chọn nhiều"),
                1700
            );
            return true;
        case kCtxDuplicate: {
            SnDirtyResult dr = sn_selection_duplicate(engine_, 24.0, 24.0);
            if (dr.changed && renderer_) {
                renderer_->invalidate_all_caches();
                sync_window_title();
            }
            return true;
        }
        case kCtxDelete: {
            if (text_edit_active_) finish_text_edit(false);
            SnDirtyResult dr = sn_selection_delete(engine_);
            image_crop_mode_ = false;
            if (dr.changed && renderer_) {
                renderer_->invalidate_all_caches();
                sync_window_title();
            }
            return true;
        }
        case kCtxShapeStrokeColor:
        case kCtxShapeFillToggle:
        case kCtxShapeWidthDec:
        case kCtxShapeWidthInc:
        case kCtxShapePatternCycle:
        case kCtxShapeOpacityCycle: {
            SnShapeView sh{};
            if (!sn_page_get_shape_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &sh)) return true;
            if (h.kind == kCtxShapeStrokeColor) {
                sh.stroke_color = kQuickColors[static_cast<size_t>(std::clamp(h.arg, 0, 5))];
                shape_stroke_color_ = sh.stroke_color;
            } else if (h.kind == kCtxShapeFillToggle) {
                if (sh.fill_color.a > 10) {
                    sh.fill_color = SnColor{0, 0, 0, 0};
                } else {
                    sh.fill_color = SnColor{sh.stroke_color.r, sh.stroke_color.g, sh.stroke_color.b, 52};
                }
                shape_fill_color_ = sh.fill_color;
            } else if (h.kind == kCtxShapeWidthDec) {
                sh.stroke_width = clamp_f(sh.stroke_width - 0.5f, 0.6f, 16.0f);
                shape_stroke_width_ = sh.stroke_width;
            } else if (h.kind == kCtxShapeWidthInc) {
                sh.stroke_width = clamp_f(sh.stroke_width + 0.5f, 0.6f, 16.0f);
                shape_stroke_width_ = sh.stroke_width;
            } else if (h.kind == kCtxShapePatternCycle) {
                sh.pattern = (sh.pattern + 1) % 3;
                shape_pattern_ = sh.pattern;
            } else if (h.kind == kCtxShapeOpacityCycle) {
                if (sh.opacity > 0.90f) sh.opacity = 0.72f;
                else if (sh.opacity > 0.60f) sh.opacity = 0.45f;
                else sh.opacity = 1.0f;
                shape_opacity_ = sh.opacity;
            }
            sn_shape_update_live(engine_, static_cast<size_t>(si.page_index), sh, true);
            if (renderer_) renderer_->invalidate_page_thumbnails();
            sync_window_title();
            return true;
        }
        case kCtxTextFontDropdown:
            ctx_color_picker_open_ = false;
            ctx_font_picker_open_ = !ctx_font_picker_open_;
            return true;
        case kCtxTextColorToggle: {
            ctx_font_picker_open_ = false;
            ctx_color_picker_open_ = !ctx_color_picker_open_;
            if (ctx_color_picker_open_) {
                if (si.single_kind == SN_SEL_TEXT) {
                    SnTextView tv{};
                    if (sn_page_get_text_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &tv)) {
                        sync_ctx_hsv_from_color(tv.color);
                    }
                } else if (si.single_kind == SN_SEL_SHAPE) {
                    SnShapeView sh{};
                    if (sn_page_get_shape_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &sh)) {
                        sync_ctx_hsv_from_color(sh.stroke_color);
                    }
                } else if (si.single_kind == SN_SEL_STROKE) {
                    struct StrokeColorProbe { SnColor col; bool found = false; } probe{{0x18, 0x18, 0x1B, 255}, false};
                    auto cb = [](const SnStrokeView* sv, void* ud) {
                        auto* p = static_cast<StrokeColorProbe*>(ud);
                        if (sv && p) {
                            p->col = sv->style.color;
                            p->found = true;
                        }
                    };
                    if (sn_page_get_stroke_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, cb, &probe) && probe.found) {
                        sync_ctx_hsv_from_color(probe.col);
                    }
                }
            }
            return true;
        }
        case kCtxTextSizeEdit: {
            SnTextView tv{};
            if (sn_page_get_text_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &tv)) {
                char sbuf[16]{};
                std::snprintf(sbuf, sizeof(sbuf), "%.0f", tv.font_size);
                ctx_size_buf_ = sbuf;
                ctx_size_editing_ = true;
            }
            return true;
        }
        case kCtxTextSizeDec:
        case kCtxTextSizeInc:
        case kCtxTextBold:
        case kCtxTextItalic:
        case kCtxTextUnderline:
        case kCtxTextAlignCycle:
        case kCtxTextBullet: {
            SnTextView tv{};
            if (!sn_page_get_text_by_id(engine_, static_cast<size_t>(si.page_index), si.single_id, &tv)) return true;
            char fbuf[96]{};
            sn_page_get_text_font(engine_, static_cast<size_t>(si.page_index), si.single_id, fbuf, sizeof(fbuf));
            std::string font = fbuf[0] ? std::string(fbuf) : std::string("Plus Jakarta Sans");

            if (h.kind == kCtxTextSizeDec) {
                tv.font_size = clamp_f(tv.font_size - 2.0f, 6.0f, 144.0f);
            } else if (h.kind == kCtxTextSizeInc) {
                tv.font_size = clamp_f(tv.font_size + 2.0f, 6.0f, 144.0f);
            } else if (h.kind == kCtxTextBold) {
                tv.bold = !tv.bold;
            } else if (h.kind == kCtxTextItalic) {
                tv.italic = !tv.italic;
            } else if (h.kind == kCtxTextUnderline) {
                tv.underline = !tv.underline;
            } else if (h.kind == kCtxTextAlignCycle) {
                tv.align = (tv.align + 1) % 3;
            } else if (h.kind == kCtxTextBullet) {
                tv.bullet_list = !tv.bullet_list;
            }
            sn_text_update_style(engine_, static_cast<size_t>(si.page_index), tv, font.c_str(), true);
            if (text_edit_active_) sync_text_edit_layout();
            if (renderer_) renderer_->invalidate_page_thumbnails();
            sync_window_title();
            return true;
        }
        case kCtxImgCropToggle:
            image_crop_mode_ = !image_crop_mode_;
            show_toast(
                image_crop_mode_
                    ? tr(is_vi(), "Crop Mode · Drag orange edges to crop", "Chế độ Cắt ảnh · Kéo viền cam để cắt")
                    : tr(is_vi(), "Crop Applied", "Đã áp dụng cắt ảnh"),
                1700
            );
            return true;
        case kCtxImgCropReset: {
            if (sn_image_transform_begin(engine_)) {
                sn_image_set_crop(engine_, 0.0f, 0.0f, 1.0f, 1.0f);
                sn_image_transform_end(engine_);
                if (renderer_) renderer_->invalidate_page_thumbnails();
                sync_window_title();
            }
            return true;
        }
        default:
            break;
        }
    }
    return true;
}

} // namespace swiftnote
