use std::cell::RefCell;
use std::collections::HashMap;
use std::rc::Rc;
use std::sync::Arc;

use gtk4::{gdk, glib};
use swiftnote_core::{
    compute_segment_erase, find_strokes_to_erase, ActiveTool, BrushStyle, CanvasPoint, Color,
    Command, Document, EraserMode, InputMode, Page, PageId, PagePoint, PaperTemplate, Rect,
    ScreenPoint, StabilizerPreset, Stroke, StrokeId, StrokeOutlineBuilder, StrokePoint,
    StrokeSmoother, ToolState, UndoStack, ViewportTransform,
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
    Panning {
        last_screen: ScreenPoint,
    },
}

/// Live stroke currently being drawn, rendered directly on GPU via GTK 4.14 `gsk::PathBuilder`
/// (zero full-screen pixmap allocation and zero per-frame texture copies).
#[derive(Debug, Clone)]
pub struct ActiveWetStroke {
    pub page_id: PageId,
    pub style: BrushStyle,
    pub points: Vec<StrokePoint>,
}

/// Recently committed stroke kept as a lightweight GPU vector overlay for the ~3-6ms until its
/// background tile finishes rasterizing (prevents any single-frame blink on pen lift).
#[derive(Debug, Clone)]
pub struct DryingStroke {
    pub page_id: PageId,
    pub stroke: Stroke,
    pub target_generation: u64,
}

/// Central mutable editor state owned on the GTK main thread.
pub struct EditorState {
    pub doc: Document,
    pub history: UndoStack,
    pub tool: ToolState,
    pub viewport: ViewportTransform,
    pub smoother: StrokeSmoother,
    pub tile_cache: TileCache,
    pub textures: HashMap<TileKey, gdk::MemoryTexture>,
    pub worker_pool: TileWorkerPool,
    pub active_stroke: Option<ActiveWetStroke>,
    pub drying_strokes: Vec<DryingStroke>,
    pub wet_scratch: StrokeOutlineBuilder,
    pub hover_screen: Option<ScreenPoint>,
    pub scale_factor: f64,
    gesture: GestureKind,
    pending_erase_removed: Vec<Stroke>,
    pending_erase_added: Vec<Stroke>,
    completed_scratch: Vec<CompletedTile>,
    page_snapshots: HashMap<PageId, Arc<Page>>,
    on_tool_changed: Option<Box<dyn Fn(ActiveTool)>>,
}

pub type SharedState = Rc<RefCell<EditorState>>;

impl EditorState {
    pub fn new() -> anyhow::Result<Self> {
        let doc = Document::new("Untitled");
        let worker_pool = TileWorkerPool::new(0)?;
        let mut state = Self {
            doc,
            history: UndoStack::default(),
            tool: ToolState::new(),
            viewport: ViewportTransform::new(500.0, 28.0, 1.0),
            smoother: StrokeSmoother::from_preset(StabilizerPreset::Medium),
            tile_cache: TileCache::default(),
            textures: HashMap::new(),
            worker_pool,
            active_stroke: None,
            drying_strokes: Vec::new(),
            wet_scratch: StrokeOutlineBuilder::with_capacity(256),
            hover_screen: None,
            scale_factor: 1.0,
            gesture: GestureKind::None,
            pending_erase_removed: Vec::new(),
            pending_erase_added: Vec::new(),
            completed_scratch: Vec::with_capacity(32),
            page_snapshots: HashMap::new(),
            on_tool_changed: None,
        };
        state.refresh_page_snapshots();
        Ok(state)
    }

    pub fn set_on_tool_changed(&mut self, cb: impl Fn(ActiveTool) + 'static) {
        self.on_tool_changed = Some(Box::new(cb));
    }

    pub fn notify_tool_changed(&self) {
        let active = self.tool.active();
        if let Some(cb) = &self.on_tool_changed {
            cb(active);
        }
    }

    #[must_use]
    pub fn is_in_gesture(&self) -> bool {
        self.gesture != GestureKind::None
    }

    /// Centers the document horizontally inside a widget of logical width `widget_w`.
    pub fn center_horizontally(&mut self, widget_w: f64) {
        if widget_w.is_finite() && widget_w > 0.0 {
            self.viewport.pan_x = widget_w * 0.5;
        }
    }

    /// Returns whether a touch/mouse event should pan rather than draw under current `InputMode`.
    #[must_use]
    pub fn should_pan_non_stylus(&self, is_stylus: bool, button: u32) -> bool {
        if button == 2 {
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

    /// Begins a stroke, erase, or pan gesture with zero drag threshold.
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

        if self.should_pan_non_stylus(is_stylus, button) {
            self.gesture = GestureKind::Panning {
                last_screen: screen_pt,
            };
            return false;
        }

        let canvas_pt = self.viewport.screen_to_canvas(screen_pt);
        let Some((page_id, page_pt)) = self.doc.canvas_to_page(canvas_pt) else {
            self.gesture = GestureKind::Panning {
                last_screen: screen_pt,
            };
            return false;
        };

        let eff_pressure = match self.tool.input_mode {
            InputMode::DigitizerNoPressure => 0.5,
            InputMode::DigitizerPen | InputMode::TouchOrMouse => pressure,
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
        }
    }

    /// Processes a batch of raw screen samples (supports 120-240Hz `event.history()`).
    pub fn move_pointer_batch(&mut self, samples: &[(ScreenPoint, f32, f32, f32, u64)]) -> bool {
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
                true
            }
            GestureKind::Drawing { page_id } => {
                let Some(active) = self.active_stroke.as_mut() else {
                    return false;
                };
                let mut added = false;
                for &(sp, p, tx, ty, ts) in samples {
                    let canvas_pt = self.viewport.screen_to_canvas(sp);
                    let Some(page_pt) = self.doc.canvas_to_specific_page(page_id, canvas_pt) else {
                        continue;
                    };
                    let eff_p = match self.tool.input_mode {
                        InputMode::DigitizerNoPressure => 0.5,
                        InputMode::DigitizerPen | InputMode::TouchOrMouse => p,
                    };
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

    /// Finishes the current gesture: flushes exact tail point, commits Dry Ink with flicker-free
    /// `drying_strokes` handoff, or commits Undoable Erase batch + runs BackToPen.
    pub fn end_pointer(&mut self) -> bool {
        let prev = std::mem::replace(&mut self.gesture, GestureKind::None);
        match prev {
            GestureKind::None | GestureKind::Panning { .. } => false,
            GestureKind::Drawing { .. } => {
                let Some(mut wet) = self.active_stroke.take() else {
                    return false;
                };
                if let Some(tail) = self.smoother.finish() {
                    wet.points.push(tail);
                }
                let Ok(page) = self.doc.page_mut(wet.page_id) else {
                    return false;
                };
                let stroke_id = page.alloc_stroke_id();
                let Some(stroke) = Stroke::new(stroke_id, wet.style, wet.points) else {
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
                    self.invalidate_and_snapshot(dirty.page_id, Some(dirty.rect));
                    let target_generation = self.tile_cache.generation();
                    self.drying_strokes.push(DryingStroke {
                        page_id: wet.page_id,
                        stroke: stroke_for_dry,
                        target_generation,
                    });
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
                        self.invalidate_and_snapshot(dirty.page_id, Some(dirty.rect));
                    }
                }

                if self
                    .tool
                    .on_erase_gesture_finished(erased_any, was_hardware_tip)
                {
                    self.notify_tool_changed();
                }
                erased_any
            }
        }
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
            // Remove from drying_strokes if user immediately erases a just-drawn stroke.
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
            self.invalidate_and_snapshot(dirty.page_id, Some(dirty.rect));
            true
        } else {
            false
        }
    }

    pub fn redo(&mut self) -> bool {
        self.drying_strokes.clear();
        if let Ok(Some(dirty)) = self.history.redo(&mut self.doc) {
            self.invalidate_and_snapshot(dirty.page_id, Some(dirty.rect));
            true
        } else {
            false
        }
    }

    pub fn add_page(&mut self) -> PageId {
        let id = self.doc.add_page();
        self.refresh_page_snapshots();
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
    }

    pub fn set_all_pages_background(&mut self, color: Color) {
        let ids: Vec<PageId> = self.doc.pages().iter().map(|p| p.id).collect();
        for id in ids {
            if let Ok(page) = self.doc.page_mut(id) {
                page.background = color;
            }
            self.invalidate_and_snapshot(id, None);
        }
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

    /// Schedules background rasterization for all visible missing/dirty tiles in `widget_rect`.
    pub fn schedule_visible_tiles(&mut self, widget_w: f64, widget_h: f64) {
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

    /// Drains finished tiles from background workers and retires dried strokes seamlessly.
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
            self.tile_cache.insert(item.key, item.bitmap);
            self.textures.insert(item.key, tex);
        }
        // Retire drying strokes once tiles at or past their commit generation have landed.
        if max_completed_gen > 0 {
            self.drying_strokes
                .retain(|d| d.target_generation > max_completed_gen);
        }
        self.textures
            .retain(|k, _| self.tile_cache.get(*k).is_some());
        true
    }

    /// Helper computing tile screen rectangle in logical pixels.
    #[must_use]
    pub fn tile_screen_rect(
        &self,
        page_canvas_origin: CanvasPoint,
        key: TileKey,
    ) -> (f32, f32, f32, f32) {
        let scale = scale_for_bucket(key.zoom_bucket);
        let span_page = f64::from(TILE_SIZE) / scale;
        let canvas_x = page_canvas_origin.x + f64::from(key.tx) * span_page;
        let canvas_y = page_canvas_origin.y + f64::from(key.ty) * span_page;
        let top_left = self
            .viewport
            .canvas_to_screen(CanvasPoint::new(canvas_x, canvas_y));
        let screen_size = span_page * self.viewport.zoom;
        (
            top_left.x as f32,
            top_left.y as f32,
            screen_size as f32,
            screen_size as f32,
        )
    }
}
