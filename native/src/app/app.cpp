#include "swiftnote/app.hpp"
#include "swiftnote/i18n.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace swiftnote {

UiTheme make_ui_theme(bool dark, bool high_contrast) noexcept {
    UiTheme t{};
    t.dark = dark;
    if (dark) {
        // Apple-Grade Solid Minimalism — Graphite Dark (100% Opaque Solid Surfaces, 1px hairline)
        t.bar_bg = high_contrast ? ColorF::from_rgba8(0x0B, 0x0C, 0x10, 255) : ColorF::from_rgba8(0x1C, 0x1E, 0x24, 255);
        t.bar_border = high_contrast ? ColorF::from_rgba8(0xD8, 0xDE, 0xEC, 255) : ColorF::from_rgba8(0x2F, 0x33, 0x3F, 255);
        t.card_bg = high_contrast ? ColorF::from_rgba8(0x10, 0x12, 0x18, 255) : ColorF::from_rgba8(0x22, 0x25, 0x2D, 255);
        t.card_border = high_contrast ? ColorF::from_rgba8(0xE2, 0xE8, 0xF5, 255) : ColorF::from_rgba8(0x36, 0x3B, 0x47, 255);
        t.grouped_bg = high_contrast ? ColorF::from_rgba8(0x14, 0x16, 0x1D, 255) : ColorF::from_rgba8(0x18, 0x1A, 0x20, 255);
        t.sidebar_bg = high_contrast ? ColorF::from_rgba8(0x09, 0x0A, 0x0E, 255) : ColorF::from_rgba8(0x16, 0x18, 0x1E, 255);
        t.hover_bg = high_contrast ? ColorF::from_rgba8(0x26, 0x2D, 0x3D, 255) : ColorF::from_rgba8(0x2C, 0x30, 0x3B, 255);
        t.active_tint = high_contrast ? ColorF::from_rgba8(0x5A, 0xC8, 0xFF, 72) : ColorF::from_rgba8(0x0A, 0x84, 0xFF, 44);
        t.accent = high_contrast ? ColorF::from_rgba8(0x5A, 0xC8, 0xFF, 255) : ColorF::from_rgba8(0x0A, 0x84, 0xFF, 255);
        t.accent_hover = high_contrast ? ColorF::from_rgba8(0x88, 0xDC, 0xFF, 255) : ColorF::from_rgba8(0x33, 0x99, 0xFF, 255);
        t.text_primary = high_contrast ? ColorF::from_rgba8(0xFF, 0xFF, 0xFF, 255) : ColorF::from_rgba8(0xF5, 0xF5, 0xF7, 255);
        t.text_secondary = high_contrast ? ColorF::from_rgba8(0xD4, 0xDA, 0xE6, 255) : ColorF::from_rgba8(0x98, 0x9D, 0xA8, 255);
        t.text_disabled = high_contrast ? ColorF::from_rgba8(0x8A, 0x92, 0xA4, 255) : ColorF::from_rgba8(0x52, 0x57, 0x64, 255);
        t.divider = high_contrast ? ColorF::from_rgba8(0x9A, 0xA4, 0xB8, 255) : ColorF::from_rgba8(0x2E, 0x32, 0x3D, 255);
        t.segment_bg = high_contrast ? ColorF::from_rgba8(0x0A, 0x0C, 0x10, 255) : ColorF::from_rgba8(0x14, 0x16, 0x1C, 255);
        t.segment_pill = high_contrast ? ColorF::from_rgba8(0x2A, 0x32, 0x44, 255) : ColorF::from_rgba8(0x30, 0x35, 0x42, 255);
        t.danger = high_contrast ? ColorF::from_rgba8(0xFF, 0x69, 0x61, 255) : ColorF::from_rgba8(0xFF, 0x45, 0x3A, 255);
        t.canvas_bg = high_contrast ? ColorF::from_rgba8(0x05, 0x06, 0x08, 255) : ColorF::from_rgba8(0x0E, 0x10, 0x14, 255);
        t.logo_bg = ColorF::from_rgba8(0xFF, 0xFF, 0xFF, 255);
        t.logo_fg = ColorF::from_rgba8(0x0B, 0x0C, 0x10, 255);
    } else {
        // Apple-Grade Solid Minimalism — Porcelain Light (100% Opaque Solid Surfaces, 1px hairline)
        t.bar_bg = ColorF::from_rgba8(0xFF, 0xFF, 0xFF, 255);
        t.bar_border = high_contrast ? ColorF::from_rgba8(0x18, 0x1A, 0x20, 255) : ColorF::from_rgba8(0xE2, 0xE5, 0xEC, 255);
        t.card_bg = ColorF::from_rgba8(0xFF, 0xFF, 0xFF, 255);
        t.card_border = high_contrast ? ColorF::from_rgba8(0x18, 0x1A, 0x20, 255) : ColorF::from_rgba8(0xDF, 0xE3, 0xEB, 255);
        t.grouped_bg = high_contrast ? ColorF::from_rgba8(0xF8, 0xF9, 0xFB, 255) : ColorF::from_rgba8(0xF5, 0xF6, 0xF9, 255);
        t.sidebar_bg = high_contrast ? ColorF::from_rgba8(0xFF, 0xFF, 0xFF, 255) : ColorF::from_rgba8(0xF7, 0xF8, 0xFA, 255);
        t.hover_bg = high_contrast ? ColorF::from_rgba8(0xDC, 0xE4, 0xF2, 255) : ColorF::from_rgba8(0xEE, 0xF0, 0xF5, 255);
        t.active_tint = high_contrast ? ColorF::from_rgba8(0x00, 0x4E, 0xC2, 42) : ColorF::from_rgba8(0x00, 0x7A, 0xFF, 26);
        t.accent = high_contrast ? ColorF::from_rgba8(0x00, 0x4E, 0xC2, 255) : ColorF::from_rgba8(0x00, 0x7A, 0xFF, 255);
        t.accent_hover = high_contrast ? ColorF::from_rgba8(0x00, 0x39, 0x94, 255) : ColorF::from_rgba8(0x00, 0x66, 0xDB, 255);
        t.text_primary = high_contrast ? ColorF::from_rgba8(0x00, 0x00, 0x00, 255) : ColorF::from_rgba8(0x1D, 0x1D, 0x1F, 255);
        t.text_secondary = high_contrast ? ColorF::from_rgba8(0x2B, 0x2E, 0x36, 255) : ColorF::from_rgba8(0x6E, 0x6E, 0x73, 255);
        t.text_disabled = high_contrast ? ColorF::from_rgba8(0x5A, 0x5F, 0x6B, 255) : ColorF::from_rgba8(0xBC, 0xC1, 0xCB, 255);
        t.divider = high_contrast ? ColorF::from_rgba8(0x4A, 0x4F, 0x5C, 255) : ColorF::from_rgba8(0xE6, 0xE8, 0xEE, 255);
        t.segment_bg = high_contrast ? ColorF::from_rgba8(0xE2, 0xE6, 0xEE, 255) : ColorF::from_rgba8(0xEE, 0xF0, 0xF4, 255);
        t.segment_pill = ColorF::from_rgba8(0xFF, 0xFF, 0xFF, 255);
        t.danger = high_contrast ? ColorF::from_rgba8(0xC6, 0x15, 0x10, 255) : ColorF::from_rgba8(0xFF, 0x3B, 0x30, 255);
        t.canvas_bg = high_contrast ? ColorF::from_rgba8(0xE5, 0xE8, 0xEE, 255) : ColorF::from_rgba8(0xF2, 0xF3, 0xF6, 255);
        t.logo_bg = ColorF::from_rgba8(0x00, 0x00, 0x00, 255);
        t.logo_fg = ColorF::from_rgba8(0xFF, 0xFF, 0xFF, 255);
    }
    return t;
}

namespace {

constexpr double kPiD = 3.14159265358979323846;

inline double clamp_d(double v, double lo, double hi) noexcept {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline float clamp_f(float v, float lo, float hi) noexcept {
    return v < lo ? lo : (v > hi ? hi : v);
}

constexpr uint32_t kKeyTab = 0x09;
constexpr uint32_t kKeyReturn = 0x0D;
constexpr uint32_t kKeyShift = 0x10;
constexpr uint32_t kKeySpace = 0x20;
constexpr uint32_t kKeyEscape = 0x1B;
constexpr uint32_t kKeyDelete = 0x2E;
constexpr uint32_t kKeyBack = 0x08;
constexpr uint32_t kKeyPageUp = 0x21;
constexpr uint32_t kKeyPageDown = 0x22;
constexpr uint32_t kKeyLeft = 0x25;
constexpr uint32_t kKeyUp = 0x26;
constexpr uint32_t kKeyRight = 0x27;
constexpr uint32_t kKeyDown = 0x28;
constexpr uint32_t kKeyF6 = 0x75;
constexpr uint32_t kKeyF11 = 0x7A;
constexpr uint32_t kKeyPlus = 0xBB;
constexpr uint32_t kKeyMinus = 0xBD;
constexpr uint32_t kKeyAdd = 0x6B;
constexpr uint32_t kKeySub = 0x6D;
constexpr uint32_t kKeyBackslash = 0xDC;

inline bool key_matches_shortcut(uint32_t vk, uint8_t binding) noexcept {
    if (binding == 0) return false;
    if (binding == '\t') return vk == kKeyTab;
    return vk == static_cast<uint32_t>(binding);
}

bool has_ext_ci(const std::string& path, const char* ext) {
    const size_t elen = std::char_traits<char>::length(ext);
    if (path.size() < elen) return false;
    const size_t start = path.size() - elen;
    for (size_t i = 0; i < elen; ++i) {
        const unsigned char a = static_cast<unsigned char>(path[start + i]);
        const unsigned char b = static_cast<unsigned char>(ext[i]);
        if (std::tolower(a) != std::tolower(b)) return false;
    }
    return true;
}

std::string stem_of_path(const std::string& path) {
    const size_t slash = path.find_last_of("\\/");
    std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1);
    const size_t dot = name.find_last_of('.');
    if (dot != std::string::npos && dot > 0) {
        name = name.substr(0, dot);
    }
    return name.empty() ? "Untitled" : name;
}

std::string dir_of_path(const std::string& path) {
    const size_t slash = path.find_last_of("\\/");
    return (slash == std::string::npos) ? std::string{} : path.substr(0, slash + 1);
}

} // namespace

SwiftNoteApp::SwiftNoteApp(PlatformHost host)
    : engine_(sn_engine_new()), host_(std::move(host)) {
    input_scratch_.reserve(128);
    toolbar_items_.reserve(40);
    popover_hits_.reserve(48);
    last_tick_ms_ = host_.now_ms ? host_.now_ms() : 0;
    if (host_.get_settings_path) {
        settings_path_ = host_.get_settings_path();
    }
    if (host_.get_draft_path) {
        draft_path_ = host_.get_draft_path();
    }
    load_settings();
    sn_ui_prefs_get(engine_, &ui_prefs_);
    const bool had_settings_file = !settings_path_.empty() && host_.file_exists && host_.file_exists(settings_path_);
    if (!had_settings_file) {
        if (host_.is_system_high_contrast && host_.is_system_high_contrast()) {
            ui_prefs_.high_contrast = true;
        }
        if (host_.is_system_reduced_motion && host_.is_system_reduced_motion()) {
            ui_prefs_.reduced_motion = true;
        }
        sn_ui_prefs_set(engine_, ui_prefs_);
    }
    sync_hsv_from_active_slot();
    {
        SnPageInfo p0{};
        if (sn_doc_get_page_info(engine_, 0, &p0) && p0.template_kind != SN_PAPER_BLANK && p0.template_spacing >= 12.0) {
            paper_spacing_px_ = clamp_d(p0.template_spacing, 18.0, 56.0);
        }
    }

    // Crash / Unsaved Draft Auto-Recovery (seamless zero-data-loss startup, UTF-8 / Vietnamese safe!)
    if (!draft_path_.empty() && host_.file_exists && host_.file_exists(draft_path_)) {
        if (sn_doc_load_swnote(engine_, draft_path_.c_str())) {
            recovered_unsaved_draft_ = true;
            show_toast(tr(is_vi(), "Recovered unsaved draft (.swnote)", "Đã khôi phục bản nháp tự động (.swnote)"), 2600);
        }
    }

    // Initialize animated iOS switch & sliding segmented pill states without startup jump
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    autosave_seen_rev_ = ts.doc_rev;
    autosave_queued_rev_ = ts.doc_rev;
    autosave_completed_rev_ = ts.doc_rev;

    SnVaultSettings vs{};
    sn_vault_get_settings(engine_, &vs);
    SnInkPrefs ip{};
    sn_ink_prefs_get(engine_, &ip);
    switch_anim_[0] = ts.blackboard_mode ? 1.0f : 0.0f;
    switch_anim_[1] = focus_mode_ ? 1.0f : 0.0f;
    switch_anim_[2] = ts.hold_to_shape_enabled ? 1.0f : 0.0f;
    switch_anim_[3] = ts.back_to_pen_after_erase ? 1.0f : 0.0f;
    switch_anim_[4] = ts.pen_only_palm_rejection ? 1.0f : 0.0f;
    switch_anim_[5] = paper_apply_all_pages_ ? 1.0f : 0.0f;
    switch_anim_[6] = ts.auto_save_enabled ? 1.0f : 0.0f;
    switch_anim_[7] = ts.eraser_pencil_only ? 1.0f : 0.0f;
    switch_anim_[8] = vs.cloud_conflict_safe ? 1.0f : 0.0f;
    switch_anim_[9] = vs.e2ee_auto_lock_minimize ? 1.0f : 0.0f;
    switch_anim_[10] = ip.nib_prediction_enabled ? 1.0f : 0.0f;
    switch_anim_[11] = ip.scribble_erase_enabled ? 1.0f : 0.0f;
    switch_anim_[12] = ip.laser_spotlight ? 1.0f : 0.0f;
    switch_anim_[13] = ip.latex_auto_render ? 1.0f : 0.0f;
    switch_anim_[14] = ip.audio_ink_sync_highlight ? 1.0f : 0.0f;
    switch_anim_[15] = ui_prefs_.high_contrast ? 1.0f : 0.0f;
    switch_anim_[16] = ui_prefs_.reduced_motion ? 1.0f : 0.0f;

    SnBrushStyle active_st{};
    sn_tool_get_pen_slot(engine_, ts.active_pen_slot, &active_st);
    seg_anim_[0] = static_cast<float>(ts.ui_theme);
    seg_anim_[1] = static_cast<float>(static_cast<int>(sidebar_mode_));
    seg_anim_[2] = static_cast<float>(ts.language);
    seg_anim_[3] = static_cast<float>(ts.stabilizer_preset);
    seg_anim_[4] = static_cast<float>(active_st.kind);
    seg_anim_[5] = static_cast<float>(active_st.pattern);
    seg_anim_[6] = (ui_prefs_.ui_scale >= 1.20f) ? 2.0f : (ui_prefs_.ui_scale >= 1.08f ? 1.0f : 0.0f);
    seg_anim_[7] = static_cast<float>(std::min<uint32_t>(2u, ui_prefs_.linux_renderer_pref));

    // Register primary DocumentTab (tab 0) owning the initial SnEngine instance
    {
        DocumentTab t0{};
        t0.tab_id = next_tab_id_++;
        t0.engine = engine_;
        t0.camera = camera_;
        t0.split_camera = split_camera_;
        t0.split_view_active = split_view_active_;
        t0.file_path = current_file_path_;
        t0.recovered_unsaved_draft = recovered_unsaved_draft_;
        t0.autosave_seen_rev = autosave_seen_rev_;
        t0.autosave_queued_rev = autosave_queued_rev_;
        t0.autosave_completed_rev = autosave_completed_rev_;
        tabs_.push_back(std::move(t0));
        active_tab_idx_ = 0;
    }

    sync_titlebar_theme();
    sync_window_title();
}

SwiftNoteApp::~SwiftNoteApp() {
    if (audio_playing_) {
        action_audio_stop_playback();
    }
    if (audio_recording_ && host_.audio_stop_record) {
        uint32_t sr = 16000;
        uint16_t ch = 1;
        (void)host_.audio_stop_record(sr, ch);
        audio_recording_ = false;
    }
    sync_active_tab_from_fields();
    flush_autosave_now(true);
    save_settings();
    for (auto& tab : tabs_) {
        if (tab.engine) {
            sn_autosave_flush(tab.engine);
            sn_engine_free(tab.engine);
            tab.engine = nullptr;
        }
    }
    tabs_.clear();
    engine_ = nullptr;
}

void SwiftNoteApp::clear_recovery_draft() {
    if (engine_) {
        // Ensure no in-flight background Auto-Save recreates the draft after deletion.
        sn_autosave_flush(engine_);
    }
    if (draft_path_.empty()) return;
    if (host_.remove_file) {
        (void)host_.remove_file(draft_path_);
    }
}

void SwiftNoteApp::sync_autosave_revisions() {
    if (!engine_) return;
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    autosave_seen_rev_ = ts.doc_rev;
    autosave_queued_rev_ = ts.doc_rev;
    autosave_completed_rev_ = ts.doc_rev;
    autosave_failed_rev_ = 0;
    autosave_retry_after_ms_ = 0;
}

bool SwiftNoteApp::needs_autosave_tick() const noexcept {
    if (!engine_) return false;
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    if (!ts.auto_save_enabled) return false;
    bool saving = false, was_draft = false, failed = false;
    uint64_t saved_rev = 0;
    sn_autosave_get_status(engine_, &saving, &saved_rev, &was_draft, &failed);
    const bool pending_error_toast =
        failed && !saving && autosave_queued_rev_ > autosave_completed_rev_ &&
        autosave_failed_rev_ != autosave_queued_rev_;
    const bool pending_retry = ts.dirty && autosave_retry_after_ms_ > 0;
    return saving || (ts.dirty && autosave_queued_rev_ != ts.doc_rev) ||
           (saved_rev > autosave_completed_rev_) || pending_error_toast || pending_retry;
}

void SwiftNoteApp::tick_background_tasks() {
    if (!engine_) return;
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);

    const uint64_t now = host_.now_ms ? host_.now_ms() : 0;
    if (renderer_ && renderer_->pending_pdf_settle_ms() == 0u) {
        if (host_.request_redraw) host_.request_redraw();
    }
    if (!toast_text_.empty() && now >= toast_until_ms_) {
        toast_text_.clear();
        toast_until_ms_ = 0;
        if (host_.request_redraw) host_.request_redraw();
    }
    // Wake strictly on 530ms caret blink phase changes instead of burning 60-144 FPS while idle!
    if (text_edit_active_) {
        const uint64_t phase = now / 530ULL;
        if (phase != last_caret_blink_phase_) {
            last_caret_blink_phase_ = phase;
            if (host_.request_redraw) host_.request_redraw();
        }
    }
    // Audio Sync-to-Ink playback highlight & live recording timer (only wakes when active!)
    if (audio_recording_) {
        if (now >= audio_last_sync_tick_ms_ + 250ULL) {
            audio_last_sync_tick_ms_ = now;
            if (host_.request_redraw) host_.request_redraw();
        }
    } else if (audio_playing_) {
        const uint64_t pos_ms = (now >= audio_play_start_ms_) ? (now - audio_play_start_ms_) : 0ULL;
        if (audio_play_duration_ms_ > 0 && pos_ms >= audio_play_duration_ms_) {
            action_audio_stop_playback();
        } else if (now >= audio_last_sync_tick_ms_ + 80ULL) {
            audio_last_sync_tick_ms_ = now;
            sn_audio_set_playback_highlight(engine_, true, audio_play_clip_idx_, pos_ms);
            if (renderer_) renderer_->invalidate_all_caches();
            if (host_.request_redraw) host_.request_redraw();
        }
    }
    if (ts.doc_rev != autosave_seen_rev_) {
        autosave_seen_rev_ = ts.doc_rev;
        autosave_change_ms_ = now;
        autosave_retry_after_ms_ = 0;
    }

    // 1. Poll completion or failure of background Auto-Save thread (0 blocking!)
    bool saving = false, was_draft = false, failed = false;
    uint64_t saved_rev = 0;
    sn_autosave_get_status(engine_, &saving, &saved_rev, &was_draft, &failed);
    if (saved_rev > autosave_completed_rev_) {
        autosave_completed_rev_ = saved_rev;
        autosave_failed_rev_ = 0;
        autosave_retry_after_ms_ = 0;
        if (!was_draft) {
            sn_doc_mark_clean_if_rev(engine_, saved_rev);
            clear_recovery_draft();
            sync_window_title();
            if (host_.request_redraw) host_.request_redraw();
        }
    } else if (failed && !saving && autosave_queued_rev_ > autosave_completed_rev_ &&
               autosave_failed_rev_ != autosave_queued_rev_) {
        autosave_failed_rev_ = autosave_queued_rev_;
        autosave_retry_after_ms_ = now + 10000;
        char ebuf[256]{};
        sn_autosave_last_error(engine_, ebuf, sizeof(ebuf));
        if (host_.log_event) {
            host_.log_event(2, "AUTOSAVE", ebuf[0] ? ebuf : "disk error");
        }
        show_toast(
            std::string(tr(is_vi(), "Auto-Save failed: ", "Tự động lưu thất bại: ")) +
                (ebuf[0] ? ebuf : tr(is_vi(), "disk error", "lỗi ổ đĩa")),
            4000
        );
        if (host_.request_redraw) host_.request_redraw();
    }

    // 2. Debounced Zero-Jank Background Auto-Save (never triggers while stylus is touching screen or panning!)
    if (!ts.auto_save_enabled || !ts.dirty || is_active_inking() || panning_) return;
    const bool needs_new_save =
        (autosave_queued_rev_ != ts.doc_rev) && (now >= autosave_change_ms_ + 1800);
    const bool needs_retry =
        (autosave_queued_rev_ == ts.doc_rev) &&
        (autosave_failed_rev_ == ts.doc_rev) &&
        !saving &&
        (autosave_retry_after_ms_ > 0) &&
        (now >= autosave_retry_after_ms_);
    if (!needs_new_save && !needs_retry) return;

    const bool bound_swnote = has_ext_ci(current_file_path_, ".swnote");
    const std::string& target = bound_swnote ? current_file_path_ : draft_path_;
    if (!target.empty() && sn_autosave_enqueue(engine_, target.c_str(), !bound_swnote)) {
        autosave_queued_rev_ = ts.doc_rev;
        autosave_retry_after_ms_ = 0;
        if (needs_retry) {
            autosave_failed_rev_ = 0;
        }
    }
}

void SwiftNoteApp::flush_autosave_now(bool wait_for_disk) {
    if (!engine_) return;
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    if (ts.auto_save_enabled && ts.dirty && autosave_queued_rev_ != ts.doc_rev) {
        const bool bound_swnote = has_ext_ci(current_file_path_, ".swnote");
        const std::string& target = bound_swnote ? current_file_path_ : draft_path_;
        if (!target.empty() && sn_autosave_enqueue(engine_, target.c_str(), !bound_swnote)) {
            autosave_queued_rev_ = ts.doc_rev;
        }
    }
    if (wait_for_disk) {
        sn_autosave_flush(engine_);
        bool saving = false, was_draft = false, failed = false;
        uint64_t saved_rev = 0;
        sn_autosave_get_status(engine_, &saving, &saved_rev, &was_draft, &failed);
        if (!was_draft && saved_rev > 0 && saved_rev == ts.doc_rev) {
            sn_doc_mark_clean_if_rev(engine_, saved_rev);
            clear_recovery_draft();
        }
    }
}

bool SwiftNoteApp::is_floating_pill() const noexcept {
    if (!engine_) return true;
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    return ts.toolbar_layout == SN_LAYOUT_FLOATING_PILL;
}

float SwiftNoteApp::top_chrome_clearance() const noexcept {
    if (focus_mode_) return 0.0f;
    const float bar = is_floating_pill() ? (kFloatingPillTop + kFloatingPillHeight + 12.0f) : kPureTopBarHeight;
    return bar + tab_strip_h();
}

float SwiftNoteApp::canvas_top_y() const noexcept {
    if (focus_mode_) return 0.0f;
    // In Floating Pill mode, canvas extends full-bleed behind the 3 floating pills (unless multi-tab strip is shown)
    if (is_floating_pill()) {
        return has_tab_strip() ? (kFloatingPillTop + kFloatingPillHeight + 8.0f + kTabStripHeight) : 0.0f;
    }
    return kPureTopBarHeight + tab_strip_h();
}

UiTheme SwiftNoteApp::current_ui_theme() const noexcept {
    return make_ui_theme(effective_dark_ui(), ui_prefs_.high_contrast);
}

void SwiftNoteApp::announce_a11y(std::string_view message) const {
    if (host_.announce_a11y && !message.empty()) {
        host_.announce_a11y(std::string(message));
    }
}

void SwiftNoteApp::set_ui_prefs(SnUiPrefs prefs) {
    prefs.ui_scale = std::clamp(prefs.ui_scale, 1.0f, 1.25f);
    if (prefs.linux_renderer_pref > SN_LINUX_RENDERER_GPU_VULKAN) {
        prefs.linux_renderer_pref = SN_LINUX_RENDERER_AUTO;
    }
    ui_prefs_ = prefs;
    if (engine_) {
        sn_ui_prefs_set(engine_, ui_prefs_);
        sync_shared_settings_to_tabs();
        save_settings();
    }
    layout_toolbar();
    if (host_.request_redraw) host_.request_redraw();
}

bool SwiftNoteApp::is_blackboard() const noexcept {
    return engine_ ? sn_view_get_blackboard(engine_) : false;
}

bool SwiftNoteApp::effective_dark_ui() const noexcept {
    if (is_blackboard()) return true;
    if (!engine_) return false;
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    if (ts.ui_theme == SN_THEME_DARK) return true;
    if (ts.ui_theme == SN_THEME_LIGHT) return false;
    return host_.is_system_dark_mode ? host_.is_system_dark_mode() : false;
}

bool SwiftNoteApp::is_vi() const noexcept {
    if (!engine_) return false;
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    return ts.language == SN_LANG_VI;
}

void SwiftNoteApp::sync_titlebar_theme() const {
    if (host_.set_titlebar_dark) {
        host_.set_titlebar_dark(effective_dark_ui());
    }
}

void SwiftNoteApp::open_flyout(FlyoutKind kind) {
    if (open_flyout_ == kind) {
        open_flyout_ = FlyoutKind::None;
        rebinding_shortcut_idx_ = -1;
        return;
    }
    open_flyout_ = kind;
    rebinding_shortcut_idx_ = -1;
    if (kind == FlyoutKind::PenConfig) {
        sync_hsv_from_active_slot();
    } else if (kind == FlyoutKind::RecentNotes) {
        library_scroll_idx_ = 0;
        refresh_library_cache();
    } else if (kind == FlyoutKind::Pages) {
        page_jump_input_.clear();
        const size_t n = sn_doc_page_count(engine_);
        const double mid_cy = camera_.scroll_y + (viewport_h_ - canvas_top_y()) * 0.35 / camera_.zoom;
        const int32_t cur = sn_doc_page_index_at_y(engine_, mid_cy);
        const int32_t max_start = std::max<int32_t>(0, static_cast<int32_t>(n) - 7);
        pages_flyout_scroll_ = std::clamp<int32_t>(cur - 3, 0, max_start);
    } else if (kind == FlyoutKind::Settings && settings_tab_ == SettingsTab::VaultSecurity) {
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
    flyout_anim_ = 0.0f; // Trigger crisp Apple spring entrance!
}

void SwiftNoteApp::refresh_library_cache() {
    library_items_.clear();
    if (!engine_) return;
    const size_t n = sn_library_scan(engine_, library_query_.c_str(), library_filter_);
    library_items_.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        SnLibraryEntry entry{};
        char pbuf[512]{};
        char tbuf[256]{};
        if (sn_library_get_entry(engine_, i, &entry, pbuf, sizeof(pbuf), tbuf, sizeof(tbuf))) {
            LibraryItemView item;
            item.path = pbuf;
            item.title = tbuf;
            item.kind = entry.kind;
            item.page_count = entry.page_count;
            item.encrypted = entry.encrypted;
            item.has_pdf = entry.has_pdf;
            item.pinned = entry.pinned;
            library_items_.push_back(std::move(item));
        }
    }
}

bool SwiftNoteApp::handle_library_key(uint32_t vk, bool ctrl) {
    constexpr uint32_t kVkBack = 0x08;
    constexpr uint32_t kVkReturn = 0x0D;
    constexpr uint32_t kVkEscape = 0x1B;

    if (vk == kVkEscape) {
        if (!library_query_.empty()) {
            library_query_.clear();
            library_scroll_idx_ = 0;
            refresh_library_cache();
        } else {
            open_flyout_ = FlyoutKind::None;
        }
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (vk == kVkReturn && !library_items_.empty()) {
        const std::string target = library_items_[0].path;
        open_flyout_ = FlyoutKind::None;
        action_open_file_path(target);
        return true;
    }
    if (vk == kVkBack) {
        while (!library_query_.empty()) {
            const unsigned char b = static_cast<unsigned char>(library_query_.back());
            library_query_.pop_back();
            if ((b & 0xC0u) != 0x80u) break;
        }
        library_scroll_idx_ = 0;
        refresh_library_cache();
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (ctrl && vk == 'V' && host_.read_clipboard_text) {
        std::string pasted = host_.read_clipboard_text();
        while (!pasted.empty() && (pasted.back() == '\r' || pasted.back() == '\n')) pasted.pop_back();
        if (library_query_.size() + pasted.size() <= 96) {
            library_query_ += pasted;
            library_scroll_idx_ = 0;
            refresh_library_cache();
            if (host_.request_redraw) host_.request_redraw();
        }
        return true;
    }
    if (ctrl && (vk == 'N' || vk == 'O')) {
        return false; // Let global Ctrl+N / Ctrl+O shortcuts work naturally!
    }
    return true;
}

void SwiftNoteApp::handle_library_char(uint32_t codepoint) {
    if (codepoint < 32u || library_query_.size() >= 96) return;
    if (codepoint <= 0x7Fu) {
        library_query_.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FFu) {
        library_query_.push_back(static_cast<char>(0xC0u | (codepoint >> 6)));
        library_query_.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
    } else if (codepoint <= 0xFFFFu) {
        library_query_.push_back(static_cast<char>(0xE0u | (codepoint >> 12)));
        library_query_.push_back(static_cast<char>(0x80u | ((codepoint >> 6) & 0x3Fu)));
        library_query_.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
    } else if (codepoint <= 0x10FFFFu) {
        library_query_.push_back(static_cast<char>(0xF0u | (codepoint >> 18)));
        library_query_.push_back(static_cast<char>(0x80u | ((codepoint >> 12) & 0x3Fu)));
        library_query_.push_back(static_cast<char>(0x80u | ((codepoint >> 6) & 0x3Fu)));
        library_query_.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
    }
    library_scroll_idx_ = 0;
    refresh_library_cache();
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::open_find_bar() {
    if (text_edit_active_) finish_text_edit(true);
    open_flyout_ = FlyoutKind::None;
    find_bar_open_ = true;
    if (!find_query_.empty()) {
        run_document_search(false);
    }
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::close_find_bar() {
    find_bar_open_ = false;
    find_bar_rect_ = {};
    find_bar_hits_.clear();
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::run_document_search(bool jump_to_first) {
    find_hits_.clear();
    find_cur_idx_ = -1;
    if (!engine_ || find_query_.empty()) return;
    const size_t n = sn_doc_search(engine_, find_query_.c_str());
    find_hits_.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        SnSearchHit hit{};
        char sbuf[160]{};
        if (sn_doc_search_get_hit(engine_, i, &hit, sbuf, sizeof(sbuf))) {
            find_hits_.push_back({hit.page_index, hit.entity_id, hit.is_pdf, sbuf});
        }
    }
    if (!find_hits_.empty()) {
        find_cur_idx_ = 0;
        if (jump_to_first) {
            scroll_to_page_smooth(find_hits_[0].page_index);
        }
    }
}

void SwiftNoteApp::jump_to_find_hit(int delta) {
    if (find_hits_.empty()) return;
    const int n = static_cast<int>(find_hits_.size());
    if (find_cur_idx_ < 0) {
        find_cur_idx_ = 0;
    } else {
        find_cur_idx_ = ((find_cur_idx_ + delta) % n + n) % n;
    }
    scroll_to_page_smooth(find_hits_[static_cast<size_t>(find_cur_idx_)].page_index);
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::render_find_bar(IGpuRenderer& r) {
    find_bar_hits_.clear();
    const bool dark_ui = effective_dark_ui();
    const bool vi = is_vi();
    const UiTheme thm = make_ui_theme(dark_ui);

    const bool has_snip = (find_cur_idx_ >= 0 && static_cast<size_t>(find_cur_idx_) < find_hits_.size() &&
                           !find_hits_[static_cast<size_t>(find_cur_idx_)].snippet.empty());
    const float bar_w = 348.0f;
    const float bar_h = has_snip ? 68.0f : 42.0f;
    const float bar_x = std::max(12.0f, viewport_w_ - bar_w - 16.0f);
    const float bar_y = top_chrome_clearance() + 8.0f;
    find_bar_rect_ = {bar_x, bar_y, bar_w, bar_h};

    r.draw_elevation_shadow(find_bar_rect_, 12.0f, 2, dark_ui);
    r.fill_rounded_rect(find_bar_rect_, 12.0f, thm.card_bg);
    r.stroke_rounded_rect(find_bar_rect_, 12.0f, thm.card_border, 1.0f);

    // Search input pill
    const RectF input_rc{bar_x + 8.0f, bar_y + 7.0f, 186.0f, 28.0f};
    r.fill_rounded_rect(input_rc, 7.0f, thm.grouped_bg);
    r.stroke_rounded_rect(input_rc, 7.0f, thm.accent, 1.1f);
    if (find_query_.empty()) {
        r.draw_text(
            tr(vi, "Find in note & PDF...", "Tìm trong ghi chú & PDF..."),
            {input_rc.x + 8.0f, input_rc.y, input_rc.w - 14.0f, input_rc.h},
            11.8f, thm.text_secondary, false, 0
        );
    } else {
        std::string disp = find_query_ + "|";
        r.draw_text(
            disp,
            {input_rc.x + 8.0f, input_rc.y, input_rc.w - 14.0f, input_rc.h},
            12.0f, thm.text_primary, false, 0
        );
    }

    // Counter badge ("3 / 12")
    char cnt_buf[32]{};
    if (find_query_.empty()) {
        std::snprintf(cnt_buf, sizeof(cnt_buf), "Ctrl+F");
    } else if (find_hits_.empty()) {
        std::snprintf(cnt_buf, sizeof(cnt_buf), "0 / 0");
    } else {
        std::snprintf(cnt_buf, sizeof(cnt_buf), "%d / %zu", find_cur_idx_ + 1, find_hits_.size());
    }
    const RectF cnt_rc{input_rc.right() + 4.0f, bar_y + 7.0f, 52.0f, 28.0f};
    r.draw_text(cnt_buf, cnt_rc, 11.2f, find_hits_.empty() && !find_query_.empty() ? thm.danger : thm.text_secondary, true, 1);

    // Prev / Next / Close buttons (hit kinds: 1=prev, 2=next, 3=close)
    const RectF prev_rc{cnt_rc.right() + 2.0f, bar_y + 8.0f, 26.0f, 26.0f};
    const RectF next_rc{prev_rc.right() + 3.0f, bar_y + 8.0f, 26.0f, 26.0f};
    const RectF close_rc{next_rc.right() + 5.0f, bar_y + 8.0f, 26.0f, 26.0f};
    find_bar_hits_.push_back({prev_rc, 1, 0});
    find_bar_hits_.push_back({next_rc, 2, 0});
    find_bar_hits_.push_back({close_rc, 3, 0});

    auto draw_find_btn = [&](RectF rc, const char* glyph, bool enabled) {
        if (enabled && rc.contains(hover_sx_, hover_sy_)) {
            r.fill_rounded_rect(rc, 6.0f, thm.hover_bg);
        }
        r.draw_text(glyph, rc, 12.4f, enabled ? thm.text_primary : thm.text_disabled, true, 1);
    };
    draw_find_btn(prev_rc, "\xE2\x86\x91", !find_hits_.empty());
    draw_find_btn(next_rc, "\xE2\x86\x93", !find_hits_.empty());
    if (close_rc.contains(hover_sx_, hover_sy_)) {
        r.fill_rounded_rect(close_rc, 6.0f, thm.hover_bg);
    }
    r.draw_icon(ToolbarIcon::Close, {close_rc.x + 6.5f, close_rc.y + 6.5f, 13.0f, 13.0f}, thm.text_secondary, false);

    // Optional snippet preview row showing Page # + source tag (PDF / Text)
    if (has_snip) {
        const auto& cur = find_hits_[static_cast<size_t>(find_cur_idx_)];
        char meta[64]{};
        std::snprintf(
            meta, sizeof(meta), "%s %zu · %s",
            tr(vi, "Page", "Trang"),
            cur.page_index + 1,
            cur.is_pdf ? "PDF" : tr(vi, "Text", "Chữ")
        );
        r.draw_line(bar_x + 10.0f, bar_y + 41.0f, bar_x + bar_w - 10.0f, bar_y + 41.0f, thm.divider, 0.8f, false);
        r.draw_text(meta, {bar_x + 10.0f, bar_y + 44.0f, 88.0f, 18.0f}, 10.6f, thm.accent, true, 0);
        r.draw_text(cur.snippet, {bar_x + 100.0f, bar_y + 44.0f, bar_w - 110.0f, 18.0f}, 10.8f, thm.text_secondary, false, 0);
    }
}

bool SwiftNoteApp::handle_find_bar_click(float sx, float sy) {
    for (const auto& h : find_bar_hits_) {
        if (!h.rect.contains(sx, sy)) continue;
        if (h.kind == 1) {
            jump_to_find_hit(-1);
            return true;
        }
        if (h.kind == 2) {
            jump_to_find_hit(1);
            return true;
        }
        if (h.kind == 3) {
            close_find_bar();
            return true;
        }
    }
    return true;
}

bool SwiftNoteApp::handle_find_bar_key(uint32_t vk, bool ctrl, bool shift) {
    constexpr uint32_t kVkBack = 0x08;
    constexpr uint32_t kVkReturn = 0x0D;
    constexpr uint32_t kVkEscape = 0x1B;

    if (ctrl && vk == 'F') {
        // Keep open and re-run search
        run_document_search(true);
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (vk == kVkEscape) {
        close_find_bar();
        return true;
    }
    if (vk == kVkReturn) {
        jump_to_find_hit(shift ? -1 : 1);
        return true;
    }
    if (vk == kVkBack) {
        while (!find_query_.empty()) {
            const unsigned char b = static_cast<unsigned char>(find_query_.back());
            find_query_.pop_back();
            if ((b & 0xC0u) != 0x80u) break;
        }
        run_document_search(true);
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (ctrl && vk == 'V' && host_.read_clipboard_text) {
        std::string pasted = host_.read_clipboard_text();
        while (!pasted.empty() && (pasted.back() == '\r' || pasted.back() == '\n')) pasted.pop_back();
        if (find_query_.size() + pasted.size() <= 96) {
            find_query_ += pasted;
            run_document_search(true);
            if (host_.request_redraw) host_.request_redraw();
        }
        return true;
    }
    // Swallow non-Ctrl keys so typing inside Find Bar never triggers single-key tool shortcuts!
    return !ctrl;
}

void SwiftNoteApp::handle_find_bar_char(uint32_t codepoint) {
    if (codepoint < 32u || find_query_.size() >= 96) return;
    if (codepoint <= 0x7Fu) {
        find_query_.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FFu) {
        find_query_.push_back(static_cast<char>(0xC0u | (codepoint >> 6)));
        find_query_.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
    } else if (codepoint <= 0xFFFFu) {
        find_query_.push_back(static_cast<char>(0xE0u | (codepoint >> 12)));
        find_query_.push_back(static_cast<char>(0x80u | ((codepoint >> 6) & 0x3Fu)));
        find_query_.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
    } else if (codepoint <= 0x10FFFFu) {
        find_query_.push_back(static_cast<char>(0xF0u | (codepoint >> 18)));
        find_query_.push_back(static_cast<char>(0x80u | ((codepoint >> 12) & 0x3Fu)));
        find_query_.push_back(static_cast<char>(0x80u | ((codepoint >> 6) & 0x3Fu)));
        find_query_.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
    }
    run_document_search(true);
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::on_window_minimized() {
    if (!engine_) return;
    SnVaultSettings vs{};
    sn_vault_get_settings(engine_, &vs);
    if (!vs.e2ee_auto_lock_minimize || !sn_doc_is_encrypted(engine_)) return;

    if (!current_file_path_.empty() && has_ext_ci(current_file_path_, ".swnote")) {
        (void)sn_doc_save_swnote(engine_, current_file_path_.c_str());
    }
    clear_recovery_draft();
    sn_doc_lock_and_close(engine_);
    current_file_path_.clear();
    sync_autosave_revisions();
    if (renderer_) renderer_->invalidate_all_caches();
    save_settings();
    sync_window_title();
}

void SwiftNoteApp::load_settings() {
    if (!engine_ || settings_path_.empty()) return;
    (void)sn_settings_load(engine_, settings_path_.c_str());
}

void SwiftNoteApp::save_settings() const {
    if (!engine_ || settings_path_.empty()) return;
    (void)sn_settings_save(engine_, settings_path_.c_str());
}

void SwiftNoteApp::show_toast(std::string text, uint64_t duration_ms) {
    announce_a11y(text);
    toast_text_ = std::move(text);
    const uint64_t now = host_.now_ms ? host_.now_ms() : 0;
    toast_until_ms_ = now + duration_ms;
}

bool SwiftNoteApp::point_in_toolbar_chrome(float sx, float sy) const noexcept {
    if (focus_mode_) return false;
    if (has_tab_strip() && tab_strip_rect_.contains(sx, sy)) {
        return true;
    }
    if (!is_floating_pill()) {
        return sy <= kPureTopBarHeight;
    }
    return pill_left_rect_.contains(sx, sy) ||
           pill_center_rect_.contains(sx, sy) ||
           pill_right_rect_.contains(sx, sy);
}

void SwiftNoteApp::attach_renderer(IGpuRenderer* renderer) {
    renderer_ = renderer;
    if (renderer_) {
        viewport_w_ = renderer_->dip_width();
        viewport_h_ = renderer_->dip_height();
        fit_width_initially();
        update_sidebar_target();
        sidebar_visual_w_ = sidebar_target_w_;
        clamp_camera();
        layout_toolbar();
    }
}

void SwiftNoteApp::on_resize(float dip_w, float dip_h) {
    viewport_w_ = std::max(320.0f, dip_w);
    viewport_h_ = std::max(240.0f, dip_h);
    if (!initial_fit_done_) {
        fit_width_initially();
    }
    update_sidebar_target();
    clamp_camera();
    clamp_sidebar_scroll();
    layout_toolbar();
}

void SwiftNoteApp::fit_width_initially() {
    if (!engine_) return;
    SnPageInfo p0{};
    if (sn_doc_get_page_info(engine_, 0, &p0) && p0.width > 10.0) {
        const double avail_w = std::max(320.0, static_cast<double>(viewport_w_) - 44.0);
        camera_.zoom = clamp_d(avail_w / p0.width, 0.75, 1.85);
        camera_.scroll_x = 0.0;
        camera_.scroll_y = is_floating_pill() ? (-62.0 / camera_.zoom) : (-16.0 / camera_.zoom);
        initial_fit_done_ = true;
    }
}

void SwiftNoteApp::update_sidebar_target() {
    if (!engine_) return;
    if (focus_mode_) {
        sidebar_target_w_ = 0.0f;
        return;
    }
    const double max_page_w = std::max(400.0, sn_doc_max_width(engine_));
    const float page_screen_w = static_cast<float>(max_page_w * camera_.zoom);
    const float free_w = viewport_w_ - page_screen_w;

    if (sidebar_auto_open_) {
        if (free_w < kSidebarFullWidth + 8.0f) {
            sidebar_auto_open_ = false;
        }
    } else {
        if (free_w >= kSidebarFullWidth + 30.0f) {
            sidebar_auto_open_ = true;
        }
    }

    if (sidebar_mode_ == SidebarMode::ForceClosed && !sidebar_auto_open_) {
        sidebar_mode_ = SidebarMode::Auto;
    }

    bool should_open = false;
    switch (sidebar_mode_) {
    case SidebarMode::Auto:        should_open = sidebar_auto_open_; break;
    case SidebarMode::ForceOpen:   should_open = true; break;
    case SidebarMode::ForceClosed: should_open = false; break;
    }
    sidebar_target_w_ = should_open ? kSidebarFullWidth : 0.0f;
}

void SwiftNoteApp::action_toggle_sidebar() {
    if (focus_mode_) {
        focus_mode_ = false;
    }
    const bool currently_open = (sidebar_target_w_ > 1.0f);
    sidebar_mode_ = currently_open ? SidebarMode::ForceClosed : SidebarMode::ForceOpen;
    update_sidebar_target();
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::action_toggle_blackboard() {
    if (!engine_) return;
    const bool next = !is_blackboard();
    sn_view_set_blackboard(engine_, next);
    save_settings();
    if (renderer_) {
        renderer_->invalidate_page_thumbnails();
    }
    sync_titlebar_theme();
    const bool vi = is_vi();
    show_toast(next ? tr(vi, "Blackboard Mode On", "Đã bật chế độ Bảng đen")
                    : tr(vi, "Light Paper Mode On", "Đã bật chế độ Giấy sáng"), 1500);
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::action_toggle_focus_mode() {
    focus_mode_ = !focus_mode_;
    open_flyout_ = FlyoutKind::None;
    rebinding_shortcut_idx_ = -1;
    update_sidebar_target();
    clamp_camera();
    const bool vi = is_vi();
    show_toast(focus_mode_ ? tr(vi, "Focus Mode · Press Tab to exit", "Chế độ Tập trung · Nhấn Tab để thoát")
                           : tr(vi, "Toolbar Restored", "Đã hiện lại thanh công cụ"), 1600);
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::action_toggle_fullscreen() {
    if (host_.toggle_fullscreen) {
        host_.toggle_fullscreen();
    }
}

void SwiftNoteApp::sync_window_title() {
    if (!engine_ || !host_.set_window_title) return;
    char title_buf[128]{};
    sn_doc_get_title(engine_, title_buf, sizeof(title_buf));
    const size_t total = sn_doc_page_count(engine_);
    const float top = canvas_top_y();
    const double mid_cy = camera_.scroll_y + static_cast<double>(viewport_h_ - top) * 0.35 / camera_.zoom;
    const int32_t cur = sn_doc_page_index_at_y(engine_, mid_cy) + 1;
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);

    const bool is_enc = sn_doc_is_encrypted(engine_);
    char out[256]{};
    std::snprintf(
        out,
        sizeof(out),
        "%s%s (%d/%zu)%s - Swift note S",
        is_enc ? "[E2EE] " : "",
        title_buf[0] ? title_buf : "grid",
        cur,
        total,
        ts.dirty ? " *" : ""
    );
    if (last_window_title_ != out) {
        last_window_title_ = out;
        host_.set_window_title(last_window_title_);
    }
}

void SwiftNoteApp::clamp_camera(bool allow_top_rubber_band) {
    if (!engine_) return;
    const double total_h = sn_doc_total_height(engine_);
    const double max_w = sn_doc_max_width(engine_);
    const float top = canvas_top_y();
    const double view_h_canvas = static_cast<double>(std::max(100.0f, viewport_h_ - top)) / camera_.zoom;
    const double avail_w_screen = static_cast<double>(canvas_width());

    const double top_pad = is_floating_pill() ? 64.0 : 28.0;
    const double min_y = -top_pad / camera_.zoom;
    const double max_y = std::max(min_y, total_h - view_h_canvas * 0.55);

    if (allow_top_rubber_band && camera_.scroll_y < min_y) {
        const double max_elastic = 96.0 / camera_.zoom;
        const double over = min_y - camera_.scroll_y;
        const double damped = max_elastic * (1.0 - std::exp(-over / max_elastic));
        camera_.scroll_y = min_y - damped;
    } else if (camera_.scroll_y < min_y) {
        if (!panning_ && !wheel_smooth_active_) {
            camera_.scroll_y = min_y;
        } else {
            camera_.scroll_y = std::max(camera_.scroll_y, min_y - 96.0 / camera_.zoom);
        }
    }
    if (camera_.scroll_y > max_y) {
        camera_.scroll_y = max_y;
    }

    const double page_screen_w = max_w * camera_.zoom;
    if (page_screen_w <= avail_w_screen - 16.0) {
        camera_.scroll_x = 0.0;
    } else {
        const double max_pan_x = (page_screen_w - avail_w_screen + 48.0) / (2.0 * camera_.zoom);
        camera_.scroll_x = clamp_d(camera_.scroll_x, -max_pan_x, max_pan_x);
    }
}

bool SwiftNoteApp::maybe_auto_append_page(double desired_scroll_y, double velocity_y, uint64_t now_ms) {
    if (!engine_ || auto_appended_this_gesture_) return false;
    if (now_ms > 0 && now_ms < last_auto_append_ms_ + 550) return false;

    const size_t count = sn_doc_page_count(engine_);
    if (count == 0) return false;

    const double total_h = sn_doc_total_height(engine_);
    const float top = canvas_top_y();
    const double view_h_canvas = static_cast<double>(std::max(100.0f, viewport_h_ - top)) / camera_.zoom;
    const double top_pad = is_floating_pill() ? 64.0 : 28.0;
    const double min_y = -top_pad / camera_.zoom;
    const double max_y = std::max(min_y, total_h - view_h_canvas * 0.55);

    const bool pushing_past_end = (desired_scroll_y > max_y + 4.0) ||
                                  (desired_scroll_y >= max_y - 2.0 && velocity_y > 100.0);
    if (!pushing_past_end) return false;

    SnPageInfo last_pi{};
    if (count >= 2 && sn_doc_get_page_info(engine_, count - 1, &last_pi) &&
        last_pi.stroke_count == 0 && last_pi.image_count == 0) {
        return false;
    }

    const int32_t new_idx = sn_doc_add_page(engine_);
    if (new_idx >= 0) {
        auto_appended_this_gesture_ = true;
        last_auto_append_ms_ = now_ms;
        clamp_sidebar_scroll();
        sync_window_title();
        return true;
    }
    return false;
}

void SwiftNoteApp::reset_pan_history(uint64_t now_ms) noexcept {
    pan_history_count_ = 0;
    pan_history_head_ = 0;
    record_pan_sample(now_ms);
}

void SwiftNoteApp::record_pan_sample(uint64_t now_ms) noexcept {
    if (pan_history_count_ > 0) {
        const size_t newest_idx = (pan_history_head_ + kPanHistoryCap - 1) % kPanHistoryCap;
        if (pan_history_[newest_idx].time_ms >= now_ms) {
            // Multiple burst packets arrived within the same ms (e.g. after a frame stall):
            // update position in-place so the time span never collapses to 0ms!
            pan_history_[newest_idx].scroll_x = camera_.scroll_x;
            pan_history_[newest_idx].scroll_y = camera_.scroll_y;
            return;
        }
    }
    pan_history_[pan_history_head_] = {now_ms, camera_.scroll_x, camera_.scroll_y};
    pan_history_head_ = (pan_history_head_ + 1) % kPanHistoryCap;
    if (pan_history_count_ < kPanHistoryCap) {
        ++pan_history_count_;
    }
}

void SwiftNoteApp::compute_pan_release_velocity(uint64_t now_ms, double& out_vx, double& out_vy) const noexcept {
    out_vx = 0.0;
    out_vy = 0.0;
    if (pan_history_count_ < 2) return;

    const size_t newest_idx = (pan_history_head_ + kPanHistoryCap - 1) % kPanHistoryCap;
    const PanSample& newest = pan_history_[newest_idx];

    // If the user held the pointer still for >55ms before lifting, stop cleanly without inertia drift.
    if (now_ms > newest.time_ms + 55ULL) return;

    // Measure net displacement across a ~75ms sliding window (immune to per-packet dt/stutter spikes!).
    constexpr uint64_t kWindowMs = 75ULL;
    size_t oldest_idx = newest_idx;
    for (size_t k = 1; k < pan_history_count_; ++k) {
        const size_t idx = (pan_history_head_ + kPanHistoryCap - 1 - k) % kPanHistoryCap;
        const PanSample& s = pan_history_[idx];
        oldest_idx = idx;
        if (newest.time_ms >= s.time_ms + kWindowMs) {
            break;
        }
    }

    const PanSample& oldest = pan_history_[oldest_idx];
    if (newest.time_ms <= oldest.time_ms) return;
    const uint64_t span_ms = newest.time_ms - oldest.time_ms;
    if (span_ms < 12ULL) return;

    const double span_s = static_cast<double>(span_ms) / 1000.0;
    double vx = (newest.scroll_x - oldest.scroll_x) / span_s;
    double vy = (newest.scroll_y - oldest.scroll_y) / span_s;

    const double zoom = std::max(0.25, camera_.zoom);
    const double screen_speed = std::hypot(vx, vy) * zoom;

    // Deadzone for deliberate slow positioning so releasing doesn't drift.
    constexpr double kMinScreenVel = 55.0;
    if (screen_speed < kMinScreenVel) return;

    // Cap peak inertia speed in screen DIP/s so a flick never launches uncontrollably.
    constexpr double kMaxScreenVel = 2400.0;
    if (screen_speed > kMaxScreenVel) {
        const double scale = kMaxScreenVel / screen_speed;
        vx *= scale;
        vy *= scale;
    }

    out_vx = vx;
    out_vy = vy;
}

void SwiftNoteApp::tick_animations(uint64_t now_ms) {
    // When waking from 0%-CPU idle sleep (gap > 100 ms), start with a nominal 16ms (60Hz) frame step
    // so short mouse scrolls respond immediately on frame 1 and decelerate monotonically at 60-240Hz.
    double dt = 0.016;
    if (last_tick_ms_ > 0 && now_ms > last_tick_ms_) {
        const uint64_t delta_ms = now_ms - last_tick_ms_;
        dt = (delta_ms > 100ULL)
            ? 0.016
            : clamp_d(static_cast<double>(delta_ms) / 1000.0, 0.002, 0.033);
    }
    last_tick_ms_ = now_ms;
    const float dtf = static_cast<float>(dt);

    bool moved = false;

    // 0. Apple Spring Micro-Animations (instantly snapped when Accessibility Reduced Motion is active)
    const bool reduced = ui_prefs_.reduced_motion;
    if (reduced) {
        flyout_anim_ = 1.0f;
        press_scale_ = (pressed_action_ != 0) ? 0.96f : 1.0f;
        settings_tab_anim_ = static_cast<float>(static_cast<int>(settings_tab_));
    } else {
        if (flyout_anim_ < 0.999f) {
            flyout_anim_ += (1.0f - flyout_anim_) * (1.0f - std::exp(-22.0f * dtf));
            if (flyout_anim_ > 0.995f) flyout_anim_ = 1.0f;
        }
        const float target_scale = (pressed_action_ != 0) ? 0.92f : 1.0f;
        if (std::abs(press_scale_ - target_scale) > 0.002f) {
            press_scale_ += (target_scale - press_scale_) * (1.0f - std::exp(-28.0f * dtf));
            if (std::abs(press_scale_ - target_scale) <= 0.002f) press_scale_ = target_scale;
        }
        const float target_tab = static_cast<float>(static_cast<int>(settings_tab_));
        if (std::abs(settings_tab_anim_ - target_tab) > 0.003f) {
            settings_tab_anim_ += (target_tab - settings_tab_anim_) * (1.0f - std::exp(-20.0f * dtf));
            if (std::abs(settings_tab_anim_ - target_tab) <= 0.003f) settings_tab_anim_ = target_tab;
        }
    }
    if (engine_) {
        SnToolState ts{};
        sn_tool_get_state(engine_, &ts);
        SnVaultSettings vs{};
        sn_vault_get_settings(engine_, &vs);
        SnInkPrefs ip{};
        sn_ink_prefs_get(engine_, &ip);
        const float sw_targets[17] = {
            ts.blackboard_mode ? 1.0f : 0.0f,
            focus_mode_ ? 1.0f : 0.0f,
            ts.hold_to_shape_enabled ? 1.0f : 0.0f,
            ts.back_to_pen_after_erase ? 1.0f : 0.0f,
            ts.pen_only_palm_rejection ? 1.0f : 0.0f,
            paper_apply_all_pages_ ? 1.0f : 0.0f,
            ts.auto_save_enabled ? 1.0f : 0.0f,
            ts.eraser_pencil_only ? 1.0f : 0.0f,
            vs.cloud_conflict_safe ? 1.0f : 0.0f,
            vs.e2ee_auto_lock_minimize ? 1.0f : 0.0f,
            ip.nib_prediction_enabled ? 1.0f : 0.0f,
            ip.scribble_erase_enabled ? 1.0f : 0.0f,
            ip.laser_spotlight ? 1.0f : 0.0f,
            ip.latex_auto_render ? 1.0f : 0.0f,
            ip.audio_ink_sync_highlight ? 1.0f : 0.0f,
            ui_prefs_.high_contrast ? 1.0f : 0.0f,
            ui_prefs_.reduced_motion ? 1.0f : 0.0f,
        };
        const float sw_alpha = reduced ? 1.0f : (1.0f - std::exp(-20.0f * dtf));
        for (size_t i = 0; i < 17; ++i) {
            if (reduced || std::abs(switch_anim_[i] - sw_targets[i]) <= 0.004f) {
                switch_anim_[i] = sw_targets[i];
            } else {
                switch_anim_[i] += (sw_targets[i] - switch_anim_[i]) * sw_alpha;
                if (std::abs(switch_anim_[i] - sw_targets[i]) <= 0.004f) switch_anim_[i] = sw_targets[i];
            }
        }
        SnBrushStyle active_st{};
        sn_tool_get_pen_slot(engine_, ts.active_pen_slot, &active_st);
        const float ui_scale_idx = (ui_prefs_.ui_scale >= 1.20f) ? 2.0f : (ui_prefs_.ui_scale >= 1.08f ? 1.0f : 0.0f);
        const float seg_targets[8] = {
            static_cast<float>(ts.ui_theme),
            static_cast<float>(static_cast<int>(sidebar_mode_)),
            static_cast<float>(ts.language),
            static_cast<float>(ts.stabilizer_preset),
            static_cast<float>(active_st.kind),
            static_cast<float>(active_st.pattern),
            ui_scale_idx,
            static_cast<float>(std::min<uint32_t>(2u, ui_prefs_.linux_renderer_pref)),
        };
        const float seg_alpha = reduced ? 1.0f : (1.0f - std::exp(-22.0f * dtf));
        for (size_t i = 0; i < 8; ++i) {
            if (reduced || std::abs(seg_anim_[i] - seg_targets[i]) <= 0.004f) {
                seg_anim_[i] = seg_targets[i];
            } else {
                seg_anim_[i] += (seg_targets[i] - seg_anim_[i]) * seg_alpha;
                if (std::abs(seg_anim_[i] - seg_targets[i]) <= 0.004f) seg_anim_[i] = seg_targets[i];
            }
        }
    }

    // 1. Hold-to-Shape Dwell Detection while pen/mouse holds still on live wet stroke!
    if (active_drawing_ && dwell_armed_ && !hold_shape_locked_ && engine_) {
        SnToolState ts{};
        sn_tool_get_state(engine_, &ts);
        if (ts.hold_to_shape_enabled && ts.ink_mode == SN_INK_MODE_FREEHAND) {
            const uint64_t dwell_req = std::max<uint64_t>(200, ts.hold_to_shape_ms);
            if (now_ms >= dwell_since_ms_ + dwell_req) {
                if (sn_ink_try_hold_shape(engine_)) {
                    hold_shape_locked_ = true;
                    dwell_armed_ = false;
                    shape_pulse_sx_ = dwell_anchor_sx_;
                    shape_pulse_sy_ = dwell_anchor_sy_;
                    shape_pulse_start_ms_ = now_ms;
                    shape_pulse_until_ms_ = now_ms + 420;
                    if (renderer_) renderer_->reset_wet_ink();
                    show_toast(tr(is_vi(), "Shape snapped · Drag to adjust", "Đã nhận diện hình · Kéo để điều chỉnh"), 1300);
                } else {
                    dwell_since_ms_ = now_ms;
                }
            }
        }
    }

    // 2. Smooth sidebar slide-in / slide-out animation
    if (std::abs(sidebar_visual_w_ - sidebar_target_w_) > 0.4f) {
        const float alpha = 1.0f - std::exp(-16.0f * dtf);
        sidebar_visual_w_ += (sidebar_target_w_ - sidebar_visual_w_) * alpha;
        if (std::abs(sidebar_visual_w_ - sidebar_target_w_) <= 0.4f) {
            sidebar_visual_w_ = sidebar_target_w_;
        }
        moved = true;
    }

    // 3. Smooth kinetic momentum in Sidebar list
    if (std::abs(sidebar_vel_y_) > 4.0f) {
        sidebar_scroll_y_ += sidebar_vel_y_ * dtf;
        clamp_sidebar_scroll();
        sidebar_vel_y_ *= std::exp(-10.5f * dtf);
        if (std::abs(sidebar_vel_y_) <= 4.0f) sidebar_vel_y_ = 0.0f;
    }

    // 4. Smooth page-jump scroll animation
    if (smooth_scroll_active_) {
        const double diff = smooth_scroll_target_y_ - camera_.scroll_y;
        if (std::abs(diff) < 0.8) {
            camera_.scroll_y = smooth_scroll_target_y_;
            smooth_scroll_active_ = false;
        } else {
            const double alpha = 1.0 - std::exp(-14.0 * dt);
            camera_.scroll_y += diff * alpha;
        }
        moved = true;
    }

    // 5. Silky 1st-Order Exponential Ease-Out Mouse Wheel Glide
    //    (immediate frame-1 motion — zero initial hesitation, zero acceleration lurch, 0% overshoot!)
    if (wheel_smooth_active_) {
        constexpr double kWheelLambda = 16.0;
        const double diff = wheel_target_y_ - camera_.scroll_y;
        if (reduced || std::abs(diff) < 0.25) {
            camera_.scroll_y = wheel_target_y_;
            wheel_smooth_active_ = false;
        } else {
            const double alpha = 1.0 - std::exp(-kWheelLambda * dt);
            const double step = diff * alpha;
            camera_.scroll_y += step;
            if (step > 0.0) {
                maybe_auto_append_page(wheel_target_y_, step / dt, now_ms);
            }
        }
        moved = true;
    }

    // 5b. Identical Smooth Exponential Wheel Glide for Right Split-View Reference Pane
    if (split_wheel_active_) {
        constexpr double kWheelLambda = 16.0;
        const double diff = split_wheel_target_y_ - split_camera_.scroll_y;
        if (reduced || std::abs(diff) < 0.25) {
            split_camera_.scroll_y = split_wheel_target_y_;
            split_wheel_active_ = false;
        } else {
            const double alpha = 1.0 - std::exp(-kWheelLambda * dt);
            split_camera_.scroll_y += diff * alpha;
        }
        clamp_split_camera();
    }

    // 6. Smooth Kinetic Momentum Inertia after Mouse/Pen Drag-Scroll
    const double stop_vel = 6.0 / std::max(0.25, camera_.zoom);
    if (!panning_ && (std::abs(scroll_vel_x_) > stop_vel || std::abs(scroll_vel_y_) > stop_vel)) {
        camera_.scroll_x += scroll_vel_x_ * dt;
        camera_.scroll_y += scroll_vel_y_ * dt;
        if (scroll_vel_y_ > 20.0) {
            maybe_auto_append_page(camera_.scroll_y, scroll_vel_y_, now_ms);
        }
        const double decay = std::exp(-7.0 * dt);
        scroll_vel_x_ *= decay;
        scroll_vel_y_ *= decay;
        if (std::abs(scroll_vel_x_) <= stop_vel) scroll_vel_x_ = 0.0;
        if (std::abs(scroll_vel_y_) <= stop_vel) scroll_vel_y_ = 0.0;
        moved = true;
    }

    // 7. Gentle Apple-style top boundary spring rubber-band recovery!
    const double top_pad = is_floating_pill() ? 64.0 : 28.0;
    const double min_y = -top_pad / camera_.zoom;
    if (!panning_ && camera_.scroll_y < min_y - 0.3) {
        const double spring_alpha = 1.0 - std::exp(-14.5 * dt);
        camera_.scroll_y += (min_y - camera_.scroll_y) * spring_alpha;
        if (wheel_smooth_active_ && wheel_target_y_ < min_y) {
            wheel_target_y_ += (min_y - wheel_target_y_) * spring_alpha;
        }
        if (std::abs(min_y - camera_.scroll_y) <= 0.35) {
            camera_.scroll_y = min_y;
            if (wheel_target_y_ < min_y) wheel_target_y_ = min_y;
        }
        scroll_vel_y_ *= 0.6;
        moved = true;
    }

    if (moved) {
        clamp_camera(panning_);
        sync_window_title();
    }
}

bool SwiftNoteApp::needs_continuous_animation() const noexcept {
    const uint64_t now = host_.now_ms ? host_.now_ms() : 0;
    if (flyout_anim_ < 0.999f) return true;
    const float target_scale = (pressed_action_ != 0) ? 0.92f : 1.0f;
    if (std::abs(press_scale_ - target_scale) > 0.002f) return true;
    if (std::abs(settings_tab_anim_ - static_cast<float>(static_cast<int>(settings_tab_))) > 0.003f) return true;
    if (engine_ && !ui_prefs_.reduced_motion) {
        SnToolState ts{};
        sn_tool_get_state(engine_, &ts);
        SnVaultSettings vs{};
        sn_vault_get_settings(engine_, &vs);
        SnInkPrefs ip{};
        sn_ink_prefs_get(engine_, &ip);
        const float sw_targets[17] = {
            ts.blackboard_mode ? 1.0f : 0.0f,
            focus_mode_ ? 1.0f : 0.0f,
            ts.hold_to_shape_enabled ? 1.0f : 0.0f,
            ts.back_to_pen_after_erase ? 1.0f : 0.0f,
            ts.pen_only_palm_rejection ? 1.0f : 0.0f,
            paper_apply_all_pages_ ? 1.0f : 0.0f,
            ts.auto_save_enabled ? 1.0f : 0.0f,
            ts.eraser_pencil_only ? 1.0f : 0.0f,
            vs.cloud_conflict_safe ? 1.0f : 0.0f,
            vs.e2ee_auto_lock_minimize ? 1.0f : 0.0f,
            ip.nib_prediction_enabled ? 1.0f : 0.0f,
            ip.scribble_erase_enabled ? 1.0f : 0.0f,
            ip.laser_spotlight ? 1.0f : 0.0f,
            ip.latex_auto_render ? 1.0f : 0.0f,
            ip.audio_ink_sync_highlight ? 1.0f : 0.0f,
            ui_prefs_.high_contrast ? 1.0f : 0.0f,
            ui_prefs_.reduced_motion ? 1.0f : 0.0f,
        };
        for (size_t i = 0; i < 17; ++i) {
            if (std::abs(switch_anim_[i] - sw_targets[i]) > 0.004f) return true;
        }
        SnBrushStyle active_st{};
        sn_tool_get_pen_slot(engine_, ts.active_pen_slot, &active_st);
        const float ui_scale_idx = (ui_prefs_.ui_scale >= 1.20f) ? 2.0f : (ui_prefs_.ui_scale >= 1.08f ? 1.0f : 0.0f);
        const float seg_targets[8] = {
            static_cast<float>(ts.ui_theme),
            static_cast<float>(static_cast<int>(sidebar_mode_)),
            static_cast<float>(ts.language),
            static_cast<float>(ts.stabilizer_preset),
            static_cast<float>(active_st.kind),
            static_cast<float>(active_st.pattern),
            ui_scale_idx,
            static_cast<float>(std::min<uint32_t>(2u, ui_prefs_.linux_renderer_pref)),
        };
        for (size_t i = 0; i < 8; ++i) {
            if (std::abs(seg_anim_[i] - seg_targets[i]) > 0.004f) return true;
        }
    }
    if (std::abs(sidebar_visual_w_ - sidebar_target_w_) > 0.4f) return true;
    if (std::abs(sidebar_vel_y_) > 4.0f) return true;
    if (smooth_scroll_active_ || wheel_smooth_active_ || split_wheel_active_) return true;
    const double stop_vel = 6.0 / std::max(0.25, camera_.zoom);
    if (!panning_ && (std::abs(scroll_vel_x_) > stop_vel || std::abs(scroll_vel_y_) > stop_vel)) return true;
    const double top_pad = is_floating_pill() ? 64.0 : 28.0;
    const double min_y = -top_pad / camera_.zoom;
    if (!panning_ && camera_.scroll_y < min_y - 0.3) return true;
    if (active_drawing_ && dwell_armed_ && !hold_shape_locked_) return true;
    if (shape_pulse_until_ms_ > now) return true;
    if (!laser_trail_.empty()) return true;
    if (renderer_ && renderer_->has_pending_pdf_uploads()) return true;
    return false;
}

uint32_t SwiftNoteApp::next_idle_wait_ms() const noexcept {
    constexpr uint32_t kInfiniteWait = 0xFFFFFFFFu;
    if (needs_continuous_animation()) return 0u;

    const uint64_t now = host_.now_ms ? host_.now_ms() : 0;
    uint32_t wait_ms = kInfiniteWait;

    if (text_edit_active_) {
        const uint64_t rem = 530ULL - (now % 530ULL);
        wait_ms = std::min<uint32_t>(wait_ms, static_cast<uint32_t>(std::max<uint64_t>(16ULL, rem)));
    }
    if (!toast_text_.empty()) {
        const uint64_t rem = (toast_until_ms_ > now) ? (toast_until_ms_ - now) : 16ULL;
        wait_ms = std::min<uint32_t>(wait_ms, static_cast<uint32_t>(std::min<uint64_t>(rem, 60000ULL)));
    }
    if (needs_autosave_tick()) {
        wait_ms = std::min<uint32_t>(wait_ms, 150u);
    }
    if (audio_playing_) {
        wait_ms = std::min<uint32_t>(wait_ms, 80u);
    } else if (audio_recording_) {
        wait_ms = std::min<uint32_t>(wait_ms, 250u);
    }
    if (renderer_) {
        const uint32_t pdf_settle = renderer_->pending_pdf_settle_ms();
        if (pdf_settle != kInfiniteWait) {
            wait_ms = std::min<uint32_t>(wait_ms, std::max<uint32_t>(1u, pdf_settle));
        }
    }
    return wait_ms;
}

bool SwiftNoteApp::is_active_inking() const noexcept {
    return active_drawing_ || active_erasing_ || active_lasso_ || active_selection_drag_ ||
           active_spacer_ ||
           active_img_handle_ != ImageHandle::None || active_obj_handle_ != ImageHandle::None ||
           marquee_active_ || shape_creating_ || text_creating_;
}

bool SwiftNoteApp::is_scrolling_active() const noexcept {
    const double stop_vel = 6.0 / std::max(0.25, camera_.zoom);
    return smooth_scroll_active_ || wheel_smooth_active_ || split_wheel_active_ ||
           panning_ || split_panning_ || dragging_scrollbar_ ||
           std::abs(scroll_vel_x_) > stop_vel || std::abs(scroll_vel_y_) > stop_vel;
}

bool SwiftNoteApp::hit_test_ruler(double cx, double cy, bool& on_rotate_handle) const {
    on_rotate_handle = false;
    if (!ruler_.visible) return false;
    const double dx = cx - ruler_.center_x;
    const double dy = cy - ruler_.center_y;
    const double c = std::cos(-ruler_.angle_rad);
    const double s = std::sin(-ruler_.angle_rad);
    const double lx = dx * c - dy * s;
    const double ly = dx * s + dy * c;
    if (std::abs(lx) <= ruler_.length * 0.5 && std::abs(ly) <= ruler_.width * 0.5) {
        const double knob_off = ruler_.length * 0.5 - 18.0 / camera_.zoom;
        const double hit_r = 22.0 / camera_.zoom;
        if (std::hypot(lx - knob_off, ly) <= hit_r || std::hypot(lx + knob_off, ly) <= hit_r) {
            on_rotate_handle = true;
        }
        return true;
    }
    return false;
}

void SwiftNoteApp::snap_to_ruler_if_near(double& cx, double& cy) const {
    if (!ruler_.visible) return;
    const double dx = cx - ruler_.center_x;
    const double dy = cy - ruler_.center_y;
    const double c = std::cos(-ruler_.angle_rad);
    const double s = std::sin(-ruler_.angle_rad);
    const double lx = dx * c - dy * s;
    const double ly = dx * s + dy * c;

    const double half_l = ruler_.length * 0.5 + 18.0;
    const double half_w = ruler_.width * 0.5;
    const double snap_band = 18.0 / camera_.zoom;

    if (std::abs(lx) <= half_l) {
        double snapped_ly = ly;
        bool snapped = false;
        if (std::abs(ly - (-half_w)) <= snap_band) {
            snapped_ly = -half_w - 2.0 / camera_.zoom;
            snapped = true;
        } else if (std::abs(ly - half_w) <= snap_band) {
            snapped_ly = half_w + 2.0 / camera_.zoom;
            snapped = true;
        }
        if (snapped) {
            const double rc = std::cos(ruler_.angle_rad);
            const double rs = std::sin(ruler_.angle_rad);
            cx = ruler_.center_x + lx * rc - snapped_ly * rs;
            cy = ruler_.center_y + lx * rs + snapped_ly * rc;
        }
    }
}

bool SwiftNoteApp::hit_test_selected_image_adorner(float sx, float sy, ImageHandle& out_handle) const {
    out_handle = ImageHandle::None;
    if (!engine_) return false;
    int32_t pidx = -1;
    SnImageView img{};
    if (!sn_image_get_selected(engine_, &pidx, &img) || pidx < 0) return false;

    SnPageInfo pi{};
    if (!sn_doc_get_page_info(engine_, static_cast<size_t>(pidx), &pi)) return false;

    const float cl = canvas_left();
    const float cw = canvas_width();
    const float top = canvas_top_y();
    const double ox = -pi.width * 0.5;
    const double oy = pi.offset_y;

    const Vec2 tl = camera_.canvas_to_screen(ox + img.x, oy + img.y, cl, cw, top);
    const Vec2 br = camera_.canvas_to_screen(ox + img.x + img.width, oy + img.y + img.height, cl, cw, top);

    const float del_cx = br.x + 12.0f;
    const float del_cy = tl.y - 12.0f;
    if (std::hypot(sx - del_cx, sy - del_cy) <= 13.0f) {
        out_handle = ImageHandle::DeleteBtn;
        return true;
    }

    constexpr float kHitR = 11.0f;
    if (std::hypot(sx - tl.x, sy - tl.y) <= kHitR) { out_handle = ImageHandle::TopLeft; return true; }
    if (std::hypot(sx - br.x, sy - tl.y) <= kHitR) { out_handle = ImageHandle::TopRight; return true; }
    if (std::hypot(sx - tl.x, sy - br.y) <= kHitR) { out_handle = ImageHandle::BottomLeft; return true; }
    if (std::hypot(sx - br.x, sy - br.y) <= kHitR) { out_handle = ImageHandle::BottomRight; return true; }

    if (sx >= tl.x && sx <= br.x && sy >= tl.y && sy <= br.y) {
        out_handle = ImageHandle::Body;
        return true;
    }
    return false;
}

void SwiftNoteApp::render_image_adorner(IGpuRenderer& r) {
    if (!engine_) return;
    int32_t pidx = -1;
    SnImageView img{};
    if (!sn_image_get_selected(engine_, &pidx, &img) || pidx < 0) return;

    SnPageInfo pi{};
    if (!sn_doc_get_page_info(engine_, static_cast<size_t>(pidx), &pi)) return;

    const UiTheme thm = current_ui_theme();
    const float cl = canvas_left();
    const float cw = canvas_width();
    const float top = canvas_top_y();
    const double ox = -pi.width * 0.5;
    const double oy = pi.offset_y;

    const Vec2 tl = camera_.canvas_to_screen(ox + img.x, oy + img.y, cl, cw, top);
    const Vec2 br = camera_.canvas_to_screen(ox + img.x + img.width, oy + img.y + img.height, cl, cw, top);
    const RectF box{tl.x, tl.y, std::max(4.0f, br.x - tl.x), std::max(4.0f, br.y - tl.y)};

    r.stroke_rounded_rect(box, 3.0f, thm.accent, 1.8f);

    const Vec2 corners[4] = {{tl.x, tl.y}, {br.x, tl.y}, {tl.x, br.y}, {br.x, br.y}};
    for (const auto& c : corners) {
        r.fill_circle(c.x, c.y + 1.0f, 6.2f, {0.0f, 0.0f, 0.0f, 0.16f});
        r.fill_circle(c.x, c.y, 5.5f, {1.0f, 1.0f, 1.0f, 1.0f});
        r.stroke_circle(c.x, c.y, 5.5f, thm.accent, 1.8f);
    }

    const float del_cx = br.x + 12.0f;
    const float del_cy = tl.y - 12.0f;
    r.fill_circle(del_cx, del_cy + 1.0f, 11.0f, {0.0f, 0.0f, 0.0f, 0.22f});
    r.fill_circle(del_cx, del_cy, 10.5f, thm.danger);
    r.draw_icon(ToolbarIcon::Close, {del_cx - 5.5f, del_cy - 5.5f, 11.0f, 11.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, true);
}

void SwiftNoteApp::on_pen_proximity(bool in_proximity) {
    pen_in_proximity_ = in_proximity;
}

void SwiftNoteApp::on_hover_move(float screen_x, float screen_y) {
    hover_sx_ = screen_x;
    hover_sy_ = screen_y;
    int prev = hovered_action_;
    hovered_action_ = 0;
    if (point_in_toolbar_chrome(screen_x, screen_y)) {
        for (const auto& item : toolbar_items_) {
            if (item.rect.contains(screen_x, screen_y)) {
                hovered_action_ = item.action_id;
                break;
            }
        }
    }
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    const bool over_sidebar = (!focus_mode_ && sidebar_visual_w_ > 1.0f && screen_x <= sidebar_visual_w_ && screen_y > canvas_top_y());
    const bool over_focus_edge = (focus_mode_ && screen_y < 48.0f);
    if (prev != hovered_action_ || over_sidebar || over_focus_edge || open_flyout_ != FlyoutKind::None ||
        find_bar_open_ || ts.active_tool == SN_TOOL_ERASER || ts.active_tool == SN_TOOL_LASER) {
        if (host_.request_redraw) host_.request_redraw();
    }
}

void SwiftNoteApp::on_pointer_down(const PointerPacket& pkt) {
    if (!engine_) return;
    hover_sx_ = pkt.screen_x;
    hover_sy_ = pkt.screen_y;
    scroll_vel_x_ = 0.0;
    scroll_vel_y_ = 0.0;
    smooth_scroll_active_ = false;
    wheel_smooth_active_ = false;
    split_wheel_active_ = false;
    auto_appended_this_gesture_ = false;

    const float top = canvas_top_y();

    // 1. Multi-touch 2-finger pinch-to-zoom & pan
    if (pkt.device == PointerDevice::Touch) {
        if (pen_in_proximity_) return;
        active_touches_.push_back({pkt.pointer_id, pkt.screen_x, pkt.screen_y});
        if (active_touches_.size() == 2) {
            if (active_drawing_) {
                sn_ink_cancel(engine_);
                if (renderer_) renderer_->reset_wet_ink();
                active_drawing_ = false;
                dwell_armed_ = false;
            }
            const auto& a = active_touches_[0];
            const auto& b = active_touches_[1];
            prev_pinch_dist_ = std::max(10.0f, std::hypot(b.sx - a.sx, b.sy - a.sy));
            prev_pinch_mid_ = {(a.sx + b.sx) * 0.5f, (a.sy + b.sy) * 0.5f};
            if (host_.request_redraw) host_.request_redraw();
            return;
        }
    }

    // 2. Open Settings Modal, Security Modal, Unsaved Changes Modal, or Popover interaction
    if (open_flyout_ != FlyoutKind::None) {
        if (open_flyout_ == FlyoutKind::UnsavedModal) {
            if (flyout_rect_.contains(pkt.screen_x, pkt.screen_y)) {
                handle_unsaved_modal_click(pkt.screen_x, pkt.screen_y);
            } else {
                pending_doc_action_ = PendingDocAction::None;
                pending_open_path_.clear();
                open_flyout_ = FlyoutKind::None;
            }
            if (host_.request_redraw) host_.request_redraw();
            return;
        }
        if (open_flyout_ == FlyoutKind::SecurityModal) {
            if (flyout_rect_.contains(pkt.screen_x, pkt.screen_y)) {
                handle_security_modal_click(pkt.screen_x, pkt.screen_y);
            } else if (security_mode_ != SecurityModalMode::ShowRecoveryKey) {
                security_input_a_.clear();
                security_input_b_.clear();
                open_flyout_ = FlyoutKind::None;
            }
            if (host_.request_redraw) host_.request_redraw();
            return;
        }
        if (open_flyout_ == FlyoutKind::Settings) {
            if (flyout_rect_.contains(pkt.screen_x, pkt.screen_y)) {
                if (handle_settings_modal_click(pkt.screen_x, pkt.screen_y)) {
                    active_pointer_id_ = pkt.pointer_id;
                    if (host_.request_redraw) host_.request_redraw();
                    return;
                }
            } else {
                open_flyout_ = FlyoutKind::None;
                rebinding_shortcut_idx_ = -1;
                if (host_.request_redraw) host_.request_redraw();
                return;
            }
        } else {
            if (flyout_rect_.contains(pkt.screen_x, pkt.screen_y)) {
                if (handle_flyout_click(pkt.screen_x, pkt.screen_y, pkt.right_button)) {
                    active_pointer_id_ = pkt.pointer_id;
                    if (host_.request_redraw) host_.request_redraw();
                    return;
                }
            } else if (!point_in_toolbar_chrome(pkt.screen_x, pkt.screen_y)) {
                if (open_flyout_ == FlyoutKind::PenConfig ||
                    open_flyout_ == FlyoutKind::EraserConfig ||
                    open_flyout_ == FlyoutKind::PaperConfig ||
                    open_flyout_ == FlyoutKind::InkMode) {
                    save_settings();
                }
                open_flyout_ = FlyoutKind::None;
                if (host_.request_redraw) host_.request_redraw();
                return;
            }
        }
    }

    // 2b. Focus Mode exit pill hit-test in top-right corner
    if (focus_mode_) {
        const RectF exit_pill{viewport_w_ - 134.0f, 10.0f, 122.0f, 28.0f};
        if (exit_pill.contains(pkt.screen_x, pkt.screen_y)) {
            action_toggle_focus_mode();
            return;
        }
    }

    // 2b2. Auto-Update floating pill hit-test (bottom-right)
    if (!focus_mode_ && !update_banner_dismissed_ && update_pill_rect_.w > 1.0f) {
        if (update_pill_close_rect_.contains(pkt.screen_x, pkt.screen_y)) {
            update_banner_dismissed_ = true;
            update_pill_rect_ = {};
            update_pill_close_rect_ = {};
            if (host_.request_redraw) host_.request_redraw();
            return;
        }
        if (update_pill_rect_.contains(pkt.screen_x, pkt.screen_y)) {
            trigger_update_action();
            if (host_.request_redraw) host_.request_redraw();
            return;
        }
    }

    // 2c. Floating In-Document Find Bar click hit-test (Ctrl+F)
    if (find_bar_open_ && find_bar_rect_.contains(pkt.screen_x, pkt.screen_y)) {
        if (handle_find_bar_click(pkt.screen_x, pkt.screen_y)) {
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    // 2d. Floating Audio Sync-to-Ink Pill click hit-test
    if (!audio_pill_hits_.empty() && audio_pill_rect_.contains(pkt.screen_x, pkt.screen_y)) {
        if (handle_audio_pill_click(pkt.screen_x, pkt.screen_y)) {
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    // 3. Top Toolbar Chrome (Floating Pills OR Pure Top Bar) & Multi-Tab Strip
    if (has_tab_strip() && tab_strip_rect_.contains(pkt.screen_x, pkt.screen_y)) {
        keyboard_focus_active_ = false;
        if (handle_tab_strip_click(pkt.screen_x, pkt.screen_y)) {
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }
    if (point_in_toolbar_chrome(pkt.screen_x, pkt.screen_y)) {
        keyboard_focus_active_ = false;
        for (const auto& item : toolbar_items_) {
            if (item.rect.contains(pkt.screen_x, pkt.screen_y)) {
                pressed_action_ = item.action_id;
                active_pointer_id_ = pkt.pointer_id;
                break;
            }
        }
        if (handle_toolbar_click(pkt.screen_x, pkt.screen_y, pkt.right_button)) {
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    // 3b. Side-by-Side Split-View divider drag & right reference pane pan/controls
    if (split_view_active_) {
        const float div_x = canvas_left() + canvas_width();
        if (pkt.screen_x >= div_x - 5.0f && pkt.screen_x <= div_x + 11.0f && pkt.screen_y >= top) {
            split_dragging_divider_ = true;
            active_pointer_id_ = pkt.pointer_id;
            if (host_.request_redraw) host_.request_redraw();
            return;
        }
        if (pkt.screen_x >= split_right_left() && pkt.screen_y >= top) {
            if (handle_split_pane_click(pkt.screen_x, pkt.screen_y)) {
                if (host_.request_redraw) host_.request_redraw();
                return;
            }
            split_panning_ = true;
            split_pan_last_sx_ = pkt.screen_x;
            split_pan_last_sy_ = pkt.screen_y;
            active_pointer_id_ = pkt.pointer_id;
            return;
        }
    }

    // 4. Page Preview Sidebar interaction
    if (!focus_mode_ && sidebar_visual_w_ > 2.0f && pkt.screen_x <= sidebar_visual_w_) {
        if (handle_sidebar_down(pkt.screen_x, pkt.screen_y)) {
            active_pointer_id_ = pkt.pointer_id;
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    // 5. Right scrollbar interaction
    if (handle_scrollbar_down(pkt.screen_x, pkt.screen_y)) {
        active_pointer_id_ = pkt.pointer_id;
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    double cx = 0.0;
    double cy = 0.0;
    camera_.screen_to_canvas(pkt.screen_x, pkt.screen_y, canvas_left(), canvas_width(), top, cx, cy);

    // 6. Unified Object Editor (Contextual Bar, TextBox Edit, Transform/Rotate/3D/Crop Handles, Select S, Shape G, Text T)
    if (handle_object_pointer_down(pkt, cx, cy)) {
        return;
    }

    // 7. Interactive Ruler drag/rotate
    bool on_rotate = false;
    if (!pkt.right_button && hit_test_ruler(cx, cy, on_rotate)) {
        ruler_.dragging = !on_rotate;
        ruler_.rotating = on_rotate;
        ruler_.drag_offset_x = cx - ruler_.center_x;
        ruler_.drag_offset_y = cy - ruler_.center_y;
        active_pointer_id_ = pkt.pointer_id;
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);

    // 8. Smooth background drag-to-scroll (preserves active single/multi selection!)
    const bool hit_page = (sn_doc_hit_test_page(engine_, cx, cy) >= 0);
    if (!hit_page || space_held_ || pkt.middle_button ||
        (pkt.device == PointerDevice::Touch && ts.pen_only_palm_rejection)) {
        panning_ = true;
        active_pointer_id_ = pkt.pointer_id;
        pan_last_sx_ = pkt.screen_x;
        pan_last_sy_ = pkt.screen_y;
        const uint64_t sample_ms = host_.now_ms ? host_.now_ms() : pkt.timestamp_ms;
        reset_pan_history(sample_ms);
        return;
    }

    sn_image_clear_selection(engine_);
    image_crop_mode_ = false;

    // 9. Determine effective action:
    //    - Mouse on canvas: Left-Click = Active tool (Draw / Eraser / Lasso / Laser), Right-Click = Quick Erase!
    //    - Pen on canvas:   Tip = Active tool; Hardware eraser / barrel button = Erase
    bool want_draw = false;
    bool want_erase = false;
    bool want_whole_erase = false;
    bool want_lasso = false;
    bool want_laser = false;
    bool want_spacer = false;

    if (pkt.device == PointerDevice::Mouse) {
        if (pkt.right_button) {
            want_erase = true;
        } else if (pkt.left_button) {
            if (ts.active_tool == SN_TOOL_ERASER) want_erase = true;
            else if (ts.active_tool == SN_TOOL_LASSO) want_lasso = true;
            else if (ts.active_tool == SN_TOOL_LASER) want_laser = true;
            else if (ts.active_tool == SN_TOOL_SPACER) want_spacer = true;
            else want_draw = true;
        }
    } else {
        if (pkt.eraser_tip || pkt.barrel_pressed || ts.active_tool == SN_TOOL_ERASER) {
            want_erase = true;
            want_whole_erase = pkt.eraser_tip;
        } else if (ts.active_tool == SN_TOOL_LASER) {
            want_laser = true;
        } else if (ts.active_tool == SN_TOOL_LASSO) {
            want_lasso = true;
        } else if (ts.active_tool == SN_TOOL_SPACER) {
            want_spacer = true;
        } else {
            want_draw = true;
        }
    }

    if (want_spacer) {
        const int32_t pidx = sn_doc_page_index_at_y(engine_, cy);
        SnPageInfo pi{};
        if (pidx >= 0 && sn_doc_get_page_info(engine_, static_cast<size_t>(pidx), &pi)) {
            active_spacer_ = true;
            active_pointer_id_ = pkt.pointer_id;
            spacer_page_idx_ = pidx;
            spacer_anchor_py_ = clamp_d(cy - pi.offset_y, 8.0, pi.height - 8.0);
            spacer_current_py_ = spacer_anchor_py_;
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    if (want_erase) {
        active_erasing_ = true;
        active_erasing_whole_ = want_whole_erase;
        active_pointer_id_ = pkt.pointer_id;
        const int32_t pidx = sn_erase_begin(engine_, cx, cy, active_erasing_whole_);
        if (pidx >= 0 && renderer_) {
            SnPageInfo pinfo{};
            if (sn_doc_get_page_info(engine_, static_cast<size_t>(pidx), &pinfo)) {
                renderer_->invalidate_page_strokes(pinfo.id);
            }
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (want_laser) {
        active_laser_ = true;
        active_pointer_id_ = pkt.pointer_id;
        laser_trail_.push_back({cx, cy, host_.now_ms ? host_.now_ms() : pkt.timestamp_ms});
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (want_lasso) {
        active_pointer_id_ = pkt.pointer_id;
        const bool additive = shift_held_ || multi_select_additive_mode_;
        if (!additive && sn_selection_hit_test(engine_, cx, cy) && sn_selection_drag_begin(engine_, cx, cy)) {
            active_selection_drag_ = true;
        } else {
            active_lasso_ = (sn_lasso_begin(engine_, cx, cy) >= 0);
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (want_draw) {
        snap_to_ruler_if_near(cx, cy);
        SnInputSample sample{};
        sample.canvas_x = cx;
        sample.canvas_y = cy;
        sample.pressure = (pkt.device == PointerDevice::Pen) ? pkt.pressure : 0.55f;
        sample.tilt_x = pkt.tilt_x;
        sample.tilt_y = pkt.tilt_y;
        sample.timestamp_ms = pkt.timestamp_ms;

        if (sn_ink_begin(engine_, sample, shift_held_) >= 0) {
            active_drawing_ = true;
            active_pointer_id_ = pkt.pointer_id;
            hold_shape_locked_ = false;
            dwell_armed_ = (ts.hold_to_shape_enabled && ts.ink_mode == SN_INK_MODE_FREEHAND && !shift_held_);
            dwell_anchor_sx_ = pkt.screen_x;
            dwell_anchor_sy_ = pkt.screen_y;
            dwell_since_ms_ = host_.now_ms ? host_.now_ms() : pkt.timestamp_ms;
            if (host_.request_redraw) host_.request_redraw();
        }
    }
}

void SwiftNoteApp::on_pointer_move_batch(const PointerPacket* pkts, size_t count) {
    if (!engine_ || !pkts || count == 0) return;
    const auto& last = pkts[count - 1];
    hover_sx_ = last.screen_x;
    hover_sy_ = last.screen_y;
    const float top = canvas_top_y();

    // 1. 2-finger touch pinch zoom & pan
    if (last.device == PointerDevice::Touch && active_touches_.size() >= 2) {
        for (auto& t : active_touches_) {
            if (t.id == last.pointer_id) {
                t.sx = last.screen_x;
                t.sy = last.screen_y;
            }
        }
        const auto& a = active_touches_[0];
        const auto& b = active_touches_[1];
        const float dist = std::max(10.0f, std::hypot(b.sx - a.sx, b.sy - a.sy));
        const Vec2 mid{(a.sx + b.sx) * 0.5f, (a.sy + b.sy) * 0.5f};

        camera_.scroll_x -= static_cast<double>(mid.x - prev_pinch_mid_.x) / camera_.zoom;
        const double touch_dy = -static_cast<double>(mid.y - prev_pinch_mid_.y) / camera_.zoom;
        camera_.scroll_y += touch_dy;
        if (touch_dy > 0.0) {
            maybe_auto_append_page(camera_.scroll_y, touch_dy * 60.0, host_.now_ms ? host_.now_ms() : last.timestamp_ms);
        }

        const double factor = static_cast<double>(dist / std::max(10.0f, prev_pinch_dist_));
        if (std::abs(factor - 1.0) > 0.002) {
            camera_.zoom_at(factor, mid.x, mid.y, canvas_left(), canvas_width(), top);
            update_sidebar_target();
        }
        prev_pinch_dist_ = dist;
        prev_pinch_mid_ = mid;
        clamp_camera(true);
        sync_window_title();
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (last.pointer_id != active_pointer_id_) return;

    if (split_dragging_divider_) {
        const float full_w = std::max(240.0f, viewport_w_ - canvas_left());
        split_ratio_ = clamp_f((last.screen_x - canvas_left()) / full_w, 0.30f, 0.72f);
        clamp_camera();
        clamp_split_camera();
        if (host_.request_redraw) host_.request_redraw();
        return;
    }
    if (split_panning_) {
        split_camera_.scroll_x -= static_cast<double>(last.screen_x - split_pan_last_sx_) / split_camera_.zoom;
        split_camera_.scroll_y -= static_cast<double>(last.screen_y - split_pan_last_sy_) / split_camera_.zoom;
        split_pan_last_sx_ = last.screen_x;
        split_pan_last_sy_ = last.screen_y;
        clamp_split_camera();
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (sidebar_pressed_idx_ >= 0 || sidebar_bg_panning_ || sidebar_dragging_scrollbar_) {
        if (handle_sidebar_move(last.screen_x, last.screen_y)) {
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    if (dragging_dwell_slider_ || dragging_gamma_slider_) {
        if (handle_settings_modal_drag(last.screen_x, last.screen_y)) {
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    if (dragging_width_slider_ || dragging_pressure_slider_ || dragging_paper_spacing_slider_ ||
        dragging_sv_box_ || dragging_hue_bar_ || dragging_alpha_bar_) {
        if (handle_flyout_drag(last.screen_x, last.screen_y)) {
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    if (ctx_dragging_sv_ || ctx_dragging_hue_ || ctx_dragging_alpha_) {
        if (handle_ctx_color_drag(last.screen_x, last.screen_y)) {
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    if (dragging_scrollbar_) {
        if (handle_scrollbar_drag(last.screen_x, last.screen_y)) {
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    if (marquee_active_ || shape_creating_ || text_creating_ || active_obj_handle_ != ImageHandle::None) {
        double cx = 0.0, cy = 0.0;
        camera_.screen_to_canvas(last.screen_x, last.screen_y, canvas_left(), canvas_width(), top, cx, cy);
        if (handle_object_pointer_move(last, cx, cy)) return;
    }

    if (active_img_handle_ != ImageHandle::None) {
        double cx = 0.0, cy = 0.0;
        camera_.screen_to_canvas(last.screen_x, last.screen_y, canvas_left(), canvas_width(), top, cx, cy);
        const double dx = cx - img_drag_start_cx_;
        const double dy = cy - img_drag_start_cy_;
        double nx = active_img_start_.x;
        double ny = active_img_start_.y;
        double nw = active_img_start_.width;
        double nh = active_img_start_.height;
        const double aspect = (active_img_start_.height > 1.0)
            ? (active_img_start_.width / active_img_start_.height)
            : 1.0;
        constexpr double kMinSize = 36.0;

        switch (active_img_handle_) {
        case ImageHandle::Body:
            nx += dx;
            ny += dy;
            break;
        case ImageHandle::BottomRight:
            nw = std::max(kMinSize, active_img_start_.width + dx);
            nh = std::max(kMinSize, nw / aspect);
            break;
        case ImageHandle::BottomLeft:
            nw = std::max(kMinSize, active_img_start_.width - dx);
            nh = std::max(kMinSize, nw / aspect);
            nx = (active_img_start_.x + active_img_start_.width) - nw;
            break;
        case ImageHandle::TopRight:
            nw = std::max(kMinSize, active_img_start_.width + dx);
            nh = std::max(kMinSize, nw / aspect);
            ny = (active_img_start_.y + active_img_start_.height) - nh;
            break;
        case ImageHandle::TopLeft:
            nw = std::max(kMinSize, active_img_start_.width - dx);
            nh = std::max(kMinSize, nw / aspect);
            nx = (active_img_start_.x + active_img_start_.width) - nw;
            ny = (active_img_start_.y + active_img_start_.height) - nh;
            break;
        default:
            break;
        }
        if (sn_image_transform_update(engine_, nx, ny, nw, nh) && host_.request_redraw) {
            host_.request_redraw();
        }
        return;
    }

    if (panning_) {
        const double dcx = -static_cast<double>(last.screen_x - pan_last_sx_) / camera_.zoom;
        const double dcy = -static_cast<double>(last.screen_y - pan_last_sy_) / camera_.zoom;
        camera_.scroll_x += dcx;
        camera_.scroll_y += dcy;
        pan_last_sx_ = last.screen_x;
        pan_last_sy_ = last.screen_y;

        const uint64_t sample_ms = host_.now_ms ? host_.now_ms() : last.timestamp_ms;
        clamp_camera(true);
        record_pan_sample(sample_ms);

        if (dcy > 0.0) {
            double win_vx = 0.0, win_vy = 0.0;
            compute_pan_release_velocity(sample_ms, win_vx, win_vy);
            maybe_auto_append_page(camera_.scroll_y, std::max(0.0, win_vy), sample_ms);
        }
        sync_window_title();
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (ruler_.dragging || ruler_.rotating) {
        double cx = 0.0, cy = 0.0;
        camera_.screen_to_canvas(last.screen_x, last.screen_y, canvas_left(), canvas_width(), top, cx, cy);
        if (ruler_.dragging) {
            ruler_.center_x = cx - ruler_.drag_offset_x;
            ruler_.center_y = cy - ruler_.drag_offset_y;
        } else {
            double ang = std::atan2(cy - ruler_.center_y, cx - ruler_.center_x);
            const double step = kPiD / 12.0; // 15-degree steps
            const double nearest = std::round(ang / step) * step;
            if (shift_held_ || std::abs(ang - nearest) < 0.044) ang = nearest; // 2.5 deg magnetic snap
            ruler_.angle_rad = ang;
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (active_spacer_ && spacer_page_idx_ >= 0) {
        double cx = 0.0, cy = 0.0;
        camera_.screen_to_canvas(last.screen_x, last.screen_y, canvas_left(), canvas_width(), top, cx, cy);
        SnPageInfo pi{};
        if (sn_doc_get_page_info(engine_, static_cast<size_t>(spacer_page_idx_), &pi)) {
            spacer_current_py_ = clamp_d(cy - pi.offset_y, 8.0, pi.height - 8.0);
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (active_drawing_) {
        const uint64_t now_steady = host_.now_ms ? host_.now_ms() : last.timestamp_ms;
        input_scratch_.clear();
        for (size_t i = 0; i < count; ++i) {
            double cx = 0.0, cy = 0.0;
            camera_.screen_to_canvas(pkts[i].screen_x, pkts[i].screen_y, canvas_left(), canvas_width(), top, cx, cy);
            snap_to_ruler_if_near(cx, cy);
            SnInputSample s{};
            s.canvas_x = cx;
            s.canvas_y = cy;
            s.pressure = (pkts[i].device == PointerDevice::Pen) ? pkts[i].pressure : 0.55f;
            s.tilt_x = pkts[i].tilt_x;
            s.tilt_y = pkts[i].tilt_y;
            s.timestamp_ms = pkts[i].timestamp_ms;
            input_scratch_.push_back(s);

            if (dwell_armed_ && !hold_shape_locked_) {
                if (std::hypot(pkts[i].screen_x - dwell_anchor_sx_, pkts[i].screen_y - dwell_anchor_sy_) > 4.5f) {
                    dwell_anchor_sx_ = pkts[i].screen_x;
                    dwell_anchor_sy_ = pkts[i].screen_y;
                    dwell_since_ms_ = now_steady;
                }
            }
        }
        if (sn_ink_push_samples(engine_, input_scratch_.data(), input_scratch_.size(), shift_held_)) {
            if (hold_shape_locked_ && renderer_) {
                renderer_->reset_wet_ink();
            }
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    if (active_erasing_) {
        for (size_t i = 0; i < count; ++i) {
            double cx = 0.0, cy = 0.0;
            camera_.screen_to_canvas(pkts[i].screen_x, pkts[i].screen_y, canvas_left(), canvas_width(), top, cx, cy);
            SnEraseResult er = sn_erase_move(engine_, cx, cy, active_erasing_whole_);
            if (er.erased_any && er.page_index >= 0 && renderer_) {
                SnPageInfo pinfo{};
                if (sn_doc_get_page_info(engine_, static_cast<size_t>(er.page_index), &pinfo)) {
                    renderer_->invalidate_page_strokes(pinfo.id);
                }
            }
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (active_selection_drag_) {
        double cx = 0.0, cy = 0.0;
        camera_.screen_to_canvas(last.screen_x, last.screen_y, canvas_left(), canvas_width(), top, cx, cy);
        SnDirtyResult dr = sn_selection_drag_move(engine_, cx, cy);
        if (dr.changed && dr.page_index >= 0 && renderer_) {
            SnPageInfo pinfo{};
            if (sn_doc_get_page_info(engine_, static_cast<size_t>(dr.page_index), &pinfo)) {
                renderer_->invalidate_page_strokes(pinfo.id);
            }
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    if (active_lasso_) {
        double cx = 0.0, cy = 0.0;
        camera_.screen_to_canvas(last.screen_x, last.screen_y, canvas_left(), canvas_width(), top, cx, cy);
        if (sn_lasso_push(engine_, cx, cy) && host_.request_redraw) {
            host_.request_redraw();
        }
        return;
    }

    if (active_laser_) {
        const uint64_t now_steady = host_.now_ms ? host_.now_ms() : last.timestamp_ms;
        for (size_t i = 0; i < count; ++i) {
            double cx = 0.0, cy = 0.0;
            camera_.screen_to_canvas(pkts[i].screen_x, pkts[i].screen_y, canvas_left(), canvas_width(), top, cx, cy);
            laser_trail_.push_back({cx, cy, now_steady});
        }
        if (host_.request_redraw) host_.request_redraw();
    }
}

void SwiftNoteApp::on_pointer_up(const PointerPacket& pkt) {
    if (!engine_) return;

    if (pkt.device == PointerDevice::Touch) {
        active_touches_.erase(
            std::remove_if(active_touches_.begin(), active_touches_.end(),
                [&](const TouchTrack& t) { return t.id == pkt.pointer_id; }),
            active_touches_.end()
        );
    }

    if (pressed_action_ != 0) {
        pressed_action_ = 0;
        if (host_.request_redraw) host_.request_redraw();
    }

    if (pkt.pointer_id != active_pointer_id_) return;

    if (split_dragging_divider_ || split_panning_) {
        split_dragging_divider_ = false;
        split_panning_ = false;
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (sidebar_pressed_idx_ >= 0 || sidebar_bg_panning_ || sidebar_dragging_scrollbar_) {
        handle_sidebar_up(pkt.screen_x, pkt.screen_y);
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (handle_object_pointer_up(pkt)) {
        return;
    }

    if (dragging_width_slider_ || dragging_pressure_slider_ || dragging_dwell_slider_ ||
        dragging_gamma_slider_ || dragging_paper_spacing_slider_ ||
        dragging_sv_box_ || dragging_hue_bar_ || dragging_alpha_bar_) {
        dragging_width_slider_ = false;
        dragging_pressure_slider_ = false;
        dragging_dwell_slider_ = false;
        dragging_gamma_slider_ = false;
        dragging_paper_spacing_slider_ = false;
        dragging_sv_box_ = false;
        dragging_hue_bar_ = false;
        dragging_alpha_bar_ = false;
        save_settings();
    }
    dragging_scrollbar_ = false;
    ruler_.dragging = false;
    ruler_.rotating = false;
    active_laser_ = false;

    if (active_spacer_) {
        const int32_t pidx = spacer_page_idx_;
        const double delta_y = spacer_current_py_ - spacer_anchor_py_;
        active_spacer_ = false;
        spacer_page_idx_ = -1;
        if (pidx >= 0 && std::abs(delta_y) >= 2.0) {
            SnDirtyResult dr = sn_spacer_shift(engine_, static_cast<size_t>(pidx), spacer_anchor_py_, delta_y);
            if (dr.changed) {
                if (renderer_) {
                    SnPageInfo pinfo{};
                    if (sn_doc_get_page_info(engine_, static_cast<size_t>(pidx), &pinfo)) {
                        renderer_->invalidate_page_strokes(pinfo.id);
                    }
                    renderer_->invalidate_page_thumbnails();
                }
                sync_window_title();
                char sbuf[64]{};
                std::snprintf(
                    sbuf,
                    sizeof(sbuf),
                    is_vi() ? "Đã dịch chuyển %+.0f px" : "Shifted space %+.0f px",
                    delta_y
                );
                show_toast(sbuf, 1400);
            }
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (active_img_handle_ != ImageHandle::None) {
        active_img_handle_ = ImageHandle::None;
        SnDirtyResult dr = sn_image_transform_end(engine_);
        if (dr.changed) {
            if (renderer_) renderer_->invalidate_page_thumbnails();
            sync_window_title();
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (panning_) {
        panning_ = false;
        const uint64_t release_ms = host_.now_ms ? host_.now_ms() : pkt.timestamp_ms;
        compute_pan_release_velocity(release_ms, scroll_vel_x_, scroll_vel_y_);
        pan_history_count_ = 0;
        pan_history_head_ = 0;
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (active_drawing_) {
        active_drawing_ = false;
        dwell_armed_ = false;
        hold_shape_locked_ = false;
        SnCommitResult commit = sn_ink_end(engine_, shift_held_);
        if (renderer_) renderer_->reset_wet_ink();
        if (commit.committed) {
            if (commit.stroke_id == 0 && commit.page_index >= 0 && renderer_) {
                // Scribble-to-Erase atomically removed strokes: invalidate GPU stroke & thumb caches!
                SnPageInfo pinfo{};
                if (sn_doc_get_page_info(engine_, static_cast<size_t>(commit.page_index), &pinfo)) {
                    renderer_->invalidate_page_strokes(pinfo.id);
                }
                renderer_->invalidate_page_thumbnails();
                show_toast(tr(is_vi(), "Scribble-erased (Ctrl+Z to undo)", "Đã tẩy nét gạch xóa (Ctrl+Z để hoàn tác)"), 1300);
            }
            auto_appended_this_gesture_ = false;
            sync_window_title();
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (active_erasing_) {
        active_erasing_ = false;
        active_erasing_whole_ = false;
        SnEraseResult er = sn_erase_end(engine_);
        if (er.erased_any) {
            if (er.page_index >= 0 && renderer_) {
                SnPageInfo pinfo{};
                if (sn_doc_get_page_info(engine_, static_cast<size_t>(er.page_index), &pinfo)) {
                    renderer_->invalidate_page_strokes(pinfo.id);
                }
            }
            sync_window_title();
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (active_selection_drag_) {
        active_selection_drag_ = false;
        SnDirtyResult dr = sn_selection_drag_end(engine_);
        if (dr.changed && dr.page_index >= 0 && renderer_) {
            SnPageInfo pinfo{};
            if (sn_doc_get_page_info(engine_, static_cast<size_t>(dr.page_index), &pinfo)) {
                renderer_->invalidate_page_strokes(pinfo.id);
            }
            sync_window_title();
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (active_lasso_) {
        active_lasso_ = false;
        sn_lasso_end_ex(engine_, shift_held_ || multi_select_additive_mode_);
        if (host_.request_redraw) host_.request_redraw();
    }
}

void SwiftNoteApp::on_pointer_cancel(uint32_t pointer_id) {
    active_touches_.erase(
        std::remove_if(active_touches_.begin(), active_touches_.end(),
            [&](const TouchTrack& t) { return t.id == pointer_id; }),
        active_touches_.end()
    );
    pressed_action_ = 0;
    if (pointer_id != active_pointer_id_) return;
    if (active_drawing_) {
        sn_ink_cancel(engine_);
        if (renderer_) renderer_->reset_wet_ink();
        active_drawing_ = false;
        dwell_armed_ = false;
        hold_shape_locked_ = false;
    }
    if (active_erasing_) {
        sn_erase_end(engine_);
        active_erasing_ = false;
    }
    if (active_img_handle_ != ImageHandle::None) {
        sn_image_transform_end(engine_);
        active_img_handle_ = ImageHandle::None;
    }
    sidebar_pressed_idx_ = -1;
    sidebar_dragging_ = false;
    sidebar_bg_panning_ = false;
    sidebar_dragging_scrollbar_ = false;
    sidebar_drop_target_ = -1;
    split_dragging_divider_ = false;
    split_panning_ = false;
    marquee_active_ = false;
    shape_creating_ = false;
    text_creating_ = false;
    active_obj_handle_ = ImageHandle::None;
    active_lasso_ = false;
    active_selection_drag_ = false;
    active_laser_ = false;
    active_spacer_ = false;
    spacer_page_idx_ = -1;
    panning_ = false;
    pan_history_count_ = 0;
    pan_history_head_ = 0;
    scroll_vel_x_ = 0.0;
    scroll_vel_y_ = 0.0;
    ruler_.dragging = false;
    ruler_.rotating = false;
    dragging_scrollbar_ = false;
    const bool had_settings_drag =
        dragging_width_slider_ || dragging_pressure_slider_ || dragging_dwell_slider_ ||
        dragging_gamma_slider_ || dragging_paper_spacing_slider_ ||
        dragging_sv_box_ || dragging_hue_bar_ || dragging_alpha_bar_;
    dragging_width_slider_ = false;
    dragging_pressure_slider_ = false;
    dragging_dwell_slider_ = false;
    dragging_gamma_slider_ = false;
    dragging_paper_spacing_slider_ = false;
    dragging_sv_box_ = false;
    dragging_hue_bar_ = false;
    dragging_alpha_bar_ = false;
    ctx_dragging_sv_ = false;
    ctx_dragging_hue_ = false;
    ctx_dragging_alpha_ = false;
    if (had_settings_drag) {
        save_settings();
    }
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::on_mouse_wheel(float screen_x, float screen_y, float delta_y, bool ctrl, bool shift) {
    if (!engine_) return;
    if (open_flyout_ == FlyoutKind::RecentNotes && flyout_rect_.contains(screen_x, screen_y)) {
        const int32_t max_scroll = std::max<int32_t>(0, static_cast<int32_t>(library_items_.size()) - 7);
        library_scroll_idx_ = std::clamp(library_scroll_idx_ - (delta_y > 0.0f ? 1 : -1), 0, max_scroll);
        if (host_.request_redraw) host_.request_redraw();
        return;
    }
    if (open_flyout_ == FlyoutKind::Pages && flyout_rect_.contains(screen_x, screen_y)) {
        const size_t n = sn_doc_page_count(engine_);
        const int32_t max_scroll = std::max<int32_t>(0, static_cast<int32_t>(n) - 7);
        const int32_t step = (delta_y > 0.0f) ? -3 : 3;
        pages_flyout_scroll_ = std::clamp<int32_t>(pages_flyout_scroll_ + step, 0, max_scroll);
        if (host_.request_redraw) host_.request_redraw();
        return;
    }
    if (open_flyout_ == FlyoutKind::SecurityModal || open_flyout_ == FlyoutKind::UnsavedModal) {
        return;
    }
    scroll_vel_x_ = 0.0;
    scroll_vel_y_ = 0.0;
    smooth_scroll_active_ = false;
    const float top = canvas_top_y();

    if (!ctrl && !focus_mode_ && sidebar_visual_w_ > 2.0f && screen_x <= sidebar_visual_w_ && screen_y > top) {
        if (handle_sidebar_wheel(delta_y) && host_.request_redraw) {
            host_.request_redraw();
        }
        return;
    }

    // Independent wheel scroll / Ctrl+Zoom for the Right Reference Pane in Split-View
    if (split_view_active_ && screen_x >= split_right_left() && screen_y >= top) {
        if (ctrl) {
            split_wheel_active_ = false;
            const double factor = std::pow(1.12, static_cast<double>(delta_y));
            split_camera_.zoom_at(factor, screen_x, screen_y, split_right_left(), split_right_width(), top);
            clamp_split_camera();
        } else if (shift) {
            split_camera_.scroll_x -= static_cast<double>(delta_y) * 72.0 / split_camera_.zoom;
            clamp_split_camera();
        } else {
            const double dy = -static_cast<double>(delta_y) * 102.0 / split_camera_.zoom;
            const double base_y = split_wheel_active_ ? split_wheel_target_y_ : split_camera_.scroll_y;
            const double total_h = sn_doc_total_height(engine_);
            const double view_h = static_cast<double>(std::max(100.0f, viewport_h_ - top)) / std::max(0.1, split_camera_.zoom);
            const double top_pad = is_floating_pill() ? 64.0 : 28.0;
            const double min_y = -top_pad / std::max(0.1, split_camera_.zoom);
            const double max_y = std::max(min_y, total_h - view_h * 0.55);
            split_wheel_target_y_ = clamp_d(base_y + dy, min_y, max_y);
            split_wheel_active_ = true;
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (ctrl) {
        wheel_smooth_active_ = false;
        const double factor = std::pow(1.12, static_cast<double>(delta_y));
        camera_.zoom_at(factor, screen_x, screen_y, canvas_left(), canvas_width(), top);
        update_sidebar_target();
        clamp_camera();
    } else if (shift) {
        camera_.scroll_x -= static_cast<double>(delta_y) * 72.0 / camera_.zoom;
        clamp_camera();
    } else {
        const uint64_t now = host_.now_ms ? host_.now_ms() : 0;
        if (now > last_wheel_ms_ + 450) {
            auto_appended_this_gesture_ = false;
        }
        last_wheel_ms_ = now;
        const double dy = -static_cast<double>(delta_y) * 102.0 / camera_.zoom;
        const double base_y = wheel_smooth_active_ ? wheel_target_y_ : camera_.scroll_y;
        double desired = base_y + dy;

        if (dy > 0.0) {
            maybe_auto_append_page(desired, dy * 10.0, now);
        }

        const double total_h = sn_doc_total_height(engine_);
        const double view_h_canvas = static_cast<double>(std::max(100.0f, viewport_h_ - top)) / camera_.zoom;
        const double top_pad = is_floating_pill() ? 64.0 : 28.0;
        const double min_y = -top_pad / camera_.zoom;
        const double max_y = std::max(min_y, total_h - view_h_canvas * 0.55);

        const double elastic_min = min_y - 38.0 / camera_.zoom;
        wheel_target_y_ = clamp_d(desired, elastic_min, max_y);
        wheel_smooth_active_ = true;
    }
    sync_window_title();
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::on_key_down(uint32_t key, bool ctrl, bool shift, bool alt) {
    if (!engine_) return;
    if (key == kKeyShift) shift_held_ = true;
    if (key == kKeySpace) space_held_ = true;

    if (open_flyout_ == FlyoutKind::UnsavedModal) {
        handle_unsaved_modal_key(key);
        return;
    }
    if (open_flyout_ == FlyoutKind::SecurityModal) {
        handle_security_modal_key(key, ctrl);
        return;
    }
    if (open_flyout_ == FlyoutKind::RecentNotes) {
        if (handle_library_key(key, ctrl)) {
            return;
        }
    }
    if (open_flyout_ == FlyoutKind::Pages) {
        if (handle_pages_flyout_key(key)) {
            return;
        }
    }
    if (find_bar_open_) {
        if (handle_find_bar_key(key, ctrl, shift)) {
            return;
        }
    }

    if (open_flyout_ == FlyoutKind::Settings && rebinding_shortcut_idx_ >= 0) {
        if (handle_settings_rebind_key(key)) {
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    if ((text_edit_active_ || ctx_size_editing_) && handle_text_edit_key(key, ctrl, shift)) {
        return;
    }

    if (key == kKeyF11) {
        action_toggle_fullscreen();
        return;
    }

    // Accessibility: F6 cycles keyboard focus onto the Top Toolbar (distinct from Tab = Focus Mode)
    if (key == kKeyF6 && !ctrl && !alt) {
        if (focus_mode_) {
            action_toggle_focus_mode();
        }
        keyboard_focus_active_ = !keyboard_focus_active_;
        if (keyboard_focus_active_) {
            layout_toolbar();
            focused_toolbar_idx_ = toolbar_items_.empty() ? -1 : 0;
            focused_flyout_idx_ = -1;
            announce_a11y(tr(is_vi(), "Toolbar focused. Use arrow keys and Enter.", "Đã chọn thanh công cụ. Dùng phím mũi tên và Enter."));
        } else {
            focused_toolbar_idx_ = -1;
            focused_flyout_idx_ = -1;
            announce_a11y(tr(is_vi(), "Canvas focused", "Đã quay về trang viết"));
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (keyboard_focus_active_ && !ctrl && !alt && handle_keyboard_focus_key(key, shift)) {
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (ctrl) {
        switch (key) {
        case 'T':
            action_new_tab();
            return;
        case 'W':
            action_close_tab(active_tab_idx_);
            return;
        case kKeyTab:
            if (tabs_.size() > 1) {
                const size_t n = tabs_.size();
                const size_t next = shift ? ((active_tab_idx_ + n - 1) % n) : ((active_tab_idx_ + 1) % n);
                action_switch_tab(next);
            }
            return;
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9': {
            const size_t tidx = static_cast<size_t>(key - '1');
            if (tidx < tabs_.size()) {
                action_switch_tab(tidx);
            }
            return;
        }
        case 'P':
            action_print_document();
            return;
        case 'Z':
            if (shift) action_redo();
            else action_undo();
            return;
        case 'Y': action_redo(); return;
        case 'S':
            if (!shift && has_ext_ci(current_file_path_, ".xopp")) {
                action_save_xopp(false);
            } else if (!shift && has_ext_ci(current_file_path_, ".png")) {
                action_save_png(false);
            } else {
                action_save_swnote(shift);
            }
            return;
        case 'E':
            if (shift) {
                action_export_pdf(is_blackboard());
                return;
            }
            break;
        case 'O': action_open_file(); return;
        case 'N':
            if (shift) action_new_window();
            else action_new_note();
            return;
        case 'F': open_find_bar(); return;
        case 'B': action_toggle_sidebar(); return;
        case kKeyBackslash: action_toggle_split_view(); return;
        case 'R':
            if (shift) {
                action_audio_toggle_record();
                return;
            }
            break;
        case 'I':
            if (shift) {
                action_import_image_file();
                return;
            }
            break;
        case 'V': action_paste_clipboard_image(); return;
        case 'D': {
            SnDirtyResult dr = sn_selection_duplicate(engine_, 24.0, 24.0);
            if (dr.changed && renderer_) {
                renderer_->invalidate_all_caches();
                sync_window_title();
                if (host_.request_redraw) host_.request_redraw();
            }
            return;
        }
        case '0':
            camera_.zoom = 1.0;
            camera_.scroll_x = 0.0;
            update_sidebar_target();
            clamp_camera();
            if (host_.request_redraw) host_.request_redraw();
            return;
        case kKeyPlus:
        case kKeyAdd:
            camera_.zoom_at(1.18, canvas_left() + canvas_width() * 0.5f, viewport_h_ * 0.5f, canvas_left(), canvas_width(), canvas_top_y());
            update_sidebar_target();
            clamp_camera();
            if (host_.request_redraw) host_.request_redraw();
            return;
        case kKeyMinus:
        case kKeySub:
            camera_.zoom_at(1.0 / 1.18, canvas_left() + canvas_width() * 0.5f, viewport_h_ * 0.5f, canvas_left(), canvas_width(), canvas_top_y());
            update_sidebar_target();
            clamp_camera();
            if (host_.request_redraw) host_.request_redraw();
            return;
        default:
            break;
        }
    }

    if (alt) return;

    if (key == kKeyEscape) {
        if (keyboard_focus_active_) {
            keyboard_focus_active_ = false;
            focused_toolbar_idx_ = -1;
            focused_flyout_idx_ = -1;
        }
        if (open_flyout_ != FlyoutKind::None) {
            open_flyout_ = FlyoutKind::None;
            rebinding_shortcut_idx_ = -1;
        } else if (focus_mode_) {
            action_toggle_focus_mode();
            return;
        } else {
            sn_selection_clear(engine_);
            sn_image_clear_selection(engine_);
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (key == kKeyDelete || key == kKeyBack) {
        SnDirtyResult dr = sn_image_delete_selected(engine_);
        if (dr.changed) {
            if (renderer_) renderer_->invalidate_page_thumbnails();
            sync_window_title();
            show_toast(tr(is_vi(), "Image removed (Ctrl+Z to undo)", "Đã xóa ảnh (Ctrl+Z để hoàn tác)"), 1500);
            if (host_.request_redraw) host_.request_redraw();
            return;
        }
        dr = sn_selection_delete(engine_);
        if (dr.changed && renderer_) {
            renderer_->invalidate_all_caches();
            sync_window_title();
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    if (open_flyout_ == FlyoutKind::Settings) return;

    if (key == kKeyPageDown) {
        const size_t n = sn_doc_page_count(engine_);
        const double mid_cy = camera_.scroll_y + (viewport_h_ - canvas_top_y()) * 0.3 / camera_.zoom;
        int32_t next = std::min<int32_t>(static_cast<int32_t>(n) - 1, sn_doc_page_index_at_y(engine_, mid_cy) + 1);
        scroll_to_page_smooth(static_cast<size_t>(next));
        return;
    }
    if (key == kKeyPageUp) {
        const double mid_cy = camera_.scroll_y + (viewport_h_ - canvas_top_y()) * 0.3 / camera_.zoom;
        int32_t prev = std::max<int32_t>(0, sn_doc_page_index_at_y(engine_, mid_cy) - 1);
        scroll_to_page_smooth(static_cast<size_t>(prev));
        return;
    }

    if (key >= '1' && key <= '9') {
        if (sn_tool_select_pen_slot(engine_, key - '1')) {
            sync_hsv_from_active_slot();
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }
    if (key == '0') {
        if (sn_tool_select_pen_slot(engine_, 9)) {
            sync_hsv_from_active_slot();
            if (host_.request_redraw) host_.request_redraw();
        }
        return;
    }

    SnShortcuts sc{};
    sn_settings_get_shortcuts(engine_, &sc);

    if (key_matches_shortcut(key, sc.pen)) {
        sn_tool_set_active(engine_, SN_TOOL_PEN);
        if (host_.request_redraw) host_.request_redraw();
    } else if (key_matches_shortcut(key, sc.eraser)) {
        sn_tool_set_active(engine_, SN_TOOL_ERASER);
        if (host_.request_redraw) host_.request_redraw();
    } else if (key_matches_shortcut(key, sc.select)) {
        select_mode_is_lasso_ = false;
        sn_tool_set_active(engine_, SN_TOOL_SELECT);
        if (host_.request_redraw) host_.request_redraw();
    } else if (key_matches_shortcut(key, sc.lasso)) {
        select_mode_is_lasso_ = true;
        sn_tool_set_active(engine_, SN_TOOL_LASSO);
        if (host_.request_redraw) host_.request_redraw();
    } else if (key_matches_shortcut(key, sc.shape)) {
        sn_tool_set_active(engine_, SN_TOOL_SHAPE);
        open_flyout(FlyoutKind::ShapePicker);
        if (host_.request_redraw) host_.request_redraw();
    } else if (key_matches_shortcut(key, sc.text)) {
        sn_tool_set_active(engine_, SN_TOOL_TEXT);
        if (host_.request_redraw) host_.request_redraw();
    } else if (key_matches_shortcut(key, sc.ink_mode)) {
        SnToolState ts{};
        sn_tool_get_state(engine_, &ts);
        sn_tool_set_active(engine_, SN_TOOL_PEN);
        sn_tool_set_ink_mode(engine_, (ts.ink_mode + 1) % 3);
        if (host_.request_redraw) host_.request_redraw();
    } else if (key_matches_shortcut(key, sc.spacer)) {
        sn_tool_set_active(engine_, SN_TOOL_SPACER);
        if (host_.request_redraw) host_.request_redraw();
    } else if (key_matches_shortcut(key, sc.ruler)) {
        ruler_.visible = !ruler_.visible;
        if (ruler_.visible) {
            ruler_.center_x = camera_.scroll_x;
            ruler_.center_y = camera_.scroll_y + (viewport_h_ - canvas_top_y()) * 0.45 / camera_.zoom;
        }
        if (host_.request_redraw) host_.request_redraw();
    } else if (key_matches_shortcut(key, sc.laser)) {
        sn_tool_set_active(engine_, SN_TOOL_LASER);
        if (host_.request_redraw) host_.request_redraw();
    } else if (key_matches_shortcut(key, sc.blackboard)) {
        action_toggle_blackboard();
    } else if (key_matches_shortcut(key, sc.add_page)) {
        action_add_page();
    } else if (key_matches_shortcut(key, sc.focus_mode)) {
        action_toggle_focus_mode();
    } else if (key_matches_shortcut(key, sc.fullscreen)) {
        action_toggle_fullscreen();
    }
}

void SwiftNoteApp::on_key_up(uint32_t key) {
    if (key == kKeyShift) shift_held_ = false;
    if (key == kKeySpace) space_held_ = false;
}

bool SwiftNoteApp::has_unsaved_changes() const noexcept {
    if (!engine_) return false;
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    const bool bound_swnote = has_ext_ci(current_file_path_, ".swnote");
    return ts.dirty || (recovered_unsaved_draft_ && !bound_swnote);
}

bool SwiftNoteApp::guard_unsaved_changes(PendingDocAction action, std::string target_path) {
    if (!engine_) return false;
    if (text_edit_active_) {
        finish_text_edit(true);
    }

    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    const bool bound_swnote = has_ext_ci(current_file_path_, ".swnote");

    // If this document is already bound to a real .swnote file AND Auto-Save is enabled,
    // flush any pending debounced edits straight to that .swnote file cleanly without interrupting the user!
    if (bound_swnote && ts.auto_save_enabled && ts.dirty) {
        flush_autosave_now(true);
        sn_tool_get_state(engine_, &ts);
    }

    const bool needs_prompt = ts.dirty || (recovered_unsaved_draft_ && !bound_swnote);
    if (!needs_prompt) {
        return false;
    }

    pending_doc_action_ = action;
    pending_open_path_ = std::move(target_path);
    open_flyout_ = FlyoutKind::UnsavedModal;
    flyout_anim_ = 0.0f;
    if (host_.request_redraw) host_.request_redraw();
    return true;
}

void SwiftNoteApp::execute_pending_doc_action() {
    const PendingDocAction act = pending_doc_action_;
    std::string target = std::move(pending_open_path_);
    pending_doc_action_ = PendingDocAction::None;
    pending_open_path_.clear();
    open_flyout_ = FlyoutKind::None;

    if (act == PendingDocAction::NewNote) {
        action_new_note_now();
    } else if (act == PendingDocAction::OpenPath && !target.empty()) {
        action_open_file_path_now(target);
    } else if (act == PendingDocAction::CloseTab) {
        action_close_tab_now(pending_close_tab_idx_);
    } else if (act == PendingDocAction::CloseApp) {
        // Check if any remaining tab still has unsaved changes before closing the whole window
        sync_active_tab_from_fields();
        for (size_t i = 0; i < tabs_.size(); ++i) {
            if (i == active_tab_idx_) continue;
            SnToolState ts_i{};
            if (tabs_[i].engine) {
                sn_tool_get_state(tabs_[i].engine, &ts_i);
                const bool bound_i = has_ext_ci(tabs_[i].file_path, ".swnote");
                if (ts_i.dirty || (tabs_[i].recovered_unsaved_draft && !bound_i)) {
                    action_switch_tab(i);
                    (void)guard_unsaved_changes(PendingDocAction::CloseApp);
                    return;
                }
            }
        }
        allow_close_now_ = true;
        if (host_.request_close_window) {
            host_.request_close_window();
        }
    }
}

bool SwiftNoteApp::on_window_close_requested() {
    if (!engine_ || allow_close_now_) {
        return true;
    }
    if (text_edit_active_) {
        finish_text_edit(true);
    }

    sync_active_tab_from_fields();

    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    if (ts.auto_save_enabled) {
        // Auto-Save is active: flush all tabs synchronously with zero friction.
        flush_autosave_now(true);
        for (size_t i = 0; i < tabs_.size(); ++i) {
            if (i == active_tab_idx_ || !tabs_[i].engine) continue;
            SnToolState ti{};
            sn_tool_get_state(tabs_[i].engine, &ti);
            if (ti.dirty && has_ext_ci(tabs_[i].file_path, ".swnote")) {
                (void)sn_autosave_enqueue(tabs_[i].engine, tabs_[i].file_path.c_str(), false);
            }
            sn_autosave_flush(tabs_[i].engine);
        }
        return true;
    }

    // Auto-Save is disabled: check active tab first, then all remaining tabs.
    if (has_unsaved_changes()) {
        return !guard_unsaved_changes(PendingDocAction::CloseApp);
    }
    for (size_t i = 0; i < tabs_.size(); ++i) {
        if (i == active_tab_idx_ || !tabs_[i].engine) continue;
        SnToolState ti{};
        sn_tool_get_state(tabs_[i].engine, &ti);
        const bool bound_i = has_ext_ci(tabs_[i].file_path, ".swnote");
        if (ti.dirty || (tabs_[i].recovered_unsaved_draft && !bound_i)) {
            action_switch_tab(i);
            return !guard_unsaved_changes(PendingDocAction::CloseApp);
        }
    }
    return true;
}

void SwiftNoteApp::on_files_dropped(const std::vector<std::string>& paths, float screen_x, float screen_y) {
    if (!engine_ || paths.empty()) return;
    const bool vi = is_vi();

    // 1. Collect supported documents (.swnote / .pdf / .xopp): open first normally and any extras in new tabs!
    std::vector<std::string> doc_paths;
    for (const auto& p : paths) {
        if (has_ext_ci(p, ".swnote") || has_ext_ci(p, ".pdf") || has_ext_ci(p, ".xopp")) {
            doc_paths.push_back(p);
        }
    }
    if (!doc_paths.empty()) {
        action_open_file_path(doc_paths[0]);
        for (size_t i = 1; i < doc_paths.size() && tabs_.size() < kMaxDocumentTabs; ++i) {
            action_open_in_new_tab(doc_paths[i]);
        }
        return;
    }

    // 2. Otherwise insert dropped images (.png / .jpg / .jpeg / .bmp / .gif / .webp) onto the target page.
    size_t inserted_count = 0;
    bool saw_supported_image = false;

    const float top = canvas_top_y();
    const bool in_canvas =
        screen_x >= canvas_left() && screen_x <= (canvas_left() + canvas_width()) &&
        screen_y >= top && screen_y <= viewport_h_;

    double drop_cx = 0.0;
    double drop_cy = 0.0;
    if (in_canvas) {
        camera_.screen_to_canvas(screen_x, screen_y, canvas_left(), canvas_width(), top, drop_cx, drop_cy);
    } else {
        drop_cx = camera_.scroll_x;
        drop_cy = camera_.scroll_y + static_cast<double>(viewport_h_ - top) * 0.5 / camera_.zoom;
    }

    int32_t pidx = sn_doc_page_index_at_y(engine_, drop_cy);
    if (pidx < 0) pidx = 0;
    SnPageInfo pi{};
    if (!sn_doc_get_page_info(engine_, static_cast<size_t>(pidx), &pi)) return;

    for (const auto& p : paths) {
        const bool is_img =
            has_ext_ci(p, ".png") || has_ext_ci(p, ".jpg") || has_ext_ci(p, ".jpeg") ||
            has_ext_ci(p, ".bmp") || has_ext_ci(p, ".gif") || has_ext_ci(p, ".webp");
        if (!is_img) continue;
        saw_supported_image = true;
        if (!host_.load_image_file) continue;

        ClipboardImageData img = host_.load_image_file(p);
        if (img.bytes.empty()) continue;

        const double off = static_cast<double>(inserted_count) * 24.0;
        const double ix = drop_cx + off;
        const double iy = drop_cy + off;

        uint64_t id = 0;
        if (img.is_png) {
            id = sn_image_paste_png(engine_, static_cast<size_t>(pidx), ix, iy, img.bytes.data(), img.bytes.size());
        } else if (img.width > 0 && img.height > 0) {
            id = sn_image_paste_rgba(
                engine_, static_cast<size_t>(pidx), ix, iy, img.width, img.height, img.bytes.data(), img.bytes.size()
            );
        }
        if (id > 0) {
            ++inserted_count;
        }
    }

    if (inserted_count > 0) {
        image_crop_mode_ = false;
        if (renderer_) renderer_->invalidate_page_thumbnails();
        sync_window_title();
        if (inserted_count == 1) {
            show_toast(
                tr(vi, "Image inserted in Select mode · Move, resize or Crop", "Đã chèn ảnh (chế độ Chọn) · Di chuyển, co giãn hoặc Cắt ảnh"),
                2200
            );
        } else {
            char buf[96]{};
            std::snprintf(
                buf, sizeof(buf),
                tr(vi, "Inserted %zu images onto page", "Đã chèn %zu ảnh vào trang"),
                inserted_count
            );
            show_toast(buf, 2200);
        }
    } else if (saw_supported_image) {
        show_toast(tr(vi, "Could not decode dropped image", "Không thể giải mã ảnh vừa kéo thả"), 2400);
    } else {
        show_toast(
            tr(vi, "Unsupported file · Drop .swnote, .pdf, .xopp, or image", "Định dạng chưa hỗ trợ · Kéo thả .swnote, .pdf, .xopp hoặc ảnh"),
            2600
        );
    }
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::action_new_note() {
    if (!engine_) return;
    if (guard_unsaved_changes(PendingDocAction::NewNote)) return;
    action_new_note_now();
}

void SwiftNoteApp::action_new_note_now() {
    if (!engine_) return;
    clear_recovery_draft();
    recovered_unsaved_draft_ = false;
    SnColor white{255, 255, 255, 255};
    sn_doc_new(engine_, "grid", SN_PAPER_GRID, 36.0, white);
    current_file_path_.clear();
    refresh_doc_outline();
    sync_autosave_revisions();
    if (renderer_) renderer_->invalidate_all_caches();
    fit_width_initially();
    update_sidebar_target();
    clamp_camera();
    sync_window_title();
    if (host_.request_redraw) host_.request_redraw();
}

bool SwiftNoteApp::action_save_swnote(bool save_as) {
    if (!engine_) return false;
    const bool vi = is_vi();
    std::string path = has_ext_ci(current_file_path_, ".swnote") ? current_file_path_ : std::string{};
    if (save_as || path.empty()) {
        if (!host_.show_save_file_dialog) return false;
        char tbuf[128]{};
        sn_doc_get_title(engine_, tbuf, sizeof(tbuf));
        std::string def = std::string(tbuf[0] ? tbuf : "SwiftNote") + ".swnote";
        path = host_.show_save_file_dialog(def, SaveFileKind::Swnote);
        if (path.empty()) return false;
    }
    char actual_buf[1024]{};
    bool was_conflict = false;
    bool saved_ok = false;
    if (sn_doc_save_swnote_ex(engine_, path.c_str(), actual_buf, sizeof(actual_buf), &was_conflict)) {
        saved_ok = true;
        current_file_path_ = actual_buf[0] ? std::string(actual_buf) : path;
        recovered_unsaved_draft_ = false;
        clear_recovery_draft();
        sync_autosave_revisions();
        sn_settings_add_recent_file(engine_, current_file_path_.c_str());
        save_settings();
        if (was_conflict) {
            show_toast(
                tr(vi, "Cloud conflict detected — saved safe copy", "Phát hiện xung đột đám mây — đã lưu bản sao an toàn"),
                3600
            );
        } else {
            show_toast(
                sn_doc_is_encrypted(engine_)
                    ? tr(vi, "Saved encrypted Swift note (.swnote)", "Đã lưu sổ mã hóa Swift note (.swnote)")
                    : tr(vi, "Saved Swift note (.swnote)", "Đã lưu Swift note (.swnote)"),
                1900
            );
        }
        sync_window_title();
    } else {
        char ebuf[256]{};
        sn_last_error(engine_, ebuf, sizeof(ebuf));
        show_toast(std::string(tr(vi, "Save .swnote failed: ", "Lưu .swnote thất bại: ")) + ebuf, 3200);
    }
    if (host_.request_redraw) host_.request_redraw();
    return saved_ok;
}

void SwiftNoteApp::action_save_png(bool save_as) {
    action_save_png_themed(save_as, false);
}

void SwiftNoteApp::action_save_png_themed(bool save_as, bool blackboard_export) {
    if (!engine_) return;
    const bool vi = is_vi();
    std::string path = (!blackboard_export && has_ext_ci(current_file_path_, ".png"))
        ? current_file_path_ : std::string{};
    if (save_as || path.empty() || blackboard_export) {
        if (!host_.show_save_file_dialog) return;
        char tbuf[128]{};
        sn_doc_get_title(engine_, tbuf, sizeof(tbuf));
        std::string def = std::string(tbuf[0] ? tbuf : "SwiftNoteS") + (blackboard_export ? "-blackboard.png" : ".png");
        path = host_.show_save_file_dialog(def, SaveFileKind::Png);
        if (path.empty()) return;
    }
    if (sn_doc_save_png_themed(engine_, path.c_str(), 2.0, blackboard_export)) {
        if (!blackboard_export) {
            current_file_path_ = path;
            recovered_unsaved_draft_ = false;
            clear_recovery_draft();
        }
        bool has_any_pdf_bg = false;
        const size_t pc = sn_doc_page_count(engine_);
        for (size_t i = 0; i < pc; ++i) {
            if (sn_page_get_pdf_bg(engine_, i, nullptr, 0, nullptr)) {
                has_any_pdf_bg = true;
                break;
            }
        }
        sn_settings_add_recent_file(engine_, path.c_str());
        save_settings();
        if (has_any_pdf_bg) {
            show_toast(
                tr(vi, "Saved PNG (use .swnote to keep embedded PDF)", "Đã lưu PNG (hãy dùng .swnote để giữ nền PDF)"),
                3200
            );
        } else {
            show_toast(
                blackboard_export
                    ? tr(vi, "Exported Blackboard PNG (editable)", "Đã xuất PNG bảng đen (chỉnh sửa được)")
                    : tr(vi, "Saved Editable PNG", "Đã lưu tệp PNG ghi chú"),
                2100
            );
        }
        sync_window_title();
    } else {
        char ebuf[256]{};
        sn_last_error(engine_, ebuf, sizeof(ebuf));
        show_toast(std::string(tr(vi, "Save failed: ", "Lưu thất bại: ")) + ebuf, 3200);
    }
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::action_save_xopp(bool save_as) {
    if (!engine_) return;
    const bool vi = is_vi();
    std::string path = has_ext_ci(current_file_path_, ".xopp") ? current_file_path_ : std::string{};
    if (save_as || path.empty()) {
        if (!host_.show_save_file_dialog) return;
        char tbuf[128]{};
        sn_doc_get_title(engine_, tbuf, sizeof(tbuf));
        std::string def = std::string(tbuf[0] ? tbuf : "SwiftNoteS") + ".xopp";
        path = host_.show_save_file_dialog(def, SaveFileKind::Xopp);
        if (path.empty()) return;
    }
    if (sn_doc_save_xopp(engine_, path.c_str())) {
        current_file_path_ = path;
        recovered_unsaved_draft_ = false;
        clear_recovery_draft();
        sn_settings_add_recent_file(engine_, path.c_str());
        save_settings();
        show_toast(tr(vi, "Saved Xournal++ (.xopp)", "Đã lưu tệp Xournal++ (.xopp)"), 2100);
        sync_window_title();
    } else {
        char ebuf[256]{};
        sn_last_error(engine_, ebuf, sizeof(ebuf));
        show_toast(std::string(tr(vi, "Save .xopp failed: ", "Lưu .xopp thất bại: ")) + ebuf, 3200);
    }
    if (host_.request_redraw) host_.request_redraw();
}

bool SwiftNoteApp::export_pdf_to_path(const std::string& path, bool blackboard_export) {
    if (!engine_ || path.empty()) return false;

    struct PdfExportRasterCtx {
        const PlatformHost*  host = nullptr;
        std::vector<uint8_t> rgba_scratch;
    } raster_ctx{&host_, {}};

    auto raster_cb = [](
        const char* sha256_utf8,
        const uint8_t* pdf_bytes,
        size_t pdf_len,
        uint32_t page_index,
        uint32_t target_w,
        uint32_t* out_w,
        uint32_t* out_h,
        const uint8_t** out_rgba_ptr,
        size_t* out_rgba_len,
        void* user_data
    ) -> bool {
        auto* ctx = static_cast<PdfExportRasterCtx*>(user_data);
        if (!ctx || !ctx->host || !ctx->host->rasterize_pdf_page_rgba || !sha256_utf8) return false;
        uint32_t w = 0, h = 0;
        if (!ctx->host->rasterize_pdf_page_rgba(
                sha256_utf8, pdf_bytes, pdf_len, page_index, target_w, w, h, ctx->rgba_scratch) ||
            w == 0 || h == 0 || ctx->rgba_scratch.empty()) {
            return false;
        }
        if (out_w) *out_w = w;
        if (out_h) *out_h = h;
        if (out_rgba_ptr) *out_rgba_ptr = ctx->rgba_scratch.data();
        if (out_rgba_len) *out_rgba_len = ctx->rgba_scratch.size();
        return true;
    };

    return host_.rasterize_pdf_page_rgba
        ? sn_doc_save_pdf_themed_ex(engine_, path.c_str(), blackboard_export, raster_cb, &raster_ctx)
        : sn_doc_save_pdf_themed(engine_, path.c_str(), blackboard_export);
}

void SwiftNoteApp::action_export_pdf(bool blackboard_export) {
    if (!engine_ || !host_.show_save_file_dialog) return;
    const bool vi = is_vi();
    char tbuf[128]{};
    sn_doc_get_title(engine_, tbuf, sizeof(tbuf));
    std::string def = std::string(tbuf[0] ? tbuf : "SwiftNoteS") + (blackboard_export ? "-blackboard.pdf" : ".pdf");
    const std::string path = host_.show_save_file_dialog(def, SaveFileKind::Pdf);
    if (path.empty()) return;

    const bool ok = export_pdf_to_path(path, blackboard_export);

    if (ok) {
        sn_settings_add_recent_file(engine_, path.c_str());
        save_settings();
        show_toast(
            blackboard_export
                ? tr(vi, "Exported Blackboard Vector PDF", "Đã xuất PDF Vector bảng đen")
                : tr(vi, "Exported Clean Vector PDF", "Đã xuất PDF Vector sắc nét"),
            2200
        );
    } else {
        char ebuf[256]{};
        sn_last_error(engine_, ebuf, sizeof(ebuf));
        if (host_.log_event) {
            host_.log_event(2, "EXPORT", std::string("PDF export failed: ") + ebuf);
        }
        show_toast(std::string(tr(vi, "PDF export failed: ", "Xuất PDF thất bại: ")) + ebuf, 3200);
    }
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::action_print_document() {
    if (!engine_) return;
    const bool vi = is_vi();
    if (!host_.print_pdf_file) {
        show_toast(tr(vi, "Direct printing is unavailable on this host", "Nền tảng hiện tại chưa hỗ trợ in trực tiếp"), 2400);
        if (host_.request_redraw) host_.request_redraw();
        return;
    }
    if (text_edit_active_) {
        finish_text_edit(true);
    }

    char tbuf[128]{};
    sn_doc_get_title(engine_, tbuf, sizeof(tbuf));
    const std::string job_title = !current_file_path_.empty()
        ? stem_of_path(current_file_path_)
        : (tbuf[0] ? std::string(tbuf) : std::string("Swift note"));

    const uint64_t stamp = host_.now_ms ? host_.now_ms() : 1ULL;
    const std::string base_dir = !draft_path_.empty() ? dir_of_path(draft_path_) : std::string{};
    char tmp_name[96]{};
    std::snprintf(tmp_name, sizeof(tmp_name), "swiftnote_print_%llu.pdf", static_cast<unsigned long long>(stamp));
    const std::string temp_pdf = base_dir + tmp_name;

    // Print always exports clean white ink-saving pages even while viewing in Blackboard mode!
    if (!export_pdf_to_path(temp_pdf, false)) {
        char ebuf[256]{};
        sn_last_error(engine_, ebuf, sizeof(ebuf));
        show_toast(std::string(tr(vi, "Print preparation failed: ", "Chuẩn bị bản in thất bại: ")) + ebuf, 3000);
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    const bool printed = host_.print_pdf_file(temp_pdf, job_title);
    if (host_.remove_file) {
        (void)host_.remove_file(temp_pdf);
    }
    if (printed) {
        show_toast(tr(vi, "Sent document to printer", "Đã gửi tài liệu đến máy in"), 2200);
    }
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::sync_active_tab_from_fields() {
    if (active_tab_idx_ >= tabs_.size()) return;
    DocumentTab& tab = tabs_[active_tab_idx_];
    tab.engine = engine_;
    tab.camera = camera_;
    tab.split_camera = split_camera_;
    tab.split_view_active = split_view_active_;
    tab.file_path = current_file_path_;
    tab.recovered_unsaved_draft = recovered_unsaved_draft_;
    tab.autosave_seen_rev = autosave_seen_rev_;
    tab.autosave_change_ms = autosave_change_ms_;
    tab.autosave_queued_rev = autosave_queued_rev_;
    tab.autosave_completed_rev = autosave_completed_rev_;
    tab.autosave_failed_rev = autosave_failed_rev_;
    tab.autosave_retry_after_ms = autosave_retry_after_ms_;
    tab.doc_outline = doc_outline_;
}

void SwiftNoteApp::load_active_tab_into_fields() {
    if (active_tab_idx_ >= tabs_.size()) return;
    const DocumentTab& tab = tabs_[active_tab_idx_];
    engine_ = tab.engine;
    camera_ = tab.camera;
    split_camera_ = tab.split_camera;
    split_view_active_ = tab.split_view_active;
    current_file_path_ = tab.file_path;
    recovered_unsaved_draft_ = tab.recovered_unsaved_draft;
    autosave_seen_rev_ = tab.autosave_seen_rev;
    autosave_change_ms_ = tab.autosave_change_ms;
    autosave_queued_rev_ = tab.autosave_queued_rev;
    autosave_completed_rev_ = tab.autosave_completed_rev;
    autosave_failed_rev_ = tab.autosave_failed_rev;
    autosave_retry_after_ms_ = tab.autosave_retry_after_ms;
    doc_outline_ = tab.doc_outline;
    if (engine_) {
        sn_ui_prefs_get(engine_, &ui_prefs_);
    }
    sync_hsv_from_active_slot();
}

void SwiftNoteApp::sync_shared_settings_to_tabs() {
    if (!engine_) return;
    for (size_t i = 0; i < tabs_.size(); ++i) {
        if (i == active_tab_idx_ || !tabs_[i].engine) continue;
        (void)sn_settings_copy_from(tabs_[i].engine, engine_);
    }
}

void SwiftNoteApp::action_new_tab() {
    if (!engine_) return;
    const bool vi = is_vi();
    if (tabs_.size() >= kMaxDocumentTabs) {
        show_toast(tr(vi, "Maximum 12 open tabs reached", "Đã đạt tối đa 12 tab đang mở"), 2000);
        if (host_.request_redraw) host_.request_redraw();
        return;
    }
    if (text_edit_active_) {
        finish_text_edit(true);
    }
    if (audio_playing_) {
        action_audio_stop_playback();
    }
    sync_active_tab_from_fields();

    SnEngine* fresh = sn_engine_new();
    if (!fresh) return;
    (void)sn_settings_copy_from(fresh, engine_);
    SnColor white{255, 255, 255, 255};
    sn_doc_new(fresh, "grid", SN_PAPER_GRID, paper_spacing_px_, white);

    SnToolState ts{};
    sn_tool_get_state(fresh, &ts);
    DocumentTab tab{};
    tab.tab_id = next_tab_id_++;
    tab.engine = fresh;
    tab.autosave_seen_rev = ts.doc_rev;
    tab.autosave_queued_rev = ts.doc_rev;
    tab.autosave_completed_rev = ts.doc_rev;
    tabs_.push_back(std::move(tab));
    active_tab_idx_ = tabs_.size() - 1;
    load_active_tab_into_fields();

    open_flyout_ = FlyoutKind::None;
    find_bar_open_ = false;
    if (renderer_) renderer_->invalidate_all_caches();
    fit_width_initially();
    update_sidebar_target();
    clamp_camera();
    layout_toolbar();
    sync_window_title();
    announce_a11y(tr(vi, "Opened new document tab", "Đã mở tab ghi chú mới"));
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::action_open_in_new_tab(const std::string& path) {
    if (path.empty()) return;
    if (tabs_.size() >= kMaxDocumentTabs) {
        action_open_file_path(path);
        return;
    }
    action_new_tab();
    action_open_file_path_now(path);
}

void SwiftNoteApp::action_switch_tab(size_t index) {
    if (index >= tabs_.size() || index == active_tab_idx_) return;
    if (text_edit_active_) {
        finish_text_edit(true);
    }
    if (audio_playing_) {
        action_audio_stop_playback();
    }
    sync_shared_settings_to_tabs();
    sync_active_tab_from_fields();

    active_tab_idx_ = index;
    load_active_tab_into_fields();
    open_flyout_ = FlyoutKind::None;
    find_bar_open_ = false;
    active_drawing_ = false;
    active_erasing_ = false;
    active_lasso_ = false;
    if (renderer_) renderer_->invalidate_all_caches();
    update_sidebar_target();
    clamp_camera();
    sync_window_title();
    char tbuf[128]{};
    if (engine_) sn_doc_get_title(engine_, tbuf, sizeof(tbuf));
    const std::string label = !current_file_path_.empty() ? stem_of_path(current_file_path_) : std::string(tbuf[0] ? tbuf : "Untitled");
    announce_a11y(std::string(tr(is_vi(), "Switched to tab: ", "Đã chuyển sang tab: ")) + label);
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::action_close_tab(size_t index) {
    if (index >= tabs_.size()) return;
    if (tabs_.size() <= 1) {
        if (on_window_close_requested() && host_.request_close_window) {
            allow_close_now_ = true;
            host_.request_close_window();
        }
        return;
    }
    if (index != active_tab_idx_) {
        action_switch_tab(index);
    }
    pending_close_tab_idx_ = index;
    if (guard_unsaved_changes(PendingDocAction::CloseTab)) {
        return;
    }
    action_close_tab_now(index);
}

void SwiftNoteApp::action_close_tab_now(size_t index) {
    if (index >= tabs_.size() || tabs_.size() <= 1) return;
    if (index == active_tab_idx_) {
        if (text_edit_active_) finish_text_edit(false);
        if (audio_playing_) action_audio_stop_playback();
        sync_shared_settings_to_tabs();
        sync_active_tab_from_fields();
    }
    if (tabs_[index].engine) {
        sn_autosave_flush(tabs_[index].engine);
        sn_engine_free(tabs_[index].engine);
        tabs_[index].engine = nullptr;
    }
    tabs_.erase(tabs_.begin() + static_cast<ptrdiff_t>(index));
    if (active_tab_idx_ >= tabs_.size()) {
        active_tab_idx_ = tabs_.size() - 1;
    } else if (index < active_tab_idx_) {
        --active_tab_idx_;
    }
    load_active_tab_into_fields();
    if (renderer_) renderer_->invalidate_all_caches();
    update_sidebar_target();
    clamp_camera();
    layout_toolbar();
    sync_window_title();
    announce_a11y(tr(is_vi(), "Closed document tab", "Đã đóng tab ghi chú"));
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::action_new_window(const std::string& path) {
    const bool vi = is_vi();
    if (host_.open_new_window && host_.open_new_window(path)) {
        show_toast(tr(vi, "Opened new Swift note window", "Đã mở cửa sổ Swift note mới"), 1600);
    } else {
        show_toast(tr(vi, "Multi-window launch unavailable", "Không thể mở thêm cửa sổ trên môi trường này"), 2200);
    }
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::action_open_file() {
    if (!engine_ || !host_.show_open_file_dialog) return;
    const std::string path = host_.show_open_file_dialog();
    if (path.empty()) return;
    action_open_file_path(path);
}

void SwiftNoteApp::action_open_file_path(const std::string& path) {
    if (!engine_ || path.empty()) return;
    if (guard_unsaved_changes(PendingDocAction::OpenPath, path)) return;
    action_open_file_path_now(path);
}

void SwiftNoteApp::action_open_file_path_now(const std::string& path) {
    if (!engine_ || path.empty()) return;
    const bool vi = is_vi();

    if (has_ext_ci(path, ".swnote")) {
        if (sn_swnote_file_is_encrypted(path.c_str())) {
            open_security_modal(SecurityModalMode::UnlockNote, path);
            if (host_.request_redraw) host_.request_redraw();
            return;
        }
        if (sn_doc_load_swnote(engine_, path.c_str())) {
            current_file_path_ = path;
            recovered_unsaved_draft_ = false;
            clear_recovery_draft();
            sync_autosave_revisions();
            sn_settings_add_recent_file(engine_, path.c_str());
            save_settings();
            if (renderer_) renderer_->invalidate_all_caches();
            refresh_doc_outline();
            fit_width_initially();
            update_sidebar_target();
            clamp_camera();
            sync_window_title();
            show_toast(tr(vi, "Opened Swift note (.swnote)", "Đã mở tệp Swift note (.swnote)"), 2000);
        } else {
            char ebuf[256]{};
            sn_last_error(engine_, ebuf, sizeof(ebuf));
            if (host_.log_event) {
                host_.log_event(2, "STORAGE", std::string("Open .swnote failed: ") + ebuf);
            }
            show_toast(std::string(tr(vi, "Open .swnote failed: ", "Mở .swnote thất bại: ")) + ebuf, 3200);
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (has_ext_ci(path, ".pdf")) {
        if (!host_.probe_pdf_file) {
            show_toast(tr(vi, "PDF engine unavailable on this platform", "Chưa hỗ trợ đọc PDF trên nền tảng này"), 2800);
            if (host_.request_redraw) host_.request_redraw();
            return;
        }
        // Atomic single-read Lazy PDF Open: reads bytes ONCE and probes ALL pages BEFORE touching
        // the currently open document, so any error never wipes unsaved work and always reports why!
        auto probe = host_.probe_pdf_file(path);
        if (probe.pages.empty() || probe.pdf_bytes.empty()) {
            const std::string detail = probe.error.empty()
                ? tr(vi, "Could not open or decode PDF file", "Không thể mở hoặc giải mã tệp PDF")
                : (std::string(tr(vi, "PDF open failed: ", "Mở PDF thất bại: ")) + probe.error);
            if (host_.log_event) {
                host_.log_event(2, "PDF", probe.error.empty() ? "Could not open or decode PDF file" : probe.error);
            }
            show_toast(detail, 4000);
            if (host_.request_redraw) host_.request_redraw();
            return;
        }
        const std::string title = stem_of_path(path);
        const size_t sep = path.find_last_of("\\/");
        const std::string fname = (sep == std::string::npos) ? path : path.substr(sep + 1);
        sn_doc_begin_pdf_import(engine_, title.c_str());
        char sha_buf[96]{};
        if (!sn_doc_embed_pdf_bytes(
                engine_, fname.c_str(), probe.pdf_bytes.data(), probe.pdf_bytes.size(), sha_buf, sizeof(sha_buf)) ||
            sha_buf[0] == '\0') {
            char ebuf[256]{};
            sn_last_error(engine_, ebuf, sizeof(ebuf));
            show_toast(
                std::string(tr(vi, "Could not embed PDF bytes: ", "Không thể nhúng dữ liệu PDF: ")) + ebuf,
                3600
            );
            if (host_.request_redraw) host_.request_redraw();
            return;
        }
        size_t imported = 0;
        for (size_t i = 0; i < probe.pages.size(); ++i) {
            if (sn_doc_append_lazy_pdf_page(
                    engine_,
                    i,
                    sha_buf,
                    static_cast<uint32_t>(i),
                    probe.pages[i].width_pt,
                    probe.pages[i].height_pt)) {
                ++imported;
            }
        }
        current_file_path_ = path;
        recovered_unsaved_draft_ = false;
        clear_recovery_draft();
        sync_autosave_revisions();
        sn_settings_add_recent_file(engine_, path.c_str());
        save_settings();
        if (renderer_) renderer_->invalidate_all_caches();
        refresh_doc_outline();
        fit_width_initially();
        update_sidebar_target();
        clamp_camera();
        sync_window_title();
        char tmsg[96]{};
        std::snprintf(tmsg, sizeof(tmsg), tr(vi, "Opened PDF (%zu pages · Lazy GPU)", "Đã mở PDF (%zu trang · Siêu nhẹ)"), imported);
        show_toast(tmsg, 2200);
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (has_ext_ci(path, ".xopp")) {
        char pdf_buf[512]{};
        if (sn_doc_load_xopp(engine_, path.c_str(), pdf_buf, sizeof(pdf_buf))) {
            std::string companion_err;
            // If the .xopp references a companion PDF background, render & attach it seamlessly!
            if (pdf_buf[0] != '\0' && host_.render_pdf_file) {
                std::string pdf_path(pdf_buf);
                auto batch = host_.render_pdf_file(pdf_path);
                if (batch.pages.empty() && pdf_path.find(":\\") == std::string::npos && pdf_path.find(":/") == std::string::npos) {
                    batch = host_.render_pdf_file(dir_of_path(path) + pdf_path);
                }
                if (batch.pages.empty()) {
                    companion_err = batch.error.empty() ? "companion PDF not found" : batch.error;
                } else {
                    const size_t n = std::min(batch.pages.size(), sn_doc_page_count(engine_));
                    for (size_t i = 0; i < n; ++i) {
                        sn_doc_set_page_pdf_background_png(
                            engine_, i, batch.pages[i].png_bytes.data(), batch.pages[i].png_bytes.size()
                        );
                    }
                }
            }
            current_file_path_ = path;
            recovered_unsaved_draft_ = false;
            clear_recovery_draft();
            sync_autosave_revisions();
            sn_settings_add_recent_file(engine_, path.c_str());
            save_settings();
            if (renderer_) renderer_->invalidate_all_caches();
            fit_width_initially();
            update_sidebar_target();
            clamp_camera();
            sync_window_title();
            if (!companion_err.empty()) {
                show_toast(
                    std::string(tr(vi, "Opened .xopp (companion PDF failed: ", "Đã mở .xopp (lỗi nền PDF: ")) +
                        companion_err + ")",
                    4200
                );
            } else {
                show_toast(tr(vi, "Opened Xournal++ (.xopp)", "Đã mở tệp Xournal++ (.xopp)"), 2100);
            }
        } else {
            char ebuf[256]{};
            sn_last_error(engine_, ebuf, sizeof(ebuf));
            show_toast(std::string(tr(vi, "Open .xopp failed: ", "Mở .xopp thất bại: ")) + ebuf, 3200);
        }
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (sn_doc_load_png(engine_, path.c_str())) {
        current_file_path_ = path;
        recovered_unsaved_draft_ = false;
        clear_recovery_draft();
        sync_autosave_revisions();
        sn_settings_add_recent_file(engine_, path.c_str());
        save_settings();
        if (renderer_) renderer_->invalidate_all_caches();
        refresh_doc_outline();
        fit_width_initially();
        update_sidebar_target();
        clamp_camera();
        sync_window_title();
        show_toast(tr(vi, "Opened editable PNG", "Đã mở tệp PNG ghi chú"), 2000);
    } else {
        char ebuf[256]{};
        sn_last_error(engine_, ebuf, sizeof(ebuf));
        show_toast(std::string(tr(vi, "Open failed: ", "Mở tệp thất bại: ")) + ebuf, 3200);
    }
    if (host_.request_redraw) host_.request_redraw();
}

bool SwiftNoteApp::insert_image_at_current_view(
    const ClipboardImageData& img,
    const char* toast_en,
    const char* toast_vi
) {
    if (!engine_ || img.bytes.empty()) return false;
    const bool vi = is_vi();

    const float top = canvas_top_y();
    const float mid_sx = canvas_left() + canvas_width() * 0.5f;
    const float mid_sy = top + std::max(1.0f, viewport_h_ - top) * 0.5f;
    double view_cx = 0.0;
    double view_cy = 0.0;
    camera_.screen_to_canvas(mid_sx, mid_sy, canvas_left(), canvas_width(), top, view_cx, view_cy);

    int32_t pidx = sn_doc_page_index_at_y(engine_, view_cy);
    if (pidx < 0) pidx = 0;

    SnPageInfo pi{};
    if (!sn_doc_get_page_info(engine_, static_cast<size_t>(pidx), &pi)) return false;

    uint64_t pasted_id = 0;
    if (img.is_png) {
        pasted_id = sn_image_paste_png(
            engine_, static_cast<size_t>(pidx), view_cx, view_cy, img.bytes.data(), img.bytes.size()
        );
    } else if (img.width > 0 && img.height > 0) {
        pasted_id = sn_image_paste_rgba(
            engine_, static_cast<size_t>(pidx), view_cx, view_cy, img.width, img.height, img.bytes.data(), img.bytes.size()
        );
    }

    if (pasted_id > 0) {
        image_crop_mode_ = false;
        ctx_font_picker_open_ = false;
        ctx_color_picker_open_ = false;
        if (renderer_) renderer_->invalidate_page_thumbnails();
        sync_window_title();
        show_toast(tr(vi, toast_en, toast_vi), 2200);
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    return false;
}

void SwiftNoteApp::action_import_image_file() {
    if (!engine_ || !host_.show_open_image_dialog || !host_.load_image_file) return;
    const bool vi = is_vi();
    const std::string path = host_.show_open_image_dialog();
    if (path.empty()) return;

    ClipboardImageData img = host_.load_image_file(path);
    if (img.bytes.empty()) {
        show_toast(tr(vi, "Could not load selected image file", "Không thể mở tệp ảnh đã chọn"), 2400);
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (!insert_image_at_current_view(
            img,
            "Image imported in Select mode · Move, resize or Crop",
            "Đã chèn ảnh (chế độ Chọn) · Di chuyển, co giãn hoặc Cắt ảnh")) {
        show_toast(tr(vi, "Could not decode image file", "Không thể giải mã tệp ảnh"), 2400);
        if (host_.request_redraw) host_.request_redraw();
    }
}

void SwiftNoteApp::action_paste_clipboard_image() {
    if (!engine_ || !host_.read_clipboard_image) return;
    const bool vi = is_vi();
    ClipboardImageData clip = host_.read_clipboard_image();
    if (clip.bytes.empty()) {
        show_toast(tr(vi, "No image found in clipboard", "Không tìm thấy ảnh trong khay nhớ tạm"), 1800);
        if (host_.request_redraw) host_.request_redraw();
        return;
    }

    if (!insert_image_at_current_view(
            clip,
            "Image pasted in Select mode · Move, resize or Crop",
            "Đã dán ảnh (chế độ Chọn) · Di chuyển, co giãn hoặc Cắt ảnh")) {
        show_toast(tr(vi, "Could not decode clipboard image", "Không thể giải mã ảnh từ clipboard"), 2200);
        if (host_.request_redraw) host_.request_redraw();
    }
}

void SwiftNoteApp::action_undo() {
    if (!engine_) return;
    SnDirtyResult dr = sn_undo(engine_);
    if (dr.changed && dr.page_index >= 0 && renderer_) {
        SnPageInfo pinfo{};
        if (sn_doc_get_page_info(engine_, static_cast<size_t>(dr.page_index), &pinfo)) {
            renderer_->invalidate_page_strokes(pinfo.id);
        }
        renderer_->invalidate_page_thumbnails();
        sync_window_title();
        if (host_.request_redraw) host_.request_redraw();
    }
}

void SwiftNoteApp::action_redo() {
    if (!engine_) return;
    SnDirtyResult dr = sn_redo(engine_);
    if (dr.changed && dr.page_index >= 0 && renderer_) {
        SnPageInfo pinfo{};
        if (sn_doc_get_page_info(engine_, static_cast<size_t>(dr.page_index), &pinfo)) {
            renderer_->invalidate_page_strokes(pinfo.id);
        }
        renderer_->invalidate_page_thumbnails();
        sync_window_title();
        if (host_.request_redraw) host_.request_redraw();
    }
}

void SwiftNoteApp::action_add_page() {
    if (!engine_) return;
    const int32_t new_idx = sn_doc_add_page(engine_);
    if (new_idx >= 0) {
        scroll_to_page_smooth(static_cast<size_t>(new_idx));
        scroll_sidebar_to_page(static_cast<size_t>(new_idx));
        sync_window_title();
        if (host_.request_redraw) host_.request_redraw();
    }
}

void SwiftNoteApp::action_insert_page_after(size_t after_index) {
    if (!engine_) return;
    const int32_t new_idx = sn_doc_insert_page_after(engine_, after_index);
    if (new_idx >= 0) {
        if (renderer_) renderer_->invalidate_page_thumbnails();
        scroll_to_page_smooth(static_cast<size_t>(new_idx));
        scroll_sidebar_to_page(static_cast<size_t>(new_idx));
        sync_window_title();
        char msg[64]{};
        std::snprintf(msg, sizeof(msg), tr(is_vi(), "Inserted page %d", "Đã chèn trang %d"), new_idx + 1);
        show_toast(msg, 1500);
        if (host_.request_redraw) host_.request_redraw();
    }
}

void SwiftNoteApp::submit_page_jump_input() {
    if (!engine_) return;
    const size_t n = sn_doc_page_count(engine_);
    if (n == 0) return;
    if (page_jump_input_.empty()) {
        open_flyout_ = FlyoutKind::None;
        if (host_.request_redraw) host_.request_redraw();
        return;
    }
    size_t parsed = 0;
    for (char c : page_jump_input_) {
        if (c >= '0' && c <= '9') {
            parsed = parsed * 10u + static_cast<size_t>(c - '0');
            if (parsed > n) {
                parsed = n;
                break;
            }
        }
    }
    const size_t target_idx = (parsed <= 1u) ? 0u : std::min<size_t>(n - 1u, parsed - 1u);
    page_jump_input_.clear();
    open_flyout_ = FlyoutKind::None;
    scroll_to_page_smooth(target_idx);
    scroll_sidebar_to_page(target_idx);
    if (host_.request_redraw) host_.request_redraw();
}

bool SwiftNoteApp::handle_pages_flyout_key(uint32_t vk) {
    if (vk == kKeyEscape) {
        page_jump_input_.clear();
        open_flyout_ = FlyoutKind::None;
        if (host_.request_redraw) host_.request_redraw();
        return true;
    }
    if (vk == 0x0D) { // Enter
        submit_page_jump_input();
        return true;
    }
    if (vk == kKeyBack) {
        if (!page_jump_input_.empty()) {
            page_jump_input_.pop_back();
            if (host_.request_redraw) host_.request_redraw();
        }
        return true;
    }
    char digit = 0;
    if (vk >= '0' && vk <= '9') {
        digit = static_cast<char>(vk);
    } else if (vk >= 0x60 && vk <= 0x69) { // Numpad 0..9
        digit = static_cast<char>('0' + (vk - 0x60));
    }
    if (digit != 0) {
        if (page_jump_input_.size() < 6) {
            page_jump_input_.push_back(digit);
            if (host_.request_redraw) host_.request_redraw();
        }
        return true;
    }
    return false;
}

void SwiftNoteApp::handle_pages_flyout_char(uint32_t /*codepoint*/) {
    // Digits, Backspace, Enter & Escape are already handled cleanly in handle_pages_flyout_key()
    // so Windows (WM_KEYDOWN + WM_CHAR) never double-inserts digits!
}

void SwiftNoteApp::action_duplicate_page(size_t page_index) {
    if (!engine_) return;
    const int32_t new_idx = sn_doc_duplicate_page(engine_, page_index);
    if (new_idx >= 0) {
        if (renderer_) renderer_->invalidate_all_caches();
        scroll_to_page_smooth(static_cast<size_t>(new_idx));
        clamp_sidebar_scroll();
        sync_window_title();
        if (host_.request_redraw) host_.request_redraw();
    }
}

void SwiftNoteApp::action_delete_page(size_t page_index) {
    if (!engine_) return;
    if (sn_doc_delete_page(engine_, page_index)) {
        if (renderer_) renderer_->invalidate_all_caches();
        clamp_camera();
        clamp_sidebar_scroll();
        sync_window_title();
        if (host_.request_redraw) host_.request_redraw();
    }
}

void SwiftNoteApp::action_clear_current_page() {
    if (!engine_) return;
    const double mid_cy = camera_.scroll_y + (viewport_h_ - canvas_top_y()) * 0.35 / camera_.zoom;
    const int32_t cur = sn_doc_page_index_at_y(engine_, mid_cy);
    if (cur >= 0) {
        SnDirtyResult dr = sn_doc_clear_page(engine_, static_cast<size_t>(cur));
        if (dr.changed && renderer_) {
            SnPageInfo pi{};
            if (sn_doc_get_page_info(engine_, static_cast<size_t>(cur), &pi)) {
                renderer_->invalidate_page_strokes(pi.id);
            }
            renderer_->invalidate_page_thumbnails();
            sync_window_title();
            if (host_.request_redraw) host_.request_redraw();
        }
    }
}

void SwiftNoteApp::action_set_paper(uint32_t template_kind, bool apply_all_pages) {
    if (!engine_) return;
    const SnColor bg{255, 255, 255, 255};
    const double sp = clamp_d(paper_spacing_px_, 18.0, 56.0);
    if (apply_all_pages) {
        const size_t n = sn_doc_page_count(engine_);
        for (size_t i = 0; i < n; ++i) {
            sn_doc_set_page_paper(engine_, i, template_kind, sp, bg);
        }
    } else {
        const double mid_cy = camera_.scroll_y + (viewport_h_ - canvas_top_y()) * 0.35 / camera_.zoom;
        const int32_t cur = std::max<int32_t>(0, sn_doc_page_index_at_y(engine_, mid_cy));
        sn_doc_set_page_paper(engine_, static_cast<size_t>(cur), template_kind, sp, bg);
    }
    if (renderer_) renderer_->invalidate_all_caches();
    save_settings();
    sync_window_title();
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::action_set_paper_spacing(double spacing_px, bool apply_all_pages) {
    if (!engine_) return;
    paper_spacing_px_ = clamp_d(spacing_px, 18.0, 56.0);
    const SnColor bg{255, 255, 255, 255};
    if (apply_all_pages) {
        const size_t n = sn_doc_page_count(engine_);
        for (size_t i = 0; i < n; ++i) {
            SnPageInfo pi{};
            if (sn_doc_get_page_info(engine_, i, &pi) && pi.template_kind != SN_PAPER_BLANK) {
                sn_doc_set_page_paper(engine_, i, pi.template_kind, paper_spacing_px_, bg);
            }
        }
    } else {
        const double mid_cy = camera_.scroll_y + (viewport_h_ - canvas_top_y()) * 0.35 / camera_.zoom;
        const int32_t cur = std::max<int32_t>(0, sn_doc_page_index_at_y(engine_, mid_cy));
        SnPageInfo pi{};
        if (sn_doc_get_page_info(engine_, static_cast<size_t>(cur), &pi) && pi.template_kind != SN_PAPER_BLANK) {
            sn_doc_set_page_paper(engine_, static_cast<size_t>(cur), pi.template_kind, paper_spacing_px_, bg);
        }
    }
    if (renderer_) renderer_->invalidate_all_caches();
    save_settings();
    sync_window_title();
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::refresh_doc_outline() {
    doc_outline_.clear();
    sidebar_outline_scroll_y_ = 0.0f;
    if (!engine_) return;
    const size_t n = sn_doc_refresh_outline(engine_);
    doc_outline_.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        SnOutlineItem item{};
        char tbuf[256]{};
        if (sn_doc_get_outline_item(engine_, i, &item, tbuf, sizeof(tbuf))) {
            doc_outline_.push_back({tbuf, item.page_index, item.depth});
        }
    }
    if (doc_outline_.empty()) {
        sidebar_show_outline_ = false;
    }
}

void SwiftNoteApp::render_canvas_overlays(IGpuRenderer& r) {
    const float cl = canvas_left();
    const float cw = canvas_width();
    const float top = canvas_top_y();
    const bool bb = is_blackboard();
    const UiTheme thm = current_ui_theme();
    const uint64_t now = host_.now_ms ? host_.now_ms() : 0;

    // 1. Unified Object Editor overlays (14-Shape preview, Windows Marquee, Text caret, 8-Handle Adorner, Crop & Contextual Bar)
    render_object_editor_overlays(r);

    // 2. Live Lasso polygon
    int32_t lasso_pidx = -1;
    const SnPoint2D* lpts = nullptr;
    const size_t lcount = sn_lasso_get_points(engine_, &lasso_pidx, &lpts);
    if (lcount >= 2 && lasso_pidx >= 0) {
        SnPageInfo pi{};
        if (sn_doc_get_page_info(engine_, static_cast<size_t>(lasso_pidx), &pi)) {
            std::vector<Vec2> screen_pts;
            screen_pts.reserve(lcount);
            const double ox = -pi.width * 0.5;
            const double oy = pi.offset_y;
            for (size_t i = 0; i < lcount; ++i) {
                screen_pts.push_back(camera_.canvas_to_screen(ox + lpts[i].x, oy + lpts[i].y, cl, cw, top));
            }
            r.draw_polyline(screen_pts.data(), screen_pts.size(), thm.accent, 1.8f, false, true);
        }
    }

    // 4. Interactive Ruler
    if (ruler_.visible) {
        r.draw_ruler(ruler_, camera_, cl, cw, top, bb);
    }

    // 4b. Vertical Spacer (V) hover guide & live insertion/collapse band
    {
        SnToolState ts{};
        sn_tool_get_state(engine_, &ts);
        if (active_spacer_ && spacer_page_idx_ >= 0) {
            SnPageInfo pi{};
            if (sn_doc_get_page_info(engine_, static_cast<size_t>(spacer_page_idx_), &pi)) {
                const double ox = -pi.width * 0.5;
                const Vec2 p_left = camera_.canvas_to_screen(ox, pi.offset_y + spacer_anchor_py_, cl, cw, top);
                const Vec2 p_right = camera_.canvas_to_screen(ox + pi.width, pi.offset_y + spacer_current_py_, cl, cw, top);
                const float y0 = std::min(p_left.y, p_right.y);
                const float y1 = std::max(p_left.y, p_right.y);
                const double dy = spacer_current_py_ - spacer_anchor_py_;
                const ColorF band_col = (dy >= 0.0) ? thm.accent : ColorF{0.96f, 0.56f, 0.12f, 1.0f};
                if (y1 - y0 > 1.0f) {
                    r.fill_rect({p_left.x, y0, p_right.x - p_left.x, y1 - y0}, {band_col.r, band_col.g, band_col.b, 0.14f});
                }
                r.draw_line(p_left.x, p_left.y, p_right.x, p_left.y, band_col, 1.8f, true);
                r.draw_line(p_left.x, p_right.y, p_right.x, p_right.y, band_col, 2.0f, false);

                char dbuf[40]{};
                std::snprintf(dbuf, sizeof(dbuf), "%+.0f px", dy);
                const float mid_x = (p_left.x + p_right.x) * 0.5f;
                const RectF pill{mid_x - 42.0f, p_right.y - 13.0f, 84.0f, 26.0f};
                r.fill_rounded_rect(pill, 13.0f, band_col);
                r.draw_text(dbuf, pill, 11.8f, {1, 1, 1, 1}, true, 1);
            }
        } else if (ts.active_tool == SN_TOOL_SPACER && open_flyout_ == FlyoutKind::None &&
                   hover_sx_ > cl && hover_sy_ > top) {
            double hcx = 0.0, hcy = 0.0;
            camera_.screen_to_canvas(hover_sx_, hover_sy_, cl, cw, top, hcx, hcy);
            const int32_t hpidx = sn_doc_page_index_at_y(engine_, hcy);
            SnPageInfo pi{};
            if (hpidx >= 0 && sn_doc_get_page_info(engine_, static_cast<size_t>(hpidx), &pi)) {
                const double ox = -pi.width * 0.5;
                const Vec2 pl = camera_.canvas_to_screen(ox, hcy, cl, cw, top);
                const Vec2 pr = camera_.canvas_to_screen(ox + pi.width, hcy, cl, cw, top);
                r.draw_line(pl.x, pl.y, pr.x, pr.y, {thm.accent.r, thm.accent.g, thm.accent.b, 0.65f}, 1.4f, true);
            }
        }
    }

    // 5. Hold-to-Shape Tactile Apple-Blue Expanding Pulse Ring!
    if (now >= shape_pulse_start_ms_ && now < shape_pulse_until_ms_ && shape_pulse_until_ms_ > shape_pulse_start_ms_) {
        const float progress = static_cast<float>(now - shape_pulse_start_ms_) /
                               static_cast<float>(shape_pulse_until_ms_ - shape_pulse_start_ms_);
        const float ease_out = 1.0f - (1.0f - progress) * (1.0f - progress);
        const float radius = 8.0f + ease_out * 30.0f;
        const float alpha = (1.0f - progress) * 0.85f;
        r.fill_circle(shape_pulse_sx_, shape_pulse_sy_, radius * 0.55f, {thm.accent.r, thm.accent.g, thm.accent.b, alpha * 0.22f});
        r.stroke_circle(shape_pulse_sx_, shape_pulse_sy_, radius, {thm.accent.r, thm.accent.g, thm.accent.b, alpha}, 2.2f);
    }

    // 6. Fading glowing Laser Pointer trail
    if (!laser_trail_.empty()) {
        laser_trail_.erase(
            std::remove_if(laser_trail_.begin(), laser_trail_.end(),
                [&](const LaserPoint& lp) { return now > lp.timestamp_ms + 750; }),
            laser_trail_.end()
        );
        for (size_t i = 1; i < laser_trail_.size(); ++i) {
            const auto& a = laser_trail_[i - 1];
            const auto& b = laser_trail_[i];
            const float age = static_cast<float>(now >= b.timestamp_ms ? (now - b.timestamp_ms) : 0) / 750.0f;
            const float alpha = clamp_f(1.0f - age, 0.0f, 1.0f);
            const Vec2 sa = camera_.canvas_to_screen(a.canvas_x, a.canvas_y, cl, cw, top);
            const Vec2 sb = camera_.canvas_to_screen(b.canvas_x, b.canvas_y, cl, cw, top);
            r.draw_line(sa.x, sa.y, sb.x, sb.y, {1.0f, 0.14f, 0.14f, alpha * 0.35f}, 10.0f * alpha + 2.0f, false);
            r.draw_line(sa.x, sa.y, sb.x, sb.y, {1.0f, 0.88f, 0.88f, alpha}, 3.2f * alpha + 1.0f, false);
        }
        if (!laser_trail_.empty()) {
            const auto& tip = laser_trail_.back();
            const Vec2 st = camera_.canvas_to_screen(tip.canvas_x, tip.canvas_y, cl, cw, top);
            r.fill_circle(st.x, st.y, 7.0f, {1.0f, 0.15f, 0.15f, 0.35f});
            r.fill_circle(st.x, st.y, 3.2f, {1.0f, 0.95f, 0.95f, 0.95f});
        }
    }

    // 7. Eraser / Laser hover cursor ring
    SnToolState ts{};
    sn_tool_get_state(engine_, &ts);
    if (!point_in_toolbar_chrome(hover_sx_, hover_sy_) && hover_sx_ > cl && open_flyout_ == FlyoutKind::None) {
        if (ts.active_tool == SN_TOOL_ERASER || active_erasing_) {
            float rad = 14.0f;
            if (ts.eraser_mode == SN_ERASER_SEGMENT_SMALL) rad = 6.0f;
            else if (ts.eraser_mode == SN_ERASER_SEGMENT_LARGE) rad = 28.0f;
            else if (ts.eraser_mode == SN_ERASER_WHOLE_STROKE) rad = 9.0f;
            const float sr = std::max(5.0f, static_cast<float>(rad * camera_.zoom));
            const ColorF ring = bb ? ColorF{0.88f, 0.91f, 0.96f, 0.72f} : ColorF{0.20f, 0.24f, 0.30f, 0.65f};
            r.stroke_circle(hover_sx_, hover_sy_, sr, ring, 1.3f);
        } else if (ts.active_tool == SN_TOOL_LASER) {
            SnInkPrefs ip{};
            sn_ink_prefs_get(engine_, &ip);
            if (ip.laser_spotlight) {
                // Teaching Spotlight Mode: pixel-exact circular dim cutout + warm luminous halo!
                constexpr float kSpotR = 88.0f;
                constexpr float kMatteW = 2400.0f;
                r.stroke_circle(hover_sx_, hover_sy_, kSpotR + kMatteW * 0.5f, {0.0f, 0.0f, 0.0f, 0.44f}, kMatteW);
                r.stroke_circle(hover_sx_, hover_sy_, kSpotR + 4.0f, {0.0f, 0.0f, 0.0f, 0.16f}, 8.0f);
                r.stroke_circle(hover_sx_, hover_sy_, kSpotR, {1.0f, 0.94f, 0.90f, 0.70f}, 1.8f);
                r.fill_circle(hover_sx_, hover_sy_, 3.5f, {0.98f, 0.24f, 0.24f, 0.92f});
            } else {
                r.fill_circle(hover_sx_, hover_sy_, 4.5f, {0.98f, 0.20f, 0.20f, 0.88f});
            }
        }
    }

    // 8. Focus Mode subtle top-right pill when hovering near top edge
    if (focus_mode_ && hover_sy_ < 48.0f) {
        const RectF pill{viewport_w_ - 134.0f, 10.0f, 122.0f, 28.0f};
        const bool hov = pill.contains(hover_sx_, hover_sy_);
        r.draw_elevation_shadow(pill, 14.0f, 1, thm.dark);
        r.fill_rounded_rect(pill, 14.0f, hov ? thm.hover_bg : thm.card_bg);
        r.stroke_rounded_rect(pill, 14.0f, thm.card_border, 1.0f);
        r.draw_text(tr(is_vi(), "Focus · Tab", "Tập trung · Tab"), pill, 11.5f, thm.text_primary, true, 1);
    }

    // 9. Solid Apple capsule toast
    if (!toast_text_.empty() && now < toast_until_ms_) {
        const float cx = cl + cw * 0.5f;
        const float pw = std::clamp(static_cast<float>(toast_text_.size()) * 7.4f + 36.0f, 180.0f, 360.0f);
        const RectF pill{cx - pw * 0.5f, viewport_h_ - 48.0f, pw, 32.0f};
        r.draw_elevation_shadow(pill, 16.0f, 2, thm.dark);
        r.fill_rounded_rect(pill, 16.0f, thm.dark ? ColorF::from_rgba8(0x28, 0x2C, 0x36, 255) : ColorF::from_rgba8(0x1D, 0x1D, 0x1F, 255));
        r.stroke_rounded_rect(pill, 16.0f, thm.dark ? thm.card_border : ColorF{1, 1, 1, 0.08f}, 1.0f);
        r.draw_text(toast_text_, pill, 12.0f, {1.0f, 1.0f, 1.0f, 0.98f}, false, 1);
    }

    // 10. Non-intrusive Auto-Update Ready Pill (bottom-right)
    update_pill_rect_ = {};
    update_pill_close_rect_ = {};
    if (!focus_mode_ && !update_banner_dismissed_) {
        const UpdateStatus ust = current_update_status();
        if (ust.state == UpdateState::ReadyToInstall || ust.state == UpdateState::AvailablePortable) {
            const bool vi = is_vi();
            std::string label;
            if (ust.state == UpdateState::ReadyToInstall) {
                label = vi
                    ? ("Khởi động lại · Cập nhật v" + ust.latest_version)
                    : ("Restart to update v" + ust.latest_version);
            } else {
                label = vi
                    ? ("Có bản mới v" + ust.latest_version + " · Tải về")
                    : ("Update v" + ust.latest_version + " · Download");
            }
            const float pw = std::clamp(static_cast<float>(label.size()) * 6.8f + 54.0f, 200.0f, 320.0f);
            const RectF pill{viewport_w_ - pw - 22.0f, viewport_h_ - 48.0f, pw, 34.0f};
            const RectF close_rc{pill.right() - 28.0f, pill.y + 5.0f, 24.0f, 24.0f};
            update_pill_rect_ = pill;
            update_pill_close_rect_ = close_rc;

            const bool hov = pill.contains(hover_sx_, hover_sy_) && !close_rc.contains(hover_sx_, hover_sy_);
            const bool chov = close_rc.contains(hover_sx_, hover_sy_);
            r.draw_elevation_shadow(pill, 17.0f, 2, thm.dark);
            r.fill_rounded_rect(pill, 17.0f, hov ? thm.accent_hover : thm.accent);
            r.draw_text(label, {pill.x + 14.0f, pill.y, pill.w - 42.0f, pill.h}, 11.8f, {1.0f, 1.0f, 1.0f, 1.0f}, true, 0);
            if (chov) {
                r.fill_circle(close_rc.x + 12.0f, close_rc.y + 12.0f, 10.0f, {1.0f, 1.0f, 1.0f, 0.22f});
            }
            r.draw_text("×", close_rc, 14.0f, {1.0f, 1.0f, 1.0f, 0.92f}, true, 1);
        }
    }
}

UpdateStatus SwiftNoteApp::current_update_status() const {
    return host_.get_update_status ? host_.get_update_status() : UpdateStatus{};
}

void SwiftNoteApp::trigger_update_action() {
    const UpdateStatus ust = current_update_status();
    if (ust.state == UpdateState::ReadyToInstall || ust.state == UpdateState::AvailablePortable) {
        if (host_.apply_pending_update && host_.apply_pending_update()) {
            if (host_.request_close_window) {
                host_.request_close_window();
            }
        }
        return;
    }
    if (ust.state != UpdateState::Checking && ust.state != UpdateState::Downloading) {
        update_banner_dismissed_ = false;
        if (host_.check_for_updates) {
            host_.check_for_updates(true);
        }
    }
}

void SwiftNoteApp::render_frame() {
    if (!renderer_ || !engine_) return;

    const uint64_t now = host_.now_ms ? host_.now_ms() : 0;
    tick_animations(now);

    const bool bb = is_blackboard();
    const UiTheme thm = current_ui_theme();

    // ---- PHASE 1: Offscreen GPU Uploads, Dry-Page Cache & Thumbnail Sync (STRICTLY BEFORE begin_frame!) ----
    const bool scrolling_active = is_scrolling_active();
    renderer_->pump_async_pdf_uploads(scrolling_active);

    uint64_t cache_bypass_page_id = 0;
    int32_t sel_pidx = -1;
    if (sn_selection_get_bounds(engine_, &sel_pidx, nullptr, nullptr) && sel_pidx >= 0) {
        SnPageInfo sel_pi{};
        if (sn_doc_get_page_info(engine_, static_cast<size_t>(sel_pidx), &sel_pi)) {
            cache_bypass_page_id = sel_pi.id;
        }
    } else if (text_edit_active_ && text_edit_page_ >= 0) {
        SnPageInfo te_pi{};
        if (sn_doc_get_page_info(engine_, static_cast<size_t>(text_edit_page_), &te_pi)) {
            cache_bypass_page_id = te_pi.id;
        }
    }
    const bool cache_bypass_all = audio_playing_;
    renderer_->set_page_cache_policy(scrolling_active, cache_bypass_page_id, cache_bypass_all);

    const float top_p1 = canvas_top_y();
    const size_t p1_page_count = sn_doc_page_count(engine_);
    if (!is_active_inking() && !cache_bypass_all && p1_page_count > 0) {
        const double vis_top_y = camera_.scroll_y - 80.0 / std::max(0.1, camera_.zoom);
        const double vis_bot_y = camera_.scroll_y + static_cast<double>(std::max(1.0f, viewport_h_ - top_p1) + 80.0f) / std::max(0.1, camera_.zoom);
        const int32_t first_guess = sn_doc_page_index_at_y(engine_, vis_top_y);
        const size_t start_i = static_cast<size_t>(std::max<int32_t>(0, first_guess - 1));
        const float dpi_scale = renderer_->dpi() / 96.0f;
        int baked_pages = 0;
        for (size_t i = start_i; i < p1_page_count; ++i) {
            SnPageInfo pi{};
            if (!sn_doc_get_page_info(engine_, i, &pi)) continue;
            if (pi.offset_y > vis_bot_y) break;
            if (pi.id == cache_bypass_page_id) continue;
            const uint32_t phys_pw = static_cast<uint32_t>(std::round(pi.width * camera_.zoom * static_cast<double>(dpi_scale)));
            if (renderer_->prepare_page_cache(engine_, i, pi, phys_pw, bb)) {
                ++baked_pages;
                if (baked_pages >= 1) {
                    if (host_.request_redraw) host_.request_redraw();
                    break;
                }
            }
        }
    }

    if (!focus_mode_ && sidebar_visual_w_ > 1.0f && !active_drawing_) {
        prepare_sidebar_thumbnails();
    }

    // ---- PHASE 2: Pure Single-Pass Backbuffer Frame (ZERO target switches!) ----
    // Canvas background matches Blackboard when active, or UI Theme canvas backdrop otherwise
    const ColorF canvas_clear = bb ? ColorF::from_rgba8(0x0E, 0x10, 0x14, 255) : thm.canvas_bg;
    if (!renderer_->begin_frame(canvas_clear)) {
        return;
    }

    const float cl = canvas_left();
    const float cw = canvas_width();
    const float top = canvas_top_y();
    const RectF canvas_clip{cl, top, cw, std::max(1.0f, viewport_h_ - top)};
    renderer_->push_clip(canvas_clip);

    const size_t page_count = sn_doc_page_count(engine_);
    if (page_count > 0) {
        const double vis_top_y = camera_.scroll_y - 80.0 / std::max(0.1, camera_.zoom);
        const double vis_bot_y = camera_.scroll_y + static_cast<double>(std::max(1.0f, viewport_h_ - top) + 80.0f) / std::max(0.1, camera_.zoom);
        const int32_t first_guess = sn_doc_page_index_at_y(engine_, vis_top_y);
        const size_t start_i = static_cast<size_t>(std::max<int32_t>(0, first_guess - 1));
        for (size_t i = start_i; i < page_count; ++i) {
            SnPageInfo pi{};
            if (!sn_doc_get_page_info(engine_, i, &pi)) continue;
            if (pi.offset_y > vis_bot_y) break;
            renderer_->draw_page(engine_, i, pi, camera_, cl, cw, top, bb);
        }
    }

    // Live Wet Ink (O(1) incremental GPU ID2D1Ink in EXACT same transform & theme as dry ink!)
    int32_t wet_pidx = -1;
    SnStrokeView wet_view{};
    if (sn_ink_get_wet(engine_, &wet_pidx, &wet_view) && wet_pidx >= 0) {
        SnPageInfo pi{};
        if (sn_doc_get_page_info(engine_, static_cast<size_t>(wet_pidx), &pi)) {
            renderer_->draw_wet_stroke(pi, wet_view, camera_, cl, cw, top, bb);
        }
    }

    render_canvas_overlays(*renderer_);
    render_scrollbar(*renderer_);
    renderer_->pop_clip();

    // Side-by-Side Split-View Right Reference Pane (Ctrl+\ — independent camera + PDF text copy)
    if (split_view_active_) {
        render_split_reference_pane(*renderer_);
    } else {
        split_pane_hits_.clear();
    }

    // Adaptive GPU Page Preview Sidebar
    if (!focus_mode_ && sidebar_visual_w_ > 1.0f) {
        render_sidebar(*renderer_);
    }

    // Apple-Grade Solid Minimalism 3-Cluster Toolbar (Floating Pill OR Pure Top Bar) + Multi-Tab Strip
    if (!focus_mode_) {
        render_toolbar(*renderer_);
        if (has_tab_strip()) {
            render_tab_strip(*renderer_);
        } else {
            tab_strip_hits_.clear();
            tab_strip_rect_ = {};
        }
    }

    // Floating Audio Sync-to-Ink Pill (shown during recording, playback, or when note has audio clips)
    render_audio_pill(*renderer_);

    // Floating In-Document Find Bar (Ctrl+F)
    if (find_bar_open_) {
        render_find_bar(*renderer_);
    }

    // Active Popover / macOS Inset-Grouped Settings Modal / E2EE Security Modal / Unsaved Changes Modal
    if (open_flyout_ == FlyoutKind::UnsavedModal) {
        render_unsaved_modal(*renderer_);
    } else if (open_flyout_ == FlyoutKind::SecurityModal) {
        render_security_modal(*renderer_);
    } else if (open_flyout_ == FlyoutKind::Settings) {
        render_settings_modal(*renderer_);
    } else if (open_flyout_ != FlyoutKind::None) {
        render_flyout(*renderer_);
    }

    // Accessibility keyboard focus ring overlay (F6 toolbar / modal navigation)
    if (keyboard_focus_active_) {
        render_focus_ring(*renderer_);
    }

    renderer_->end_frame(is_active_inking());

    // Surface any PDF page rasterization error explicitly instead of silently showing a blank page.
    const std::string pdf_err = renderer_->take_last_pdf_error();
    if (!pdf_err.empty()) {
        show_toast(
            std::string(tr(is_vi(), "PDF render failed: ", "Hiển thị PDF thất bại: ")) + pdf_err,
            4000
        );
        if (host_.request_redraw) host_.request_redraw();
    }
}

// ============================================================================
// Side-by-Side Split-View (Ctrl+\), PDF Text Extraction & Audio Sync-to-Ink
// ============================================================================

namespace {
enum SplitHitKind : int {
    kSplitPrevPage = 1,
    kSplitNextPage = 2,
    kSplitCopyPdf = 3,
    kSplitClose = 4,
};

enum AudioHitKind : int {
    kAudioRecToggle = 1,
    kAudioPlayToggle = 2,
    kAudioNextClip = 3,
};

std::string format_mm_ss(uint64_t ms) {
    const uint64_t total_sec = ms / 1000ULL;
    const uint64_t mm = total_sec / 60ULL;
    const uint64_t ss = total_sec % 60ULL;
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), "%02llu:%02llu", static_cast<unsigned long long>(mm), static_cast<unsigned long long>(ss));
    return buf;
}
} // namespace

size_t SwiftNoteApp::current_page_for_camera(const Camera& cam) const {
    if (!engine_) return 0;
    const size_t n = sn_doc_page_count(engine_);
    if (n == 0) return 0;
    const double view_mid_y = cam.scroll_y + static_cast<double>(viewport_h_) * 0.30 / std::max(0.1, cam.zoom);
    const int32_t idx = sn_doc_page_index_at_y(engine_, view_mid_y);
    return static_cast<size_t>(std::clamp<int32_t>(idx, 0, static_cast<int32_t>(n) - 1));
}

void SwiftNoteApp::clamp_split_camera() {
    if (!engine_) return;
    const float top = canvas_top_y();
    const double total_h = sn_doc_total_height(engine_);
    const double view_h = static_cast<double>(std::max(100.0f, viewport_h_ - top)) / std::max(0.1, split_camera_.zoom);
    const double top_pad = is_floating_pill() ? 64.0 : 28.0;
    const double min_y = -top_pad / std::max(0.1, split_camera_.zoom);
    const double max_y = std::max(min_y, total_h - view_h * 0.55);
    split_camera_.scroll_y = clamp_d(split_camera_.scroll_y, min_y, max_y);
    split_camera_.scroll_x = clamp_d(split_camera_.scroll_x, -900.0, 900.0);
    split_camera_.zoom = clamp_d(split_camera_.zoom, 0.25, 8.0);
}

void SwiftNoteApp::action_toggle_split_view() {
    split_view_active_ = !split_view_active_;
    split_dragging_divider_ = false;
    split_panning_ = false;
    if (split_view_active_) {
        split_camera_ = camera_;
        SnPageInfo pi{};
        if (engine_ && sn_doc_get_page_info(engine_, current_page_for_camera(camera_), &pi) && pi.width > 10.0) {
            const double fit_z = static_cast<double>(std::max(220.0f, split_right_width() - 48.0f)) / pi.width;
            split_camera_.zoom = clamp_d(fit_z, 0.35, 2.0);
            split_camera_.scroll_x = 0.0;
        }
        clamp_camera();
        clamp_split_camera();
        show_toast(tr(is_vi(), "Split-View on · Drag divider or scroll right pane independently", "Đã bật Chia đôi màn hình · Kéo thanh giữa hoặc cuộn độc lập bên phải"), 2200);
    } else {
        clamp_camera();
        show_toast(tr(is_vi(), "Split-View closed", "Đã tắt Chia đôi màn hình"), 1200);
    }
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::action_copy_pdf_page_text(size_t page_index) {
    if (!engine_) return;
    const size_t needed = sn_pdf_extract_page_text(engine_, page_index, nullptr, 0);
    if (needed == 0) {
        show_toast(tr(is_vi(), "No embedded PDF text on this page", "Trang này không có văn bản PDF nhúng"), 1800);
        return;
    }
    std::string extracted(needed + 1, '\0');
    const size_t written = sn_pdf_extract_page_text(engine_, page_index, extracted.data(), extracted.size());
    extracted.resize(written);
    if (host_.write_clipboard_text && !extracted.empty()) {
        host_.write_clipboard_text(extracted);
        char msg[128]{};
        std::snprintf(
            msg, sizeof(msg),
            tr(is_vi(), "Copied %zu chars from PDF page %zu", "Đã chép %zu ký tự từ trang PDF %zu"),
            written, page_index + 1
        );
        show_toast(msg, 2200);
    }
}

void SwiftNoteApp::render_split_reference_pane(IGpuRenderer& r) {
    split_pane_hits_.clear();
    const bool bb = is_blackboard();
    const UiTheme thm = current_ui_theme();
    const float top = canvas_top_y();
    const float div_x = canvas_left() + canvas_width();
    const float rl = split_right_left();
    const float rw = split_right_width();
    const float pane_h = std::max(1.0f, viewport_h_ - top);

    // 1. Right Reference Pane clipped rendering using independent split_camera_ (O(log N) culled!)
    r.push_clip({rl, top, rw, pane_h});
    const size_t page_count = sn_doc_page_count(engine_);
    if (page_count > 0) {
        const double vis_top_y = split_camera_.scroll_y - 80.0 / std::max(0.1, split_camera_.zoom);
        const double vis_bot_y = split_camera_.scroll_y + static_cast<double>(pane_h + 80.0f) / std::max(0.1, split_camera_.zoom);
        const int32_t first_guess = sn_doc_page_index_at_y(engine_, vis_top_y);
        const size_t start_i = static_cast<size_t>(std::max<int32_t>(0, first_guess - 1));
        for (size_t i = start_i; i < page_count; ++i) {
            SnPageInfo pi{};
            if (!sn_doc_get_page_info(engine_, i, &pi)) continue;
            if (pi.offset_y > vis_bot_y) break;
            r.draw_page(engine_, i, pi, split_camera_, rl, rw, top, bb);
        }
    }

    // 2. Floating Reference Header Pill (Page step + Copy PDF Text + Close Split-View)
    const size_t ref_page = current_page_for_camera(split_camera_);
    const float pill_y = is_floating_pill() ? (top_chrome_clearance() + 8.0f) : (top + 10.0f);
    const float pill_w = std::min(292.0f, rw - 20.0f);
    const float pill_x = rl + (rw - pill_w) * 0.5f;
    const RectF hdr{pill_x, pill_y, pill_w, 30.0f};
    r.draw_elevation_shadow(hdr, 15.0f, 1, thm.dark);
    r.fill_rounded_rect(hdr, 15.0f, thm.bar_bg);
    r.stroke_rounded_rect(hdr, 15.0f, thm.bar_border, 1.0f);

    const RectF prev_rc{hdr.x + 6.0f, hdr.y + 4.0f, 22.0f, 22.0f};
    const RectF next_rc{hdr.x + 30.0f, hdr.y + 4.0f, 22.0f, 22.0f};
    const RectF close_rc{hdr.right() - 26.0f, hdr.y + 4.0f, 22.0f, 22.0f};
    const RectF copy_rc{close_rc.x - 86.0f, hdr.y + 4.0f, 80.0f, 22.0f};

    split_pane_hits_.push_back({prev_rc, kSplitPrevPage, static_cast<int>(ref_page)});
    split_pane_hits_.push_back({next_rc, kSplitNextPage, static_cast<int>(ref_page)});
    split_pane_hits_.push_back({copy_rc, kSplitCopyPdf, static_cast<int>(ref_page)});
    split_pane_hits_.push_back({close_rc, kSplitClose, 0});

    if (prev_rc.contains(hover_sx_, hover_sy_)) r.fill_rounded_rect(prev_rc, 6.0f, thm.hover_bg);
    if (next_rc.contains(hover_sx_, hover_sy_)) r.fill_rounded_rect(next_rc, 6.0f, thm.hover_bg);
    r.draw_text("<", prev_rc, 12.0f, thm.text_primary, true, 1);
    r.draw_text(">", next_rc, 12.0f, thm.text_primary, true, 1);

    char pbuf[48]{};
    std::snprintf(pbuf, sizeof(pbuf), "%s %zu/%zu", tr(is_vi(), "Ref", "Tài liệu"), ref_page + 1, std::max<size_t>(1, page_count));
    r.draw_text(pbuf, {next_rc.right() + 4.0f, hdr.y, std::max(24.0f, copy_rc.x - next_rc.right() - 8.0f), hdr.h}, 11.2f, thm.text_secondary, true, 1);

    r.fill_rounded_rect(copy_rc, 7.0f, copy_rc.contains(hover_sx_, hover_sy_) ? thm.accent : thm.grouped_bg);
    r.draw_text(
        tr(is_vi(), "Copy PDF", "Chép PDF"),
        copy_rc, 10.6f,
        copy_rc.contains(hover_sx_, hover_sy_) ? ColorF{1, 1, 1, 1} : thm.text_primary,
        true, 1
    );

    if (close_rc.contains(hover_sx_, hover_sy_)) r.fill_rounded_rect(close_rc, 6.0f, thm.hover_bg);
    r.draw_text("×", close_rc, 13.0f, thm.text_secondary, true, 1);
    r.pop_clip();

    // 3. Center Draggable Divider + Tactile Grip Handle
    const bool div_hov = split_dragging_divider_ || (hover_sx_ >= div_x - 5.0f && hover_sx_ <= div_x + 11.0f && hover_sy_ >= top);
    r.fill_rect({div_x, top, 6.0f, pane_h}, thm.grouped_bg);
    r.draw_line(div_x, top, div_x, viewport_h_, thm.divider, 1.0f, false);
    r.draw_line(div_x + 6.0f, top, div_x + 6.0f, viewport_h_, thm.divider, 1.0f, false);
    const RectF grip{div_x + 1.5f, top + pane_h * 0.5f - 22.0f, 3.0f, 44.0f};
    r.fill_rounded_rect(grip, 1.5f, div_hov ? thm.accent : thm.text_secondary);
}

bool SwiftNoteApp::handle_split_pane_click(float sx, float sy) {
    for (const auto& h : split_pane_hits_) {
        if (!h.rect.contains(sx, sy)) continue;
        const size_t n = sn_doc_page_count(engine_);
        if (h.kind == kSplitPrevPage && n > 0) {
            const size_t target = (h.arg > 0) ? static_cast<size_t>(h.arg - 1) : 0;
            SnPageInfo pi{};
            if (sn_doc_get_page_info(engine_, target, &pi)) {
                split_camera_.scroll_y = pi.offset_y - 24.0 / std::max(0.1, split_camera_.zoom);
                clamp_split_camera();
            }
            return true;
        }
        if (h.kind == kSplitNextPage && n > 0) {
            const size_t target = std::min<size_t>(n - 1, static_cast<size_t>(h.arg + 1));
            SnPageInfo pi{};
            if (sn_doc_get_page_info(engine_, target, &pi)) {
                split_camera_.scroll_y = pi.offset_y - 24.0 / std::max(0.1, split_camera_.zoom);
                clamp_split_camera();
            }
            return true;
        }
        if (h.kind == kSplitCopyPdf) {
            action_copy_pdf_page_text(static_cast<size_t>(std::max(0, h.arg)));
            return true;
        }
        if (h.kind == kSplitClose) {
            action_toggle_split_view();
            return true;
        }
    }
    return false;
}

void SwiftNoteApp::action_audio_toggle_record() {
    if (!engine_) return;
    const uint64_t now = host_.now_ms ? host_.now_ms() : 0ULL;
    if (!audio_recording_) {
        if (audio_playing_) {
            action_audio_stop_playback();
        }
        if (!host_.audio_start_record || !host_.audio_stop_record) {
            show_toast(tr(is_vi(), "Microphone backend unavailable on this system", "Không tìm thấy thiết bị ghi âm trên hệ thống"), 2200);
            return;
        }
        if (!host_.audio_start_record()) {
            show_toast(tr(is_vi(), "Could not start microphone recording", "Không thể bắt đầu ghi âm micro"), 2200);
            return;
        }
        audio_recording_ = true;
        audio_rec_start_ms_ = now;
        audio_last_sync_tick_ms_ = now;
        sn_audio_set_recording_state(engine_, true, now);
        show_toast(tr(is_vi(), "Recording lecture audio · Strokes auto-synced", "Đang ghi âm bài giảng · Nét mực tự động đồng bộ"), 2200);
    } else {
        uint32_t sr = 16000;
        uint16_t ch = 1;
        std::vector<int16_t> pcm = host_.audio_stop_record(sr, ch);
        audio_recording_ = false;
        sn_audio_set_recording_state(engine_, false, 0);
        if (pcm.empty()) {
            show_toast(tr(is_vi(), "Recording stopped (no audio captured)", "Đã dừng ghi âm (không có tín hiệu)"), 1800);
        } else {
            const size_t next_num = sn_audio_clip_count(engine_) + 1;
            char lbl[64]{};
            std::snprintf(lbl, sizeof(lbl), "%s %zu", tr(is_vi(), "Lecture", "Bài giảng"), next_num);
            const int32_t idx = sn_audio_commit_clip_pcm16(engine_, lbl, sr, ch, pcm.data(), pcm.size(), audio_rec_start_ms_);
            if (idx >= 0) {
                audio_play_clip_idx_ = static_cast<size_t>(idx);
                sync_window_title();
                show_toast(tr(is_vi(), "Audio saved & synced to your strokes (.swnote)", "Đã lưu bản ghi âm & liên kết với nét viết (.swnote)"), 2400);
            }
        }
    }
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::action_audio_stop_playback() {
    if (host_.audio_stop_playback) {
        host_.audio_stop_playback();
    }
    audio_playing_ = false;
    audio_play_duration_ms_ = 0;
    if (engine_) {
        sn_audio_set_playback_highlight(engine_, false, 0, 0);
    }
    if (renderer_) {
        renderer_->invalidate_all_caches();
    }
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::action_audio_toggle_play(size_t clip_index) {
    if (!engine_) return;
    if (audio_playing_) {
        action_audio_stop_playback();
        return;
    }
    if (audio_recording_) {
        action_audio_toggle_record();
    }
    const size_t count = sn_audio_clip_count(engine_);
    if (count == 0) return;
    if (clip_index >= count) clip_index = 0;

    SnAudioClipInfo info{};
    if (!sn_audio_get_clip_info(engine_, clip_index, &info, nullptr, 0)) return;
    const uint8_t* wav_ptr = nullptr;
    size_t wav_len = 0;
    if (!sn_audio_get_clip_wav_bytes(engine_, clip_index, &wav_ptr, &wav_len) || !wav_ptr || wav_len < 44) {
        show_toast(tr(is_vi(), "Audio clip data missing", "Không tìm thấy dữ liệu âm thanh"), 1800);
        return;
    }
    if (!host_.audio_play_wav || !host_.audio_play_wav(wav_ptr, wav_len)) {
        show_toast(tr(is_vi(), "Audio playback unavailable on this system", "Không thể phát âm thanh trên hệ thống này"), 2000);
        return;
    }
    const uint64_t now = host_.now_ms ? host_.now_ms() : 0ULL;
    audio_playing_ = true;
    audio_play_clip_idx_ = clip_index;
    audio_play_start_ms_ = now;
    audio_play_duration_ms_ = info.duration_ms;
    audio_last_sync_tick_ms_ = now;
    sn_audio_set_playback_highlight(engine_, true, clip_index, 0);
    if (renderer_) renderer_->invalidate_all_caches();
    if (host_.request_redraw) host_.request_redraw();
}

void SwiftNoteApp::render_audio_pill(IGpuRenderer& r) {
    audio_pill_hits_.clear();
    if (!engine_) return;
    const size_t clip_count = sn_audio_clip_count(engine_);
    if (!audio_recording_ && !audio_playing_ && clip_count == 0) {
        audio_pill_rect_ = {};
        return;
    }
    if (audio_play_clip_idx_ >= clip_count && clip_count > 0) {
        audio_play_clip_idx_ = clip_count - 1;
    }

    const UiTheme thm = current_ui_theme();
    const uint64_t now = host_.now_ms ? host_.now_ms() : 0ULL;
    const float pw = 256.0f;
    const float ph = 36.0f;
    const float px = viewport_w_ - pw - 24.0f;
    const float py = viewport_h_ - ph - 16.0f;
    audio_pill_rect_ = {px, py, pw, ph};

    r.draw_elevation_shadow(audio_pill_rect_, 18.0f, 2, thm.dark);
    r.fill_rounded_rect(audio_pill_rect_, 18.0f, thm.bar_bg);
    r.stroke_rounded_rect(audio_pill_rect_, 18.0f, audio_recording_ ? thm.danger : thm.bar_border, 1.0f);

    // 1. Record / Stop Record button (left circle)
    const RectF rec_rc{px + 6.0f, py + 5.0f, 26.0f, 26.0f};
    audio_pill_hits_.push_back({rec_rc, kAudioRecToggle, 0});
    r.fill_circle(rec_rc.x + 13.0f, rec_rc.y + 13.0f, 12.0f, audio_recording_ ? thm.danger : thm.grouped_bg);
    if (audio_recording_) {
        r.fill_rounded_rect({rec_rc.x + 8.5f, rec_rc.y + 8.5f, 9.0f, 9.0f}, 2.0f, {1, 1, 1, 1});
        const uint64_t elapsed = (now >= audio_rec_start_ms_) ? (now - audio_rec_start_ms_) : 0ULL;
        const std::string lbl = std::string(tr(is_vi(), "REC ", "GHI ")) + format_mm_ss(elapsed) + "  ·  " + tr(is_vi(), "Syncing Ink", "Đang đồng bộ");
        r.draw_text(lbl, {rec_rc.right() + 8.0f, py, pw - 44.0f, ph}, 11.4f, thm.danger, true, 0);
    } else {
        r.fill_circle(rec_rc.x + 13.0f, rec_rc.y + 13.0f, 5.0f, thm.danger);

        // 2. Play / Stop Playback button
        const RectF play_rc{rec_rc.right() + 6.0f, py + 5.0f, 26.0f, 26.0f};
        audio_pill_hits_.push_back({play_rc, kAudioPlayToggle, static_cast<int>(audio_play_clip_idx_)});
        r.fill_circle(play_rc.x + 13.0f, play_rc.y + 13.0f, 12.0f, audio_playing_ ? thm.accent : thm.grouped_bg);
        r.draw_text(audio_playing_ ? "■" : "▶", play_rc, 11.0f, audio_playing_ ? ColorF{1, 1, 1, 1} : thm.text_primary, true, 1);

        // 3. Progress bar + Duration + Clip Switcher
        SnAudioClipInfo info{};
        sn_audio_get_clip_info(engine_, audio_play_clip_idx_, &info, nullptr, 0);
        const uint64_t pos = audio_playing_
            ? std::min<uint64_t>(info.duration_ms, (now >= audio_play_start_ms_) ? (now - audio_play_start_ms_) : 0ULL)
            : 0ULL;
        const float frac = (info.duration_ms > 0) ? clamp_f(static_cast<float>(pos) / static_cast<float>(info.duration_ms), 0.0f, 1.0f) : 0.0f;

        const float bx = play_rc.right() + 8.0f;
        const float bw = pw - (bx - px) - (clip_count > 1 ? 44.0f : 12.0f);
        const std::string tstr = format_mm_ss(audio_playing_ ? pos : info.duration_ms);
        r.draw_text(tstr, {bx, py + 4.0f, bw, 15.0f}, 10.8f, thm.text_primary, true, 0);
        r.fill_rounded_rect({bx, py + 23.0f, bw, 4.0f}, 2.0f, thm.divider);
        if (frac > 0.005f) {
            r.fill_rounded_rect({bx, py + 23.0f, bw * frac, 4.0f}, 2.0f, thm.accent);
        }

        if (clip_count > 1) {
            const RectF clip_rc{audio_pill_rect_.right() - 38.0f, py + 6.0f, 30.0f, 24.0f};
            audio_pill_hits_.push_back({clip_rc, kAudioNextClip, 0});
            r.fill_rounded_rect(clip_rc, 7.0f, clip_rc.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.grouped_bg);
            char cbuf[16]{};
            std::snprintf(cbuf, sizeof(cbuf), "%zu/%zu", audio_play_clip_idx_ + 1, clip_count);
            r.draw_text(cbuf, clip_rc, 10.2f, thm.text_secondary, true, 1);
        }
    }
}

bool SwiftNoteApp::handle_audio_pill_click(float sx, float sy) {
    for (const auto& h : audio_pill_hits_) {
        if (!h.rect.contains(sx, sy)) continue;
        if (h.kind == kAudioRecToggle) {
            action_audio_toggle_record();
            return true;
        }
        if (h.kind == kAudioPlayToggle) {
            action_audio_toggle_play(audio_play_clip_idx_);
            return true;
        }
        if (h.kind == kAudioNextClip) {
            const size_t n = sn_audio_clip_count(engine_);
            if (n > 1) {
                if (audio_playing_) action_audio_stop_playback();
                audio_play_clip_idx_ = (audio_play_clip_idx_ + 1) % n;
            }
            return true;
        }
    }
    return false;
}

} // namespace swiftnote
