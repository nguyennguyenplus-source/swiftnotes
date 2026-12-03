//! C-ABI constants, `#[repr(C)]` data types, ABI layout verification struct, and pure
//! conversion helpers (100% safe Rust — zero `unsafe` blocks).

use std::ffi::{c_char, c_void};

use swiftnote_core::{
    effective_radius_with_gamma, BrushKind, BrushStyle, CanvasPoint, Color, EraserMode, EraserSize,
    PaperTemplate, Rect, ShortcutSettings, StabilizerPreset, StrokePattern, StrokePoint,
};

/// Monotonically incremented whenever any `#[repr(C)]` struct layout or `extern "C"` signature
/// changes across the Rust ↔ C++20 boundary.
pub const SN_ABI_VERSION: u32 = 9;

/// Exact byte-size table of all `#[repr(C)]` FFI structs exposed across `swiftnote_ffi.h`.
/// Verified at runtime by C++ tests (`SwiftNoteS_Tests`) to catch silent struct/padding drift.
#[repr(C)]
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct SnAbiLayout {
    pub abi_version: u32,
    pub struct_count: u32,
    pub sz_rect: usize,
    pub sz_color: usize,
    pub sz_brush_style: usize,
    pub sz_input_sample: usize,
    pub sz_stroke_point: usize,
    pub sz_stroke_view: usize,
    pub sz_image_view: usize,
    pub sz_shape_edge: usize,
    pub sz_shape_view: usize,
    pub sz_text_view: usize,
    pub sz_selection_info: usize,
    pub sz_page_info: usize,
    pub sz_tool_state: usize,
    pub sz_shortcuts: usize,
    pub sz_commit_result: usize,
    pub sz_erase_result: usize,
    pub sz_dirty_result: usize,
    pub sz_point_2d: usize,
    pub sz_vault_settings: usize,
    pub sz_library_entry: usize,
    pub sz_outline_item: usize,
    pub sz_ink_prefs: usize,
    pub sz_search_hit: usize,
    pub sz_audio_clip_info: usize,
    pub sz_ui_prefs: usize,
}

impl SnAbiLayout {
    pub fn current() -> Self {
        use std::mem::size_of;
        Self {
            abi_version: SN_ABI_VERSION,
            struct_count: 25,
            sz_rect: size_of::<SnRect>(),
            sz_color: size_of::<SnColor>(),
            sz_brush_style: size_of::<SnBrushStyle>(),
            sz_input_sample: size_of::<SnInputSample>(),
            sz_stroke_point: size_of::<SnStrokePoint>(),
            sz_stroke_view: size_of::<SnStrokeView>(),
            sz_image_view: size_of::<SnImageView>(),
            sz_shape_edge: size_of::<SnShapeEdge>(),
            sz_shape_view: size_of::<SnShapeView>(),
            sz_text_view: size_of::<SnTextView>(),
            sz_selection_info: size_of::<SnSelectionInfo>(),
            sz_page_info: size_of::<SnPageInfo>(),
            sz_tool_state: size_of::<SnToolState>(),
            sz_shortcuts: size_of::<SnShortcuts>(),
            sz_commit_result: size_of::<SnCommitResult>(),
            sz_erase_result: size_of::<SnEraseResult>(),
            sz_dirty_result: size_of::<SnDirtyResult>(),
            sz_point_2d: size_of::<SnPoint2D>(),
            sz_vault_settings: size_of::<SnVaultSettings>(),
            sz_library_entry: size_of::<SnLibraryEntry>(),
            sz_outline_item: size_of::<SnOutlineItem>(),
            sz_ink_prefs: size_of::<SnInkPrefs>(),
            sz_search_hit: size_of::<SnSearchHit>(),
            sz_audio_clip_info: size_of::<SnAudioClipInfo>(),
            sz_ui_prefs: size_of::<SnUiPrefs>(),
        }
    }
}

pub const SN_LINUX_RENDERER_AUTO: u32 = 0;
pub const SN_LINUX_RENDERER_CAIRO: u32 = 1;
pub const SN_LINUX_RENDERER_GPU_VULKAN: u32 = 2;

#[repr(C)]
#[derive(Debug, Clone, Copy, Default, PartialEq)]
pub struct SnUiPrefs {
    pub high_contrast: bool,
    pub reduced_motion: bool,
    pub ui_scale: f32,
    pub linux_renderer_pref: u32,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default, PartialEq)]
pub struct SnInkPrefs {
    pub nib_prediction_enabled: bool,
    pub scribble_erase_enabled: bool,
    pub laser_spotlight: bool,
    pub latex_auto_render: bool,
    pub audio_ink_sync_highlight: bool,
    pub pressure_gamma: f32,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct SnSearchHit {
    pub page_index: usize,
    pub entity_id: u64,
    pub is_pdf: bool,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct SnAudioClipInfo {
    pub started_at_ms: u64,
    pub duration_ms: u64,
    pub byte_len: usize,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct SnOutlineItem {
    pub page_index: usize,
    pub depth: u8,
}

pub const SN_CLOUD_LOCAL: u32 = 0;
pub const SN_CLOUD_ONEDRIVE: u32 = 1;
pub const SN_CLOUD_GOOGLE_DRIVE: u32 = 2;
pub const SN_CLOUD_CUSTOM: u32 = 3;

pub const SN_LIB_DOC_SWNOTE: u32 = 0;
pub const SN_LIB_DOC_PDF: u32 = 1;
pub const SN_LIB_DOC_XOPP: u32 = 2;

pub const SN_LIB_FILTER_ALL: u32 = 0;
pub const SN_LIB_FILTER_PINNED: u32 = 1;
pub const SN_LIB_FILTER_ENCRYPTED: u32 = 2;
pub const SN_LIB_FILTER_PDF: u32 = 3;

#[repr(C)]
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct SnVaultSettings {
    pub cloud_conflict_safe: bool,
    pub e2ee_auto_lock_minimize: bool,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct SnLibraryEntry {
    pub kind: u32,
    pub page_count: u32,
    pub encrypted: bool,
    pub has_pdf: bool,
    pub pinned: bool,
    pub modified_unix_secs: u64,
    pub file_size_bytes: u64,
}

pub const SN_BRUSH_PEN: u32 = 0;
pub const SN_BRUSH_PENCIL: u32 = 1;
pub const SN_BRUSH_CALLIGRAPHY: u32 = 2;
pub const SN_BRUSH_HIGHLIGHTER_ROUND: u32 = 3;
pub const SN_BRUSH_HIGHLIGHTER_SQUARE: u32 = 4;

pub const SN_PATTERN_SOLID: u32 = 0;
pub const SN_PATTERN_DASHED: u32 = 1;
pub const SN_PATTERN_DOTTED: u32 = 2;

pub const SN_PAPER_BLANK: u32 = 0;
pub const SN_PAPER_RULED: u32 = 1;
pub const SN_PAPER_GRID: u32 = 2;
pub const SN_PAPER_DOTTED: u32 = 3;
pub const SN_PAPER_CORNELL: u32 = 4;
pub const SN_PAPER_ISOMETRIC: u32 = 5;
pub const SN_PAPER_MUSIC: u32 = 6;

pub const SN_TOOL_PEN: u32 = 0;
pub const SN_TOOL_ERASER: u32 = 1;
pub const SN_TOOL_LASSO: u32 = 2;
pub const SN_TOOL_LASER: u32 = 3;
pub const SN_TOOL_SELECT: u32 = 4;
pub const SN_TOOL_SHAPE: u32 = 5;
pub const SN_TOOL_TEXT: u32 = 6;
pub const SN_TOOL_SPACER: u32 = 7;

pub const SN_SEL_NONE: u32 = 0;
pub const SN_SEL_STROKE: u32 = 1;
pub const SN_SEL_SHAPE: u32 = 2;
pub const SN_SEL_TEXT: u32 = 3;
pub const SN_SEL_IMAGE: u32 = 4;
pub const SN_SEL_MULTI: u32 = 5;

pub const SN_ERASER_WHOLE_STROKE: u32 = 0;
pub const SN_ERASER_SEGMENT_SMALL: u32 = 1;
pub const SN_ERASER_SEGMENT_MEDIUM: u32 = 2;
pub const SN_ERASER_SEGMENT_LARGE: u32 = 3;

pub const SN_INK_MODE_FREEHAND: u32 = 0;
pub const SN_INK_MODE_STRAIGHT_LINE: u32 = 1;
pub const SN_INK_MODE_INK_TO_SHAPE: u32 = 2;

pub const SN_STABILIZER_NONE: u32 = 0;
pub const SN_STABILIZER_LIGHT: u32 = 1;
pub const SN_STABILIZER_MEDIUM: u32 = 2;
pub const SN_STABILIZER_HEAVY: u32 = 3;

pub const SN_THEME_SYSTEM: u32 = 0;
pub const SN_THEME_LIGHT: u32 = 1;
pub const SN_THEME_DARK: u32 = 2;

pub const SN_LAYOUT_FLOATING_PILL: u32 = 0;
pub const SN_LAYOUT_PURE_TOP_BAR: u32 = 1;

pub const SN_LANG_EN: u32 = 0;
pub const SN_LANG_VI: u32 = 1;

pub(crate) const ZERO_RECT: Rect = Rect::from_xywh(0.0, 0.0, 0.0, 0.0);

pub(crate) fn sanitized_canvas(x: f64, y: f64) -> CanvasPoint {
    CanvasPoint::new(
        if x.is_finite() { x } else { 0.0 },
        if y.is_finite() { y } else { 0.0 },
    )
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnRect {
    pub min_x: f64,
    pub min_y: f64,
    pub max_x: f64,
    pub max_y: f64,
}

impl From<Rect> for SnRect {
    fn from(r: Rect) -> Self {
        Self {
            min_x: r.min_x,
            min_y: r.min_y,
            max_x: r.max_x,
            max_y: r.max_y,
        }
    }
}

impl From<SnRect> for Rect {
    fn from(r: SnRect) -> Self {
        Self {
            min_x: r.min_x,
            min_y: r.min_y,
            max_x: r.max_x,
            max_y: r.max_y,
        }
    }
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct SnColor {
    pub r: u8,
    pub g: u8,
    pub b: u8,
    pub a: u8,
}

impl From<Color> for SnColor {
    fn from(c: Color) -> Self {
        Self {
            r: c.r,
            g: c.g,
            b: c.b,
            a: c.a,
        }
    }
}

impl From<SnColor> for Color {
    fn from(c: SnColor) -> Self {
        Self::rgba(c.r, c.g, c.b, c.a)
    }
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnBrushStyle {
    pub kind: u32,
    pub color: SnColor,
    pub width: f32,
    pub pressure_sensitivity: f32,
    pub nib_angle_rad: f32,
    pub pattern: u32,
}

impl From<BrushStyle> for SnBrushStyle {
    fn from(s: BrushStyle) -> Self {
        let (kind, nib_angle_rad) = match s.kind {
            BrushKind::Pen => (SN_BRUSH_PEN, 0.0),
            BrushKind::Pencil => (SN_BRUSH_PENCIL, 0.0),
            BrushKind::Calligraphy { nib_angle_rad } => (SN_BRUSH_CALLIGRAPHY, nib_angle_rad),
            BrushKind::HighlighterRound => (SN_BRUSH_HIGHLIGHTER_ROUND, 0.0),
            BrushKind::HighlighterSquare => (SN_BRUSH_HIGHLIGHTER_SQUARE, 0.0),
        };
        let pattern = match s.pattern {
            StrokePattern::Solid => SN_PATTERN_SOLID,
            StrokePattern::Dashed => SN_PATTERN_DASHED,
            StrokePattern::Dotted => SN_PATTERN_DOTTED,
        };
        Self {
            kind,
            color: s.color.into(),
            width: s.width,
            pressure_sensitivity: s.pressure_sensitivity,
            nib_angle_rad,
            pattern,
        }
    }
}

impl From<SnBrushStyle> for BrushStyle {
    fn from(s: SnBrushStyle) -> Self {
        let kind = match s.kind {
            SN_BRUSH_PENCIL => BrushKind::Pencil,
            SN_BRUSH_CALLIGRAPHY => BrushKind::Calligraphy {
                nib_angle_rad: if s.nib_angle_rad.is_finite() {
                    s.nib_angle_rad
                } else {
                    BrushKind::DEFAULT_CALLIGRAPHY_ANGLE
                },
            },
            SN_BRUSH_HIGHLIGHTER_ROUND => BrushKind::HighlighterRound,
            SN_BRUSH_HIGHLIGHTER_SQUARE => BrushKind::HighlighterSquare,
            _ => BrushKind::Pen,
        };
        let pattern = match s.pattern {
            SN_PATTERN_DASHED => StrokePattern::Dashed,
            SN_PATTERN_DOTTED => StrokePattern::Dotted,
            _ => StrokePattern::Solid,
        };
        BrushStyle::new(kind, s.color.into(), s.width, s.pressure_sensitivity).with_pattern(pattern)
    }
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnInputSample {
    pub canvas_x: f64,
    pub canvas_y: f64,
    pub pressure: f32,
    pub tilt_x: f32,
    pub tilt_y: f32,
    pub timestamp_ms: u64,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnStrokePoint {
    pub x: f32,
    pub y: f32,
    pub pressure: f32,
    pub radius: f32,
    pub tilt_x: f32,
    pub tilt_y: f32,
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct SnStrokeView {
    pub id: u64,
    pub style: SnBrushStyle,
    pub bounds: SnRect,
    pub points: *const SnStrokePoint,
    pub point_count: usize,
    pub selected: bool,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnImageView {
    pub id: u64,
    pub x: f64,
    pub y: f64,
    pub width: f64,
    pub height: f64,
    pub rotation_rad: f64,
    pub pixel_w: u32,
    pub pixel_h: u32,
    pub crop_left: f32,
    pub crop_top: f32,
    pub crop_right: f32,
    pub crop_bottom: f32,
    pub selected: bool,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnShapeEdge {
    pub ax: f32,
    pub ay: f32,
    pub bx: f32,
    pub by: f32,
    pub dashed: bool,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnShapeView {
    pub id: u64,
    pub kind: u32,
    pub x: f64,
    pub y: f64,
    pub width: f64,
    pub height: f64,
    pub rotation_rad: f64,
    pub corner_radius: f64,
    pub stroke_color: SnColor,
    pub fill_color: SnColor,
    pub stroke_width: f32,
    pub opacity: f32,
    pub pattern: u32,
    pub param_x: f32,
    pub param_y: f32,
    pub selected: bool,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnTextView {
    pub id: u64,
    pub x: f64,
    pub y: f64,
    pub width: f64,
    pub height: f64,
    pub rotation_rad: f64,
    pub font_size: f32,
    pub color: SnColor,
    pub bold: bool,
    pub italic: bool,
    pub underline: bool,
    pub align: u32,
    pub bullet_list: bool,
    pub selected: bool,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnSelectionInfo {
    pub active: bool,
    pub page_index: i32,
    pub bounds: SnRect,
    pub stroke_count: usize,
    pub shape_count: usize,
    pub text_count: usize,
    pub image_count: usize,
    pub single_kind: u32,
    pub single_id: u64,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnPageInfo {
    pub id: u64,
    pub width: f64,
    pub height: f64,
    pub offset_y: f64,
    pub background: SnColor,
    pub template_kind: u32,
    pub template_spacing: f64,
    pub stroke_count: usize,
    pub image_count: usize,
    pub shape_count: usize,
    pub text_count: usize,
    pub generation: u64,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnToolState {
    pub active_tool: u32,
    pub active_pen_slot: u32,
    pub pen_slot_count: u32,
    pub eraser_mode: u32,
    pub eraser_pencil_only: bool,
    pub ink_mode: u32,
    pub stabilizer_preset: u32,
    pub ui_theme: u32,
    pub toolbar_layout: u32,
    pub language: u32,
    pub back_to_pen_after_erase: bool,
    pub blackboard_mode: bool,
    pub hold_to_shape_enabled: bool,
    pub hold_to_shape_ms: u32,
    pub auto_save_enabled: bool,
    pub pen_only_palm_rejection: bool,
    pub can_undo: bool,
    pub can_redo: bool,
    pub dirty: bool,
    pub doc_rev: u64,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnShortcuts {
    pub pen: u8,
    pub eraser: u8,
    pub select: u8,
    pub lasso: u8,
    pub shape: u8,
    pub text: u8,
    pub ink_mode: u8,
    pub ruler: u8,
    pub spacer: u8,
    pub laser: u8,
    pub blackboard: u8,
    pub add_page: u8,
    pub focus_mode: u8,
    pub fullscreen: u8,
}

impl From<ShortcutSettings> for SnShortcuts {
    fn from(s: ShortcutSettings) -> Self {
        Self {
            pen: s.pen,
            eraser: s.eraser,
            select: s.select,
            lasso: s.lasso,
            shape: s.shape,
            text: s.text,
            ink_mode: s.ink_mode,
            ruler: s.ruler,
            spacer: s.spacer,
            laser: s.laser,
            blackboard: s.blackboard,
            add_page: s.add_page,
            focus_mode: s.focus_mode,
            fullscreen: s.fullscreen,
        }
    }
}

impl From<SnShortcuts> for ShortcutSettings {
    fn from(s: SnShortcuts) -> Self {
        Self {
            pen: s.pen,
            eraser: s.eraser,
            select: s.select,
            lasso: s.lasso,
            shape: s.shape,
            text: s.text,
            ink_mode: s.ink_mode,
            ruler: s.ruler,
            spacer: s.spacer,
            laser: s.laser,
            blackboard: s.blackboard,
            add_page: s.add_page,
            focus_mode: s.focus_mode,
            fullscreen: s.fullscreen,
        }
    }
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnCommitResult {
    pub committed: bool,
    pub page_index: i32,
    pub stroke_id: u64,
    pub dirty_rect: SnRect,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnEraseResult {
    pub erased_any: bool,
    pub page_index: i32,
    pub dirty_rect: SnRect,
    pub switched_back_to_pen: bool,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnDirtyResult {
    pub changed: bool,
    pub page_index: i32,
    pub dirty_rect: SnRect,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct SnPoint2D {
    pub x: f32,
    pub y: f32,
}

pub type SnStrokeCallback = extern "C" fn(stroke: *const SnStrokeView, user_data: *mut c_void);

pub type SnPdfBgRasterizeCallback = extern "C" fn(
    sha256_utf8: *const c_char,
    pdf_bytes: *const u8,
    pdf_len: usize,
    page_index: u32,
    target_width_px: u32,
    out_w: *mut u32,
    out_h: *mut u32,
    out_rgba_ptr: *mut *const u8,
    out_rgba_len: *mut usize,
    user_data: *mut c_void,
) -> bool;

pub(crate) fn decode_paper_template(kind: u32, spacing: f64) -> PaperTemplate {
    let sp = if spacing.is_finite() {
        spacing.clamp(12.0, 128.0)
    } else {
        36.0
    };
    match kind {
        SN_PAPER_BLANK => PaperTemplate::Blank,
        SN_PAPER_RULED => PaperTemplate::Ruled { spacing_px: sp },
        SN_PAPER_DOTTED => PaperTemplate::Dotted { spacing_px: sp },
        SN_PAPER_CORNELL => PaperTemplate::Cornell { spacing_px: sp },
        SN_PAPER_ISOMETRIC => PaperTemplate::Isometric { spacing_px: sp },
        SN_PAPER_MUSIC => PaperTemplate::MusicStaves { spacing_px: sp },
        _ => PaperTemplate::MathGrid { spacing_px: sp },
    }
}

pub(crate) fn encode_paper_template(t: PaperTemplate) -> (u32, f64) {
    match t {
        PaperTemplate::Blank => (SN_PAPER_BLANK, 36.0),
        PaperTemplate::Ruled { spacing_px } => (SN_PAPER_RULED, spacing_px),
        PaperTemplate::MathGrid { spacing_px } => (SN_PAPER_GRID, spacing_px),
        PaperTemplate::Dotted { spacing_px } => (SN_PAPER_DOTTED, spacing_px),
        PaperTemplate::Cornell { spacing_px } => (SN_PAPER_CORNELL, spacing_px),
        PaperTemplate::Isometric { spacing_px } => (SN_PAPER_ISOMETRIC, spacing_px),
        PaperTemplate::MusicStaves { spacing_px } => (SN_PAPER_MUSIC, spacing_px),
    }
}

pub(crate) fn encode_eraser_mode(m: EraserMode) -> u32 {
    match m {
        EraserMode::Stroke => SN_ERASER_WHOLE_STROKE,
        EraserMode::Segment(EraserSize::Small) => SN_ERASER_SEGMENT_SMALL,
        EraserMode::Segment(EraserSize::Medium) => SN_ERASER_SEGMENT_MEDIUM,
        EraserMode::Segment(EraserSize::Large) => SN_ERASER_SEGMENT_LARGE,
    }
}

pub(crate) fn decode_eraser_mode(code: u32) -> EraserMode {
    match code {
        SN_ERASER_WHOLE_STROKE => EraserMode::Stroke,
        SN_ERASER_SEGMENT_SMALL => EraserMode::Segment(EraserSize::Small),
        SN_ERASER_SEGMENT_LARGE => EraserMode::Segment(EraserSize::Large),
        _ => EraserMode::Segment(EraserSize::Medium),
    }
}

pub(crate) fn encode_stabilizer(p: StabilizerPreset) -> u32 {
    match p {
        StabilizerPreset::Off => SN_STABILIZER_NONE,
        StabilizerPreset::Light => SN_STABILIZER_LIGHT,
        StabilizerPreset::Medium => SN_STABILIZER_MEDIUM,
        StabilizerPreset::Strong => SN_STABILIZER_HEAVY,
    }
}

pub(crate) fn decode_stabilizer(code: u32) -> StabilizerPreset {
    match code {
        SN_STABILIZER_NONE => StabilizerPreset::Off,
        SN_STABILIZER_MEDIUM => StabilizerPreset::Medium,
        SN_STABILIZER_HEAVY => StabilizerPreset::Strong,
        _ => StabilizerPreset::Light,
    }
}

pub(crate) fn make_render_point(
    prev: Option<StrokePoint>,
    curr: StrokePoint,
    next: Option<StrokePoint>,
    style: BrushStyle,
    pressure_gamma: f32,
) -> SnStrokePoint {
    let a = prev.map_or(curr.pos, |p| p.pos);
    let b = next.map_or(curr.pos, |p| p.pos);
    let (dx, dy) = if prev.is_some() || next.is_some() {
        (b.x - a.x, b.y - a.y)
    } else {
        (1.0, 0.0)
    };
    let radius = effective_radius_with_gamma(style, curr, dx, dy, pressure_gamma) as f32;
    SnStrokePoint {
        x: curr.pos.x as f32,
        y: curr.pos.y as f32,
        pressure: curr.pressure,
        radius,
        tilt_x: curr.tilt_x,
        tilt_y: curr.tilt_y,
    }
}

pub(crate) fn fill_render_points(
    points: &[StrokePoint],
    style: BrushStyle,
    pressure_gamma: f32,
    out: &mut Vec<SnStrokePoint>,
) {
    out.clear();
    out.reserve(points.len());
    let n = points.len();
    for (i, pt) in points.iter().enumerate() {
        let prev = if i > 0 { Some(points[i - 1]) } else { None };
        let next = if i + 1 < n { Some(points[i + 1]) } else { None };
        out.push(make_render_point(prev, *pt, next, style, pressure_gamma));
    }
}

pub(crate) fn point_in_polygon(px: f32, py: f32, poly: &[SnPoint2D]) -> bool {
    if poly.len() < 3 {
        return false;
    }
    let mut inside = false;
    let mut j = poly.len() - 1;
    for i in 0..poly.len() {
        let xi = poly[i].x;
        let yi = poly[i].y;
        let xj = poly[j].x;
        let yj = poly[j].y;
        let intersect =
            ((yi > py) != (yj > py)) && (px < (xj - xi) * (py - yi) / ((yj - yi) + 1e-12) + xi);
        if intersect {
            inside = !inside;
        }
        j = i;
    }
    inside
}
