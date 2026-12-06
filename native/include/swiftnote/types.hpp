#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "swiftnote_ffi.h"

namespace swiftnote {

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct RectF {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    [[nodiscard]] bool contains(float px, float py) const noexcept {
        return px >= x && px <= (x + w) && py >= y && py <= (y + h);
    }

    [[nodiscard]] float right() const noexcept { return x + w; }
    [[nodiscard]] float bottom() const noexcept { return y + h; }
};

struct ColorF {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;

    static constexpr ColorF from_rgba8(uint8_t r8, uint8_t g8, uint8_t b8, uint8_t a8 = 255) noexcept {
        return {
            static_cast<float>(r8) / 255.0f,
            static_cast<float>(g8) / 255.0f,
            static_cast<float>(b8) / 255.0f,
            static_cast<float>(a8) / 255.0f,
        };
    }

    static constexpr ColorF from_sn(SnColor c) noexcept {
        return from_rgba8(c.r, c.g, c.b, c.a);
    }
};

enum class PointerDevice : uint8_t {
    Mouse = 0,
    Pen = 1,
    Touch = 2,
};

struct PointerPacket {
    float         screen_x = 0.0f; // DIPs relative to client top-left
    float         screen_y = 0.0f;
    float         pressure = 0.5f; // [0.0, 1.0]
    float         tilt_x = 0.0f;   // [-1.0, 1.0]
    float         tilt_y = 0.0f;   // [-1.0, 1.0]
    uint64_t      timestamp_ms = 0;
    uint32_t      pointer_id = 0;
    PointerDevice device = PointerDevice::Mouse;
    bool          eraser_tip = false;
    bool          barrel_pressed = false;
    bool          left_button = true;
    bool          right_button = false;
    bool          middle_button = false;
};

struct Camera {
    double scroll_x = 0.0; // Always 0.0 (centered!) whenever page fits horizontally
    double scroll_y = 0.0;
    double zoom = 1.0;

    static constexpr double kMinZoom = 0.25;
    static constexpr double kMaxZoom = 8.0;

    [[nodiscard]] Vec2 canvas_to_screen(
        double cx,
        double cy,
        float canvas_left,
        float canvas_w,
        float toolbar_h
    ) const noexcept {
        const float sx = static_cast<float>(
            (cx - scroll_x) * zoom + static_cast<double>(canvas_left) + static_cast<double>(canvas_w) * 0.5
        );
        const float sy = static_cast<float>((cy - scroll_y) * zoom + static_cast<double>(toolbar_h));
        return {sx, sy};
    }

    void screen_to_canvas(
        float sx,
        float sy,
        float canvas_left,
        float canvas_w,
        float toolbar_h,
        double& cx,
        double& cy
    ) const noexcept {
        cx = (static_cast<double>(sx) - static_cast<double>(canvas_left) - static_cast<double>(canvas_w) * 0.5) / zoom
             + scroll_x;
        cy = (static_cast<double>(sy) - static_cast<double>(toolbar_h)) / zoom + scroll_y;
    }

    void zoom_at(
        double factor,
        float screen_x,
        float screen_y,
        float canvas_left,
        float canvas_w,
        float toolbar_h
    ) noexcept {
        double anchor_x = 0.0;
        double anchor_y = 0.0;
        screen_to_canvas(screen_x, screen_y, canvas_left, canvas_w, toolbar_h, anchor_x, anchor_y);
        zoom = zoom * factor;
        if (zoom < kMinZoom) zoom = kMinZoom;
        if (zoom > kMaxZoom) zoom = kMaxZoom;
        scroll_x = anchor_x
                   - (static_cast<double>(screen_x) - static_cast<double>(canvas_left) - static_cast<double>(canvas_w) * 0.5)
                         / zoom;
        scroll_y = anchor_y - (static_cast<double>(screen_y) - static_cast<double>(toolbar_h)) / zoom;
    }
};

struct RulerState {
    bool   visible = false;
    double center_x = 0.0;
    double center_y = 320.0;
    double angle_rad = 0.0;
    double length = 620.0;
    double width = 58.0;
    bool   dragging = false;
    bool   rotating = false;
    double drag_offset_x = 0.0;
    double drag_offset_y = 0.0;
};

struct LaserPoint {
    double   canvas_x = 0.0;
    double   canvas_y = 0.0;
    uint64_t timestamp_ms = 0;
};

enum class ToolbarIcon : uint8_t {
    Menu = 0,
    ChevronDown,
    Sidebar,
    Save,
    Undo,
    Redo,
    Paste,
    Blackboard,
    Paper,
    AddPage,
    Settings,
    PenNib,
    InkModeFreehand,
    InkModeLine,
    InkModeShape,
    Eraser,
    Ruler,
    Lasso,
    LaserEye,
    Select,
    Shapes,
    Text,
    Crop,
    Duplicate,
    Trash,
    Plus,
    Close,
    Check,
    Color,
    Keyboard,
    Canvas,
};

struct ClipboardImageData {
    bool                 is_png = false;
    uint32_t             width = 0;
    uint32_t             height = 0;
    std::vector<uint8_t> bytes;
};

struct PdfPageMeta {
    double width_pt = 595.28;
    double height_pt = 841.89;
};

struct PdfProbeResult {
    std::vector<PdfPageMeta> pages;
    std::vector<uint8_t>     pdf_bytes;
    std::string              error;
};

struct RenderedPdfPage {
    double               width_pt = 595.28;
    double               height_pt = 841.89;
    std::vector<uint8_t> png_bytes;
};

struct PdfRenderBatchResult {
    std::vector<RenderedPdfPage> pages;
    std::string                  error;
};

enum class SaveFileKind : uint8_t {
    Swnote = 0,
    Pdf = 1,
    Xopp = 2,
    Png = 3,
};

enum class UpdateState : uint8_t {
    Idle = 0,
    Checking,
    UpToDate,
    Downloading,
    ReadyToInstall,
    AvailablePortable,
    Error,
};

struct UpdateStatus {
    UpdateState state = UpdateState::Idle;
    std::string latest_version;
    std::string release_url;
    std::string error_message;
    float       download_progress = 0.0f;
    bool        is_installed_build = false;
    bool        user_initiated = false;
};

struct PlatformHost {
    std::function<std::string(const std::string& default_name, SaveFileKind kind)> show_save_file_dialog;
    std::function<std::string()>                                                   show_open_file_dialog;
    std::function<std::string()>                                                   show_open_image_dialog;
    std::function<std::string()>                                                   show_pick_folder_dialog;
    std::function<PdfProbeResult(const std::string& pdf_path)>                     probe_pdf_file;
    std::function<PdfRenderBatchResult(const std::string& pdf_path)>               render_pdf_file;
    std::function<bool(
        const std::string& sha256,
        const uint8_t* pdf_bytes,
        size_t pdf_len,
        uint32_t page_index,
        uint32_t target_w,
        uint32_t& out_w,
        uint32_t& out_h,
        std::vector<uint8_t>& out_rgba
    )>                                                                             rasterize_pdf_page_rgba;
    std::function<bool(const std::string& path_utf8)>                              file_exists;
    std::function<bool(const std::string& path_utf8)>                              remove_file;
    std::function<ClipboardImageData(const std::string& path_utf8)>                load_image_file;
    std::function<ClipboardImageData()>                                            read_clipboard_image;
    std::function<std::string()>                                                   read_clipboard_text;
    std::function<void(const std::string& utf8)>                                   write_clipboard_text;
    std::function<void(float dip_x, float dip_y, float dip_h)>                     set_ime_caret_rect;
    std::function<std::string()>                                                   get_settings_path;
    std::function<std::string()>                                                   get_draft_path;
    std::function<bool()>                                                          is_system_dark_mode;
    std::function<void(bool dark_titlebar)>                                        set_titlebar_dark;
    std::function<void()>                                                          toggle_fullscreen;
    std::function<void(const std::string& title)>                                  set_window_title;
    std::function<void()>                                                          request_close_window;
    std::function<void()>                                                          request_redraw;
    std::function<uint64_t()>                                                      now_ms;
    std::function<void(int level, const char* subsystem, const std::string& msg)>  log_event;

    // Optional native Audio Sync-to-Ink backend (Win32 winmm / Linux PipeWire-PulseAudio)
    std::function<bool()>                                                          audio_start_record;
    std::function<std::vector<int16_t>(uint32_t& sample_rate, uint16_t& channels)> audio_stop_record;
    std::function<bool(const uint8_t* wav_bytes, size_t wav_len)>                  audio_play_wav;
    std::function<void()>                                                          audio_stop_playback;

    // Optional native Multi-Window, Direct OS Printing (Ctrl+P) & OS Accessibility hooks
    std::function<bool(const std::string& file_path_utf8)>                         open_new_window;
    std::function<bool(const std::string& pdf_path, const std::string& job_title)> print_pdf_file;
    std::function<void(const std::string& message_utf8)>                           announce_a11y;
    std::function<bool()>                                                          is_system_reduced_motion;
    std::function<bool()>                                                          is_system_high_contrast;

    // Optional native Background Auto-Updater (WinHTTP + SHA-256 + Silent NSIS Relaunch)
    std::function<void(bool user_initiated)>                                       check_for_updates;
    std::function<UpdateStatus()>                                                  get_update_status;
    std::function<bool()>                                                          apply_pending_update;
};

} // namespace swiftnote
