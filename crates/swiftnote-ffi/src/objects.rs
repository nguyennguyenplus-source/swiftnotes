//! Images (`PictureLayer`), 14 STEM + 3D Shapes (`ShapeLayer`), and UTF-8 Text Boxes (`TextLayer`)
//! C-ABI entrypoints.

#![allow(unsafe_code, clippy::not_unsafe_ptr_arg_deref)]

use std::ffi::c_char;

use swiftnote_core::{
    normalize_clipboard_rgba, Command, ImageEntity, ImageId, ShapeEntity, ShapeId, ShapeKind,
    StrokePattern, TextAlign, TextEntity, TextId,
};
use swiftnote_render::export::{decode_png_rgba, encode_png_rgba};

use crate::engine::{
    ActiveSelection, SelectedImage, ShapeTransformSnapshot, SnEngine, TextTransformSnapshot,
};
use crate::guard::{cstr_to_str, ffi_guard};
use crate::types::{
    sanitized_canvas, SnColor, SnDirtyResult, SnImageView, SnShapeEdge, SnShapeView, SnTextView,
    SN_PATTERN_DASHED, SN_PATTERN_DOTTED, SN_PATTERN_SOLID, SN_TOOL_SELECT,
};

// ---- PictureLayer: Lossless Clipboard Image Paste & Manipulation ----

fn insert_pasted_image(
    eng: &mut SnEngine,
    page_index: usize,
    center_canvas_x: f64,
    center_canvas_y: f64,
    pixel_w: u32,
    pixel_h: u32,
    png_bytes: Vec<u8>,
) -> u64 {
    let Some(page_ref) = eng.doc.pages().get(page_index) else {
        return 0;
    };
    let page_id = page_ref.id;
    let page_w = page_ref.size.width;
    let page_h = page_ref.size.height;
    let Some(page_rect) = eng.doc.page_rect_in_canvas(page_id) else {
        return 0;
    };

    // Natural logical size clamped nicely to 72% of page width
    let max_w = page_w * 0.72;
    let max_h = page_h * 0.72;
    let mut w = f64::from(pixel_w).max(24.0);
    let mut h = f64::from(pixel_h).max(24.0);
    if w > max_w {
        let s = max_w / w;
        w *= s;
        h *= s;
    }
    if h > max_h {
        let s = max_h / h;
        w *= s;
        h *= s;
    }

    let local_cx = (center_canvas_x - page_rect.min_x)
        .clamp(w * 0.5 + 12.0, (page_w - w * 0.5 - 12.0).max(w * 0.5));
    let local_cy = (center_canvas_y - page_rect.min_y)
        .clamp(h * 0.5 + 12.0, (page_h - h * 0.5 - 12.0).max(h * 0.5));

    let Ok(page) = eng.doc.page_mut(page_id) else {
        return 0;
    };
    let image_id = page.alloc_image_id();
    let entity = ImageEntity {
        id: image_id,
        x: (local_cx - w * 0.5).max(8.0),
        y: (local_cy - h * 0.5).max(8.0),
        width: w,
        height: h,
        rotation_rad: 0.0,
        pixel_w,
        pixel_h,
        locked: false,
        crop_left: 0.0,
        crop_top: 0.0,
        crop_right: 1.0,
        crop_bottom: 1.0,
        png_bytes,
    };

    let cmd = Command::AddImage {
        page_id,
        image: entity,
    };
    if eng.undo.apply(&mut eng.doc, cmd).is_ok() {
        eng.bump_page_gen(page_id);
        eng.dirty = true;
        // Automatically switch to Select (S) with pasted image selected for immediate move/resize/crop!
        eng.active_tool = SN_TOOL_SELECT;
        let mut sel = ActiveSelection::new(page_id);
        sel.image_ids.insert(image_id);
        eng.selection = Some(sel);
        eng.selected_image = Some(SelectedImage {
            page_id,
            image_id,
            transform_before: None,
        });
        image_id.0
    } else {
        0
    }
}

#[no_mangle]
pub extern "C" fn sn_image_paste_png(
    engine: *mut SnEngine,
    page_index: usize,
    center_x: f64,
    center_y: f64,
    png_bytes: *const u8,
    png_len: usize,
) -> u64 {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return 0;
        };
        if png_bytes.is_null() || png_len < 16 {
            return 0;
        }
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let raw = unsafe { std::slice::from_raw_parts(png_bytes, png_len) };
        let Ok((w, h, mut rgba)) = decode_png_rgba(raw) else {
            eng.last_error = "invalid clipboard PNG".into();
            return 0;
        };
        let repaired = normalize_clipboard_rgba(&mut rgba);
        let stored_png = if repaired {
            match encode_png_rgba(w, h, &rgba) {
                Ok(b) => b,
                Err(_) => raw.to_vec(),
            }
        } else {
            raw.to_vec()
        };
        insert_pasted_image(eng, page_index, center_x, center_y, w, h, stored_png)
    })
}

#[no_mangle]
pub extern "C" fn sn_image_paste_rgba(
    engine: *mut SnEngine,
    page_index: usize,
    center_x: f64,
    center_y: f64,
    pixel_w: u32,
    pixel_h: u32,
    rgba_bytes: *const u8,
    rgba_len: usize,
) -> u64 {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return 0;
        };
        if rgba_bytes.is_null() || pixel_w == 0 || pixel_h == 0 {
            return 0;
        }
        let expected = (pixel_w as usize)
            .saturating_mul(pixel_h as usize)
            .saturating_mul(4);
        if expected == 0 || rgba_len < expected {
            return 0;
        }
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let mut rgba = unsafe { std::slice::from_raw_parts(rgba_bytes, expected) }.to_vec();
        // Critical Windows CF_DIB fix: repairs all-zero alpha while preserving true RGBA transparency!
        normalize_clipboard_rgba(&mut rgba);
        let Ok(png_bytes) = encode_png_rgba(pixel_w, pixel_h, &rgba) else {
            eng.last_error = "failed to encode clipboard image".into();
            return 0;
        };
        insert_pasted_image(
            eng, page_index, center_x, center_y, pixel_w, pixel_h, png_bytes,
        )
    })
}

#[no_mangle]
pub extern "C" fn sn_page_image_count(engine: *const SnEngine, page_index: usize) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        eng.doc
            .pages()
            .get(page_index)
            .map_or(0, |p| p.images().len())
    })
}

#[no_mangle]
pub extern "C" fn sn_page_get_image(
    engine: *const SnEngine,
    page_index: usize,
    ordinal: usize,
    out_view: *mut SnImageView,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe { out_view.as_mut() })
        else {
            return false;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return false;
        };
        let Some(img) = page.images().get(ordinal) else {
            return false;
        };
        let selected = eng
            .selected_image
            .as_ref()
            .is_some_and(|s| s.page_id == page.id && s.image_id == img.id)
            || eng
                .selection
                .as_ref()
                .is_some_and(|s| s.page_id == page.id && s.image_ids.contains(&img.id));
        *out = SnImageView {
            id: img.id.0,
            x: img.x,
            y: img.y,
            width: img.width,
            height: img.height,
            rotation_rad: img.rotation_rad,
            pixel_w: img.pixel_w,
            pixel_h: img.pixel_h,
            crop_left: img.crop_left,
            crop_top: img.crop_top,
            crop_right: img.crop_right,
            crop_bottom: img.crop_bottom,
            selected,
        };
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_page_decode_image_rgba(
    engine: *const SnEngine,
    page_index: usize,
    image_id: u64,
    out_w: *mut u32,
    out_h: *mut u32,
    out_rgba: *mut u8,
    out_cap: usize,
) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return 0;
        };
        let Some(img) = page.get_image(ImageId(image_id)) else {
            return 0;
        };
        // Fast metadata-only query: avoid decoding the entire PNG twice when caller asks for size!
        if out_rgba.is_null() && img.pixel_w > 0 && img.pixel_h > 0 {
            if let Some(expected) = (img.pixel_w as usize)
                .checked_mul(img.pixel_h as usize)
                .and_then(|v| v.checked_mul(4))
            {
                // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
                if let Some(ow) = unsafe { out_w.as_mut() } {
                    *ow = img.pixel_w;
                }
                // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
                if let Some(oh) = unsafe { out_h.as_mut() } {
                    *oh = img.pixel_h;
                }
                return expected;
            }
        }
        let Ok((w, h, rgba)) = decode_png_rgba(&img.png_bytes) else {
            return 0;
        };
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        if let Some(ow) = unsafe { out_w.as_mut() } {
            *ow = w;
        }
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        if let Some(oh) = unsafe { out_h.as_mut() } {
            *oh = h;
        }
        if !out_rgba.is_null() && out_cap >= rgba.len() {
            // SAFETY: Caller provides a valid buffer of at least `out_cap` bytes.
            unsafe {
                std::ptr::copy_nonoverlapping(rgba.as_ptr(), out_rgba, rgba.len());
            }
        }
        rgba.len()
    })
}

#[no_mangle]
pub extern "C" fn sn_image_hit_test(
    engine: *const SnEngine,
    canvas_x: f64,
    canvas_y: f64,
    out_page_index: *mut i32,
    out_image_id: *mut u64,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return false;
        };
        let Some((pid, ppos)) = eng.doc.canvas_to_page(sanitized_canvas(canvas_x, canvas_y)) else {
            return false;
        };
        let Some(pidx) = eng.page_index_of(pid) else {
            return false;
        };
        let page = &eng.doc.pages()[pidx];
        for img in page.images().iter().rev() {
            if img.locked {
                continue;
            }
            if ppos.x >= img.x
                && ppos.x <= img.x + img.width
                && ppos.y >= img.y
                && ppos.y <= img.y + img.height
            {
                // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
                if let Some(op) = unsafe { out_page_index.as_mut() } {
                    *op = pidx as i32;
                }
                // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
                if let Some(oi) = unsafe { out_image_id.as_mut() } {
                    *oi = img.id.0;
                }
                return true;
            }
        }
        false
    })
}

#[no_mangle]
pub extern "C" fn sn_image_select(engine: *mut SnEngine, page_index: usize, image_id: u64) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return false;
        };
        if page.get_image(ImageId(image_id)).is_none() {
            return false;
        }
        let mut sel = ActiveSelection::new(page.id);
        sel.image_ids.insert(ImageId(image_id));
        eng.selection = Some(sel);
        eng.selected_image = Some(SelectedImage {
            page_id: page.id,
            image_id: ImageId(image_id),
            transform_before: None,
        });
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_image_get_selected(
    engine: *const SnEngine,
    out_page_index: *mut i32,
    out_view: *mut SnImageView,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe { out_view.as_mut() })
        else {
            return false;
        };
        let Some(sel) = eng.selected_image.as_ref() else {
            return false;
        };
        let Some(pidx) = eng.page_index_of(sel.page_id) else {
            return false;
        };
        let Some(img) = eng.doc.pages()[pidx].get_image(sel.image_id) else {
            return false;
        };
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        if let Some(op) = unsafe { out_page_index.as_mut() } {
            *op = pidx as i32;
        }
        *out = SnImageView {
            id: img.id.0,
            x: img.x,
            y: img.y,
            width: img.width,
            height: img.height,
            rotation_rad: img.rotation_rad,
            pixel_w: img.pixel_w,
            pixel_h: img.pixel_h,
            crop_left: img.crop_left,
            crop_top: img.crop_top,
            crop_right: img.crop_right,
            crop_bottom: img.crop_bottom,
            selected: true,
        };
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_image_clear_selection(engine: *mut SnEngine) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        if let Some(eng) = unsafe { engine.as_mut() } {
            eng.selected_image = None;
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_image_transform_begin(engine: *mut SnEngine) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(sel) = eng.selected_image.as_mut() else {
            return false;
        };
        let Some(img) = eng
            .doc
            .page(sel.page_id)
            .and_then(|p| p.get_image(sel.image_id))
        else {
            return false;
        };
        sel.transform_before = Some(img.clone());
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_image_transform_update(
    engine: *mut SnEngine,
    x: f64,
    y: f64,
    width: f64,
    height: f64,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(sel) = eng.selected_image.as_ref() else {
            return false;
        };
        let page_id = sel.page_id;
        let image_id = sel.image_id;
        let Ok(page) = eng.doc.page_mut(page_id) else {
            return false;
        };
        let Some(mut img) = page.get_image(image_id).cloned() else {
            return false;
        };
        if x.is_finite() {
            img.x = x;
        }
        if y.is_finite() {
            img.y = y;
        }
        if width.is_finite() {
            img.width = width.clamp(24.0, page.size.width * 2.0);
        }
        if height.is_finite() {
            img.height = height.clamp(24.0, page.size.height * 2.0);
        }
        let _ = page.insert_image(img);
        eng.bump_page_gen(page_id);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_image_transform_end(engine: *mut SnEngine) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        let Some(mut sel) = eng.selected_image.take() else {
            return SnDirtyResult::default();
        };
        let Some(before) = sel.transform_before.take() else {
            eng.selected_image = Some(sel);
            return SnDirtyResult::default();
        };
        let page_id = sel.page_id;
        let after = eng
            .doc
            .page(page_id)
            .and_then(|p| p.get_image(sel.image_id).cloned());
        eng.selected_image = Some(sel);
        let Some(after) = after else {
            return SnDirtyResult::default();
        };
        if (before.x - after.x).abs() < 1e-3
            && (before.y - after.y).abs() < 1e-3
            && (before.width - after.width).abs() < 1e-3
            && (before.height - after.height).abs() < 1e-3
            && (before.rotation_rad - after.rotation_rad).abs() < 1e-4
            && (before.crop_left - after.crop_left).abs() < 1e-4
            && (before.crop_top - after.crop_top).abs() < 1e-4
            && (before.crop_right - after.crop_right).abs() < 1e-4
            && (before.crop_bottom - after.crop_bottom).abs() < 1e-4
        {
            return SnDirtyResult::default();
        }
        let cmd = Command::UpdateImage {
            page_id,
            before,
            after,
        };
        match eng.undo.apply(&mut eng.doc, cmd) {
            Ok(reg) => eng.dirty_from_region(reg),
            Err(_) => SnDirtyResult::default(),
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_image_set_crop(
    engine: *mut SnEngine,
    crop_left: f32,
    crop_top: f32,
    crop_right: f32,
    crop_bottom: f32,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(sel) = eng.selected_image.as_ref() else {
            return false;
        };
        let page_id = sel.page_id;
        let image_id = sel.image_id;
        let Ok(page) = eng.doc.page_mut(page_id) else {
            return false;
        };
        let Some(mut img) = page.get_image(image_id).cloned() else {
            return false;
        };
        img.set_crop(crop_left, crop_top, crop_right, crop_bottom);
        let _ = page.insert_image(img);
        eng.bump_page_gen(page_id);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_image_set_rotation(engine: *mut SnEngine, rotation_rad: f64) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(sel) = eng.selected_image.as_ref() else {
            return false;
        };
        let page_id = sel.page_id;
        let image_id = sel.image_id;
        let Ok(page) = eng.doc.page_mut(page_id) else {
            return false;
        };
        let Some(mut img) = page.get_image(image_id).cloned() else {
            return false;
        };
        if rotation_rad.is_finite() {
            img.rotation_rad = rotation_rad;
        }
        let _ = page.insert_image(img);
        eng.bump_page_gen(page_id);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_image_delete_selected(engine: *mut SnEngine) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        let Some(sel) = eng.selected_image.take() else {
            return SnDirtyResult::default();
        };
        let Some(img) = eng
            .doc
            .page(sel.page_id)
            .and_then(|p| p.get_image(sel.image_id).cloned())
        else {
            return SnDirtyResult::default();
        };
        let cmd = Command::RemoveImage {
            page_id: sel.page_id,
            image: img,
        };
        match eng.undo.apply(&mut eng.doc, cmd) {
            Ok(reg) => eng.dirty_from_region(reg),
            Err(_) => SnDirtyResult::default(),
        }
    })
}

// ---- ShapeLayer (14 STEM + 3D Shapes) & TextLayer (DirectWrite UTF-8) C-ABI ----

fn shape_to_view(sh: &ShapeEntity, selected: bool) -> SnShapeView {
    let pattern = match sh.pattern {
        StrokePattern::Dashed => SN_PATTERN_DASHED,
        StrokePattern::Dotted => SN_PATTERN_DOTTED,
        StrokePattern::Solid => SN_PATTERN_SOLID,
    };
    SnShapeView {
        id: sh.id.0,
        kind: sh.kind as u32,
        x: sh.x,
        y: sh.y,
        width: sh.width,
        height: sh.height,
        rotation_rad: sh.rotation_rad,
        corner_radius: sh.corner_radius,
        stroke_color: sh.stroke_color.into(),
        fill_color: sh.fill_color.into(),
        stroke_width: sh.stroke_width,
        opacity: sh.opacity,
        pattern,
        param_x: sh.param_x,
        param_y: sh.param_y,
        selected,
    }
}

fn text_to_view(tx: &TextEntity, selected: bool) -> SnTextView {
    SnTextView {
        id: tx.id.0,
        x: tx.x,
        y: tx.y,
        width: tx.width,
        height: tx.height,
        rotation_rad: tx.rotation_rad,
        font_size: tx.font_size,
        color: tx.color.into(),
        bold: tx.bold,
        italic: tx.italic,
        underline: tx.underline,
        align: tx.align as u32,
        bullet_list: tx.bullet_list,
        selected,
    }
}

#[no_mangle]
pub extern "C" fn sn_page_shape_count(engine: *const SnEngine, page_index: usize) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        unsafe { engine.as_ref() }
            .and_then(|e| e.doc.pages().get(page_index))
            .map_or(0, |p| p.shapes().len())
    })
}

#[no_mangle]
pub extern "C" fn sn_page_get_shape(
    engine: *const SnEngine,
    page_index: usize,
    ordinal: usize,
    out_view: *mut SnShapeView,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe { out_view.as_mut() })
        else {
            return false;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return false;
        };
        let Some(sh) = page.shapes().get(ordinal) else {
            return false;
        };
        let selected = eng
            .selection
            .as_ref()
            .is_some_and(|s| s.page_id == page.id && s.shape_ids.contains(&sh.id));
        *out = shape_to_view(sh, selected);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_page_get_shape_by_id(
    engine: *const SnEngine,
    page_index: usize,
    shape_id: u64,
    out_view: *mut SnShapeView,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe { out_view.as_mut() })
        else {
            return false;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return false;
        };
        let Some(sh) = page.get_shape(ShapeId(shape_id)) else {
            return false;
        };
        let selected = eng
            .selection
            .as_ref()
            .is_some_and(|s| s.page_id == page.id && s.shape_ids.contains(&sh.id));
        *out = shape_to_view(sh, selected);
        true
    })
}

/// Computes local-space edges `(0..width, 0..height)` with `dashed` flag for any `ShapeKind`
/// (including `Cube3D` and `Pyramid3D` hidden edges!) so GPU renderer never duplicates geometry math.
#[no_mangle]
pub extern "C" fn sn_shape_compute_local_edges(
    kind: u32,
    width: f64,
    height: f64,
    corner_radius: f64,
    param_x: f32,
    param_y: f32,
    out_edges: *mut SnShapeEdge,
    max_edges: usize,
) -> usize {
    ffi_guard(|| {
        let mut sh = ShapeEntity::new(
            ShapeId(0),
            ShapeKind::from_u32(kind),
            0.0,
            0.0,
            width.max(2.0),
            height.max(2.0),
        );
        sh.corner_radius = corner_radius.max(0.0);
        if param_x.is_finite() {
            sh.param_x = param_x;
        }
        if param_y.is_finite() {
            sh.param_y = param_y;
        }
        let edges = sh.local_edges();
        if !out_edges.is_null() && max_edges > 0 {
            let n = edges.len().min(max_edges);
            for (i, e) in edges.iter().take(n).enumerate() {
                // SAFETY: Caller provides writable buffer of at least `max_edges` items.
                unsafe {
                    *out_edges.add(i) = SnShapeEdge {
                        ax: e.a.x as f32,
                        ay: e.a.y as f32,
                        bx: e.b.x as f32,
                        by: e.b.y as f32,
                        dashed: e.dashed,
                    };
                }
            }
        }
        edges.len()
    })
}

#[no_mangle]
pub extern "C" fn sn_shape_create(
    engine: *mut SnEngine,
    page_index: usize,
    view: SnShapeView,
    select_after: bool,
) -> u64 {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return 0;
        };
        let Some(page_id) = eng.doc.pages().get(page_index).map(|p| p.id) else {
            return 0;
        };
        let Ok(page) = eng.doc.page_mut(page_id) else {
            return 0;
        };
        let id = page.alloc_shape_id();
        let mut sh = ShapeEntity::new(
            id,
            ShapeKind::from_u32(view.kind),
            if view.x.is_finite() { view.x } else { 0.0 },
            if view.y.is_finite() { view.y } else { 0.0 },
            if view.width.is_finite() {
                view.width.max(4.0)
            } else {
                80.0
            },
            if view.height.is_finite() {
                view.height.max(4.0)
            } else {
                80.0
            },
        );
        if view.rotation_rad.is_finite() {
            sh.rotation_rad = view.rotation_rad;
        }
        if view.corner_radius.is_finite() {
            sh.corner_radius = view.corner_radius.max(0.0);
        }
        sh.stroke_color = view.stroke_color.into();
        sh.fill_color = view.fill_color.into();
        sh.stroke_width = if view.stroke_width.is_finite() {
            view.stroke_width.clamp(0.4, 32.0)
        } else {
            2.0
        };
        sh.opacity = if view.opacity.is_finite() {
            view.opacity.clamp(0.05, 1.0)
        } else {
            1.0
        };
        sh.pattern = match view.pattern {
            SN_PATTERN_DASHED => StrokePattern::Dashed,
            SN_PATTERN_DOTTED => StrokePattern::Dotted,
            _ => StrokePattern::Solid,
        };
        if view.param_x.is_finite() && (view.param_x != 0.0 || view.param_y != 0.0) {
            sh.param_x = view.param_x;
            sh.param_y = view.param_y;
        }
        let cmd = Command::UpsertShape {
            page_id,
            before: None,
            after: sh,
        };
        if eng.undo.apply(&mut eng.doc, cmd).is_ok() {
            eng.bump_page_gen(page_id);
            eng.dirty = true;
            if select_after {
                let mut sel = ActiveSelection::new(page_id);
                sel.shape_ids.insert(id);
                eng.selection = Some(sel);
                eng.selected_image = None;
            }
            id.0
        } else {
            0
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_shape_transform_begin(
    engine: *mut SnEngine,
    page_index: usize,
    shape_id: u64,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return false;
        };
        let Some(sh) = page.get_shape(ShapeId(shape_id)).cloned() else {
            return false;
        };
        eng.shape_transform = Some(ShapeTransformSnapshot {
            page_id: page.id,
            shape_id: ShapeId(shape_id),
            before: sh,
        });
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_shape_update_live(
    engine: *mut SnEngine,
    page_index: usize,
    view: SnShapeView,
    commit_undo: bool,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(page_id) = eng.doc.pages().get(page_index).map(|p| p.id) else {
            return false;
        };
        let sid = ShapeId(view.id);
        let Some(before) = eng
            .doc
            .page(page_id)
            .and_then(|p| p.get_shape(sid).cloned())
        else {
            return false;
        };
        let mut after = before.clone();
        if view.x.is_finite() {
            after.x = view.x;
        }
        if view.y.is_finite() {
            after.y = view.y;
        }
        if view.width.is_finite() {
            after.width = view.width.clamp(4.0, 4000.0);
        }
        if view.height.is_finite() {
            after.height = view.height.clamp(4.0, 4000.0);
        }
        if view.rotation_rad.is_finite() {
            after.rotation_rad = view.rotation_rad;
        }
        if view.corner_radius.is_finite() {
            after.corner_radius = view
                .corner_radius
                .clamp(0.0, after.width.min(after.height) * 0.5);
        }
        after.stroke_color = view.stroke_color.into();
        after.fill_color = view.fill_color.into();
        if view.stroke_width.is_finite() {
            after.stroke_width = view.stroke_width.clamp(0.4, 32.0);
        }
        if view.opacity.is_finite() {
            after.opacity = view.opacity.clamp(0.05, 1.0);
        }
        after.pattern = match view.pattern {
            SN_PATTERN_DASHED => StrokePattern::Dashed,
            SN_PATTERN_DOTTED => StrokePattern::Dotted,
            _ => StrokePattern::Solid,
        };
        if view.param_x.is_finite() {
            after.param_x = view.param_x;
        }
        if view.param_y.is_finite() {
            after.param_y = view.param_y;
        }

        if commit_undo {
            if before == after {
                return true;
            }
            let cmd = Command::UpsertShape {
                page_id,
                before: Some(before),
                after,
            };
            if eng.undo.apply(&mut eng.doc, cmd).is_ok() {
                eng.bump_page_gen(page_id);
                eng.dirty = true;
                return true;
            }
            false
        } else if let Ok(page) = eng.doc.page_mut(page_id) {
            let _ = page.insert_shape(after);
            eng.bump_page_gen(page_id);
            true
        } else {
            false
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_shape_transform_end(engine: *mut SnEngine) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        let Some(snap) = eng.shape_transform.take() else {
            return SnDirtyResult::default();
        };
        let Some(after) = eng
            .doc
            .page(snap.page_id)
            .and_then(|p| p.get_shape(snap.shape_id).cloned())
        else {
            return SnDirtyResult::default();
        };
        if snap.before == after {
            return SnDirtyResult::default();
        }
        if let Ok(page) = eng.doc.page_mut(snap.page_id) {
            let _ = page.insert_shape(snap.before.clone());
        }
        let cmd = Command::UpsertShape {
            page_id: snap.page_id,
            before: Some(snap.before),
            after,
        };
        match eng.undo.apply(&mut eng.doc, cmd) {
            Ok(reg) => eng.dirty_from_region(reg),
            Err(_) => SnDirtyResult::default(),
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_page_text_count(engine: *const SnEngine, page_index: usize) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        unsafe { engine.as_ref() }
            .and_then(|e| e.doc.pages().get(page_index))
            .map_or(0, |p| p.texts().len())
    })
}

#[no_mangle]
pub extern "C" fn sn_page_get_text(
    engine: *const SnEngine,
    page_index: usize,
    ordinal: usize,
    out_view: *mut SnTextView,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe { out_view.as_mut() })
        else {
            return false;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return false;
        };
        let Some(tx) = page.texts().get(ordinal) else {
            return false;
        };
        let selected = eng
            .selection
            .as_ref()
            .is_some_and(|s| s.page_id == page.id && s.text_ids.contains(&tx.id));
        *out = text_to_view(tx, selected);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_page_get_text_by_id(
    engine: *const SnEngine,
    page_index: usize,
    text_id: u64,
    out_view: *mut SnTextView,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe { out_view.as_mut() })
        else {
            return false;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return false;
        };
        let Some(tx) = page.get_text(TextId(text_id)) else {
            return false;
        };
        let selected = eng
            .selection
            .as_ref()
            .is_some_and(|s| s.page_id == page.id && s.text_ids.contains(&tx.id));
        *out = text_to_view(tx, selected);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_page_get_text_content(
    engine: *const SnEngine,
    page_index: usize,
    text_id: u64,
    out_buf: *mut c_char,
    buf_cap: usize,
) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        let Some(tx) = eng
            .doc
            .pages()
            .get(page_index)
            .and_then(|p| p.get_text(TextId(text_id)))
        else {
            return 0;
        };
        SnEngine::copy_str_to_c(&tx.text, out_buf, buf_cap)
    })
}

#[no_mangle]
pub extern "C" fn sn_page_get_text_font(
    engine: *const SnEngine,
    page_index: usize,
    text_id: u64,
    out_buf: *mut c_char,
    buf_cap: usize,
) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        let Some(tx) = eng
            .doc
            .pages()
            .get(page_index)
            .and_then(|p| p.get_text(TextId(text_id)))
        else {
            return 0;
        };
        SnEngine::copy_str_to_c(&tx.font_family, out_buf, buf_cap)
    })
}

#[no_mangle]
pub extern "C" fn sn_text_create(
    engine: *mut SnEngine,
    page_index: usize,
    x: f64,
    y: f64,
    width: f64,
    height: f64,
    color: SnColor,
    font_family_utf8: *const c_char,
    font_size: f32,
) -> u64 {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return 0;
        };
        let Some(page_id) = eng.doc.pages().get(page_index).map(|p| p.id) else {
            return 0;
        };
        let Ok(page) = eng.doc.page_mut(page_id) else {
            return 0;
        };
        let id = page.alloc_text_id();
        let mut tx = TextEntity::new(
            id,
            if x.is_finite() { x } else { 20.0 },
            if y.is_finite() { y } else { 20.0 },
            if width.is_finite() { width } else { 220.0 },
            if height.is_finite() { height } else { 36.0 },
            color.into(),
        );
        if let Some(ff) = cstr_to_str(font_family_utf8) {
            if !ff.trim().is_empty() {
                tx.font_family = ff.trim().to_string();
            }
        }
        if font_size.is_finite() {
            tx.font_size = font_size.clamp(8.0, 96.0);
        }
        let cmd = Command::UpsertText {
            page_id,
            before: None,
            after: tx,
        };
        if eng.undo.apply(&mut eng.doc, cmd).is_ok() {
            eng.bump_page_gen(page_id);
            eng.dirty = true;
            let mut sel = ActiveSelection::new(page_id);
            sel.text_ids.insert(id);
            eng.selection = Some(sel);
            eng.selected_image = None;
            id.0
        } else {
            0
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_text_set_content(
    engine: *mut SnEngine,
    page_index: usize,
    text_id: u64,
    text_utf8: *const c_char,
    min_height: f64,
    commit_undo: bool,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(page_id) = eng.doc.pages().get(page_index).map(|p| p.id) else {
            return false;
        };
        let Some(new_str) = cstr_to_str(text_utf8) else {
            return false;
        };
        let tid = TextId(text_id);
        let Some(before) = eng.doc.page(page_id).and_then(|p| p.get_text(tid).cloned()) else {
            return false;
        };
        let mut after = before.clone();
        after.text = new_str.to_string();
        if min_height.is_finite() && min_height > after.height {
            after.height = min_height.clamp(28.0, 2400.0);
        }
        if commit_undo {
            if before == after {
                return true;
            }
            let cmd = Command::UpsertText {
                page_id,
                before: Some(before),
                after,
            };
            if eng.undo.apply(&mut eng.doc, cmd).is_ok() {
                eng.bump_page_gen(page_id);
                eng.dirty = true;
                return true;
            }
            false
        } else if let Ok(page) = eng.doc.page_mut(page_id) {
            let _ = page.insert_text(after);
            eng.bump_page_gen(page_id);
            eng.dirty = true;
            true
        } else {
            false
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_text_update_style(
    engine: *mut SnEngine,
    page_index: usize,
    view: SnTextView,
    font_family_utf8: *const c_char,
    commit_undo: bool,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(page_id) = eng.doc.pages().get(page_index).map(|p| p.id) else {
            return false;
        };
        let tid = TextId(view.id);
        let Some(before) = eng.doc.page(page_id).and_then(|p| p.get_text(tid).cloned()) else {
            return false;
        };
        let mut after = before.clone();
        if view.x.is_finite() {
            after.x = view.x;
        }
        if view.y.is_finite() {
            after.y = view.y;
        }
        if view.width.is_finite() {
            after.width = view.width.clamp(48.0, 3000.0);
        }
        if view.height.is_finite() {
            after.height = view.height.clamp(24.0, 3000.0);
        }
        if view.rotation_rad.is_finite() {
            after.rotation_rad = view.rotation_rad;
        }
        if view.font_size.is_finite() {
            after.font_size = view.font_size.clamp(8.0, 96.0);
        }
        after.color = view.color.into();
        after.bold = view.bold;
        after.italic = view.italic;
        after.underline = view.underline;
        after.align = TextAlign::from_u32(view.align);
        after.bullet_list = view.bullet_list;
        if let Some(ff) = cstr_to_str(font_family_utf8) {
            if !ff.trim().is_empty() {
                after.font_family = ff.trim().to_string();
            }
        }
        if commit_undo {
            if before == after {
                return true;
            }
            let cmd = Command::UpsertText {
                page_id,
                before: Some(before),
                after,
            };
            if eng.undo.apply(&mut eng.doc, cmd).is_ok() {
                eng.bump_page_gen(page_id);
                eng.dirty = true;
                return true;
            }
            false
        } else if let Ok(page) = eng.doc.page_mut(page_id) {
            let _ = page.insert_text(after);
            eng.bump_page_gen(page_id);
            true
        } else {
            false
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_text_transform_begin(
    engine: *mut SnEngine,
    page_index: usize,
    text_id: u64,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return false;
        };
        let Some(tx) = page.get_text(TextId(text_id)).cloned() else {
            return false;
        };
        eng.text_transform = Some(TextTransformSnapshot {
            page_id: page.id,
            text_id: TextId(text_id),
            before: tx,
        });
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_text_transform_end(engine: *mut SnEngine) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        let Some(snap) = eng.text_transform.take() else {
            return SnDirtyResult::default();
        };
        let Some(after) = eng
            .doc
            .page(snap.page_id)
            .and_then(|p| p.get_text(snap.text_id).cloned())
        else {
            return SnDirtyResult::default();
        };
        if snap.before == after {
            return SnDirtyResult::default();
        }
        if let Ok(page) = eng.doc.page_mut(snap.page_id) {
            let _ = page.insert_text(snap.before.clone());
        }
        let cmd = Command::UpsertText {
            page_id: snap.page_id,
            before: Some(snap.before),
            after,
        };
        match eng.undo.apply(&mut eng.doc, cmd) {
            Ok(reg) => eng.dirty_from_region(reg),
            Err(_) => SnDirtyResult::default(),
        }
    })
}
