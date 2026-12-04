#pragma once

#include <cairo.h>
#include <pango/pangocairo.h>

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "swiftnote/renderer.hpp"
#include "platform/linux/linux_pdf.hpp"

namespace swiftnote {

class LinuxRenderer final : public IGpuRenderer {
public:
    explicit LinuxRenderer(std::function<void()> on_async_ready = nullptr);
    ~LinuxRenderer() override;

    LinuxRenderer(const LinuxRenderer&) = delete;
    LinuxRenderer& operator=(const LinuxRenderer&) = delete;

    // Called by GTK4 GtkDrawingArea draw callback immediately before SwiftNoteApp::render_frame().
    void set_frame_cairo(cairo_t* cr, float dip_w, float dip_h, float dpi) noexcept;

    bool  resize(uint32_t physical_w, uint32_t physical_h, float dpi) override;
    float dpi() const noexcept override { return dpi_; }
    float dip_width() const noexcept override { return dip_w_; }
    float dip_height() const noexcept override { return dip_h_; }

    void        invalidate_all_caches() override;
    void        invalidate_page_strokes(uint64_t page_id) override;
    void        invalidate_page_thumbnails() override;
    void        reset_wet_ink() override;
    std::string take_last_pdf_error() override;

    void     pump_async_pdf_uploads() override;
    uint32_t pending_pdf_settle_ms() const noexcept override;
    bool prepare_page_thumbnail(
        SnEngine* engine,
        size_t page_index,
        const SnPageInfo& page_info,
        bool blackboard
    ) override;

    bool begin_frame(ColorF clear_color) override;
    void end_frame(bool low_latency) override;

    void draw_page(
        SnEngine* engine,
        size_t page_index,
        const SnPageInfo& page_info,
        const Camera& camera,
        float canvas_left,
        float canvas_w,
        float toolbar_h,
        bool blackboard
    ) override;

    void draw_wet_stroke(
        const SnPageInfo& page_info,
        const SnStrokeView& stroke,
        const Camera& camera,
        float canvas_left,
        float canvas_w,
        float toolbar_h,
        bool blackboard
    ) override;

    void draw_shape_preview(
        const SnPageInfo& page_info,
        const SnShapeView& shape,
        const Camera& camera,
        float canvas_left,
        float canvas_w,
        float toolbar_h,
        bool blackboard
    ) override;

    void draw_shape_glyph(uint32_t shape_kind, RectF bounds, ColorF color) override;

    bool measure_text_caret(
        const SnTextView& tv,
        std::string_view utf8_text,
        std::string_view font_family,
        size_t caret_utf8,
        size_t sel_anchor_utf8,
        RectF& out_caret_local,
        float& out_content_h,
        std::vector<RectF>* out_sel_rects
    ) override;

    size_t hit_test_text_caret(
        const SnTextView& tv,
        std::string_view utf8_text,
        std::string_view font_family,
        float local_x,
        float local_y
    ) override;

    void draw_text_editing_overlay(
        const SnPageInfo& page_info,
        const SnTextView& tv,
        const RectF& caret_local,
        const std::vector<RectF>& sel_rects_local,
        bool show_caret,
        const Camera& camera,
        float canvas_left,
        float canvas_w,
        float toolbar_h
    ) override;

    void draw_page_thumbnail(uint64_t page_id, RectF dest_rect) override;

    void push_clip(RectF rect) override;
    void pop_clip() override;
    void fill_rect(RectF rect, ColorF color) override;
    void fill_rounded_rect(RectF rect, float radius, ColorF color) override;
    void stroke_rounded_rect(RectF rect, float radius, ColorF color, float thickness) override;
    void draw_elevation_shadow(RectF rect, float radius, int level, bool dark_ui) override;
    void fill_circle(float cx, float cy, float radius, ColorF color) override;
    void stroke_circle(float cx, float cy, float radius, ColorF color, float thickness) override;
    void draw_line(float x1, float y1, float x2, float y2, ColorF color, float thickness, bool dashed = false) override;
    void draw_polyline(const Vec2* pts, size_t count, ColorF color, float thickness, bool closed = false, bool dashed = false) override;
    void draw_icon(ToolbarIcon icon, RectF bounds, ColorF color, bool active) override;
    void draw_brand_logo(RectF bounds, ColorF color) override;
    void draw_toggle_switch(RectF bounds, float progress, bool dark_ui) override;
    void draw_sv_gradient(RectF rect, float hue_deg) override;
    void draw_hue_bar(RectF rect) override;
    void draw_alpha_bar(RectF rect, ColorF base_rgb) override;
    void draw_text(
        std::string_view utf8_text,
        RectF bounds,
        float font_size,
        ColorF color,
        bool bold = false,
        int h_align = 0
    ) override;
    void draw_text_styled(
        std::string_view utf8_text,
        std::string_view font_family,
        RectF bounds,
        float font_size,
        ColorF color,
        bool bold = false,
        int h_align = 0
    ) override;
    void draw_ruler(
        const RulerState& ruler,
        const Camera& camera,
        float canvas_left,
        float canvas_w,
        float toolbar_h,
        bool blackboard
    ) override;

private:
    struct SurfaceHolder {
        cairo_surface_t* surf = nullptr;
        uint32_t         w = 0;
        uint32_t         h = 0;
        uint64_t         gen = 0;
        bool             blackboard = false;

        ~SurfaceHolder() {
            if (surf) cairo_surface_destroy(surf);
        }
        SurfaceHolder() = default;
        SurfaceHolder(const SurfaceHolder&) = delete;
        SurfaceHolder& operator=(const SurfaceHolder&) = delete;
        SurfaceHolder(SurfaceHolder&& o) noexcept
            : surf(o.surf), w(o.w), h(o.h), gen(o.gen), blackboard(o.blackboard) {
            o.surf = nullptr;
        }
        SurfaceHolder& operator=(SurfaceHolder&& o) noexcept {
            if (this != &o) {
                if (surf) cairo_surface_destroy(surf);
                surf = o.surf;
                w = o.w;
                h = o.h;
                gen = o.gen;
                blackboard = o.blackboard;
                o.surf = nullptr;
            }
            return *this;
        }
    };

    void register_bundled_fonts();
    void draw_page_content_to(
        cairo_t* cr,
        SnEngine* engine,
        size_t page_index,
        const SnPageInfo& pi,
        SnRect clip_page_rect,
        uint32_t phys_page_w,
        bool blackboard,
        bool thumb_mode,
        bool camera_settling = false,
        uint64_t settle_until_ms = 0
    );
    void draw_paper_template(cairo_t* cr, const SnPageInfo& pi, bool blackboard);
    void draw_stroke_on(cairo_t* cr, const SnStrokeView& view, bool blackboard);
    void draw_shape_on(cairo_t* cr, SnEngine* engine, size_t page_index, const SnShapeView& sh, bool blackboard);
    void draw_text_entity_on(cairo_t* cr, SnEngine* engine, size_t page_index, const SnTextView& tv, bool blackboard);
    cairo_surface_t* get_or_upload_image(SnEngine* engine, size_t page_index, uint64_t image_id);
    cairo_surface_t* get_or_request_pdf_surface(SnEngine* engine, const std::string& sha, uint32_t pdf_page_idx, uint32_t target_w, bool blackboard);
    void draw_svg_path(cairo_t* cr, const char* path_str, float view_box, RectF bounds, ColorF color);
    PangoLayout* create_text_layout(cairo_t* cr, const SnTextView& tv, std::string_view utf8_text, std::string_view font_family);

    cairo_t*              cr_ = nullptr;
    cairo_surface_t*      measure_surf_ = nullptr;
    cairo_t*              measure_cr_ = nullptr;
    float                 dip_w_ = 1280.0f;
    float                 dip_h_ = 800.0f;
    float                 dpi_ = 96.0f;
    std::function<void()> on_async_ready_;
    std::string           last_pdf_error_;

    struct SvgCmd {
        enum class Op : uint8_t { MoveTo, LineTo, CurveTo, Close };
        Op     op = Op::MoveTo;
        double a = 0.0, b = 0.0, c = 0.0, d = 0.0, e = 0.0, f = 0.0;
    };

    struct DryPageEntry {
        SurfaceHolder         holder;
        uint64_t              page_id = 0;
        double                page_x = 0.0;
        double                page_y = 0.0;
        double                page_w = 0.0;
        double                page_h = 0.0;
        double                zoom = 0.0;
        double                dpi_scale = 1.0;
        uint64_t              last_used = 0;
        bool                  dirty = false;
        uint32_t              template_kind = 0;
        double                template_spacing = 0.0;
        uint32_t              bg_rgba = 0;
        size_t                shape_count = 0;
        size_t                text_count = 0;
        size_t                image_count = 0;
        bool                  has_selected = false;
        std::vector<uint64_t> rendered_stroke_ids;
    };

    struct WetInkCache {
        SurfaceHolder holder;
        uint64_t      page_id = 0;
        uint64_t      stroke_id = 0;
        size_t        points_drawn = 0;
        double        tl_x = 0.0;
        double        tl_y = 0.0;
        double        zoom = 0.0;
        double        dpi_scale = 1.0;
        bool          blackboard = false;
        bool          has_dirty_rect = false;
        double        dirty_min_x = 0.0;
        double        dirty_min_y = 0.0;
        double        dirty_max_x = 0.0;
        double        dirty_max_y = 0.0;
    };

    struct TextCacheEntry {
        SurfaceHolder holder;
        uint64_t      last_used = 0;
    };

    struct RibbonSample {
        double x = 0.0;
        double y = 0.0;
        double r = 0.0;
    };

    void draw_stroke_segment_range(
        cairo_t* cr,
        const SnStrokeView& view,
        size_t seg_start,
        size_t seg_end,
        bool blackboard
    );

    struct PdfDetailEntry {
        std::string   key;
        LinuxPdfCrop  crop{};
        uint32_t      effective_page_w = 0;
        size_t        bytes = 0;
        SurfaceHolder light;
        SurfaceHolder dark;
        uint64_t      last_used = 0;
    };

    struct PaneMotionState {
        const Camera* camera_ptr = nullptr;
        double        zoom = 0.0;
        double        scroll_x = 0.0;
        double        scroll_y = 0.0;
        uint64_t      settle_until_ms = 0;
        bool          initialized = false;
    };

    std::unordered_map<const char*, std::vector<SvgCmd>> svg_path_cache_;
    std::unordered_map<uint64_t, SurfaceHolder>          thumb_cache_;
    std::unordered_map<uint64_t, SurfaceHolder>          image_cache_;
    std::unordered_map<std::string, SurfaceHolder>       pdf_surface_cache_;
    std::unordered_map<std::string, SurfaceHolder>       pdf_dark_cache_;
    size_t                                               pdf_base_bytes_ = 0;
    std::vector<PdfDetailEntry>                          pdf_detail_cache_;
    size_t                                               pdf_detail_bytes_ = 0;
    PaneMotionState                                      pane_motion_[2]{};
    bool                                                 has_deferred_pdf_detail_ = false;
    uint64_t                                             nearest_pdf_settle_until_ms_ = UINT64_MAX;
    std::unordered_map<uint64_t, DryPageEntry>           dry_page_cache_;
    std::unordered_map<std::string, TextCacheEntry>      ui_text_cache_;
    WetInkCache                                          wet_cache_;
    uint64_t                                             dry_lru_clock_ = 0;
    uint64_t                                             text_lru_clock_ = 0;

    // Reusable scratch buffers for zero-alloc variable-width Catmull-Rom ribbon tessellation.
    std::vector<RibbonSample> ribbon_samples_;
    std::vector<Vec2>         ribbon_left_;
    std::vector<Vec2>         ribbon_right_;
};

} // namespace swiftnote
