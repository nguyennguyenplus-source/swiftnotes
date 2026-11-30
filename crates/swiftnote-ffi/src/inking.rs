//! Stylus wet/dry inking, hold-to-shape, segment/stroke eraser, spacer, undo/redo, and stroke
//! query C-ABI entrypoints.

#![allow(unsafe_code, clippy::not_unsafe_ptr_arg_deref)]

use std::collections::{HashMap, HashSet};
use std::ffi::c_void;

use swiftnote_core::{
    compute_segment_erase_filtered, detect_scribble_gesture, find_strokes_to_erase_filtered,
    recognize_shape, recognize_shape_descriptor, snap_straight_line, split_stroke_by_capsule,
    Command, EraserMode, PagePoint, RecognizedShape, Rect, ShapeEntity, ShapeId, StabilizerPreset,
    Stroke, StrokeId, StrokePoint,
};

use crate::engine::{ActiveEraserSession, ActiveWetStroke, FfiInkMode, SnEngine};
use crate::guard::ffi_guard;
use crate::types::{
    fill_render_points, make_render_point, sanitized_canvas, SnCommitResult, SnDirtyResult,
    SnEraseResult, SnInputSample, SnRect, SnStrokeCallback, SnStrokeView, SN_TOOL_ERASER,
    SN_TOOL_PEN, ZERO_RECT,
};

#[no_mangle]
pub extern "C" fn sn_ink_begin(
    engine: *mut SnEngine,
    sample: SnInputSample,
    force_straight_line: bool,
) -> i32 {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return -1;
        };
        let Some((page_index, page_id, page_pt)) =
            eng.locate_page_clamped(sample.canvas_x, sample.canvas_y)
        else {
            return -1;
        };
        eng.selected_image = None;
        eng.smoother.reset();
        let style = eng.current_pen_style();
        let raw = StrokePoint::new(
            page_pt,
            sample.pressure,
            sample.tilt_x,
            sample.tilt_y,
            sample.timestamp_ms,
        );
        let mut points = Vec::with_capacity(256);
        if force_straight_line || eng.ink_mode == FfiInkMode::StraightLine {
            points.push(raw);
        } else if let Some(pt) = eng.smoother.push(raw) {
            points.push(pt);
        } else {
            points.push(raw);
        }
        let mut render_points = Vec::with_capacity(256);
        render_points.push(make_render_point(
            None,
            points[0],
            None,
            style,
            eng.pressure_gamma,
        ));
        let serial = eng.next_wet_serial;
        eng.next_wet_serial = eng.next_wet_serial.wrapping_add(1).max(1);
        eng.wet = Some(ActiveWetStroke {
            page_id,
            page_index,
            style,
            points,
            render_points,
            raw_tail: None,
            predicted_tail_count: 0,
            wet_serial: serial,
            shape_locked: false,
            shape_is_line: false,
            shape_origin_points: Vec::new(),
            shape_center: page_pt,
            shape_lock_radius: 1.0,
            recognized_shape: None,
            recognized_origin: None,
        });
        page_index as i32
    })
}

#[no_mangle]
pub extern "C" fn sn_ink_push_samples(
    engine: *mut SnEngine,
    samples: *const SnInputSample,
    count: usize,
    force_straight_line: bool,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        if samples.is_null() || count == 0 {
            return false;
        }
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let slice = unsafe { std::slice::from_raw_parts(samples, count) };
        let Some(wet) = eng.wet.as_mut() else {
            return false;
        };
        let Some(page_rect) = eng.doc.page_rect_in_canvas(wet.page_id) else {
            return false;
        };

        // If Hold-to-Shape already locked onto a geometric shape, dragging scales/aims it live!
        if wet.shape_locked {
            let last = slice[count - 1];
            let ppos = PagePoint::sanitized(
                last.canvas_x - page_rect.min_x,
                last.canvas_y - page_rect.min_y,
            );
            if wet.shape_is_line && !wet.shape_origin_points.is_empty() {
                let start = wet.shape_origin_points[0];
                let end = StrokePoint::new(
                    ppos,
                    start.pressure,
                    start.tilt_x,
                    start.tilt_y,
                    last.timestamp_ms,
                );
                wet.points = snap_straight_line(&[start, end]);
                if let Some(ref mut rec) = wet.recognized_shape {
                    let cx = (start.pos.x + end.pos.x) * 0.5;
                    let cy = (start.pos.y + end.pos.y) * 0.5;
                    let len = start.pos.distance(end.pos).max(4.0);
                    let ang = (end.pos.y - start.pos.y).atan2(end.pos.x - start.pos.x);
                    rec.x = cx - len * 0.5;
                    rec.y = cy - rec.height * 0.5;
                    rec.width = len;
                    rec.rotation_rad = ang;
                }
            } else if !wet.shape_origin_points.is_empty() {
                let new_r = wet.shape_center.distance(ppos).max(12.0);
                let scale = (new_r / wet.shape_lock_radius.max(12.0)).clamp(0.25, 4.0);
                if let Some(orig) = wet.recognized_origin {
                    let nw = orig.width * scale;
                    let nh = orig.height * scale;
                    wet.recognized_shape = Some(RecognizedShape {
                        kind: orig.kind,
                        x: wet.shape_center.x - nw * 0.5,
                        y: wet.shape_center.y - nh * 0.5,
                        width: nw,
                        height: nh,
                        rotation_rad: orig.rotation_rad,
                    });
                }
                wet.points = wet
                    .shape_origin_points
                    .iter()
                    .map(|pt| {
                        let nx = wet.shape_center.x + (pt.pos.x - wet.shape_center.x) * scale;
                        let ny = wet.shape_center.y + (pt.pos.y - wet.shape_center.y) * scale;
                        StrokePoint::new(
                            PagePoint::sanitized(nx, ny),
                            pt.pressure,
                            pt.tilt_x,
                            pt.tilt_y,
                            pt.timestamp_ms,
                        )
                    })
                    .collect();
            }
            fill_render_points(
                &wet.points,
                wet.style,
                eng.pressure_gamma,
                &mut wet.render_points,
            );
            wet.predicted_tail_count = 0;
            wet.wet_serial = wet.wet_serial.wrapping_add(1).max(1);
            return true;
        }

        let gamma = eng.pressure_gamma;
        let straight = force_straight_line || eng.ink_mode == FfiInkMode::StraightLine;
        let use_raw_tail = !straight && eng.smoother.preset() != StabilizerPreset::Off;
        let prev_committed_len = wet.points.len();
        let mut changed = false;
        let mut latest_raw: Option<StrokePoint> = None;

        for s in slice {
            let ppos =
                PagePoint::sanitized(s.canvas_x - page_rect.min_x, s.canvas_y - page_rect.min_y);
            let raw = StrokePoint::new(ppos, s.pressure, s.tilt_x, s.tilt_y, s.timestamp_ms);
            latest_raw = Some(raw);
            if straight {
                if wet.points.len() == 1 {
                    wet.points.push(raw);
                } else if let Some(last) = wet.points.last_mut() {
                    *last = raw;
                }
                changed = true;
            } else if eng.smoother.preset() == StabilizerPreset::Off {
                let accept = wet
                    .points
                    .last()
                    .is_none_or(|prev| prev.pos.distance_sq(raw.pos) >= 0.0625);
                if accept {
                    wet.points.push(raw);
                    changed = true;
                }
            } else if let Some(pt) = eng.smoother.push(raw) {
                wet.points.push(pt);
                changed = true;
            }
        }

        if straight {
            if changed && wet.points.len() >= 2 {
                let line_pts = snap_straight_line(&wet.points);
                fill_render_points(&line_pts, wet.style, gamma, &mut wet.render_points);
                wet.predicted_tail_count = 0;
                wet.wet_serial = wet.wet_serial.wrapping_add(1).max(1);
            }
            return changed;
        }

        // Remove any previously extrapolated predicted nib tail before touching real points.
        while wet.predicted_tail_count > 0 && !wet.render_points.is_empty() {
            wet.render_points.pop();
            wet.predicted_tail_count -= 1;
        }
        wet.predicted_tail_count = 0;

        if wet.raw_tail.is_some() && !wet.render_points.is_empty() {
            wet.render_points.pop();
            wet.raw_tail = None;
        }

        if wet.points.len() > prev_committed_len {
            let style = wet.style;
            if prev_committed_len > 0 {
                let idx = prev_committed_len - 1;
                let prev = if idx > 0 {
                    Some(wet.points[idx - 1])
                } else {
                    None
                };
                let next = wet.points.get(idx + 1).copied();
                wet.render_points[idx] =
                    make_render_point(prev, wet.points[idx], next, style, gamma);
            }
            for idx in prev_committed_len..wet.points.len() {
                let prev = if idx > 0 {
                    Some(wet.points[idx - 1])
                } else {
                    None
                };
                let next = wet.points.get(idx + 1).copied();
                wet.render_points.push(make_render_point(
                    prev,
                    wet.points[idx],
                    next,
                    style,
                    gamma,
                ));
            }
            changed = true;
        }

        if use_raw_tail {
            if let Some(raw) = latest_raw {
                if wet
                    .points
                    .last()
                    .is_some_and(|p| p.pos.distance_sq(raw.pos) >= 0.25)
                {
                    let prev = wet.points.last().copied();
                    wet.render_points
                        .push(make_render_point(prev, raw, None, wet.style, gamma));
                    wet.raw_tail = Some(raw);
                    changed = true;
                }
            }
        }

        // Optional damped-velocity Nib Prediction (wet ink render buffer ONLY -> 0.00px wet-to-dry shift)
        if eng.nib_prediction_enabled && !straight && !wet.shape_locked {
            let tip_pair = match (wet.raw_tail, wet.points.len()) {
                (Some(rt), n) if n >= 1 => Some((wet.points[n - 1], rt)),
                (None, n) if n >= 2 => Some((wet.points[n - 2], wet.points[n - 1])),
                _ => None,
            };
            if let Some((p_prev, p_curr)) = tip_pair {
                let dt = p_curr.timestamp_ms.saturating_sub(p_prev.timestamp_ms);
                if (1..=40).contains(&dt) {
                    let inv_dt = 1.0 / (dt as f64);
                    let vx = (p_curr.pos.x - p_prev.pos.x) * inv_dt;
                    let vy = (p_curr.pos.y - p_prev.pos.y) * inv_dt;
                    let speed = vx.hypot(vy);
                    if speed > 0.08 {
                        // ~8 ms damped look-ahead (1 frame @ 120Hz / 2 frames @ 240Hz), clamped <= 18 px
                        let mut dx = vx * 5.76;
                        let mut dy = vy * 5.76;
                        let dist = dx.hypot(dy);
                        if dist > 18.0 {
                            let scale = 18.0 / dist;
                            dx *= scale;
                            dy *= scale;
                        }
                        let pred = StrokePoint::new(
                            PagePoint::sanitized(p_curr.pos.x + dx, p_curr.pos.y + dy),
                            p_curr.pressure,
                            p_curr.tilt_x,
                            p_curr.tilt_y,
                            p_curr.timestamp_ms.saturating_add(8),
                        );
                        wet.render_points.push(make_render_point(
                            Some(p_curr),
                            pred,
                            None,
                            wet.style,
                            gamma,
                        ));
                        wet.predicted_tail_count = 1;
                        changed = true;
                    }
                }
            }
        }

        changed
    })
}

#[no_mangle]
pub extern "C" fn sn_ink_try_hold_shape(engine: *mut SnEngine) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        if !eng.hold_to_shape_enabled {
            return false;
        }
        let Some(wet) = eng.wet.as_mut() else {
            return false;
        };
        if wet.shape_locked || wet.points.len() < 6 {
            return false;
        }
        let Some(recognized) = recognize_shape(&wet.points) else {
            return false;
        };
        let recognized_desc = recognize_shape_descriptor(&wet.points);
        if recognized.len() < 2 {
            return false;
        }
        // Distinguish straight line vs closed polygon/ellipse for smooth live resize!
        let first = recognized[0].pos;
        let last = recognized[recognized.len() - 1].pos;
        let is_closed = first.distance(last) < 6.0;

        let mut min_x = f64::INFINITY;
        let mut min_y = f64::INFINITY;
        let mut max_x = f64::NEG_INFINITY;
        let mut max_y = f64::NEG_INFINITY;
        for pt in &recognized {
            min_x = min_x.min(pt.pos.x);
            min_y = min_y.min(pt.pos.y);
            max_x = max_x.max(pt.pos.x);
            max_y = max_y.max(pt.pos.y);
        }
        let center = PagePoint::new((min_x + max_x) * 0.5, (min_y + max_y) * 0.5);
        let current_tip = wet.points.last().map_or(last, |p| p.pos);
        let lock_radius = center.distance(current_tip).max(16.0);

        wet.shape_locked = true;
        wet.shape_is_line = !is_closed;
        wet.shape_center = center;
        wet.shape_lock_radius = lock_radius;
        wet.shape_origin_points = recognized.clone();
        wet.recognized_shape = recognized_desc;
        wet.recognized_origin = recognized_desc;
        wet.points = recognized;
        wet.raw_tail = None;
        wet.predicted_tail_count = 0;
        fill_render_points(
            &wet.points,
            wet.style,
            eng.pressure_gamma,
            &mut wet.render_points,
        );
        wet.wet_serial = wet.wet_serial.wrapping_add(1).max(1);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_ink_end(engine: *mut SnEngine, force_straight_line: bool) -> SnCommitResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnCommitResult::default();
        };
        let Some(mut wet) = eng.wet.take() else {
            return SnCommitResult::default();
        };

        let straight = force_straight_line || eng.ink_mode == FfiInkMode::StraightLine;
        if !wet.shape_locked && !straight && eng.smoother.preset() != StabilizerPreset::Off {
            if let Some(tail) = eng.smoother.finish() {
                if wet
                    .points
                    .last()
                    .is_none_or(|p| p.pos.distance_sq(tail.pos) >= 0.04)
                {
                    wet.points.push(tail);
                }
            }
        }

        // Hold-to-Shape OR InkToShape recognized geometry commits a LIVE editable ShapeEntity!
        let live_shape_desc = if wet.shape_locked {
            wet.recognized_shape
        } else if !straight && eng.ink_mode == FfiInkMode::InkToShape {
            recognize_shape_descriptor(&wet.points)
        } else {
            None
        };

        if let Some(desc) = live_shape_desc {
            let Ok(page) = eng.doc.page_mut(wet.page_id) else {
                return SnCommitResult::default();
            };
            let shape_id = page.alloc_shape_id();
            let mut shape =
                ShapeEntity::new(shape_id, desc.kind, desc.x, desc.y, desc.width, desc.height);
            shape.rotation_rad = desc.rotation_rad;
            shape.stroke_color = wet.style.color;
            shape.stroke_width = wet.style.width.clamp(0.6, 24.0);
            shape.pattern = wet.style.pattern;
            let cmd = Command::UpsertShape {
                page_id: wet.page_id,
                before: None,
                after: shape,
            };
            return match eng.undo.apply(&mut eng.doc, cmd) {
                Ok(Some(reg)) => {
                    eng.bump_page_gen(wet.page_id);
                    eng.dirty = true;
                    SnCommitResult {
                        committed: true,
                        page_index: wet.page_index as i32,
                        stroke_id: shape_id.0,
                        dirty_rect: reg.rect.into(),
                    }
                }
                Ok(None) => SnCommitResult::default(),
                Err(e) => {
                    eng.last_error = e.to_string();
                    SnCommitResult::default()
                }
            };
        }

        // Optional Scribble-to-Erase gesture: rapid zig-zag over existing ink atomically erases
        // those strokes (single Undo step) instead of committing a messy scribble stroke.
        // Never fires on blank paper!
        if eng.scribble_erase_enabled
            && !wet.shape_locked
            && !straight
            && eng.ink_mode == FfiInkMode::Freehand
        {
            if let Some(srect) = detect_scribble_gesture(&wet.points) {
                let query_rect = srect.expanded(6.0);
                let hit_strokes: Vec<Stroke> = eng
                    .doc
                    .pages()
                    .get(wet.page_index)
                    .map(|page| {
                        page.strokes_in_rect_ordered(query_rect)
                            .into_iter()
                            .filter(|st| {
                                st.points.iter().any(|pt| query_rect.contains_point(pt.pos))
                            })
                            .cloned()
                            .collect()
                    })
                    .unwrap_or_default();
                if !hit_strokes.is_empty() {
                    let cmd = Command::ReplaceStrokes {
                        page_id: wet.page_id,
                        removed: hit_strokes,
                        added: Vec::new(),
                    };
                    return match eng.undo.apply(&mut eng.doc, cmd) {
                        Ok(Some(reg)) => {
                            eng.bump_page_gen(wet.page_id);
                            eng.dirty = true;
                            SnCommitResult {
                                committed: true,
                                page_index: wet.page_index as i32,
                                stroke_id: 0,
                                dirty_rect: reg.rect.into(),
                            }
                        }
                        Ok(None) => SnCommitResult::default(),
                        Err(e) => {
                            eng.last_error = e.to_string();
                            SnCommitResult::default()
                        }
                    };
                }
            }
        }

        let final_points = if wet.shape_locked {
            wet.points
        } else if straight {
            snap_straight_line(&wet.points)
        } else if eng.ink_mode == FfiInkMode::InkToShape {
            recognize_shape(&wet.points).unwrap_or(wet.points)
        } else {
            wet.points
        };

        let stroke_ts = final_points.first().map_or(0, |p| p.timestamp_ms);
        let Ok(page) = eng.doc.page_mut(wet.page_id) else {
            return SnCommitResult::default();
        };
        let stroke_id = page.alloc_stroke_id();
        let Some(stroke) = Stroke::new(stroke_id, wet.style, final_points) else {
            return SnCommitResult::default();
        };

        let cmd = Command::AddStroke {
            page_id: wet.page_id,
            stroke,
        };
        match eng.undo.apply(&mut eng.doc, cmd) {
            Ok(Some(reg)) => {
                if eng.audio_recording_active {
                    let offset = stroke_ts.saturating_sub(eng.audio_recording_started_ms);
                    eng.pending_audio_links
                        .push((wet.page_id, stroke_id, offset));
                }
                eng.bump_page_gen(wet.page_id);
                eng.dirty = true;
                SnCommitResult {
                    committed: true,
                    page_index: wet.page_index as i32,
                    stroke_id: stroke_id.0,
                    dirty_rect: reg.rect.into(),
                }
            }
            Ok(None) => SnCommitResult::default(),
            Err(e) => {
                eng.last_error = e.to_string();
                SnCommitResult::default()
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_ink_cancel(engine: *mut SnEngine) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.wet = None;
        eng.smoother.reset();
    })
}

#[no_mangle]
pub extern "C" fn sn_ink_get_wet(
    engine: *mut SnEngine,
    out_page_index: *mut i32,
    out_view: *mut SnStrokeView,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(view)) = (unsafe { engine.as_ref() }, unsafe { out_view.as_mut() })
        else {
            return false;
        };
        let Some(wet) = eng.wet.as_ref() else {
            return false;
        };
        if wet.render_points.is_empty() {
            return false;
        }
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        if let Some(pidx) = unsafe { out_page_index.as_mut() } {
            *pidx = wet.page_index as i32;
        }
        let bounds = swiftnote_core::compute_bounds(&wet.points, wet.style).unwrap_or(ZERO_RECT);
        *view = SnStrokeView {
            id: wet.wet_serial,
            style: wet.style.into(),
            bounds: bounds.into(),
            points: wet.render_points.as_ptr(),
            point_count: wet.render_points.len(),
            selected: false,
        };
        true
    })
}

fn apply_erase_capsule(
    eng: &mut SnEngine,
    session: &mut ActiveEraserSession,
    p0: PagePoint,
    p1: PagePoint,
    mode: EraserMode,
) -> Option<Rect> {
    let pencil_only = eng.eraser_pencil_only;
    let page = eng.doc.page_mut(session.page_id).ok()?;
    let session_removed = &mut session.initial_removed;
    let session_added = &mut session.current_added;
    let session_removed_shapes = &mut session.removed_shapes;
    let radius = mode.radius_px();
    let mut dirty: Option<Rect> = None;

    match mode {
        EraserMode::Stroke => {
            let hit_ids = find_strokes_to_erase_filtered(page, p0, p1, radius, pencil_only);
            for sid in hit_ids {
                if let Some(removed) = page.remove_stroke(sid) {
                    dirty = Some(match dirty {
                        Some(r) => r.union(removed.bounds),
                        None => removed.bounds,
                    });
                    if session_added.remove(&sid).is_none() {
                        session_removed.entry(sid).or_insert(removed);
                    }
                }
            }
            if !pencil_only {
                let hit_shapes: Vec<ShapeId> = page
                    .shapes()
                    .iter()
                    .filter(|sh| {
                        sh.local_edges().iter().any(|e| {
                            let pa = sh.local_to_page(e.a);
                            let pb = sh.local_to_page(e.b);
                            let hr = radius + f64::from(sh.stroke_width) * 0.5;
                            swiftnote_core::segment_to_segment_dist_sq(pa, pb, p0, p1) <= hr * hr
                        })
                    })
                    .map(|sh| sh.id)
                    .collect();
                for sh_id in hit_shapes {
                    if let Some(removed) = page.remove_shape(sh_id) {
                        let b = removed.bounds();
                        dirty = Some(match dirty {
                            Some(r) => r.union(b),
                            None => b,
                        });
                        session_removed_shapes.entry(sh_id).or_insert(removed);
                    }
                }
            }
        }
        EraserMode::Segment(_) => {
            let mut next_id = page.alloc_stroke_id().0;
            let delta =
                compute_segment_erase_filtered(page, p0, p1, radius, pencil_only, &mut || {
                    let id = StrokeId(next_id);
                    next_id += 1;
                    id
                });
            if !delta.is_empty() {
                for removed in delta.removed {
                    if let Some(r) = page.remove_stroke(removed.id) {
                        dirty = Some(match dirty {
                            Some(prev) => prev.union(r.bounds),
                            None => r.bounds,
                        });
                        if session_added.remove(&r.id).is_none() {
                            session_removed.entry(r.id).or_insert(r);
                        }
                    }
                }
                for added in delta.added {
                    let b = page.insert_stroke(added.clone());
                    dirty = Some(match dirty {
                        Some(prev) => prev.union(b),
                        None => b,
                    });
                    session_added.insert(added.id, added);
                }
            }
            // Segment Eraser on live ShapeEntity! Lazily tessellates the touched shape into
            // outline strokes, splits the touched edge(s) cleanly, and keeps the original shape
            // in `session_removed_shapes` so Ctrl+Z restores the exact parametric ShapeEntity!
            if !pencil_only {
                let hit_shapes: Vec<ShapeId> = page
                    .shapes()
                    .iter()
                    .filter(|sh| {
                        sh.local_edges().iter().any(|e| {
                            let pa = sh.local_to_page(e.a);
                            let pb = sh.local_to_page(e.b);
                            let hr = radius + (f64::from(sh.stroke_width) * 0.25).min(6.0);
                            swiftnote_core::segment_to_segment_dist_sq(pa, pb, p0, p1) <= hr * hr
                        })
                    })
                    .map(|sh| sh.id)
                    .collect();

                for sh_id in hit_shapes {
                    if let Some(removed_shape) = page.remove_shape(sh_id) {
                        let sb = removed_shape.bounds();
                        dirty = Some(match dirty {
                            Some(prev) => prev.union(sb),
                            None => sb,
                        });
                        let raw_edges = removed_shape.to_outline_strokes(|| {
                            let id = StrokeId(next_id);
                            next_id += 1;
                            id
                        });
                        for edge_stroke in raw_edges {
                            if let Some(pieces) =
                                split_stroke_by_capsule(&edge_stroke, p0, p1, radius, &mut || {
                                    let id = StrokeId(next_id);
                                    next_id += 1;
                                    id
                                })
                            {
                                for piece in pieces {
                                    let b = page.insert_stroke(piece.clone());
                                    dirty = Some(match dirty {
                                        Some(prev) => prev.union(b),
                                        None => b,
                                    });
                                    session_added.insert(piece.id, piece);
                                }
                            } else {
                                let b = page.insert_stroke(edge_stroke.clone());
                                dirty = Some(match dirty {
                                    Some(prev) => prev.union(b),
                                    None => b,
                                });
                                session_added.insert(edge_stroke.id, edge_stroke);
                            }
                        }
                        session_removed_shapes.entry(sh_id).or_insert(removed_shape);
                    }
                }
            }
        }
    }
    dirty
}

#[no_mangle]
pub extern "C" fn sn_erase_begin(
    engine: *mut SnEngine,
    canvas_x: f64,
    canvas_y: f64,
    force_whole_stroke: bool,
) -> i32 {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return -1;
        };
        let Some((page_index, page_id, ppos)) = eng.locate_page_clamped(canvas_x, canvas_y) else {
            return -1;
        };
        let mode = if force_whole_stroke {
            EraserMode::Stroke
        } else {
            eng.eraser_mode
        };
        let mut session = ActiveEraserSession {
            page_id,
            page_index,
            last_pos: ppos,
            erased_any: false,
            initial_removed: HashMap::new(),
            current_added: HashMap::new(),
            removed_shapes: HashMap::new(),
            dirty_rect: None,
        };
        let dirty_rect = apply_erase_capsule(eng, &mut session, ppos, ppos, mode);
        let erased_any = dirty_rect.is_some();
        if erased_any {
            eng.bump_page_gen(page_id);
            eng.dirty = true;
        }
        session.erased_any = erased_any;
        session.dirty_rect = dirty_rect;
        eng.eraser = Some(session);
        page_index as i32
    })
}

#[no_mangle]
pub extern "C" fn sn_erase_move(
    engine: *mut SnEngine,
    canvas_x: f64,
    canvas_y: f64,
    force_whole_stroke: bool,
) -> SnEraseResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnEraseResult::default();
        };
        let Some(mut session) = eng.eraser.take() else {
            return SnEraseResult::default();
        };
        let Some(ppos) = eng
            .doc
            .canvas_to_specific_page(session.page_id, sanitized_canvas(canvas_x, canvas_y))
        else {
            eng.eraser = Some(session);
            return SnEraseResult::default();
        };
        let mode = if force_whole_stroke {
            EraserMode::Stroke
        } else {
            eng.eraser_mode
        };
        let prev_pos = session.last_pos;
        let step_dirty = apply_erase_capsule(eng, &mut session, prev_pos, ppos, mode);
        session.last_pos = ppos;
        let res = if let Some(d) = step_dirty {
            session.erased_any = true;
            session.dirty_rect = Some(match session.dirty_rect {
                Some(prev) => prev.union(d),
                None => d,
            });
            eng.bump_page_gen(session.page_id);
            eng.dirty = true;
            SnEraseResult {
                erased_any: true,
                page_index: session.page_index as i32,
                dirty_rect: d.into(),
                switched_back_to_pen: false,
            }
        } else {
            SnEraseResult::default()
        };
        eng.eraser = Some(session);
        res
    })
}

#[no_mangle]
pub extern "C" fn sn_erase_end(engine: *mut SnEngine) -> SnEraseResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnEraseResult::default();
        };
        let Some(session) = eng.eraser.take() else {
            return SnEraseResult::default();
        };
        if !session.erased_any {
            return SnEraseResult::default();
        }

        let removed_vec: Vec<Stroke> = session.initial_removed.into_values().collect();
        let added_vec: Vec<Stroke> = session.current_added.into_values().collect();
        let removed_shapes: Vec<ShapeEntity> = session.removed_shapes.into_values().collect();
        if let Ok(page) = eng.doc.page_mut(session.page_id) {
            for a in &added_vec {
                let _ = page.remove_stroke(a.id);
            }
            for r in &removed_vec {
                let _ = page.insert_stroke(r.clone());
            }
            for sh in &removed_shapes {
                let _ = page.insert_shape(sh.clone());
            }
        }

        let cmd = if removed_shapes.is_empty() {
            Command::ReplaceStrokes {
                page_id: session.page_id,
                removed: removed_vec,
                added: added_vec,
            }
        } else {
            let mut cmds = Vec::with_capacity(removed_shapes.len() + 1);
            for sh in removed_shapes {
                cmds.push(Command::RemoveShape {
                    page_id: session.page_id,
                    shape: sh,
                });
            }
            if !removed_vec.is_empty() || !added_vec.is_empty() {
                cmds.push(Command::ReplaceStrokes {
                    page_id: session.page_id,
                    removed: removed_vec,
                    added: added_vec,
                });
            }
            Command::Batch(cmds)
        };
        let _ = eng.undo.apply(&mut eng.doc, cmd);
        eng.bump_page_gen(session.page_id);
        eng.dirty = true;

        let switched = if eng.back_to_pen && eng.active_tool == SN_TOOL_ERASER {
            eng.active_tool = SN_TOOL_PEN;
            true
        } else {
            false
        };

        SnEraseResult {
            erased_any: true,
            page_index: session.page_index as i32,
            dirty_rect: session.dirty_rect.unwrap_or(ZERO_RECT).into(),
            switched_back_to_pen: switched,
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_spacer_shift(
    engine: *mut SnEngine,
    page_index: usize,
    y_threshold: f64,
    delta_y: f64,
) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        if !y_threshold.is_finite() || !delta_y.is_finite() || delta_y.abs() < 0.5 {
            return SnDirtyResult::default();
        }
        let Some(page) = eng.doc.pages().get(page_index) else {
            return SnDirtyResult::default();
        };
        let page_id = page.id;

        let removed_strokes: Vec<Stroke> = page
            .strokes_in_order()
            .filter(|s| s.bounds.min_y >= y_threshold)
            .cloned()
            .collect();
        let shapes_below: Vec<swiftnote_core::ShapeEntity> = page
            .shapes()
            .iter()
            .filter(|sh| sh.y >= y_threshold)
            .cloned()
            .collect();
        let texts_below: Vec<swiftnote_core::TextEntity> = page
            .texts()
            .iter()
            .filter(|t| t.y >= y_threshold)
            .cloned()
            .collect();
        let images_below: Vec<swiftnote_core::ImageEntity> = page
            .images()
            .iter()
            .filter(|img| !img.locked && img.y >= y_threshold)
            .cloned()
            .collect();

        if removed_strokes.is_empty()
            && shapes_below.is_empty()
            && texts_below.is_empty()
            && images_below.is_empty()
        {
            return SnDirtyResult::default();
        }

        // Clamp upward collapse so no shifted item ever flies above the top edge (y >= 8.0).
        let mut effective_dy = delta_y;
        if effective_dy < 0.0 {
            let mut min_top = f64::INFINITY;
            for s in &removed_strokes {
                min_top = min_top.min(s.bounds.min_y);
            }
            for sh in &shapes_below {
                min_top = min_top.min(sh.y);
            }
            for t in &texts_below {
                min_top = min_top.min(t.y);
            }
            for img in &images_below {
                min_top = min_top.min(img.y);
            }
            if min_top.is_finite() {
                let min_allowed_dy = (8.0 - min_top).min(0.0);
                effective_dy = effective_dy.max(min_allowed_dy);
            }
            if effective_dy.abs() < 0.5 {
                return SnDirtyResult::default();
            }
        }

        let mut cmds: Vec<Command> = Vec::new();
        if !removed_strokes.is_empty() {
            let mut added = removed_strokes.clone();
            for s in &mut added {
                for pt in &mut s.points {
                    pt.pos.y += effective_dy;
                }
                s.recompute_bounds();
            }
            cmds.push(Command::ReplaceStrokes {
                page_id,
                removed: removed_strokes,
                added,
            });
        }
        for sh in shapes_below {
            let mut after = sh.clone();
            after.y += effective_dy;
            cmds.push(Command::UpsertShape {
                page_id,
                before: Some(sh),
                after,
            });
        }
        for t in texts_below {
            let mut after = t.clone();
            after.y += effective_dy;
            cmds.push(Command::UpsertText {
                page_id,
                before: Some(t),
                after,
            });
        }
        for img in images_below {
            let mut after = img.clone();
            after.y += effective_dy;
            cmds.push(Command::UpdateImage {
                page_id,
                before: img,
                after,
            });
        }

        let cmd = if cmds.len() == 1 {
            cmds.remove(0)
        } else {
            Command::Batch(cmds)
        };
        match eng.undo.apply(&mut eng.doc, cmd) {
            Ok(reg) => eng.dirty_from_region(reg),
            Err(_) => SnDirtyResult::default(),
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_undo(engine: *mut SnEngine) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        eng.selection = None;
        eng.selected_image = None;
        match eng.undo.undo(&mut eng.doc) {
            Ok(reg) => eng.dirty_from_region(reg),
            Err(e) => {
                eng.last_error = e.to_string();
                SnDirtyResult::default()
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_redo(engine: *mut SnEngine) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        eng.selection = None;
        eng.selected_image = None;
        match eng.undo.redo(&mut eng.doc) {
            Ok(reg) => eng.dirty_from_region(reg),
            Err(e) => {
                eng.last_error = e.to_string();
                SnDirtyResult::default()
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_page_for_each_stroke_meta_in_rect(
    engine: *mut SnEngine,
    page_index: usize,
    query_rect: SnRect,
    callback: Option<SnStrokeCallback>,
    user_data: *mut c_void,
) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(cb)) = (unsafe { engine.as_mut() }, callback) else {
            return;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return;
        };
        let page_id = page.id;
        let query: Rect = query_rect.into();
        let full_page = query.min_x <= 0.0
            && query.min_y <= 0.0
            && query.max_x >= page.size.width
            && query.max_y >= page.size.height;

        let selected_ids: Option<&HashSet<StrokeId>> = eng
            .selection
            .as_ref()
            .filter(|s| s.page_id == page_id)
            .map(|s| &s.stroke_ids);

        let audio_sync_on = eng.audio_playback_active && eng.audio_ink_sync_highlight;
        let audio_clip_id = eng.audio_playback_clip_id.as_str();
        let audio_ms = eng.audio_playback_ms;
        let is_audio_lit = |sid: StrokeId| -> bool {
            if !audio_sync_on {
                return false;
            }
            eng.doc
                .stroke_audio_offset_ms(page_id, sid, audio_clip_id)
                .is_some_and(|off| off.abs_diff(audio_ms) <= 650)
        };

        if full_page {
            for stroke in page.strokes_in_order() {
                let view = SnStrokeView {
                    id: stroke.id.0,
                    style: stroke.style.into(),
                    bounds: stroke.bounds.into(),
                    points: std::ptr::null(),
                    point_count: stroke.points.len(),
                    selected: selected_ids.is_some_and(|set| set.contains(&stroke.id))
                        || is_audio_lit(stroke.id),
                };
                cb(&view, user_data);
            }
        } else {
            eng.scratch_hits.clear();
            eng.scratch_hits.extend(page.index.query_rect(query));
            if eng.scratch_hits.is_empty() {
                return;
            }
            for stroke in page.strokes_in_order() {
                if !eng.scratch_hits.contains(&stroke.id) {
                    continue;
                }
                let view = SnStrokeView {
                    id: stroke.id.0,
                    style: stroke.style.into(),
                    bounds: stroke.bounds.into(),
                    points: std::ptr::null(),
                    point_count: stroke.points.len(),
                    selected: selected_ids.is_some_and(|set| set.contains(&stroke.id))
                        || is_audio_lit(stroke.id),
                };
                cb(&view, user_data);
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_page_for_each_stroke_in_rect(
    engine: *mut SnEngine,
    page_index: usize,
    query_rect: SnRect,
    callback: Option<SnStrokeCallback>,
    user_data: *mut c_void,
) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(cb)) = (unsafe { engine.as_mut() }, callback) else {
            return;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return;
        };
        let page_id = page.id;
        let query: Rect = query_rect.into();
        let full_page = query.min_x <= 0.0
            && query.min_y <= 0.0
            && query.max_x >= page.size.width
            && query.max_y >= page.size.height;

        let selected_ids: Option<&HashSet<StrokeId>> = eng
            .selection
            .as_ref()
            .filter(|s| s.page_id == page_id)
            .map(|s| &s.stroke_ids);

        let gamma = eng.pressure_gamma;
        let audio_sync_on = eng.audio_playback_active && eng.audio_ink_sync_highlight;
        let audio_clip_id = eng.audio_playback_clip_id.clone();
        let audio_ms = eng.audio_playback_ms;
        let scratch = &mut eng.scratch_points;
        let doc_ref = &eng.doc;
        let page = &doc_ref.pages()[page_index];
        let is_audio_lit = |sid: StrokeId| -> bool {
            if !audio_sync_on {
                return false;
            }
            doc_ref
                .stroke_audio_offset_ms(page_id, sid, &audio_clip_id)
                .is_some_and(|off| off.abs_diff(audio_ms) <= 650)
        };

        if full_page {
            for stroke in page.strokes_in_order() {
                fill_render_points(&stroke.points, stroke.style, gamma, scratch);
                let view = SnStrokeView {
                    id: stroke.id.0,
                    style: stroke.style.into(),
                    bounds: stroke.bounds.into(),
                    points: scratch.as_ptr(),
                    point_count: scratch.len(),
                    selected: selected_ids.is_some_and(|set| set.contains(&stroke.id))
                        || is_audio_lit(stroke.id),
                };
                cb(&view, user_data);
            }
        } else {
            for stroke in page.strokes_in_rect_ordered(query) {
                fill_render_points(&stroke.points, stroke.style, gamma, scratch);
                let view = SnStrokeView {
                    id: stroke.id.0,
                    style: stroke.style.into(),
                    bounds: stroke.bounds.into(),
                    points: scratch.as_ptr(),
                    point_count: scratch.len(),
                    selected: selected_ids.is_some_and(|set| set.contains(&stroke.id))
                        || is_audio_lit(stroke.id),
                };
                cb(&view, user_data);
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_page_get_stroke_by_id(
    engine: *mut SnEngine,
    page_index: usize,
    stroke_id: u64,
    callback: Option<SnStrokeCallback>,
    user_data: *mut c_void,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(cb)) = (unsafe { engine.as_mut() }, callback) else {
            return false;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return false;
        };
        let Some(stroke) = page.get_stroke(StrokeId(stroke_id)) else {
            return false;
        };
        let page_id = page.id;
        let selected = eng
            .selection
            .as_ref()
            .is_some_and(|s| s.page_id == page_id && s.stroke_ids.contains(&stroke.id));
        let gamma = eng.pressure_gamma;
        let scratch = &mut eng.scratch_points;
        fill_render_points(&stroke.points, stroke.style, gamma, scratch);
        let view = SnStrokeView {
            id: stroke.id.0,
            style: stroke.style.into(),
            bounds: stroke.bounds.into(),
            points: scratch.as_ptr(),
            point_count: scratch.len(),
            selected,
        };
        cb(&view, user_data);
        true
    })
}
