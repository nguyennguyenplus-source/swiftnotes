use std::cell::RefCell;
use std::collections::{HashMap, VecDeque};
use std::path::PathBuf;
use std::rc::Rc;
use std::sync::Arc;
use std::time::{Duration, Instant};

use gtk4::{gdk, glib};
use swiftnote_core::{
    compute_segment_erase, find_strokes_to_erase, recognize_shape, snap_straight_line, ActiveTool,
    BrushStyle, CanvasPoint, Color, Command, Document, EraserMode, InkMode, InputMode, Page,
    PageId, PagePoint, PaperTemplate, Rect, ScreenPoint, StabilizerPreset, Stroke, StrokeId,
    StrokeOutlineBuilder, StrokePoint, StrokeSmoother, ToolState, UndoStack, ViewportTransform,
};
use swiftnote_render::{
    scale_for_bucket, visible_tile_keys, zoom_bucket_for, CompletedTile, TileCache, TileKey,
    TileWorkerPool, TILE_SIZE,
};

#[derive(Debug, Clone, Copy, PartialEq)]
enum GestureKind {
    None,
    Drawing {
        page_id: PageId,
    },
    Erasing {
        page_id: PageId,
        mode: EraserMode,
        last_pt: PagePoint,
        erased_any: bool,
        was_hardware_tip: bool,
    },
    Laser,
    Panning {
        last_screen: ScreenPoint,
    },
}

/// Live stroke currently being drawn, rendered directly on GPU via GTK 4.14 `gsk::PathBuilder`.
#[derive(Debug, Clone)]
pub struct ActiveWetStroke {
    pub page_id: PageId,
    pub style: BrushStyle,
    pub points: Vec<StrokePoint>,
    pub straight_line_preview: bool,
}

/// Recently committed stroke kept as a lightweight GPU vector overlay until its background tile lands.
#[derive(Debug, Clone)]
pub struct DryingStroke {
    pub page_id: PageId,
    pub stroke: Stroke,
    pub target_generation: u64,
    pub created_at: Instant,
}

/// A single fading laser-pointer sample in screen coordinates.
#[derive(Debug, Clone, Copy)]
pub struct LaserSample {
    pub pos: ScreenPoint,
    pub created_at: Instant,
}

/// Value-copied snapshot sent to toolbar/statusbar callbacks so UI syncing NEVER re-borrows `RefCell`.
#[derive(Debug, Clone)]
pub struct UiSnapshot {
    pub active_tool: ActiveTool,
    pub pen_slots: Vec<BrushStyle>,
    pub can_undo: bool,
    pub can_redo: bool,
    pub zoom_percent: i32,
    pub current_page_one_based: usize,
    pub page_count: usize,
    pub ink_mode: InkMode,
    pub stabilizer: StabilizerPreset,
    pub title: String,
    pub has_unsaved_changes: bool,
}

/// Central mutable editor state owned on the GTK main thread.
pub struct EditorState {
    pub doc: Document,
    pub current_file: Option<PathBuf>,
    pub has_unsaved_changes: bool,
    pub history: UndoStack,
    pub tool: ToolState,
    pub viewport: ViewportTransform,
    pub smoother: StrokeSmoother,
    pub tile_cache: TileCache,
    pub textures: HashMap<TileKey, gdk::MemoryTexture>,
    pub worker_pool: TileWorkerPool,
    pub active_stroke: Option<ActiveWetStroke>,
    pub drying_strokes: Vec<DryingStroke>,
    pub laser_trail: VecDeque<LaserSample>,
    pub wet_scratch: StrokeOutlineBuilder,
    pub hover_screen: Option<ScreenPoint>,
    pub scale_factor: f64,
    pub space_pan_held: bool,
    pub shift_line_held: bool,
    pub last_widget_height: f64,
    gesture: GestureKind,
    active_button: Option<u32>,
    pending_erase_removed: Vec<Stroke>,
    pending_erase_added: Vec<Stroke>,
    completed_scratch: Vec<CompletedTile>,
    page_snapshots: HashMap<PageId, Arc<Page>>,
    /// Deferred trigger that schedules UI synchronization on the next GLib idle tick (NEVER runs
    /// GTK widget mutators synchronously while `RefCell<EditorState>` is mutably borrowed!).
    ui_sync_trigger: Option<Box<dyn Fn()>>,
}

pub type SharedState = Rc<RefCell<EditorState>>;

impl EditorState {
    pub const LASER_TTL: Duration = Duration::from_millis(550);

    pub fn new() -> anyhow::Result<Self> {
        let doc = Document::new("Untitled");
        let worker_pool = TileWorkerPool::new(0)?;
        let mut state = Self {
            doc,
            current_file: None,
            has_unsaved_changes: false,
            history: UndoStack::default(),
            tool: ToolState::new(),
            viewport: ViewportTransform::new(500.0, 28.0, 1.0),
            smoother: StrokeSmoother::from_preset(StabilizerPreset::Light),
            tile_cache: TileCache::default(),
            textures: HashMap::new(),
            worker_pool,
            active_stroke: None,
            drying_strokes: Vec::new(),
            laser_trail: VecDeque::with_capacity(128),
            wet_scratch: StrokeOutlineBuilder::with_capacity(256),
            hover_screen: None,
            scale_factor: 1.0,
            space_pan_held: false,
            shift_line_held: false,
            last_widget_height: 800.0,
            gesture: GestureKind::None,
            active_button: None,
            pending_erase_removed: Vec::new(),
            pending_erase_added: Vec::new(),
            completed_scratch: Vec::with_capacity(32),
            page_snapshots: HashMap::new(),
            ui_sync_trigger: None,
        };
        state.refresh_page_snapshots();
        Ok(state)
    }

    pub fn set_ui_sync_trigger(&mut self, trigger: impl Fn() + 'static) {
        self.ui_sync_trigger = Some(Box::new(trigger));
    }

    #[must_use]
    pub fn ui_snapshot(&self) -> UiSnapshot {
        let center_y = self
            .viewport
            .screen_to_canvas(ScreenPoint::new(0.0, self.last_widget_height * 0.5))
            .y;
        let mut current_page = 1_usize;
        let mut y = 0.0_f64;
        for (idx, p) in self.doc.pages().iter().enumerate() {
            let next_y = y + p.size.height + self.doc.page_gap;
            if center_y >= y || idx == 0 {
                current_page = idx + 1;
            }
            if center_y < next_y {
                break;
            }
            y = next_y;
        }
        UiSnapshot {
            active_tool: self.tool.active(),
            pen_slots: self.tool.pen_slots().to_vec(),
            can_undo: self.history.can_undo(),
            can_redo: self.history.can_redo(),
            zoom_percent: (self.viewport.zoom * 100.0).round() as i32,
            current_page_one_based: current_page,
            page_count: self.doc.pages().len(),
            ink_mode: self.tool.ink_mode,
            stabilizer: self.smoother.preset(),
            title: self.doc.title.clone(),
            has_unsaved_changes: self.has_unsaved_changes,
        }
    }

    pub fn notify_ui_changed(&self) {
        if let Some(trigger) = &self.ui_sync_trigger {
            trigger();
        }
    }

    #[must_use]
    pub fn is_in_gesture(&self) -> bool {
        self.gesture != GestureKind::None
    }

    #[must_use]
    pub const fn active_button(&self) -> Option<u32> {
        self.active_button
    }

    /// Updates `Shift` straight-line preview immediately even if the pen is stationary.
    pub fn set_shift_held(&mut self, held: bool) -> bool {
        self.shift_line_held = held;
        if let Some(active) = self.active_stroke.as_mut() {
            if active.straight_line_preview != held {
                active.straight_line_preview = held;
                return true;
            }
        }
        false
    }

    /// Clears transient modifier states and finishes any active gesture when window focus is lost.
    pub fn on_window_focus_lost(&mut self) -> bool {
        self.space_pan_held = false;
        self.shift_line_held = false;
        self.hover_screen = None;
        if self.is_in_gesture() {
            self.end_pointer()
        } else {
            false
        }
    }

    pub fn replace_document(&mut self, doc: Document, path: Option<PathBuf>) {
        self.doc = doc;
        self.current_file = path;
        self.has_unsaved_changes = false;
        self.history = UndoStack::default();
        self.gesture = GestureKind::None;
        self.active_button = None;
        self.active_stroke = None;
        self.drying_strokes.clear();
        self.pending_erase_removed.clear();
        self.pending_erase_added.clear();
        self.tile_cache = TileCache::default();
        self.textures.clear();
        self.page_snapshots.clear();
        self.viewport.pan_y = 28.0;
        self.viewport.zoom = 1.0;
        self.refresh_page_snapshots();
        self.notify_ui_changed();
    }

    pub fn new_document(&mut self) {
        self.replace_document(Document::new("Untitled"), None);
    }

    /// Scrolls vertically by one page step (`direction`: negative = down / next, positive = up / prev).
    pub fn scroll_page_step(&mut self, direction: f64) {
        let step = 900.0 * self.viewport.zoom * direction.signum();
        let max_pan_y = 28.0;
        let min_pan_y =
            -(self.doc.total_canvas_bounds().height() * self.viewport.zoom - 160.0).max(0.0);
        self.viewport.pan_y = (self.viewport.pan_y + step).clamp(min_pan_y, max_pan_y);
        self.notify_ui_changed();
    }

    pub fn center_horizontally(&mut self, widget_w: f64) {
        if widget_w.is_finite() && widget_w > 0.0 {
            self.viewport.pan_x = (widget_w * 0.5).round();
        }
    }

    #[must_use]
    pub fn should_pan_pointer(&self, is_stylus: bool, button: u32) -> bool {
        if button == 2 || button == 3 || self.space_pan_held {
            return true;
        }
        if is_stylus {
            return false;
        }
        matches!(
            self.tool.input_mode,
            InputMode::DigitizerPen | InputMode::DigitizerNoPressure
        )
    }

    /// Begins a stroke, erase, laser, or pan gesture with 0px threshold.
    #[allow(clippy::too_many_arguments)]
    pub fn begin_pointer(
        &mut self,
        screen_pt: ScreenPoint,
        pressure: f32,
        tilt_x: f32,
        tilt_y: f32,
        timestamp_ms: u64,
        is_stylus: bool,
        is_hardware_eraser_tip: bool,
        button: u32,
    ) -> bool {
        self.hover_screen = Some(screen_pt);
        if self.is_in_gesture() {
            if button == 1 {
                // Recover cleanly from any stale unclosed gesture instead of dropping the new stroke!
                let _ = self.end_pointer();
            } else {
                return false;
            }
        }
        self.active_button = Some(button);

        if self.should_pan_pointer(is_stylus, button) {
            self.gesture = GestureKind::Panning {
                last_screen: screen_pt,
            };
            return false;
        }

        if matches!(
            self.tool.effective_tool(is_hardware_eraser_tip),
            ActiveTool::LaserPointer
        ) {
            self.laser_trail.push_back(LaserSample {
                pos: screen_pt,
                created_at: Instant::now(),
            });
            self.gesture = GestureKind::Laser;
            return true;
        }

        let canvas_pt = self.viewport.screen_to_canvas(screen_pt);
        let Some((page_id, page_pt)) = self.doc.canvas_to_page(canvas_pt) else {
            self.gesture = GestureKind::Panning {
                last_screen: screen_pt,
            };
            return false;
        };

        let raw_pressure = match self.tool.input_mode {
            InputMode::DigitizerNoPressure => 0.5,
            InputMode::DigitizerPen | InputMode::TouchOrMouse => pressure,
        };
        // Xournal++ pattern: ensure initial stylus tip contact never starts invisible at pressure ~0.
        let eff_pressure = if is_stylus && raw_pressure <= 0.01 {
            0.08
        } else {
            raw_pressure
        };

        match self.tool.effective_tool(is_hardware_eraser_tip) {
            ActiveTool::Pen { .. } => {
                let style = self.tool.current_pen_style();
                self.smoother.reset();
                let raw = StrokePoint::new(page_pt, eff_pressure, tilt_x, tilt_y, timestamp_ms);
                let first = self.smoother.push(raw).unwrap_or(raw);
                let mut points = Vec::with_capacity(128);
                points.push(first);
                self.active_stroke = Some(ActiveWetStroke {
                    page_id,
                    style,
                    points,
                    straight_line_preview: self.shift_line_held,
                });
                self.gesture = GestureKind::Drawing { page_id };
                true
            }
            ActiveTool::Eraser { mode } => {
                self.pending_erase_removed.clear();
                self.pending_erase_added.clear();
                let erased = self.apply_live_erase(page_id, mode, page_pt, page_pt);
                self.gesture = GestureKind::Erasing {
                    page_id,
                    mode,
                    last_pt: page_pt,
                    erased_any: erased,
                    was_hardware_tip: is_hardware_eraser_tip,
                };
                erased
            }
            ActiveTool::LaserPointer => false,
        }
    }

    pub fn move_pointer_batch(
        &mut self,
        samples: &[(ScreenPoint, f32, f32, f32, u64)],
        is_stylus: bool,
    ) -> bool {
        let Some(&(last_screen, _, _, _, _)) = samples.last() else {
            return false;
        };
        self.hover_screen = Some(last_screen);

        match self.gesture {
            GestureKind::None => false,
            GestureKind::Panning { last_screen: prev } => {
                self.viewport
                    .pan_by(last_screen.x - prev.x, last_screen.y - prev.y);
                self.gesture = GestureKind::Panning { last_screen };
                self.notify_ui_changed();
                true
            }
            GestureKind::Laser => {
                let now = Instant::now();
                for &(sp, _, _, _, _) in samples {
                    self.laser_trail.push_back(LaserSample {
                        pos: sp,
                        created_at: now,
                    });
                }
                while self.laser_trail.len() > 256 {
                    self.laser_trail.pop_front();
                }
                true
            }
            GestureKind::Drawing { page_id } => {
                let Some(active) = self.active_stroke.as_mut() else {
                    return false;
                };
                active.straight_line_preview = self.shift_line_held;
                let mut added = false;
                for &(sp, p, tx, ty, ts) in samples {
                    let canvas_pt = self.viewport.screen_to_canvas(sp);
                    let Some(page_pt) = self.doc.canvas_to_specific_page(page_id, canvas_pt) else {
                        continue;
                    };
                    // Xournal++ StrokeHandler.cpp: ignore spurious zero-pressure motion packets
                    // emitted by some digitizers right before lift-off.
                    if is_stylus
                        && self.tool.input_mode == InputMode::DigitizerPen
                        && p <= 0.001
                        && active.points.len() >= 2
                    {
                        continue;
                    }
                    let eff_p = match self.tool.input_mode {
                        InputMode::DigitizerNoPressure => 0.5,
                        InputMode::DigitizerPen | InputMode::TouchOrMouse => p,
                    };
                    // Xournal++ StrokeHandler.cpp: thicken first point when tablet pressure ramps up.
                    if active.points.len() == 1 && eff_p > active.points[0].pressure {
                        active.points[0].pressure = eff_p;
                        added = true;
                    }
                    let raw = StrokePoint::new(page_pt, eff_p, tx, ty, ts);
                    if let Some(pt) = self.smoother.push(raw) {
                        active.points.push(pt);
                        added = true;
                    }
                }
                added
            }
            GestureKind::Erasing {
                page_id,
                mode,
                mut last_pt,
                mut erased_any,
                was_hardware_tip,
            } => {
                let mut changed = false;
                for &(sp, _, _, _, _) in samples {
                    let canvas_pt = self.viewport.screen_to_canvas(sp);
                    let Some(page_pt) = self.doc.canvas_to_specific_page(page_id, canvas_pt) else {
                        continue;
                    };
                    if self.apply_live_erase(page_id, mode, last_pt, page_pt) {
                        erased_any = true;
                        changed = true;
                    }
                    last_pt = page_pt;
                }
                self.gesture = GestureKind::Erasing {
                    page_id,
                    mode,
                    last_pt,
                    erased_any,
                    was_hardware_tip,
                };
                changed
            }
        }
    }

    pub fn end_pointer(&mut self) -> bool {
        self.active_button = None;
        let prev = std::mem::replace(&mut self.gesture, GestureKind::None);
        match prev {
            GestureKind::None | GestureKind::Panning { .. } | GestureKind::Laser => false,
            GestureKind::Drawing { .. } => {
                let Some(mut wet) = self.active_stroke.take() else {
                    return false;
                };
                if let Some(tail) = self.smoother.finish() {
                    wet.points.push(tail);
                }

                // Apply Shift straight-line snap OR Ink-to-Shape recognizer when enabled.
                let final_points = if wet.straight_line_preview {
                    snap_straight_line(&wet.points)
                } else if self.tool.ink_mode == InkMode::InkToShapeAndLine {
                    recognize_shape(&wet.points).unwrap_or(wet.points)
                } else {
                    wet.points
                };

                let Ok(page) = self.doc.page_mut(wet.page_id) else {
                    return false;
                };
                let stroke_id = page.alloc_stroke_id();
                let Some(stroke) = Stroke::new(stroke_id, wet.style, final_points) else {
                    return false;
                };
                let stroke_for_dry = stroke.clone();
                if let Ok(Some(dirty)) = self.history.apply(
                    &mut self.doc,
                    Command::AddStroke {
                        page_id: wet.page_id,
                        stroke,
                    },
                ) {
                    self.has_unsaved_changes = true;
                    self.invalidate_and_snapshot(dirty.page_id, Some(dirty.rect));
                    let target_generation = self.tile_cache.generation();
                    self.drying_strokes.push(DryingStroke {
                        page_id: wet.page_id,
                        stroke: stroke_for_dry,
                        target_generation,
                        created_at: Instant::now(),
                    });
                    self.notify_ui_changed();
                }
                true
            }
            GestureKind::Erasing {
                page_id,
                erased_any,
                was_hardware_tip,
                ..
            } => {
                if !self.pending_erase_removed.is_empty() || !self.pending_erase_added.is_empty() {
                    let removed = std::mem::take(&mut self.pending_erase_removed);
                    let added = std::mem::take(&mut self.pending_erase_added);
                    if let Ok(page) = self.doc.page_mut(page_id) {
                        for s in &added {
                            let _ = page.remove_stroke(s.id);
                        }
                        for s in &removed {
                            page.insert_stroke(s.clone());
                        }
                    }
                    if let Ok(Some(dirty)) = self.history.apply(
                        &mut self.doc,
                        Command::ReplaceStrokes {
                            page_id,
                            removed,
                            added,
                        },
                    ) {
                        self.has_unsaved_changes = true;
                        self.invalidate_and_snapshot(dirty.page_id, Some(dirty.rect));
                    }
                }

                let _ = self
                    .tool
                    .on_erase_gesture_finished(erased_any, was_hardware_tip);
                self.notify_ui_changed();
                erased_any
            }
        }
    }

    /// Prunes expired laser pointer samples. Returns `true` if the trail is animating/changed.
    pub fn tick_laser_trail(&mut self) -> bool {
        if self.laser_trail.is_empty() {
            return false;
        }
        let now = Instant::now();
        while let Some(front) = self.laser_trail.front() {
            if now.saturating_duration_since(front.created_at) > Self::LASER_TTL {
                self.laser_trail.pop_front();
            } else {
                break;
            }
        }
        true
    }

    fn apply_live_erase(
        &mut self,
        page_id: PageId,
        mode: EraserMode,
        p0: PagePoint,
        p1: PagePoint,
    ) -> bool {
        let radius = mode.radius_px();
        let (removed, added) = match mode {
            EraserMode::Stroke => {
                let Some(page) = self.doc.page(page_id) else {
                    return false;
                };
                let ids = find_strokes_to_erase(page, p0, p1, radius);
                if ids.is_empty() {
                    return false;
                }
                let Ok(page_mut) = self.doc.page_mut(page_id) else {
                    return false;
                };
                let mut rem = Vec::with_capacity(ids.len());
                for id in ids {
                    if let Some(s) = page_mut.remove_stroke(id) {
                        rem.push(s);
                    }
                }
                (rem, Vec::new())
            }
            EraserMode::Segment(_) => {
                let delta = {
                    let Some(page) = self.doc.page(page_id) else {
                        return false;
                    };
                    let mut counter = 1_000_000_u64 + (self.pending_erase_added.len() as u64);
                    compute_segment_erase(page, p0, p1, radius, &mut || {
                        counter += 1;
                        StrokeId(counter)
                    })
                };
                if delta.is_empty() {
                    return false;
                }
                let Ok(page_mut) = self.doc.page_mut(page_id) else {
                    return false;
                };
                let mut rem = Vec::with_capacity(delta.removed.len());
                for s in delta.removed {
                    if let Some(removed_s) = page_mut.remove_stroke(s.id) {
                        rem.push(removed_s);
                    }
                }
                let mut add = Vec::with_capacity(delta.added.len());
                for mut s in delta.added {
                    s.id = page_mut.alloc_stroke_id();
                    page_mut.insert_stroke(s.clone());
                    add.push(s);
                }
                (rem, add)
            }
        };

        let mut dirty: Option<Rect> = None;
        for s in &removed {
            dirty = Some(match dirty {
                Some(r) => r.union(s.bounds),
                None => s.bounds,
            });
            self.drying_strokes.retain(|d| d.stroke.id != s.id);
            if let Some(pos) = self.pending_erase_added.iter().position(|a| a.id == s.id) {
                self.pending_erase_added.remove(pos);
            } else {
                self.pending_erase_removed.push(s.clone());
            }
        }
        for s in added {
            dirty = Some(match dirty {
                Some(r) => r.union(s.bounds),
                None => s.bounds,
            });
            self.pending_erase_added.push(s);
        }

        if let Some(rect) = dirty {
            self.invalidate_and_snapshot(page_id, Some(rect));
            true
        } else {
            false
        }
    }

    pub fn undo(&mut self) -> bool {
        self.drying_strokes.clear();
        if let Ok(Some(dirty)) = self.history.undo(&mut self.doc) {
            self.has_unsaved_changes = true;
            self.invalidate_and_snapshot(dirty.page_id, Some(dirty.rect));
            self.notify_ui_changed();
            true
        } else {
            false
        }
    }

    pub fn redo(&mut self) -> bool {
        self.drying_strokes.clear();
        if let Ok(Some(dirty)) = self.history.redo(&mut self.doc) {
            self.has_unsaved_changes = true;
            self.invalidate_and_snapshot(dirty.page_id, Some(dirty.rect));
            self.notify_ui_changed();
            true
        } else {
            false
        }
    }

    pub fn add_page(&mut self) -> PageId {
        let id = self.doc.add_page();
        self.has_unsaved_changes = true;
        self.refresh_page_snapshots();
        self.notify_ui_changed();
        id
    }

    pub fn set_all_pages_template(&mut self, template: PaperTemplate) {
        let ids: Vec<PageId> = self.doc.pages().iter().map(|p| p.id).collect();
        for id in ids {
            if let Ok(page) = self.doc.page_mut(id) {
                page.template = template;
            }
            self.invalidate_and_snapshot(id, None);
        }
        self.has_unsaved_changes = true;
        self.notify_ui_changed();
    }

    pub fn set_all_pages_background(&mut self, color: Color) {
        let ids: Vec<PageId> = self.doc.pages().iter().map(|p| p.id).collect();
        for id in ids {
            if let Ok(page) = self.doc.page_mut(id) {
                page.background = color;
            }
            self.invalidate_and_snapshot(id, None);
        }
        self.has_unsaved_changes = true;
        self.notify_ui_changed();
    }

    fn invalidate_and_snapshot(&mut self, page_id: PageId, dirty_rect: Option<Rect>) {
        match dirty_rect {
            Some(r) => self.tile_cache.invalidate_rect(page_id, r),
            None => self.tile_cache.invalidate_page(page_id),
        }
        if let Some(page) = self.doc.page(page_id) {
            self.page_snapshots.insert(page_id, Arc::new(page.clone()));
        }
    }

    fn refresh_page_snapshots(&mut self) {
        for page in self.doc.pages() {
            self.page_snapshots.insert(page.id, Arc::new(page.clone()));
        }
    }

    pub fn schedule_visible_tiles(&mut self, widget_w: f64, widget_h: f64) {
        self.last_widget_height = widget_h;
        let top_left = self.viewport.screen_to_canvas(ScreenPoint::new(0.0, 0.0));
        let bot_right = self
            .viewport
            .screen_to_canvas(ScreenPoint::new(widget_w, widget_h));
        let vis_canvas = Rect {
            min_x: top_left.x.min(bot_right.x),
            min_y: top_left.y.min(bot_right.y),
            max_x: top_left.x.max(bot_right.x),
            max_y: top_left.y.max(bot_right.y),
        };
        let bucket = zoom_bucket_for(self.viewport.zoom * self.scale_factor);
        let gen = self.tile_cache.generation();

        let visible_pages = self.doc.visible_pages(vis_canvas);
        for (page_id, page_canvas_rect) in visible_pages {
            let Some(page) = self.doc.page(page_id) else {
                continue;
            };
            let vis_page = Rect {
                min_x: vis_canvas.min_x - page_canvas_rect.min_x,
                min_y: vis_canvas.min_y - page_canvas_rect.min_y,
                max_x: vis_canvas.max_x - page_canvas_rect.min_x,
                max_y: vis_canvas.max_y - page_canvas_rect.min_y,
            };
            let keys = visible_tile_keys(page, vis_page, bucket);
            let snap = self
                .page_snapshots
                .entry(page_id)
                .or_insert_with(|| Arc::new(page.clone()))
                .clone();

            for key in keys {
                if self.tile_cache.needs_render(key) {
                    self.worker_pool.schedule(Arc::clone(&snap), key, gen);
                }
            }
        }
    }

    pub fn drain_completed_tiles(&mut self) -> bool {
        self.completed_scratch.clear();
        self.worker_pool
            .drain_completed(&mut self.completed_scratch);
        if self.completed_scratch.is_empty() {
            return false;
        }
        let completed = std::mem::take(&mut self.completed_scratch);
        let mut max_completed_gen: u64 = 0;
        for item in completed {
            max_completed_gen = max_completed_gen.max(item.bitmap.generation);
            let bytes = glib::Bytes::from(&item.bitmap.rgba_premul);
            let tex = gdk::MemoryTexture::new(
                item.bitmap.width as i32,
                item.bitmap.height as i32,
                gdk::MemoryFormat::R8g8b8a8Premultiplied,
                &bytes,
                (item.bitmap.width as usize) * 4,
            );
            let _still_dirty = self.tile_cache.insert(item.key, item.bitmap);
            self.textures.insert(item.key, tex);
        }
        if max_completed_gen > 0 || !self.drying_strokes.is_empty() {
            let bucket = zoom_bucket_for(self.viewport.zoom * self.scale_factor);
            let now = Instant::now();
            self.drying_strokes.retain(|d| {
                // Safety expiry prevents leaked drying overlays if user scrolled/zoomed away.
                if now.saturating_duration_since(d.created_at) > Duration::from_secs(3) {
                    return false;
                }
                if d.target_generation > max_completed_gen {
                    return true;
                }
                // Keep drying overlay until EVERY tile overlapping this stroke is freshly rendered.
                let Some(page) = self.doc.page(d.page_id) else {
                    return false;
                };
                let keys = visible_tile_keys(page, d.stroke.bounds, bucket);
                keys.iter().any(|&k| self.tile_cache.needs_render(k))
            });
        }
        self.textures.retain(|k, _| self.tile_cache.contains(*k));
        true
    }

    /// Computes exact pixel-snapped tile destination rectangle:
    /// Adjacent tiles share the exact same rounded boundary (`tile[tx].x1 == tile[tx+1].x0`),
    /// giving BOTH zero 1px seams AND exact 2x SSAA pixel alignment with zero stretch blur.
    #[must_use]
    pub fn tile_screen_rect(
        &self,
        page_canvas_origin: CanvasPoint,
        key: TileKey,
    ) -> (f32, f32, f32, f32) {
        let scale = scale_for_bucket(key.zoom_bucket);
        let span_page = f64::from(TILE_SIZE) / scale;
        let canvas_x0 = page_canvas_origin.x + f64::from(key.tx) * span_page;
        let canvas_y0 = page_canvas_origin.y + f64::from(key.ty) * span_page;
        let tl = self
            .viewport
            .canvas_to_screen(CanvasPoint::new(canvas_x0, canvas_y0));
        let span_scr = span_page * self.viewport.zoom;
        let x0 = tl.x.round();
        let y0 = tl.y.round();
        let x1 = (tl.x + span_scr).round();
        let y1 = (tl.y + span_scr).round();
        (
            x0 as f32,
            y0 as f32,
            (x1 - x0).max(1.0) as f32,
            (y1 - y0).max(1.0) as f32,
        )
    }
}
