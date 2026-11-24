use std::cell::OnceCell;
use std::time::Duration;

use gtk4::glib;
use gtk4::graphene;
use gtk4::gsk;
use gtk4::prelude::*;
use gtk4::subclass::prelude::*;
use gtk4::{
    gdk, EventControllerLegacy, EventControllerScroll, EventControllerScrollFlags, GestureZoom,
};
use swiftnote_core::{
    effective_radius, ActiveTool, BrushKind, BrushStyle, CanvasPoint, PagePoint, Rect, ScreenPoint,
    StrokeOutlineBuilder, StrokePoint, ViewportTransform,
};
use swiftnote_render::{visible_tile_keys, zoom_bucket_for};

use crate::state::SharedState;

mod imp {
    use super::*;

    #[derive(Default)]
    pub struct InkCanvas {
        pub state: OnceCell<SharedState>,
        pub centered_once: std::cell::Cell<bool>,
    }

    #[glib::object_subclass]
    impl ObjectSubclass for InkCanvas {
        const NAME: &'static str = "SwiftNoteInkCanvas";
        type Type = super::InkCanvas;
        type ParentType = gtk4::Widget;
    }

    impl ObjectImpl for InkCanvas {
        fn constructed(&self) {
            self.parent_constructed();
            let widget = self.obj();
            widget.set_focusable(true);
            widget.set_hexpand(true);
            widget.set_vexpand(true);
            widget.set_overflow(gtk4::Overflow::Hidden);
        }
    }

    impl WidgetImpl for InkCanvas {
        fn snapshot(&self, snapshot: &gtk4::Snapshot) {
            let widget = self.obj();
            let width = f64::from(widget.width());
            let height = f64::from(widget.height());
            if width <= 0.0 || height <= 0.0 {
                return;
            }

            // Canvas outer backdrop
            let backdrop = gdk::RGBA::new(0.15, 0.16, 0.18, 1.0);
            snapshot.append_color(
                &backdrop,
                &graphene::Rect::new(0.0, 0.0, width as f32, height as f32),
            );

            let Some(shared) = self.state.get() else {
                return;
            };

            let mut st = shared.borrow_mut();
            st.scale_factor = f64::from(widget.scale_factor().max(1));
            if !self.centered_once.get() {
                st.center_horizontally(width);
                self.centered_once.set(true);
            }

            st.schedule_visible_tiles(width, height);

            let top_left = st.viewport.screen_to_canvas(ScreenPoint::new(0.0, 0.0));
            let bot_right = st
                .viewport
                .screen_to_canvas(ScreenPoint::new(width, height));
            let vis_canvas = Rect {
                min_x: top_left.x.min(bot_right.x),
                min_y: top_left.y.min(bot_right.y),
                max_x: top_left.x.max(bot_right.x),
                max_y: top_left.y.max(bot_right.y),
            };
            let bucket = zoom_bucket_for(st.viewport.zoom * st.scale_factor);
            let visible_pages = st.doc.visible_pages(vis_canvas);
            let viewport = st.viewport;

            for (page_id, page_canvas_rect) in visible_pages {
                let page_tl = viewport.canvas_to_screen(CanvasPoint::new(
                    page_canvas_rect.min_x,
                    page_canvas_rect.min_y,
                ));
                let page_w_scr = (page_canvas_rect.width() * viewport.zoom) as f32;
                let page_h_scr = (page_canvas_rect.height() * viewport.zoom) as f32;
                let page_bounds =
                    graphene::Rect::new(page_tl.x as f32, page_tl.y as f32, page_w_scr, page_h_scr);

                // Subtle drop shadow behind page
                let shadow_rect = graphene::Rect::new(
                    page_tl.x as f32 + 3.0,
                    page_tl.y as f32 + 4.0,
                    page_w_scr,
                    page_h_scr,
                );
                snapshot.append_color(&gdk::RGBA::new(0.0, 0.0, 0.0, 0.28), &shadow_rect);

                // Solid page fallback color (zero flicker before first tile arrives)
                if let Some(page) = st.doc.page(page_id) {
                    let bg = gdk::RGBA::new(
                        f32::from(page.background.r) / 255.0,
                        f32::from(page.background.g) / 255.0,
                        f32::from(page.background.b) / 255.0,
                        1.0,
                    );
                    snapshot.append_color(&bg, &page_bounds);
                }

                snapshot.push_clip(&page_bounds);
                let origin = CanvasPoint::new(page_canvas_rect.min_x, page_canvas_rect.min_y);

                // 1. Cached Dry Ink tiles
                if let Some(page) = st.doc.page(page_id) {
                    let vis_page = Rect {
                        min_x: vis_canvas.min_x - page_canvas_rect.min_x,
                        min_y: vis_canvas.min_y - page_canvas_rect.min_y,
                        max_x: vis_canvas.max_x - page_canvas_rect.min_x,
                        max_y: vis_canvas.max_y - page_canvas_rect.min_y,
                    };
                    let keys = visible_tile_keys(page, vis_page, bucket);

                    for key in keys {
                        if let Some(tex) = st.textures.get(&key) {
                            let (x, y, w, h) = st.tile_screen_rect(origin, key);
                            snapshot.append_texture(tex, &graphene::Rect::new(x, y, w, h));
                        }
                    }
                }

                // 2. Recently committed drying strokes + live active wet stroke rendered directly
                //    as crisp GPU vector paths via GTK 4.14 GSK (zero 4MB texture copies!).
                let mut scratch = std::mem::take(&mut st.wet_scratch);
                for drying in &st.drying_strokes {
                    if drying.page_id == page_id {
                        append_gsk_vector_stroke(
                            snapshot,
                            &drying.stroke.points,
                            drying.stroke.style,
                            origin,
                            viewport,
                            &mut scratch,
                        );
                    }
                }
                if let Some(active) = &st.active_stroke {
                    if active.page_id == page_id {
                        append_gsk_vector_stroke(
                            snapshot,
                            &active.points,
                            active.style,
                            origin,
                            viewport,
                            &mut scratch,
                        );
                    }
                }
                st.wet_scratch = scratch;

                snapshot.pop();
            }

            // Live eraser cursor ring when Eraser tool is active
            if let (ActiveTool::Eraser { mode }, Some(hover)) = (st.tool.active(), st.hover_screen)
            {
                let r = (mode.radius_px() * viewport.zoom) as f32;
                let ring_rect =
                    graphene::Rect::new(hover.x as f32 - r, hover.y as f32 - r, r * 2.0, r * 2.0);
                let rounded = gsk::RoundedRect::from_rect(ring_rect, r);
                let ring_color = gdk::RGBA::new(0.95, 0.35, 0.35, 0.85);
                snapshot.append_border(
                    &rounded,
                    &[1.5, 1.5, 1.5, 1.5],
                    &[ring_color, ring_color, ring_color, ring_color],
                );
            }
        }
    }
}

glib::wrapper! {
    pub struct InkCanvas(ObjectSubclass<imp::InkCanvas>)
        @extends gtk4::Widget,
        @implements gtk4::Accessible, gtk4::Buildable, gtk4::ConstraintTarget;
}

impl InkCanvas {
    #[must_use]
    pub fn new(state: SharedState) -> Self {
        let canvas: Self = glib::Object::new();
        let _ = canvas.imp().state.set(state.clone());
        canvas.setup_controllers(state.clone());
        canvas.setup_tile_poller(state);
        canvas
    }

    fn setup_tile_poller(&self, state: SharedState) {
        let weak = self.downgrade();
        glib::timeout_add_local(Duration::from_millis(8), move || {
            let Some(canvas) = weak.upgrade() else {
                return glib::ControlFlow::Break;
            };
            if state.borrow_mut().drain_completed_tiles() {
                canvas.queue_draw();
            }
            glib::ControlFlow::Continue
        });
    }

    fn setup_controllers(&self, state: SharedState) {
        // 1. Zero-Latency Raw Event Controller (Xournal++ / Rnote pattern):
        //    Bypasses GestureDrag's 8px drag threshold & GestureClick arbitration so fast short
        //    strokes ("xin chào", dots, accents) and both native stylus & VMware-bridged tablets
        //    register on the exact first millisecond and capture full `event.history()` samples.
        let legacy = EventControllerLegacy::new();
        {
            let st = state.clone();
            let weak = self.downgrade();
            legacy.connect_event(move |_, event| {
                let Some(canvas) = weak.upgrade() else {
                    return glib::Propagation::Proceed;
                };
                let widget: &gtk4::Widget = canvas.upcast_ref();

                match event.event_type() {
                    gdk::EventType::ButtonPress => {
                        let Some(btn_ev) = event.downcast_ref::<gdk::ButtonEvent>() else {
                            return glib::Propagation::Proceed;
                        };
                        let button = btn_ev.button();
                        if button != 1 && button != 2 {
                            return glib::Propagation::Proceed;
                        }
                        let Some((sx, sy)) = event.position() else {
                            return glib::Propagation::Proceed;
                        };
                        let screen_pt = surface_to_widget(widget, sx, sy);
                        let is_stylus = event_is_stylus(event);
                        let is_eraser = event_is_eraser_tip(event);
                        let pressure = event.axis(gdk::AxisUse::Pressure).unwrap_or(0.5) as f32;
                        let tx = event.axis(gdk::AxisUse::Xtilt).unwrap_or(0.0) as f32;
                        let ty = event.axis(gdk::AxisUse::Ytilt).unwrap_or(0.0) as f32;
                        let ts = u64::from(event.time());

                        // Ensure canvas grabs keyboard focus for I / E / Ctrl+Z shortcuts
                        canvas.grab_focus();

                        if st.borrow_mut().begin_pointer(
                            screen_pt, pressure, tx, ty, ts, is_stylus, is_eraser, button,
                        ) {
                            canvas.queue_draw();
                        }
                        glib::Propagation::Stop
                    }
                    gdk::EventType::MotionNotify => {
                        let Some((sx, sy)) = event.position() else {
                            return glib::Propagation::Proceed;
                        };
                        let cur_pt = surface_to_widget(widget, sx, sy);

                        let (in_gesture, show_eraser_ring) = {
                            let mut s = st.borrow_mut();
                            s.hover_screen = Some(cur_pt);
                            (
                                s.is_in_gesture(),
                                matches!(s.tool.active(), ActiveTool::Eraser { .. }),
                            )
                        };

                        if !in_gesture {
                            if show_eraser_ring {
                                canvas.queue_draw();
                            }
                            return glib::Propagation::Proceed;
                        }

                        let cur_p = event.axis(gdk::AxisUse::Pressure).unwrap_or(0.5) as f32;
                        let cur_tx = event.axis(gdk::AxisUse::Xtilt).unwrap_or(0.0) as f32;
                        let cur_ty = event.axis(gdk::AxisUse::Ytilt).unwrap_or(0.0) as f32;
                        let cur_ts = u64::from(event.time());

                        let history = event.history();
                        let mut batch = Vec::with_capacity(history.len() + 1);
                        for tc in history {
                            let flags = tc.flags();
                            if !flags.contains(gdk::AxisFlags::X | gdk::AxisFlags::Y) {
                                continue;
                            }
                            let axes = tc.axes();
                            let hx = axes[0];
                            let hy = axes[1];
                            if !hx.is_finite() || !hy.is_finite() {
                                continue;
                            }
                            let hpt = surface_to_widget(widget, hx, hy);
                            let hp = if flags.contains(gdk::AxisFlags::PRESSURE) {
                                axes[4] as f32
                            } else {
                                cur_p
                            };
                            let htx = if flags.contains(gdk::AxisFlags::XTILT) {
                                axes[5] as f32
                            } else {
                                cur_tx
                            };
                            let hty = if flags.contains(gdk::AxisFlags::YTILT) {
                                axes[6] as f32
                            } else {
                                cur_ty
                            };
                            batch.push((hpt, hp, htx, hty, u64::from(tc.time())));
                        }
                        batch.push((cur_pt, cur_p, cur_tx, cur_ty, cur_ts));

                        if st.borrow_mut().move_pointer_batch(&batch) {
                            canvas.queue_draw();
                        }
                        glib::Propagation::Stop
                    }
                    gdk::EventType::ButtonRelease => {
                        if !st.borrow().is_in_gesture() {
                            return glib::Propagation::Proceed;
                        }
                        if let Some((sx, sy)) = event.position() {
                            let pt = surface_to_widget(widget, sx, sy);
                            let p = event.axis(gdk::AxisUse::Pressure).unwrap_or(0.5) as f32;
                            let tx = event.axis(gdk::AxisUse::Xtilt).unwrap_or(0.0) as f32;
                            let ty = event.axis(gdk::AxisUse::Ytilt).unwrap_or(0.0) as f32;
                            let ts = u64::from(event.time());
                            st.borrow_mut().move_pointer_batch(&[(pt, p, tx, ty, ts)]);
                        }
                        if st.borrow_mut().end_pointer() {
                            canvas.queue_draw();
                        }
                        glib::Propagation::Stop
                    }
                    _ => glib::Propagation::Proceed,
                }
            });
        }
        self.add_controller(legacy);

        // 2. 2-Finger Pinch-to-Zoom
        let zoom_gesture = GestureZoom::new();
        let zoom_base = std::rc::Rc::new(std::cell::Cell::new(1.0_f64));
        {
            let st = state.clone();
            let base = zoom_base.clone();
            zoom_gesture.connect_begin(move |_, _| {
                base.set(st.borrow().viewport.zoom);
            });
        }
        {
            let st = state.clone();
            let base = zoom_base.clone();
            let weak = self.downgrade();
            zoom_gesture.connect_scale_changed(move |g, scale| {
                if let Some(canvas) = weak.upgrade() {
                    let center = g
                        .bounding_box_center()
                        .map(|(cx, cy)| ScreenPoint::new(cx, cy))
                        .unwrap_or_else(|| {
                            ScreenPoint::new(
                                f64::from(canvas.width()) * 0.5,
                                f64::from(canvas.height()) * 0.5,
                            )
                        });
                    st.borrow_mut()
                        .viewport
                        .set_zoom_at(center, base.get() * scale);
                    canvas.queue_draw();
                }
            });
        }
        self.add_controller(zoom_gesture);

        // 3. Scroll wheel (Pan) + Ctrl+Scroll (Zoom at cursor)
        let scroll = EventControllerScroll::new(EventControllerScrollFlags::BOTH_AXES);
        {
            let st = state;
            let weak = self.downgrade();
            scroll.connect_scroll(move |ctrl, dx, dy| {
                let Some(canvas) = weak.upgrade() else {
                    return glib::Propagation::Proceed;
                };
                let mods = ctrl.current_event_state();
                let mut s = st.borrow_mut();
                if mods.contains(gdk::ModifierType::CONTROL_MASK) {
                    let anchor = s.hover_screen.unwrap_or_else(|| {
                        ScreenPoint::new(
                            f64::from(canvas.width()) * 0.5,
                            f64::from(canvas.height()) * 0.5,
                        )
                    });
                    let factor = if dy < 0.0 { 1.15 } else { 1.0 / 1.15 };
                    s.viewport.zoom_at(anchor, factor);
                } else {
                    s.viewport.pan_by(-dx * 40.0, -dy * 40.0);
                }
                drop(s);
                canvas.queue_draw();
                glib::Propagation::Stop
            });
        }
        self.add_controller(scroll);
    }
}

fn surface_to_widget(widget: &gtk4::Widget, sx: f64, sy: f64) -> ScreenPoint {
    if let (Some(native), Some(root)) = (widget.native(), widget.root()) {
        let (tx, ty) = native.surface_transform();
        let root_pt = graphene::Point::new((sx - tx) as f32, (sy - ty) as f32);
        if let Some(local) = root.compute_point(widget, &root_pt) {
            return ScreenPoint::new(f64::from(local.x()), f64::from(local.y()));
        }
    }
    ScreenPoint::new(sx, sy)
}

fn event_is_stylus(event: &gdk::Event) -> bool {
    event.device_tool().is_some()
        || event
            .device()
            .is_some_and(|d| d.source() == gdk::InputSource::Pen)
}

fn event_is_eraser_tip(event: &gdk::Event) -> bool {
    event
        .device_tool()
        .is_some_and(|t| t.tool_type() == gdk::DeviceToolType::Eraser)
}

#[inline]
fn page_to_screen_f32(
    pt: PagePoint,
    page_origin: CanvasPoint,
    viewport: ViewportTransform,
) -> (f32, f32) {
    let sp =
        viewport.canvas_to_screen(CanvasPoint::new(page_origin.x + pt.x, page_origin.y + pt.y));
    (sp.x as f32, sp.y as f32)
}

/// Renders an active wet stroke or drying stroke directly on the GPU via GTK 4.14 `gsk::PathBuilder`
/// with smooth quadratic Bézier edges and SEPARATE cap fills (zero winding holes, zero 4MB copies).
fn append_gsk_vector_stroke(
    snapshot: &gtk4::Snapshot,
    points: &[StrokePoint],
    style: BrushStyle,
    page_origin: CanvasPoint,
    viewport: ViewportTransform,
    scratch: &mut StrokeOutlineBuilder,
) {
    let Some(first) = points.first() else {
        return;
    };

    let alpha = match style.kind {
        BrushKind::HighlighterRound | BrushKind::HighlighterSquare => {
            f32::from(style.color.a.min(130)) / 255.0
        }
        BrushKind::Pencil => {
            let avg_p =
                points.iter().map(|p| p.pressure).sum::<f32>() / (points.len().max(1) as f32);
            (f32::from(style.color.a) * (0.35 + 0.55 * avg_p)).clamp(32.0, 220.0) / 255.0
        }
        _ => f32::from(style.color.a) / 255.0,
    };

    let color = gdk::RGBA::new(
        f32::from(style.color.r) / 255.0,
        f32::from(style.color.g) / 255.0,
        f32::from(style.color.b) / 255.0,
        alpha,
    );

    if style.kind.is_highlighter() {
        let pb = gsk::PathBuilder::new();
        let (x0, y0) = page_to_screen_f32(first.pos, page_origin, viewport);
        pb.move_to(x0, y0);
        if points.len() == 1 {
            pb.line_to(x0 + 0.1, y0);
        } else {
            for i in 1..points.len() {
                let (px, py) = page_to_screen_f32(points[i - 1].pos, page_origin, viewport);
                let (cx, cy) = page_to_screen_f32(points[i].pos, page_origin, viewport);
                pb.quad_to(px, py, (px + cx) * 0.5, (py + cy) * 0.5);
            }
            if let Some(last) = points.last() {
                let (lx, ly) = page_to_screen_f32(last.pos, page_origin, viewport);
                pb.line_to(lx, ly);
            }
        }
        let path = pb.to_path();
        let gsk_stroke = gsk::Stroke::new((f64::from(style.width) * viewport.zoom).max(2.0) as f32);
        gsk_stroke.set_line_cap(match style.kind {
            BrushKind::HighlighterSquare => gsk::LineCap::Square,
            _ => gsk::LineCap::Round,
        });
        gsk_stroke.set_line_join(gsk::LineJoin::Round);
        snapshot.append_stroke(&path, &gsk_stroke, &color);
        return;
    }

    if points.len() == 1 || !scratch.build_ribbon(points, style) {
        let (cx, cy) = page_to_screen_f32(first.pos, page_origin, viewport);
        let r = (effective_radius(style, *first, 1.0, 0.0) * viewport.zoom).max(0.5) as f32;
        let pb = gsk::PathBuilder::new();
        pb.add_circle(&graphene::Point::new(cx, cy), r);
        let path = pb.to_path();
        snapshot.append_fill(&path, gsk::FillRule::Winding, &color);
        return;
    }

    // 1. Fill smooth quadratic Bézier ribbon body
    let pb = gsk::PathBuilder::new();
    let left = &scratch.left;
    let right = &scratch.right;

    let (lx0, ly0) = page_to_screen_f32(left[0], page_origin, viewport);
    pb.move_to(lx0, ly0);
    for i in 1..left.len() {
        let (px, py) = page_to_screen_f32(left[i - 1], page_origin, viewport);
        let (cx, cy) = page_to_screen_f32(left[i], page_origin, viewport);
        pb.quad_to(px, py, (px + cx) * 0.5, (py + cy) * 0.5);
    }
    if let Some(&last_l) = left.last() {
        let (lx, ly) = page_to_screen_f32(last_l, page_origin, viewport);
        pb.line_to(lx, ly);
    }
    if let Some(&last_r) = right.last() {
        let (rx, ry) = page_to_screen_f32(last_r, page_origin, viewport);
        pb.line_to(rx, ry);
    }
    for i in (0..right.len().saturating_sub(1)).rev() {
        let (nx, ny) = page_to_screen_f32(right[i + 1], page_origin, viewport);
        let (cx, cy) = page_to_screen_f32(right[i], page_origin, viewport);
        pb.quad_to(nx, ny, (nx + cx) * 0.5, (ny + cy) * 0.5);
    }
    let (rx0, ry0) = page_to_screen_f32(right[0], page_origin, viewport);
    pb.line_to(rx0, ry0);
    pb.close();

    let ribbon_path = pb.to_path();
    snapshot.append_fill(&ribbon_path, gsk::FillRule::Winding, &color);

    // 2. Fill rounded start & end caps in a SEPARATE fill call so opposite contour winding can
    //    NEVER cancel out and punch white holes!
    if matches!(style.kind, BrushKind::Pen | BrushKind::Pencil) {
        let caps = gsk::PathBuilder::new();
        if let Some((center, r)) = scratch.start_cap {
            let (cx, cy) = page_to_screen_f32(center, page_origin, viewport);
            caps.add_circle(
                &graphene::Point::new(cx, cy),
                (r * viewport.zoom).max(0.5) as f32,
            );
        }
        if let Some((center, r)) = scratch.end_cap {
            let (cx, cy) = page_to_screen_f32(center, page_origin, viewport);
            caps.add_circle(
                &graphene::Point::new(cx, cy),
                (r * viewport.zoom).max(0.5) as f32,
            );
        }
        let caps_path = caps.to_path();
        snapshot.append_fill(&caps_path, gsk::FillRule::Winding, &color);
    }
}
