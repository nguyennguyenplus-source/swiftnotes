//! Lasso and unified multi-object (strokes, shapes, text, images) selection C-ABI entrypoints.

#![allow(unsafe_code, clippy::not_unsafe_ptr_arg_deref)]

use std::collections::HashSet;

use swiftnote_core::{
    BrushKind, Color, Command, DirtyRegion, Document, ImageEntity, ImageId, PageId, PagePoint,
    Rect, ShapeEntity, ShapeId, Stroke, StrokeId, TextEntity, TextId,
};

use crate::engine::{ActiveSelection, SelectedImage, SelectionColorSnapshot, SnEngine};
use crate::guard::ffi_guard;
use crate::types::{
    point_in_polygon, sanitized_canvas, SnColor, SnDirtyResult, SnPoint2D, SnRect, SnSelectionInfo,
    SN_SEL_IMAGE, SN_SEL_MULTI, SN_SEL_NONE, SN_SEL_SHAPE, SN_SEL_STROKE, SN_SEL_TEXT,
};

#[no_mangle]
pub extern "C" fn sn_lasso_begin(engine: *mut SnEngine, canvas_x: f64, canvas_y: f64) -> i32 {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return -1;
        };
        let Some((page_index, page_id, ppos)) = eng.locate_page_clamped(canvas_x, canvas_y) else {
            return -1;
        };
        eng.selection = None;
        eng.selected_image = None;
        eng.lasso_page_id = Some(page_id);
        eng.lasso_polygon.clear();
        eng.lasso_polygon.push(SnPoint2D {
            x: ppos.x as f32,
            y: ppos.y as f32,
        });
        page_index as i32
    })
}

#[no_mangle]
pub extern "C" fn sn_lasso_push(engine: *mut SnEngine, canvas_x: f64, canvas_y: f64) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(page_id) = eng.lasso_page_id else {
            return false;
        };
        let Some(ppos) = eng
            .doc
            .canvas_to_specific_page(page_id, sanitized_canvas(canvas_x, canvas_y))
        else {
            return false;
        };
        let next = SnPoint2D {
            x: ppos.x as f32,
            y: ppos.y as f32,
        };
        if let Some(last) = eng.lasso_polygon.last() {
            let dx = next.x - last.x;
            let dy = next.y - last.y;
            if dx * dx + dy * dy < 9.0 {
                return false;
            }
        }
        eng.lasso_polygon.push(next);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_lasso_end(engine: *mut SnEngine) -> usize {
    ffi_guard(|| sn_lasso_end_ex(engine, false))
}

#[no_mangle]
pub extern "C" fn sn_lasso_end_ex(engine: *mut SnEngine, additive: bool) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return 0;
        };
        let Some(page_id) = eng.lasso_page_id.take() else {
            eng.lasso_polygon.clear();
            return 0;
        };
        if eng.lasso_polygon.len() < 3 {
            eng.lasso_polygon.clear();
            return 0;
        }

        let mut min_x = f64::INFINITY;
        let mut min_y = f64::INFINITY;
        let mut max_x = f64::NEG_INFINITY;
        let mut max_y = f64::NEG_INFINITY;
        for pt in &eng.lasso_polygon {
            min_x = min_x.min(f64::from(pt.x));
            min_y = min_y.min(f64::from(pt.y));
            max_x = max_x.max(f64::from(pt.x));
            max_y = max_y.max(f64::from(pt.y));
        }
        let query = Rect {
            min_x,
            min_y,
            max_x,
            max_y,
        };

        let mut sel = if additive {
            match eng.selection.take() {
                Some(existing) if existing.page_id == page_id => existing,
                _ => ActiveSelection::new(page_id),
            }
        } else {
            ActiveSelection::new(page_id)
        };
        if let Some(page) = eng.doc.page(page_id) {
            for stroke in page.strokes_in_rect_ordered(query) {
                let mut inside_count = 0usize;
                for pt in &stroke.points {
                    if point_in_polygon(pt.pos.x as f32, pt.pos.y as f32, &eng.lasso_polygon) {
                        inside_count += 1;
                    }
                }
                if inside_count * 2 >= stroke.points.len().max(1) {
                    sel.stroke_ids.insert(stroke.id);
                }
            }
            for sh in page.shapes() {
                let c = sh.center();
                if point_in_polygon(c.x as f32, c.y as f32, &eng.lasso_polygon) {
                    sel.shape_ids.insert(sh.id);
                }
            }
            for tx in page.texts() {
                let c = tx.center();
                if point_in_polygon(c.x as f32, c.y as f32, &eng.lasso_polygon) {
                    sel.text_ids.insert(tx.id);
                }
            }
            for img in page.images() {
                if !img.locked {
                    let cx = (img.x + img.width * 0.5) as f32;
                    let cy = (img.y + img.height * 0.5) as f32;
                    if point_in_polygon(cx, cy, &eng.lasso_polygon) {
                        sel.image_ids.insert(img.id);
                    }
                }
            }
        }
        eng.lasso_polygon.clear();
        let count = sel.total_count();
        if count > 0 {
            eng.selection = Some(sel);
            sync_selected_image_from_selection(eng);
        } else {
            eng.selection = None;
            eng.selected_image = None;
        }
        count
    })
}

#[no_mangle]
pub extern "C" fn sn_lasso_get_points(
    engine: *const SnEngine,
    out_page_index: *mut i32,
    out_pts: *mut *const SnPoint2D,
) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        let Some(page_id) = eng.lasso_page_id else {
            return 0;
        };
        if eng.lasso_polygon.is_empty() {
            return 0;
        }
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        if let Some(pidx) = unsafe { out_page_index.as_mut() } {
            *pidx = eng.page_index_of(page_id).map_or(-1, |i| i as i32);
        }
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        if let Some(ptr) = unsafe { out_pts.as_mut() } {
            *ptr = eng.lasso_polygon.as_ptr();
        }
        eng.lasso_polygon.len()
    })
}

fn compute_selection_bounds(doc: &Document, sel: &ActiveSelection) -> Option<Rect> {
    let page = doc.page(sel.page_id)?;
    let mut bounds: Option<Rect> = None;
    let mut acc = |r: Rect| {
        bounds = Some(match bounds {
            Some(prev) => prev.union(r),
            None => r,
        });
    };
    for sid in &sel.stroke_ids {
        if let Some(s) = page.get_stroke(*sid) {
            acc(s.bounds);
        }
    }
    for sh_id in &sel.shape_ids {
        if let Some(sh) = page.get_shape(*sh_id) {
            acc(sh.bounds());
        }
    }
    for tx_id in &sel.text_ids {
        if let Some(tx) = page.get_text(*tx_id) {
            acc(tx.bounds());
        }
    }
    for img_id in &sel.image_ids {
        if let Some(img) = page.get_image(*img_id) {
            acc(img.bounds());
        }
    }
    bounds
}

fn sync_selected_image_from_selection(eng: &mut SnEngine) {
    if let Some(sel) = eng.selection.as_ref() {
        if sel.total_count() == 1 && sel.image_ids.len() == 1 {
            if let Some(&iid) = sel.image_ids.iter().next() {
                let keep_before = eng
                    .selected_image
                    .as_ref()
                    .filter(|si| si.page_id == sel.page_id && si.image_id == iid)
                    .and_then(|si| si.transform_before.clone());
                eng.selected_image = Some(SelectedImage {
                    page_id: sel.page_id,
                    image_id: iid,
                    transform_before: keep_before,
                });
                return;
            }
        }
    }
    eng.selected_image = None;
}

#[no_mangle]
pub extern "C" fn sn_selection_get_bounds(
    engine: *const SnEngine,
    out_page_index: *mut i32,
    out_bounds: *mut SnRect,
    out_count: *mut usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return false;
        };
        let Some(sel) = eng.selection.as_ref() else {
            return false;
        };
        let Some(bounds) = compute_selection_bounds(&eng.doc, sel) else {
            return false;
        };
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        if let Some(pidx) = unsafe { out_page_index.as_mut() } {
            *pidx = eng.page_index_of(sel.page_id).map_or(-1, |i| i as i32);
        }
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        if let Some(b) = unsafe { out_bounds.as_mut() } {
            *b = bounds.into();
        }
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        if let Some(c) = unsafe { out_count.as_mut() } {
            *c = sel.total_count();
        }
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_selection_get_info(
    engine: *const SnEngine,
    out_info: *mut SnSelectionInfo,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe { out_info.as_mut() })
        else {
            return false;
        };
        let Some(sel) = eng.selection.as_ref() else {
            *out = SnSelectionInfo::default();
            return false;
        };
        let Some(bounds) = compute_selection_bounds(&eng.doc, sel) else {
            *out = SnSelectionInfo::default();
            return false;
        };
        let total = sel.total_count();
        let (single_kind, single_id) = if total == 1 {
            if let Some(&id) = sel.shape_ids.iter().next() {
                (SN_SEL_SHAPE, id.0)
            } else if let Some(&id) = sel.text_ids.iter().next() {
                (SN_SEL_TEXT, id.0)
            } else if let Some(&id) = sel.image_ids.iter().next() {
                (SN_SEL_IMAGE, id.0)
            } else if let Some(&id) = sel.stroke_ids.iter().next() {
                (SN_SEL_STROKE, id.0)
            } else {
                (SN_SEL_NONE, 0)
            }
        } else if total > 1 {
            (SN_SEL_MULTI, 0)
        } else {
            (SN_SEL_NONE, 0)
        };
        *out = SnSelectionInfo {
            active: total > 0,
            page_index: eng.page_index_of(sel.page_id).map_or(-1, |i| i as i32),
            bounds: bounds.into(),
            stroke_count: sel.stroke_ids.len(),
            shape_count: sel.shape_ids.len(),
            text_count: sel.text_ids.len(),
            image_count: sel.image_ids.len(),
            single_kind,
            single_id,
        };
        total > 0
    })
}

#[no_mangle]
pub extern "C" fn sn_select_point(
    engine: *mut SnEngine,
    canvas_x: f64,
    canvas_y: f64,
    additive: bool,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some((pid, ppos)) = eng.doc.canvas_to_page(sanitized_canvas(canvas_x, canvas_y)) else {
            if !additive {
                eng.selection = None;
                eng.selected_image = None;
            }
            return false;
        };
        let Some(page) = eng.doc.page(pid) else {
            return false;
        };

        // Hit-test top-down by visual Z-order: Text -> Stroke -> Shape -> Unlocked Image
        enum Hit {
            Text(TextId),
            Shape(ShapeId),
            Image(ImageId),
            Stroke(StrokeId),
        }

        let mut hit: Option<Hit> = None;
        for tx in page.texts().iter().rev() {
            if tx.hit_test(ppos, 6.0) {
                hit = Some(Hit::Text(tx.id));
                break;
            }
        }
        if hit.is_none() {
            for sh in page.shapes().iter().rev() {
                if sh.hit_test(ppos, 8.0) {
                    hit = Some(Hit::Shape(sh.id));
                    break;
                }
            }
        }
        if hit.is_none() {
            let query = Rect::from_xywh(ppos.x - 10.0, ppos.y - 10.0, 20.0, 20.0);
            for st in page.strokes_in_rect_ordered(query).into_iter().rev() {
                if swiftnote_core::stroke_hits_capsule(st, ppos, ppos, 8.0) {
                    hit = Some(Hit::Stroke(st.id));
                    break;
                }
            }
        }
        if hit.is_none() {
            for img in page.images().iter().rev() {
                if !img.locked
                    && ppos.x >= img.x
                    && ppos.x <= img.x + img.width
                    && ppos.y >= img.y
                    && ppos.y <= img.y + img.height
                {
                    hit = Some(Hit::Image(img.id));
                    break;
                }
            }
        }

        let Some(found) = hit else {
            if !additive {
                eng.selection = None;
                eng.selected_image = None;
            }
            return false;
        };

        let mut sel = if additive {
            match eng.selection.take() {
                Some(existing) if existing.page_id == pid => existing,
                _ => ActiveSelection::new(pid),
            }
        } else {
            ActiveSelection::new(pid)
        };

        match found {
            Hit::Text(id) => {
                if additive && sel.text_ids.contains(&id) {
                    sel.text_ids.remove(&id);
                } else {
                    sel.text_ids.insert(id);
                }
            }
            Hit::Shape(id) => {
                if additive && sel.shape_ids.contains(&id) {
                    sel.shape_ids.remove(&id);
                } else {
                    sel.shape_ids.insert(id);
                }
            }
            Hit::Image(id) => {
                if additive && sel.image_ids.contains(&id) {
                    sel.image_ids.remove(&id);
                } else {
                    sel.image_ids.insert(id);
                }
            }
            Hit::Stroke(id) => {
                if additive && sel.stroke_ids.contains(&id) {
                    sel.stroke_ids.remove(&id);
                } else {
                    sel.stroke_ids.insert(id);
                }
            }
        }

        if sel.total_count() == 0 {
            eng.selection = None;
            eng.selected_image = None;
            false
        } else {
            eng.selection = Some(sel);
            sync_selected_image_from_selection(eng);
            true
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_select_rect(
    engine: *mut SnEngine,
    canvas_rect: SnRect,
    additive: bool,
) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return 0;
        };
        let rx0 = canvas_rect.min_x.min(canvas_rect.max_x);
        let ry0 = canvas_rect.min_y.min(canvas_rect.max_y);
        let rx1 = canvas_rect.min_x.max(canvas_rect.max_x);
        let ry1 = canvas_rect.min_y.max(canvas_rect.max_y);
        let cx = (rx0 + rx1) * 0.5;
        let cy = (ry0 + ry1) * 0.5;

        let Some((_, pid, _)) = eng.locate_page_clamped(cx, cy) else {
            return 0;
        };
        let Some(page_rect) = eng.doc.page_rect_in_canvas(pid) else {
            return 0;
        };
        let page_query = Rect {
            min_x: rx0 - page_rect.min_x,
            min_y: ry0 - page_rect.min_y,
            max_x: rx1 - page_rect.min_x,
            max_y: ry1 - page_rect.min_y,
        };

        let mut sel = if additive {
            match eng.selection.take() {
                Some(existing) if existing.page_id == pid => existing,
                _ => ActiveSelection::new(pid),
            }
        } else {
            ActiveSelection::new(pid)
        };

        let pt_in_query = |p: PagePoint| -> bool {
            p.x >= page_query.min_x
                && p.x <= page_query.max_x
                && p.y >= page_query.min_y
                && p.y <= page_query.max_y
        };

        if let Some(page) = eng.doc.page(pid) {
            // Strict full-containment selection: an object is selected ONLY when completely inside `page_query`.
            for st in page.strokes_in_rect_ordered(page_query) {
                if !st.points.is_empty() && st.points.iter().all(|pt| pt_in_query(pt.pos)) {
                    sel.stroke_ids.insert(st.id);
                }
            }
            for sh in page.shapes() {
                let corners = [
                    sh.local_to_page(PagePoint::new(0.0, 0.0)),
                    sh.local_to_page(PagePoint::new(sh.width, 0.0)),
                    sh.local_to_page(PagePoint::new(sh.width, sh.height)),
                    sh.local_to_page(PagePoint::new(0.0, sh.height)),
                ];
                if corners.into_iter().all(pt_in_query) {
                    sel.shape_ids.insert(sh.id);
                }
            }
            for tx in page.texts() {
                let corners = [
                    tx.local_to_page(PagePoint::new(0.0, 0.0)),
                    tx.local_to_page(PagePoint::new(tx.width, 0.0)),
                    tx.local_to_page(PagePoint::new(tx.width, tx.height)),
                    tx.local_to_page(PagePoint::new(0.0, tx.height)),
                ];
                if corners.into_iter().all(pt_in_query) {
                    sel.text_ids.insert(tx.id);
                }
            }
            for img in page.images() {
                if !img.locked {
                    let ib = img.bounds();
                    if ib.min_x >= page_query.min_x
                        && ib.max_x <= page_query.max_x
                        && ib.min_y >= page_query.min_y
                        && ib.max_y <= page_query.max_y
                    {
                        sel.image_ids.insert(img.id);
                    }
                }
            }
        }

        let count = sel.total_count();
        if count == 0 {
            eng.selection = None;
            eng.selected_image = None;
        } else {
            eng.selection = Some(sel);
            sync_selected_image_from_selection(eng);
        }
        count
    })
}

#[no_mangle]
pub extern "C" fn sn_selection_clear(engine: *mut SnEngine) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.selection = None;
        eng.selected_image = None;
        eng.selection_color_snapshot = None;
        eng.lasso_polygon.clear();
        eng.lasso_page_id = None;
    })
}

#[no_mangle]
pub extern "C" fn sn_selection_hit_test(
    engine: *const SnEngine,
    canvas_x: f64,
    canvas_y: f64,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return false;
        };
        let Some(sel) = eng.selection.as_ref() else {
            return false;
        };
        let Some(bounds) = compute_selection_bounds(&eng.doc, sel) else {
            return false;
        };
        let Some(ppos) = eng
            .doc
            .canvas_to_specific_page(sel.page_id, sanitized_canvas(canvas_x, canvas_y))
        else {
            return false;
        };
        let padded = bounds.expanded(10.0);
        ppos.x >= padded.min_x
            && ppos.x <= padded.max_x
            && ppos.y >= padded.min_y
            && ppos.y <= padded.max_y
    })
}

#[no_mangle]
pub extern "C" fn sn_selection_drag_begin(
    engine: *mut SnEngine,
    canvas_x: f64,
    canvas_y: f64,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(sel) = eng.selection.as_mut() else {
            return false;
        };
        let Some(ppos) = eng
            .doc
            .canvas_to_specific_page(sel.page_id, sanitized_canvas(canvas_x, canvas_y))
        else {
            return false;
        };
        let Some(page) = eng.doc.page(sel.page_id) else {
            return false;
        };
        let orig_strokes: Vec<Stroke> = sel
            .stroke_ids
            .iter()
            .filter_map(|id| page.get_stroke(*id).cloned())
            .collect();
        let orig_shapes: Vec<ShapeEntity> = sel
            .shape_ids
            .iter()
            .filter_map(|id| page.get_shape(*id).cloned())
            .collect();
        let orig_texts: Vec<TextEntity> = sel
            .text_ids
            .iter()
            .filter_map(|id| page.get_text(*id).cloned())
            .collect();
        let orig_images: Vec<ImageEntity> = sel
            .image_ids
            .iter()
            .filter_map(|id| page.get_image(*id).cloned())
            .collect();
        if orig_strokes.is_empty()
            && orig_shapes.is_empty()
            && orig_texts.is_empty()
            && orig_images.is_empty()
        {
            return false;
        }
        sel.dragging = true;
        sel.drag_start_page = ppos;
        sel.drag_last_page = ppos;
        sel.drag_originals = orig_strokes;
        sel.drag_orig_shapes = orig_shapes;
        sel.drag_orig_texts = orig_texts;
        sel.drag_orig_images = orig_images;
        sel.drag_total_dx = 0.0;
        sel.drag_total_dy = 0.0;
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_selection_drag_move(
    engine: *mut SnEngine,
    canvas_x: f64,
    canvas_y: f64,
) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        let Some(mut sel) = eng.selection.take() else {
            return SnDirtyResult::default();
        };
        if !sel.dragging {
            eng.selection = Some(sel);
            return SnDirtyResult::default();
        }
        let Some(ppos) = eng
            .doc
            .canvas_to_specific_page(sel.page_id, sanitized_canvas(canvas_x, canvas_y))
        else {
            eng.selection = Some(sel);
            return SnDirtyResult::default();
        };
        let dx = ppos.x - sel.drag_last_page.x;
        let dy = ppos.y - sel.drag_last_page.y;
        if dx.abs() < 1e-4 && dy.abs() < 1e-4 {
            eng.selection = Some(sel);
            return SnDirtyResult::default();
        }
        sel.drag_last_page = ppos;
        sel.drag_total_dx += dx;
        sel.drag_total_dy += dy;

        let mut dirty: Option<Rect> = None;
        let mut union_d = |r: Rect| {
            dirty = Some(match dirty {
                Some(prev) => prev.union(r),
                None => r,
            });
        };
        if let Ok(page) = eng.doc.page_mut(sel.page_id) {
            let sids: Vec<StrokeId> = sel.stroke_ids.iter().copied().collect();
            for sid in sids {
                if let Some(mut stroke) = page.remove_stroke(sid) {
                    union_d(stroke.bounds);
                    for pt in &mut stroke.points {
                        pt.pos.x += dx;
                        pt.pos.y += dy;
                    }
                    stroke.recompute_bounds();
                    union_d(page.insert_stroke(stroke));
                }
            }
            let sh_ids: Vec<ShapeId> = sel.shape_ids.iter().copied().collect();
            for sh_id in sh_ids {
                if let Some(mut sh) = page.get_shape(sh_id).cloned() {
                    union_d(sh.bounds());
                    sh.x += dx;
                    sh.y += dy;
                    union_d(page.insert_shape(sh));
                }
            }
            let tx_ids: Vec<TextId> = sel.text_ids.iter().copied().collect();
            for tx_id in tx_ids {
                if let Some(mut tx) = page.get_text(tx_id).cloned() {
                    union_d(tx.bounds());
                    tx.x += dx;
                    tx.y += dy;
                    union_d(page.insert_text(tx));
                }
            }
            let img_ids: Vec<ImageId> = sel.image_ids.iter().copied().collect();
            for img_id in img_ids {
                if let Some(mut img) = page.get_image(img_id).cloned() {
                    union_d(img.bounds());
                    img.x += dx;
                    img.y += dy;
                    union_d(page.insert_image(img));
                }
            }
        }
        let page_id = sel.page_id;
        eng.selection = Some(sel);
        if let Some(d) = dirty {
            eng.bump_page_gen(page_id);
            let idx = eng.page_index_of(page_id).map_or(-1, |i| i as i32);
            SnDirtyResult {
                changed: true,
                page_index: idx,
                dirty_rect: d.into(),
            }
        } else {
            SnDirtyResult::default()
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_selection_drag_end(engine: *mut SnEngine) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        let Some(mut sel) = eng.selection.take() else {
            return SnDirtyResult::default();
        };
        if !sel.dragging {
            eng.selection = Some(sel);
            return SnDirtyResult::default();
        }
        sel.dragging = false;
        let moved = sel.drag_total_dx.abs() > 1e-3 || sel.drag_total_dy.abs() > 1e-3;
        let orig_strokes = std::mem::take(&mut sel.drag_originals);
        let orig_shapes = std::mem::take(&mut sel.drag_orig_shapes);
        let orig_texts = std::mem::take(&mut sel.drag_orig_texts);
        let orig_images = std::mem::take(&mut sel.drag_orig_images);
        let page_id = sel.page_id;

        let res = if moved {
            commit_selection_snapshot_batch(
                eng,
                page_id,
                orig_strokes,
                orig_shapes,
                orig_texts,
                orig_images,
            )
        } else {
            SnDirtyResult::default()
        };
        eng.selection = Some(sel);
        res
    })
}

fn commit_selection_snapshot_batch(
    eng: &mut SnEngine,
    page_id: PageId,
    orig_strokes: Vec<Stroke>,
    orig_shapes: Vec<ShapeEntity>,
    orig_texts: Vec<TextEntity>,
    orig_images: Vec<ImageEntity>,
) -> SnDirtyResult {
    let mut cmds: Vec<Command> = Vec::new();
    let mut moved_strokes = Vec::with_capacity(orig_strokes.len());
    let mut moved_shapes = Vec::with_capacity(orig_shapes.len());
    let mut moved_texts = Vec::with_capacity(orig_texts.len());
    let mut moved_images = Vec::with_capacity(orig_images.len());

    if let Ok(page) = eng.doc.page_mut(page_id) {
        for orig in &orig_strokes {
            if let Some(curr) = page.remove_stroke(orig.id) {
                moved_strokes.push(curr);
            }
        }
        for orig in &orig_strokes {
            let _ = page.insert_stroke(orig.clone());
        }
        for orig in &orig_shapes {
            if let Some(curr) = page.get_shape(orig.id).cloned() {
                moved_shapes.push((orig.clone(), curr));
            }
            let _ = page.insert_shape(orig.clone());
        }
        for orig in &orig_texts {
            if let Some(curr) = page.get_text(orig.id).cloned() {
                moved_texts.push((orig.clone(), curr));
            }
            let _ = page.insert_text(orig.clone());
        }
        for orig in &orig_images {
            if let Some(curr) = page.get_image(orig.id).cloned() {
                moved_images.push((orig.clone(), curr));
            }
            let _ = page.insert_image(orig.clone());
        }
    }

    if !orig_strokes.is_empty() {
        cmds.push(Command::ReplaceStrokes {
            page_id,
            removed: orig_strokes,
            added: moved_strokes,
        });
    }
    for (before, after) in moved_shapes {
        cmds.push(Command::UpsertShape {
            page_id,
            before: Some(before),
            after,
        });
    }
    for (before, after) in moved_texts {
        cmds.push(Command::UpsertText {
            page_id,
            before: Some(before),
            after,
        });
    }
    for (before, after) in moved_images {
        cmds.push(Command::UpdateImage {
            page_id,
            before,
            after,
        });
    }

    if cmds.is_empty() {
        return SnDirtyResult::default();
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
}

#[no_mangle]
pub extern "C" fn sn_selection_transform_begin(engine: *mut SnEngine) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(sel) = eng.selection.as_mut() else {
            return false;
        };
        let Some(page) = eng.doc.page(sel.page_id) else {
            return false;
        };
        let orig_strokes: Vec<Stroke> = sel
            .stroke_ids
            .iter()
            .filter_map(|id| page.get_stroke(*id).cloned())
            .collect();
        let orig_shapes: Vec<ShapeEntity> = sel
            .shape_ids
            .iter()
            .filter_map(|id| page.get_shape(*id).cloned())
            .collect();
        let orig_texts: Vec<TextEntity> = sel
            .text_ids
            .iter()
            .filter_map(|id| page.get_text(*id).cloned())
            .collect();
        let orig_images: Vec<ImageEntity> = sel
            .image_ids
            .iter()
            .filter_map(|id| page.get_image(*id).cloned())
            .collect();
        if orig_strokes.is_empty()
            && orig_shapes.is_empty()
            && orig_texts.is_empty()
            && orig_images.is_empty()
        {
            return false;
        }
        sel.transforming = true;
        sel.transform_changed = false;
        sel.drag_originals = orig_strokes;
        sel.drag_orig_shapes = orig_shapes;
        sel.drag_orig_texts = orig_texts;
        sel.drag_orig_images = orig_images;
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_selection_transform_update(
    engine: *mut SnEngine,
    anchor_x: f64,
    anchor_y: f64,
    scale_x: f64,
    scale_y: f64,
    angle_rad: f64,
) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        let Some(mut sel) = eng.selection.take() else {
            return SnDirtyResult::default();
        };
        if !sel.transforming {
            eng.selection = Some(sel);
            return SnDirtyResult::default();
        }
        let sx = if scale_x.is_finite() {
            scale_x.clamp(0.12, 12.0)
        } else {
            1.0
        };
        let sy = if scale_y.is_finite() {
            scale_y.clamp(0.12, 12.0)
        } else {
            1.0
        };
        let ang = if angle_rad.is_finite() {
            angle_rad
        } else {
            0.0
        };
        let ca = ang.cos();
        let sa = ang.sin();
        let uniform_scale = (sx.abs() * sy.abs()).sqrt();
        let xform_pt = |px: f64, py: f64| -> (f64, f64) {
            let dx = (px - anchor_x) * sx;
            let dy = (py - anchor_y) * sy;
            (anchor_x + dx * ca - dy * sa, anchor_y + dx * sa + dy * ca)
        };

        let mut dirty: Option<Rect> = None;
        let mut union_d = |r: Rect| {
            dirty = Some(match dirty {
                Some(prev) => prev.union(r),
                None => r,
            });
        };

        if let Ok(page) = eng.doc.page_mut(sel.page_id) {
            for orig in &sel.drag_originals {
                if let Some(prev) = page.remove_stroke(orig.id) {
                    union_d(prev.bounds);
                }
                let mut st = orig.clone();
                for pt in &mut st.points {
                    let (nx, ny) = xform_pt(pt.pos.x, pt.pos.y);
                    pt.pos.x = nx;
                    pt.pos.y = ny;
                }
                st.style.width = (st.style.width * uniform_scale as f32).clamp(0.4, 48.0);
                st.recompute_bounds();
                union_d(page.insert_stroke(st));
            }
            for orig in &sel.drag_orig_shapes {
                if let Some(prev) = page.get_shape(orig.id) {
                    union_d(prev.bounds());
                }
                let mut sh = orig.clone();
                let c = orig.center();
                let (ncx, ncy) = xform_pt(c.x, c.y);
                sh.width = (orig.width * sx).max(8.0);
                sh.height = (orig.height * sy).max(8.0);
                sh.x = ncx - sh.width * 0.5;
                sh.y = ncy - sh.height * 0.5;
                sh.rotation_rad = orig.rotation_rad + ang;
                sh.stroke_width = (orig.stroke_width * uniform_scale as f32).clamp(0.5, 24.0);
                union_d(page.insert_shape(sh));
            }
            for orig in &sel.drag_orig_texts {
                if let Some(prev) = page.get_text(orig.id) {
                    union_d(prev.bounds());
                }
                let mut tx = orig.clone();
                let c = orig.center();
                let (ncx, ncy) = xform_pt(c.x, c.y);
                tx.width = (orig.width * sx).max(36.0);
                tx.height = (orig.height * sy).max(20.0);
                tx.x = ncx - tx.width * 0.5;
                tx.y = ncy - tx.height * 0.5;
                tx.rotation_rad = orig.rotation_rad + ang;
                tx.font_size = (orig.font_size * uniform_scale as f32).clamp(6.0, 144.0);
                union_d(page.insert_text(tx));
            }
            for orig in &sel.drag_orig_images {
                if let Some(prev) = page.get_image(orig.id) {
                    union_d(prev.bounds());
                }
                let mut img = orig.clone();
                let cx = orig.x + orig.width * 0.5;
                let cy = orig.y + orig.height * 0.5;
                let (ncx, ncy) = xform_pt(cx, cy);
                img.width = (orig.width * sx).max(20.0);
                img.height = (orig.height * sy).max(20.0);
                img.x = ncx - img.width * 0.5;
                img.y = ncy - img.height * 0.5;
                img.rotation_rad = orig.rotation_rad + ang;
                union_d(page.insert_image(img));
            }
        }
        sel.transform_changed = true;
        let page_id = sel.page_id;
        eng.selection = Some(sel);
        if let Some(d) = dirty {
            eng.bump_page_gen(page_id);
            let idx = eng.page_index_of(page_id).map_or(-1, |i| i as i32);
            SnDirtyResult {
                changed: true,
                page_index: idx,
                dirty_rect: d.into(),
            }
        } else {
            SnDirtyResult::default()
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_selection_transform_end(engine: *mut SnEngine) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        let Some(mut sel) = eng.selection.take() else {
            return SnDirtyResult::default();
        };
        if !sel.transforming {
            eng.selection = Some(sel);
            return SnDirtyResult::default();
        }
        sel.transforming = false;
        let changed = sel.transform_changed;
        sel.transform_changed = false;
        let orig_strokes = std::mem::take(&mut sel.drag_originals);
        let orig_shapes = std::mem::take(&mut sel.drag_orig_shapes);
        let orig_texts = std::mem::take(&mut sel.drag_orig_texts);
        let orig_images = std::mem::take(&mut sel.drag_orig_images);
        let page_id = sel.page_id;
        let res = if changed {
            commit_selection_snapshot_batch(
                eng,
                page_id,
                orig_strokes,
                orig_shapes,
                orig_texts,
                orig_images,
            )
        } else {
            SnDirtyResult::default()
        };
        eng.selection = Some(sel);
        res
    })
}

fn resolved_stroke_recolor(orig_style: &swiftnote_core::BrushStyle, col: Color) -> Color {
    let is_hl = matches!(
        orig_style.kind,
        BrushKind::HighlighterRound | BrushKind::HighlighterSquare
    );
    let alpha = if is_hl && col.a == 255 {
        orig_style.color.a
    } else {
        col.a
    };
    Color::rgba(col.r, col.g, col.b, alpha)
}

#[no_mangle]
pub extern "C" fn sn_selection_set_color_ex(
    engine: *mut SnEngine,
    color: SnColor,
    commit_undo: bool,
) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        let Some(sel) = eng.selection.as_ref() else {
            eng.selection_color_snapshot = None;
            return SnDirtyResult::default();
        };
        let page_id = sel.page_id;
        let stroke_ids: Vec<StrokeId> = sel.stroke_ids.iter().copied().collect();
        let shape_ids: Vec<ShapeId> = sel.shape_ids.iter().copied().collect();
        let text_ids: Vec<TextId> = sel.text_ids.iter().copied().collect();
        let col: Color = color.into();

        if !commit_undo {
            // Capture original pre-drag snapshot once so pointer-up commits 1 atomic Undo step!
            if eng
                .selection_color_snapshot
                .as_ref()
                .is_none_or(|s| s.page_id != page_id)
            {
                if let Some(page) = eng.doc.page(page_id) {
                    let strokes = stroke_ids
                        .iter()
                        .filter_map(|&id| page.get_stroke(id).cloned())
                        .collect();
                    let shapes = shape_ids
                        .iter()
                        .filter_map(|&id| page.get_shape(id).cloned())
                        .collect();
                    let texts = text_ids
                        .iter()
                        .filter_map(|&id| page.get_text(id).cloned())
                        .collect();
                    eng.selection_color_snapshot = Some(SelectionColorSnapshot {
                        page_id,
                        strokes,
                        shapes,
                        texts,
                    });
                }
            }
            let Ok(page) = eng.doc.page_mut(page_id) else {
                return SnDirtyResult::default();
            };
            let mut changed = false;
            let mut dirty_bounds: Option<Rect> = None;
            let mut updated_strokes = Vec::with_capacity(stroke_ids.len());
            for &sid in &stroke_ids {
                if let Some(mut st) = page.remove_stroke(sid) {
                    st.style.color = resolved_stroke_recolor(&st.style, col);
                    dirty_bounds = Some(match dirty_bounds {
                        Some(b) => b.union(st.bounds),
                        None => st.bounds,
                    });
                    updated_strokes.push(st);
                    changed = true;
                }
            }
            for st in updated_strokes {
                page.insert_stroke(st);
            }
            for &sh_id in &shape_ids {
                if let Some(mut sh) = page.get_shape(sh_id).cloned() {
                    sh.stroke_color = col;
                    if sh.fill_color.a > 10 {
                        sh.fill_color = Color::rgba(col.r, col.g, col.b, sh.fill_color.a);
                    }
                    let b = sh.bounds();
                    let _ = page.insert_shape(sh);
                    dirty_bounds = Some(match dirty_bounds {
                        Some(acc) => acc.union(b),
                        None => b,
                    });
                    changed = true;
                }
            }
            for &tx_id in &text_ids {
                if let Some(mut tx) = page.get_text(tx_id).cloned() {
                    tx.color = col;
                    let b = tx.bounds();
                    let _ = page.insert_text(tx);
                    dirty_bounds = Some(match dirty_bounds {
                        Some(acc) => acc.union(b),
                        None => b,
                    });
                    changed = true;
                }
            }
            if !changed {
                return SnDirtyResult::default();
            }
            let rect = dirty_bounds
                .unwrap_or_else(|| Rect::from_xywh(0.0, 0.0, page.size.width, page.size.height));
            return eng.dirty_from_region(Some(DirtyRegion { page_id, rect }));
        }

        // Commit path: restore pre-drag snapshot if live-dragging so UndoStack records exact before -> after!
        let snap = eng.selection_color_snapshot.take();
        if let Some(ref s) = snap {
            if s.page_id == page_id {
                if let Ok(page) = eng.doc.page_mut(page_id) {
                    for st in &s.strokes {
                        let _ = page.remove_stroke(st.id);
                        page.insert_stroke(st.clone());
                    }
                    for sh in &s.shapes {
                        let _ = page.insert_shape(sh.clone());
                    }
                    for tx in &s.texts {
                        let _ = page.insert_text(tx.clone());
                    }
                }
            }
        }

        let Some(page) = eng.doc.page(page_id) else {
            return SnDirtyResult::default();
        };
        let mut cmds: Vec<Command> = Vec::new();
        let mut orig_strokes = Vec::new();
        let mut new_strokes = Vec::new();
        for &sid in &stroke_ids {
            if let Some(orig) = page.get_stroke(sid).cloned() {
                let mut st = orig.clone();
                st.style.color = resolved_stroke_recolor(&orig.style, col);
                orig_strokes.push(orig);
                new_strokes.push(st);
            }
        }
        if !new_strokes.is_empty() {
            cmds.push(Command::ReplaceStrokes {
                page_id,
                removed: orig_strokes,
                added: new_strokes,
            });
        }
        for &sh_id in &shape_ids {
            if let Some(before) = page.get_shape(sh_id).cloned() {
                let mut after = before.clone();
                after.stroke_color = col;
                if after.fill_color.a > 10 {
                    after.fill_color = Color::rgba(col.r, col.g, col.b, after.fill_color.a);
                }
                cmds.push(Command::UpsertShape {
                    page_id,
                    before: Some(before),
                    after,
                });
            }
        }
        for &tx_id in &text_ids {
            if let Some(before) = page.get_text(tx_id).cloned() {
                let mut after = before.clone();
                after.color = col;
                cmds.push(Command::UpsertText {
                    page_id,
                    before: Some(before),
                    after,
                });
            }
        }
        if cmds.is_empty() {
            return SnDirtyResult::default();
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
pub extern "C" fn sn_selection_set_color(engine: *mut SnEngine, color: SnColor) -> SnDirtyResult {
    sn_selection_set_color_ex(engine, color, true)
}

#[no_mangle]
pub extern "C" fn sn_selection_adjust_width(engine: *mut SnEngine, delta_px: f32) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        let Some(sel) = eng.selection.as_ref() else {
            return SnDirtyResult::default();
        };
        if !delta_px.is_finite() || delta_px.abs() < 1e-4 {
            return SnDirtyResult::default();
        }
        let page_id = sel.page_id;
        let Some(page) = eng.doc.page(page_id) else {
            return SnDirtyResult::default();
        };
        let mut cmds: Vec<Command> = Vec::new();
        let mut orig_strokes = Vec::new();
        let mut new_strokes = Vec::new();
        for &sid in &sel.stroke_ids {
            if let Some(orig) = page.get_stroke(sid).cloned() {
                let mut st = orig.clone();
                st.style.width = (st.style.width + delta_px).clamp(0.4, 36.0);
                st.recompute_bounds();
                orig_strokes.push(orig);
                new_strokes.push(st);
            }
        }
        if !new_strokes.is_empty() {
            cmds.push(Command::ReplaceStrokes {
                page_id,
                removed: orig_strokes,
                added: new_strokes,
            });
        }
        for &sh_id in &sel.shape_ids {
            if let Some(before) = page.get_shape(sh_id).cloned() {
                let mut after = before.clone();
                after.stroke_width = (after.stroke_width + delta_px).clamp(0.5, 24.0);
                cmds.push(Command::UpsertShape {
                    page_id,
                    before: Some(before),
                    after,
                });
            }
        }
        if cmds.is_empty() {
            return SnDirtyResult::default();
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
pub extern "C" fn sn_selection_delete(engine: *mut SnEngine) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        let Some(sel) = eng.selection.take() else {
            return SnDirtyResult::default();
        };
        eng.selected_image = None;
        let Some(page) = eng.doc.page(sel.page_id) else {
            return SnDirtyResult::default();
        };
        let mut cmds: Vec<Command> = Vec::new();
        let removed_strokes: Vec<Stroke> = sel
            .stroke_ids
            .iter()
            .filter_map(|id| page.get_stroke(*id).cloned())
            .collect();
        if !removed_strokes.is_empty() {
            cmds.push(Command::ReplaceStrokes {
                page_id: sel.page_id,
                removed: removed_strokes,
                added: Vec::new(),
            });
        }
        for sh_id in &sel.shape_ids {
            if let Some(sh) = page.get_shape(*sh_id).cloned() {
                cmds.push(Command::RemoveShape {
                    page_id: sel.page_id,
                    shape: sh,
                });
            }
        }
        for tx_id in &sel.text_ids {
            if let Some(tx) = page.get_text(*tx_id).cloned() {
                cmds.push(Command::RemoveText {
                    page_id: sel.page_id,
                    text: tx,
                });
            }
        }
        for img_id in &sel.image_ids {
            if let Some(img) = page.get_image(*img_id).cloned() {
                cmds.push(Command::RemoveImage {
                    page_id: sel.page_id,
                    image: img,
                });
            }
        }
        if cmds.is_empty() {
            return SnDirtyResult::default();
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
pub extern "C" fn sn_selection_duplicate(
    engine: *mut SnEngine,
    offset_x: f64,
    offset_y: f64,
) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        let Some(sel) = eng.selection.as_mut() else {
            return SnDirtyResult::default();
        };
        let page_id = sel.page_id;
        let (orig_strokes, orig_shapes, orig_texts, orig_images) = match eng.doc.page(page_id) {
            Some(page) => (
                sel.stroke_ids
                    .iter()
                    .filter_map(|id| page.get_stroke(*id).cloned())
                    .collect::<Vec<_>>(),
                sel.shape_ids
                    .iter()
                    .filter_map(|id| page.get_shape(*id).cloned())
                    .collect::<Vec<_>>(),
                sel.text_ids
                    .iter()
                    .filter_map(|id| page.get_text(*id).cloned())
                    .collect::<Vec<_>>(),
                sel.image_ids
                    .iter()
                    .filter_map(|id| page.get_image(*id).cloned())
                    .collect::<Vec<_>>(),
            ),
            None => return SnDirtyResult::default(),
        };
        if orig_strokes.is_empty()
            && orig_shapes.is_empty()
            && orig_texts.is_empty()
            && orig_images.is_empty()
        {
            return SnDirtyResult::default();
        }

        let mut cmds: Vec<Command> = Vec::new();
        let mut new_sids = HashSet::new();
        let mut new_shids = HashSet::new();
        let mut new_txids = HashSet::new();
        let mut new_iids = HashSet::new();

        if let Ok(page) = eng.doc.page_mut(page_id) {
            let mut stroke_clones = Vec::with_capacity(orig_strokes.len());
            for mut s in orig_strokes {
                let nid = page.alloc_stroke_id();
                s.id = nid;
                for pt in &mut s.points {
                    pt.pos.x += offset_x;
                    pt.pos.y += offset_y;
                }
                s.recompute_bounds();
                new_sids.insert(nid);
                stroke_clones.push(s);
            }
            if !stroke_clones.is_empty() {
                cmds.push(Command::ReplaceStrokes {
                    page_id,
                    removed: Vec::new(),
                    added: stroke_clones,
                });
            }
            for mut sh in orig_shapes {
                let nid = page.alloc_shape_id();
                sh.id = nid;
                sh.x += offset_x;
                sh.y += offset_y;
                new_shids.insert(nid);
                cmds.push(Command::UpsertShape {
                    page_id,
                    before: None,
                    after: sh,
                });
            }
            for mut tx in orig_texts {
                let nid = page.alloc_text_id();
                tx.id = nid;
                tx.x += offset_x;
                tx.y += offset_y;
                new_txids.insert(nid);
                cmds.push(Command::UpsertText {
                    page_id,
                    before: None,
                    after: tx,
                });
            }
            for mut img in orig_images {
                let nid = page.alloc_image_id();
                img.id = nid;
                img.x += offset_x;
                img.y += offset_y;
                new_iids.insert(nid);
                cmds.push(Command::AddImage {
                    page_id,
                    image: img,
                });
            }
        }

        sel.stroke_ids = new_sids;
        sel.shape_ids = new_shids;
        sel.text_ids = new_txids;
        sel.image_ids = new_iids;
        sync_selected_image_from_selection(eng);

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
