#pragma once

#include <cstdint>
#include <string_view>

#include "swiftnote/types.hpp"

namespace swiftnote {

// Cross-platform hardware-accelerated 2-phase GPU renderer interface.
// Phase 1 (BEFORE begin_frame): offscreen thumbnail sync (zero mid-frame target switches!).
// Phase 2 (begin_frame .. end_frame): single pure GPU backbuffer pass with cached ID2D1Ink & PictureLayer.
class IGpuRenderer {
public:
    virtual ~IGpuRenderer() = default;

    virtual bool  resize(uint32_t physical_w, uint32_t physical_h, float dpi) = 0;
    virtual float dpi() const noexcept = 0;
    virtual float dip_width() const noexcept = 0;
    virtual float dip_height() const noexcept = 0;

    // Cache invalidation & diagnostics
    virtual void        invalidate_all_caches() = 0;
    virtual void        invalidate_page_strokes(uint64_t page_id) = 0;
    virtual void        invalidate_page_thumbnails() = 0;
    virtual void        reset_wet_ink() = 0;
    virtual std::string take_last_pdf_error() { return {}; }

    // Phase 1 (MUST be called BEFORE begin_frame): uploads ready async PDF bitmaps, bakes heavy page caches & updates thumbnails.
    virtual void     pump_async_pdf_uploads(bool scrolling_active = false) { (void)scrolling_active; }
    virtual bool     has_pending_pdf_uploads() const noexcept { return false; }
    // Remaining ms until a deferred post-zoom/pan HD PDF crop should fire (0xFFFFFFFFu = idle, 0% CPU).
    virtual uint32_t pending_pdf_settle_ms() const noexcept { return 0xFFFFFFFFu; }
    virtual void     set_page_cache_policy(bool scrolling_active, uint64_t bypass_page_id, bool bypass_all) {
        (void)scrolling_active;
        (void)bypass_page_id;
        (void)bypass_all;
    }
    virtual bool     prepare_page_cache(
        SnEngine* engine,
        size_t page_index,
        const SnPageInfo& page_info,
        uint32_t phys_page_w,
        bool blackboard
    ) {
        (void)engine;
        (void)page_index;
        (void)page_info;
        (void)phys_page_w;
        (void)blackboard;
        return false;
    }
    virtual bool prepare_page_thumbnail(
        SnEngine* engine,
        size_t page_index,
        const SnPageInfo& page_info,
        bool blackboard
    ) = 0;

    // Phase 2: Pure single-pass backbuffer frame (low_latency=true skips VSync wait during active inking!).
    virtual bool begin_frame(ColorF clear_color) = 0;
    virtual void end_frame(bool low_latency) = 0;

    // Direct vector GPU page rendering (Paper + PictureLayer + cached ID2D1Ink strokes).
    virtual void draw_page(
        SnEngine* engine,
        size_t page_index,
        const SnPageInfo& page_info,
        const Camera& camera,
        float canvas_left,
        float canvas_w,
        float toolbar_h,
        bool blackboard
    ) = 0;

    // O(1) incremental live wet GPU ID2D1Ink / patterned stroke in exact same transform space as dry ink.
    virtual void draw_wet_stroke(
        const SnPageInfo& page_info,
        const SnStrokeView& stroke,
        const Camera& camera,
        float canvas_left,
        float canvas_w,
        float toolbar_h,
        bool blackboard
    ) = 0;

    // Live parametric vector shape preview during Shape (G) tool drag (supports all 14 shapes + 3D dashed edges).
    virtual void draw_shape_preview(
        const SnPageInfo& page_info,
        const SnShapeView& shape,
        const Camera& camera,
        float canvas_left,
        float canvas_w,
        float toolbar_h,
        bool blackboard
    ) = 0;

    // Crisp vector icon preview of any of the 14 ShapeKinds inside ShapePicker popover.
    virtual void draw_shape_glyph(uint32_t shape_kind, RectF bounds, ColorF color) = 0;

    // DirectWrite UTF-8 TextBox layout measurement, caret placement, and hit-testing.
    virtual bool measure_text_caret(
        const SnTextView& tv,
        std::string_view utf8_text,
        std::string_view font_family,
        size_t caret_utf8,
        size_t sel_anchor_utf8,
        RectF& out_caret_local,
        float& out_content_h,
        std::vector<RectF>* out_sel_rects
    ) = 0;

    virtual size_t hit_test_text_caret(
        const SnTextView& tv,
        std::string_view utf8_text,
        std::string_view font_family,
        float local_x,
        float local_y
    ) = 0;

    virtual void draw_text_editing_overlay(
        const SnPageInfo& page_info,
        const SnTextView& tv,
        const RectF& caret_local,
        const std::vector<RectF>& sel_rects_local,
        bool show_caret,
        const Camera& camera,
        float canvas_left,
        float canvas_w,
        float toolbar_h
    ) = 0;

    // Draw GPU-cached miniature page thumbnail in Sidebar.
    virtual void draw_page_thumbnail(uint64_t page_id, RectF dest_rect) = 0;

    // 2D UI & Overlay primitives (Apple-grade Solid Minimalism, Fluent SVG icons, optical shadows).
    virtual void push_clip(RectF rect) = 0;
    virtual void pop_clip() = 0;
    virtual void fill_rect(RectF rect, ColorF color) = 0;
    virtual void fill_rounded_rect(RectF rect, float radius, ColorF color) = 0;
    virtual void stroke_rounded_rect(RectF rect, float radius, ColorF color, float thickness) = 0;
    virtual void draw_elevation_shadow(RectF rect, float radius, int level, bool dark_ui) = 0;
    virtual void fill_circle(float cx, float cy, float radius, ColorF color) = 0;
    virtual void stroke_circle(float cx, float cy, float radius, ColorF color, float thickness) = 0;
    virtual void draw_line(float x1, float y1, float x2, float y2, ColorF color, float thickness, bool dashed = false) = 0;
    virtual void draw_polyline(const Vec2* pts, size_t count, ColorF color, float thickness, bool closed = false, bool dashed = false) = 0;
    virtual void draw_icon(ToolbarIcon icon, RectF bounds, ColorF color, bool active) = 0;
    virtual void draw_brand_logo(RectF bounds, ColorF color) = 0;
    virtual void draw_toggle_switch(RectF bounds, float progress, bool dark_ui) = 0;
    virtual void draw_sv_gradient(RectF rect, float hue_deg) = 0;
    virtual void draw_hue_bar(RectF rect) = 0;
    virtual void draw_alpha_bar(RectF rect, ColorF base_rgb) = 0;
    virtual void draw_text(
        std::string_view utf8_text,
        RectF bounds,
        float font_size,
        ColorF color,
        bool bold = false,
        int h_align = 0
    ) = 0;
    virtual void draw_text_styled(
        std::string_view utf8_text,
        std::string_view font_family,
        RectF bounds,
        float font_size,
        ColorF color,
        bool bold = false,
        int h_align = 0
    ) = 0;
    virtual void draw_ruler(
        const RulerState& ruler,
        const Camera& camera,
        float canvas_left,
        float canvas_w,
        float toolbar_h,
        bool blackboard
    ) = 0;
};

} // namespace swiftnote
