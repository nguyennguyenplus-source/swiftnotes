#include "swiftnote/app.hpp"
#include "swiftnote/i18n.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace swiftnote {

namespace {

constexpr float kModalW = 684.0f;
constexpr float kModalH = 540.0f;
constexpr float kNavW = 186.0f;

enum SetHitKind : int {
    kSetClose = 1,
    kSetTab,
    kSetLayout,
    kSetTheme,
    kSetBlackboard,
    kSetFocusMode,
    kSetSidebarMode,
    kSetLanguage,
    kSetHoldToShape,
    kSetStabilizer,
    kSetBackToPen,
    kSetShortcutRow,
    kSetShortcutReset,
    kSetPalmRejection,
    kSetAutoSave,
    kSetFitWidth,
    kSetZoom100,
    kSetSaveSwnote,
    kSetExportPdfWhite,
    kSetExportPdfBlackboard,
    kSetExportXopp,
    kSetExportWhitePng,
    kSetExportBlackboardPng,
};

struct ShortcutRowDef {
    const char* en;
    const char* vn;
    uint8_t SnShortcuts::* field;
};

constexpr ShortcutRowDef kShortcutRows[12] = {
    {"Pen Tool",       "Công cụ Bút",      &SnShortcuts::pen},
    {"Eraser",         "Cục tẩy",          &SnShortcuts::eraser},
    {"Select Tool",    "Chọn đối tượng",   &SnShortcuts::select},
    {"Lasso Select",   "Chọn tự do Lasso", &SnShortcuts::lasso},
    {"STEM & 3D Shape","Hình học & 3D",    &SnShortcuts::shape},
    {"Text Box",       "Khung văn bản",    &SnShortcuts::text},
    {"Toggle Ruler",   "Hiện/Ẩn thước",    &SnShortcuts::ruler},
    {"Laser Pointer",  "Đèn chỉ Laser",    &SnShortcuts::laser},
    {"Blackboard",     "Bảng đen",         &SnShortcuts::blackboard},
    {"Add New Page",   "Thêm trang mới",   &SnShortcuts::add_page},
    {"Focus Mode",     "Chế độ Tập trung", &SnShortcuts::focus_mode},
    {"Fullscreen",     "Toàn màn hình",    &SnShortcuts::fullscreen},
};

std::string format_shortcut_key(uint8_t key) {
    if (key == '\t') return "Tab";
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) {
        char buf[2] = {static_cast<char>(key), '\0'};
        return buf;
    }
    return "-";
}

inline float clamp_f(float v, float lo, float hi) noexcept {
    return v < lo ? lo : (v > hi ? hi : v);
}

} // namespace

void SwiftNoteApp::render_settings_modal(IGpuRenderer& r) {
    popover_hits_.clear();
    const bool dark_ui = effective_dark_ui();
    const bool vi = is_vi();
    const UiTheme thm = make_ui_theme(dark_ui);
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);

    // Subtle solid dimming scrim (fades in smoothly with spring entrance)
    const float scrim_a = (dark_ui ? 0.56f : 0.28f) * flyout_anim_;
    r.fill_rect({0.0f, 0.0f, viewport_w_, viewport_h_}, {0.04f, 0.05f, 0.08f, scrim_a});

    const float mw = std::min(kModalW, viewport_w_ - 32.0f);
    const float mh = std::min(kModalH, viewport_h_ - 36.0f);
    const float dy = (1.0f - flyout_anim_) * 10.0f;
    const RectF card{(viewport_w_ - mw) * 0.5f, (viewport_h_ - mh) * 0.5f + dy, mw, mh};
    flyout_rect_ = card;

    // Deep diffused macOS Sonoma window elevation shadow + Opaque Solid Card
    r.draw_elevation_shadow(card, 14.0f, 3, dark_ui);
    r.fill_rounded_rect(card, 14.0f, thm.card_bg);

    // Left macOS Settings Sidebar Pane (clipped inside rounded left half)
    r.push_clip({card.x, card.y, kNavW, card.h});
    r.fill_rounded_rect(card, 14.0f, thm.grouped_bg);
    r.pop_clip();
    r.draw_line(card.x + kNavW, card.y + 1.0f, card.x + kNavW, card.bottom() - 1.0f, thm.divider, 1.0f, false);
    r.stroke_rounded_rect(card, 14.0f, thm.card_border, 1.0f);

    // Brand Identity at top of Settings Sidebar
    const RectF brand_sq{card.x + 18.0f, card.y + 18.0f, 28.0f, 28.0f};
    r.fill_rounded_rect(brand_sq, 8.0f, thm.logo_bg);
    r.draw_brand_logo({brand_sq.x + 4.5f, brand_sq.y + 4.5f, 19.0f, 19.0f}, thm.logo_fg);
    r.draw_text("Swift Note S", {brand_sq.right() + 10.0f, card.y + 17.0f, kNavW - 62.0f, 16.0f}, 13.0f, thm.text_primary, true, 0);
    r.draw_text(tr(vi, "Version 0.7.0", "Phiên bản 0.7.0"), {brand_sq.right() + 10.0f, card.y + 33.0f, kNavW - 62.0f, 14.0f}, 10.6f, thm.text_secondary, false, 0);

    // Sliding Apple-blue active selection pill behind the 4 nav tabs!
    const float nav_top = card.y + 68.0f;
    const float nav_stride = 38.0f;
    const RectF active_pill{card.x + 12.0f, nav_top + settings_tab_anim_ * nav_stride, kNavW - 24.0f, 34.0f};
    r.fill_rounded_rect(active_pill, 8.0f, thm.accent);

    struct NavDef { const char* en; const char* vn; ToolbarIcon icon; };
    const NavDef navs[4] = {
        {"Appearance", "Giao diện",    ToolbarIcon::Color},
        {"Pens & Ink", "Bút & Mực",    ToolbarIcon::PenNib},
        {"Shortcuts",  "Phím tắt",     ToolbarIcon::Keyboard},
        {"Canvas",     "Trang & Xuất", ToolbarIcon::Canvas},
    };
    for (int t = 0; t < 4; ++t) {
        const RectF tr_rc{card.x + 12.0f, nav_top + t * nav_stride, kNavW - 24.0f, 34.0f};
        popover_hits_.push_back({tr_rc, kSetTab, t});
        const bool sel = (static_cast<int>(settings_tab_) == t);
        if (!sel && tr_rc.contains(hover_sx_, hover_sy_)) {
            r.fill_rounded_rect(tr_rc, 8.0f, thm.hover_bg);
        }
        const ColorF fg = sel ? ColorF{1, 1, 1, 1} : thm.text_primary;
        r.draw_icon(navs[t].icon, {tr_rc.x + 10.0f, tr_rc.y + 8.5f, 17.0f, 17.0f}, sel ? fg : thm.text_secondary, sel);
        r.draw_text(vi ? navs[t].vn : navs[t].en, {tr_rc.x + 34.0f, tr_rc.y, tr_rc.w - 40.0f, tr_rc.h}, 12.6f, fg, sel, 0);
    }

    // Footer build & license tag in left sidebar
    r.draw_text("Direct2D 1.3 · .swnote", {card.x + 18.0f, card.bottom() - 34.0f, kNavW - 36.0f, 14.0f}, 10.5f, thm.text_secondary, false, 0);
    r.draw_text("PolyForm NC 1.0.0", {card.x + 18.0f, card.bottom() - 20.0f, kNavW - 36.0f, 14.0f}, 10.5f, thm.text_secondary, false, 0);

    // Right Pane Header + Close circle button
    const float rx = card.x + kNavW + 22.0f;
    const float rw = card.w - kNavW - 44.0f;
    const int active_tab_i = static_cast<int>(settings_tab_);
    r.draw_text(vi ? navs[active_tab_i].vn : navs[active_tab_i].en, {rx, card.y + 18.0f, rw - 36.0f, 26.0f}, 17.0f, thm.text_primary, true, 0);

    const RectF close_btn{card.right() - 42.0f, card.y + 16.0f, 28.0f, 28.0f};
    popover_hits_.push_back({close_btn, kSetClose, 0});
    r.fill_circle(close_btn.x + 14.0f, close_btn.y + 14.0f, 13.0f, close_btn.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.grouped_bg);
    r.draw_icon(ToolbarIcon::Close, {close_btn.x + 7.5f, close_btn.y + 7.5f, 13.0f, 13.0f}, thm.text_secondary, false);

    float y = card.y + 56.0f;

    // Helper: macOS Inset Grouped Card
    auto draw_group_box = [&](float top_y, float box_h) {
        const RectF gr{rx, top_y, rw, box_h};
        r.fill_rounded_rect(gr, 10.0f, thm.grouped_bg);
        r.stroke_rounded_rect(gr, 10.0f, thm.divider, 1.0f);
    };

    // Helper: Animated Sliding Segmented Control (smooth spring glide matching settings_tab_anim_!)
    auto draw_animated_segmented = [&](RectF seg_rc, float slide_pos, int count, int selected_idx,
                                       const char* const* labels, int hit_kind, float font_sz = 11.4f) {
        r.fill_rounded_rect(seg_rc, 8.0f, thm.segment_bg);
        const float item_w = (seg_rc.w - 4.0f) / static_cast<float>(count);
        const float clamped_slide = clamp_f(slide_pos, 0.0f, static_cast<float>(count - 1));
        const RectF pill{seg_rc.x + 2.0f + clamped_slide * item_w, seg_rc.y + 2.0f, item_w, seg_rc.h - 4.0f};
        r.draw_elevation_shadow(pill, 6.0f, 1, dark_ui);
        r.fill_rounded_rect(pill, 6.0f, thm.segment_pill);
        r.stroke_rounded_rect(pill, 6.0f, thm.divider, 0.8f);
        for (int i = 0; i < count; ++i) {
            const RectF ir{seg_rc.x + 2.0f + static_cast<float>(i) * item_w, seg_rc.y + 2.0f, item_w, seg_rc.h - 4.0f};
            popover_hits_.push_back({ir, hit_kind, i});
            const bool sel = (selected_idx == i);
            r.draw_text(labels[i], ir, font_sz, sel ? thm.accent : thm.text_primary, sel, 1);
        }
    };

    auto draw_toggle_in_group = [&](float row_y, std::string_view title, std::string_view subtitle, float anim_t, int hit_kind) {
        const RectF row_rc{rx + 14.0f, row_y, rw - 28.0f, 48.0f};
        popover_hits_.push_back({row_rc, hit_kind, 0});
        r.draw_text(title, {row_rc.x, row_rc.y + 6.0f, row_rc.w - 54.0f, 18.0f}, 12.4f, thm.text_primary, true, 0);
        r.draw_text(subtitle, {row_rc.x, row_rc.y + 24.0f, row_rc.w - 54.0f, 16.0f}, 10.8f, thm.text_secondary, false, 0);
        r.draw_toggle_switch({row_rc.right() - 42.0f, row_rc.y + 12.0f, 42.0f, 24.0f}, anim_t, dark_ui);
    };

    if (settings_tab_ == SettingsTab::Appearance) {
        // Group 1: Toolbar Layout (2 visual miniature preview cards: Floating Pill vs Pure Top Bar!)
        r.draw_text(tr(vi, "TOOLBAR LAYOUT", "BỐ CỤC THANH CÔNG CỤ"), {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 20.0f;
        const float cw = (rw - 12.0f) * 0.5f;
        const float ch = 90.0f;
        for (int i = 0; i < 2; ++i) {
            const RectF cr{rx + i * (cw + 12.0f), y, cw, ch};
            popover_hits_.push_back({cr, kSetLayout, i});
            const bool sel = (static_cast<int>(ts.toolbar_layout) == i);
            r.fill_rounded_rect(cr, 10.0f, sel ? thm.active_tint : thm.grouped_bg);
            r.stroke_rounded_rect(cr, 10.0f, sel ? thm.accent : thm.divider, sel ? 1.8f : 1.0f);

            const RectF pv{cr.x + 12.0f, cr.y + 9.0f, cr.w - 24.0f, 48.0f};
            r.fill_rounded_rect(pv, 6.0f, thm.canvas_bg);
            r.stroke_rounded_rect(pv, 6.0f, thm.divider, 0.8f);
            if (i == 0) {
                r.fill_rounded_rect({pv.x + 6.0f, pv.y + 6.0f, 34.0f, 9.0f}, 4.5f, thm.bar_bg);
                r.fill_rounded_rect({pv.x + pv.w * 0.5f - 34.0f, pv.y + 6.0f, 68.0f, 9.0f}, 4.5f, thm.accent);
                r.fill_rounded_rect({pv.right() - 40.0f, pv.y + 6.0f, 34.0f, 9.0f}, 4.5f, thm.bar_bg);
                r.fill_rounded_rect({pv.x + 36.0f, pv.y + 20.0f, pv.w - 72.0f, 24.0f}, 3.0f, thm.card_bg);
            } else {
                r.fill_rect({pv.x + 1.0f, pv.y + 1.0f, pv.w - 2.0f, 12.0f}, thm.bar_bg);
                r.draw_line(pv.x + 1.0f, pv.y + 13.0f, pv.right() - 1.0f, pv.y + 13.0f, thm.divider, 0.8f);
                r.fill_circle(pv.x + pv.w * 0.5f, pv.y + 7.0f, 2.8f, thm.accent);
                r.fill_rounded_rect({pv.x + 36.0f, pv.y + 18.0f, pv.w - 72.0f, 26.0f}, 3.0f, thm.card_bg);
            }
            const char* lname = (i == 0)
                ? tr(vi, "Floating Pill", "Thanh nổi (Floating Pill)")
                : tr(vi, "Pure Top Bar", "Thanh trên (Pure Top Bar)");
            r.draw_text(lname, {cr.x, cr.bottom() - 26.0f, cr.w, 20.0f},
                11.8f, sel ? thm.accent : thm.text_primary, true, 1);
        }
        y += ch + 16.0f;

        // Group 2: Interface Theme + Blackboard + Focus Mode
        r.draw_text(tr(vi, "THEME & VIEW", "GIAO DIỆN & HIỂN THỊ"), {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 20.0f;
        draw_group_box(y, 156.0f);

        r.draw_text(tr(vi, "Interface Theme", "Chủ đề giao diện"), {rx + 14.0f, y + 11.0f, 160.0f, 28.0f}, 12.4f, thm.text_primary, true, 0);
        const char* tnames_en[3] = {"System", "Light", "Dark"};
        const char* tnames_vi[3] = {"Hệ thống", "Sáng", "Tối"};
        draw_animated_segmented(
            {rx + rw - 234.0f, y + 10.0f, 220.0f, 30.0f},
            seg_anim_[0], 3, static_cast<int>(ts.ui_theme),
            vi ? tnames_vi : tnames_en, kSetTheme
        );
        r.draw_line(rx + 14.0f, y + 51.0f, rx + rw - 14.0f, y + 51.0f, thm.divider, 0.8f);
        draw_toggle_in_group(
            y + 53.0f,
            tr(vi, "Non-Destructive Blackboard (B)", "Chế độ Bảng đen (B)"),
            tr(vi, "Smart dark board view; original notes stay print-ready", "Hiển thị bảng tối thông minh; mực gốc luôn giữ chuẩn in ấn"),
            switch_anim_[0], kSetBlackboard
        );
        r.draw_line(rx + 14.0f, y + 103.0f, rx + rw - 14.0f, y + 103.0f, thm.divider, 0.8f);
        draw_toggle_in_group(
            y + 105.0f,
            tr(vi, "Focus Mode (Tab)", "Chế độ Tập trung (Tab)"),
            tr(vi, "Hide all toolbars & sidebar for pure writing space", "Ẩn toàn bộ thanh công cụ để tập trung tuyệt đối vào viết"),
            switch_anim_[1], kSetFocusMode
        );
        y += 170.0f;

        // Group 3: Page Sidebar + Language (with smooth sliding spring pills!)
        r.draw_text(tr(vi, "SIDEBAR & LANGUAGE", "THANH TRANG & NGÔN NGỮ"), {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 20.0f;
        draw_group_box(y, 102.0f);

        r.draw_text(tr(vi, "Page Sidebar", "Thanh xem trang"), {rx + 14.0f, y + 11.0f, 150.0f, 28.0f}, 12.4f, thm.text_primary, true, 0);
        const char* snames_en[3] = {"Auto", "Always On", "Hidden"};
        const char* snames_vi[3] = {"Tự động", "Luôn hiện", "Ẩn"};
        draw_animated_segmented(
            {rx + rw - 248.0f, y + 10.0f, 234.0f, 30.0f},
            seg_anim_[1], 3, static_cast<int>(sidebar_mode_),
            vi ? snames_vi : snames_en, kSetSidebarMode
        );
        r.draw_line(rx + 14.0f, y + 51.0f, rx + rw - 14.0f, y + 51.0f, thm.divider, 0.8f);

        r.draw_text(tr(vi, "Language", "Ngôn ngữ"), {rx + 14.0f, y + 62.0f, 150.0f, 28.0f}, 12.4f, thm.text_primary, true, 0);
        const char* lnames[2] = {"English", "Tiếng Việt"};
        draw_animated_segmented(
            {rx + rw - 234.0f, y + 61.0f, 220.0f, 30.0f},
            seg_anim_[2], 2, static_cast<int>(ts.language),
            lnames, kSetLanguage
        );
    } else if (settings_tab_ == SettingsTab::PensInk) {
        r.draw_text(tr(vi, "GEOMETRY ASSIST", "HỖ TRỢ HÌNH HỌC"), {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 20.0f;
        draw_group_box(y, 126.0f);
        draw_toggle_in_group(
            y + 4.0f,
            tr(vi, "Hold-to-Shape", "Giữ bút để nắn hình (Hold-to-Shape)"),
            tr(vi, "Pause briefly at stroke end to snap lines, circles & crisp 90° boxes", "Giữ nhẹ cuối nét để tự động nắn đoạn thẳng, hình tròn & góc vuông 90°"),
            switch_anim_[2], kSetHoldToShape
        );
        r.draw_line(rx + 14.0f, y + 56.0f, rx + rw - 14.0f, y + 56.0f, thm.divider, 0.8f);

        char dlbl[80]{};
        std::snprintf(dlbl, sizeof(dlbl), "%s  ·  %u ms", tr(vi, "Hold Dwell Delay", "Thời gian giữ nắn hình"), ts.hold_to_shape_ms);
        r.draw_text(dlbl, {rx + 14.0f, y + 66.0f, rw - 28.0f, 18.0f}, 12.0f, thm.text_primary, false, 0);
        dwell_slider_rect_ = {rx + 14.0f, y + 88.0f, rw - 28.0f, 24.0f};
        r.fill_rounded_rect({dwell_slider_rect_.x, dwell_slider_rect_.y + 10.0f, dwell_slider_rect_.w, 4.0f}, 2.0f, thm.divider);
        const float dt = clamp_f((static_cast<float>(ts.hold_to_shape_ms) - 220.0f) / 480.0f, 0.0f, 1.0f);
        r.fill_rounded_rect({dwell_slider_rect_.x, dwell_slider_rect_.y + 10.0f, dwell_slider_rect_.w * dt, 4.0f}, 2.0f, thm.accent);
        r.fill_circle(dwell_slider_rect_.x + dwell_slider_rect_.w * dt, dwell_slider_rect_.y + 12.0f, 8.5f, {1, 1, 1, 1});
        r.stroke_circle(dwell_slider_rect_.x + dwell_slider_rect_.w * dt, dwell_slider_rect_.y + 12.0f, 8.5f, thm.accent, 2.0f);
        y += 146.0f;

        r.draw_text(tr(vi, "STROKE & ERASER", "LÀM MƯỢT NÉT & TẨY"), {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 20.0f;
        draw_group_box(y, 134.0f);
        r.draw_text(tr(vi, "Cusp-Preserving Stabilizer", "Bộ chống rung giữ góc nhọn"), {rx + 14.0f, y + 10.0f, rw - 28.0f, 18.0f}, 12.4f, thm.text_primary, true, 0);
        const char* stabs_en[4] = {"Off (Raw 240Hz)", "Light", "Medium", "Strong"};
        const char* stabs_vi[4] = {"Tắt (240Hz)", "Nhẹ", "Vừa", "Mạnh"};
        draw_animated_segmented(
            {rx + 14.0f, y + 34.0f, rw - 28.0f, 32.0f},
            seg_anim_[3], 4, static_cast<int>(ts.stabilizer_preset),
            vi ? stabs_vi : stabs_en, kSetStabilizer, 11.2f
        );
        r.draw_line(rx + 14.0f, y + 76.0f, rx + rw - 14.0f, y + 76.0f, thm.divider, 0.8f);
        draw_toggle_in_group(
            y + 80.0f,
            tr(vi, "Back to Pen After Erase", "Tự quay lại bút sau khi tẩy"),
            tr(vi, "Return automatically to your active pen slot when lifting eraser", "Tự động chuyển lại khe bút đang dùng ngay khi nhấc tẩy"),
            switch_anim_[3], kSetBackToPen
        );
    } else if (settings_tab_ == SettingsTab::Shortcuts) {
        SnShortcuts sc{};
        sn_settings_get_shortcuts(engine_, &sc);
        r.draw_text(
            rebinding_shortcut_idx_ >= 0
                ? tr(vi, "Press any letter key (A-Z) or Tab to assign · Press Esc to cancel",
                         "Nhấn phím chữ (A-Z) hoặc Tab để gán · Nhấn Esc để hủy")
                : tr(vi, "Click a keycap to customize · Quick Pen Slots use keys 1–9 and 0",
                         "Nhấn vào ô phím để đổi · Chọn nhanh khe bút bằng phím 1–9 và 0"),
            {rx + 2.0f, y, rw, 18.0f},
            11.4f,
            rebinding_shortcut_idx_ >= 0 ? thm.accent : thm.text_secondary,
            rebinding_shortcut_idx_ >= 0,
            0
        );
        y += 26.0f;

        draw_group_box(y, 260.0f);
        const float col_w = (rw - 28.0f) * 0.5f;
        for (int i = 0; i < 12; ++i) {
            const int col = i / 6;
            const int row = i % 6;
            const float x0 = rx + 10.0f + col * (col_w + 8.0f);
            const float ry = y + 6.0f + row * 41.0f;
            const RectF row_rc{x0, ry, col_w, 36.0f};
            popover_hits_.push_back({row_rc, kSetShortcutRow, i});
            if (row_rc.contains(hover_sx_, hover_sy_)) {
                r.fill_rounded_rect(row_rc, 7.0f, thm.hover_bg);
            }
            r.draw_text(vi ? kShortcutRows[i].vn : kShortcutRows[i].en, {x0 + 8.0f, ry, col_w - 74.0f, 36.0f}, 11.8f, thm.text_primary, false, 0);

            const bool capturing = (rebinding_shortcut_idx_ == i);
            const RectF key_rc{x0 + col_w - 58.0f, ry + 5.0f, 50.0f, 26.0f};
            r.fill_rounded_rect(key_rc, 6.0f, capturing ? thm.accent : thm.card_bg);
            r.stroke_rounded_rect(key_rc, 6.0f, capturing ? thm.accent : thm.card_border, 1.0f);
            const std::string key_str = capturing ? "..." : format_shortcut_key(sc.*(kShortcutRows[i].field));
            r.draw_text(key_str, key_rc, 11.6f, capturing ? ColorF{1, 1, 1, 1} : thm.text_primary, true, 1);
        }
        y += 274.0f;

        const RectF rst_rc{rx + rw - 166.0f, y, 166.0f, 32.0f};
        popover_hits_.push_back({rst_rc, kSetShortcutReset, 0});
        r.fill_rounded_rect(rst_rc, 8.0f, rst_rc.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.grouped_bg);
        r.stroke_rounded_rect(rst_rc, 8.0f, thm.divider, 1.0f);
        r.draw_text(tr(vi, "Reset Defaults", "Khôi phục mặc định"), rst_rc, 11.8f, thm.text_primary, true, 1);
    } else if (settings_tab_ == SettingsTab::Canvas) {
        r.draw_text(tr(vi, "AUTO-SAVE & INPUT", "TỰ ĐỘNG LƯU & BÚT CẢM ỨNG"), {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 20.0f;
        draw_group_box(y, 166.0f);
        draw_toggle_in_group(
            y + 3.0f,
            tr(vi, "Background Auto-Save (.swnote)", "Tự động lưu nền (.swnote)"),
            tr(vi, "Atomic zero-lag background save & automatic crash recovery", "Lưu nguyên tử chạy nền không giật bút & tự khôi phục khi tắt đột ngột"),
            switch_anim_[6], kSetAutoSave
        );
        r.draw_line(rx + 14.0f, y + 54.0f, rx + rw - 14.0f, y + 54.0f, thm.divider, 0.8f);
        draw_toggle_in_group(
            y + 56.0f,
            tr(vi, "Pen-Only Palm Rejection", "Chống chạm tay (chỉ viết bằng bút)"),
            tr(vi, "Ignore finger touch drawing while keeping 2-finger pinch & pan", "Bỏ qua chạm tay khi viết nhưng vẫn giữ thu phóng 2 ngón"),
            switch_anim_[4], kSetPalmRejection
        );
        r.draw_line(rx + 14.0f, y + 108.0f, rx + rw - 14.0f, y + 108.0f, thm.divider, 0.8f);

        const float half_w = (rw - 40.0f) * 0.5f;
        const RectF fit_rc{rx + 14.0f, y + 120.0f, half_w, 34.0f};
        const RectF z100_rc{rx + 14.0f + half_w + 12.0f, y + 120.0f, half_w, 34.0f};
        popover_hits_.push_back({fit_rc, kSetFitWidth, 0});
        popover_hits_.push_back({z100_rc, kSetZoom100, 0});
        r.fill_rounded_rect(fit_rc, 8.0f, fit_rc.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.card_bg);
        r.stroke_rounded_rect(fit_rc, 8.0f, thm.divider, 1.0f);
        r.draw_text(tr(vi, "Fit Page Width", "Vừa chiều ngang trang"), fit_rc, 12.0f, thm.text_primary, true, 1);
        r.fill_rounded_rect(z100_rc, 8.0f, z100_rc.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.card_bg);
        r.stroke_rounded_rect(z100_rc, 8.0f, thm.divider, 1.0f);
        r.draw_text(tr(vi, "Reset Zoom (100%)", "Đặt lại phóng 100%"), z100_rc, 12.0f, thm.text_primary, true, 1);
        y += 182.0f;

        r.draw_text(tr(vi, "SAVE & EXPORT (.SWNOTE · PDF · XOPP · PNG)", "LƯU & XUẤT (.SWNOTE · PDF · XOPP · PNG)"),
            {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 20.0f;
        draw_group_box(y, 152.0f);

        auto draw_export_btn = [&](RectF rc, const char* label, int kind, bool primary) {
            popover_hits_.push_back({rc, kind, 0});
            const bool hov = rc.contains(hover_sx_, hover_sy_);
            if (primary) {
                r.fill_rounded_rect(rc, 8.0f, hov ? thm.accent_hover : thm.accent);
                r.draw_text(label, rc, 11.8f, {1, 1, 1, 1}, true, 1);
            } else {
                r.fill_rounded_rect(rc, 8.0f, hov ? thm.hover_bg : thm.card_bg);
                r.stroke_rounded_rect(rc, 8.0f, thm.divider, 1.0f);
                r.draw_text(label, rc, 11.8f, thm.text_primary, true, 1);
            }
        };

        draw_export_btn({rx + 14.0f, y + 12.0f, half_w, 34.0f}, tr(vi, "Save Swift Note (.swnote)", "Lưu Swift Note (.swnote)"), kSetSaveSwnote, true);
        draw_export_btn({rx + 14.0f + half_w + 12.0f, y + 12.0f, half_w, 34.0f}, tr(vi, "Export Vector PDF (Print)", "Xuất PDF Vector (In ấn)"), kSetExportPdfWhite, false);
        draw_export_btn({rx + 14.0f, y + 58.0f, half_w, 34.0f}, tr(vi, "Export Blackboard PDF", "Xuất PDF Bảng đen"), kSetExportPdfBlackboard, false);
        draw_export_btn({rx + 14.0f + half_w + 12.0f, y + 58.0f, half_w, 34.0f}, tr(vi, "Save Xournal++ (.xopp)", "Lưu Xournal++ (.xopp)"), kSetExportXopp, false);
        draw_export_btn({rx + 14.0f, y + 104.0f, half_w, 34.0f}, tr(vi, "Export Editable PNG", "Xuất PNG nền trắng"), kSetExportWhitePng, false);
        draw_export_btn({rx + 14.0f + half_w + 12.0f, y + 104.0f, half_w, 34.0f}, tr(vi, "Export Blackboard PNG", "Xuất PNG Bảng đen"), kSetExportBlackboardPng, false);
    }
}

bool SwiftNoteApp::handle_settings_modal_click(float sx, float sy) {
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);

    if (settings_tab_ == SettingsTab::PensInk && dwell_slider_rect_.contains(sx, sy)) {
        dragging_dwell_slider_ = true;
        return handle_settings_modal_drag(sx, sy);
    }

    for (const auto& h : popover_hits_) {
        if (!h.rect.contains(sx, sy)) continue;
        switch (h.kind) {
        case kSetClose:
            open_flyout_ = FlyoutKind::None;
            rebinding_shortcut_idx_ = -1;
            return true;
        case kSetTab:
            settings_tab_ = static_cast<SettingsTab>(std::clamp(h.arg, 0, 3));
            rebinding_shortcut_idx_ = -1;
            return true;
        case kSetLayout:
            sn_settings_set_toolbar_layout(engine_, static_cast<uint32_t>(h.arg));
            save_settings();
            layout_toolbar();
            clamp_camera();
            return true;
        case kSetTheme:
            sn_settings_set_ui_theme(engine_, static_cast<uint32_t>(h.arg));
            save_settings();
            sync_titlebar_theme();
            return true;
        case kSetBlackboard:
            action_toggle_blackboard();
            return true;
        case kSetFocusMode:
            action_toggle_focus_mode();
            return true;
        case kSetSidebarMode:
            sidebar_mode_ = static_cast<SidebarMode>(std::clamp(h.arg, 0, 2));
            update_sidebar_target();
            return true;
        case kSetLanguage:
            sn_settings_set_language(engine_, static_cast<uint32_t>(std::clamp(h.arg, 0, 1)));
            save_settings();
            show_toast(h.arg == 1 ? "Đã chuyển sang Tiếng Việt" : "Switched to English", 1500);
            return true;
        case kSetHoldToShape:
            sn_settings_set_hold_to_shape(engine_, !ts.hold_to_shape_enabled, ts.hold_to_shape_ms);
            save_settings();
            return true;
        case kSetStabilizer:
            sn_tool_set_stabilizer(engine_, static_cast<uint32_t>(h.arg));
            save_settings();
            return true;
        case kSetBackToPen:
            sn_tool_set_back_to_pen(engine_, !ts.back_to_pen_after_erase);
            save_settings();
            return true;
        case kSetShortcutRow:
            rebinding_shortcut_idx_ = (rebinding_shortcut_idx_ == h.arg) ? -1 : h.arg;
            return true;
        case kSetShortcutReset: {
            SnShortcuts def{'I', 'E', 'S', 'L', 'G', 'T', 'K', 'R', 'P', 'B', 'N', '\t', 'F'};
            sn_settings_set_shortcuts(engine_, def);
            save_settings();
            rebinding_shortcut_idx_ = -1;
            show_toast(tr(is_vi(), "Shortcuts reset to defaults", "Đã khôi phục phím tắt mặc định"), 1600);
            return true;
        }
        case kSetPalmRejection:
            sn_settings_set_palm_rejection(engine_, !ts.pen_only_palm_rejection);
            save_settings();
            return true;
        case kSetAutoSave:
            sn_settings_set_auto_save(engine_, !ts.auto_save_enabled);
            save_settings();
            show_toast(
                !ts.auto_save_enabled
                    ? tr(is_vi(), "Background Auto-Save enabled", "Đã bật Tự động lưu nền (.swnote)")
                    : tr(is_vi(), "Background Auto-Save paused", "Đã tạm tắt Tự động lưu nền"),
                1500
            );
            return true;
        case kSetFitWidth:
            fit_width_initially();
            update_sidebar_target();
            clamp_camera();
            open_flyout_ = FlyoutKind::None;
            return true;
        case kSetZoom100:
            camera_.zoom = 1.0;
            camera_.scroll_x = 0.0;
            update_sidebar_target();
            clamp_camera();
            open_flyout_ = FlyoutKind::None;
            return true;
        case kSetSaveSwnote:
            open_flyout_ = FlyoutKind::None;
            action_save_swnote(true);
            return true;
        case kSetExportPdfWhite:
            open_flyout_ = FlyoutKind::None;
            action_export_pdf(false);
            return true;
        case kSetExportPdfBlackboard:
            open_flyout_ = FlyoutKind::None;
            action_export_pdf(true);
            return true;
        case kSetExportXopp:
            open_flyout_ = FlyoutKind::None;
            action_save_xopp(true);
            return true;
        case kSetExportWhitePng:
            open_flyout_ = FlyoutKind::None;
            action_save_png_themed(true, false);
            return true;
        case kSetExportBlackboardPng:
            open_flyout_ = FlyoutKind::None;
            action_save_png_themed(true, true);
            return true;
        default:
            break;
        }
    }
    return true;
}

bool SwiftNoteApp::handle_settings_modal_drag(float sx, float /*sy*/) {
    if (!dragging_dwell_slider_ || dwell_slider_rect_.w <= 1.0f) return false;
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    const float t = clamp_f((sx - dwell_slider_rect_.x) / dwell_slider_rect_.w, 0.0f, 1.0f);
    const uint32_t ms = static_cast<uint32_t>(std::round((220.0f + t * 480.0f) / 10.0f) * 10.0f);
    sn_settings_set_hold_to_shape(engine_, ts.hold_to_shape_enabled, ms);
    return true;
}

bool SwiftNoteApp::handle_settings_rebind_key(uint32_t vk) {
    if (rebinding_shortcut_idx_ < 0 || rebinding_shortcut_idx_ >= 12) return false;
    if (vk == 0x1B) {
        rebinding_shortcut_idx_ = -1;
        return true;
    }

    uint8_t ch = 0;
    if (vk == 0x09) {
        ch = '\t';
    } else if (vk >= 'A' && vk <= 'Z') {
        ch = static_cast<uint8_t>(vk);
    } else {
        return false;
    }

    SnShortcuts sc{};
    sn_settings_get_shortcuts(engine_, &sc);
    const uint8_t prev = sc.*(kShortcutRows[rebinding_shortcut_idx_].field);

    for (int i = 0; i < 12; ++i) {
        if (i != rebinding_shortcut_idx_ && sc.*(kShortcutRows[i].field) == ch) {
            sc.*(kShortcutRows[i].field) = prev;
        }
    }
    sc.*(kShortcutRows[rebinding_shortcut_idx_].field) = ch;
    sn_settings_set_shortcuts(engine_, sc);
    save_settings();
    rebinding_shortcut_idx_ = -1;
    show_toast(tr(is_vi(), "Shortcut updated", "Đã cập nhật phím tắt"), 1300);
    return true;
}

} // namespace swiftnote
