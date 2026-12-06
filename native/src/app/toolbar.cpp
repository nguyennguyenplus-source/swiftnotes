#include "swiftnote/app.hpp"
#include "swiftnote/i18n.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace swiftnote {

namespace {

enum ActionId : int {
    kActLogo = 1,
    kActFileMenu = 2,
    kActPenConfig = 3,
    kActAddPenSlot = 4,
    kActEraser = 5,
    kActLasso = 6,
    kActInkMode = 7,
    kActRuler = 8,
    kActLaser = 9,
    kActUndo = 10,
    kActRedo = 11,
    kActPaper = 12,
    kActBlackboard = 13,
    kActPageCounter = 14,
    kActAddPage = 15,
    kActSidebar = 16,
    kActSettings = 17,
    kActSelect = 18,
    kActShapes = 19,
    kActText = 20,
    kActSpacer = 21,
    kActPenSlotBase = 100, // 100..109
};

enum PopHitKind : int {
    kHitFileNew = 1,
    kHitFileOpen,
    kHitFileSaveSwnote,
    kHitFileSaveClean,
    kHitFileSaveAsClean,
    kHitFileExportBlackboard,
    kHitFileSaveXopp,
    kHitFileExportPdfClean,
    kHitFileExportPdfBlackboard,
    kHitFileImportImage,
    kHitFilePaste,
    kHitFileFocus,
    kHitFileClearPage,
    kHitRecentOpen,
    kHitBrushKind,
    kHitStrokePattern,
    kHitWidthPreset,
    kHitColorPreset,
    kHitColorCustomToggle,
    kHitSavedColor,
    kHitSaveCustomColor,
    kHitRemovePenSlot,
    kHitInkMode,
    kHitEraserMode,
    kHitBackToPenToggle,
    kHitEraserPencilOnlyToggle,
    kHitSelectModeSquare,
    kHitSelectModeLasso,
    kHitSelectMultiToggle,
    kHitInsertText,
    kHitShapeKind,
    kHitPaperTemplate,
    kHitPaperApplyAllToggle,
    kHitPageJump,
    kHitPageJumpSubmit,
    kHitPageInsertHere,
    kHitPageAdd,
    kHitLibFilter,
    kHitLibClearQuery,
    kHitLibOpenEntry,
    kHitLibTogglePin,
    kHitLibOpenVaultSettings,
    kHitFileSecurityE2ee,
    kHitFileSplitView,
    kHitFileAudioRecord,
    kHitFileCopyPdfText,
    kHitFileNewTab,
    kHitFileNewWindow,
    kHitFilePrint,
    kHitTabSelect,
    kHitTabClose,
    kHitTabAdd,
};

constexpr SnColor kQuickPalette[12] = {
    {0x18, 0x18, 0x1B, 255}, // Charcoal Ink
    {0x00, 0x7A, 0xFF, 255}, // Apple Blue
    {0x12, 0x56, 0x87, 255}, // Deep Ocean
    {0xE5, 0x39, 0x35, 255}, // Crimson Red
    {0xAF, 0x52, 0xDE, 255}, // Apple Purple
    {0x2E, 0x7D, 0x32, 255}, // Forest Green
    {0xFF, 0x95, 0x00, 255}, // Warm Orange
    {0x32, 0xAD, 0xE6, 255}, // Sky Cyan
    {0xFF, 0xE6, 0x38, 140}, // Yellow HL
    {0x5A, 0xC8, 0xFA, 140}, // Cyan HL
    {0xFF, 0x69, 0xB4, 140}, // Pink HL
    {0xF5, 0xF7, 0xFA, 255}, // Chalk White
};

inline float clamp_f(float v, float lo, float hi) noexcept {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline bool is_highlighter_kind(uint32_t kind) noexcept {
    return kind == SN_BRUSH_HIGHLIGHTER_ROUND || kind == SN_BRUSH_HIGHLIGHTER_SQUARE;
}

// Ergonomic non-linear thickness scale:
// - Normal writing brushes (Pen/Pencil/Calligraphy): 0.40 .. 14.00 px with gamma 2.15
//   so the everyday handwriting range (0.80 - 1.20 px) spans a wide, fine-grained zone
//   while bold headings up to 14.0 px remain easily accessible!
// - Highlighters: 6.0 .. 36.0 px with gamma 1.45.
inline float width_to_slider_t(float width, uint32_t kind) noexcept {
    if (is_highlighter_kind(kind)) {
        const float u = clamp_f((width - 6.0f) / 30.0f, 0.0f, 1.0f);
        return std::pow(u, 1.0f / 1.45f);
    }
    const float u = clamp_f((width - 0.4f) / 13.6f, 0.0f, 1.0f);
    return std::pow(u, 1.0f / 2.15f);
}

inline float slider_t_to_width(float t, uint32_t kind) noexcept {
    const float tc = clamp_f(t, 0.0f, 1.0f);
    if (is_highlighter_kind(kind)) {
        const float raw = 6.0f + 30.0f * std::pow(tc, 1.45f);
        return std::round(raw * 2.0f) * 0.5f; // 0.5 px steps
    }
    const float raw = 0.4f + 13.6f * std::pow(tc, 2.15f);
    return (raw < 2.0f) ? (std::round(raw * 20.0f) * 0.05f) : (std::round(raw * 10.0f) * 0.1f);
}

inline RectF shrink_rect(RectF r, float scale) noexcept {
    if (std::abs(scale - 1.0f) < 0.001f) return r;
    const float nw = r.w * scale;
    const float nh = r.h * scale;
    return {r.x + (r.w - nw) * 0.5f, r.y + (r.h - nh) * 0.5f, nw, nh};
}

inline void rgb_to_hsv(SnColor c, float& h, float& s, float& v, float& a) noexcept {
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

inline SnColor hsv_to_sn(float h_deg, float s, float v, float a) noexcept {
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

std::string basename_of(const std::string& p) {
    const size_t pos = p.find_last_of("\\/");
    return (pos == std::string::npos) ? p : p.substr(pos + 1);
}

// Truncates UTF-8 text cleanly on codepoint boundaries (never splits Vietnamese diacritics!)
std::string truncate_utf8(const std::string& s, size_t max_chars) {
    size_t chars = 0;
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        size_t clen = 1;
        if ((c & 0xE0u) == 0xC0u) clen = 2;
        else if ((c & 0xF0u) == 0xE0u) clen = 3;
        else if ((c & 0xF8u) == 0xF0u) clen = 4;
        if (i + clen > s.size()) break;
        if (chars >= max_chars) {
            return s.substr(0, i) + "...";
        }
        i += clen;
        ++chars;
    }
    return s;
}

} // namespace

void SwiftNoteApp::sync_hsv_from_active_slot() {
    if (!engine_) return;
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    SnBrushStyle st{};
    if (sn_tool_get_pen_slot(engine_, ts.active_pen_slot, &st)) {
        rgb_to_hsv(st.color, hsv_h_, hsv_s_, hsv_v_, hsv_a_);
    }
}

void SwiftNoteApp::apply_hsv_to_active_slot() {
    if (!engine_) return;
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    SnBrushStyle st{};
    if (sn_tool_get_pen_slot(engine_, ts.active_pen_slot, &st)) {
        st.color = hsv_to_sn(hsv_h_, hsv_s_, hsv_v_, hsv_a_);
        sn_tool_set_pen_slot(engine_, ts.active_pen_slot, st);
    }
}

void SwiftNoteApp::layout_toolbar() {
    toolbar_items_.clear();
    if (!engine_) return;

    const bool floating = is_floating_pill();
    const float bar_y = floating ? kFloatingPillTop : 0.0f;
    const float bar_h = floating ? kFloatingPillHeight : kPureTopBarHeight;
    const float btn_h = 30.0f;
    const float by = bar_y + (bar_h - btn_h) * 0.5f;
    const float side_pad = floating ? 14.0f : 10.0f;
    const float pill_in = 5.0f;

    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    const uint32_t slot_count = std::clamp<uint32_t>(ts.pen_slot_count, 1u, SN_MAX_PEN_SLOTS);
    const bool show_add_slot = (slot_count < SN_MAX_PEN_SLOTS);

    // ---- 1. LEFT CLUSTER: Squircle Brand Logo S + Document Title v ----
    const float lx0 = side_pad;
    float x = lx0 + pill_in;
    toolbar_items_.push_back({{x, by, 30.0f, btn_h}, kActLogo});
    x += 34.0f;
    const float title_w = 104.0f;
    toolbar_items_.push_back({{x, by, title_w, btn_h}, kActFileMenu});
    x += title_w + pill_in;
    pill_left_rect_ = {lx0, bar_y, x - lx0, bar_h};

    // ---- 3. RIGHT CLUSTER (measure width first to anchor cleanly right) ----
    // Undo(30) Redo(30) | Paper(30) Blackboard(30) | Counter(54)+AddPage(28) | Sidebar(30) Settings(30)
    const float right_inner_w = 30 + 2 + 30 + 11 + 30 + 2 + 30 + 11 + 54 + 2 + 28 + 11 + 30 + 2 + 30;
    const float right_pill_w = right_inner_w + pill_in * 2.0f;
    const float rx0 = viewport_w_ - side_pad - right_pill_w;
    pill_right_rect_ = {rx0, bar_y, right_pill_w, bar_h};

    float rx = rx0 + pill_in;
    auto push_r = [&](float w, int id, float gap = 2.0f) {
        toolbar_items_.push_back({{rx, by, w, btn_h}, id});
        rx += w + gap;
    };
    push_r(30.0f, kActUndo);
    push_r(30.0f, kActRedo, 11.0f);
    push_r(30.0f, kActPaper);
    push_r(30.0f, kActBlackboard, 11.0f);
    push_r(54.0f, kActPageCounter);
    push_r(28.0f, kActAddPage, 11.0f);
    push_r(30.0f, kActSidebar);
    push_r(30.0f, kActSettings, 0.0f);

    // ---- 2. CENTER CLUSTER: Pen Nib + 1..10 Quick Pen Dots (+) | Select/Lasso, Eraser, Shape/Text, Spacer, Ruler, Laser ----
    const float slots_w = static_cast<float>(slot_count) * 24.0f + (show_add_slot ? 24.0f : 0.0f);
    const float tools_w = 6.0f * 28.0f + 5.0f * 2.0f; // 178
    const float center_inner_w = 32.0f + 4.0f + slots_w + 13.0f + tools_w;
    const float center_pill_w = center_inner_w + pill_in * 2.0f;

    // Center nicely between left & right clusters (or exact screen center if room!)
    const float ideal_cx = (viewport_w_ - center_pill_w) * 0.5f;
    const float min_cx = pill_left_rect_.right() + 10.0f;
    const float max_cx = std::max(min_cx, pill_right_rect_.x - center_pill_w - 10.0f);
    const float cx0 = clamp_f(ideal_cx, min_cx, max_cx);
    pill_center_rect_ = {cx0, bar_y, center_pill_w, bar_h};

    float cx = cx0 + pill_in;
    toolbar_items_.push_back({{cx, by, 32.0f, btn_h}, kActPenConfig});
    cx += 36.0f;
    for (uint32_t s = 0; s < slot_count; ++s) {
        toolbar_items_.push_back({{cx, by, 24.0f, btn_h}, kActPenSlotBase + static_cast<int>(s)});
        cx += 24.0f;
    }
    if (show_add_slot) {
        toolbar_items_.push_back({{cx, by, 24.0f, btn_h}, kActAddPenSlot});
        cx += 24.0f;
    }
    cx += 13.0f; // 1px hairline separator breathing room
    const int tool_ids[6] = {kActSelect, kActEraser, kActShapes, kActSpacer, kActRuler, kActLaser};
    for (int i = 0; i < 6; ++i) {
        toolbar_items_.push_back({{cx, by, 28.0f, btn_h}, tool_ids[i]});
        cx += 30.0f;
    }
}

void SwiftNoteApp::render_toolbar(IGpuRenderer& r) {
    const bool bb = is_blackboard();
    const bool dark_ui = effective_dark_ui();
    const UiTheme thm = current_ui_theme();
    const bool floating = is_floating_pill();

    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);

    // 1. Opaque Solid Chrome Container (Floating 3 Pills OR Pure Top Bar)
    if (floating) {
        const RectF pills[3] = {pill_left_rect_, pill_center_rect_, pill_right_rect_};
        for (const auto& pr : pills) {
            r.draw_elevation_shadow(pr, kFloatingPillRadius, 1, dark_ui);
            r.fill_rounded_rect(pr, kFloatingPillRadius, thm.bar_bg);
            r.stroke_rounded_rect(pr, kFloatingPillRadius, thm.bar_border, 1.0f);
        }
    } else {
        r.fill_rect({0.0f, 0.0f, viewport_w_, kPureTopBarHeight}, thm.bar_bg);
        r.draw_line(0.0f, kPureTopBarHeight - 0.5f, viewport_w_, kPureTopBarHeight - 0.5f, thm.bar_border, 1.0f, false);
    }

    // Subtle 1px hairline internal dividers inside Center & Right clusters
    const float div_y0 = (floating ? kFloatingPillTop : 0.0f) + 10.0f;
    const float div_y1 = (floating ? (kFloatingPillTop + kFloatingPillHeight) : kPureTopBarHeight) - 10.0f;
    auto draw_sep = [&](float x) {
        r.draw_line(x, div_y0, x, div_y1, thm.divider, 1.0f, false);
    };
    for (const auto& item : toolbar_items_) {
        if (item.action_id == kActSelect)     draw_sep(item.rect.x - 6.5f);
        if (item.action_id == kActPaper)      draw_sep(item.rect.x - 5.5f);
        if (item.action_id == kActPageCounter)draw_sep(item.rect.x - 5.5f);
        if (item.action_id == kActSidebar)    draw_sep(item.rect.x - 5.5f);
    }

    // 2. Render all 3 clusters' items with Fluent System Icons (Regular ↔ Filled) & tactile press scale
    for (const auto& item : toolbar_items_) {
        const bool hovered = (hovered_action_ == item.action_id);
        const float sc = (pressed_action_ == item.action_id) ? press_scale_ : 1.0f;
        const RectF rc = shrink_rect(item.rect, sc);
        const float cx = rc.x + rc.w * 0.5f;
        const float cy = rc.y + rc.h * 0.5f;
        const RectF ico{cx - 8.5f, cy - 8.5f, 17.0f, 17.0f};

        if (item.action_id >= kActPenSlotBase && item.action_id < kActPenSlotBase + static_cast<int>(SN_MAX_PEN_SLOTS)) {
            const uint32_t slot = static_cast<uint32_t>(item.action_id - kActPenSlotBase);
            SnBrushStyle st{};
            if (sn_tool_get_pen_slot(engine_, slot, &st)) {
                const bool active = (ts.active_tool == SN_TOOL_PEN && ts.active_pen_slot == slot);
                if (hovered) r.fill_circle(cx, cy, 11.0f, thm.hover_bg);
                if (active) r.stroke_circle(cx, cy, 10.0f, thm.accent, 2.0f);

                const float dot_r = clamp_f(2.4f + std::sqrt(std::max(0.2f, st.width)) * 1.15f, 3.2f, 6.4f);
                const SnColor shown = bb ? sn_color_blackboard_map(st.color) : st.color;
                ColorF dc = ColorF::from_sn(shown);
                dc.a = std::max(0.45f, dc.a);
                r.fill_circle(cx, cy, dot_r, dc);
                if ((!dark_ui && shown.r > 215 && shown.g > 215 && shown.b > 215) ||
                    (dark_ui && shown.r < 55 && shown.g < 55 && shown.b < 55)) {
                    r.stroke_circle(cx, cy, dot_r, thm.text_secondary, 0.9f);
                }
                if (st.pattern != SN_PATTERN_SOLID) {
                    r.fill_circle(cx, cy + 10.0f, 1.4f, thm.accent);
                }
            }
            continue;
        }

        const float pill_r = floating ? 14.0f : 7.0f;

        switch (item.action_id) {
        case kActLogo: {
            // Official Swift Note S squircle brand mark (swiftnote-ink_logo.svg on GPU!)
            const RectF sq{cx - 13.0f, cy - 13.0f, 26.0f, 26.0f};
            r.fill_rounded_rect(sq, 8.0f, (open_flyout_ == FlyoutKind::RecentNotes) ? thm.accent : thm.logo_bg);
            r.draw_brand_logo({sq.x + 4.0f, sq.y + 4.0f, 18.0f, 18.0f},
                (open_flyout_ == FlyoutKind::RecentNotes) ? ColorF{1, 1, 1, 1} : thm.logo_fg);
            break;
        }
        case kActFileMenu: {
            if (hovered || open_flyout_ == FlyoutKind::MainMenu) {
                r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
            }
            char tbuf[128]{};
            sn_doc_get_title(engine_, tbuf, sizeof(tbuf));
            std::string title = truncate_utf8(tbuf[0] ? tbuf : "grid", 11);
            r.draw_text(title, {rc.x + 6.0f, rc.y, rc.w - 22.0f, rc.h}, 12.6f, thm.text_primary, true, 0);
            if (ts.dirty) {
                r.fill_circle(rc.right() - 21.0f, rc.y + 8.0f, 2.6f, thm.accent);
            }
            r.draw_icon(ToolbarIcon::ChevronDown, {rc.right() - 18.0f, cy - 6.5f, 13.0f, 13.0f}, thm.text_secondary, false);
            break;
        }
        case kActPenConfig: {
            const bool active = (ts.active_tool == SN_TOOL_PEN);
            if (active) {
                r.fill_circle(cx, cy, 14.0f, thm.accent);
                r.draw_icon(ToolbarIcon::PenNib, ico, {1, 1, 1, 1}, true);
            } else {
                if (hovered) r.fill_circle(cx, cy, 14.0f, thm.hover_bg);
                r.draw_icon(ToolbarIcon::PenNib, ico, thm.text_primary, false);
            }
            break;
        }
        case kActAddPenSlot:
            if (hovered) r.fill_circle(cx, cy, 10.5f, thm.hover_bg);
            r.draw_icon(ToolbarIcon::Plus, {cx - 6.5f, cy - 6.5f, 13.0f, 13.0f}, thm.text_secondary, false);
            break;
        case kActSelect: {
            const bool active = (ts.active_tool == SN_TOOL_SELECT || ts.active_tool == SN_TOOL_LASSO || open_flyout_ == FlyoutKind::SelectMode);
            const ToolbarIcon sico = (ts.active_tool == SN_TOOL_LASSO || select_mode_is_lasso_) ? ToolbarIcon::Lasso : ToolbarIcon::Select;
            if (active) {
                r.fill_rounded_rect(rc, pill_r, thm.active_tint);
                r.draw_icon(sico, ico, thm.accent, true);
            } else {
                if (hovered) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
                r.draw_icon(sico, ico, thm.text_primary, false);
            }
            break;
        }
        case kActShapes: {
            const bool active = (ts.active_tool == SN_TOOL_SHAPE || ts.active_tool == SN_TOOL_TEXT || open_flyout_ == FlyoutKind::ShapePicker);
            const ToolbarIcon sico = (ts.active_tool == SN_TOOL_TEXT) ? ToolbarIcon::Text : ToolbarIcon::Shapes;
            if (active) {
                r.fill_rounded_rect(rc, pill_r, thm.active_tint);
                r.draw_icon(sico, ico, thm.accent, true);
            } else {
                if (hovered) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
                r.draw_icon(sico, ico, thm.text_primary, false);
            }
            break;
        }
        case kActText: {
            const bool active = (ts.active_tool == SN_TOOL_TEXT);
            if (active) {
                r.fill_rounded_rect(rc, pill_r, thm.active_tint);
                r.draw_icon(ToolbarIcon::Text, ico, thm.accent, true);
            } else {
                if (hovered) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
                r.draw_icon(ToolbarIcon::Text, ico, thm.text_primary, false);
            }
            break;
        }
        case kActEraser: {
            const bool active = (ts.active_tool == SN_TOOL_ERASER);
            if (active) {
                r.fill_rounded_rect(rc, pill_r, thm.active_tint);
                r.draw_icon(ToolbarIcon::Eraser, ico, thm.accent, true);
            } else {
                if (hovered) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
                r.draw_icon(ToolbarIcon::Eraser, ico, thm.text_primary, false);
            }
            break;
        }
        case kActLasso: {
            const bool active = (ts.active_tool == SN_TOOL_LASSO);
            if (active) {
                r.fill_rounded_rect(rc, pill_r, thm.active_tint);
                r.draw_icon(ToolbarIcon::Lasso, ico, thm.accent, true);
            } else {
                if (hovered) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
                r.draw_icon(ToolbarIcon::Lasso, ico, thm.text_primary, false);
            }
            break;
        }
        case kActInkMode: {
            const bool active = (ts.active_tool == SN_TOOL_PEN && ts.ink_mode != SN_INK_MODE_FREEHAND) || open_flyout_ == FlyoutKind::InkMode;
            ToolbarIcon mico = ToolbarIcon::InkModeShape;
            if (ts.ink_mode == SN_INK_MODE_STRAIGHT_LINE) mico = ToolbarIcon::InkModeLine;
            else if (ts.ink_mode == SN_INK_MODE_FREEHAND) mico = ToolbarIcon::InkModeShape;
            if (active) {
                r.fill_rounded_rect(rc, pill_r, thm.active_tint);
                r.draw_icon(mico, ico, thm.accent, true);
            } else {
                if (hovered) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
                r.draw_icon(mico, ico, thm.text_primary, false);
            }
            break;
        }
        case kActSpacer: {
            const bool active = (ts.active_tool == SN_TOOL_SPACER);
            if (active) {
                r.fill_rounded_rect(rc, pill_r, thm.active_tint);
            } else if (hovered) {
                r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
            }
            const ColorF fg = active ? thm.accent : thm.text_primary;
            const float mx = rc.x + rc.w * 0.5f;
            const float my = rc.y + rc.h * 0.5f;
            // Crisp Vertical Spacer icon: horizontal split line + top/bottom arrows
            r.draw_line(mx - 6.5f, my, mx + 6.5f, my, fg, 1.5f, false);
            r.draw_line(mx, my - 6.5f, mx, my - 2.0f, fg, 1.4f, false);
            r.draw_line(mx - 2.6f, my - 4.2f, mx, my - 6.8f, fg, 1.4f, false);
            r.draw_line(mx + 2.6f, my - 4.2f, mx, my - 6.8f, fg, 1.4f, false);
            r.draw_line(mx, my + 2.0f, mx, my + 6.5f, fg, 1.4f, false);
            r.draw_line(mx - 2.6f, my + 4.2f, mx, my + 6.8f, fg, 1.4f, false);
            r.draw_line(mx + 2.6f, my + 4.2f, mx, my + 6.8f, fg, 1.4f, false);
            break;
        }
        case kActRuler:
            if (ruler_.visible) {
                r.fill_rounded_rect(rc, pill_r, thm.active_tint);
                r.draw_icon(ToolbarIcon::Ruler, ico, thm.accent, true);
            } else {
                if (hovered) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
                r.draw_icon(ToolbarIcon::Ruler, ico, thm.text_primary, false);
            }
            break;
        case kActLaser: {
            const bool active = (ts.active_tool == SN_TOOL_LASER);
            if (active) {
                r.fill_rounded_rect(rc, pill_r, {thm.danger.r, thm.danger.g, thm.danger.b, 0.18f});
                r.draw_icon(ToolbarIcon::LaserEye, ico, thm.danger, true);
            } else {
                if (hovered) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
                r.draw_icon(ToolbarIcon::LaserEye, ico, thm.text_primary, false);
            }
            break;
        }
        case kActUndo:
            if (hovered && ts.can_undo) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
            r.draw_icon(ToolbarIcon::Undo, ico, ts.can_undo ? thm.text_primary : thm.text_disabled, false);
            break;
        case kActRedo:
            if (hovered && ts.can_redo) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
            r.draw_icon(ToolbarIcon::Redo, ico, ts.can_redo ? thm.text_primary : thm.text_disabled, false);
            break;
        case kActPaper:
            if (open_flyout_ == FlyoutKind::PaperConfig) {
                r.fill_rounded_rect(rc, pill_r, thm.active_tint);
                r.draw_icon(ToolbarIcon::Paper, ico, thm.accent, true);
            } else {
                if (hovered) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
                r.draw_icon(ToolbarIcon::Paper, ico, thm.text_primary, false);
            }
            break;
        case kActBlackboard:
            if (bb) {
                r.fill_rounded_rect(rc, pill_r, thm.active_tint);
                r.draw_icon(ToolbarIcon::Blackboard, ico, thm.accent, true);
            } else {
                if (hovered) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
                r.draw_icon(ToolbarIcon::Blackboard, ico, thm.text_primary, false);
            }
            break;
        case kActPageCounter: {
            if (hovered || open_flyout_ == FlyoutKind::Pages) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
            const size_t total = sn_doc_page_count(engine_);
            const double mid_cy = camera_.scroll_y + (viewport_h_ - canvas_top_y()) * 0.35 / camera_.zoom;
            const int32_t cur = sn_doc_page_index_at_y(engine_, mid_cy) + 1;
            char pbuf[32]{};
            std::snprintf(pbuf, sizeof(pbuf), "%d / %zu", cur, total);
            r.draw_text(pbuf, rc, 12.0f, thm.text_primary, true, 1);
            break;
        }
        case kActAddPage:
            if (hovered) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
            r.draw_icon(ToolbarIcon::Plus, {cx - 7.5f, cy - 7.5f, 15.0f, 15.0f}, thm.text_primary, false);
            break;
        case kActSidebar: {
            const bool sb_open = (sidebar_target_w_ > 1.0f);
            if (sb_open) {
                r.fill_rounded_rect(rc, pill_r, thm.active_tint);
                r.draw_icon(ToolbarIcon::Sidebar, ico, thm.accent, true);
            } else {
                if (hovered) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
                r.draw_icon(ToolbarIcon::Sidebar, ico, thm.text_primary, false);
            }
            break;
        }
        case kActSettings:
            if (open_flyout_ == FlyoutKind::Settings) {
                r.fill_rounded_rect(rc, pill_r, thm.active_tint);
                r.draw_icon(ToolbarIcon::Settings, ico, thm.accent, true);
            } else {
                if (hovered) r.fill_rounded_rect(rc, pill_r, thm.hover_bg);
                r.draw_icon(ToolbarIcon::Settings, ico, thm.text_primary, false);
            }
            break;
        default:
            break;
        }
    }
}

bool SwiftNoteApp::handle_toolbar_click(float sx, float sy, bool right_click) {
    for (const auto& item : toolbar_items_) {
        if (!item.rect.contains(sx, sy)) continue;
        activate_toolbar_action(item.action_id, right_click);
        return true;
    }
    return false;
}

void SwiftNoteApp::activate_toolbar_action(int action_id, bool right_click) {
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);

    if (action_id >= kActPenSlotBase && action_id < kActPenSlotBase + static_cast<int>(SN_MAX_PEN_SLOTS)) {
        const uint32_t slot = static_cast<uint32_t>(action_id - kActPenSlotBase);
        const bool was_active = (ts.active_tool == SN_TOOL_PEN && ts.active_pen_slot == slot);
        sn_tool_select_pen_slot(engine_, slot);
        sync_hsv_from_active_slot();
        save_settings();
        if (was_active || right_click) {
            open_flyout(FlyoutKind::PenConfig);
        } else {
            open_flyout_ = FlyoutKind::None;
        }
        return;
    }

    switch (action_id) {
        case kActLogo:
            open_flyout(FlyoutKind::RecentNotes);
            return;
        case kActFileMenu:
            open_flyout(FlyoutKind::MainMenu);
            return;
        case kActPenConfig:
            if (ts.active_tool != SN_TOOL_PEN && !right_click) {
                sn_tool_set_active(engine_, SN_TOOL_PEN);
                open_flyout_ = FlyoutKind::None;
            } else {
                open_flyout(FlyoutKind::PenConfig);
            }
            return;
        case kActAddPenSlot: {
            SnBrushStyle fresh{};
            fresh.kind = SN_BRUSH_PEN;
            fresh.color = kQuickPalette[ts.pen_slot_count % 8];
            fresh.color.a = 255;
            fresh.width = 1.2f;
            fresh.pressure_sensitivity = 0.65f;
            fresh.nib_angle_rad = 0.0f;
            fresh.pattern = SN_PATTERN_SOLID;
            const int32_t idx = sn_tool_add_pen_slot(engine_, fresh);
            if (idx >= 0) {
                sn_tool_select_pen_slot(engine_, static_cast<uint32_t>(idx));
                layout_toolbar();
                save_settings();
                sync_hsv_from_active_slot();
                open_flyout(FlyoutKind::PenConfig);
                show_toast(tr(is_vi(), "Added pen slot", "Đã thêm khe bút mới"), 1300);
            }
            return;
        }
        case kActSelect: {
            const bool is_sel_tool = (ts.active_tool == SN_TOOL_SELECT || ts.active_tool == SN_TOOL_LASSO);
            if (is_sel_tool || right_click) {
                open_flyout(FlyoutKind::SelectMode);
            } else {
                sn_tool_set_active(engine_, select_mode_is_lasso_ ? SN_TOOL_LASSO : SN_TOOL_SELECT);
                open_flyout_ = FlyoutKind::None;
            }
            return;
        }
        case kActShapes:
            open_flyout(FlyoutKind::ShapePicker);
            return;
        case kActText:
            open_flyout_ = FlyoutKind::None;
            sn_tool_set_active(engine_, SN_TOOL_TEXT);
            return;
        case kActEraser:
            if (ts.active_tool == SN_TOOL_ERASER || right_click) {
                open_flyout(FlyoutKind::EraserConfig);
            } else {
                sn_tool_set_active(engine_, SN_TOOL_ERASER);
                open_flyout_ = FlyoutKind::None;
            }
            return;
        case kActLasso:
            open_flyout_ = FlyoutKind::None;
            sn_tool_set_active(engine_, SN_TOOL_LASSO);
            return;
        case kActInkMode:
            sn_tool_set_active(engine_, SN_TOOL_PEN);
            open_flyout(FlyoutKind::InkMode);
            return;
        case kActSpacer:
            open_flyout_ = FlyoutKind::None;
            sn_tool_set_active(engine_, SN_TOOL_SPACER);
            return;
        case kActRuler:
            open_flyout_ = FlyoutKind::None;
            ruler_.visible = !ruler_.visible;
            if (ruler_.visible) {
                ruler_.center_x = camera_.scroll_x;
                ruler_.center_y = camera_.scroll_y + (viewport_h_ - canvas_top_y()) * 0.45 / camera_.zoom;
            }
            return;
        case kActLaser: {
            open_flyout_ = FlyoutKind::None;
            if (ts.active_tool == SN_TOOL_LASER) {
                SnInkPrefs ip{};
                sn_ink_prefs_get(engine_, &ip);
                ip.laser_spotlight = !ip.laser_spotlight;
                sn_ink_prefs_set(engine_, ip);
                save_settings();
                show_toast(
                    ip.laser_spotlight
                        ? tr(is_vi(), "Laser: Spotlight Mode", "Laser: Chế độ Đèn rọi")
                        : tr(is_vi(), "Laser: Trail Mode", "Laser: Chế độ Vệt sáng"),
                    1500
                );
            } else {
                sn_tool_set_active(engine_, SN_TOOL_LASER);
            }
            return;
        }
        case kActUndo:
            open_flyout_ = FlyoutKind::None;
            action_undo();
            return;
        case kActRedo:
            open_flyout_ = FlyoutKind::None;
            action_redo();
            return;
        case kActPaper:
            open_flyout(FlyoutKind::PaperConfig);
            return;
        case kActBlackboard:
            open_flyout_ = FlyoutKind::None;
            action_toggle_blackboard();
            return;
        case kActPageCounter:
            open_flyout(FlyoutKind::Pages);
            return;
        case kActAddPage:
            open_flyout_ = FlyoutKind::None;
            action_add_page();
            return;
        case kActSidebar:
            open_flyout_ = FlyoutKind::None;
            action_toggle_sidebar();
            return;
        case kActSettings:
            open_flyout(FlyoutKind::Settings);
            return;
        default:
            break;
    }
    open_flyout_ = FlyoutKind::None;
}

void SwiftNoteApp::render_tab_strip(IGpuRenderer& r) {
    tab_strip_hits_.clear();
    if (!has_tab_strip()) {
        tab_strip_rect_ = {};
        return;
    }

    const UiTheme thm = current_ui_theme();
    const bool vi = is_vi();
    const float y = is_floating_pill() ? (kFloatingPillTop + kFloatingPillHeight + 6.0f) : kPureTopBarHeight;
    tab_strip_rect_ = {0.0f, y, viewport_w_, kTabStripHeight};

    r.fill_rect(tab_strip_rect_, thm.grouped_bg);
    r.draw_line(0.0f, tab_strip_rect_.bottom() - 0.5f, viewport_w_, tab_strip_rect_.bottom() - 0.5f, thm.divider, 1.0f, false);

    const float pad_x = 10.0f;
    const float add_w = 26.0f;
    const float avail_w = std::max(120.0f, viewport_w_ - pad_x * 2.0f - add_w - 8.0f);
    const size_t n = tabs_.size();
    const float tab_w = std::clamp(avail_w / static_cast<float>(std::max<size_t>(1, n)) - 4.0f, 96.0f, 200.0f);
    float x = pad_x;

    for (size_t i = 0; i < n; ++i) {
        const RectF rc{x, y + 3.0f, tab_w, kTabStripHeight - 6.0f};
        const bool active = (i == active_tab_idx_);
        const bool hov = rc.contains(hover_sx_, hover_sy_);

        if (active) {
            r.fill_rounded_rect(rc, 7.0f, thm.card_bg);
            r.stroke_rounded_rect(rc, 7.0f, ui_prefs_.high_contrast ? thm.accent : thm.divider, ui_prefs_.high_contrast ? 1.5f : 0.9f);
        } else if (hov) {
            r.fill_rounded_rect(rc, 7.0f, thm.hover_bg);
        }

        // Resolve tab display title + dirty indicator
        std::string title;
        bool dirty = false;
        SnEngine* te = (i == active_tab_idx_) ? engine_ : tabs_[i].engine;
        const std::string& fpath = (i == active_tab_idx_) ? current_file_path_ : tabs_[i].file_path;
        if (!fpath.empty()) {
            const size_t slash = fpath.find_last_of("\\/");
            title = (slash == std::string::npos) ? fpath : fpath.substr(slash + 1);
            const size_t dot = title.find_last_of('.');
            if (dot != std::string::npos && dot > 0) title = title.substr(0, dot);
        } else if (te) {
            char tbuf[96]{};
            sn_doc_get_title(te, tbuf, sizeof(tbuf));
            title = tbuf[0] ? std::string(tbuf) : std::string(tr(vi, "Untitled", "Chưa đặt tên"));
        }
        if (te) {
            SnToolState ts_i{};
            sn_tool_get_state(te, &ts_i);
            dirty = ts_i.dirty;
        }
        if (dirty) {
            title = "• " + title;
        }
        if (title.size() > 22) {
            title.resize(21);
            title += "…";
        }

        const RectF close_rc{rc.right() - 21.0f, rc.y + 3.0f, 18.0f, rc.h - 6.0f};
        const RectF select_rc{rc.x, rc.y, std::max(24.0f, rc.w - 22.0f), rc.h};
        tab_strip_hits_.push_back({close_rc, kHitTabClose, static_cast<int>(i)});
        tab_strip_hits_.push_back({select_rc, kHitTabSelect, static_cast<int>(i)});

        r.draw_text(
            title,
            {rc.x + 9.0f, rc.y, std::max(20.0f, rc.w - 30.0f), rc.h},
            11.2f * ui_font_scale(),
            active ? thm.text_primary : thm.text_secondary,
            active,
            0
        );

        if (close_rc.contains(hover_sx_, hover_sy_)) {
            r.fill_circle(close_rc.x + close_rc.w * 0.5f, close_rc.y + close_rc.h * 0.5f, 8.0f, thm.hover_bg);
        }
        r.draw_icon(ToolbarIcon::Close, {close_rc.x + 4.0f, close_rc.y + 4.0f, 10.0f, 10.0f}, thm.text_secondary, false);
        x += tab_w + 4.0f;
    }

    if (n < kMaxDocumentTabs && x + add_w <= viewport_w_ - 6.0f) {
        const RectF add_rc{x + 2.0f, y + 3.0f, add_w, kTabStripHeight - 6.0f};
        tab_strip_hits_.push_back({add_rc, kHitTabAdd, 0});
        if (add_rc.contains(hover_sx_, hover_sy_)) {
            r.fill_rounded_rect(add_rc, 7.0f, thm.hover_bg);
        }
        r.draw_icon(ToolbarIcon::Plus, {add_rc.x + 6.0f, add_rc.y + 5.0f, 14.0f, 14.0f}, thm.text_primary, false);
    }
}

bool SwiftNoteApp::handle_tab_strip_click(float sx, float sy) {
    for (const auto& h : tab_strip_hits_) {
        if (!h.rect.contains(sx, sy)) continue;
        if (h.kind == kHitTabClose) {
            action_close_tab(static_cast<size_t>(h.arg));
            return true;
        }
        if (h.kind == kHitTabSelect) {
            action_switch_tab(static_cast<size_t>(h.arg));
            return true;
        }
        if (h.kind == kHitTabAdd) {
            action_new_tab();
            return true;
        }
    }
    return false;
}

void SwiftNoteApp::render_focus_ring(IGpuRenderer& r) {
    if (!keyboard_focus_active_) return;
    const UiTheme thm = current_ui_theme();
    RectF target{};
    if (open_flyout_ != FlyoutKind::None && focused_flyout_idx_ >= 0 &&
        static_cast<size_t>(focused_flyout_idx_) < popover_hits_.size()) {
        target = popover_hits_[static_cast<size_t>(focused_flyout_idx_)].rect;
    } else if (focused_toolbar_idx_ >= 0 &&
               static_cast<size_t>(focused_toolbar_idx_) < toolbar_items_.size()) {
        target = toolbar_items_[static_cast<size_t>(focused_toolbar_idx_)].rect;
    } else {
        return;
    }
    const RectF ring{target.x - 2.0f, target.y - 2.0f, target.w + 4.0f, target.h + 4.0f};
    r.stroke_rounded_rect(ring, 9.0f, thm.accent, ui_prefs_.high_contrast ? 3.0f : 2.2f);
}

bool SwiftNoteApp::handle_keyboard_focus_key(uint32_t key, bool shift) {
    constexpr uint32_t kLeft = 0x25;
    constexpr uint32_t kUp = 0x26;
    constexpr uint32_t kRight = 0x27;
    constexpr uint32_t kDown = 0x28;
    constexpr uint32_t kEnter = 0x0D;
    constexpr uint32_t kSpace = 0x20;
    constexpr uint32_t kTab = 0x09;

    const bool in_flyout = (open_flyout_ != FlyoutKind::None && !popover_hits_.empty());
    if (key == kLeft || key == kUp || (key == kTab && shift)) {
        if (in_flyout) {
            const int n = static_cast<int>(popover_hits_.size());
            focused_flyout_idx_ = (focused_flyout_idx_ <= 0) ? (n - 1) : (focused_flyout_idx_ - 1);
        } else if (!toolbar_items_.empty()) {
            const int n = static_cast<int>(toolbar_items_.size());
            focused_toolbar_idx_ = (focused_toolbar_idx_ <= 0) ? (n - 1) : (focused_toolbar_idx_ - 1);
        }
        return true;
    }
    if (key == kRight || key == kDown || (key == kTab && !shift)) {
        if (in_flyout) {
            const int n = static_cast<int>(popover_hits_.size());
            focused_flyout_idx_ = (focused_flyout_idx_ + 1) % n;
        } else if (!toolbar_items_.empty()) {
            const int n = static_cast<int>(toolbar_items_.size());
            focused_toolbar_idx_ = (focused_toolbar_idx_ + 1) % n;
        }
        return true;
    }
    if (key == kEnter || key == kSpace) {
        if (in_flyout && focused_flyout_idx_ >= 0 &&
            static_cast<size_t>(focused_flyout_idx_) < popover_hits_.size()) {
            const RectF rc = popover_hits_[static_cast<size_t>(focused_flyout_idx_)].rect;
            const float cx = rc.x + rc.w * 0.5f;
            const float cy = rc.y + rc.h * 0.5f;
            if (open_flyout_ == FlyoutKind::Settings) {
                (void)handle_settings_modal_click(cx, cy);
            } else {
                (void)handle_flyout_click(cx, cy, false);
            }
            if (open_flyout_ == FlyoutKind::None) focused_flyout_idx_ = -1;
            return true;
        }
        if (focused_toolbar_idx_ >= 0 &&
            static_cast<size_t>(focused_toolbar_idx_) < toolbar_items_.size()) {
            activate_toolbar_action(toolbar_items_[static_cast<size_t>(focused_toolbar_idx_)].action_id, false);
            focused_flyout_idx_ = (open_flyout_ != FlyoutKind::None) ? 0 : -1;
            return true;
        }
    }
    return false;
}

void SwiftNoteApp::render_flyout(IGpuRenderer& r) {
    popover_hits_.clear();
    const bool bb = is_blackboard();
    const bool dark_ui = effective_dark_ui();
    const bool vi = is_vi();
    const UiTheme thm = current_ui_theme();
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);

    const float pop_top = top_chrome_clearance() + 4.0f - (1.0f - flyout_anim_) * 7.0f;

    auto begin_card = [&](RectF rc) {
        rc.x = clamp_f(rc.x, 12.0f, std::max(12.0f, viewport_w_ - rc.w - 12.0f));
        flyout_rect_ = rc;
        r.draw_elevation_shadow(rc, 12.0f, 2, dark_ui);
        r.fill_rounded_rect(rc, 12.0f, thm.card_bg);
        r.stroke_rounded_rect(rc, 12.0f, thm.card_border, 1.0f);
    };

    auto draw_row = [&](RectF rc, std::string_view label, int hit_kind, int hit_arg, bool selected, bool danger = false, std::string_view kbd = "") {
        popover_hits_.push_back({rc, hit_kind, hit_arg});
        if (selected) {
            r.fill_rounded_rect(rc, 7.0f, thm.active_tint);
        } else if (rc.contains(hover_sx_, hover_sy_)) {
            r.fill_rounded_rect(rc, 7.0f, thm.hover_bg);
        }
        const ColorF tc = danger ? thm.danger : (selected ? thm.accent : thm.text_primary);
        r.draw_text(label, {rc.x + 11.0f, rc.y, rc.w - (kbd.empty() ? 22.0f : 92.0f), rc.h}, 12.4f, tc, selected, 0);
        if (!kbd.empty()) {
            r.draw_text(kbd, {rc.right() - 86.0f, rc.y, 76.0f, rc.h}, 11.0f, thm.text_secondary, false, 2);
        }
    };

    if (open_flyout_ == FlyoutKind::RecentNotes) {
        const size_t total_items = library_items_.size();
        const int32_t max_vis = 7;
        const int32_t vis_count = std::min<int32_t>(static_cast<int32_t>(total_items), max_vis);
        const float list_h = (vis_count > 0) ? (static_cast<float>(vis_count) * 38.0f) : 64.0f;
        const float card_w = 408.0f;
        const float card_h = 152.0f + list_h;
        begin_card({pill_left_rect_.x, pop_top, card_w, card_h});

        const float ix = flyout_rect_.x + 12.0f;
        const float iw = flyout_rect_.w - 24.0f;
        float y = flyout_rect_.y + 12.0f;

        // Top Row: Brand title + New / Open / Vault Settings compact pills
        r.draw_text("Swift note", {ix + 2.0f, y, 118.0f, 26.0f}, 14.5f, thm.text_primary, true, 0);
        const RectF btn_vault{ix + iw - 78.0f, y, 78.0f, 26.0f};
        const RectF btn_open{btn_vault.x - 66.0f, y, 60.0f, 26.0f};
        const RectF btn_new{btn_open.x - 66.0f, y, 60.0f, 26.0f};
        popover_hits_.push_back({btn_new, kHitFileNew, 0});
        popover_hits_.push_back({btn_open, kHitFileOpen, 0});
        popover_hits_.push_back({btn_vault, kHitLibOpenVaultSettings, 0});

        r.fill_rounded_rect(btn_new, 7.0f, btn_new.contains(hover_sx_, hover_sy_) ? thm.accent_hover : thm.accent);
        r.draw_text(tr(vi, "+ New", "+ Mới"), btn_new, 11.2f, {1, 1, 1, 1}, true, 1);

        r.fill_rounded_rect(btn_open, 7.0f, btn_open.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.grouped_bg);
        r.stroke_rounded_rect(btn_open, 7.0f, thm.divider, 1.0f);
        r.draw_text(tr(vi, "Open", "Mở"), btn_open, 11.2f, thm.text_primary, true, 1);

        r.fill_rounded_rect(btn_vault, 7.0f, btn_vault.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.grouped_bg);
        r.stroke_rounded_rect(btn_vault, 7.0f, thm.divider, 1.0f);
        r.draw_text(tr(vi, "Vault...", "Kho sổ..."), btn_vault, 11.2f, thm.accent, true, 1);
        y += 34.0f;

        // Live Vietnamese Accent-Insensitive Search Bar
        const RectF search_box{ix, y, iw, 32.0f};
        r.fill_rounded_rect(search_box, 8.0f, thm.grouped_bg);
        r.stroke_rounded_rect(search_box, 8.0f, thm.accent, 1.25f);
        if (library_query_.empty()) {
            r.draw_text(
                tr(vi, "Search notes (accent-insensitive, e.g. \"giai tich\")...", "Tìm sổ không dấu (vd: \"giai tich\")..."),
                {search_box.x + 10.0f, search_box.y, search_box.w - 34.0f, search_box.h},
                11.4f, thm.text_disabled, false, 0
            );
        } else {
            r.draw_text(
                library_query_,
                {search_box.x + 10.0f, search_box.y, search_box.w - 34.0f, search_box.h},
                12.0f, thm.text_primary, false, 0
            );
            const RectF clr_btn{search_box.right() - 26.0f, search_box.y + 4.0f, 22.0f, 24.0f};
            popover_hits_.push_back({clr_btn, kHitLibClearQuery, 0});
            r.draw_icon(ToolbarIcon::Close, {clr_btn.x + 5.0f, clr_btn.y + 6.0f, 12.0f, 12.0f}, thm.text_secondary, false);
        }
        y += 40.0f;

        // 4 Filter Pills (All / Pinned / Encrypted / PDF)
        const char* flabels[4] = {
            tr(vi, "All", "Tất cả"),
            tr(vi, "Pinned", "Đã ghim"),
            tr(vi, "Encrypted", "Mã hóa"),
            "PDF",
        };
        const float fg_gap = 6.0f;
        const float fw = (iw - fg_gap * 3.0f) * 0.25f;
        for (uint32_t fi = 0; fi < 4; ++fi) {
            const RectF frc{ix + static_cast<float>(fi) * (fw + fg_gap), y, fw, 26.0f};
            popover_hits_.push_back({frc, kHitLibFilter, static_cast<int>(fi)});
            const bool active = (library_filter_ == fi);
            if (active) {
                r.fill_rounded_rect(frc, 7.0f, thm.accent);
                r.draw_text(flabels[fi], frc, 11.2f, {1, 1, 1, 1}, true, 1);
            } else {
                r.fill_rounded_rect(frc, 7.0f, frc.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.grouped_bg);
                r.draw_text(flabels[fi], frc, 11.2f, thm.text_secondary, false, 1);
            }
        }
        y += 34.0f;

        // Current Vault directory caption
        char vbuf[512]{};
        sn_vault_get_dir(engine_, vbuf, sizeof(vbuf));
        std::string vshort = vbuf;
        if (vshort.size() > 48) {
            vshort = "..." + vshort.substr(vshort.size() - 45);
        }
        r.draw_text(vshort, {ix + 2.0f, y, iw - 4.0f, 16.0f}, 10.2f, thm.text_secondary, false, 0);
        y += 20.0f;
        r.draw_line(ix, y - 3.0f, ix + iw, y - 3.0f, thm.divider, 1.0f, false);

        if (total_items == 0) {
            r.draw_text(
                library_query_.empty()
                    ? tr(vi, "No notebooks in Vault yet. Save a note here or select OneDrive / Google Drive in Settings.", "Chưa có sổ nào trong Kho. Hãy lưu sổ vào đây hoặc chọn OneDrive / Google Drive trong Cài đặt.")
                    : tr(vi, "No matching notebooks found.", "Không tìm thấy sổ nào khớp từ khóa."),
                {ix + 4.0f, y + 6.0f, iw - 8.0f, 48.0f}, 11.4f, thm.text_secondary, false, 0
            );
        } else {
            const int32_t max_scroll = std::max<int32_t>(0, static_cast<int32_t>(total_items) - max_vis);
            if (library_scroll_idx_ > max_scroll) library_scroll_idx_ = max_scroll;
            if (library_scroll_idx_ < 0) library_scroll_idx_ = 0;

            for (int32_t row = 0; row < vis_count; ++row) {
                const size_t idx = static_cast<size_t>(library_scroll_idx_ + row);
                const auto& item = library_items_[idx];
                const RectF row_rc{ix, y + 2.0f, iw - 30.0f, 34.0f};
                const RectF pin_rc{row_rc.right() + 4.0f, y + 5.0f, 26.0f, 28.0f};
                popover_hits_.push_back({row_rc, kHitLibOpenEntry, static_cast<int>(idx)});
                popover_hits_.push_back({pin_rc, kHitLibTogglePin, static_cast<int>(idx)});

                const bool is_cur = (current_file_path_ == item.path);
                if (is_cur) {
                    r.fill_rounded_rect(row_rc, 7.0f, thm.active_tint);
                } else if (row_rc.contains(hover_sx_, hover_sy_)) {
                    r.fill_rounded_rect(row_rc, 7.0f, thm.hover_bg);
                }

                // Title
                const float badge_space = 96.0f;
                r.draw_text(
                    item.title,
                    {row_rc.x + 8.0f, row_rc.y + 1.0f, row_rc.w - badge_space - 12.0f, 18.0f},
                    12.2f, is_cur ? thm.accent : thm.text_primary, is_cur || item.pinned, 0
                );

                // Subtle metadata subtitle
                char sub[64]{};
                if (item.page_count > 0) {
                    std::snprintf(sub, sizeof(sub), vi ? "%u trang" : "%u pages", item.page_count);
                } else {
                    std::snprintf(sub, sizeof(sub), "%s", item.kind == SN_LIB_DOC_PDF ? "PDF" : "XOPP");
                }
                r.draw_text(
                    sub,
                    {row_rc.x + 8.0f, row_rc.y + 18.0f, row_rc.w - badge_space - 12.0f, 14.0f},
                    10.0f, thm.text_secondary, false, 0
                );

                // Format / E2EE badge pill on right of row
                const RectF badge_rc{row_rc.right() - 62.0f, row_rc.y + 7.0f, 56.0f, 20.0f};
                if (item.encrypted) {
                    r.fill_rounded_rect(badge_rc, 5.0f, {0.12f, 0.56f, 0.34f, dark_ui ? 0.32f : 0.16f});
                    r.draw_text("E2EE", badge_rc, 10.0f, {0.15f, 0.72f, 0.44f, 1.0f}, true, 1);
                } else if (item.kind == SN_LIB_DOC_PDF || item.has_pdf) {
                    r.fill_rounded_rect(badge_rc, 5.0f, {0.86f, 0.24f, 0.24f, dark_ui ? 0.28f : 0.14f});
                    r.draw_text("PDF", badge_rc, 10.0f, {0.90f, 0.30f, 0.30f, 1.0f}, true, 1);
                } else if (item.kind == SN_LIB_DOC_XOPP) {
                    r.fill_rounded_rect(badge_rc, 5.0f, thm.grouped_bg);
                    r.draw_text("XOPP", badge_rc, 10.0f, thm.text_secondary, true, 1);
                } else {
                    r.fill_rounded_rect(badge_rc, 5.0f, thm.grouped_bg);
                    r.draw_text(".swnote", badge_rc, 9.6f, thm.text_secondary, false, 1);
                }

                // Pin button (star)
                if (pin_rc.contains(hover_sx_, hover_sy_)) {
                    r.fill_rounded_rect(pin_rc, 6.0f, thm.hover_bg);
                }
                const ColorF star_col = item.pinned ? ColorF{0.96f, 0.68f, 0.12f, 1.0f} : thm.text_disabled;
                r.draw_text(item.pinned ? "\xE2\x98\x85" : "\xE2\x98\x86", pin_rc, 14.0f, star_col, false, 1);

                y += 38.0f;
            }
        }
    } else if (open_flyout_ == FlyoutKind::MainMenu) {
        const float card_h = bb ? 629.0f : 567.0f;
        begin_card({pill_left_rect_.x + 34.0f, pop_top, 316.0f, card_h});
        float y = flyout_rect_.y + 8.0f;
        const float ix = flyout_rect_.x + 8.0f;
        const float iw = flyout_rect_.w - 16.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "New Note", "Ghi chú mới"), kHitFileNew, 0, false, false, "Ctrl+N"); y += 31.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "New Document Tab", "Mở tab ghi chú mới"), kHitFileNewTab, 0, false, false, "Ctrl+T"); y += 31.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "New Window", "Mở cửa sổ mới"), kHitFileNewWindow, 0, false, false, "Ctrl+Shift+N"); y += 31.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Open .swnote / PDF / XOPP...", "Mở .swnote / PDF / XOPP..."), kHitFileOpen, 0, false, false, "Ctrl+O"); y += 31.0f;
        y += 4.0f;
        r.draw_line(ix + 6.0f, y - 2.0f, ix + iw - 6.0f, y - 2.0f, thm.divider, 1.0f, false);
        y += 4.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Save Swift note (.swnote)", "Lưu Swift note (.swnote)"), kHitFileSaveSwnote, 0, false, false, "Ctrl+S"); y += 31.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Print Document...", "In tài liệu..."), kHitFilePrint, 0, false, false, "Ctrl+P"); y += 31.0f;
        const bool is_enc_doc = sn_doc_is_encrypted(engine_);
        draw_row(
            {ix, y, iw, 30.0f},
            is_enc_doc
                ? tr(vi, "Encryption Active (E2EE Settings)...", "Đang mã hóa E2EE (Cài đặt)...")
                : tr(vi, "Encrypt This Note (E2EE)...", "Mã hóa sổ này (E2EE)..."),
            kHitFileSecurityE2ee, 0, is_enc_doc, false
        );
        y += 31.0f;
        if (bb) {
            draw_row({ix, y, iw, 30.0f}, tr(vi, "Export Clean White PDF...", "Xuất PDF nền trắng..."), kHitFileExportPdfClean, 0, false); y += 31.0f;
            draw_row({ix, y, iw, 30.0f}, tr(vi, "Export Blackboard PDF...", "Xuất PDF bảng đen..."), kHitFileExportPdfBlackboard, 0, false, false, "Ctrl+Shift+E"); y += 31.0f;
            draw_row({ix, y, iw, 30.0f}, tr(vi, "Save Xournal++ (.xopp)...", "Lưu Xournal++ (.xopp)..."), kHitFileSaveXopp, 0, false); y += 31.0f;
            draw_row({ix, y, iw, 30.0f}, tr(vi, "Export Clean White PNG", "Xuất PNG nền trắng"), kHitFileSaveAsClean, 0, false); y += 31.0f;
            draw_row({ix, y, iw, 30.0f}, tr(vi, "Export Blackboard PNG", "Xuất PNG bảng đen"), kHitFileExportBlackboard, 0, false); y += 31.0f;
        } else {
            draw_row({ix, y, iw, 30.0f}, tr(vi, "Export Vector PDF...", "Xuất PDF Vector..."), kHitFileExportPdfClean, 0, false, false, "Ctrl+Shift+E"); y += 31.0f;
            draw_row({ix, y, iw, 30.0f}, tr(vi, "Save Xournal++ (.xopp)...", "Lưu Xournal++ (.xopp)..."), kHitFileSaveXopp, 0, false); y += 31.0f;
            draw_row({ix, y, iw, 30.0f}, tr(vi, "Export Editable PNG...", "Xuất PNG ghi chú..."), kHitFileSaveAsClean, 0, false); y += 31.0f;
        }
        y += 4.0f;
        r.draw_line(ix + 6.0f, y - 2.0f, ix + iw - 6.0f, y - 2.0f, thm.divider, 1.0f, false);
        y += 4.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Import Image from File...", "Chèn ảnh từ tệp..."), kHitFileImportImage, 0, false, false, "Ctrl+Shift+I"); y += 31.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Paste Clipboard Image", "Dán ảnh từ Clipboard"), kHitFilePaste, 0, false, false, "Ctrl+V"); y += 31.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Side-by-Side Split-View", "Chia đôi màn hình (Split-View)"), kHitFileSplitView, 0, split_view_active_, false, "Ctrl+\\"); y += 31.0f;
        draw_row(
            {ix, y, iw, 30.0f},
            audio_recording_
                ? tr(vi, "Stop Lecture Recording", "Dừng ghi âm bài giảng")
                : tr(vi, "Record Lecture Audio", "Ghi âm đồng bộ nét mực"),
            kHitFileAudioRecord, 0, audio_recording_, false, "Ctrl+Shift+R"
        );
        y += 31.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Copy Current PDF Page Text", "Chép văn bản trang PDF hiện tại"), kHitFileCopyPdfText, 0, false, false); y += 31.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Focus Mode", "Chế độ Tập trung"), kHitFileFocus, 0, focus_mode_, false, "Tab"); y += 35.0f;
        r.draw_line(ix + 6.0f, y - 3.0f, ix + iw - 6.0f, y - 3.0f, thm.divider, 1.0f, false);
        y += 4.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Clear Current Page", "Xóa sạch trang hiện tại"), kHitFileClearPage, 0, false, true);
    } else if (open_flyout_ == FlyoutKind::PenConfig) {
        const bool can_remove = (ts.pen_slot_count > 1);
        const size_t saved_cnt = sn_settings_custom_color_count(engine_);
        const float w = 312.0f;
        const float extra_saved = (saved_cnt > 0) ? 46.0f : 0.0f;
        const float extra_rgba = color_picker_expanded_ ? 172.0f : 0.0f;
        const float h = (can_remove ? 380.0f : 342.0f) + extra_saved + extra_rgba;
        begin_card({pill_center_rect_.x, pop_top, w, h});

        SnBrushStyle st{};
        sn_tool_get_pen_slot(engine_, ts.active_pen_slot, &st);

        float y = flyout_rect_.y + 12.0f;
        const float ix = flyout_rect_.x + 14.0f;
        const float iw = flyout_rect_.w - 28.0f;

        // 1. Brush Type — unified segmented track with smooth sliding Apple-blue spring pill!
        r.draw_text(tr(vi, "Brush", "Loại bút"), {ix, y, iw, 16.0f}, 11.2f, thm.text_secondary, true, 0);
        y += 20.0f;
        const RectF btrack{ix, y, iw, 28.0f};
        r.fill_rounded_rect(btrack, 8.0f, thm.segment_bg);
        const float bw = (iw - 4.0f) / 5.0f;
        const float b_slide = clamp_f(seg_anim_[4], 0.0f, 4.0f);
        r.fill_rounded_rect({ix + 2.0f + b_slide * bw, y + 2.0f, bw, 24.0f}, 6.0f, thm.accent);
        const char* names_en[5] = {"Pen", "Pencil", "Callig", "HL Rnd", "HL Sqr"};
        const char* names_vi[5] = {"Bút bi", "Bút chì", "Thư pháp", "Dạ tròn", "Dạ vuông"};
        for (uint32_t k = 0; k < 5; ++k) {
            RectF br{ix + 2.0f + k * bw, y + 2.0f, bw, 24.0f};
            popover_hits_.push_back({br, kHitBrushKind, static_cast<int>(k)});
            const bool sel = (st.kind == k);
            r.draw_text(vi ? names_vi[k] : names_en[k], br, vi ? 10.2f : 11.0f, sel ? ColorF{1, 1, 1, 1} : thm.text_primary, sel, 1);
        }
        y += 38.0f;

        // 2. Stroke Pattern — smooth sliding elevated segment pill!
        r.draw_text(tr(vi, "Line Pattern", "Kiểu nét"), {ix, y, iw, 16.0f}, 11.2f, thm.text_secondary, true, 0);
        y += 20.0f;
        r.fill_rounded_rect({ix, y, iw, 28.0f}, 8.0f, thm.segment_bg);
        const float pw = (iw - 4.0f) / 3.0f;
        const float p_slide = clamp_f(seg_anim_[5], 0.0f, 2.0f);
        const RectF p_pill{ix + 2.0f + p_slide * pw, y + 2.0f, pw, 24.0f};
        r.fill_rounded_rect(p_pill, 6.0f, thm.segment_pill);
        r.stroke_rounded_rect(p_pill, 6.0f, thm.divider, 0.8f);
        const char* pat_en[3] = {"Solid", "Dashed", "Dotted"};
        const char* pat_vi[3] = {"Nét liền", "Nét đứt", "Chấm bi"};
        for (uint32_t p = 0; p < 3; ++p) {
            RectF pr{ix + 2.0f + p * pw, y + 2.0f, pw, 24.0f};
            popover_hits_.push_back({pr, kHitStrokePattern, static_cast<int>(p)});
            const bool sel = (st.pattern == p);
            r.draw_text(vi ? pat_vi[p] : pat_en[p], pr, 11.4f, sel ? thm.accent : thm.text_primary, sel, 1);
        }
        y += 38.0f;

        // 3. Ergonomic Non-Linear Thickness Slider (0.4-8.0px writing / 6-32px highlighter) + 4 Quick Chips!
        char wlbl[64]{};
        if (st.width < 2.0f) {
            std::snprintf(wlbl, sizeof(wlbl), "%s · %.2f px", tr(vi, "Size", "Độ dày"), st.width);
        } else {
            std::snprintf(wlbl, sizeof(wlbl), "%s · %.1f px", tr(vi, "Size", "Độ dày"), st.width);
        }
        r.draw_text(wlbl, {ix, y, 128.0f, 20.0f}, 11.4f, thm.text_primary, true, 0);

        const bool hl = is_highlighter_kind(st.kind);
        const float presets[4] = { hl ? 10.0f : 0.8f, hl ? 14.0f : 1.0f, hl ? 18.0f : 1.2f, hl ? 24.0f : 2.0f };
        const float chip_w = 36.0f;
        const float chip_gap = 4.0f;
        const float chips_x0 = ix + iw - (4.0f * chip_w + 3.0f * chip_gap);
        for (int i = 0; i < 4; ++i) {
            const RectF cr{chips_x0 + i * (chip_w + chip_gap), y, chip_w, 20.0f};
            const int arg_centi = static_cast<int>(std::round(presets[i] * 100.0f));
            popover_hits_.push_back({cr, kHitWidthPreset, arg_centi});
            const bool active_chip = (std::abs(st.width - presets[i]) < 0.06f);
            r.fill_rounded_rect(cr, 6.0f, active_chip ? thm.accent : (cr.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.segment_bg));
            char clbl[16]{};
            if (hl) std::snprintf(clbl, sizeof(clbl), "%.0f", presets[i]);
            else    std::snprintf(clbl, sizeof(clbl), "%.1f", presets[i]);
            r.draw_text(clbl, cr, 10.4f, active_chip ? ColorF{1, 1, 1, 1} : thm.text_primary, active_chip, 1);
        }
        y += 24.0f;

        width_slider_rect_ = {ix, y, iw, 22.0f};
        r.fill_rounded_rect({ix, y + 9.0f, iw, 4.0f}, 2.0f, thm.divider);
        const float wt = width_to_slider_t(st.width, st.kind);
        r.fill_rounded_rect({ix, y + 9.0f, iw * wt, 4.0f}, 2.0f, thm.accent);
        r.fill_circle(ix + iw * wt, y + 11.0f, 8.0f, {1, 1, 1, 1});
        r.stroke_circle(ix + iw * wt, y + 11.0f, 8.0f, thm.accent, 2.0f);
        y += 28.0f;

        // 4. Pressure slider
        char plbl[64]{};
        std::snprintf(plbl, sizeof(plbl), "%s  ·  %d%%",
            tr(vi, "Pressure Sensitivity", "Độ nhạy lực nhấn"),
            static_cast<int>(std::round(st.pressure_sensitivity * 100.0f)));
        r.draw_text(plbl, {ix, y, iw, 18.0f}, 11.6f, thm.text_primary, false, 0);
        y += 20.0f;
        pressure_slider_rect_ = {ix, y, iw, 22.0f};
        r.fill_rounded_rect({ix, y + 9.0f, iw, 4.0f}, 2.0f, thm.divider);
        const float pt = clamp_f(st.pressure_sensitivity, 0.0f, 1.0f);
        r.fill_rounded_rect({ix, y + 9.0f, iw * pt, 4.0f}, 2.0f, thm.accent);
        r.fill_circle(ix + iw * pt, y + 11.0f, 8.0f, {1, 1, 1, 1});
        r.stroke_circle(ix + iw * pt, y + 11.0f, 8.0f, thm.accent, 2.0f);
        y += 30.0f;

        // 5. Color Header + Custom RGBA Toggle Pill (Single-Source Hit-List — 0.0px drift!)
        r.draw_text(tr(vi, "Color", "Màu sắc"), {ix, y, 80.0f, 22.0f}, 11.2f, thm.text_secondary, true, 0);
        const RectF cust_btn{ix + iw - 122.0f, y - 2.0f, 122.0f, 24.0f};
        popover_hits_.push_back({cust_btn, kHitColorCustomToggle, 0});
        r.fill_rounded_rect(cust_btn, 12.0f, color_picker_expanded_ ? thm.active_tint : thm.segment_bg);
        r.draw_icon(ToolbarIcon::Color, {cust_btn.x + 8.0f, cust_btn.y + 5.0f, 14.0f, 14.0f},
            color_picker_expanded_ ? thm.accent : thm.text_secondary, color_picker_expanded_);
        r.draw_text(tr(vi, "Custom RGBA", "Tùy chọn màu"), {cust_btn.x + 25.0f, cust_btn.y, cust_btn.w - 30.0f, cust_btn.h},
            10.8f, color_picker_expanded_ ? thm.accent : thm.text_primary, true, 0);
        y += 26.0f;

        // 12 Crisp Color Swatches (exact RectF pushed into popover_hits_!)
        const float sw = iw / 6.0f;
        for (int i = 0; i < 12; ++i) {
            const int row = i / 6;
            const int col = i % 6;
            const float cx = ix + col * sw + sw * 0.5f;
            const float cy = y + row * 34.0f + 14.0f;
            popover_hits_.push_back({{cx - 15.0f, cy - 15.0f, 30.0f, 30.0f}, kHitColorPreset, i});
            ColorF c = ColorF::from_sn(kQuickPalette[i]);
            c.a = 1.0f;
            r.fill_circle(cx, cy, 11.5f, c);
            if (kQuickPalette[i].r == st.color.r && kQuickPalette[i].g == st.color.g && kQuickPalette[i].b == st.color.b) {
                r.stroke_circle(cx, cy, 14.2f, thm.accent, 2.0f);
            } else {
                r.stroke_circle(cx, cy, 11.5f, thm.divider, 1.0f);
            }
        }
        y += 74.0f;

        // 5a. Saved Custom Colors row (shared with Text Color Picker & persisted in settings.json!)
        if (saved_cnt > 0) {
            r.draw_text(
                tr(vi, "Saved Colors (right-click to remove)", "Màu đã lưu (chuột phải để xóa)"),
                {ix, y, iw, 15.0f}, 10.2f, thm.text_secondary, false, 0
            );
            y += 17.0f;
            const size_t shown = std::min<size_t>(saved_cnt, SN_MAX_CUSTOM_COLORS);
            for (size_t i = 0; i < shown; ++i) {
                SnColor sc{};
                if (!sn_settings_get_custom_color(engine_, i, &sc)) continue;
                const float cx = ix + static_cast<float>(i) * sw + sw * 0.5f;
                const float cy = y + 12.0f;
                popover_hits_.push_back({{cx - 15.0f, cy - 15.0f, 30.0f, 30.0f}, kHitSavedColor, static_cast<int>(i)});
                // Subtle checker backing when alpha < 255
                if (sc.a < 250) {
                    r.fill_circle(cx, cy, 11.5f, thm.segment_bg);
                }
                r.fill_circle(cx, cy, 11.5f, ColorF::from_sn(sc));
                if (sc.r == st.color.r && sc.g == st.color.g && sc.b == st.color.b && sc.a == st.color.a) {
                    r.stroke_circle(cx, cy, 14.2f, thm.accent, 2.0f);
                } else {
                    r.stroke_circle(cx, cy, 11.5f, thm.divider, 1.0f);
                }
            }
            y += 29.0f;
        }

        // 5b. Expandable Custom RGBA Color Picker (GPU HSV 2D Square + Hue + Alpha + Hex Readout + Save!)
        if (color_picker_expanded_) {
            sv_box_rect_ = {ix, y, iw, 94.0f};
            r.draw_sv_gradient(sv_box_rect_, hsv_h_);
            r.stroke_rounded_rect(sv_box_rect_, 6.0f, thm.divider, 1.0f);
            const float sv_x = sv_box_rect_.x + hsv_s_ * sv_box_rect_.w;
            const float sv_y = sv_box_rect_.y + (1.0f - hsv_v_) * sv_box_rect_.h;
            r.stroke_circle(sv_x, sv_y, 7.0f, {0, 0, 0, 0.45f}, 2.4f);
            r.stroke_circle(sv_x, sv_y, 6.0f, {1, 1, 1, 1}, 2.0f);
            y += 102.0f;

            hue_bar_rect_ = {ix, y, iw, 14.0f};
            r.draw_hue_bar(hue_bar_rect_);
            r.stroke_rounded_rect(hue_bar_rect_, 7.0f, thm.divider, 0.8f);
            const float hx = hue_bar_rect_.x + clamp_f(hsv_h_ / 360.0f, 0.0f, 1.0f) * hue_bar_rect_.w;
            r.fill_circle(hx, hue_bar_rect_.y + 7.0f, 7.5f, {1, 1, 1, 1});
            r.stroke_circle(hx, hue_bar_rect_.y + 7.0f, 7.5f, thm.card_border, 1.8f);
            y += 22.0f;

            alpha_bar_rect_ = {ix, y, iw, 14.0f};
            const SnColor rgb_only = hsv_to_sn(hsv_h_, hsv_s_, hsv_v_, 1.0f);
            r.draw_alpha_bar(alpha_bar_rect_, ColorF::from_sn(rgb_only));
            r.stroke_rounded_rect(alpha_bar_rect_, 7.0f, thm.divider, 0.8f);
            const float ax = alpha_bar_rect_.x + clamp_f(hsv_a_, 0.0f, 1.0f) * alpha_bar_rect_.w;
            r.fill_circle(ax, alpha_bar_rect_.y + 7.0f, 7.5f, {1, 1, 1, 1});
            r.stroke_circle(ax, alpha_bar_rect_.y + 7.0f, 7.5f, thm.card_border, 1.8f);
            y += 22.0f;

            // Live swatch preview + #RRGGBB · Alpha XX% + "+ Save" pill button!
            r.fill_rounded_rect({ix, y + 1.0f, 22.0f, 20.0f}, 5.0f, ColorF::from_sn(st.color));
            r.stroke_rounded_rect({ix, y + 1.0f, 22.0f, 20.0f}, 5.0f, thm.divider, 1.0f);
            char hex_buf[64]{};
            std::snprintf(hex_buf, sizeof(hex_buf), "#%02X%02X%02X · %d%%",
                st.color.r, st.color.g, st.color.b,
                static_cast<int>(std::round(st.color.a * 100.0f / 255.0f)));
            const float save_w = 68.0f;
            r.draw_text(hex_buf, {ix + 28.0f, y, iw - 28.0f - save_w - 6.0f, 22.0f}, 11.0f, thm.text_secondary, true, 0);

            const RectF save_btn{ix + iw - save_w, y, save_w, 22.0f};
            popover_hits_.push_back({save_btn, kHitSaveCustomColor, 0});
            const bool save_hov = save_btn.contains(hover_sx_, hover_sy_);
            r.fill_rounded_rect(save_btn, 11.0f, save_hov ? thm.accent_hover : thm.accent);
            r.draw_text(tr(vi, "+ Save", "+ Lưu"), save_btn, 10.6f, {1, 1, 1, 1}, true, 1);
            y += 26.0f;
        } else {
            sv_box_rect_ = {};
            hue_bar_rect_ = {};
            alpha_bar_rect_ = {};
        }

        // 6. Remove Pen Slot footer button
        if (can_remove) {
            r.draw_line(ix, y, ix + iw, y, thm.divider, 1.0f, false);
            y += 8.0f;
            const RectF rm_rc{ix, y, iw, 28.0f};
            popover_hits_.push_back({rm_rc, kHitRemovePenSlot, 0});
            if (rm_rc.contains(hover_sx_, hover_sy_)) {
                r.fill_rounded_rect(rm_rc, 7.0f, {thm.danger.r, thm.danger.g, thm.danger.b, 0.14f});
            }
            r.draw_text(tr(vi, "Remove This Pen Slot", "Xóa khe bút này"), rm_rc, 12.0f, thm.danger, true, 1);
        }
    } else if (open_flyout_ == FlyoutKind::PaperConfig) {
        // Complete STEM & Study Paper Template Popover (7 Templates + Custom Spacing Slider + Apply All)
        begin_card({pill_right_rect_.x - 16.0f, pop_top, 314.0f, 342.0f});
        float y = flyout_rect_.y + 12.0f;
        const float ix = flyout_rect_.x + 14.0f;
        const float iw = flyout_rect_.w - 28.0f;
        r.draw_text(tr(vi, "Paper Template", "Mẫu giấy học tập"), {ix, y, iw, 18.0f}, 12.0f, thm.text_secondary, true, 0);
        y += 24.0f;

        const double mid_cy = camera_.scroll_y + (viewport_h_ - canvas_top_y()) * 0.35 / camera_.zoom;
        const int32_t cur_p = std::max<int32_t>(0, sn_doc_page_index_at_y(engine_, mid_cy));
        SnPageInfo pi{};
        sn_doc_get_page_info(engine_, static_cast<size_t>(cur_p), &pi);
        if (pi.template_kind != SN_PAPER_BLANK && pi.template_spacing >= 12.0) {
            paper_spacing_px_ = pi.template_spacing;
        }

        struct PaperCard { uint32_t kind; const char* en; const char* vn; };
        const PaperCard cards[7] = {
            {SN_PAPER_GRID,      "Math Grid", "Ô ly Toán"},
            {SN_PAPER_RULED,     "Ruled",     "Kẻ ngang"},
            {SN_PAPER_DOTTED,    "Dotted",    "Chấm bi"},
            {SN_PAPER_CORNELL,   "Cornell",   "Cornell"},
            {SN_PAPER_ISOMETRIC, "Isometric", "3D Iso"},
            {SN_PAPER_MUSIC,     "Music",     "Khuông nhạc"},
            {SN_PAPER_BLANK,     "Blank",     "Giấy trắng"},
        };
        const float gap = 8.0f;
        const float cw = (iw - gap * 2.0f) / 3.0f;
        const float ch = 64.0f;
        for (int i = 0; i < 7; ++i) {
            const int row = i / 3;
            const int col = i % 3;
            const float w_card = (i == 6) ? iw : cw;
            const float h_card = (i == 6) ? 32.0f : ch;
            const RectF cr{ix + col * (cw + gap), y + row * (ch + gap), w_card, h_card};
            popover_hits_.push_back({cr, kHitPaperTemplate, static_cast<int>(cards[i].kind)});
            const bool sel = (pi.template_kind == cards[i].kind);
            r.fill_rounded_rect(cr, 8.0f, sel ? thm.active_tint : thm.grouped_bg);
            r.stroke_rounded_rect(cr, 8.0f, sel ? thm.accent : thm.divider, sel ? 1.8f : 1.0f);

            if (i == 6) {
                r.draw_text(vi ? cards[i].vn : cards[i].en, cr, 11.8f, sel ? thm.accent : thm.text_primary, sel, 1);
                continue;
            }

            // Miniature visual paper preview box
            const RectF pv{cr.x + 8.0f, cr.y + 6.0f, cr.w - 16.0f, 34.0f};
            r.fill_rounded_rect(pv, 4.0f, bb ? ColorF::from_rgba8(0x16, 0x18, 0x1D, 255) : ColorF{1, 1, 1, 1});
            r.stroke_rounded_rect(pv, 4.0f, thm.divider, 0.8f);
            const ColorF line_c = bb ? ColorF{1, 1, 1, 0.16f} : ColorF{0.70f, 0.76f, 0.85f, 0.80f};
            if (cards[i].kind == SN_PAPER_GRID) {
                for (float gx = pv.x + 11.0f; gx < pv.right() - 3.0f; gx += 11.0f) r.draw_line(gx, pv.y + 2, gx, pv.bottom() - 2, line_c, 0.7f);
                for (float gy = pv.y + 11.0f; gy < pv.bottom() - 3.0f; gy += 11.0f) r.draw_line(pv.x + 2, gy, pv.right() - 2, gy, line_c, 0.7f);
            } else if (cards[i].kind == SN_PAPER_RULED) {
                for (float gy = pv.y + 8.0f; gy < pv.bottom() - 3.0f; gy += 7.5f) r.draw_line(pv.x + 4, gy, pv.right() - 4, gy, line_c, 0.8f);
            } else if (cards[i].kind == SN_PAPER_DOTTED) {
                for (float gx = pv.x + 9.0f; gx < pv.right() - 3.0f; gx += 10.0f) {
                    for (float gy = pv.y + 8.0f; gy < pv.bottom() - 3.0f; gy += 8.5f) {
                        r.fill_circle(gx, gy, 1.0f, line_c);
                    }
                }
            } else if (cards[i].kind == SN_PAPER_CORNELL) {
                const ColorF acc{0.92f, 0.38f, 0.42f, 0.65f};
                r.draw_line(pv.x + 2, pv.y + 7, pv.right() - 2, pv.y + 7, acc, 0.9f);
                r.draw_line(pv.x + 2, pv.bottom() - 7, pv.right() - 2, pv.bottom() - 7, acc, 0.9f);
                r.draw_line(pv.x + pv.w * 0.30f, pv.y + 7, pv.x + pv.w * 0.30f, pv.bottom() - 7, acc, 0.9f);
                for (float gy = pv.y + 13.0f; gy < pv.bottom() - 8.0f; gy += 6.0f) {
                    r.draw_line(pv.x + pv.w * 0.32f, gy, pv.right() - 3, gy, line_c, 0.7f);
                }
            } else if (cards[i].kind == SN_PAPER_ISOMETRIC) {
                r.push_clip(pv);
                for (float gx = pv.x + 10.0f; gx < pv.right(); gx += 11.0f) r.draw_line(gx, pv.y, gx, pv.bottom(), line_c, 0.65f);
                for (float gy = pv.y - 24.0f; gy <= pv.bottom() + 24.0f; gy += 12.0f) {
                    r.draw_line(pv.x, gy, pv.right(), gy + pv.w * 0.577f, line_c, 0.65f);
                    r.draw_line(pv.x, gy, pv.right(), gy - pv.w * 0.577f, line_c, 0.65f);
                }
                r.pop_clip();
            } else if (cards[i].kind == SN_PAPER_MUSIC) {
                for (int s = 0; s < 2; ++s) {
                    const float sy0 = pv.y + 5.0f + static_cast<float>(s) * 15.0f;
                    for (int k = 0; k < 5; ++k) {
                        r.draw_line(pv.x + 4, sy0 + k * 2.4f, pv.right() - 4, sy0 + k * 2.4f, line_c, 0.65f);
                    }
                }
            }
            r.draw_text(vi ? cards[i].vn : cards[i].en, {cr.x, cr.bottom() - 22.0f, cr.w, 19.0f}, 11.0f, sel ? thm.accent : thm.text_primary, sel, 1);
        }
        y += ch * 2.0f + gap * 2.0f + 32.0f + 12.0f;

        // Line / Grid Spacing Slider (18..56 px)
        char sp_lbl[48]{};
        std::snprintf(sp_lbl, sizeof(sp_lbl), "%d px", static_cast<int>(std::round(paper_spacing_px_)));
        r.draw_text(tr(vi, "Line / Grid Spacing", "Khoảng cách dòng / ô ly"), {ix, y, iw - 56.0f, 16.0f}, 11.2f, thm.text_secondary, false, 0);
        r.draw_text(sp_lbl, {ix + iw - 54.0f, y, 54.0f, 16.0f}, 11.4f, thm.accent, true, 2);
        y += 20.0f;
        paper_spacing_slider_rect_ = {ix + 6.0f, y, iw - 12.0f, 20.0f};
        const float sp_t = clamp_f(static_cast<float>((paper_spacing_px_ - 18.0) / 38.0), 0.0f, 1.0f);
        const float sp_mid = paper_spacing_slider_rect_.y + 10.0f;
        r.fill_rounded_rect({paper_spacing_slider_rect_.x, sp_mid - 2.5f, paper_spacing_slider_rect_.w, 5.0f}, 2.5f, thm.divider);
        r.fill_rounded_rect({paper_spacing_slider_rect_.x, sp_mid - 2.5f, paper_spacing_slider_rect_.w * sp_t, 5.0f}, 2.5f, thm.accent);
        const float sp_kx = paper_spacing_slider_rect_.x + paper_spacing_slider_rect_.w * sp_t;
        r.fill_circle(sp_kx, sp_mid, 7.5f, {1, 1, 1, 1});
        r.stroke_circle(sp_kx, sp_mid, 7.5f, thm.accent, 1.6f);
        y += 26.0f;

        r.draw_line(ix, y - 4.0f, ix + iw, y - 4.0f, thm.divider, 0.8f, false);
        const RectF tog_rc{ix, y, iw, 30.0f};
        popover_hits_.push_back({tog_rc, kHitPaperApplyAllToggle, 0});
        r.draw_text(tr(vi, "Apply to all pages", "Áp dụng cho tất cả trang"), {ix, y, iw - 52.0f, 30.0f}, 12.2f, thm.text_primary, false, 0);
        r.draw_toggle_switch({ix + iw - 42.0f, y + 3.0f, 40.0f, 23.0f}, switch_anim_[5], dark_ui);
    } else if (open_flyout_ == FlyoutKind::InkMode) {
        begin_card({pill_center_rect_.right() - 196.0f, pop_top, 250.0f, 114.0f});
        float y = flyout_rect_.y + 8.0f;
        const float ix = flyout_rect_.x + 8.0f;
        const float iw = flyout_rect_.w - 16.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Freehand (+ Hold-to-Shape)", "Vẽ tự do (+ Giữ nhận diện hình)"), kHitInkMode, SN_INK_MODE_FREEHAND, ts.ink_mode == SN_INK_MODE_FREEHAND); y += 32.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Straight Line", "Vẽ đoạn thẳng"), kHitInkMode, SN_INK_MODE_STRAIGHT_LINE, ts.ink_mode == SN_INK_MODE_STRAIGHT_LINE); y += 32.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Instant Ink-to-Shape", "Tự động nắn hình học"), kHitInkMode, SN_INK_MODE_INK_TO_SHAPE, ts.ink_mode == SN_INK_MODE_INK_TO_SHAPE);
    } else if (open_flyout_ == FlyoutKind::SelectMode) {
        begin_card({pill_center_rect_.right() - 220.0f, pop_top, 290.0f, 128.0f});
        float y = flyout_rect_.y + 8.0f;
        const float ix = flyout_rect_.x + 8.0f;
        const float iw = flyout_rect_.w - 16.0f;
        draw_row({ix, y, iw, 32.0f}, tr(vi, "Square Select", "Chọn khung vuông"), kHitSelectModeSquare, 0, !select_mode_is_lasso_, false, "S");
        y += 34.0f;
        draw_row({ix, y, iw, 32.0f}, tr(vi, "Freehand Lasso", "Chọn khoanh tự do (Lasso)"), kHitSelectModeLasso, 0, select_mode_is_lasso_, false, "L");
        y += 38.0f;
        r.draw_line(ix + 6.0f, y - 3.0f, ix + iw - 6.0f, y - 3.0f, thm.divider, 1.0f, false);
        const RectF mrc{ix, y + 2.0f, iw, 32.0f};
        popover_hits_.push_back({mrc, kHitSelectMultiToggle, 0});
        r.draw_text(tr(vi, "Additive Multi-Select (+ Add)", "Chọn gộp nhiều đối tượng"), {mrc.x + 10.0f, mrc.y, mrc.w - 58.0f, mrc.h}, 12.0f, thm.text_primary, false, 0);
        r.draw_toggle_switch({mrc.right() - 44.0f, mrc.y + 4.5f, 40.0f, 23.0f}, multi_select_additive_mode_ ? 1.0f : 0.0f, dark_ui);
    } else if (open_flyout_ == FlyoutKind::ShapePicker) {
        begin_card({pill_center_rect_.right() - 220.0f, pop_top, 316.0f, 306.0f});
        float y = flyout_rect_.y + 12.0f;
        const float ix = flyout_rect_.x + 12.0f;
        const float iw = flyout_rect_.w - 24.0f;

        // Top merged Text Box (T) action card!
        const RectF trc{ix, y, iw, 38.0f};
        popover_hits_.push_back({trc, kHitInsertText, 0});
        const bool text_act = (ts.active_tool == SN_TOOL_TEXT);
        const bool text_hov = trc.contains(hover_sx_, hover_sy_);
        r.fill_rounded_rect(trc, 9.0f, text_act ? thm.active_tint : (text_hov ? thm.hover_bg : thm.grouped_bg));
        r.stroke_rounded_rect(trc, 9.0f, text_act ? thm.accent : thm.divider, text_act ? 1.5f : 0.9f);
        r.draw_icon(ToolbarIcon::Text, {trc.x + 11.0f, trc.y + 10.0f, 18.0f, 18.0f}, text_act ? thm.accent : thm.text_primary, text_act);
        r.draw_text(tr(vi, "Text Box", "Hộp văn bản"), {trc.x + 36.0f, trc.y, trc.w - 78.0f, trc.h}, 12.8f, text_act ? thm.accent : thm.text_primary, true, 0);
        r.draw_text("T", {trc.right() - 32.0f, trc.y, 22.0f, trc.h}, 11.2f, thm.text_secondary, true, 2);
        y += 46.0f;
        r.draw_line(ix + 2.0f, y, ix + iw - 2.0f, y, thm.divider, 1.0f, false);
        y += 10.0f;

        r.draw_text(tr(vi, "STEM & 3D Shapes (G)", "Hình học STEM & 3D (G)"), {ix + 2.0f, y, iw, 18.0f}, 12.0f, thm.text_secondary, true, 0);
        y += 24.0f;

        constexpr uint32_t kShapeKinds[14] = {
            SN_SHAPE_LINE,
            SN_SHAPE_ARROW,
            SN_SHAPE_DOUBLE_ARROW,
            SN_SHAPE_RECTANGLE,
            SN_SHAPE_ELLIPSE,
            SN_SHAPE_TRIANGLE_ISO,
            SN_SHAPE_TRIANGLE_RIGHT,
            SN_SHAPE_DIAMOND,
            SN_SHAPE_PARALLELOGRAM,
            SN_SHAPE_PENTAGON,
            SN_SHAPE_HEXAGON,
            SN_SHAPE_AXES_2D,
            SN_SHAPE_CUBE_3D,
            SN_SHAPE_PYRAMID_3D,
        };

        const float gap = 6.0f;
        const float cw = (iw - gap * 3.0f) / 4.0f;
        const float ch = 44.0f;
        for (int i = 0; i < 14; ++i) {
            const int row = i / 4;
            const int col = i % 4;
            const RectF cr{ix + col * (cw + gap), y + row * (ch + gap), cw, ch};
            popover_hits_.push_back({cr, kHitShapeKind, static_cast<int>(kShapeKinds[i])});
            const bool sel = (active_shape_kind_ == kShapeKinds[i]);
            const bool hov = cr.contains(hover_sx_, hover_sy_);
            r.fill_rounded_rect(cr, 8.0f, sel ? thm.active_tint : (hov ? thm.hover_bg : thm.grouped_bg));
            r.stroke_rounded_rect(cr, 8.0f, sel ? thm.accent : thm.divider, sel ? 1.6f : 0.8f);
            r.draw_shape_glyph(kShapeKinds[i], {cr.x + 12.0f, cr.y + 6.0f, cr.w - 24.0f, cr.h - 12.0f}, sel ? thm.accent : thm.text_primary);
        }
    } else if (open_flyout_ == FlyoutKind::EraserConfig) {
        begin_card({pill_center_rect_.right() - 220.0f, pop_top, 268.0f, 232.0f});
        float y = flyout_rect_.y + 8.0f;
        const float ix = flyout_rect_.x + 8.0f;
        const float iw = flyout_rect_.w - 16.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Segment Eraser (Small)", "Tẩy đoạn nhỏ"), kHitEraserMode, SN_ERASER_SEGMENT_SMALL, ts.eraser_mode == SN_ERASER_SEGMENT_SMALL); y += 32.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Segment Eraser (Medium)", "Tẩy đoạn vừa"), kHitEraserMode, SN_ERASER_SEGMENT_MEDIUM, ts.eraser_mode == SN_ERASER_SEGMENT_MEDIUM); y += 32.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Segment Eraser (Large)", "Tẩy đoạn lớn"), kHitEraserMode, SN_ERASER_SEGMENT_LARGE, ts.eraser_mode == SN_ERASER_SEGMENT_LARGE); y += 32.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "Whole Stroke Eraser", "Tẩy nguyên nét"), kHitEraserMode, SN_ERASER_WHOLE_STROKE, ts.eraser_mode == SN_ERASER_WHOLE_STROKE); y += 38.0f;
        r.draw_line(ix + 6.0f, y - 3.0f, ix + iw - 6.0f, y - 3.0f, thm.divider, 1.0f, false);
        const RectF po{ix, y + 3.0f, iw, 32.0f};
        popover_hits_.push_back({po, kHitEraserPencilOnlyToggle, 0});
        r.draw_text(tr(vi, "Erase Pencil strokes only", "Chỉ tẩy nét bút chì"), {po.x + 10.0f, po.y, po.w - 58.0f, po.h}, 12.0f, thm.text_primary, false, 0);
        r.draw_toggle_switch({po.right() - 44.0f, po.y + 4.5f, 40.0f, 23.0f}, switch_anim_[7], dark_ui);
        y += 36.0f;
        const RectF btp{ix, y + 3.0f, iw, 32.0f};
        popover_hits_.push_back({btp, kHitBackToPenToggle, 0});
        r.draw_text(tr(vi, "Back to pen after erase", "Tự quay lại bút sau khi tẩy"), {btp.x + 10.0f, btp.y, btp.w - 58.0f, btp.h}, 12.0f, thm.text_primary, false, 0);
        r.draw_toggle_switch({btp.right() - 44.0f, btp.y + 4.5f, 40.0f, 23.0f}, switch_anim_[3], dark_ui);
    } else if (open_flyout_ == FlyoutKind::Pages) {
        const size_t n = sn_doc_page_count(engine_);
        const size_t vis_rows = std::min<size_t>(n, 7);
        const float list_h = static_cast<float>(vis_rows) * 32.0f;
        const float card_w = 258.0f;
        const float card_h = 48.0f + list_h + 76.0f;
        begin_card({pill_right_rect_.right() - card_w, pop_top, card_w, card_h});
        float y = flyout_rect_.y + 10.0f;
        const float ix = flyout_rect_.x + 10.0f;
        const float iw = flyout_rect_.w - 20.0f;
        const double mid_cy = camera_.scroll_y + (viewport_h_ - canvas_top_y()) * 0.35 / camera_.zoom;
        const int32_t cur = std::clamp<int32_t>(sn_doc_page_index_at_y(engine_, mid_cy), 0, static_cast<int32_t>(std::max<size_t>(1, n) - 1));

        // 1. Direct "Go to page" number input box + Go button (type digits + Enter immediately!)
        const RectF go_btn{ix + iw - 48.0f, y, 48.0f, 30.0f};
        const RectF input_rc{ix, y, iw - 54.0f, 30.0f};
        r.fill_rounded_rect(input_rc, 7.0f, thm.segment_bg);
        r.stroke_rounded_rect(input_rc, 7.0f, thm.accent, 1.2f);
        if (page_jump_input_.empty()) {
            char ph[64]{};
            std::snprintf(ph, sizeof(ph), tr(vi, "Go to page (1–%zu)...", "Đến trang (1–%zu)..."), std::max<size_t>(1, n));
            r.draw_text(ph, {input_rc.x + 9.0f, input_rc.y, input_rc.w - 14.0f, input_rc.h}, 11.4f, thm.text_secondary, false, 0);
        } else {
            const std::string shown = page_jump_input_ + "|";
            r.draw_text(shown, {input_rc.x + 9.0f, input_rc.y, input_rc.w - 14.0f, input_rc.h}, 12.2f, thm.text_primary, true, 0);
        }
        popover_hits_.push_back({go_btn, kHitPageJumpSubmit, 0});
        const bool go_hov = go_btn.contains(hover_sx_, hover_sy_);
        r.fill_rounded_rect(go_btn, 7.0f, go_hov ? thm.accent_hover : thm.accent);
        r.draw_text(tr(vi, "Go", "Đi"), go_btn, 11.8f, {1, 1, 1, 1}, true, 1);
        y += 38.0f;

        // 2. Smart windowed quick-jump list (centered on current page, wheel-scrollable!)
        const int32_t max_start = std::max<int32_t>(0, static_cast<int32_t>(n) - static_cast<int32_t>(vis_rows));
        pages_flyout_scroll_ = std::clamp<int32_t>(pages_flyout_scroll_, 0, max_start);
        const size_t start_i = static_cast<size_t>(pages_flyout_scroll_);
        for (size_t k = 0; k < vis_rows && (start_i + k) < n; ++k) {
            const size_t i = start_i + k;
            char lbl[64]{};
            SnPageInfo pi{};
            sn_doc_get_page_info(engine_, i, &pi);
            std::snprintf(lbl, sizeof(lbl), tr(vi, "Page %zu  (%zu strokes)", "Trang %zu  (%zu nét)"), i + 1, pi.stroke_count);
            draw_row({ix, y, iw, 30.0f}, lbl, kHitPageJump, static_cast<int>(i), static_cast<int32_t>(i) == cur);
            y += 32.0f;
        }
        r.draw_line(ix + 4.0f, y + 2.0f, ix + iw - 4.0f, y + 2.0f, thm.divider, 1.0f, false);
        y += 6.0f;

        char ins_lbl[64]{};
        std::snprintf(ins_lbl, sizeof(ins_lbl), tr(vi, "+ Insert Page After %d", "+ Chèn trang sau %d"), cur + 1);
        draw_row({ix, y, iw, 30.0f}, ins_lbl, kHitPageInsertHere, cur, false);
        y += 31.0f;
        draw_row({ix, y, iw, 30.0f}, tr(vi, "+ Add Page at End", "+ Thêm trang cuối"), kHitPageAdd, 0, false);
    }
}

bool SwiftNoteApp::handle_flyout_click(float sx, float sy, bool right_click) {
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);

    // Interactive Paper Spacing slider inside PaperConfig
    if (!right_click && open_flyout_ == FlyoutKind::PaperConfig && paper_spacing_slider_rect_.contains(sx, sy)) {
        dragging_paper_spacing_slider_ = true;
        return handle_flyout_drag(sx, sy);
    }

    // Interactive sliders & HSV color picker inside PenConfig
    if (!right_click && open_flyout_ == FlyoutKind::PenConfig) {
        if (width_slider_rect_.contains(sx, sy)) {
            dragging_width_slider_ = true;
            return handle_flyout_drag(sx, sy);
        }
        if (pressure_slider_rect_.contains(sx, sy)) {
            dragging_pressure_slider_ = true;
            return handle_flyout_drag(sx, sy);
        }
        if (color_picker_expanded_) {
            if (sv_box_rect_.contains(sx, sy)) {
                dragging_sv_box_ = true;
                return handle_flyout_drag(sx, sy);
            }
            if (hue_bar_rect_.contains(sx, sy)) {
                dragging_hue_bar_ = true;
                return handle_flyout_drag(sx, sy);
            }
            if (alpha_bar_rect_.contains(sx, sy)) {
                dragging_alpha_bar_ = true;
                return handle_flyout_drag(sx, sy);
            }
        }
    }

    // Single-source hit-test across all rendered controls — ZERO coordinate mismatch possible!
    for (const auto& h : popover_hits_) {
        if (!h.rect.contains(sx, sy)) continue;
        switch (h.kind) {
        case kHitFileNew:
            open_flyout_ = FlyoutKind::None;
            action_new_note();
            return true;
        case kHitFileNewTab:
            open_flyout_ = FlyoutKind::None;
            action_new_tab();
            return true;
        case kHitFileNewWindow:
            open_flyout_ = FlyoutKind::None;
            action_new_window();
            return true;
        case kHitFilePrint:
            open_flyout_ = FlyoutKind::None;
            action_print_document();
            return true;
        case kHitFileOpen:
            open_flyout_ = FlyoutKind::None;
            action_open_file();
            return true;
        case kHitFileSaveSwnote:
            open_flyout_ = FlyoutKind::None;
            action_save_swnote(false);
            return true;
        case kHitFileSaveClean:
            open_flyout_ = FlyoutKind::None;
            action_save_png_themed(false, false);
            return true;
        case kHitFileSaveAsClean:
            open_flyout_ = FlyoutKind::None;
            action_save_png_themed(true, false);
            return true;
        case kHitFileExportBlackboard:
            open_flyout_ = FlyoutKind::None;
            action_save_png_themed(true, true);
            return true;
        case kHitFileSaveXopp:
            open_flyout_ = FlyoutKind::None;
            action_save_xopp(true);
            return true;
        case kHitFileExportPdfClean:
            open_flyout_ = FlyoutKind::None;
            action_export_pdf(false);
            return true;
        case kHitFileExportPdfBlackboard:
            open_flyout_ = FlyoutKind::None;
            action_export_pdf(true);
            return true;
        case kHitFileImportImage:
            open_flyout_ = FlyoutKind::None;
            action_import_image_file();
            return true;
        case kHitFilePaste:
            open_flyout_ = FlyoutKind::None;
            action_paste_clipboard_image();
            return true;
        case kHitFileSplitView:
            open_flyout_ = FlyoutKind::None;
            action_toggle_split_view();
            return true;
        case kHitFileAudioRecord:
            open_flyout_ = FlyoutKind::None;
            action_audio_toggle_record();
            return true;
        case kHitFileCopyPdfText:
            open_flyout_ = FlyoutKind::None;
            action_copy_pdf_page_text(current_page_for_camera(camera_));
            return true;
        case kHitFileFocus:
            action_toggle_focus_mode();
            return true;
        case kHitFileClearPage:
            open_flyout_ = FlyoutKind::None;
            action_clear_current_page();
            return true;
        case kHitRecentOpen: {
            char pbuf[512]{};
            if (sn_settings_get_recent_file(engine_, static_cast<size_t>(h.arg), pbuf, sizeof(pbuf)) > 0) {
                open_flyout_ = FlyoutKind::None;
                action_open_file_path(pbuf);
            }
            return true;
        }
        case kHitLibFilter:
            library_filter_ = static_cast<uint32_t>(std::clamp(h.arg, 0, 3));
            library_scroll_idx_ = 0;
            refresh_library_cache();
            return true;
        case kHitLibClearQuery:
            library_query_.clear();
            library_scroll_idx_ = 0;
            refresh_library_cache();
            return true;
        case kHitLibOpenEntry: {
            const size_t idx = static_cast<size_t>(h.arg);
            if (idx < library_items_.size()) {
                const std::string p = library_items_[idx].path;
                open_flyout_ = FlyoutKind::None;
                action_open_file_path(p);
            }
            return true;
        }
        case kHitLibTogglePin: {
            const size_t idx = static_cast<size_t>(h.arg);
            if (idx < library_items_.size()) {
                sn_library_toggle_pin(engine_, library_items_[idx].path.c_str());
                save_settings();
                refresh_library_cache();
            }
            return true;
        }
        case kHitLibOpenVaultSettings:
            settings_tab_ = SettingsTab::VaultSecurity;
            open_flyout(FlyoutKind::Settings);
            return true;
        case kHitFileSecurityE2ee:
            if (sn_doc_is_encrypted(engine_)) {
                settings_tab_ = SettingsTab::VaultSecurity;
                open_flyout(FlyoutKind::Settings);
            } else {
                open_security_modal(SecurityModalMode::EncryptNote);
            }
            return true;
        case kHitBrushKind: {
            SnBrushStyle st{};
            sn_tool_get_pen_slot(engine_, ts.active_pen_slot, &st);
            const bool was_hl = is_highlighter_kind(st.kind);
            const uint32_t k = static_cast<uint32_t>(h.arg);
            const bool now_hl = is_highlighter_kind(k);
            st.kind = k;
            if (now_hl && !was_hl) {
                st.color.a = 140;
                if (st.width < 6.0f) st.width = 16.0f;
                st.pressure_sensitivity = 0.0f;
            } else if (!now_hl && was_hl) {
                st.color.a = 255;
                if (st.width > 8.0f) st.width = 1.2f;
                if (st.pressure_sensitivity < 0.05f) st.pressure_sensitivity = 0.65f;
            }
            if (k == SN_BRUSH_CALLIGRAPHY) st.nib_angle_rad = 0.6981317f;
            sn_tool_set_pen_slot(engine_, ts.active_pen_slot, st);
            sync_hsv_from_active_slot();
            save_settings();
            return true;
        }
        case kHitStrokePattern: {
            SnBrushStyle st{};
            sn_tool_get_pen_slot(engine_, ts.active_pen_slot, &st);
            st.pattern = static_cast<uint32_t>(h.arg);
            sn_tool_set_pen_slot(engine_, ts.active_pen_slot, st);
            save_settings();
            return true;
        }
        case kHitWidthPreset: {
            SnBrushStyle st{};
            sn_tool_get_pen_slot(engine_, ts.active_pen_slot, &st);
            st.width = static_cast<float>(h.arg) / 100.0f;
            sn_tool_set_pen_slot(engine_, ts.active_pen_slot, st);
            save_settings();
            return true;
        }
        case kHitColorPreset: {
            SnBrushStyle st{};
            sn_tool_get_pen_slot(engine_, ts.active_pen_slot, &st);
            const bool is_hl = is_highlighter_kind(st.kind);
            st.color = kQuickPalette[h.arg];
            st.color.a = is_hl ? 140 : 255;
            sn_tool_set_pen_slot(engine_, ts.active_pen_slot, st);
            sync_hsv_from_active_slot();
            save_settings();
            return true;
        }
        case kHitColorCustomToggle:
            color_picker_expanded_ = !color_picker_expanded_;
            sync_hsv_from_active_slot();
            return true;
        case kHitSavedColor: {
            const size_t idx = static_cast<size_t>(std::max(0, h.arg));
            if (right_click) {
                if (sn_settings_remove_custom_color(engine_, idx)) {
                    save_settings();
                    show_toast(tr(is_vi(), "Removed saved color", "Đã xóa màu đã lưu"), 1300);
                }
            } else {
                SnColor sc{};
                SnBrushStyle st{};
                if (sn_settings_get_custom_color(engine_, idx, &sc) &&
                    sn_tool_get_pen_slot(engine_, ts.active_pen_slot, &st)) {
                    st.color = sc;
                    sn_tool_set_pen_slot(engine_, ts.active_pen_slot, st);
                    sync_hsv_from_active_slot();
                    save_settings();
                }
            }
            return true;
        }
        case kHitSaveCustomColor: {
            SnBrushStyle st{};
            if (sn_tool_get_pen_slot(engine_, ts.active_pen_slot, &st)) {
                sn_settings_add_custom_color(engine_, st.color);
                save_settings();
                show_toast(tr(is_vi(), "Saved custom color", "Đã lưu màu tùy chỉnh"), 1400);
            }
            return true;
        }
        case kHitRemovePenSlot:
            if (sn_tool_remove_pen_slot(engine_, ts.active_pen_slot)) {
                layout_toolbar();
                save_settings();
                open_flyout_ = FlyoutKind::None;
                show_toast(tr(is_vi(), "Removed pen slot", "Đã xóa khe bút"), 1300);
            }
            return true;
        case kHitInkMode:
            sn_tool_set_ink_mode(engine_, static_cast<uint32_t>(h.arg));
            save_settings();
            open_flyout_ = FlyoutKind::None;
            return true;
        case kHitEraserMode:
            sn_tool_set_eraser_mode(engine_, static_cast<uint32_t>(h.arg));
            sn_tool_set_active(engine_, SN_TOOL_ERASER);
            save_settings();
            open_flyout_ = FlyoutKind::None;
            return true;
        case kHitBackToPenToggle:
            sn_tool_set_back_to_pen(engine_, !ts.back_to_pen_after_erase);
            save_settings();
            return true;
        case kHitEraserPencilOnlyToggle:
            sn_tool_set_eraser_pencil_only(engine_, !ts.eraser_pencil_only);
            save_settings();
            show_toast(
                !ts.eraser_pencil_only
                    ? tr(is_vi(), "Pencil-Only Eraser ON", "Đã bật chế độ Chỉ tẩy nét bút chì")
                    : tr(is_vi(), "Erasing all strokes & shapes", "Tẩy tất cả nét & hình học"),
                1500
            );
            return true;
        case kHitSelectModeSquare:
            select_mode_is_lasso_ = false;
            sn_tool_set_active(engine_, SN_TOOL_SELECT);
            open_flyout_ = FlyoutKind::None;
            return true;
        case kHitSelectModeLasso:
            select_mode_is_lasso_ = true;
            sn_tool_set_active(engine_, SN_TOOL_LASSO);
            open_flyout_ = FlyoutKind::None;
            return true;
        case kHitSelectMultiToggle:
            multi_select_additive_mode_ = !multi_select_additive_mode_;
            return true;
        case kHitInsertText:
            sn_tool_set_active(engine_, SN_TOOL_TEXT);
            open_flyout_ = FlyoutKind::None;
            return true;
        case kHitShapeKind:
            active_shape_kind_ = static_cast<uint32_t>(std::clamp(h.arg, 0, static_cast<int>(SN_SHAPE_KIND_COUNT) - 1));
            sn_tool_set_active(engine_, SN_TOOL_SHAPE);
            open_flyout_ = FlyoutKind::None;
            return true;
        case kHitPaperTemplate:
            action_set_paper(static_cast<uint32_t>(h.arg), paper_apply_all_pages_);
            open_flyout_ = FlyoutKind::None;
            return true;
        case kHitPaperApplyAllToggle:
            paper_apply_all_pages_ = !paper_apply_all_pages_;
            return true;
        case kHitPageJump:
            scroll_to_page_smooth(static_cast<size_t>(h.arg));
            scroll_sidebar_to_page(static_cast<size_t>(h.arg));
            open_flyout_ = FlyoutKind::None;
            return true;
        case kHitPageJumpSubmit:
            submit_page_jump_input();
            return true;
        case kHitPageInsertHere:
            open_flyout_ = FlyoutKind::None;
            action_insert_page_after(static_cast<size_t>(std::max(0, h.arg)));
            return true;
        case kHitPageAdd:
            open_flyout_ = FlyoutKind::None;
            action_add_page();
            return true;
        default:
            break;
        }
    }
    return true;
}

bool SwiftNoteApp::handle_flyout_drag(float sx, float sy) {
    if (dragging_paper_spacing_slider_ && paper_spacing_slider_rect_.w > 1.0f) {
        const float t = clamp_f((sx - paper_spacing_slider_rect_.x) / paper_spacing_slider_rect_.w, 0.0f, 1.0f);
        const double sp = std::round((18.0 + static_cast<double>(t) * 38.0) / 2.0) * 2.0;
        action_set_paper_spacing(sp, paper_apply_all_pages_);
        return true;
    }
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    SnBrushStyle st{};
    if (!sn_tool_get_pen_slot(engine_, ts.active_pen_slot, &st)) return false;

    if (dragging_width_slider_ && width_slider_rect_.w > 1.0f) {
        const float t = clamp_f((sx - width_slider_rect_.x) / width_slider_rect_.w, 0.0f, 1.0f);
        st.width = slider_t_to_width(t, st.kind);
        sn_tool_set_pen_slot(engine_, ts.active_pen_slot, st);
        return true;
    }
    if (dragging_pressure_slider_ && pressure_slider_rect_.w > 1.0f) {
        const float t = clamp_f((sx - pressure_slider_rect_.x) / pressure_slider_rect_.w, 0.0f, 1.0f);
        st.pressure_sensitivity = t;
        sn_tool_set_pen_slot(engine_, ts.active_pen_slot, st);
        return true;
    }
    if (dragging_sv_box_ && sv_box_rect_.w > 1.0f && sv_box_rect_.h > 1.0f) {
        hsv_s_ = clamp_f((sx - sv_box_rect_.x) / sv_box_rect_.w, 0.0f, 1.0f);
        hsv_v_ = 1.0f - clamp_f((sy - sv_box_rect_.y) / sv_box_rect_.h, 0.0f, 1.0f);
        apply_hsv_to_active_slot();
        return true;
    }
    if (dragging_hue_bar_ && hue_bar_rect_.w > 1.0f) {
        hsv_h_ = clamp_f((sx - hue_bar_rect_.x) / hue_bar_rect_.w, 0.0f, 0.999f) * 360.0f;
        apply_hsv_to_active_slot();
        return true;
    }
    if (dragging_alpha_bar_ && alpha_bar_rect_.w > 1.0f) {
        hsv_a_ = clamp_f((sx - alpha_bar_rect_.x) / alpha_bar_rect_.w, 0.05f, 1.0f);
        apply_hsv_to_active_slot();
        return true;
    }
    return false;
}

void SwiftNoteApp::render_scrollbar(IGpuRenderer& r) {
    const float top = canvas_top_y();
    const double total_h = sn_doc_total_height(engine_);
    const double view_h = static_cast<double>(std::max(100.0f, viewport_h_ - top)) / camera_.zoom;
    if (total_h <= view_h * 0.95) {
        scrollbar_track_rect_ = {};
        scrollbar_thumb_rect_ = {};
        return;
    }
    const bool dark_ui = effective_dark_ui();
    const float top_off = top_chrome_clearance() + 8.0f;
    const float track_h = std::max(40.0f, viewport_h_ - top_off - 12.0f);
    scrollbar_track_rect_ = {viewport_w_ - 12.0f, top_off, 8.0f, track_h};
    const float ratio = clamp_f(static_cast<float>(view_h / total_h), 0.08f, 0.9f);
    const float thumb_h = std::max(28.0f, track_h * ratio);
    const float frac = clamp_f(static_cast<float>(camera_.scroll_y / std::max(1.0, total_h - view_h * 0.45)), 0.0f, 1.0f);
    const float thumb_y = scrollbar_track_rect_.y + (track_h - thumb_h) * frac;
    scrollbar_thumb_rect_ = {viewport_w_ - 9.0f, thumb_y, 5.0f, thumb_h};

    ColorF col = dark_ui
        ? (dragging_scrollbar_ ? ColorF{0.78f, 0.82f, 0.90f, 0.78f} : ColorF{0.62f, 0.66f, 0.74f, 0.44f})
        : (dragging_scrollbar_ ? ColorF{0.25f, 0.28f, 0.34f, 0.82f} : ColorF{0.48f, 0.52f, 0.58f, 0.48f});
    r.fill_rounded_rect(scrollbar_thumb_rect_, 2.5f, col);
}

bool SwiftNoteApp::handle_scrollbar_down(float sx, float sy) {
    if (scrollbar_track_rect_.w > 0.0f && sx >= viewport_w_ - 16.0f && sy > top_chrome_clearance()) {
        dragging_scrollbar_ = true;
        return handle_scrollbar_drag(sx, sy);
    }
    return false;
}

bool SwiftNoteApp::handle_scrollbar_drag(float /*sx*/, float sy) {
    if (scrollbar_track_rect_.h <= 1.0f) return false;
    const double total_h = sn_doc_total_height(engine_);
    const double view_h = static_cast<double>(std::max(100.0f, viewport_h_ - canvas_top_y())) / camera_.zoom;
    const float frac = clamp_f((sy - scrollbar_track_rect_.y) / scrollbar_track_rect_.h, 0.0f, 1.0f);
    camera_.scroll_y = static_cast<double>(frac) * std::max(0.0, total_h - view_h * 0.45);
    clamp_camera();
    sync_window_title();
    return true;
}

} // namespace swiftnote
