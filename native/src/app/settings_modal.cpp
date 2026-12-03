#include "swiftnote/app.hpp"
#include "swiftnote/i18n.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace swiftnote {

namespace {

constexpr float kModalW = 684.0f;
constexpr float kModalH = 604.0f;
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
    kSetNibPrediction,
    kSetScribbleErase,
    kSetLaserSpotlight,
    kSetStabilizer,
    kSetBackToPen,
    kSetShortcutRow,
    kSetShortcutReset,
    kSetPalmRejection,
    kSetAutoSave,
    kSetLatexAutoRender,
    kSetAudioInkSync,
    kSetFitWidth,
    kSetZoom100,
    kSetSaveSwnote,
    kSetExportPdfWhite,
    kSetExportPdfBlackboard,
    kSetExportXopp,
    kSetExportWhitePng,
    kSetExportBlackboardPng,
    kSetVaultPickFolder,
    kSetVaultCloudPreset,
    kSetVaultConflictSafe,
    kSetVaultAutoLock,
    kSetVaultEncryptDoc,
    kSetVaultChangePass,
    kSetVaultLockNow,
    kSetVaultDisableEnc,
    kSecClose,
    kSecFieldA,
    kSecFieldB,
    kSecToggleReveal,
    kSecToggleRecovery,
    kSecSubmit,
    kSecCopyRecovery,
    kUnsavedSave,
    kUnsavedDiscard,
    kUnsavedCancel,
    kSetHighContrast,
    kSetReducedMotion,
    kSetUiScale,
    kSetLinuxRenderer,
    kSetUpdateAction,
};

struct ShortcutRowDef {
    const char* en;
    const char* vn;
    uint8_t SnShortcuts::* field;
};

constexpr ShortcutRowDef kShortcutRows[13] = {
    {"Pen Tool",        "Công cụ Bút",      &SnShortcuts::pen},
    {"Eraser",          "Cục tẩy",          &SnShortcuts::eraser},
    {"Select Tool",     "Chọn đối tượng",   &SnShortcuts::select},
    {"Lasso Select",    "Chọn tự do Lasso", &SnShortcuts::lasso},
    {"STEM & 3D Shape", "Hình học & 3D",    &SnShortcuts::shape},
    {"Text Box",        "Khung văn bản",    &SnShortcuts::text},
    {"Vertical Spacer", "Dãn dòng dọc",     &SnShortcuts::spacer},
    {"Toggle Ruler",    "Hiện/Ẩn thước",    &SnShortcuts::ruler},
    {"Laser Pointer",   "Đèn chỉ Laser",    &SnShortcuts::laser},
    {"Blackboard",      "Bảng đen",         &SnShortcuts::blackboard},
    {"Add New Page",    "Thêm trang mới",   &SnShortcuts::add_page},
    {"Focus Mode",      "Chế độ Tập trung", &SnShortcuts::focus_mode},
    {"Fullscreen",      "Toàn màn hình",    &SnShortcuts::fullscreen},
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

bool ends_with_swnote_ci(const std::string& path) {
    if (path.size() < 7) return false;
    const char* ext = ".swnote";
    const size_t off = path.size() - 7;
    for (size_t i = 0; i < 7; ++i) {
        char a = path[off + i];
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
        if (a != ext[i]) return false;
    }
    return true;
}

void append_utf8_cp(std::string& dst, uint32_t cp) {
    if (cp <= 0x7Fu) {
        dst.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        dst.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        dst.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        dst.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        dst.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        dst.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        dst.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

void pop_utf8_char(std::string& s) {
    while (!s.empty()) {
        const unsigned char b = static_cast<unsigned char>(s.back());
        s.pop_back();
        if ((b & 0xC0u) != 0x80u) break;
    }
}

std::string mask_secret_utf8(const std::string& s) {
    size_t chars = 0;
    for (unsigned char b : s) {
        if ((b & 0xC0u) != 0x80u) ++chars;
    }
    std::string out;
    out.reserve(chars * 3);
    for (size_t i = 0; i < chars; ++i) {
        out += "\xE2\x80\xA2"; // U+2022 bullet
    }
    return out;
}

std::string basename_utf8_modal(const std::string& p) {
    const size_t pos = p.find_last_of("\\/");
    return (pos == std::string::npos) ? p : p.substr(pos + 1);
}

} // namespace

void SwiftNoteApp::render_settings_modal(IGpuRenderer& r) {
    popover_hits_.clear();
    const bool dark_ui = effective_dark_ui();
    const bool vi = is_vi();
    const UiTheme thm = current_ui_theme();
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
#ifndef SN_VERSION_STR
#define SN_VERSION_STR "0.9.7"
#endif
    r.draw_text("Swift note S", {brand_sq.right() + 10.0f, card.y + 17.0f, kNavW - 62.0f, 16.0f}, 13.0f, thm.text_primary, true, 0);
    r.draw_text(
        vi ? ("Phiên bản " SN_VERSION_STR) : ("Version " SN_VERSION_STR),
        {brand_sq.right() + 10.0f, card.y + 33.0f, kNavW - 62.0f, 14.0f}, 10.4f, thm.text_secondary, false, 0
    );

    // Sliding Apple-blue active selection pill behind the 6 nav tabs!
    const float nav_top = card.y + 68.0f;
    const float nav_stride = 38.0f;
    const RectF active_pill{card.x + 12.0f, nav_top + settings_tab_anim_ * nav_stride, kNavW - 24.0f, 34.0f};
    r.fill_rounded_rect(active_pill, 8.0f, thm.accent);

    struct NavDef { const char* en; const char* vn; ToolbarIcon icon; };
    const NavDef navs[6] = {
        {"Appearance",      "Giao diện",         ToolbarIcon::Color},
        {"Pens & Ink",      "Bút & Mực",         ToolbarIcon::PenNib},
        {"Shortcuts",       "Phím tắt",          ToolbarIcon::Keyboard},
        {"Canvas",          "Trang & Xuất",      ToolbarIcon::Canvas},
        {"Vault & Security","Kho lưu & Bảo mật", ToolbarIcon::Save},
        {"Accessibility",   "Trợ năng & GPU",    ToolbarIcon::Settings},
    };
    for (int t = 0; t < 6; ++t) {
        const RectF tr_rc{card.x + 12.0f, nav_top + t * nav_stride, kNavW - 24.0f, 34.0f};
        popover_hits_.push_back({tr_rc, kSetTab, t});
        const bool sel = (static_cast<int>(settings_tab_) == t);
        if (!sel && tr_rc.contains(hover_sx_, hover_sy_)) {
            r.fill_rounded_rect(tr_rc, 8.0f, thm.hover_bg);
        }
        const ColorF fg = sel ? ColorF{1, 1, 1, 1} : thm.text_primary;
        r.draw_icon(navs[t].icon, {tr_rc.x + 10.0f, tr_rc.y + 8.5f, 17.0f, 17.0f}, sel ? fg : thm.text_secondary, sel);
        r.draw_text(vi ? navs[t].vn : navs[t].en, {tr_rc.x + 34.0f, tr_rc.y, tr_rc.w - 40.0f, tr_rc.h}, 12.2f, fg, sel, 0);
    }

    // Footer build & license tag in left sidebar
#ifdef _WIN32
    r.draw_text("Direct2D 1.3 · .swnote", {card.x + 18.0f, card.bottom() - 34.0f, kNavW - 36.0f, 14.0f}, 10.5f, thm.text_secondary, false, 0);
#else
    r.draw_text("GTK4 GPU/Cairo · .swnote", {card.x + 18.0f, card.bottom() - 34.0f, kNavW - 36.0f, 14.0f}, 10.5f, thm.text_secondary, false, 0);
#endif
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

        if (host_.check_for_updates) {
            y += 116.0f;
            r.draw_text(tr(vi, "SOFTWARE UPDATE", "CẬP NHẬT PHẦN MỀM"), {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
            y += 20.0f;
            draw_group_box(y, 54.0f);

            const UpdateStatus ust = current_update_status();
            std::string title_txt = std::string("Swift note S v") + SN_VERSION_STR;
            std::string sub_txt;
            std::string btn_txt;
            bool        btn_primary = false;
            bool        btn_busy = false;

            switch (ust.state) {
            case UpdateState::Checking:
                sub_txt = tr(vi, "Checking for updates...", "Đang kiểm tra bản cập nhật...");
                btn_txt = tr(vi, "Checking...", "Đang kiểm tra...");
                btn_busy = true;
                break;
            case UpdateState::Downloading: {
                const int pct = static_cast<int>(std::round(ust.download_progress * 100.0f));
                sub_txt = vi
                    ? ("Đang tải bản v" + ust.latest_version + " (" + std::to_string(pct) + "%)...")
                    : ("Downloading v" + ust.latest_version + " (" + std::to_string(pct) + "%)...");
                btn_txt = tr(vi, "Downloading...", "Đang tải...");
                btn_busy = true;
                break;
            }
            case UpdateState::ReadyToInstall:
                sub_txt = vi
                    ? ("Bản v" + ust.latest_version + " đã tải xong và xác thực SHA-256")
                    : ("v" + ust.latest_version + " downloaded & SHA-256 verified");
                btn_txt = tr(vi, "Restart to Update", "Khởi động lại");
                btn_primary = true;
                break;
            case UpdateState::AvailablePortable:
                sub_txt = vi
                    ? ("Có bản mới v" + ust.latest_version + " (bản Portable)")
                    : ("v" + ust.latest_version + " available (Portable build)");
                btn_txt = tr(vi, "Open Download", "Mở trang tải");
                btn_primary = true;
                break;
            case UpdateState::UpToDate:
                sub_txt = tr(vi, "You are on the latest version", "Bạn đang dùng phiên bản mới nhất");
                btn_txt = tr(vi, "Check for Updates", "Kiểm tra cập nhật");
                break;
            case UpdateState::Error:
                sub_txt = vi
                    ? ("Không thể kiểm tra (" + ust.error_message + ")")
                    : ("Check failed (" + ust.error_message + ")");
                btn_txt = tr(vi, "Retry", "Thử lại");
                break;
            case UpdateState::Idle:
            default:
                sub_txt = tr(vi, "Auto-checks GitHub Releases on startup", "Tự kiểm tra GitHub Releases khi mở ứng dụng");
                btn_txt = tr(vi, "Check for Updates", "Kiểm tra cập nhật");
                break;
            }

            r.draw_text(title_txt, {rx + 14.0f, y + 7.0f, rw - 178.0f, 18.0f}, 12.2f, thm.text_primary, true, 0);
            r.draw_text(sub_txt, {rx + 14.0f, y + 27.0f, rw - 178.0f, 16.0f}, 10.6f, thm.text_secondary, false, 0);

            const RectF ubtn{rx + rw - 156.0f, y + 11.0f, 142.0f, 32.0f};
            if (!btn_busy) {
                popover_hits_.push_back({ubtn, kSetUpdateAction, 0});
            }
            const bool hov = !btn_busy && ubtn.contains(hover_sx_, hover_sy_);
            if (btn_primary) {
                r.fill_rounded_rect(ubtn, 8.0f, hov ? thm.accent_hover : thm.accent);
                r.draw_text(btn_txt, ubtn, 11.5f, {1, 1, 1, 1}, true, 1);
            } else {
                r.fill_rounded_rect(ubtn, 8.0f, hov ? thm.hover_bg : thm.card_bg);
                r.stroke_rounded_rect(ubtn, 8.0f, thm.divider, 1.0f);
                r.draw_text(btn_txt, ubtn, 11.5f, btn_busy ? thm.text_disabled : thm.text_primary, true, 1);
            }
        }
    } else if (settings_tab_ == SettingsTab::PensInk) {
        SnInkPrefs ip{};
        sn_ink_prefs_get(engine_, &ip);

        // Group 1: Stylus Feel, Nib Prediction, Scribble-to-Erase & Pressure Curve Gamma
        r.draw_text(tr(vi, "STYLUS & PRESSURE CURVE", "BÚT CẢM ỨNG & LỰC NHẤN"), {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 18.0f;
        draw_group_box(y, 166.0f);
        draw_toggle_in_group(
            y + 2.0f,
            tr(vi, "Nib Prediction (Zero-Lag Preview)", "Dự đoán đầu ngòi (Nib Prediction)"),
            tr(vi, "1–2 frame damped wet-ink look-ahead; 0.00px wet-to-dry shift", "Bù độ trễ 1–2 khung hình trên mực ướt; giữ nguyên nét gốc 100%"),
            switch_anim_[10], kSetNibPrediction
        );
        r.draw_line(rx + 14.0f, y + 51.0f, rx + rw - 14.0f, y + 51.0f, thm.divider, 0.8f);
        draw_toggle_in_group(
            y + 53.0f,
            tr(vi, "Scribble-to-Erase Gesture", "Gạch nguệch ngoạc để tẩy (Scribble-to-Erase)"),
            tr(vi, "Scratch rapidly over ink to erase atomically (never fires on blank paper)", "Gạch zic-zac nhanh đè lên chữ để tẩy tức thì (không xóa nhầm giấy trắng)"),
            switch_anim_[11], kSetScribbleErase
        );
        r.draw_line(rx + 14.0f, y + 102.0f, rx + rw - 14.0f, y + 102.0f, thm.divider, 0.8f);

        // Pressure Curve Gamma slider + miniature live curve plot!
        char glbl[96]{};
        const char* gfeel = (ip.pressure_gamma < 0.85f)
            ? tr(vi, "Soft", "Nhẹ tay")
            : (ip.pressure_gamma > 1.20f ? tr(vi, "Firm", "Nặng tay") : tr(vi, "Natural", "Tự nhiên"));
        std::snprintf(glbl, sizeof(glbl), "%s  ·  %.2f (%s)", tr(vi, "Pressure Curve Gamma", "Độ cong lực nhấn (Gamma)"), ip.pressure_gamma, gfeel);
        r.draw_text(glbl, {rx + 14.0f, y + 108.0f, rw - 120.0f, 18.0f}, 11.8f, thm.text_primary, true, 0);
        gamma_slider_rect_ = {rx + 14.0f, y + 130.0f, rw - 124.0f, 24.0f};
        const float gt = clamp_f((ip.pressure_gamma - 0.40f) / 1.80f, 0.0f, 1.0f);
        r.fill_rounded_rect({gamma_slider_rect_.x, gamma_slider_rect_.y + 10.0f, gamma_slider_rect_.w, 4.0f}, 2.0f, thm.divider);
        r.fill_rounded_rect({gamma_slider_rect_.x, gamma_slider_rect_.y + 10.0f, gamma_slider_rect_.w * gt, 4.0f}, 2.0f, thm.accent);
        r.fill_circle(gamma_slider_rect_.x + gamma_slider_rect_.w * gt, gamma_slider_rect_.y + 12.0f, 8.0f, {1, 1, 1, 1});
        r.stroke_circle(gamma_slider_rect_.x + gamma_slider_rect_.w * gt, gamma_slider_rect_.y + 12.0f, 8.0f, thm.accent, 1.8f);

        // Miniature Pressure Gamma Curve Box (right side)
        const RectF gbox{rx + rw - 96.0f, y + 110.0f, 82.0f, 46.0f};
        r.fill_rounded_rect(gbox, 6.0f, thm.card_bg);
        r.stroke_rounded_rect(gbox, 6.0f, thm.divider, 0.9f);
        r.draw_line(gbox.x + 6.0f, gbox.bottom() - 6.0f, gbox.right() - 6.0f, gbox.y + 6.0f, thm.divider, 0.9f, true);
        Vec2 curve_pts[17]{};
        const float gw_inner = gbox.w - 12.0f;
        const float gh_inner = gbox.h - 12.0f;
        for (int i = 0; i <= 16; ++i) {
            const float px = static_cast<float>(i) / 16.0f;
            const float py = std::pow(px, 0.85f * clamp_f(ip.pressure_gamma, 0.40f, 2.20f));
            curve_pts[i] = {gbox.x + 6.0f + px * gw_inner, gbox.bottom() - 6.0f - py * gh_inner};
        }
        r.draw_polyline(curve_pts, 17, thm.accent, 2.0f, false, false);
        y += 176.0f;

        // Group 2: Geometry Assist & Teaching Laser
        r.draw_text(tr(vi, "GEOMETRY & PRESENTATION", "HỖ TRỢ HÌNH HỌC & TRÌNH CHIẾU"), {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 18.0f;
        draw_group_box(y, 152.0f);
        draw_toggle_in_group(
            y + 2.0f,
            tr(vi, "Hold-to-Shape", "Giữ bút để nắn hình (Hold-to-Shape)"),
            tr(vi, "Pause briefly at stroke end to snap lines, circles & crisp 90° boxes", "Giữ nhẹ cuối nét để tự động nắn đoạn thẳng, hình tròn & góc vuông 90°"),
            switch_anim_[2], kSetHoldToShape
        );
        r.draw_line(rx + 14.0f, y + 51.0f, rx + rw - 14.0f, y + 51.0f, thm.divider, 0.8f);

        char dlbl[80]{};
        std::snprintf(dlbl, sizeof(dlbl), "%s  ·  %u ms", tr(vi, "Hold Dwell Delay", "Thời gian giữ nắn hình"), ts.hold_to_shape_ms);
        r.draw_text(dlbl, {rx + 14.0f, y + 57.0f, rw - 28.0f, 16.0f}, 11.6f, thm.text_primary, false, 0);
        dwell_slider_rect_ = {rx + 14.0f, y + 74.0f, rw - 28.0f, 22.0f};
        r.fill_rounded_rect({dwell_slider_rect_.x, dwell_slider_rect_.y + 9.0f, dwell_slider_rect_.w, 4.0f}, 2.0f, thm.divider);
        const float dt = clamp_f((static_cast<float>(ts.hold_to_shape_ms) - 220.0f) / 480.0f, 0.0f, 1.0f);
        r.fill_rounded_rect({dwell_slider_rect_.x, dwell_slider_rect_.y + 9.0f, dwell_slider_rect_.w * dt, 4.0f}, 2.0f, thm.accent);
        r.fill_circle(dwell_slider_rect_.x + dwell_slider_rect_.w * dt, dwell_slider_rect_.y + 11.0f, 7.8f, {1, 1, 1, 1});
        r.stroke_circle(dwell_slider_rect_.x + dwell_slider_rect_.w * dt, dwell_slider_rect_.y + 11.0f, 7.8f, thm.accent, 1.8f);
        r.draw_line(rx + 14.0f, y + 100.0f, rx + rw - 14.0f, y + 100.0f, thm.divider, 0.8f);
        draw_toggle_in_group(
            y + 102.0f,
            tr(vi, "Laser Spotlight Mode (P)", "Chế độ Đèn rọi Laser (P)"),
            tr(vi, "Dim surrounding canvas around laser cursor for lectures & demos", "Làm dịu vùng xung quanh con trỏ laser để giảng bài & thuyết trình"),
            switch_anim_[12], kSetLaserSpotlight
        );
        y += 162.0f;

        // Group 3: Stabilizer & Eraser
        r.draw_text(tr(vi, "STABILIZER & ERASER", "LÀM MƯỢT NÉT & TẨY"), {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 18.0f;
        draw_group_box(y, 122.0f);
        r.draw_text(tr(vi, "Cusp-Preserving Stabilizer", "Bộ chống rung giữ góc nhọn"), {rx + 14.0f, y + 8.0f, rw - 28.0f, 18.0f}, 12.0f, thm.text_primary, true, 0);
        const char* stabs_en[4] = {"Off (Raw 240Hz)", "Light", "Medium", "Strong"};
        const char* stabs_vi[4] = {"Tắt (240Hz)", "Nhẹ", "Vừa", "Mạnh"};
        draw_animated_segmented(
            {rx + 14.0f, y + 30.0f, rw - 28.0f, 30.0f},
            seg_anim_[3], 4, static_cast<int>(ts.stabilizer_preset),
            vi ? stabs_vi : stabs_en, kSetStabilizer, 11.2f
        );
        r.draw_line(rx + 14.0f, y + 68.0f, rx + rw - 14.0f, y + 68.0f, thm.divider, 0.8f);
        draw_toggle_in_group(
            y + 71.0f,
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
        for (int i = 0; i < 13; ++i) {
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
        y += 174.0f;

        r.draw_text(tr(vi, "STEM MATH & AUDIO SYNC", "TOÁN LATEX & ÂM THANH ĐỒNG BỘ"),
            {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 18.0f;
        draw_group_box(y, 104.0f);
        draw_toggle_in_group(
            y + 2.0f,
            tr(vi, "Auto-Render LaTeX Math ($...$)", "Tự động hiển thị công thức LaTeX ($...$)"),
            tr(vi, "Typeset inline & block math offline; double-click text to edit raw LaTeX", "Dịch công thức Toán ngoại tuyến trong khung chữ & PDF; nhấp đúp để sửa mã gốc"),
            switch_anim_[13], kSetLatexAutoRender
        );
        r.draw_line(rx + 14.0f, y + 52.0f, rx + rw - 14.0f, y + 52.0f, thm.divider, 0.8f);
        draw_toggle_in_group(
            y + 54.0f,
            tr(vi, "Audio Sync Ink Highlight", "Phát sáng nét mực theo giọng giảng"),
            tr(vi, "Glow strokes written at the current timestamp during lecture audio playback", "Làm nổi bật nét viết đúng thời điểm khi phát lại ghi âm bài giảng"),
            switch_anim_[14], kSetAudioInkSync
        );
        y += 114.0f;

        r.draw_text(tr(vi, "SAVE & EXPORT (.SWNOTE · PDF · XOPP · PNG)", "LƯU & XUẤT (.SWNOTE · PDF · XOPP · PNG)"),
            {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 18.0f;
        draw_group_box(y, 146.0f);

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

        draw_export_btn({rx + 14.0f, y + 10.0f, half_w, 34.0f}, tr(vi, "Save Swift note (.swnote)", "Lưu Swift note (.swnote)"), kSetSaveSwnote, true);
        draw_export_btn({rx + 14.0f + half_w + 12.0f, y + 10.0f, half_w, 34.0f}, tr(vi, "Export Vector PDF (Print)", "Xuất PDF Vector (In ấn)"), kSetExportPdfWhite, false);
        draw_export_btn({rx + 14.0f, y + 54.0f, half_w, 34.0f}, tr(vi, "Export Blackboard PDF", "Xuất PDF Bảng đen"), kSetExportPdfBlackboard, false);
        draw_export_btn({rx + 14.0f + half_w + 12.0f, y + 54.0f, half_w, 34.0f}, tr(vi, "Save Xournal++ (.xopp)", "Lưu Xournal++ (.xopp)"), kSetExportXopp, false);
        draw_export_btn({rx + 14.0f, y + 98.0f, half_w, 34.0f}, tr(vi, "Export Editable PNG", "Xuất PNG nền trắng"), kSetExportWhitePng, false);
        draw_export_btn({rx + 14.0f + half_w + 12.0f, y + 98.0f, half_w, 34.0f}, tr(vi, "Export Blackboard PNG", "Xuất PNG Bảng đen"), kSetExportBlackboardPng, false);
    } else if (settings_tab_ == SettingsTab::VaultSecurity) {
        SnVaultSettings vs{};
        sn_vault_get_settings(engine_, &vs);
        char vbuf[512]{};
        sn_vault_get_dir(engine_, vbuf, sizeof(vbuf));
        const std::string cur_vault = vbuf;

        // 1. Vault & Cloud Sync Folder (User-configurable: Local / OneDrive / Google Drive / Custom)
        r.draw_text(tr(vi, "NOTEBOOK VAULT & CLOUD SYNC FOLDER", "THƯ MỤC KHO SỔ & ĐỒNG BỘ ĐÁM MÂY"),
            {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 20.0f;
        draw_group_box(y, 128.0f);

        // Current path pill + Browse button
        const RectF path_box{rx + 14.0f, y + 12.0f, rw - 118.0f, 32.0f};
        r.fill_rounded_rect(path_box, 7.0f, thm.card_bg);
        r.stroke_rounded_rect(path_box, 7.0f, thm.divider, 1.0f);
        std::string shown_path = cur_vault;
        if (shown_path.size() > 44) {
            shown_path = "..." + shown_path.substr(shown_path.size() - 41);
        }
        r.draw_text(shown_path, {path_box.x + 10.0f, path_box.y, path_box.w - 16.0f, path_box.h}, 11.4f, thm.text_primary, false, 0);

        const RectF browse_btn{path_box.right() + 8.0f, y + 12.0f, 82.0f, 32.0f};
        popover_hits_.push_back({browse_btn, kSetVaultPickFolder, 0});
        r.fill_rounded_rect(browse_btn, 7.0f, browse_btn.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.card_bg);
        r.stroke_rounded_rect(browse_btn, 7.0f, thm.divider, 1.0f);
        r.draw_text(tr(vi, "Browse...", "Chọn..."), browse_btn, 11.8f, thm.text_primary, true, 1);

        // Quick-pick detected cloud folders (Local / OneDrive / Google Drive)
        r.draw_text(tr(vi, "Quick Select (Detected on this PC):", "Chọn nhanh (Tự nhận diện trên máy):"),
            {rx + 14.0f, y + 52.0f, rw - 28.0f, 16.0f}, 10.8f, thm.text_secondary, false, 0);

        const size_t n_cloud = std::min<size_t>(cloud_folders_.size(), 3);
        const float chip_gap = 8.0f;
        const float chip_w = n_cloud > 0
            ? (rw - 28.0f - chip_gap * static_cast<float>(n_cloud - 1)) / static_cast<float>(n_cloud)
            : (rw - 28.0f);
        for (size_t i = 0; i < n_cloud; ++i) {
            const RectF chip{rx + 14.0f + static_cast<float>(i) * (chip_w + chip_gap), y + 74.0f, chip_w, 34.0f};
            const bool active = (cloud_folders_[i].path == cur_vault);
            popover_hits_.push_back({chip, kSetVaultCloudPreset, static_cast<int>(i)});
            if (active) {
                r.fill_rounded_rect(chip, 8.0f, thm.accent);
                r.draw_text(cloud_folders_[i].label, chip, 11.6f, {1, 1, 1, 1}, true, 1);
            } else {
                r.fill_rounded_rect(chip, 8.0f, chip.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.card_bg);
                r.stroke_rounded_rect(chip, 8.0f, thm.divider, 1.0f);
                r.draw_text(cloud_folders_[i].label, chip, 11.6f, thm.text_primary, true, 1);
            }
        }
        y += 144.0f;

        // 2. User-customizable Sync & Security Switches
        r.draw_text(tr(vi, "SYNC & PRIVACY OPTIONS", "TÙY CHỌN ĐỒNG BỘ & QUYỀN RIÊNG TƯ"),
            {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 20.0f;
        draw_group_box(y, 102.0f);

        // Switch 1: Cloud Conflict-Safe Save
        draw_toggle_in_group(
            y + 2.0f,
            tr(vi, "Cloud Conflict-Safe Save (OneDrive / GDrive)", "Chống xung đột đám mây (OneDrive / GDrive)"),
            tr(vi, "Creates a safe copy if another device modified the file", "Tự tạo bản sao an toàn nếu máy khác vừa sửa tệp"),
            switch_anim_[8],
            kSetVaultConflictSafe
        );
        r.draw_line(rx + 14.0f, y + 51.0f, rx + rw - 14.0f, y + 51.0f, thm.divider, 1.0f, false);

        // Switch 2: Auto-lock encrypted notes on minimize
        draw_toggle_in_group(
            y + 52.0f,
            tr(vi, "Auto-Lock Encrypted Notes on Minimize", "Tự khóa sổ mã hóa khi thu nhỏ cửa sổ"),
            tr(vi, "Saves, wipes keys from RAM, and clears canvas", "Lưu tự động, xóa khóa khỏi RAM và làm trống trang"),
            switch_anim_[9],
            kSetVaultAutoLock
        );
        y += 118.0f;

        // 3. Current Document End-to-End Encryption (Zero-Knowledge AES-256-GCM)
        const bool is_enc = sn_doc_is_encrypted(engine_);
        r.draw_text(tr(vi, "CURRENT NOTE ENCRYPTION (ZERO-KNOWLEDGE E2EE)", "MÃ HÓA ĐẦU CUỐI SỔ HIỆN TẠI (AES-256-GCM)"),
            {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 20.0f;
        draw_group_box(y, 108.0f);

        const ColorF badge_bg = is_enc
            ? ColorF{0.10f, 0.56f, 0.34f, dark_ui ? 0.28f : 0.14f}
            : (dark_ui ? ColorF{1.0f, 1.0f, 1.0f, 0.08f} : ColorF{0.0f, 0.0f, 0.0f, 0.06f});
        const ColorF badge_fg = is_enc ? ColorF{0.15f, 0.72f, 0.44f, 1.0f} : thm.text_secondary;
        const RectF status_pill{rx + 14.0f, y + 12.0f, rw - 28.0f, 30.0f};
        r.fill_rounded_rect(status_pill, 7.0f, badge_bg);
        r.draw_text(
            is_enc
                ? tr(vi, "Protected · Argon2id + AES-256-GCM Per-Shard E2EE", "Đang bảo vệ · Mã hóa đầu cuối Argon2id + AES-256-GCM")
                : tr(vi, "Standard .swnote (Unencrypted) · Optional E2EE available", "Tệp .swnote tiêu chuẩn (Chưa mã hóa) · Có thể bật E2EE"),
            {status_pill.x + 10.0f, status_pill.y, status_pill.w - 20.0f, status_pill.h},
            11.4f, badge_fg, true, 0
        );

        if (!is_enc) {
            const RectF enc_btn{rx + 14.0f, y + 54.0f, rw - 28.0f, 38.0f};
            popover_hits_.push_back({enc_btn, kSetVaultEncryptDoc, 0});
            r.fill_rounded_rect(enc_btn, 8.0f, enc_btn.contains(hover_sx_, hover_sy_) ? thm.accent_hover : thm.accent);
            r.draw_text(tr(vi, "Encrypt This Note with Passphrase (E2EE)...", "Mã hóa sổ này bằng mật khẩu (E2EE)..."),
                enc_btn, 12.2f, {1, 1, 1, 1}, true, 1);
        } else {
            const float bw = (rw - 44.0f) / 3.0f;
            const RectF b1{rx + 14.0f, y + 54.0f, bw, 38.0f};
            const RectF b2{b1.right() + 8.0f, y + 54.0f, bw, 38.0f};
            const RectF b3{b2.right() + 8.0f, y + 54.0f, bw, 38.0f};
            popover_hits_.push_back({b1, kSetVaultChangePass, 0});
            popover_hits_.push_back({b2, kSetVaultLockNow, 0});
            popover_hits_.push_back({b3, kSetVaultDisableEnc, 0});

            r.fill_rounded_rect(b1, 8.0f, b1.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.card_bg);
            r.stroke_rounded_rect(b1, 8.0f, thm.divider, 1.0f);
            r.draw_text(tr(vi, "Change Pass", "Đổi mật khẩu"), b1, 11.6f, thm.text_primary, true, 1);

            r.fill_rounded_rect(b2, 8.0f, b2.contains(hover_sx_, hover_sy_) ? thm.accent_hover : thm.accent);
            r.draw_text(tr(vi, "Lock & Close", "Khóa ngay"), b2, 11.6f, {1, 1, 1, 1}, true, 1);

            r.fill_rounded_rect(b3, 8.0f, b3.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.card_bg);
            r.stroke_rounded_rect(b3, 8.0f, thm.danger, 1.0f);
            r.draw_text(tr(vi, "Disable E2EE", "Gỡ mã hóa"), b3, 11.6f, thm.danger, true, 1);
        }
    } else if (settings_tab_ == SettingsTab::Accessibility) {
        // Group 1: Visual & Motion Accessibility (WCAG AAA High Contrast, Reduced Motion, UI Scale)
        r.draw_text(tr(vi, "VISUAL & MOTION ACCESSIBILITY", "TRỢ NĂNG HIỂN THỊ & CHUYỂN ĐỘNG"), {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 20.0f;
        draw_group_box(y, 158.0f);

        draw_toggle_in_group(
            y + 2.0f,
            tr(vi, "High Contrast Mode (WCAG AAA)", "Chế độ Tương phản cao (WCAG AAA)"),
            tr(vi, "Sharper borders, pure black/white text & vivid focus outlines", "Viền sắc nét hơn, chữ tương phản tối đa & khung chọn nổi bật"),
            switch_anim_[15], kSetHighContrast
        );
        r.draw_line(rx + 14.0f, y + 51.0f, rx + rw - 14.0f, y + 51.0f, thm.divider, 0.8f);
        draw_toggle_in_group(
            y + 53.0f,
            tr(vi, "Reduced Motion", "Giảm chuyển động (Reduced Motion)"),
            tr(vi, "Disable spring bounce, smooth scroll glide & micro-animations", "Tắt hiệu ứng lò xo, trượt mượt và các hoạt ảnh chuyển cảnh"),
            switch_anim_[16], kSetReducedMotion
        );
        r.draw_line(rx + 14.0f, y + 104.0f, rx + rw - 14.0f, y + 104.0f, thm.divider, 0.8f);

        r.draw_text(tr(vi, "UI Text Scale", "Cỡ chữ giao diện"), {rx + 14.0f, y + 115.0f, 160.0f, 28.0f}, 12.4f, thm.text_primary, true, 0);
        const char* sc_labels[3] = {"100%", "115%", "125%"};
        const int sc_sel = (ui_prefs_.ui_scale >= 1.20f) ? 2 : (ui_prefs_.ui_scale >= 1.08f ? 1 : 0);
        draw_animated_segmented(
            {rx + rw - 234.0f, y + 114.0f, 220.0f, 30.0f},
            seg_anim_[6], 3, sc_sel, sc_labels, kSetUiScale
        );
        y += 174.0f;

        // Group 2: Linux Hardware GPU Backend Selection (applies on Linux restart; Windows always D2D1.3)
        r.draw_text(tr(vi, "LINUX GPU RENDERER BACKEND", "CÔNG CỤ ĐỒ HỌA GPU TRÊN LINUX"), {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 20.0f;
        draw_group_box(y, 92.0f);
        r.draw_text(tr(vi, "Renderer Engine", "Bộ kết xuất Linux"), {rx + 14.0f, y + 12.0f, 150.0f, 28.0f}, 12.4f, thm.text_primary, true, 0);
        const char* ren_en[3] = {"Auto", "Cairo", "GPU Vulkan"};
        const char* ren_vi[3] = {"Tự động", "Cairo", "GPU Vulkan"};
        draw_animated_segmented(
            {rx + rw - 252.0f, y + 11.0f, 238.0f, 30.0f},
            seg_anim_[7], 3, static_cast<int>(std::min<uint32_t>(2u, ui_prefs_.linux_renderer_pref)),
            vi ? ren_vi : ren_en, kSetLinuxRenderer, 11.0f
        );
        r.draw_text(
            tr(vi,
               "Auto uses GTK4 GPU/Vulkan textures when available (or optional Skia) with instant Cairo VM fallback.",
               "Tự động dùng tăng tốc GPU/Vulkan của GTK4 (hoặc Skia tùy chọn), tự hạ về Cairo trên máy ảo."),
            {rx + 14.0f, y + 50.0f, rw - 28.0f, 32.0f}, 10.6f, thm.text_secondary, false, 0
        );
        y += 108.0f;

        // Group 3: Keyboard Navigation & Document Workspace Quick Reference
        r.draw_text(tr(vi, "KEYBOARD NAVIGATION & WORKSPACE", "ĐIỀU HƯỚNG BÀN PHÍM & ĐA TAB"), {rx + 4.0f, y, rw, 16.0f}, 10.6f, thm.text_secondary, true, 0);
        y += 20.0f;
        draw_group_box(y, 108.0f);
        r.draw_text(
            tr(vi, "F6 · Focus Toolbar   |   Arrows / Tab · Navigate   |   Enter · Activate   |   Esc · Canvas",
                   "F6 · Chọn thanh công cụ  |  Mũi tên / Tab · Di chuyển  |  Enter · Chọn  |  Esc · Quay lại"),
            {rx + 14.0f, y + 12.0f, rw - 28.0f, 22.0f}, 11.0f, thm.text_primary, true, 0
        );
        r.draw_text(
            tr(vi, "Ctrl+T · New Tab   |   Ctrl+W · Close Tab   |   Ctrl+Tab / Ctrl+1–9 · Switch Tab",
                   "Ctrl+T · Tab mới   |   Ctrl+W · Đóng tab   |   Ctrl+Tab / Ctrl+1–9 · Đổi tab"),
            {rx + 14.0f, y + 42.0f, rw - 28.0f, 22.0f}, 11.0f, thm.text_secondary, false, 0
        );
        r.draw_text(
            tr(vi, "Ctrl+Shift+N · New Window   |   Ctrl+P · Direct OS Print (Clean White PDF)",
                   "Ctrl+Shift+N · Cửa sổ mới   |   Ctrl+P · In tài liệu trực tiếp (nền trắng sạch)"),
            {rx + 14.0f, y + 70.0f, rw - 28.0f, 22.0f}, 11.0f, thm.text_secondary, false, 0
        );
    }
}

bool SwiftNoteApp::handle_settings_modal_click(float sx, float sy) {
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);

    if (settings_tab_ == SettingsTab::PensInk && dwell_slider_rect_.contains(sx, sy)) {
        dragging_dwell_slider_ = true;
        return handle_settings_modal_drag(sx, sy);
    }
    if (settings_tab_ == SettingsTab::PensInk && gamma_slider_rect_.contains(sx, sy)) {
        dragging_gamma_slider_ = true;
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
            settings_tab_ = static_cast<SettingsTab>(std::clamp(h.arg, 0, 5));
            rebinding_shortcut_idx_ = -1;
            if (settings_tab_ == SettingsTab::VaultSecurity) {
                cloud_folders_.clear();
                const size_t n = sn_vault_refresh_cloud_folders(engine_);
                for (size_t i = 0; i < n; ++i) {
                    uint32_t prov = 0;
                    char lbuf[128]{};
                    char pbuf[512]{};
                    if (sn_vault_get_cloud_folder(engine_, i, &prov, lbuf, sizeof(lbuf), pbuf, sizeof(pbuf))) {
                        cloud_folders_.push_back({prov, lbuf, pbuf});
                    }
                }
            }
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
            sync_shared_settings_to_tabs();
            save_settings();
            show_toast(h.arg == 1 ? "Đã chuyển sang Tiếng Việt" : "Switched to English", 1500);
            return true;
        case kSetUpdateAction:
            trigger_update_action();
            return true;
        case kSetHighContrast: {
            SnUiPrefs up = ui_prefs_;
            up.high_contrast = !up.high_contrast;
            set_ui_prefs(up);
            show_toast(
                up.high_contrast
                    ? tr(is_vi(), "High Contrast enabled", "Đã bật Chế độ Tương phản cao")
                    : tr(is_vi(), "High Contrast disabled", "Đã tắt Chế độ Tương phản cao"),
                1500
            );
            return true;
        }
        case kSetReducedMotion: {
            SnUiPrefs up = ui_prefs_;
            up.reduced_motion = !up.reduced_motion;
            set_ui_prefs(up);
            show_toast(
                up.reduced_motion
                    ? tr(is_vi(), "Reduced Motion enabled", "Đã bật Giảm chuyển động")
                    : tr(is_vi(), "Reduced Motion disabled", "Đã tắt Giảm chuyển động"),
                1500
            );
            return true;
        }
        case kSetUiScale: {
            SnUiPrefs up = ui_prefs_;
            const float scales[3] = {1.0f, 1.15f, 1.25f};
            up.ui_scale = scales[std::clamp(h.arg, 0, 2)];
            set_ui_prefs(up);
            return true;
        }
        case kSetLinuxRenderer: {
            SnUiPrefs up = ui_prefs_;
            up.linux_renderer_pref = static_cast<uint32_t>(std::clamp(h.arg, 0, 2));
            set_ui_prefs(up);
            show_toast(
                tr(is_vi(), "Saved Linux renderer preference (applies on next launch)", "Đã lưu bộ kết xuất Linux (áp dụng khi khởi động lại)"),
                2200
            );
            return true;
        }
        case kSetHoldToShape:
            sn_settings_set_hold_to_shape(engine_, !ts.hold_to_shape_enabled, ts.hold_to_shape_ms);
            save_settings();
            return true;
        case kSetNibPrediction: {
            SnInkPrefs ip{};
            sn_ink_prefs_get(engine_, &ip);
            ip.nib_prediction_enabled = !ip.nib_prediction_enabled;
            sn_ink_prefs_set(engine_, ip);
            save_settings();
            return true;
        }
        case kSetScribbleErase: {
            SnInkPrefs ip{};
            sn_ink_prefs_get(engine_, &ip);
            ip.scribble_erase_enabled = !ip.scribble_erase_enabled;
            sn_ink_prefs_set(engine_, ip);
            save_settings();
            return true;
        }
        case kSetLaserSpotlight: {
            SnInkPrefs ip{};
            sn_ink_prefs_get(engine_, &ip);
            ip.laser_spotlight = !ip.laser_spotlight;
            sn_ink_prefs_set(engine_, ip);
            save_settings();
            return true;
        }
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
            SnShortcuts def{'I', 'E', 'S', 'L', 'G', 'T', 'K', 'R', 'V', 'P', 'B', 'N', '\t', 'F'};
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
        case kSetLatexAutoRender: {
            SnInkPrefs ip{};
            sn_ink_prefs_get(engine_, &ip);
            ip.latex_auto_render = !ip.latex_auto_render;
            sn_ink_prefs_set(engine_, ip);
            save_settings();
            if (renderer_) renderer_->invalidate_all_caches();
            return true;
        }
        case kSetAudioInkSync: {
            SnInkPrefs ip{};
            sn_ink_prefs_get(engine_, &ip);
            ip.audio_ink_sync_highlight = !ip.audio_ink_sync_highlight;
            sn_ink_prefs_set(engine_, ip);
            save_settings();
            if (renderer_) renderer_->invalidate_all_caches();
            return true;
        }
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
        case kSetVaultPickFolder: {
            if (host_.show_pick_folder_dialog) {
                const std::string picked = host_.show_pick_folder_dialog();
                if (!picked.empty()) {
                    sn_vault_set_dir(engine_, picked.c_str());
                    save_settings();
                    refresh_library_cache();
                    show_toast(tr(is_vi(), "Vault folder updated", "Đã cập nhật thư mục Kho sổ"), 1800);
                }
            }
            return true;
        }
        case kSetVaultCloudPreset: {
            const size_t idx = static_cast<size_t>(h.arg);
            if (idx < cloud_folders_.size()) {
                sn_vault_set_dir(engine_, cloud_folders_[idx].path.c_str());
                save_settings();
                refresh_library_cache();
                show_toast(
                    std::string(tr(is_vi(), "Vault switched to ", "Đã chuyển Kho sổ sang ")) + cloud_folders_[idx].label,
                    1800
                );
            }
            return true;
        }
        case kSetVaultConflictSafe: {
            SnVaultSettings vs{};
            sn_vault_get_settings(engine_, &vs);
            vs.cloud_conflict_safe = !vs.cloud_conflict_safe;
            sn_vault_set_settings(engine_, vs);
            save_settings();
            return true;
        }
        case kSetVaultAutoLock: {
            SnVaultSettings vs{};
            sn_vault_get_settings(engine_, &vs);
            vs.e2ee_auto_lock_minimize = !vs.e2ee_auto_lock_minimize;
            sn_vault_set_settings(engine_, vs);
            save_settings();
            return true;
        }
        case kSetVaultEncryptDoc:
            open_security_modal(SecurityModalMode::EncryptNote);
            return true;
        case kSetVaultChangePass:
            open_security_modal(SecurityModalMode::ChangePassphrase);
            return true;
        case kSetVaultLockNow:
            if (!current_file_path_.empty() && ends_with_swnote_ci(current_file_path_)) {
                (void)sn_doc_save_swnote(engine_, current_file_path_.c_str());
            }
            clear_recovery_draft();
            sn_doc_lock_and_close(engine_);
            current_file_path_.clear();
            sync_autosave_revisions();
            if (renderer_) renderer_->invalidate_all_caches();
            fit_width_initially();
            update_sidebar_target();
            clamp_camera();
            sync_window_title();
            open_flyout_ = FlyoutKind::None;
            show_toast(tr(is_vi(), "Encrypted note locked & key wiped from RAM", "Đã khóa sổ mật & xóa khóa khỏi RAM"), 2200);
            return true;
        case kSetVaultDisableEnc:
            if (sn_doc_disable_encryption(engine_)) {
                if (!current_file_path_.empty() && ends_with_swnote_ci(current_file_path_)) {
                    (void)sn_doc_save_swnote(engine_, current_file_path_.c_str());
                }
                sync_window_title();
                show_toast(tr(is_vi(), "Encryption removed from current note", "Đã gỡ mã hóa khỏi sổ hiện tại"), 2000);
            }
            return true;
        default:
            break;
        }
    }
    return true;
}

bool SwiftNoteApp::handle_settings_modal_drag(float sx, float /*sy*/) {
    if (dragging_gamma_slider_ && gamma_slider_rect_.w > 1.0f) {
        SnInkPrefs ip{};
        sn_ink_prefs_get(engine_, &ip);
        const float t = clamp_f((sx - gamma_slider_rect_.x) / gamma_slider_rect_.w, 0.0f, 1.0f);
        ip.pressure_gamma = std::round((0.40f + t * 1.80f) * 20.0f) / 20.0f;
        sn_ink_prefs_set(engine_, ip);
        if (renderer_) renderer_->invalidate_all_caches();
        return true;
    }
    if (!dragging_dwell_slider_ || dwell_slider_rect_.w <= 1.0f) return false;
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    const float t = clamp_f((sx - dwell_slider_rect_.x) / dwell_slider_rect_.w, 0.0f, 1.0f);
    const uint32_t ms = static_cast<uint32_t>(std::round((220.0f + t * 480.0f) / 10.0f) * 10.0f);
    sn_settings_set_hold_to_shape(engine_, ts.hold_to_shape_enabled, ms);
    return true;
}

bool SwiftNoteApp::handle_settings_rebind_key(uint32_t vk) {
    if (rebinding_shortcut_idx_ < 0 || rebinding_shortcut_idx_ >= 13) return false;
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

    for (int i = 0; i < 13; ++i) {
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

void SwiftNoteApp::open_security_modal(SecurityModalMode mode, std::string target_path) {
    security_mode_ = mode;
    security_target_path_ = std::move(target_path);
    security_input_a_.clear();
    security_input_b_.clear();
    security_active_field_ = 0;
    security_show_secret_ = false;
    security_use_recovery_ = false;
    security_error_.clear();
    if (mode != SecurityModalMode::ShowRecoveryKey) {
        security_recovery_key_.clear();
    }
    open_flyout_ = FlyoutKind::SecurityModal;
    flyout_anim_ = 0.0f;
}

void SwiftNoteApp::render_security_modal(IGpuRenderer& r) {
    popover_hits_.clear();
    const bool dark_ui = effective_dark_ui();
    const bool vi = is_vi();
    const UiTheme thm = current_ui_theme();

    const float scrim_a = (dark_ui ? 0.62f : 0.34f) * flyout_anim_;
    r.fill_rect({0.0f, 0.0f, viewport_w_, viewport_h_}, {0.04f, 0.05f, 0.08f, scrim_a});

    const float mw = std::min(460.0f, viewport_w_ - 32.0f);
    const float mh = (security_mode_ == SecurityModalMode::ShowRecoveryKey) ? 286.0f : 318.0f;
    const float dy = (1.0f - flyout_anim_) * 10.0f;
    const RectF card{(viewport_w_ - mw) * 0.5f, (viewport_h_ - mh) * 0.5f + dy, mw, mh};
    flyout_rect_ = card;

    r.draw_elevation_shadow(card, 14.0f, 3, dark_ui);
    r.fill_rounded_rect(card, 14.0f, thm.card_bg);
    r.stroke_rounded_rect(card, 14.0f, thm.card_border, 1.0f);

    const float px = card.x + 22.0f;
    const float pw = card.w - 44.0f;
    float y = card.y + 20.0f;

    // Header + Close button
    const char* title = "";
    switch (security_mode_) {
    case SecurityModalMode::EncryptNote:
        title = tr(vi, "Encrypt Note (E2EE)", "Mã hóa sổ (E2EE)");
        break;
    case SecurityModalMode::UnlockNote:
        title = tr(vi, "Unlock Encrypted Note", "Mở khóa sổ mã hóa");
        break;
    case SecurityModalMode::ChangePassphrase:
        title = tr(vi, "Change Passphrase", "Đổi mật khẩu sổ");
        break;
    case SecurityModalMode::ShowRecoveryKey:
        title = tr(vi, "Save Your Recovery Key", "Lưu Mã Khôi Phục Của Bạn");
        break;
    }
    r.draw_text(title, {px, y, pw - 34.0f, 24.0f}, 16.0f, thm.text_primary, true, 0);

    const RectF close_btn{card.right() - 40.0f, card.y + 16.0f, 26.0f, 26.0f};
    popover_hits_.push_back({close_btn, kSecClose, 0});
    r.fill_circle(close_btn.x + 13.0f, close_btn.y + 13.0f, 12.5f, close_btn.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.grouped_bg);
    r.draw_icon(ToolbarIcon::Close, {close_btn.x + 6.5f, close_btn.y + 6.5f, 13.0f, 13.0f}, thm.text_secondary, false);
    y += 30.0f;

    if (security_mode_ == SecurityModalMode::ShowRecoveryKey) {
        r.draw_text(
            tr(vi,
               "Zero-Knowledge E2EE is now active. Store this 32-character Recovery Key safely — if you forget your passphrase, this is the ONLY way to recover your note.",
               "Mã hóa đầu cuối E2EE đã bật. Hãy lưu kỹ Mã Khôi Phục 32 ký tự này — nếu quên mật khẩu, đây là cách DUY NHẤT để mở lại sổ."),
            {px, y, pw, 48.0f}, 11.4f, thm.text_secondary, false, 0
        );
        y += 58.0f;

        const RectF key_box{px, y, pw, 54.0f};
        r.fill_rounded_rect(key_box, 10.0f, thm.grouped_bg);
        r.stroke_rounded_rect(key_box, 10.0f, thm.accent, 1.5f);
        r.draw_text(security_recovery_key_, key_box, 13.2f, thm.text_primary, true, 1);
        y += 70.0f;

        const float bw = (pw - 12.0f) * 0.5f;
        const RectF copy_btn{px, y, bw, 38.0f};
        const RectF done_btn{px + bw + 12.0f, y, bw, 38.0f};
        popover_hits_.push_back({copy_btn, kSecCopyRecovery, 0});
        popover_hits_.push_back({done_btn, kSecClose, 0});

        r.fill_rounded_rect(copy_btn, 8.0f, copy_btn.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.grouped_bg);
        r.stroke_rounded_rect(copy_btn, 8.0f, thm.divider, 1.0f);
        r.draw_text(tr(vi, "Copy Recovery Key", "Sao chép mã"), copy_btn, 12.2f, thm.text_primary, true, 1);

        r.fill_rounded_rect(done_btn, 8.0f, done_btn.contains(hover_sx_, hover_sy_) ? thm.accent_hover : thm.accent);
        r.draw_text(tr(vi, "I Saved It · Done", "Đã lưu · Hoàn tất"), done_btn, 12.2f, {1, 1, 1, 1}, true, 1);
        return;
    }

    // Subtitle
    std::string sub;
    if (security_mode_ == SecurityModalMode::UnlockNote) {
        sub = basename_utf8_modal(security_target_path_);
    } else if (security_mode_ == SecurityModalMode::EncryptNote) {
        sub = tr(vi, "Argon2id + AES-256-GCM · 0ms impact on 240Hz inking", "Argon2id + AES-256-GCM · Không ảnh hưởng độ mượt nét bút");
    } else {
        sub = tr(vi, "Rotates encryption wrapper instantly without re-encrypting PDFs", "Đổi mật khẩu tức thì mà không cần mã hóa lại tệp PDF");
    }
    r.draw_text(sub, {px, y, pw, 18.0f}, 11.4f, thm.text_secondary, false, 0);
    y += 26.0f;

    auto draw_input_field = [&](const char* label, const std::string& value, int field_idx, int hit_kind, bool secret_mask) {
        r.draw_text(label, {px, y, pw, 16.0f}, 11.2f, thm.text_secondary, true, 0);
        y += 20.0f;
        const RectF box{px, y, pw, 36.0f};
        popover_hits_.push_back({box, hit_kind, field_idx});
        const bool focused = (security_active_field_ == field_idx);
        r.fill_rounded_rect(box, 8.0f, thm.grouped_bg);
        r.stroke_rounded_rect(box, 8.0f, focused ? thm.accent : thm.divider, focused ? 1.6f : 1.0f);
        const std::string display = (secret_mask && !security_show_secret_) ? mask_secret_utf8(value) : value;
        if (display.empty()) {
            r.draw_text(
                focused ? tr(vi, "Type here...", "Nhập tại đây...") : "",
                {box.x + 12.0f, box.y, box.w - 24.0f, box.h}, 12.0f, thm.text_disabled, false, 0
            );
        } else {
            r.draw_text(display, {box.x + 12.0f, box.y, box.w - 24.0f, box.h}, 12.4f, thm.text_primary, false, 0);
        }
        y += 46.0f;
    };

    if (security_mode_ == SecurityModalMode::UnlockNote) {
        draw_input_field(
            security_use_recovery_
                ? tr(vi, "Recovery Key (XXXX-XXXX-...)", "Mã Khôi Phục (XXXX-XXXX-...)")
                : tr(vi, "Passphrase", "Mật khẩu mở khóa"),
            security_input_a_, 0, kSecFieldA, !security_use_recovery_
        );
        // Mode switch pill (Passphrase <-> Recovery Key)
        const RectF rec_toggle{px, y, pw * 0.56f, 28.0f};
        popover_hits_.push_back({rec_toggle, kSecToggleRecovery, 0});
        r.fill_rounded_rect(rec_toggle, 7.0f, rec_toggle.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.grouped_bg);
        r.stroke_rounded_rect(rec_toggle, 7.0f, thm.divider, 1.0f);
        r.draw_text(
            security_use_recovery_
                ? tr(vi, "Use Passphrase Instead", "Dùng mật khẩu thay thế")
                : tr(vi, "Use Recovery Key Instead", "Dùng Mã Khôi Phục thay thế"),
            rec_toggle, 11.2f, thm.accent, true, 1
        );

        const RectF rev_btn{rec_toggle.right() + 10.0f, y, pw - rec_toggle.w - 10.0f, 28.0f};
        popover_hits_.push_back({rev_btn, kSecToggleReveal, 0});
        r.fill_rounded_rect(rev_btn, 7.0f, rev_btn.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.grouped_bg);
        r.stroke_rounded_rect(rev_btn, 7.0f, thm.divider, 1.0f);
        r.draw_text(
            security_show_secret_ ? tr(vi, "Hide", "Ẩn") : tr(vi, "Show", "Hiện"),
            rev_btn, 11.2f, thm.text_secondary, true, 1
        );
        y += 42.0f;
    } else {
        draw_input_field(
            security_mode_ == SecurityModalMode::ChangePassphrase
                ? tr(vi, "New Passphrase", "Mật khẩu mới")
                : tr(vi, "Passphrase (min 6 characters)", "Mật khẩu (tối thiểu 6 ký tự)"),
            security_input_a_, 0, kSecFieldA, true
        );
        draw_input_field(
            tr(vi, "Confirm Passphrase", "Nhập lại mật khẩu"),
            security_input_b_, 1, kSecFieldB, true
        );
        const RectF rev_btn{px, y - 4.0f, 128.0f, 26.0f};
        popover_hits_.push_back({rev_btn, kSecToggleReveal, 0});
        r.fill_rounded_rect(rev_btn, 6.0f, rev_btn.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.grouped_bg);
        r.draw_text(
            security_show_secret_ ? tr(vi, "Hide characters", "Ẩn ký tự") : tr(vi, "Show characters", "Hiện ký tự"),
            rev_btn, 11.0f, thm.text_secondary, false, 1
        );
        y += 28.0f;
    }

    if (!security_error_.empty()) {
        r.draw_text(security_error_, {px, y, pw, 18.0f}, 11.2f, thm.danger, true, 0);
    }

    // Bottom Action Buttons
    const float by = card.bottom() - 52.0f;
    const float bw = (pw - 12.0f) * 0.5f;
    const RectF cancel_btn{px, by, bw, 36.0f};
    const RectF ok_btn{px + bw + 12.0f, by, bw, 36.0f};
    popover_hits_.push_back({cancel_btn, kSecClose, 0});
    popover_hits_.push_back({ok_btn, kSecSubmit, 0});

    r.fill_rounded_rect(cancel_btn, 8.0f, cancel_btn.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.grouped_bg);
    r.stroke_rounded_rect(cancel_btn, 8.0f, thm.divider, 1.0f);
    r.draw_text(tr(vi, "Cancel", "Hủy"), cancel_btn, 12.2f, thm.text_primary, true, 1);

    r.fill_rounded_rect(ok_btn, 8.0f, ok_btn.contains(hover_sx_, hover_sy_) ? thm.accent_hover : thm.accent);
    const char* ok_label = (security_mode_ == SecurityModalMode::UnlockNote)
        ? tr(vi, "Unlock", "Mở khóa")
        : (security_mode_ == SecurityModalMode::ChangePassphrase
               ? tr(vi, "Update Passphrase", "Cập nhật mật khẩu")
               : tr(vi, "Enable E2EE", "Bật mã hóa E2EE"));
    r.draw_text(ok_label, ok_btn, 12.2f, {1, 1, 1, 1}, true, 1);
}

void SwiftNoteApp::submit_security_modal() {
    if (!engine_) return;
    const bool vi = is_vi();
    security_error_.clear();

    if (security_mode_ == SecurityModalMode::UnlockNote) {
        if (security_input_a_.empty()) {
            security_error_ = tr(vi, "Please enter passphrase or recovery key", "Vui lòng nhập mật khẩu hoặc mã khôi phục");
            return;
        }
        const bool ok = security_use_recovery_
            ? sn_doc_load_swnote_recovery(engine_, security_target_path_.c_str(), security_input_a_.c_str())
            : sn_doc_load_swnote_passphrase(engine_, security_target_path_.c_str(), security_input_a_.c_str());
        if (ok) {
            current_file_path_ = security_target_path_;
            recovered_unsaved_draft_ = false;
            clear_recovery_draft();
            sync_autosave_revisions();
            sn_settings_add_recent_file(engine_, current_file_path_.c_str());
            save_settings();
            if (renderer_) renderer_->invalidate_all_caches();
            refresh_doc_outline();
            fit_width_initially();
            update_sidebar_target();
            clamp_camera();
            sync_window_title();
            security_input_a_.clear();
            open_flyout_ = FlyoutKind::None;
            show_toast(tr(vi, "Unlocked encrypted Swift note (.swnote)", "Đã mở khóa sổ mã hóa Swift note"), 2000);
        } else {
            security_error_ = tr(vi, "Incorrect passphrase or recovery key", "Sai mật khẩu hoặc mã khôi phục");
        }
        return;
    }

    if (security_input_a_.size() < 6) {
        security_error_ = tr(vi, "Passphrase must be at least 6 characters", "Mật khẩu cần tối thiểu 6 ký tự");
        return;
    }
    if (security_input_a_ != security_input_b_) {
        security_error_ = tr(vi, "Passphrases do not match", "Mật khẩu nhập lại không khớp");
        return;
    }

    if (security_mode_ == SecurityModalMode::EncryptNote) {
        char rec_buf[64]{};
        if (sn_doc_enable_encryption(engine_, security_input_a_.c_str(), rec_buf, sizeof(rec_buf))) {
            security_input_a_.clear();
            security_input_b_.clear();
            security_recovery_key_ = rec_buf;
            if (!current_file_path_.empty() && ends_with_swnote_ci(current_file_path_)) {
                (void)sn_doc_save_swnote(engine_, current_file_path_.c_str());
            }
            sync_window_title();
            open_security_modal(SecurityModalMode::ShowRecoveryKey);
        } else {
            char ebuf[256]{};
            sn_last_error(engine_, ebuf, sizeof(ebuf));
            security_error_ = ebuf[0] ? ebuf : tr(vi, "Encryption failed", "Mã hóa thất bại");
        }
    } else if (security_mode_ == SecurityModalMode::ChangePassphrase) {
        if (sn_doc_change_passphrase(engine_, security_input_a_.c_str())) {
            security_input_a_.clear();
            security_input_b_.clear();
            if (!current_file_path_.empty() && ends_with_swnote_ci(current_file_path_)) {
                (void)sn_doc_save_swnote(engine_, current_file_path_.c_str());
            }
            open_flyout_ = FlyoutKind::None;
            show_toast(tr(vi, "Passphrase updated cleanly", "Đã cập nhật mật khẩu thành công"), 2000);
        } else {
            security_error_ = tr(vi, "Could not update passphrase", "Không thể đổi mật khẩu");
        }
    }
}

bool SwiftNoteApp::handle_security_modal_click(float sx, float sy) {
    for (const auto& h : popover_hits_) {
        if (!h.rect.contains(sx, sy)) continue;
        switch (h.kind) {
        case kSecClose:
            security_input_a_.clear();
            security_input_b_.clear();
            security_recovery_key_.clear();
            open_flyout_ = FlyoutKind::None;
            return true;
        case kSecFieldA:
            security_active_field_ = 0;
            return true;
        case kSecFieldB:
            security_active_field_ = 1;
            return true;
        case kSecToggleReveal:
            security_show_secret_ = !security_show_secret_;
            return true;
        case kSecToggleRecovery:
            security_use_recovery_ = !security_use_recovery_;
            security_input_a_.clear();
            security_error_.clear();
            return true;
        case kSecSubmit:
            submit_security_modal();
            return true;
        case kSecCopyRecovery:
            if (host_.write_clipboard_text && !security_recovery_key_.empty()) {
                host_.write_clipboard_text(security_recovery_key_);
                show_toast(tr(is_vi(), "Recovery Key copied to clipboard", "Đã sao chép Mã Khôi Phục"), 1800);
            }
            return true;
        default:
            break;
        }
    }
    return true;
}

bool SwiftNoteApp::handle_security_modal_key(uint32_t vk, bool ctrl) {
    constexpr uint32_t kVkBack = 0x08;
    constexpr uint32_t kVkTab = 0x09;
    constexpr uint32_t kVkReturn = 0x0D;
    constexpr uint32_t kVkEscape = 0x1B;

    if (vk == kVkEscape) {
        security_input_a_.clear();
        security_input_b_.clear();
        security_recovery_key_.clear();
        open_flyout_ = FlyoutKind::None;
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (security_mode_ == SecurityModalMode::ShowRecoveryKey) {
        if (vk == kVkReturn) {
            security_recovery_key_.clear();
            open_flyout_ = FlyoutKind::None;
            if (host_.request_redraw) host_.request_redraw();
        }
        return true;
    }
    if (vk == kVkTab && security_mode_ != SecurityModalMode::UnlockNote) {
        security_active_field_ = (security_active_field_ == 0) ? 1 : 0;
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (vk == kVkReturn) {
        submit_security_modal();
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    std::string& target = (security_active_field_ == 1 && security_mode_ != SecurityModalMode::UnlockNote)
        ? security_input_b_
        : security_input_a_;
    if (vk == kVkBack) {
        pop_utf8_char(target);
        security_error_.clear();
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (ctrl && vk == 'V' && host_.read_clipboard_text) {
        std::string pasted = host_.read_clipboard_text();
        while (!pasted.empty() && (pasted.back() == '\r' || pasted.back() == '\n')) pasted.pop_back();
        if (target.size() + pasted.size() <= 128) {
            target += pasted;
            security_error_.clear();
            if (host_.request_redraw) host_.request_redraw();
        }
        return true;
    }
    return true;
}

void SwiftNoteApp::handle_security_modal_char(uint32_t codepoint) {
    if (security_mode_ == SecurityModalMode::ShowRecoveryKey) return;
    if (codepoint < 32u) return;
    std::string& target = (security_active_field_ == 1 && security_mode_ != SecurityModalMode::UnlockNote)
        ? security_input_b_
        : security_input_a_;
    if (target.size() >= 128) return;
    append_utf8_cp(target, codepoint);
    security_error_.clear();
    if (host_.request_redraw) host_.request_redraw();
}

// ============================================================================
// Apple-Grade Unsaved Changes Confirmation Modal (New / Open / Recent / Library)
// ============================================================================

namespace {

std::string truncate_utf8_modal(const std::string& s, size_t max_chars) {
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

void SwiftNoteApp::render_unsaved_modal(IGpuRenderer& r) {
    popover_hits_.clear();
    const bool dark_ui = effective_dark_ui();
    const bool vi = is_vi();
    const UiTheme thm = current_ui_theme();

    const float scrim_a = (dark_ui ? 0.62f : 0.36f) * flyout_anim_;
    r.fill_rect({0.0f, 0.0f, viewport_w_, viewport_h_}, {0.04f, 0.05f, 0.08f, scrim_a});

    const float mw = std::min(468.0f, viewport_w_ - 32.0f);
    const float mh = 228.0f;
    const float dy = (1.0f - flyout_anim_) * 10.0f;
    const RectF card{(viewport_w_ - mw) * 0.5f, (viewport_h_ - mh) * 0.5f + dy, mw, mh};
    flyout_rect_ = card;

    r.draw_elevation_shadow(card, 14.0f, 3, dark_ui);
    r.fill_rounded_rect(card, 14.0f, thm.card_bg);
    r.stroke_rounded_rect(card, 14.0f, thm.card_border, 1.0f);

    const float px = card.x + 22.0f;
    const float pw = card.w - 44.0f;
    float y = card.y + 20.0f;

    // 1. Header + Close button
    r.draw_text(
        tr(vi, "Unsaved Changes", "Thay đổi chưa được lưu"),
        {px, y, pw - 34.0f, 24.0f}, 16.0f, thm.text_primary, true, 0
    );
    const RectF close_btn{card.right() - 40.0f, card.y + 16.0f, 26.0f, 26.0f};
    popover_hits_.push_back({close_btn, kUnsavedCancel, 0});
    if (close_btn.contains(hover_sx_, hover_sy_)) {
        r.fill_rounded_rect(close_btn, 7.0f, thm.hover_bg);
    }
    r.draw_icon(ToolbarIcon::Close, {close_btn.x + 6.0f, close_btn.y + 6.0f, 14.0f, 14.0f}, thm.text_secondary, false);
    y += 30.0f;

    // 2. Context badge (explains Auto-Save Draft vs Unsaved .swnote edits clearly!)
    const bool bound_swnote = ends_with_swnote_ci(current_file_path_);
    const ColorF badge_fg = bound_swnote ? thm.accent : ColorF::from_rgba8(0xD9, 0x77, 0x06, 255);
    const ColorF badge_bg = bound_swnote
        ? thm.active_tint
        : (dark_ui ? ColorF{0.96f, 0.62f, 0.04f, 0.16f} : ColorF{0.96f, 0.62f, 0.04f, 0.14f});
    const char* badge_lbl = bound_swnote
        ? tr(vi, "Unsaved edits (Auto-Save is off)", "Có chỉnh sửa chưa lưu (Tự động lưu đang tắt)")
        : tr(vi, "Temporary Auto-Save Draft · Not saved to a file yet", "Bản nháp tự động tạm · Chưa lưu thành tệp .swnote");
    const RectF badge_rc{px, y, pw, 24.0f};
    r.fill_rounded_rect(badge_rc, 7.0f, badge_bg);
    r.draw_text(badge_lbl, {badge_rc.x + 10.0f, badge_rc.y, badge_rc.w - 20.0f, badge_rc.h}, 11.0f, badge_fg, true, 0);
    y += 34.0f;

    // 3. Clear contextual message naming current document & destination
    char tbuf[128]{};
    sn_doc_get_title(engine_, tbuf, sizeof(tbuf));
    const std::string cur_name = truncate_utf8_modal(tbuf[0] ? std::string(tbuf) : std::string("Untitled"), 28);
    std::string msg;
    if (pending_doc_action_ == PendingDocAction::CloseApp) {
        if (vi) {
            msg = "Bạn có muốn lưu ghi chú \"" + cur_name +
                  "\" thành tệp .swnote trước khi đóng Swift note không? Nếu chọn Không lưu, các thay đổi chưa lưu sẽ bị mất.";
        } else {
            msg = "Do you want to save \"" + cur_name +
                  "\" before closing Swift note? If you don't save, your unsaved changes will be lost.";
        }
    } else if (pending_doc_action_ == PendingDocAction::OpenPath && !pending_open_path_.empty()) {
        const std::string tgt_name = truncate_utf8_modal(basename_utf8_modal(pending_open_path_), 28);
        if (vi) {
            msg = "Bạn có muốn lưu ghi chú \"" + cur_name + "\" thành tệp .swnote trước khi mở \"" + tgt_name +
                  "\" không? Nếu chọn Không lưu, bản nháp hiện tại sẽ bị xóa.";
        } else {
            msg = "Do you want to save \"" + cur_name + "\" before opening \"" + tgt_name +
                  "\"? If you don't save, the current draft changes will be discarded.";
        }
    } else {
        if (vi) {
            msg = "Bạn có muốn lưu ghi chú \"" + cur_name +
                  "\" thành tệp .swnote trước khi tạo ghi chú mới không? Nếu chọn Không lưu, bản nháp hiện tại sẽ bị xóa.";
        } else {
            msg = "Do you want to save \"" + cur_name +
                  "\" before creating a new note? If you don't save, the current draft changes will be discarded.";
        }
    }
    r.draw_text(msg, {px, y, pw, 62.0f}, 12.2f, thm.text_secondary, false, 0);

    // 4. Bottom Action Bar: [Don't Save]   [Cancel] [Save]
    const float by = card.bottom() - 52.0f;
    const float bh = 36.0f;
    const float discard_w = vi ? 114.0f : 118.0f;
    const float cancel_w = 88.0f;
    const float save_w = 108.0f;

    const RectF discard_btn{px, by, discard_w, bh};
    const RectF save_btn{card.right() - 22.0f - save_w, by, save_w, bh};
    const RectF cancel_btn{save_btn.x - 10.0f - cancel_w, by, cancel_w, bh};

    popover_hits_.push_back({discard_btn, kUnsavedDiscard, 0});
    popover_hits_.push_back({cancel_btn, kUnsavedCancel, 0});
    popover_hits_.push_back({save_btn, kUnsavedSave, 0});

    const bool disc_hov = discard_btn.contains(hover_sx_, hover_sy_);
    r.fill_rounded_rect(
        discard_btn, 8.0f,
        disc_hov ? ColorF{thm.danger.r, thm.danger.g, thm.danger.b, 0.16f} : thm.grouped_bg
    );
    r.stroke_rounded_rect(
        discard_btn, 8.0f,
        disc_hov ? thm.danger : thm.divider, 1.0f
    );
    r.draw_text(tr(vi, "Don't Save", "Không lưu"), discard_btn, 12.2f, thm.danger, true, 1);

    r.fill_rounded_rect(cancel_btn, 8.0f, cancel_btn.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.grouped_bg);
    r.stroke_rounded_rect(cancel_btn, 8.0f, thm.divider, 1.0f);
    r.draw_text(tr(vi, "Cancel", "Hủy"), cancel_btn, 12.2f, thm.text_primary, true, 1);

    r.fill_rounded_rect(save_btn, 8.0f, save_btn.contains(hover_sx_, hover_sy_) ? thm.accent_hover : thm.accent);
    r.draw_text(tr(vi, "Save", "Lưu lại"), save_btn, 12.2f, {1, 1, 1, 1}, true, 1);
}

bool SwiftNoteApp::handle_unsaved_modal_click(float sx, float sy) {
    for (const auto& h : popover_hits_) {
        if (!h.rect.contains(sx, sy)) continue;
        if (h.kind == kUnsavedCancel) {
            pending_doc_action_ = PendingDocAction::None;
            pending_open_path_.clear();
            open_flyout_ = FlyoutKind::None;
            return true;
        }
        if (h.kind == kUnsavedDiscard) {
            execute_pending_doc_action();
            return true;
        }
        if (h.kind == kUnsavedSave) {
            if (action_save_swnote(false)) {
                execute_pending_doc_action();
            } else {
                // User cancelled the Save dialog or save failed — stay safely on current note!
                pending_doc_action_ = PendingDocAction::None;
                pending_open_path_.clear();
                open_flyout_ = FlyoutKind::None;
            }
            return true;
        }
    }
    return true;
}

void SwiftNoteApp::handle_unsaved_modal_key(uint32_t vk) {
    constexpr uint32_t kVkReturn = 0x0D;
    constexpr uint32_t kVkEscape = 0x1B;

    if (vk == kVkEscape) {
        pending_doc_action_ = PendingDocAction::None;
        pending_open_path_.clear();
        open_flyout_ = FlyoutKind::None;
        if (host_.request_redraw) host_.request_redraw();
        return;
    }
    if (vk == kVkReturn) {
        if (action_save_swnote(false)) {
            execute_pending_doc_action();
        } else {
            pending_doc_action_ = PendingDocAction::None;
            pending_open_path_.clear();
            open_flyout_ = FlyoutKind::None;
        }
        if (host_.request_redraw) host_.request_redraw();
    }
}

} // namespace swiftnote
