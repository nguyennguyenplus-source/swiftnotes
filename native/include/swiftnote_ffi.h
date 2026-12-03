#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SnEngine SnEngine;

/* Monotonic ABI contract version checked against `sn_abi_version()` */
#define SN_ABI_VERSION 9u

/* Brush kind constants */
#define SN_BRUSH_PEN                0u
#define SN_BRUSH_PENCIL             1u
#define SN_BRUSH_CALLIGRAPHY        2u
#define SN_BRUSH_HIGHLIGHTER_ROUND  3u
#define SN_BRUSH_HIGHLIGHTER_SQUARE 4u

/* Stroke pattern constants */
#define SN_PATTERN_SOLID  0u
#define SN_PATTERN_DASHED 1u
#define SN_PATTERN_DOTTED 2u

/* Paper template constants */
#define SN_PAPER_BLANK     0u
#define SN_PAPER_RULED     1u
#define SN_PAPER_GRID      2u
#define SN_PAPER_DOTTED    3u
#define SN_PAPER_CORNELL   4u
#define SN_PAPER_ISOMETRIC 5u
#define SN_PAPER_MUSIC     6u

/* Active tool constants */
#define SN_TOOL_PEN    0u
#define SN_TOOL_ERASER 1u
#define SN_TOOL_LASSO  2u
#define SN_TOOL_LASER  3u
#define SN_TOOL_SELECT 4u
#define SN_TOOL_SHAPE  5u
#define SN_TOOL_TEXT   6u
#define SN_TOOL_SPACER 7u

/* Shape kind constants (14 STEM + 3D Shapes) */
#define SN_SHAPE_LINE           0u
#define SN_SHAPE_ARROW          1u
#define SN_SHAPE_DOUBLE_ARROW   2u
#define SN_SHAPE_RECTANGLE      3u
#define SN_SHAPE_ELLIPSE        4u
#define SN_SHAPE_TRIANGLE_ISO   5u
#define SN_SHAPE_TRIANGLE_RIGHT 6u
#define SN_SHAPE_DIAMOND        7u
#define SN_SHAPE_PARALLELOGRAM  8u
#define SN_SHAPE_PENTAGON       9u
#define SN_SHAPE_HEXAGON        10u
#define SN_SHAPE_AXES_2D        11u
#define SN_SHAPE_CUBE_3D        12u
#define SN_SHAPE_PYRAMID_3D     13u
#define SN_SHAPE_KIND_COUNT     14u

/* Text align constants */
#define SN_TEXT_ALIGN_LEFT   0u
#define SN_TEXT_ALIGN_CENTER 1u
#define SN_TEXT_ALIGN_RIGHT  2u

/* Unified Selection kind constants */
#define SN_SEL_NONE   0u
#define SN_SEL_STROKE 1u
#define SN_SEL_SHAPE  2u
#define SN_SEL_TEXT   3u
#define SN_SEL_IMAGE  4u
#define SN_SEL_MULTI  5u

/* Eraser mode constants */
#define SN_ERASER_WHOLE_STROKE   0u
#define SN_ERASER_SEGMENT_SMALL  1u
#define SN_ERASER_SEGMENT_MEDIUM 2u
#define SN_ERASER_SEGMENT_LARGE  3u

/* Ink mode constants */
#define SN_INK_MODE_FREEHAND      0u
#define SN_INK_MODE_STRAIGHT_LINE 1u
#define SN_INK_MODE_INK_TO_SHAPE  2u

/* Stabilizer preset constants */
#define SN_STABILIZER_NONE   0u
#define SN_STABILIZER_LIGHT  1u
#define SN_STABILIZER_MEDIUM 2u
#define SN_STABILIZER_HEAVY  3u

/* UI Chrome Theme constants (decoupled from Blackboard) */
#define SN_THEME_SYSTEM 0u
#define SN_THEME_LIGHT  1u
#define SN_THEME_DARK   2u

/* Toolbar Layout constants */
#define SN_LAYOUT_FLOATING_PILL 0u
#define SN_LAYOUT_PURE_TOP_BAR  1u

/* UI Language constants */
#define SN_LANG_EN 0u
#define SN_LANG_VI 1u

/* Cloud vault provider constants */
#define SN_CLOUD_LOCAL        0u
#define SN_CLOUD_ONEDRIVE     1u
#define SN_CLOUD_GOOGLE_DRIVE 2u
#define SN_CLOUD_CUSTOM       3u

/* Notebook library document kind & filter constants */
#define SN_LIB_DOC_SWNOTE 0u
#define SN_LIB_DOC_PDF    1u
#define SN_LIB_DOC_XOPP   2u

#define SN_LIB_FILTER_ALL       0u
#define SN_LIB_FILTER_PINNED    1u
#define SN_LIB_FILTER_ENCRYPTED 2u
#define SN_LIB_FILTER_PDF       3u

/* Linux renderer backend preference constants */
#define SN_LINUX_RENDERER_AUTO       0u
#define SN_LINUX_RENDERER_CAIRO      1u
#define SN_LINUX_RENDERER_GPU_VULKAN 2u

#define SN_MAX_PEN_SLOTS     10u
#define SN_MAX_CUSTOM_COLORS 6u

typedef struct SnRect {
    double min_x;
    double min_y;
    double max_x;
    double max_y;
} SnRect;

typedef struct SnColor {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
} SnColor;

typedef struct SnBrushStyle {
    uint32_t kind;
    SnColor  color;
    float    width;
    float    pressure_sensitivity;
    float    nib_angle_rad;
    uint32_t pattern;
} SnBrushStyle;

typedef struct SnInputSample {
    double   canvas_x;
    double   canvas_y;
    float    pressure;
    float    tilt_x;
    float    tilt_y;
    uint64_t timestamp_ms;
} SnInputSample;

typedef struct SnStrokePoint {
    float x;
    float y;
    float pressure;
    float radius;
    float tilt_x;
    float tilt_y;
} SnStrokePoint;

typedef struct SnStrokeView {
    uint64_t             id;
    SnBrushStyle         style;
    SnRect               bounds;
    const SnStrokePoint* points;
    size_t               point_count;
    bool                 selected;
} SnStrokeView;

typedef struct SnImageView {
    uint64_t id;
    double   x;
    double   y;
    double   width;
    double   height;
    double   rotation_rad;
    uint32_t pixel_w;
    uint32_t pixel_h;
    float    crop_left;
    float    crop_top;
    float    crop_right;
    float    crop_bottom;
    bool     selected;
} SnImageView;

typedef struct SnShapeEdge {
    float ax;
    float ay;
    float bx;
    float by;
    bool  dashed;
} SnShapeEdge;

typedef struct SnShapeView {
    uint64_t id;
    uint32_t kind;
    double   x;
    double   y;
    double   width;
    double   height;
    double   rotation_rad;
    double   corner_radius;
    SnColor  stroke_color;
    SnColor  fill_color;
    float    stroke_width;
    float    opacity;
    uint32_t pattern;
    float    param_x;
    float    param_y;
    bool     selected;
} SnShapeView;

typedef struct SnTextView {
    uint64_t id;
    double   x;
    double   y;
    double   width;
    double   height;
    double   rotation_rad;
    float    font_size;
    SnColor  color;
    bool     bold;
    bool     italic;
    bool     underline;
    uint32_t align;
    bool     bullet_list;
    bool     selected;
} SnTextView;

typedef struct SnSelectionInfo {
    bool     active;
    int32_t  page_index;
    SnRect   bounds;
    size_t   stroke_count;
    size_t   shape_count;
    size_t   text_count;
    size_t   image_count;
    uint32_t single_kind;
    uint64_t single_id;
} SnSelectionInfo;

typedef struct SnPageInfo {
    uint64_t id;
    double   width;
    double   height;
    double   offset_y;
    SnColor  background;
    uint32_t template_kind;
    double   template_spacing;
    size_t   stroke_count;
    size_t   image_count;
    size_t   shape_count;
    size_t   text_count;
    uint64_t generation;
} SnPageInfo;

typedef struct SnToolState {
    uint32_t active_tool;
    uint32_t active_pen_slot;
    uint32_t pen_slot_count;
    uint32_t eraser_mode;
    bool     eraser_pencil_only;
    uint32_t ink_mode;
    uint32_t stabilizer_preset;
    uint32_t ui_theme;
    uint32_t toolbar_layout;
    uint32_t language;
    bool     back_to_pen_after_erase;
    bool     blackboard_mode;
    bool     hold_to_shape_enabled;
    uint32_t hold_to_shape_ms;
    bool     auto_save_enabled;
    bool     pen_only_palm_rejection;
    bool     can_undo;
    bool     can_redo;
    bool     dirty;
    uint64_t doc_rev;
} SnToolState;

typedef struct SnShortcuts {
    uint8_t pen;
    uint8_t eraser;
    uint8_t select;
    uint8_t lasso;
    uint8_t shape;
    uint8_t text;
    uint8_t ink_mode;
    uint8_t ruler;
    uint8_t spacer;
    uint8_t laser;
    uint8_t blackboard;
    uint8_t add_page;
    uint8_t focus_mode;
    uint8_t fullscreen;
} SnShortcuts;

typedef struct SnCommitResult {
    bool     committed;
    int32_t  page_index;
    uint64_t stroke_id;
    SnRect   dirty_rect;
} SnCommitResult;

typedef struct SnEraseResult {
    bool    erased_any;
    int32_t page_index;
    SnRect  dirty_rect;
    bool    switched_back_to_pen;
} SnEraseResult;

typedef struct SnDirtyResult {
    bool    changed;
    int32_t page_index;
    SnRect  dirty_rect;
} SnDirtyResult;

typedef struct SnPoint2D {
    float x;
    float y;
} SnPoint2D;

typedef struct SnVaultSettings {
    bool cloud_conflict_safe;
    bool e2ee_auto_lock_minimize;
} SnVaultSettings;

typedef struct SnLibraryEntry {
    uint32_t kind;
    uint32_t page_count;
    bool     encrypted;
    bool     has_pdf;
    bool     pinned;
    uint64_t modified_unix_secs;
    uint64_t file_size_bytes;
} SnLibraryEntry;

typedef struct SnOutlineItem {
    size_t  page_index;
    uint8_t depth;
} SnOutlineItem;

typedef struct SnInkPrefs {
    bool  nib_prediction_enabled;
    bool  scribble_erase_enabled;
    bool  laser_spotlight;
    bool  latex_auto_render;
    bool  audio_ink_sync_highlight;
    float pressure_gamma;
} SnInkPrefs;

typedef struct SnSearchHit {
    size_t   page_index;
    uint64_t entity_id;
    bool     is_pdf;
} SnSearchHit;

typedef struct SnAudioClipInfo {
    uint64_t started_at_ms;
    uint64_t duration_ms;
    size_t   byte_len;
} SnAudioClipInfo;

typedef struct SnUiPrefs {
    bool     high_contrast;
    bool     reduced_motion;
    float    ui_scale;
    uint32_t linux_renderer_pref;
} SnUiPrefs;

typedef struct SnAbiLayout {
    uint32_t abi_version;
    uint32_t struct_count;
    size_t   sz_rect;
    size_t   sz_color;
    size_t   sz_brush_style;
    size_t   sz_input_sample;
    size_t   sz_stroke_point;
    size_t   sz_stroke_view;
    size_t   sz_image_view;
    size_t   sz_shape_edge;
    size_t   sz_shape_view;
    size_t   sz_text_view;
    size_t   sz_selection_info;
    size_t   sz_page_info;
    size_t   sz_tool_state;
    size_t   sz_shortcuts;
    size_t   sz_commit_result;
    size_t   sz_erase_result;
    size_t   sz_dirty_result;
    size_t   sz_point_2d;
    size_t   sz_vault_settings;
    size_t   sz_library_entry;
    size_t   sz_outline_item;
    size_t   sz_ink_prefs;
    size_t   sz_search_hit;
    size_t   sz_audio_clip_info;
    size_t   sz_ui_prefs;
} SnAbiLayout;

typedef void (*SnStrokeCallback)(const SnStrokeView* stroke, void* user_data);

/* ABI handshake & Lifecycle */
uint32_t  sn_abi_version(void);
void      sn_abi_layout(SnAbiLayout* out_layout);
SnEngine* sn_engine_new(void);
void      sn_engine_free(SnEngine* engine);

/* Settings persistence (atomic JSON schema_version = 2) */
bool sn_settings_load(SnEngine* engine, const char* path_utf8);
bool sn_settings_save(const SnEngine* engine, const char* path_utf8);
bool sn_settings_copy_from(SnEngine* dst, const SnEngine* src);
void sn_ui_prefs_get(const SnEngine* engine, SnUiPrefs* out_prefs);
void sn_ui_prefs_set(SnEngine* engine, SnUiPrefs prefs);
void sn_settings_get_shortcuts(const SnEngine* engine, SnShortcuts* out_shortcuts);
void sn_settings_set_shortcuts(SnEngine* engine, SnShortcuts shortcuts);
void sn_settings_set_hold_to_shape(SnEngine* engine, bool enabled, uint32_t dwell_ms);
void sn_settings_set_palm_rejection(SnEngine* engine, bool pen_only);
void sn_settings_set_ui_theme(SnEngine* engine, uint32_t theme_mode);
void sn_settings_set_toolbar_layout(SnEngine* engine, uint32_t layout);
void sn_settings_set_language(SnEngine* engine, uint32_t language);
void sn_settings_set_auto_save(SnEngine* engine, bool enabled);
void sn_settings_add_recent_file(SnEngine* engine, const char* path_utf8);
size_t sn_settings_recent_file_count(const SnEngine* engine);
size_t sn_settings_get_recent_file(const SnEngine* engine, size_t index, char* out_buf, size_t buf_cap);
size_t sn_settings_custom_color_count(const SnEngine* engine);
bool   sn_settings_get_custom_color(const SnEngine* engine, size_t index, SnColor* out_color);
bool   sn_settings_add_custom_color(SnEngine* engine, SnColor color);
bool   sn_settings_remove_custom_color(SnEngine* engine, size_t index);

/* Non-Destructive Blackboard Mode */
bool    sn_view_get_blackboard(const SnEngine* engine);
void    sn_view_set_blackboard(SnEngine* engine, bool enabled);
SnColor sn_color_blackboard_map(SnColor color);

/* Document & Pages */
void    sn_doc_new(SnEngine* engine, const char* title_utf8, uint32_t template_kind, double spacing, SnColor bg);
size_t  sn_doc_get_title(const SnEngine* engine, char* out_buf, size_t buf_cap);
void    sn_doc_set_title(SnEngine* engine, const char* title_utf8);
size_t  sn_doc_page_count(const SnEngine* engine);
double  sn_doc_total_height(const SnEngine* engine);
double  sn_doc_max_width(const SnEngine* engine);
double  sn_doc_page_gap(const SnEngine* engine);
bool    sn_doc_get_page_info(const SnEngine* engine, size_t page_index, SnPageInfo* out_info);
int32_t sn_doc_add_page(SnEngine* engine);
int32_t sn_doc_insert_page_after(SnEngine* engine, size_t after_index);
int32_t sn_doc_duplicate_page(SnEngine* engine, size_t page_index);
bool    sn_doc_move_page(SnEngine* engine, size_t from_index, size_t to_index);
bool    sn_doc_delete_page(SnEngine* engine, size_t page_index);
bool    sn_doc_set_page_paper(SnEngine* engine, size_t page_index, uint32_t template_kind, double spacing, SnColor bg);
SnDirtyResult sn_doc_clear_page(SnEngine* engine, size_t page_index);
int32_t sn_doc_page_index_at_y(const SnEngine* engine, double canvas_y);
int32_t sn_doc_hit_test_page(const SnEngine* engine, double canvas_x, double canvas_y);

/* Tools & Dynamic Pen Slots (1..10 max, 5 clean defaults) */
void     sn_tool_get_state(const SnEngine* engine, SnToolState* out_state);
bool     sn_tool_get_pen_slot(const SnEngine* engine, uint32_t slot_index, SnBrushStyle* out_style);
bool     sn_tool_set_pen_slot(SnEngine* engine, uint32_t slot_index, SnBrushStyle style);
bool     sn_tool_select_pen_slot(SnEngine* engine, uint32_t slot_index);
int32_t  sn_tool_add_pen_slot(SnEngine* engine, SnBrushStyle style);
bool     sn_tool_remove_pen_slot(SnEngine* engine, uint32_t slot_index);
void     sn_tool_set_active(SnEngine* engine, uint32_t tool_kind);
void     sn_tool_set_eraser_mode(SnEngine* engine, uint32_t eraser_mode);
void     sn_tool_set_eraser_pencil_only(SnEngine* engine, bool pencil_only);
void     sn_tool_set_back_to_pen(SnEngine* engine, bool enabled);
void     sn_tool_set_ink_mode(SnEngine* engine, uint32_t ink_mode);
void     sn_tool_set_stabilizer(SnEngine* engine, uint32_t preset);

/* High-Frequency Wet Ink & Hold-to-Shape Pipeline */
int32_t        sn_ink_begin(SnEngine* engine, SnInputSample sample, bool force_straight_line);
bool           sn_ink_push_samples(SnEngine* engine, const SnInputSample* samples, size_t count, bool force_straight_line);
bool           sn_ink_try_hold_shape(SnEngine* engine);
SnCommitResult sn_ink_end(SnEngine* engine, bool force_straight_line);
void           sn_ink_cancel(SnEngine* engine);
bool           sn_ink_get_wet(SnEngine* engine, int32_t* out_page_index, SnStrokeView* out_view);

/* PictureLayer: Lossless Clipboard Image Paste & Manipulation */
uint64_t sn_image_paste_png(
    SnEngine*      engine,
    size_t         page_index,
    double         center_x,
    double         center_y,
    const uint8_t* png_bytes,
    size_t         png_len
);
uint64_t sn_image_paste_rgba(
    SnEngine*      engine,
    size_t         page_index,
    double         center_x,
    double         center_y,
    uint32_t       pixel_w,
    uint32_t       pixel_h,
    const uint8_t* rgba_bytes,
    size_t         rgba_len
);
size_t   sn_page_image_count(const SnEngine* engine, size_t page_index);
bool     sn_page_get_image(const SnEngine* engine, size_t page_index, size_t ordinal, SnImageView* out_view);
size_t   sn_page_decode_image_rgba(
    const SnEngine* engine,
    size_t          page_index,
    uint64_t        image_id,
    uint32_t*       out_w,
    uint32_t*       out_h,
    uint8_t*        out_rgba,
    size_t          out_cap
);
bool     sn_image_hit_test(const SnEngine* engine, double canvas_x, double canvas_y, int32_t* out_page_index, uint64_t* out_image_id);
bool     sn_image_select(SnEngine* engine, size_t page_index, uint64_t image_id);
bool     sn_image_get_selected(const SnEngine* engine, int32_t* out_page_index, SnImageView* out_view);
void     sn_image_clear_selection(SnEngine* engine);
bool     sn_image_transform_begin(SnEngine* engine);
bool     sn_image_transform_update(SnEngine* engine, double x, double y, double width, double height);
bool     sn_image_set_crop(SnEngine* engine, float crop_left, float crop_top, float crop_right, float crop_bottom);
bool     sn_image_set_rotation(SnEngine* engine, double rotation_rad);
SnDirtyResult sn_image_transform_end(SnEngine* engine);
SnDirtyResult sn_image_delete_selected(SnEngine* engine);

/* Spatial R-Tree Eraser */
int32_t       sn_erase_begin(SnEngine* engine, double canvas_x, double canvas_y, bool force_whole_stroke);
SnEraseResult sn_erase_move(SnEngine* engine, double canvas_x, double canvas_y, bool force_whole_stroke);
SnEraseResult sn_erase_end(SnEngine* engine);

/* Lasso Selection & Manipulation */
int32_t       sn_lasso_begin(SnEngine* engine, double canvas_x, double canvas_y);
bool          sn_lasso_push(SnEngine* engine, double canvas_x, double canvas_y);
size_t        sn_lasso_end(SnEngine* engine);
size_t        sn_lasso_end_ex(SnEngine* engine, bool additive);
size_t        sn_lasso_get_points(const SnEngine* engine, int32_t* out_page_index, const SnPoint2D** out_pts);
bool          sn_selection_get_bounds(const SnEngine* engine, int32_t* out_page_index, SnRect* out_bounds, size_t* out_count);
bool          sn_selection_get_info(const SnEngine* engine, SnSelectionInfo* out_info);
bool          sn_select_point(SnEngine* engine, double canvas_x, double canvas_y, bool additive);
size_t        sn_select_rect(SnEngine* engine, SnRect canvas_rect, bool additive);
void          sn_selection_clear(SnEngine* engine);
bool          sn_selection_hit_test(const SnEngine* engine, double canvas_x, double canvas_y);
bool          sn_selection_drag_begin(SnEngine* engine, double canvas_x, double canvas_y);
SnDirtyResult sn_selection_drag_move(SnEngine* engine, double canvas_x, double canvas_y);
SnDirtyResult sn_selection_drag_end(SnEngine* engine);
bool          sn_selection_transform_begin(SnEngine* engine);
SnDirtyResult sn_selection_transform_update(SnEngine* engine, double anchor_x, double anchor_y, double scale_x, double scale_y, double angle_rad);
SnDirtyResult sn_selection_transform_end(SnEngine* engine);
SnDirtyResult sn_selection_set_color(SnEngine* engine, SnColor color);
SnDirtyResult sn_selection_set_color_ex(SnEngine* engine, SnColor color, bool commit_undo);
SnDirtyResult sn_selection_adjust_width(SnEngine* engine, float delta_px);
SnDirtyResult sn_selection_delete(SnEngine* engine);
SnDirtyResult sn_selection_duplicate(SnEngine* engine, double offset_x, double offset_y);

/* ShapeLayer (14 STEM + 3D Shapes) */
size_t        sn_page_shape_count(const SnEngine* engine, size_t page_index);
bool          sn_page_get_shape(const SnEngine* engine, size_t page_index, size_t ordinal, SnShapeView* out_view);
bool          sn_page_get_shape_by_id(const SnEngine* engine, size_t page_index, uint64_t shape_id, SnShapeView* out_view);
size_t        sn_shape_compute_local_edges(uint32_t kind, double width, double height, double corner_radius, float param_x, float param_y, SnShapeEdge* out_edges, size_t max_edges);
uint64_t      sn_shape_create(SnEngine* engine, size_t page_index, SnShapeView view, bool select_after);
bool          sn_shape_transform_begin(SnEngine* engine, size_t page_index, uint64_t shape_id);
bool          sn_shape_update_live(SnEngine* engine, size_t page_index, SnShapeView view, bool commit_undo);
SnDirtyResult sn_shape_transform_end(SnEngine* engine);

/* TextLayer (Editable DirectWrite UTF-8 TextBox) */
size_t        sn_page_text_count(const SnEngine* engine, size_t page_index);
bool          sn_page_get_text(const SnEngine* engine, size_t page_index, size_t ordinal, SnTextView* out_view);
bool          sn_page_get_text_by_id(const SnEngine* engine, size_t page_index, uint64_t text_id, SnTextView* out_view);
size_t        sn_page_get_text_content(const SnEngine* engine, size_t page_index, uint64_t text_id, char* out_buf, size_t buf_cap);
size_t        sn_page_get_text_font(const SnEngine* engine, size_t page_index, uint64_t text_id, char* out_buf, size_t buf_cap);
uint64_t      sn_text_create(SnEngine* engine, size_t page_index, double x, double y, double width, double height, SnColor color, const char* font_family_utf8, float font_size);
bool          sn_text_set_content(SnEngine* engine, size_t page_index, uint64_t text_id, const char* text_utf8, double min_height, bool commit_undo);
bool          sn_text_update_style(SnEngine* engine, size_t page_index, SnTextView view, const char* font_family_utf8, bool commit_undo);
bool          sn_text_transform_begin(SnEngine* engine, size_t page_index, uint64_t text_id);
SnDirtyResult sn_text_transform_end(SnEngine* engine);

/* Vertical Spacer */
SnDirtyResult sn_spacer_shift(SnEngine* engine, size_t page_index, double y_threshold, double delta_y);

/* Undo / Redo */
SnDirtyResult sn_undo(SnEngine* engine);
SnDirtyResult sn_redo(SnEngine* engine);

/* Zero-Allocation Stroke Iteration for GPU Renderer */
void sn_page_for_each_stroke_meta_in_rect(
    SnEngine*        engine,
    size_t           page_index,
    SnRect           query_rect,
    SnStrokeCallback callback,
    void*            user_data
);
void sn_page_for_each_stroke_in_rect(
    SnEngine*        engine,
    size_t           page_index,
    SnRect           query_rect,
    SnStrokeCallback callback,
    void*            user_data
);
bool sn_page_get_stroke_by_id(
    SnEngine*        engine,
    size_t           page_index,
    uint64_t         stroke_id,
    SnStrokeCallback callback,
    void*            user_data
);

/* Unified .swnote Format, Lazy PDF Vault, Background Auto-Save, PDF, XOPP & PNG */
bool   sn_doc_save_swnote(SnEngine* engine, const char* path_utf8);
bool   sn_doc_save_swnote_ex(SnEngine* engine, const char* path_utf8, char* out_actual_path, size_t actual_path_cap, bool* out_was_conflict);
bool   sn_doc_load_swnote(SnEngine* engine, const char* path_utf8);

/* Vault Settings, Cloud Folder Detection (OneDrive / Google Drive), Notebook Library & Per-Shard E2EE */
void   sn_vault_get_settings(const SnEngine* engine, SnVaultSettings* out_settings);
void   sn_vault_set_settings(SnEngine* engine, SnVaultSettings settings);
size_t sn_vault_get_dir(const SnEngine* engine, char* out_buf, size_t buf_cap);
bool   sn_vault_set_dir(SnEngine* engine, const char* dir_utf8);
size_t sn_vault_refresh_cloud_folders(SnEngine* engine);
bool   sn_vault_get_cloud_folder(const SnEngine* engine, size_t index, uint32_t* out_provider, char* out_label, size_t label_cap, char* out_path, size_t path_cap);
size_t sn_library_scan(SnEngine* engine, const char* query_utf8, uint32_t filter_kind);
size_t sn_library_entry_count(const SnEngine* engine);
bool   sn_library_get_entry(const SnEngine* engine, size_t index, SnLibraryEntry* out_entry, char* out_path, size_t path_cap, char* out_title, size_t title_cap);
bool   sn_library_toggle_pin(SnEngine* engine, const char* path_utf8);
bool   sn_swnote_file_is_encrypted(const char* path_utf8);
bool   sn_doc_is_encrypted(const SnEngine* engine);
bool   sn_doc_enable_encryption(SnEngine* engine, const char* passphrase_utf8, char* out_recovery_key, size_t recovery_cap);
bool   sn_doc_change_passphrase(SnEngine* engine, const char* new_passphrase_utf8);
bool   sn_doc_disable_encryption(SnEngine* engine);
bool   sn_doc_load_swnote_passphrase(SnEngine* engine, const char* path_utf8, const char* passphrase_utf8);
bool   sn_doc_load_swnote_recovery(SnEngine* engine, const char* path_utf8, const char* recovery_key_utf8);
void   sn_doc_lock_and_close(SnEngine* engine);
size_t sn_doc_refresh_outline(SnEngine* engine);
bool   sn_doc_get_outline_item(const SnEngine* engine, size_t index, SnOutlineItem* out_item, char* out_title, size_t title_cap);
void   sn_ink_prefs_get(const SnEngine* engine, SnInkPrefs* out_prefs);
void   sn_ink_prefs_set(SnEngine* engine, SnInkPrefs prefs);
size_t sn_doc_search(SnEngine* engine, const char* query_utf8);
bool   sn_doc_search_get_hit(const SnEngine* engine, size_t index, SnSearchHit* out_hit, char* out_snippet, size_t snippet_cap);
size_t sn_page_get_text_rendered(const SnEngine* engine, size_t page_index, uint64_t text_id, char* out_buf, size_t buf_cap);
size_t sn_pdf_extract_page_text(const SnEngine* engine, size_t page_index, char* out_buf, size_t buf_cap);
void   sn_audio_set_recording_state(SnEngine* engine, bool active, uint64_t started_at_ms);
int32_t sn_audio_commit_clip_pcm16(SnEngine* engine, const char* label_utf8, uint32_t sample_rate, uint16_t channels, const int16_t* samples, size_t sample_count, uint64_t started_at_ms);
size_t sn_audio_clip_count(const SnEngine* engine);
bool   sn_audio_get_clip_info(const SnEngine* engine, size_t index, SnAudioClipInfo* out_info, char* out_label, size_t label_cap);
bool   sn_audio_get_clip_wav_bytes(const SnEngine* engine, size_t index, const uint8_t** out_ptr, size_t* out_len);
void   sn_audio_set_playback_highlight(SnEngine* engine, bool active, size_t clip_index, uint64_t playhead_ms);
bool   sn_doc_embed_pdf_file(SnEngine* engine, const char* pdf_path_utf8, char* out_sha256, size_t sha_cap);
bool   sn_doc_embed_pdf_bytes(SnEngine* engine, const char* filename_utf8, const uint8_t* pdf_bytes, size_t pdf_len, char* out_sha256, size_t sha_cap);
bool   sn_doc_append_lazy_pdf_page(SnEngine* engine, size_t page_index, const char* pdf_sha256, uint32_t pdf_page_index, double pdf_w_pt, double pdf_h_pt);
bool   sn_page_get_pdf_bg(const SnEngine* engine, size_t page_index, char* out_sha256, size_t sha_cap, uint32_t* out_pdf_page_index);
bool   sn_doc_get_pdf_asset_bytes(const SnEngine* engine, const char* pdf_sha256, const uint8_t** out_ptr, size_t* out_len);
bool   sn_autosave_enqueue(SnEngine* engine, const char* path_utf8, bool is_draft);
void   sn_autosave_flush(SnEngine* engine);
void   sn_autosave_get_status(const SnEngine* engine, bool* out_saving, uint64_t* out_saved_rev, bool* out_was_draft, bool* out_failed);
size_t sn_autosave_last_error(const SnEngine* engine, char* out_buf, size_t buf_cap);
void   sn_doc_mark_clean_if_rev(SnEngine* engine, uint64_t saved_rev);
bool   sn_doc_save_png(SnEngine* engine, const char* path_utf8, double preview_scale);
bool   sn_doc_save_png_themed(SnEngine* engine, const char* path_utf8, double preview_scale, bool blackboard);
bool   sn_doc_load_png(SnEngine* engine, const char* path_utf8);
typedef bool (*SnPdfBgRasterizeCallback)(
    const char*    sha256_utf8,
    const uint8_t* pdf_bytes,
    size_t         pdf_len,
    uint32_t       page_index,
    uint32_t       target_width_px,
    uint32_t*      out_w,
    uint32_t*      out_h,
    const uint8_t** out_rgba_ptr,
    size_t*        out_rgba_len,
    void*          user_data
);
bool   sn_doc_save_pdf_themed(SnEngine* engine, const char* path_utf8, bool blackboard);
bool   sn_doc_save_pdf_themed_ex(SnEngine* engine, const char* path_utf8, bool blackboard, SnPdfBgRasterizeCallback rasterizer_cb, void* user_data);
bool   sn_doc_save_xopp(SnEngine* engine, const char* path_utf8);
bool   sn_doc_load_xopp(SnEngine* engine, const char* path_utf8, char* out_companion_pdf, size_t companion_cap);
void   sn_doc_begin_pdf_import(SnEngine* engine, const char* title_utf8);
bool   sn_doc_append_pdf_page_png(SnEngine* engine, size_t page_index, double pdf_w_pt, double pdf_h_pt, const uint8_t* png_bytes, size_t png_len);
bool   sn_doc_set_page_pdf_background_png(SnEngine* engine, size_t page_index, const uint8_t* png_bytes, size_t png_len);
size_t sn_last_error(const SnEngine* engine, char* out_buf, size_t buf_cap);

#ifdef __cplusplus
}
#endif
