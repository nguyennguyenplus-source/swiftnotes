//! Core `SnEngine` state container, lifecycle exports, ABI handshake, and error reporting.

#![allow(unsafe_code, clippy::not_unsafe_ptr_arg_deref)]

use std::collections::{HashMap, HashSet};
use std::ffi::c_char;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::path::PathBuf;
use std::sync::Arc;

use swiftnote_core::{
    AppLanguage, AppSettings, BrushKind, BrushStyle, CloudFolderInfo, Color, DirtyRegion, Document,
    EraserMode, FileFingerprint, ImageEntity, ImageId, LibraryEntry, PageId, PagePoint,
    PaperTemplate, RecognizedShape, Rect, ShapeEntity, ShapeId, ShortcutSettings, Stroke, StrokeId,
    StrokePoint, StrokeSmoother, TextEntity, TextId, ToolbarLayout, UiThemeMode, UndoStack,
    VaultKeySession,
};

use crate::autosave::AutoSaveWorker;
use crate::guard::{ffi_guard, LAST_FFI_PANIC};
use crate::types::{
    sanitized_canvas, SnAbiLayout, SnDirtyResult, SnPoint2D, SnStrokePoint, SN_ABI_VERSION,
    SN_TOOL_PEN,
};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(crate) enum FfiInkMode {
    Freehand,
    StraightLine,
    InkToShape,
}

pub(crate) struct ActiveWetStroke {
    pub(crate) page_id: PageId,
    pub(crate) page_index: usize,
    pub(crate) style: BrushStyle,
    pub(crate) points: Vec<StrokePoint>,
    pub(crate) render_points: Vec<SnStrokePoint>,
    pub(crate) raw_tail: Option<StrokePoint>,
    pub(crate) predicted_tail_count: usize,
    pub(crate) wet_serial: u64,
    pub(crate) shape_locked: bool,
    pub(crate) shape_is_line: bool,
    pub(crate) shape_origin_points: Vec<StrokePoint>,
    pub(crate) shape_center: PagePoint,
    pub(crate) shape_lock_radius: f64,
    pub(crate) recognized_shape: Option<RecognizedShape>,
    pub(crate) recognized_origin: Option<RecognizedShape>,
}

pub(crate) struct ActiveEraserSession {
    pub(crate) page_id: PageId,
    pub(crate) page_index: usize,
    pub(crate) last_pos: PagePoint,
    pub(crate) erased_any: bool,
    pub(crate) initial_removed: HashMap<StrokeId, Stroke>,
    pub(crate) current_added: HashMap<StrokeId, Stroke>,
    pub(crate) removed_shapes: HashMap<ShapeId, ShapeEntity>,
    pub(crate) dirty_rect: Option<Rect>,
}

pub(crate) struct ActiveSelection {
    pub(crate) page_id: PageId,
    pub(crate) stroke_ids: HashSet<StrokeId>,
    pub(crate) shape_ids: HashSet<ShapeId>,
    pub(crate) text_ids: HashSet<TextId>,
    pub(crate) image_ids: HashSet<ImageId>,
    pub(crate) dragging: bool,
    pub(crate) drag_start_page: PagePoint,
    pub(crate) drag_last_page: PagePoint,
    pub(crate) drag_originals: Vec<Stroke>,
    pub(crate) drag_orig_shapes: Vec<ShapeEntity>,
    pub(crate) drag_orig_texts: Vec<TextEntity>,
    pub(crate) drag_orig_images: Vec<ImageEntity>,
    pub(crate) drag_total_dx: f64,
    pub(crate) drag_total_dy: f64,
    pub(crate) transforming: bool,
    pub(crate) transform_changed: bool,
}

impl ActiveSelection {
    pub(crate) fn new(page_id: PageId) -> Self {
        Self {
            page_id,
            stroke_ids: HashSet::new(),
            shape_ids: HashSet::new(),
            text_ids: HashSet::new(),
            image_ids: HashSet::new(),
            dragging: false,
            drag_start_page: PagePoint::new(0.0, 0.0),
            drag_last_page: PagePoint::new(0.0, 0.0),
            drag_originals: Vec::new(),
            drag_orig_shapes: Vec::new(),
            drag_orig_texts: Vec::new(),
            drag_orig_images: Vec::new(),
            drag_total_dx: 0.0,
            drag_total_dy: 0.0,
            transforming: false,
            transform_changed: false,
        }
    }

    pub(crate) fn total_count(&self) -> usize {
        self.stroke_ids.len() + self.shape_ids.len() + self.text_ids.len() + self.image_ids.len()
    }
}

pub(crate) struct SelectedImage {
    pub(crate) page_id: PageId,
    pub(crate) image_id: ImageId,
    pub(crate) transform_before: Option<ImageEntity>,
}

pub(crate) struct ShapeTransformSnapshot {
    pub(crate) page_id: PageId,
    pub(crate) shape_id: ShapeId,
    pub(crate) before: ShapeEntity,
}

pub(crate) struct TextTransformSnapshot {
    pub(crate) page_id: PageId,
    pub(crate) text_id: TextId,
    pub(crate) before: TextEntity,
}

pub(crate) struct SelectionColorSnapshot {
    pub(crate) page_id: PageId,
    pub(crate) strokes: Vec<Stroke>,
    pub(crate) shapes: Vec<ShapeEntity>,
    pub(crate) texts: Vec<TextEntity>,
}

pub struct SnEngine {
    pub(crate) doc: Document,
    pub(crate) undo: UndoStack,
    pub(crate) pen_slots: Vec<BrushStyle>,
    pub(crate) active_pen_slot: usize,
    pub(crate) active_tool: u32,
    pub(crate) eraser_mode: EraserMode,
    pub(crate) eraser_pencil_only: bool,
    pub(crate) ink_mode: FfiInkMode,
    pub(crate) back_to_pen: bool,
    pub(crate) ui_theme: UiThemeMode,
    pub(crate) toolbar_layout: ToolbarLayout,
    pub(crate) language: AppLanguage,
    pub(crate) blackboard_mode: bool,
    pub(crate) pen_only_palm_rejection: bool,
    pub(crate) hold_to_shape_enabled: bool,
    pub(crate) hold_to_shape_ms: u32,
    pub(crate) auto_save_enabled: bool,
    pub(crate) nib_prediction_enabled: bool,
    pub(crate) scribble_erase_enabled: bool,
    pub(crate) laser_spotlight: bool,
    pub(crate) latex_auto_render: bool,
    pub(crate) audio_ink_sync_highlight: bool,
    pub(crate) pressure_gamma: f32,
    pub(crate) audio_recording_active: bool,
    pub(crate) audio_recording_started_ms: u64,
    pub(crate) pending_audio_links: Vec<(PageId, StrokeId, u64)>,
    pub(crate) audio_playback_active: bool,
    pub(crate) audio_playback_clip_id: String,
    pub(crate) audio_playback_ms: u64,
    pub(crate) shortcuts: ShortcutSettings,
    pub(crate) recent_files: Vec<String>,
    pub(crate) custom_colors: Vec<Color>,
    pub(crate) high_contrast: bool,
    pub(crate) reduced_motion: bool,
    pub(crate) ui_scale: f32,
    pub(crate) linux_renderer_pref: u32,
    pub(crate) vault_dir: String,
    pub(crate) cloud_conflict_safe: bool,
    pub(crate) e2ee_auto_lock_minimize: bool,
    pub(crate) pinned_notebooks: Vec<String>,
    pub(crate) vault_session: Option<Arc<VaultKeySession>>,
    pub(crate) last_saved_path: Option<PathBuf>,
    pub(crate) last_saved_fp: Option<FileFingerprint>,
    pub(crate) cloud_folders_cache: Vec<CloudFolderInfo>,
    pub(crate) library_cache: Vec<LibraryEntry>,
    pub(crate) outline_cache: Vec<(String, usize, u8)>,
    pub(crate) search_hits_cache: Vec<swiftnote_render::DocSearchHit>,
    pub(crate) smoother: StrokeSmoother,
    pub(crate) wet: Option<ActiveWetStroke>,
    pub(crate) eraser: Option<ActiveEraserSession>,
    pub(crate) lasso_page_id: Option<PageId>,
    pub(crate) lasso_polygon: Vec<SnPoint2D>,
    pub(crate) selection: Option<ActiveSelection>,
    pub(crate) selected_image: Option<SelectedImage>,
    pub(crate) shape_transform: Option<ShapeTransformSnapshot>,
    pub(crate) text_transform: Option<TextTransformSnapshot>,
    pub(crate) selection_color_snapshot: Option<SelectionColorSnapshot>,
    pub(crate) page_generations: HashMap<PageId, u64>,
    pub(crate) page_offsets_y: Vec<f64>,
    pub(crate) total_canvas_h: f64,
    pub(crate) max_canvas_w: f64,
    pub(crate) next_wet_serial: u64,
    pub(crate) dirty: bool,
    pub(crate) doc_rev: u64,
    pub(crate) autosave: AutoSaveWorker,
    pub(crate) scratch_points: Vec<SnStrokePoint>,
    pub(crate) scratch_hits: HashSet<StrokeId>,
    pub(crate) last_error: String,
}

impl SnEngine {
    pub(crate) fn new_default() -> Self {
        let defaults = AppSettings::default();
        let mut doc = Document::new("grid");
        if let Some(first_id) = doc.pages().first().map(|p| p.id) {
            if let Ok(page) = doc.page_mut(first_id) {
                page.template = defaults.default_paper;
                page.background = Color::WHITE;
            }
        }
        let mut gens = HashMap::new();
        for p in doc.pages() {
            gens.insert(p.id, 1);
        }
        let mut eng = Self {
            doc,
            undo: UndoStack::new(250),
            pen_slots: defaults.pen_slots,
            active_pen_slot: defaults.active_pen_slot,
            active_tool: SN_TOOL_PEN,
            eraser_mode: defaults.eraser_mode,
            eraser_pencil_only: defaults.eraser_pencil_only,
            ink_mode: match defaults.ink_mode {
                1 => FfiInkMode::StraightLine,
                2 => FfiInkMode::InkToShape,
                _ => FfiInkMode::Freehand,
            },
            back_to_pen: defaults.back_to_pen_after_erase,
            ui_theme: defaults.ui_theme,
            toolbar_layout: defaults.toolbar_layout,
            language: defaults.language,
            blackboard_mode: defaults.blackboard_mode,
            pen_only_palm_rejection: defaults.pen_only_palm_rejection,
            hold_to_shape_enabled: defaults.hold_to_shape_enabled,
            hold_to_shape_ms: defaults.hold_to_shape_ms,
            auto_save_enabled: defaults.auto_save_enabled,
            nib_prediction_enabled: defaults.nib_prediction_enabled,
            scribble_erase_enabled: defaults.scribble_erase_enabled,
            laser_spotlight: defaults.laser_spotlight,
            latex_auto_render: defaults.latex_auto_render,
            audio_ink_sync_highlight: defaults.audio_ink_sync_highlight,
            pressure_gamma: defaults.pressure_gamma,
            audio_recording_active: false,
            audio_recording_started_ms: 0,
            pending_audio_links: Vec::new(),
            audio_playback_active: false,
            audio_playback_clip_id: String::new(),
            audio_playback_ms: 0,
            shortcuts: defaults.shortcuts,
            recent_files: defaults.recent_files,
            custom_colors: defaults.custom_colors,
            high_contrast: defaults.high_contrast,
            reduced_motion: defaults.reduced_motion,
            ui_scale: defaults.ui_scale,
            linux_renderer_pref: defaults.linux_renderer_pref,
            vault_dir: defaults.vault_dir,
            cloud_conflict_safe: defaults.cloud_conflict_safe,
            e2ee_auto_lock_minimize: defaults.e2ee_auto_lock_minimize,
            pinned_notebooks: defaults.pinned_notebooks,
            vault_session: None,
            last_saved_path: None,
            last_saved_fp: None,
            cloud_folders_cache: Vec::new(),
            library_cache: Vec::new(),
            outline_cache: Vec::new(),
            search_hits_cache: Vec::new(),
            smoother: StrokeSmoother::from_preset(defaults.stabilizer),
            wet: None,
            eraser: None,
            lasso_page_id: None,
            lasso_polygon: Vec::with_capacity(256),
            selection: None,
            selected_image: None,
            shape_transform: None,
            text_transform: None,
            selection_color_snapshot: None,
            page_generations: gens,
            page_offsets_y: Vec::new(),
            total_canvas_h: 0.0,
            max_canvas_w: 0.0,
            next_wet_serial: 1,
            dirty: false,
            doc_rev: 0,
            autosave: AutoSaveWorker::new(),
            scratch_points: Vec::with_capacity(512),
            scratch_hits: HashSet::with_capacity(256),
            last_error: String::new(),
        };
        eng.rebuild_page_layout_cache();
        eng
    }

    pub(crate) fn export_settings(&self) -> AppSettings {
        let default_paper = self
            .doc
            .pages()
            .first()
            .map_or(PaperTemplate::MathGrid { spacing_px: 36.0 }, |p| p.template);
        let mut s = AppSettings {
            schema_version: swiftnote_core::SETTINGS_SCHEMA_VERSION,
            pen_slots: self.pen_slots.clone(),
            active_pen_slot: self.active_pen_slot,
            ui_theme: self.ui_theme,
            toolbar_layout: self.toolbar_layout,
            language: self.language,
            blackboard_mode: self.blackboard_mode,
            default_paper,
            stabilizer: self.smoother.preset(),
            back_to_pen_after_erase: self.back_to_pen,
            eraser_pencil_only: self.eraser_pencil_only,
            pen_only_palm_rejection: self.pen_only_palm_rejection,
            hold_to_shape_enabled: self.hold_to_shape_enabled,
            hold_to_shape_ms: self.hold_to_shape_ms,
            auto_save_enabled: self.auto_save_enabled,
            nib_prediction_enabled: self.nib_prediction_enabled,
            scribble_erase_enabled: self.scribble_erase_enabled,
            laser_spotlight: self.laser_spotlight,
            latex_auto_render: self.latex_auto_render,
            audio_ink_sync_highlight: self.audio_ink_sync_highlight,
            eraser_mode: self.eraser_mode,
            ink_mode: match self.ink_mode {
                FfiInkMode::Freehand => 0,
                FfiInkMode::StraightLine => 1,
                FfiInkMode::InkToShape => 2,
            },
            custom_colors: self.custom_colors.clone(),
            high_contrast: self.high_contrast,
            reduced_motion: self.reduced_motion,
            ui_scale: self.ui_scale,
            linux_renderer_pref: self.linux_renderer_pref,
            pressure_gamma: self.pressure_gamma,
            shortcuts: self.shortcuts.clone(),
            recent_files: self.recent_files.clone(),
            vault_dir: self.vault_dir.clone(),
            cloud_conflict_safe: self.cloud_conflict_safe,
            e2ee_auto_lock_minimize: self.e2ee_auto_lock_minimize,
            pinned_notebooks: self.pinned_notebooks.clone(),
        };
        s.sanitize();
        s
    }

    pub(crate) fn apply_settings(&mut self, mut s: AppSettings) {
        s.sanitize();
        self.pen_slots = s.pen_slots;
        self.active_pen_slot = s.active_pen_slot;
        self.eraser_mode = s.eraser_mode;
        self.ink_mode = match s.ink_mode {
            1 => FfiInkMode::StraightLine,
            2 => FfiInkMode::InkToShape,
            _ => FfiInkMode::Freehand,
        };
        self.custom_colors = s.custom_colors;
        self.high_contrast = s.high_contrast;
        self.reduced_motion = s.reduced_motion;
        self.ui_scale = s.ui_scale;
        self.linux_renderer_pref = s.linux_renderer_pref;
        self.ui_theme = s.ui_theme;
        self.toolbar_layout = s.toolbar_layout;
        self.language = s.language;
        self.blackboard_mode = s.blackboard_mode;
        self.smoother.set_preset(s.stabilizer);
        self.back_to_pen = s.back_to_pen_after_erase;
        self.eraser_pencil_only = s.eraser_pencil_only;
        self.pen_only_palm_rejection = s.pen_only_palm_rejection;
        self.hold_to_shape_enabled = s.hold_to_shape_enabled;
        self.hold_to_shape_ms = s.hold_to_shape_ms;
        self.auto_save_enabled = s.auto_save_enabled;
        self.nib_prediction_enabled = s.nib_prediction_enabled;
        self.scribble_erase_enabled = s.scribble_erase_enabled;
        self.laser_spotlight = s.laser_spotlight;
        self.latex_auto_render = s.latex_auto_render;
        self.audio_ink_sync_highlight = s.audio_ink_sync_highlight;
        self.pressure_gamma = s.pressure_gamma;
        self.shortcuts = s.shortcuts;
        self.recent_files = s.recent_files;
        self.vault_dir = s.vault_dir;
        self.cloud_conflict_safe = s.cloud_conflict_safe;
        self.e2ee_auto_lock_minimize = s.e2ee_auto_lock_minimize;
        self.pinned_notebooks = s.pinned_notebooks;
        if self.doc.pages().len() == 1 && self.doc.pages()[0].stroke_count() == 0 {
            if let Some(pid) = self.doc.pages().first().map(|p| p.id) {
                if let Ok(page) = self.doc.page_mut(pid) {
                    page.template = s.default_paper;
                }
                self.bump_page_gen(pid);
            }
        }
    }

    pub(crate) fn current_pen_style(&self) -> BrushStyle {
        self.pen_slots
            .get(self.active_pen_slot)
            .copied()
            .unwrap_or_else(|| BrushStyle::new(BrushKind::Pen, Color::BLACK, 2.5, 0.65))
    }

    pub(crate) fn bump_page_gen(&mut self, page_id: PageId) {
        let entry = self.page_generations.entry(page_id).or_insert(1);
        *entry = entry.wrapping_add(1);
        self.doc_rev = self.doc_rev.wrapping_add(1);
    }

    pub(crate) fn mark_doc_mutated(&mut self) {
        self.dirty = true;
        self.doc_rev = self.doc_rev.wrapping_add(1);
    }

    /// Flushes any in-flight background Auto-Save, installs `doc`, clears all ephemeral editor
    /// state (including active transform snapshots), and monotonically advances `doc_rev`.
    pub(crate) fn replace_document(&mut self, doc: Document) {
        self.autosave.flush();
        self.doc = doc;
        self.vault_session = None;
        self.last_saved_path = None;
        self.last_saved_fp = None;
        self.outline_cache.clear();
        self.search_hits_cache.clear();
        self.audio_recording_active = false;
        self.pending_audio_links.clear();
        self.audio_playback_active = false;
        self.audio_playback_clip_id.clear();
        self.undo = UndoStack::new(250);
        self.wet = None;
        self.eraser = None;
        self.lasso_page_id = None;
        self.lasso_polygon.clear();
        self.selection = None;
        self.selected_image = None;
        self.shape_transform = None;
        self.text_transform = None;
        self.selection_color_snapshot = None;
        self.page_generations.clear();
        for p in self.doc.pages() {
            self.page_generations.insert(p.id, 1);
        }
        self.rebuild_page_layout_cache();
        self.dirty = false;
        self.doc_rev = self.doc_rev.wrapping_add(1);
        self.last_error.clear();
    }

    pub(crate) fn rebuild_page_layout_cache(&mut self) {
        let pages = self.doc.pages();
        let gap = self.doc.page_gap;
        self.page_offsets_y.clear();
        self.page_offsets_y.reserve(pages.len());
        let mut y = 0.0_f64;
        let mut max_w = 0.0_f64;
        for (i, page) in pages.iter().enumerate() {
            self.page_offsets_y.push(y);
            max_w = max_w.max(page.size.width);
            y += page.size.height;
            if i + 1 < pages.len() {
                y += gap;
            }
        }
        self.total_canvas_h = y;
        self.max_canvas_w = max_w;
    }

    pub(crate) fn append_page_layout_entry(&mut self, width: f64, height: f64) {
        let pages_len = self.doc.pages().len();
        if self.page_offsets_y.len() + 1 != pages_len {
            self.rebuild_page_layout_cache();
            return;
        }
        let y = if self.page_offsets_y.is_empty() {
            0.0
        } else {
            self.total_canvas_h + self.doc.page_gap
        };
        self.page_offsets_y.push(y);
        self.total_canvas_h = y + height;
        self.max_canvas_w = self.max_canvas_w.max(width);
    }

    pub(crate) fn page_index_of(&self, page_id: PageId) -> Option<usize> {
        self.doc.pages().iter().position(|p| p.id == page_id)
    }

    pub(crate) fn page_offset_y(&self, page_index: usize) -> Option<f64> {
        self.page_offsets_y.get(page_index).copied()
    }

    pub(crate) fn page_index_at_y(&self, canvas_y: f64) -> usize {
        let pages = self.doc.pages();
        let n = pages.len();
        if n <= 1 || self.page_offsets_y.len() != n {
            return 0;
        }
        let half_gap = self.doc.page_gap * 0.5;
        let mut lo = 0usize;
        let mut hi = n - 1;
        while lo < hi {
            let mid = lo + (hi - lo) / 2;
            let boundary = self.page_offsets_y[mid] + pages[mid].size.height + half_gap;
            if canvas_y < boundary {
                hi = mid;
            } else {
                lo = mid + 1;
            }
        }
        lo
    }

    pub(crate) fn locate_page_clamped(
        &self,
        canvas_x: f64,
        canvas_y: f64,
    ) -> Option<(usize, PageId, PagePoint)> {
        let pt = sanitized_canvas(canvas_x, canvas_y);
        if let Some((pid, ppos)) = self.doc.canvas_to_page(pt) {
            let idx = self.page_index_of(pid)?;
            return Some((idx, pid, ppos));
        }
        let pages = self.doc.pages();
        if pages.is_empty() {
            return None;
        }
        let mut best_idx = 0usize;
        let mut best_dist = f64::INFINITY;
        let mut y = 0.0;
        for (i, page) in pages.iter().enumerate() {
            let dist = if pt.y < y {
                y - pt.y
            } else if pt.y > y + page.size.height {
                pt.y - (y + page.size.height)
            } else {
                0.0
            };
            if dist < best_dist {
                best_dist = dist;
                best_idx = i;
            }
            y += page.size.height + self.doc.page_gap;
        }
        let page = &pages[best_idx];
        let ppos = self.doc.canvas_to_specific_page(page.id, pt)?;
        Some((best_idx, page.id, ppos))
    }

    pub(crate) fn dirty_from_region(&mut self, region: Option<DirtyRegion>) -> SnDirtyResult {
        if let Some(reg) = region {
            self.bump_page_gen(reg.page_id);
            self.dirty = true;
            let idx = self.page_index_of(reg.page_id).map_or(-1, |i| i as i32);
            SnDirtyResult {
                changed: true,
                page_index: idx,
                dirty_rect: reg.rect.into(),
            }
        } else {
            SnDirtyResult::default()
        }
    }

    pub(crate) fn copy_str_to_c(src: &str, out_buf: *mut c_char, buf_cap: usize) -> usize {
        let bytes = src.as_bytes();
        if out_buf.is_null() || buf_cap == 0 {
            return bytes.len();
        }
        let mut copy_len = bytes.len().min(buf_cap.saturating_sub(1));
        while copy_len > 0 && !src.is_char_boundary(copy_len) {
            copy_len -= 1;
        }
        // SAFETY: Caller provides a valid writable buffer of at least `buf_cap` bytes.
        unsafe {
            std::ptr::copy_nonoverlapping(bytes.as_ptr(), out_buf.cast::<u8>(), copy_len);
            *out_buf.add(copy_len) = 0;
        }
        bytes.len()
    }
}

#[no_mangle]
pub extern "C" fn sn_abi_version() -> u32 {
    ffi_guard(|| SN_ABI_VERSION)
}

#[no_mangle]
pub extern "C" fn sn_abi_layout(out_layout: *mut SnAbiLayout) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid writable `SnAbiLayout` pointer (or null).
        if let Some(out) = unsafe { out_layout.as_mut() } {
            *out = SnAbiLayout::current();
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_engine_new() -> *mut SnEngine {
    ffi_guard(|| Box::into_raw(Box::new(SnEngine::new_default())))
}

#[no_mangle]
pub extern "C" fn sn_engine_free(engine: *mut SnEngine) {
    ffi_guard(|| {
        if engine.is_null() {
            return;
        }
        // SAFETY: `engine` was created by `sn_engine_new` via `Box::into_raw`.
        unsafe {
            drop(Box::from_raw(engine));
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_last_error(
    engine: *const SnEngine,
    out_buf: *mut c_char,
    buf_cap: usize,
) -> usize {
    catch_unwind(AssertUnwindSafe(|| {
        let panic_msg = LAST_FFI_PANIC.with(|slot| slot.borrow().clone());
        if !panic_msg.is_empty() {
            return SnEngine::copy_str_to_c(&panic_msg, out_buf, buf_cap);
        }
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        SnEngine::copy_str_to_c(&eng.last_error, out_buf, buf_cap)
    }))
    .unwrap_or(0)
}
