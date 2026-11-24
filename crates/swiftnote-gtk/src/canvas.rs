use std::cell::OnceCell;
use std::time::Duration;

use gtk4::glib;
use gtk4::graphene;
use gtk4::gsk;
use gtk4::prelude::*;
use gtk4::subclass::prelude::*;
use gtk4::{
    gdk, EventControllerMotion, EventControllerScroll, EventControllerScrollFlags, GestureClick,
    GestureDrag, GestureStylus, GestureZoom,
};
use swiftnote_core::{ActiveTool, CanvasPoint, Rect, ScreenPoint};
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

            // Canvas outer backdrop (dark neutral matching Scrble Ink / GNOME dark chrome)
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
            st.sync_wet_texture();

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

            for (page_id, page_canvas_rect) in visible_pages {
                let page_tl = st.viewport.canvas_to_screen(CanvasPoint::new(
                    page_canvas_rect.min_x,
                    page_canvas_rect.min_y,
                ));
                let page_w_scr = (page_canvas_rect.width() * st.viewport.zoom) as f32;
                let page_h_scr = (page_canvas_rect.height() * st.viewport.zoom) as f32;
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

                // Solid page fallback color (ensures zero flicker even before first tile arrives)
                if let Some(page) = st.doc.page(page_id) {
                    let bg = gdk::RGBA::new(
                        f32::from(page.background.r) / 255.0,
                        f32::from(page.background.g) / 255.0,
                        f32::from(page.background.b) / 255.0,
                        1.0,
                    );
                    snapshot.append_color(&bg, &page_bounds);
                }

                // Clip tile drawing strictly to page bounds
                snapshot.push_clip(&page_bounds);
                if let Some(page) = st.doc.page(page_id) {
                    let vis_page = Rect {
                        min_x: vis_canvas.min_x - page_canvas_rect.min_x,
                        min_y: vis_canvas.min_y - page_canvas_rect.min_y,
                        max_x: vis_canvas.max_x - page_canvas_rect.min_x,
                        max_y: vis_canvas.max_y - page_canvas_rect.min_y,
                    };
                    let keys = visible_tile_keys(page, vis_page, bucket);
                    let origin = CanvasPoint::new(page_canvas_rect.min_x, page_canvas_rect.min_y);

                    for key in keys {
                        if let Some(tex) = st.textures.get(&key) {
                            let (x, y, w, h) = st.tile_screen_rect(origin, key);
                            snapshot.append_texture(tex, &graphene::Rect::new(x, y, w, h));
                        }
                    }
                }
                snapshot.pop();
            }

            // Wet Ink overlay drawn directly on top at native resolution
            if let Some(wet_tex) = &st.wet_texture {
                snapshot.append_texture(
                    wet_tex,
                    &graphene::Rect::new(0.0, 0.0, width as f32, height as f32),
                );
            }

            // Live eraser cursor ring when Eraser tool is active
            if let (ActiveTool::Eraser { mode }, Some(hover)) = (st.tool.active(), st.hover_screen)
            {
                let r = (mode.radius_px() * st.viewport.zoom) as f32;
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
        canvas.setup_gestures(state.clone());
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

    fn setup_gestures(&self, state: SharedState) {
        // 1. Hardware Stylus Controller (Wayland zwp_tablet_v2 & X11 XInput2)
        let stylus = GestureStylus::new();
        stylus.set_stylus_only(true);
        {
            let st = state.clone();
            let weak = self.downgrade();
            stylus.connect_down(move |g, x, y| {
                let Some(canvas) = weak.upgrade() else {
                    return;
                };
                let pressure = g.axis(gdk::AxisUse::Pressure).unwrap_or(0.5) as f32;
                let tx = g.axis(gdk::AxisUse::Xtilt).unwrap_or(0.0) as f32;
                let ty = g.axis(gdk::AxisUse::Ytilt).unwrap_or(0.0) as f32;
                let is_eraser = g
                    .device_tool()
                    .map(|t| t.tool_type() == gdk::DeviceToolType::Eraser)
                    .unwrap_or(false);
                let sf = canvas.scale_factor().max(1) as u32;
                let w_px = (canvas.width().max(1) as u32) * sf;
                let h_px = (canvas.height().max(1) as u32) * sf;
                if st.borrow_mut().begin_pointer(
                    ScreenPoint::new(x, y),
                    pressure,
                    tx,
                    ty,
                    0,
                    true,
                    is_eraser,
                    1,
                    w_px,
                    h_px,
                ) {
                    canvas.queue_draw();
                }
            });
        }
        {
            let st = state.clone();
            let weak = self.downgrade();
            stylus.connect_motion(move |g, x, y| {
                let Some(canvas) = weak.upgrade() else {
                    return;
                };
                let pressure = g.axis(gdk::AxisUse::Pressure).unwrap_or(0.5) as f32;
                let tx = g.axis(gdk::AxisUse::Xtilt).unwrap_or(0.0) as f32;
                let ty = g.axis(gdk::AxisUse::Ytilt).unwrap_or(0.0) as f32;
                let mut batch = Vec::with_capacity(8);
                if let Some(backlog) = g.backlog() {
                    for tc in backlog {
                        let axes = tc.axes();
                        let bx = axes.first().copied().unwrap_or(x);
                        let by = axes.get(1).copied().unwrap_or(y);
                        let bp = axes.get(4).copied().unwrap_or(f64::from(pressure)) as f32;
                        let btx = axes.get(5).copied().unwrap_or(f64::from(tx)) as f32;
                        let bty = axes.get(6).copied().unwrap_or(f64::from(ty)) as f32;
                        batch.push((ScreenPoint::new(bx, by), bp, btx, bty, u64::from(tc.time())));
                    }
                }
                batch.push((ScreenPoint::new(x, y), pressure, tx, ty, 0));
                if st.borrow_mut().move_pointer_batch(&batch) {
                    canvas.queue_draw();
                }
            });
        }
        {
            let st = state.clone();
            let weak = self.downgrade();
            stylus.connect_up(move |_, _, _| {
                if let Some(canvas) = weak.upgrade() {
                    if st.borrow_mut().end_pointer() {
                        canvas.queue_draw();
                    }
                }
            });
        }
        self.add_controller(stylus);

        // 2. Mouse & Touch Drag Controller (draws in TouchOrMouse mode, pans when Palm Rejection active)
        let drag = GestureDrag::new();
        drag.set_button(0); // Accept left (draw/pan) and middle (always pan)
        let drag_start = std::rc::Rc::new(std::cell::Cell::new(ScreenPoint::default()));
        {
            let st = state.clone();
            let weak = self.downgrade();
            let start_ref = drag_start.clone();
            drag.connect_drag_begin(move |g, sx, sy| {
                let Some(canvas) = weak.upgrade() else {
                    return;
                };
                // Skip if a stylus tool owns this event (handled by GestureStylus above).
                if let Some(dev) = g.device() {
                    if matches!(
                        dev.source(),
                        gdk::InputSource::Pen | gdk::InputSource::Eraser
                    ) {
                        return;
                    }
                }
                start_ref.set(ScreenPoint::new(sx, sy));
                let sf = canvas.scale_factor().max(1) as u32;
                let w_px = (canvas.width().max(1) as u32) * sf;
                let h_px = (canvas.height().max(1) as u32) * sf;
                let btn = g.current_button();
                if st.borrow_mut().begin_pointer(
                    ScreenPoint::new(sx, sy),
                    0.5,
                    0.0,
                    0.0,
                    0,
                    false,
                    false,
                    btn,
                    w_px,
                    h_px,
                ) {
                    canvas.queue_draw();
                }
            });
        }
        {
            let st = state.clone();
            let weak = self.downgrade();
            let start_ref = drag_start.clone();
            drag.connect_drag_update(move |g, ox, oy| {
                let Some(canvas) = weak.upgrade() else {
                    return;
                };
                if let Some(dev) = g.device() {
                    if matches!(
                        dev.source(),
                        gdk::InputSource::Pen | gdk::InputSource::Eraser
                    ) {
                        return;
                    }
                }
                let s = start_ref.get();
                let pt = ScreenPoint::new(s.x + ox, s.y + oy);
                if st
                    .borrow_mut()
                    .move_pointer_batch(&[(pt, 0.5, 0.0, 0.0, 0)])
                {
                    canvas.queue_draw();
                }
            });
        }
        {
            let st = state.clone();
            let weak = self.downgrade();
            drag.connect_drag_end(move |g, _, _| {
                if let Some(dev) = g.device() {
                    if matches!(
                        dev.source(),
                        gdk::InputSource::Pen | gdk::InputSource::Eraser
                    ) {
                        return;
                    }
                }
                if let Some(canvas) = weak.upgrade() {
                    if st.borrow_mut().end_pointer() {
                        canvas.queue_draw();
                    }
                }
            });
        }
        self.add_controller(drag);

        // 3. 2-Finger Pinch-to-Zoom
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

        // 4. Scroll wheel (Pan) + Ctrl+Scroll (Zoom at cursor)
        let scroll = EventControllerScroll::new(EventControllerScrollFlags::BOTH_AXES);
        {
            let st = state.clone();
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

        // 5. Double-Tap Zoom Toggle (Scrble Ink signature gesture)
        let click = GestureClick::new();
        click.set_button(1);
        {
            let st = state.clone();
            let weak = self.downgrade();
            click.connect_pressed(move |g, n_press, x, y| {
                if n_press != 2 {
                    return;
                }
                // Only trigger double-tap zoom with finger/non-pen or when Ctrl held, so fast
                // handwriting dots/punctuation with pen never accidentally zoom!
                let is_touch_or_ctrl = g
                    .current_event_state()
                    .contains(gdk::ModifierType::CONTROL_MASK)
                    || g.device()
                        .map(|d| d.source() == gdk::InputSource::Touchscreen)
                        .unwrap_or(false);
                if !is_touch_or_ctrl {
                    return;
                }
                if let Some(canvas) = weak.upgrade() {
                    st.borrow_mut()
                        .toggle_double_tap_zoom(ScreenPoint::new(x, y));
                    canvas.queue_draw();
                }
            });
        }
        self.add_controller(click);

        // 6. Hover motion tracking (cursor anchor + live eraser ring)
        let motion = EventControllerMotion::new();
        {
            let st = state;
            let weak = self.downgrade();
            motion.connect_motion(move |_, x, y| {
                let mut s = st.borrow_mut();
                s.hover_screen = Some(ScreenPoint::new(x, y));
                let show_ring = matches!(s.tool.active(), ActiveTool::Eraser { .. });
                drop(s);
                if show_ring {
                    if let Some(canvas) = weak.upgrade() {
                        canvas.queue_draw();
                    }
                }
            });
        }
        self.add_controller(motion);
    }
}
