#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "swiftnote/renderer.hpp"
#include "swiftnote/types.hpp"

namespace swiftnote {

enum class FlyoutKind : uint8_t {
    None = 0,
    RecentNotes,
    MainMenu,
    PenConfig,
    InkMode,
    SelectMode,
    EraserConfig,
    ShapePicker,
    PaperConfig,
    Settings,
    Pages,
    SecurityModal,
    UnsavedModal,
};

enum class PendingDocAction : uint8_t {
    None = 0,
    NewNote,
    OpenPath,
    CloseApp,
    CloseTab,
};

enum class SettingsTab : uint8_t {
    Appearance = 0,
    PensInk = 1,
    Shortcuts = 2,
    Canvas = 3,
    VaultSecurity = 4,
    Accessibility = 5,
};

enum class SecurityModalMode : uint8_t {
    EncryptNote = 0,
    UnlockNote = 1,
    ChangePassphrase = 2,
    ShowRecoveryKey = 3,
};

enum class SidebarMode : uint8_t {
    Auto = 0,
    ForceOpen,
    ForceClosed,
};

enum class ImageHandle : uint8_t {
    None = 0,
    Body,
    TopLeft,
    Top,
    TopRight,
    Right,
    BottomRight,
    Bottom,
    BottomLeft,
    Left,
    Rotate,
    CornerRadius,
    Param3D,
    DeleteBtn,
};

struct ToolbarHitItem {
    RectF rect;
    int   action_id = 0;
};

// Single-source-of-truth popover/modal control rect (render & click share exact coordinates!)
struct UiHitTarget {
    RectF rect;
    int   kind = 0;
    int   arg = 0;
};

// Apple-Grade Solid Minimalism Theme Tokens (100% Opaque Solid Surfaces, 0% Glassmorphism)
struct UiTheme {
    bool   dark = false;
    ColorF bar_bg;
    ColorF bar_border;
    ColorF card_bg;
    ColorF card_border;
    ColorF grouped_bg;
    ColorF sidebar_bg;
    ColorF hover_bg;
    ColorF active_tint;
    ColorF accent;
    ColorF accent_hover;
    ColorF text_primary;
    ColorF text_secondary;
    ColorF text_disabled;
    ColorF divider;
    ColorF segment_bg;
    ColorF segment_pill;
    ColorF danger;
    ColorF canvas_bg;
    ColorF logo_bg;
    ColorF logo_fg;
};

[[nodiscard]] UiTheme make_ui_theme(bool dark, bool high_contrast = false) noexcept;

class SwiftNoteApp {
public:
    static constexpr float  kPureTopBarHeight = 42.0f;
    static constexpr float  kFloatingPillTop = 10.0f;
    static constexpr float  kFloatingPillHeight = 38.0f;
    static constexpr float  kFloatingPillRadius = 19.0f;
    static constexpr float  kTabStripHeight = 30.0f;
    static constexpr float  kSidebarFullWidth = 208.0f;
    static constexpr size_t kMaxDocumentTabs = 12;

    explicit SwiftNoteApp(PlatformHost host);
    ~SwiftNoteApp();

    SwiftNoteApp(const SwiftNoteApp&) = delete;
    SwiftNoteApp& operator=(const SwiftNoteApp&) = delete;

    void attach_renderer(IGpuRenderer* renderer);
    [[nodiscard]] SnEngine* engine() noexcept { return engine_; }
    void open_startup_file(const std::string& path) { action_open_file_path(path); }
    void on_resize(float dip_w, float dip_h);

    // High-frequency pointer input (batched for 240Hz+ WM_POINTER pen history).
    void on_pointer_down(const PointerPacket& pkt);
    void on_pointer_move_batch(const PointerPacket* pkts, size_t count);
    void on_pointer_up(const PointerPacket& pkt);
    void on_pointer_cancel(uint32_t pointer_id);
    void on_pen_proximity(bool in_proximity);
    void on_hover_move(float screen_x, float screen_y);

    // Mouse wheel (canvas smooth scroll/zoom OR sidebar kinetic scroll).
    void on_mouse_wheel(float screen_x, float screen_y, float delta_y, bool ctrl, bool shift);

    // Keyboard shortcuts (customizable single-key + standard Ctrl combos + live rebind).
    void on_key_down(uint32_t vk_or_key, bool ctrl, bool shift, bool alt);
    void on_key_up(uint32_t vk_or_key);
    void on_text_char(uint32_t codepoint);
    void on_double_click(float screen_x, float screen_y);
    void on_window_minimized();
    // Returns true if the window may close immediately; false if UnsavedModal was opened.
    [[nodiscard]] bool on_window_close_requested();
    // Handle OS file Drag & Drop (.swnote/.pdf/.xopp open document; .png/.jpg/.bmp/.gif/.webp insert image).
    void on_files_dropped(const std::vector<std::string>& paths, float screen_x, float screen_y);
    [[nodiscard]] bool is_editing_text() const noexcept {
        return text_edit_active_ || ctx_size_editing_ || find_bar_open_ ||
               open_flyout_ == FlyoutKind::RecentNotes ||
               open_flyout_ == FlyoutKind::SecurityModal ||
               open_flyout_ == FlyoutKind::UnsavedModal;
    }
    [[nodiscard]] bool is_unsaved_modal_open() const noexcept {
        return open_flyout_ == FlyoutKind::UnsavedModal;
    }
    [[nodiscard]] bool      has_unsaved_changes() const noexcept;
    [[nodiscard]] size_t    tab_count() const noexcept { return tabs_.size(); }
    [[nodiscard]] size_t    active_tab_index() const noexcept { return active_tab_idx_; }
    [[nodiscard]] SnUiPrefs ui_prefs() const noexcept { return ui_prefs_; }
    [[nodiscard]] bool      is_keyboard_focus_active() const noexcept { return keyboard_focus_active_; }
    void                    set_ui_prefs(SnUiPrefs prefs);
    void                    action_new_tab();
    void                    action_open_in_new_tab(const std::string& path);
    void                    action_switch_tab(size_t index);
    void                    action_close_tab(size_t index);
    void                    action_new_window(const std::string& path = {});
    void                    action_print_document();

    // Frame tick & render (strict 2-phase GPU pipeline).
    void render_frame();
    void tick_animations(uint64_t now_ms);
    void tick_background_tasks();
    void flush_autosave_now(bool wait_for_disk);
    [[nodiscard]] const Camera& camera() const noexcept { return camera_; }
    [[nodiscard]] bool     needs_autosave_tick() const noexcept;
    [[nodiscard]] bool     needs_continuous_animation() const noexcept;
    [[nodiscard]] uint32_t next_idle_wait_ms() const noexcept;
    [[nodiscard]] bool     is_active_inking() const noexcept;
    [[nodiscard]] bool     is_scrolling_active() const noexcept;

private:
    [[nodiscard]] bool    is_floating_pill() const noexcept;
    [[nodiscard]] bool    has_tab_strip() const noexcept { return !focus_mode_ && tabs_.size() > 1; }
    [[nodiscard]] float   tab_strip_h() const noexcept { return has_tab_strip() ? kTabStripHeight : 0.0f; }
    [[nodiscard]] float   top_chrome_clearance() const noexcept;
    [[nodiscard]] float   canvas_top_y() const noexcept;
    [[nodiscard]] UiTheme current_ui_theme() const noexcept;
    [[nodiscard]] bool    is_reduced_motion() const noexcept { return ui_prefs_.reduced_motion; }
    [[nodiscard]] float   ui_font_scale() const noexcept { return std::clamp(ui_prefs_.ui_scale, 1.0f, 1.25f); }
    [[nodiscard]] float   canvas_left() const noexcept { return focus_mode_ ? 0.0f : sidebar_visual_w_; }
    [[nodiscard]] float canvas_width() const noexcept {
        const float full_w = std::max(120.0f, viewport_w_ - canvas_left());
        return split_view_active_ ? std::max(200.0f, full_w * split_ratio_ - 3.0f) : full_w;
    }
    [[nodiscard]] float split_right_left() const noexcept { return canvas_left() + canvas_width() + 6.0f; }
    [[nodiscard]] float split_right_width() const noexcept { return std::max(160.0f, viewport_w_ - split_right_left()); }
    [[nodiscard]] bool  is_blackboard() const noexcept;
    [[nodiscard]] bool  effective_dark_ui() const noexcept;
    [[nodiscard]] bool  is_vi() const noexcept;

    void load_settings();
    void save_settings() const;
    void sync_titlebar_theme() const;
    void open_flyout(FlyoutKind kind);
    void show_toast(std::string text, uint64_t duration_ms = 2000);
    void sync_window_title();
    void clamp_camera(bool allow_top_rubber_band = false);
    void fit_width_initially();
    void reset_pan_history(uint64_t now_ms) noexcept;
    void record_pan_sample(uint64_t now_ms) noexcept;
    void compute_pan_release_velocity(uint64_t now_ms, double& out_vx, double& out_vy) const noexcept;
    void update_sidebar_target();
    bool maybe_auto_append_page(double desired_scroll_y, double velocity_y, uint64_t now_ms);
    bool point_in_toolbar_chrome(float sx, float sy) const noexcept;

    // 3-Cluster Apple Toolbar, Multi-Tab Strip, Focus Ring & Popovers (toolbar.cpp)
    void layout_toolbar();
    void render_toolbar(IGpuRenderer& r);
    void render_tab_strip(IGpuRenderer& r);
    void render_focus_ring(IGpuRenderer& r);
    void render_flyout(IGpuRenderer& r);
    void render_canvas_overlays(IGpuRenderer& r);
    void render_scrollbar(IGpuRenderer& r);

    bool handle_toolbar_click(float sx, float sy, bool right_click);
    bool handle_tab_strip_click(float sx, float sy);
    bool handle_keyboard_focus_key(uint32_t key, bool shift);
    void activate_toolbar_action(int action_id, bool right_click);
    bool handle_flyout_click(float sx, float sy, bool right_click = false);
    bool handle_flyout_drag(float sx, float sy);
    bool handle_scrollbar_down(float sx, float sy);
    bool handle_scrollbar_drag(float sx, float sy);
    void sync_hsv_from_active_slot();
    void apply_hsv_to_active_slot();

    // macOS Inset-Grouped 5-Tab Settings Modal & E2EE Security Modal (settings_modal.cpp)
    void render_settings_modal(IGpuRenderer& r);
    bool handle_settings_modal_click(float sx, float sy);
    bool handle_settings_modal_drag(float sx, float sy);
    bool handle_settings_rebind_key(uint32_t vk);
    void open_security_modal(SecurityModalMode mode, std::string target_path = {});
    void render_security_modal(IGpuRenderer& r);
    bool handle_security_modal_click(float sx, float sy);
    bool handle_security_modal_key(uint32_t vk, bool ctrl);
    void handle_security_modal_char(uint32_t codepoint);
    void submit_security_modal();

    // Apple-Grade Unsaved Changes Confirmation Modal (guards New / Open / Recent / Library / Drop)
    bool guard_unsaved_changes(PendingDocAction action, std::string target_path = {});
    void execute_pending_doc_action();
    void render_unsaved_modal(IGpuRenderer& r);
    bool handle_unsaved_modal_click(float sx, float sy);
    void handle_unsaved_modal_key(uint32_t vk);

    // Notebook Library helpers (Vietnamese accent-insensitive search & pin)
    void refresh_library_cache();
    bool handle_library_key(uint32_t vk, bool ctrl);
    void handle_library_char(uint32_t codepoint);

    // Floating In-Document Find Bar (Ctrl+F — Vietnamese accent-insensitive across TextBoxes & PDFs)
    void open_find_bar();
    void close_find_bar();
    void run_document_search(bool jump_to_first);
    void jump_to_find_hit(int delta);
    void render_find_bar(IGpuRenderer& r);
    bool handle_find_bar_click(float sx, float sy);
    bool handle_find_bar_key(uint32_t vk, bool ctrl, bool shift);
    void handle_find_bar_char(uint32_t codepoint);

    // Adaptive GPU Page Preview Sidebar (sidebar.cpp)
    void prepare_sidebar_thumbnails();
    void render_sidebar(IGpuRenderer& r);
    bool handle_sidebar_down(float sx, float sy);
    bool handle_sidebar_move(float sx, float sy);
    bool handle_sidebar_up(float sx, float sy);
    bool handle_sidebar_wheel(float delta_y);
    void clamp_sidebar_scroll();
    void scroll_to_page_smooth(size_t page_index);
    void scroll_sidebar_to_page(size_t page_index);
    [[nodiscard]] RectF sidebar_card_rect(size_t index) const noexcept;
    [[nodiscard]] RectF sidebar_gap_rect(size_t index) const noexcept;
    [[nodiscard]] RectF sidebar_add_btn_rect() const noexcept;
    bool handle_pages_flyout_key(uint32_t vk);
    void handle_pages_flyout_char(uint32_t codepoint);
    void submit_page_jump_input();

    // PictureLayer / ShapeLayer / TextLayer unified Object Editor (object_editor.cpp)
    bool hit_test_selected_image_adorner(float sx, float sy, ImageHandle& out_handle) const;
    void render_image_adorner(IGpuRenderer& r);
    void render_object_editor_overlays(IGpuRenderer& r);
    void render_contextual_bar(IGpuRenderer& r);
    bool handle_contextual_bar_click(float sx, float sy, bool right_click = false);
    void sync_ctx_hsv_from_color(SnColor c);
    void apply_ctx_text_color(SnColor c, bool push_undo);
    bool handle_ctx_color_drag(float sx, float sy);
    bool handle_object_pointer_down(const PointerPacket& pkt, double cx, double cy);
    bool handle_object_pointer_move(const PointerPacket& pkt, double cx, double cy);
    bool handle_object_pointer_up(const PointerPacket& pkt);
    bool handle_text_edit_key(uint32_t key, bool ctrl, bool shift);
    void begin_text_edit(int32_t page_index, uint64_t text_id, bool place_caret_end);
    void finish_text_edit(bool commit_undo);
    void sync_text_edit_layout();
    void commit_ctx_size_edit();

    // Ruler snapping & interaction.
    bool hit_test_ruler(double cx, double cy, bool& on_rotate_handle) const;
    void snap_to_ruler_if_near(double& cx, double& cy) const;

    // Document & view actions (.swnote, PDF, Xournal++ .xopp, Editable PNG).
    void action_new_note();
    void action_new_note_now();
    bool action_save_swnote(bool save_as);
    void action_save_png(bool save_as);
    void action_save_png_themed(bool save_as, bool blackboard_export);
    void action_save_xopp(bool save_as);
    bool export_pdf_to_path(const std::string& path, bool blackboard_export);
    void action_export_pdf(bool blackboard_export);
    void action_close_tab_now(size_t index);
    void sync_active_tab_from_fields();
    void load_active_tab_into_fields();
    void sync_shared_settings_to_tabs();
    void announce_a11y(std::string_view message) const;
    void action_open_file();
    void action_open_file_path(const std::string& path);
    void action_open_file_path_now(const std::string& path);
    void clear_recovery_draft();
    void sync_autosave_revisions();
    bool insert_image_at_current_view(const ClipboardImageData& img, const char* toast_en, const char* toast_vi);
    void action_import_image_file();
    void action_paste_clipboard_image();
    void action_undo();
    void action_redo();
    void action_add_page();
    void action_insert_page_after(size_t after_index);
    void action_duplicate_page(size_t page_index);
    void action_delete_page(size_t page_index);
    void action_clear_current_page();
    void action_set_paper(uint32_t template_kind, bool apply_all_pages);
    void action_set_paper_spacing(double spacing_px, bool apply_all_pages);
    void refresh_doc_outline();
    void action_toggle_sidebar();
    void action_toggle_blackboard();
    void action_toggle_focus_mode();
    void action_toggle_fullscreen();
    void action_toggle_split_view();
    void action_copy_pdf_page_text(size_t page_index);
    void action_audio_toggle_record();
    void action_audio_toggle_play(size_t clip_index = 0);
    void action_audio_stop_playback();
    void clamp_split_camera();
    void render_split_reference_pane(IGpuRenderer& r);
    bool handle_split_pane_click(float sx, float sy);
    void render_audio_pill(IGpuRenderer& r);
    bool handle_audio_pill_click(float sx, float sy);
    size_t current_page_for_camera(const Camera& cam) const;

    SnEngine*     engine_ = nullptr;
    IGpuRenderer* renderer_ = nullptr;
    PlatformHost  host_;
    Camera        camera_;
    RulerState    ruler_;
    std::string   settings_path_;
    std::string   draft_path_;
    uint64_t      autosave_seen_rev_ = 0;
    uint64_t      autosave_change_ms_ = 0;
    uint64_t      autosave_queued_rev_ = 0;
    uint64_t      autosave_completed_rev_ = 0;
    uint64_t      autosave_failed_rev_ = 0;
    uint64_t      autosave_retry_after_ms_ = 0;
    uint64_t      last_caret_blink_phase_ = 0;

    float viewport_w_ = 1366.0f;
    float viewport_h_ = 820.0f;
    bool  initial_fit_done_ = false;
    bool  focus_mode_ = false;
    bool  paper_apply_all_pages_ = true;

    // 3-Cluster Floating Pill background rects (used in FloatingPill mode)
    RectF pill_left_rect_{};
    RectF pill_center_rect_{};
    RectF pill_right_rect_{};

    // Spring Micro-Animation State (iOS/macOS tactile motion)
    float flyout_anim_ = 1.0f;         // 0 -> 1 spring open entrance
    int   pressed_action_ = 0;         // currently depressed toolbar action
    float press_scale_ = 1.0f;         // 1.0 -> 0.92 tactile press depression
    float settings_tab_anim_ = 0.0f;   // smooth sliding sidebar selection pill
    // Animated iOS switch positions [0..14] + [15]=high_contrast, [16]=reduced_motion
    std::array<float, 17> switch_anim_{0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f};
    // Smooth sliding segmented-control pills [0..5] + [6]=ui_scale_idx, [7]=linux_renderer_pref
    std::array<float, 8> seg_anim_{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};

    // Custom RGBA Color Picker state (inside PenConfig popover)
    bool  color_picker_expanded_ = false;
    float hsv_h_ = 211.0f; // [0..360]
    float hsv_s_ = 1.0f;   // [0..1]
    float hsv_v_ = 1.0f;   // [0..1]
    float hsv_a_ = 1.0f;   // [0..1]
    bool  dragging_sv_box_ = false;
    bool  dragging_hue_bar_ = false;
    bool  dragging_alpha_bar_ = false;
    RectF sv_box_rect_{};
    RectF hue_bar_rect_{};
    RectF alpha_bar_rect_{};

    // Adaptive Sidebar state + kinetic wheel velocity
    SidebarMode sidebar_mode_ = SidebarMode::Auto;
    bool        sidebar_auto_open_ = false;
    float       sidebar_target_w_ = 0.0f;
    float       sidebar_visual_w_ = 0.0f;
    float       sidebar_scroll_y_ = 0.0f;
    float       sidebar_vel_y_ = 0.0f;
    int32_t     sidebar_pressed_idx_ = -1;
    bool        sidebar_dragging_ = false;
    float       sidebar_drag_start_y_ = 0.0f;
    float       sidebar_drag_cur_y_ = 0.0f;
    int32_t     sidebar_drop_target_ = -1;
    bool        sidebar_bg_panning_ = false;
    float       sidebar_pan_last_y_ = 0.0f;
    uint64_t    sidebar_pan_last_ms_ = 0;
    bool        sidebar_dragging_scrollbar_ = false;
    float       sidebar_sb_grab_offset_y_ = 0.0f;
    RectF       sidebar_sb_track_rect_{};
    RectF       sidebar_sb_thumb_rect_{};

    // Direct Go-to-Page input inside Pages popover (1/1357)
    std::string page_jump_input_;
    int32_t     pages_flyout_scroll_ = 0;

    // Fluid Physics: smooth wheel, kinetic scroll, top spring rubber-band & infinite flow
    struct PanSample {
        uint64_t time_ms = 0;
        double   scroll_x = 0.0;
        double   scroll_y = 0.0;
    };
    static constexpr size_t kPanHistoryCap = 16;
    std::array<PanSample, kPanHistoryCap> pan_history_{};
    size_t   pan_history_count_ = 0;
    size_t   pan_history_head_ = 0;
    uint64_t last_tick_ms_ = 0;
    double   scroll_vel_x_ = 0.0;
    double   scroll_vel_y_ = 0.0;
    bool     smooth_scroll_active_ = false;
    double   smooth_scroll_target_y_ = 0.0;
    bool     wheel_smooth_active_ = false;
    double   wheel_target_y_ = 0.0;
    bool     split_wheel_active_ = false;
    double   split_wheel_target_y_ = 0.0;
    bool     auto_appended_this_gesture_ = false;
    uint64_t last_auto_append_ms_ = 0;
    uint64_t last_wheel_ms_ = 0;
    std::string last_window_title_;

    // Hold-to-Shape dwell detector & Apple-blue haptic-feel pulse ring
    bool     dwell_armed_ = false;
    bool     hold_shape_locked_ = false;
    float    dwell_anchor_sx_ = 0.0f;
    float    dwell_anchor_sy_ = 0.0f;
    uint64_t dwell_since_ms_ = 0;
    float    shape_pulse_sx_ = 0.0f;
    float    shape_pulse_sy_ = 0.0f;
    uint64_t shape_pulse_start_ms_ = 0;
    uint64_t shape_pulse_until_ms_ = 0;

    // PictureLayer / ShapeLayer / TextLayer interactive transform & crop state
    ImageHandle active_img_handle_ = ImageHandle::None;
    int32_t     active_img_page_ = -1;
    SnImageView active_img_start_{};
    double      img_drag_start_cx_ = 0.0;
    double      img_drag_start_cy_ = 0.0;
    bool        image_crop_mode_ = false;

    // Unified Select (S) Marquee, Additive Multi-Select, 14-Shape Creator (G) & TextBox Editor (T)
    bool        multi_select_additive_mode_ = false;
    bool        marquee_active_ = false;
    double      marquee_start_cx_ = 0.0;
    double      marquee_start_cy_ = 0.0;
    double      marquee_cur_cx_ = 0.0;
    double      marquee_cur_cy_ = 0.0;

    uint32_t    active_shape_kind_ = SN_SHAPE_CUBE_3D;
    SnColor     shape_stroke_color_{0x18, 0x18, 0x1B, 255};
    SnColor     shape_fill_color_{0, 0, 0, 0};
    float       shape_stroke_width_ = 2.0f;
    uint32_t    shape_pattern_ = SN_PATTERN_SOLID;
    float       shape_opacity_ = 1.0f;

    bool        shape_creating_ = false;
    int32_t     shape_create_page_ = -1;
    double      shape_create_start_px_ = 0.0;
    double      shape_create_start_py_ = 0.0;
    SnShapeView shape_create_preview_{};

    ImageHandle active_obj_handle_ = ImageHandle::None;
    uint32_t    active_obj_kind_ = SN_SEL_NONE;
    int32_t     active_obj_page_ = -1;
    SnShapeView active_shape_start_{};
    SnTextView  active_text_start_{};
    double      obj_drag_start_cx_ = 0.0;
    double      obj_drag_start_cy_ = 0.0;
    double      obj_rotate_start_angle_ = 0.0;

    bool        text_creating_ = false;
    int32_t     text_create_page_ = -1;
    double      text_create_start_px_ = 0.0;
    double      text_create_start_py_ = 0.0;
    double      text_create_cur_px_ = 0.0;
    double      text_create_cur_py_ = 0.0;

    bool                text_edit_active_ = false;
    int32_t             text_edit_page_ = -1;
    uint64_t            text_edit_id_ = 0;
    std::string         text_edit_initial_;
    std::string         text_edit_buf_;
    std::string         text_edit_font_ = "Plus Jakarta Sans";
    size_t              text_edit_caret_ = 0;
    size_t              text_edit_anchor_ = 0;
    RectF               text_edit_caret_local_{6.0f, 6.0f, 1.8f, 20.0f};
    std::vector<RectF>  text_edit_sel_rects_;
    uint64_t            text_caret_reset_ms_ = 0;

    RectF                    ctx_bar_rect_{};
    std::vector<UiHitTarget> ctx_bar_hits_;
    bool                     ctx_font_picker_open_ = false;
    RectF                    ctx_font_picker_rect_{};
    std::vector<UiHitTarget> ctx_font_picker_hits_;
    bool                     ctx_color_picker_open_ = false;
    RectF                    ctx_color_picker_rect_{};
    std::vector<UiHitTarget> ctx_color_picker_hits_;
    float                    ctx_hsv_h_ = 0.0f;
    float                    ctx_hsv_s_ = 0.0f;
    float                    ctx_hsv_v_ = 0.10f;
    float                    ctx_hsv_a_ = 1.0f;
    bool                     ctx_dragging_sv_ = false;
    bool                     ctx_dragging_hue_ = false;
    bool                     ctx_dragging_alpha_ = false;
    RectF                    ctx_sv_rect_{};
    RectF                    ctx_hue_rect_{};
    RectF                    ctx_alpha_rect_{};
    SnColor                  text_default_color_{0x18, 0x18, 0x1B, 255};
    bool                     ctx_size_editing_ = false;
    std::string              ctx_size_buf_;
    bool                     select_mode_is_lasso_ = false;
    SnRect                   group_start_bounds_{};
    double                   group_anchor_px_ = 0.0;
    double                   group_anchor_py_ = 0.0;
    double                   group_cur_angle_rad_ = 0.0;

    // Active interaction state
    bool     pen_in_proximity_ = false;
    bool     shift_held_ = false;
    bool     space_held_ = false;
    bool     panning_ = false;
    bool     dragging_scrollbar_ = false;
    bool     dragging_width_slider_ = false;
    bool     dragging_pressure_slider_ = false;
    bool     dragging_dwell_slider_ = false;
    bool     dragging_gamma_slider_ = false;
    bool     dragging_paper_spacing_slider_ = false;
    bool     active_drawing_ = false;
    bool     active_erasing_ = false;
    bool     active_erasing_whole_ = false;
    bool     active_lasso_ = false;
    bool     active_selection_drag_ = false;
    bool     active_laser_ = false;
    bool     active_spacer_ = false;
    int32_t  spacer_page_idx_ = -1;
    double   spacer_anchor_py_ = 0.0;
    double   spacer_current_py_ = 0.0;
    uint32_t active_pointer_id_ = 0;

    float pan_last_sx_ = 0.0f;
    float pan_last_sy_ = 0.0f;
    float hover_sx_ = -1000.0f;
    float hover_sy_ = -1000.0f;
    int   hovered_action_ = 0;

    // 2-finger touch gesture tracking
    struct TouchTrack {
        uint32_t id = 0;
        float    sx = 0.0f;
        float    sy = 0.0f;
    };
    std::vector<TouchTrack> active_touches_;
    float                   prev_pinch_dist_ = 0.0f;
    Vec2                    prev_pinch_mid_{};

    // Laser trail & status toast
    std::vector<LaserPoint> laser_trail_;
    std::string             current_file_path_;
    std::string             toast_text_;
    uint64_t                toast_until_ms_ = 0;

    // UI & Settings Modal state (single-source hit targets!)
    FlyoutKind                  open_flyout_ = FlyoutKind::None;
    SettingsTab                 settings_tab_ = SettingsTab::Appearance;
    int32_t                     rebinding_shortcut_idx_ = -1;
    std::vector<ToolbarHitItem> toolbar_items_;
    std::vector<UiHitTarget>    popover_hits_;
    RectF                       flyout_rect_{};
    RectF                       width_slider_rect_{};
    RectF                       pressure_slider_rect_{};
    RectF                       dwell_slider_rect_{};
    RectF                       gamma_slider_rect_{};
    RectF                       paper_spacing_slider_rect_{};
    double                      paper_spacing_px_ = 36.0;
    RectF                       scrollbar_track_rect_{};
    RectF                       scrollbar_thumb_rect_{};

    // PDF Outline / Table of Contents inside Sidebar
    struct OutlineRow {
        std::string title;
        size_t      page_index = 0;
        uint8_t     depth = 0;
    };
    bool                    sidebar_show_outline_ = false;
    float                   sidebar_outline_scroll_y_ = 0.0f;
    std::vector<OutlineRow> doc_outline_;

    // Notebook Library & E2EE Security Modal state
    struct LibraryItemView {
        std::string path;
        std::string title;
        uint32_t    kind = SN_LIB_DOC_SWNOTE;
        uint32_t    page_count = 0;
        bool        encrypted = false;
        bool        has_pdf = false;
        bool        pinned = false;
    };
    struct CloudFolderItem {
        uint32_t    provider = SN_CLOUD_LOCAL;
        std::string label;
        std::string path;
    };
    std::string                  library_query_;
    uint32_t                     library_filter_ = SN_LIB_FILTER_ALL;
    int32_t                      library_scroll_idx_ = 0;
    std::vector<LibraryItemView> library_items_;
    std::vector<CloudFolderItem> cloud_folders_;

    SecurityModalMode security_mode_ = SecurityModalMode::EncryptNote;
    std::string       security_target_path_;
    std::string       security_input_a_;
    std::string       security_input_b_;
    int               security_active_field_ = 0;
    bool              security_show_secret_ = false;
    bool              security_use_recovery_ = false;
    std::string       security_recovery_key_;
    std::string       security_error_;

    bool              recovered_unsaved_draft_ = false;
    bool              allow_close_now_ = false;
    PendingDocAction  pending_doc_action_ = PendingDocAction::None;
    std::string       pending_open_path_;

    // In-Document Find Bar (Ctrl+F) state
    struct FindHitRow {
        size_t      page_index = 0;
        uint64_t    entity_id = 0;
        bool        is_pdf = false;
        std::string snippet;
    };
    bool                     find_bar_open_ = false;
    std::string              find_query_;
    std::vector<FindHitRow>  find_hits_;
    int32_t                  find_cur_idx_ = -1;
    RectF                    find_bar_rect_{};
    std::vector<UiHitTarget> find_bar_hits_;

    // Side-by-Side Split-View (Ctrl+\) state — independent Reference/PDF right pane
    bool                     split_view_active_ = false;
    float                    split_ratio_ = 0.52f;
    bool                     split_dragging_divider_ = false;
    bool                     split_panning_ = false;
    float                    split_pan_last_sx_ = 0.0f;
    float                    split_pan_last_sy_ = 0.0f;
    Camera                   split_camera_{};
    std::vector<UiHitTarget> split_pane_hits_;

    // Audio Sync-to-Ink floating pill & session state
    bool                     audio_recording_ = false;
    uint64_t                 audio_rec_start_ms_ = 0;
    bool                     audio_playing_ = false;
    size_t                   audio_play_clip_idx_ = 0;
    uint64_t                 audio_play_start_ms_ = 0;
    uint64_t                 audio_play_duration_ms_ = 0;
    uint64_t                 audio_last_sync_tick_ms_ = 0;
    RectF                    audio_pill_rect_{};
    std::vector<UiHitTarget> audio_pill_hits_;

    // Multi-Tab Document Workspace (hidden when 1 tab, sleek 30px tab strip when 2+ tabs)
    struct DocumentTab {
        uint32_t                tab_id = 0;
        SnEngine*               engine = nullptr;
        Camera                  camera{};
        Camera                  split_camera{};
        bool                    split_view_active = false;
        std::string             file_path;
        bool                    recovered_unsaved_draft = false;
        uint64_t                autosave_seen_rev = 0;
        uint64_t                autosave_change_ms = 0;
        uint64_t                autosave_queued_rev = 0;
        uint64_t                autosave_completed_rev = 0;
        uint64_t                autosave_failed_rev = 0;
        uint64_t                autosave_retry_after_ms = 0;
        std::vector<OutlineRow> doc_outline;
    };
    std::vector<DocumentTab> tabs_;
    size_t                   active_tab_idx_ = 0;
    uint32_t                 next_tab_id_ = 1;
    size_t                   pending_close_tab_idx_ = 0;
    RectF                    tab_strip_rect_{};
    std::vector<UiHitTarget> tab_strip_hits_;

    // Accessibility & Keyboard Focus Navigation state (High Contrast, Reduced Motion, UI Scale, F6 focus ring)
    SnUiPrefs                ui_prefs_{false, false, 1.0f, SN_LINUX_RENDERER_AUTO};
    bool                     keyboard_focus_active_ = false;
    int32_t                  focused_toolbar_idx_ = -1;
    int32_t                  focused_flyout_idx_ = -1;

    // Pre-allocated scratch buffer for zero-alloc batched FFI input
    std::vector<SnInputSample> input_scratch_;

    // Auto-Updater UI banner state
    bool                     update_banner_dismissed_ = false;
    RectF                    update_pill_rect_{};
    RectF                    update_pill_close_rect_{};
    [[nodiscard]] UpdateStatus current_update_status() const;
    void                       trigger_update_action();
};

} // namespace swiftnote
