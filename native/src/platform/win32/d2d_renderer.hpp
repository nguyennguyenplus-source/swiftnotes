#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <d3d11_1.h>
#include <d2d1_3.h>
#include <dwrite_3.h>
#include <dxgi1_5.h>
#include <wrl/client.h>

#include <deque>
#include <unordered_map>

#include "swiftnote/renderer.hpp"
#include "win32_pdf.hpp"

namespace swiftnote {

using Microsoft::WRL::ComPtr;

class D2D1Renderer final : public IGpuRenderer {
public:
    D2D1Renderer();
    ~D2D1Renderer() override;

    bool initialize(HWND hwnd, uint32_t physical_w, uint32_t physical_h, float dpi);
    bool resize(uint32_t physical_w, uint32_t physical_h, float dpi) override;

    float dpi() const noexcept override { return dpi_; }
    float dip_width() const noexcept override { return static_cast<float>(phys_w_) * 96.0f / dpi_; }
    float dip_height() const noexcept override { return static_cast<float>(phys_h_) * 96.0f / dpi_; }

    void invalidate_all_caches() override;
    void invalidate_page_strokes(uint64_t page_id) override;
    void invalidate_page_thumbnails() override;
    void reset_wet_ink() override;
    std::string take_last_pdf_error() override;

    void     pump_async_pdf_uploads(bool scrolling_active = false) override;
    bool     has_pending_pdf_uploads() const noexcept override { return !pending_pdf_uploads_.empty(); }
    uint32_t pending_pdf_settle_ms() const noexcept override;
    void     set_page_cache_policy(bool scrolling_active, uint64_t bypass_page_id, bool bypass_all) override;
    bool     prepare_page_cache(
        SnEngine* engine,
        size_t page_index,
        const SnPageInfo& page_info,
        uint32_t phys_page_w,
        bool blackboard
    ) override;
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
    void draw_line(float x1, float y1, float x2, float y2, ColorF color, float thickness, bool dashed) override;
    void draw_polyline(const Vec2* pts, size_t count, ColorF color, float thickness, bool closed, bool dashed) override;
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
        bool bold,
        int h_align
    ) override;
    void draw_text_styled(
        std::string_view utf8_text,
        std::string_view font_family,
        RectF bounds,
        float font_size,
        ColorF color,
        bool bold,
        int h_align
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
    struct CachedGpuStroke {
        ComPtr<ID2D1Ink>          ink;
        ComPtr<ID2D1InkStyle>     style;
        ComPtr<ID2D1PathGeometry> pattern_geo; // For Dashed / Dotted patterns
        uint64_t                  page_id = 0;
        size_t                    point_count = 0;
        uint32_t                  pattern = 0;
        SnBrushStyle              brush{};
        SnRect                    bounds{};
        uint64_t                  last_used = 0;
    };

    struct CachedImageBitmap {
        ComPtr<ID2D1Bitmap1> bitmap;
        size_t               byte_size = 0;
        uint64_t             last_used = 0;
    };

    struct CachedTextLayout {
        ComPtr<IDWriteTextLayout> layout;
        uint64_t                  page_id = 0;
        uint64_t                  generation = 0;
        uint64_t                  last_used = 0;
    };

    struct PageThumbCache {
        ComPtr<ID2D1Bitmap1> bitmap;
        uint64_t             generation = 0;
        bool                 blackboard = false;
        uint32_t             w = 0;
        uint32_t             h = 0;
        uint64_t             last_used = 0;
    };

    // Bounded LRU GPU cache for baked dry-vector page layers (Images + Shapes + Dry Ink + Text, <= 48 MB).
    // Turns 1,000+ per-frame DrawInk/PushLayer calls into a single DrawBitmap during smooth scrolling!
    struct PageVectorCacheEntry {
        ComPtr<ID2D1Bitmap1> bitmap;
        uint64_t             generation = 0;
        bool                 blackboard = false;
        uint32_t             w = 0;
        uint32_t             h = 0;
        size_t               vram_bytes = 0;
        uint64_t             last_used = 0;
    };

    // Bounded byte-budget LRU GPU cache for lazy PDF background pages (<= 48 MB, max 8 pages)
    struct PdfGpuCacheEntry {
        ComPtr<ID2D1Bitmap1> bitmap;
        uint32_t             rendered_w = 0;
        size_t               vram_bytes = 0;
        uint64_t             last_used = 0;
        uint8_t              fail_count = 0;
        uint64_t             retry_after_ms = 0;
    };

    // Bounded byte-budget LRU GPU cache for viewport-clipped HD PDF detail crops (<= 32 MB, max 2 entries)
    struct PdfDetailGpuEntry {
        std::string          cache_key;
        PdfSourceCrop        crop{};
        uint32_t             effective_page_w = 0;
        size_t               vram_bytes = 0;
        ComPtr<ID2D1Bitmap1> bitmap;
        uint64_t             last_used = 0;
    };

    struct PaneMotionState {
        const Camera* camera_ptr = nullptr;
        double        zoom = 0.0;
        double        scroll_x = 0.0;
        double        scroll_y = 0.0;
        uint64_t      settle_until_ms = 0;
        bool          initialized = false;
    };

    bool create_device_resources();
    bool create_swap_chain_and_target();
    void release_device_resources();
    void create_pencil_grain_brush();
    void create_pdf_dark_effects();
    void load_bundled_fonts();
    void build_svg_icon_cache();
    ComPtr<ID2D1PathGeometry> parse_svg_path(const char* d);

    bool build_d2d_ink(const SnStrokeView& stroke, ComPtr<ID2D1Ink>& out_ink, ComPtr<ID2D1InkStyle>& out_style);
    bool build_pattern_geometry(const SnStrokeView& stroke, ComPtr<ID2D1PathGeometry>& out_geo);
    ComPtr<ID2D1InkStyle> create_ink_style_for(const SnBrushStyle& st, float avg_tilt_x = 0.0f, float avg_tilt_y = 0.0f);
    void draw_d2d_ink_object(
        ID2D1Ink* ink,
        ID2D1InkStyle* ink_style,
        ID2D1PathGeometry* pattern_geo,
        const SnBrushStyle& st,
        const SnRect& bounds,
        bool selected,
        bool blackboard
    );
    void draw_cached_or_build_stroke(uint64_t page_id, const SnStrokeView& sv, bool blackboard);
    void draw_page_strokes_one_pass(
        SnEngine* engine,
        size_t page_index,
        uint64_t page_id,
        const SnRect& query_rect,
        bool blackboard
    );
    void draw_page_pdf_bg(
        SnEngine* engine,
        size_t page_index,
        const SnPageInfo& page_info,
        uint32_t target_w,
        const PdfSourceCrop& visible_crop,
        bool is_thumb,
        bool blackboard,
        bool camera_settling,
        uint64_t settle_until_ms
    );
    void draw_pdf_bitmap_in_rect(
        ID2D1Bitmap1* bmp,
        const PdfSourceCrop& bmp_crop,
        const PdfSourceCrop& visible_crop,
        float page_w,
        float page_h,
        float phys_page_w,
        bool blackboard
    );
    void draw_page_images(SnEngine* engine, size_t page_index, uint64_t page_id);
    void draw_page_shapes(SnEngine* engine, size_t page_index, bool blackboard);
    void draw_single_shape_local(const SnShapeView& sh, bool blackboard);
    void draw_page_texts(SnEngine* engine, size_t page_index, uint64_t page_id, uint64_t page_gen, bool blackboard);
    ComPtr<IDWriteTextLayout> build_entity_text_layout(
        const SnTextView& tv,
        std::string_view utf8_text,
        std::string_view font_family,
        std::wstring& out_display_w,
        std::vector<size_t>* out_utf8_to_utf16
    );
    ID2D1Bitmap1* get_or_upload_image_bitmap(SnEngine* engine, size_t page_index, uint64_t page_id, uint64_t image_id);
    ID2D1Bitmap1* get_or_render_pdf_bitmap(SnEngine* engine, size_t page_index, uint32_t target_w);
    void render_paper_background(const SnPageInfo& page_info, const RectF& pr, double zoom, bool is_thumb, bool blackboard);
    IDWriteTextFormat* get_text_format(float font_size, bool bold, int h_align);

    HWND     hwnd_ = nullptr;
    uint32_t phys_w_ = 1280;
    uint32_t phys_h_ = 720;
    float    dpi_ = 96.0f;
    bool     in_frame_ = false;
    bool     device_lost_ = false;
    bool     allow_tearing_ = false;

    ComPtr<ID2D1Factory3>        d2d_factory_;
    ComPtr<IDWriteFactory>       dwrite_factory_;
    ComPtr<IDWriteFontCollection1> bundled_font_collection_;
    bool                         has_plus_jakarta_ = false;
    bool                         has_patrick_hand_ = false;
    ComPtr<ID3D11Device1>        d3d_device_;
    ComPtr<ID3D11DeviceContext>  d3d_context_;
    ComPtr<IDXGIDevice3>         dxgi_device_;
    ComPtr<IDXGISwapChain2>      swap_chain_;
    HANDLE                       frame_latency_waitable_ = nullptr;

    ComPtr<ID2D1Device2>         d2d_device_;
    ComPtr<ID2D1DeviceContext2>  d2d_ctx_;
    ComPtr<ID2D1Bitmap1>         backbuffer_bitmap_;
    ComPtr<ID2D1SolidColorBrush> solid_brush_;
    ComPtr<ID2D1StrokeStyle>     round_stroke_style_;
    ComPtr<ID2D1StrokeStyle>     dashed_stroke_style_;
    ComPtr<ID2D1StrokeStyle>     ink_dashed_style_;
    ComPtr<ID2D1StrokeStyle>     ink_dotted_style_;
    ComPtr<ID2D1Bitmap1>         pencil_grain_bitmap_;
    ComPtr<ID2D1BitmapBrush1>    pencil_grain_brush_;
    ComPtr<ID2D1Effect>          pdf_dark_effect_;

    struct CachedSvgIcon {
        ComPtr<ID2D1PathGeometry> regular;
        ComPtr<ID2D1PathGeometry> filled;
    };
    std::unordered_map<uint8_t, CachedSvgIcon>              svg_icon_cache_;
    ComPtr<ID2D1PathGeometry>                               brand_logo_geo_;

    std::unordered_map<uint64_t, CachedGpuStroke>           stroke_cache_;
    uint64_t                                                stroke_lru_clock_ = 0;
    std::unordered_map<uint64_t, PageThumbCache>            thumb_cache_;
    uint64_t                                                thumb_lru_clock_ = 0;
    std::unordered_map<uint64_t, PageVectorCacheEntry>      page_vector_cache_;
    size_t                                                  page_vector_vram_bytes_ = 0;
    uint64_t                                                page_vector_lru_clock_ = 0;
    bool                                                    scrolling_active_ = false;
    uint64_t                                                page_cache_bypass_id_ = 0;
    bool                                                    page_cache_bypass_all_ = false;
    std::deque<PdfAsyncPageResult>                          pending_pdf_uploads_;
    std::unordered_map<uint64_t, CachedImageBitmap>         image_bitmap_cache_;
    size_t                                                  image_vram_bytes_ = 0;
    uint64_t                                                image_lru_clock_ = 0;
    std::unordered_map<uint64_t, CachedTextLayout>          text_layout_cache_;
    uint64_t                                                text_lru_clock_ = 0;
    std::unordered_map<std::string, PdfGpuCacheEntry>       pdf_gpu_cache_;
    size_t                                                  pdf_base_vram_bytes_ = 0;
    std::vector<PdfDetailGpuEntry>                          pdf_detail_cache_;
    size_t                                                  pdf_detail_vram_bytes_ = 0;
    uint64_t                                                pdf_lru_clock_ = 0;
    PaneMotionState                                         pane_motion_[2]{};
    bool                                                    has_deferred_pdf_detail_ = false;
    uint64_t                                                nearest_pdf_settle_until_ms_ = UINT64_MAX;
    std::string                                             last_pdf_error_;
    std::unordered_map<uint64_t, ComPtr<IDWriteTextFormat>> text_formats_;

    // Persistent O(1) incremental wet ID2D1Ink
    uint64_t                             wet_serial_ = 0;
    size_t                               wet_segments_added_ = 0;
    float                                wet_style_tx_ = 0.0f;
    float                                wet_style_ty_ = 0.0f;
    ComPtr<ID2D1Ink>                     wet_ink_;
    ComPtr<ID2D1InkStyle>                wet_ink_style_;
    std::vector<D2D1_INK_BEZIER_SEGMENT> wet_seg_scratch_;
    std::vector<uint8_t>                 image_decode_scratch_;
    std::vector<SnStrokeView>            visible_strokes_scratch_;
};

} // namespace swiftnote
