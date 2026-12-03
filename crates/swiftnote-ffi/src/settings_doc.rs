//! Settings, view/blackboard, document/page management, and active tool C-ABI entrypoints.

#![allow(unsafe_code, clippy::not_unsafe_ptr_arg_deref)]

use std::ffi::c_char;
use std::path::Path;

use swiftnote_core::{
    AppLanguage, AppSettings, Color, Command, Document, PageId, Stroke, ToolbarLayout, UiThemeMode,
    UndoStack, MAX_CUSTOM_COLORS, MAX_PEN_SLOTS, MAX_RECENT_FILES,
};

use crate::engine::{FfiInkMode, SnEngine};
use crate::guard::{cstr_to_str, ffi_guard};
use crate::types::{
    decode_eraser_mode, decode_paper_template, decode_stabilizer, encode_eraser_mode,
    encode_paper_template, encode_stabilizer, sanitized_canvas, SnBrushStyle, SnColor,
    SnDirtyResult, SnPageInfo, SnShortcuts, SnToolState, SnUiPrefs, SN_INK_MODE_FREEHAND,
    SN_INK_MODE_INK_TO_SHAPE, SN_INK_MODE_STRAIGHT_LINE, SN_LANG_EN, SN_LANG_VI,
    SN_LAYOUT_FLOATING_PILL, SN_LAYOUT_PURE_TOP_BAR, SN_THEME_DARK, SN_THEME_LIGHT,
    SN_THEME_SYSTEM, SN_TOOL_ERASER, SN_TOOL_LASER, SN_TOOL_LASSO, SN_TOOL_PEN, SN_TOOL_SELECT,
    SN_TOOL_SHAPE, SN_TOOL_SPACER, SN_TOOL_TEXT,
};

#[no_mangle]
pub extern "C" fn sn_settings_load(engine: *mut SnEngine, path_utf8: *const c_char) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(path_str) = cstr_to_str(path_utf8) else {
            return false;
        };
        let path = Path::new(path_str);
        if !path.exists() {
            return false;
        }
        let loaded = AppSettings::load_or_default(path);
        eng.apply_settings(loaded);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_settings_save(engine: *const SnEngine, path_utf8: *const c_char) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return false;
        };
        let Some(path_str) = cstr_to_str(path_utf8) else {
            return false;
        };
        eng.export_settings()
            .save_atomic(Path::new(path_str))
            .is_ok()
    })
}

#[no_mangle]
pub extern "C" fn sn_settings_get_shortcuts(
    engine: *const SnEngine,
    out_shortcuts: *mut SnShortcuts,
) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe {
            out_shortcuts.as_mut()
        }) else {
            return;
        };
        *out = eng.shortcuts.clone().into();
    })
}

#[no_mangle]
pub extern "C" fn sn_settings_set_shortcuts(engine: *mut SnEngine, shortcuts: SnShortcuts) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.shortcuts = shortcuts.into();
    })
}

#[no_mangle]
pub extern "C" fn sn_settings_set_hold_to_shape(
    engine: *mut SnEngine,
    enabled: bool,
    dwell_ms: u32,
) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.hold_to_shape_enabled = enabled;
        eng.hold_to_shape_ms = dwell_ms.clamp(180, 1200);
    })
}

#[no_mangle]
pub extern "C" fn sn_settings_set_palm_rejection(engine: *mut SnEngine, pen_only: bool) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.pen_only_palm_rejection = pen_only;
    })
}

#[no_mangle]
pub extern "C" fn sn_settings_set_ui_theme(engine: *mut SnEngine, theme_mode: u32) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.ui_theme = match theme_mode {
            SN_THEME_LIGHT => UiThemeMode::Light,
            SN_THEME_DARK => UiThemeMode::Dark,
            _ => UiThemeMode::System,
        };
    })
}

#[no_mangle]
pub extern "C" fn sn_settings_set_toolbar_layout(engine: *mut SnEngine, layout: u32) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.toolbar_layout = match layout {
            SN_LAYOUT_PURE_TOP_BAR => ToolbarLayout::PureTopBar,
            _ => ToolbarLayout::FloatingPill,
        };
    })
}

#[no_mangle]
pub extern "C" fn sn_settings_set_language(engine: *mut SnEngine, language: u32) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.language = match language {
            SN_LANG_VI => AppLanguage::Vietnamese,
            _ => AppLanguage::English,
        };
    })
}

#[no_mangle]
pub extern "C" fn sn_settings_set_auto_save(engine: *mut SnEngine, enabled: bool) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.auto_save_enabled = enabled;
    })
}

#[no_mangle]
pub extern "C" fn sn_ui_prefs_get(engine: *const SnEngine, out_prefs: *mut SnUiPrefs) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes valid aligned pointers (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe { out_prefs.as_mut() })
        else {
            return;
        };
        *out = SnUiPrefs {
            high_contrast: eng.high_contrast,
            reduced_motion: eng.reduced_motion,
            ui_scale: eng.ui_scale,
            linux_renderer_pref: eng.linux_renderer_pref,
        };
    })
}

#[no_mangle]
pub extern "C" fn sn_ui_prefs_set(engine: *mut SnEngine, prefs: SnUiPrefs) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.high_contrast = prefs.high_contrast;
        eng.reduced_motion = prefs.reduced_motion;
        eng.ui_scale = if prefs.ui_scale.is_finite() {
            prefs.ui_scale.clamp(1.0, 1.25)
        } else {
            1.0
        };
        eng.linux_renderer_pref = if prefs.linux_renderer_pref <= 2 {
            prefs.linux_renderer_pref
        } else {
            0
        };
    })
}

/// Copies all user-level settings/preferences (tools, theme, shortcuts, accessibility, vault)
/// from `src` to `dst` without touching `dst`'s open document, undo history, or dirty state.
#[no_mangle]
pub extern "C" fn sn_settings_copy_from(dst: *mut SnEngine, src: *const SnEngine) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes distinct valid aligned pointers (or null / same, checked).
        if dst.is_null() || src.is_null() || std::ptr::eq(dst as *const SnEngine, src) {
            return false;
        }
        let (Some(dst_eng), Some(src_eng)) = (unsafe { dst.as_mut() }, unsafe { src.as_ref() })
        else {
            return false;
        };
        let exported = src_eng.export_settings();
        dst_eng.apply_settings(exported);
        dst_eng.active_tool = src_eng.active_tool;
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_settings_add_recent_file(engine: *mut SnEngine, path_utf8: *const c_char) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        let Some(path) = cstr_to_str(path_utf8) else {
            return;
        };
        if path.trim().is_empty() {
            return;
        }
        eng.recent_files.retain(|p| p != path);
        eng.recent_files.insert(0, path.to_string());
        eng.recent_files.truncate(MAX_RECENT_FILES);
    })
}

#[no_mangle]
pub extern "C" fn sn_settings_recent_file_count(engine: *const SnEngine) -> usize {
    // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
    ffi_guard(|| unsafe { engine.as_ref() }.map_or(0, |e| e.recent_files.len()))
}

#[no_mangle]
pub extern "C" fn sn_settings_get_recent_file(
    engine: *const SnEngine,
    index: usize,
    out_buf: *mut c_char,
    buf_cap: usize,
) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        let Some(path) = eng.recent_files.get(index) else {
            return 0;
        };
        SnEngine::copy_str_to_c(path, out_buf, buf_cap)
    })
}

#[no_mangle]
pub extern "C" fn sn_settings_custom_color_count(engine: *const SnEngine) -> usize {
    // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
    ffi_guard(|| unsafe { engine.as_ref() }.map_or(0, |e| e.custom_colors.len()))
}

#[no_mangle]
pub extern "C" fn sn_settings_get_custom_color(
    engine: *const SnEngine,
    index: usize,
    out_color: *mut SnColor,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe { out_color.as_mut() })
        else {
            return false;
        };
        let Some(&color) = eng.custom_colors.get(index) else {
            return false;
        };
        *out = color.into();
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_settings_add_custom_color(engine: *mut SnEngine, color: SnColor) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let c = Color::from(color);
        eng.custom_colors.retain(|existing| *existing != c);
        eng.custom_colors.insert(0, c);
        eng.custom_colors.truncate(MAX_CUSTOM_COLORS);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_settings_remove_custom_color(engine: *mut SnEngine, index: usize) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        if index < eng.custom_colors.len() {
            eng.custom_colors.remove(index);
            true
        } else {
            false
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_view_get_blackboard(engine: *const SnEngine) -> bool {
    // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
    ffi_guard(|| unsafe { engine.as_ref() }.is_some_and(|e| e.blackboard_mode))
}

#[no_mangle]
pub extern "C" fn sn_view_set_blackboard(engine: *mut SnEngine, enabled: bool) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        if eng.blackboard_mode != enabled {
            eng.blackboard_mode = enabled;
            let ids: Vec<PageId> = eng.doc.pages().iter().map(|p| p.id).collect();
            for pid in ids {
                eng.bump_page_gen(pid);
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_color_blackboard_map(color: SnColor) -> SnColor {
    ffi_guard(|| Color::from(color).blackboard_mapped().into())
}

#[no_mangle]
pub extern "C" fn sn_doc_new(
    engine: *mut SnEngine,
    title_utf8: *const c_char,
    template_kind: u32,
    spacing: f64,
    bg: SnColor,
) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        let title = cstr_to_str(title_utf8).unwrap_or("grid");
        let mut doc = Document::new(title);
        if let Some(pid) = doc.pages().first().map(|p| p.id) {
            if let Ok(page) = doc.page_mut(pid) {
                page.template = decode_paper_template(template_kind, spacing);
                page.background = bg.into();
            }
        }
        eng.replace_document(doc);
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_get_title(
    engine: *const SnEngine,
    out_buf: *mut c_char,
    buf_cap: usize,
) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        SnEngine::copy_str_to_c(&eng.doc.title, out_buf, buf_cap)
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_set_title(engine: *mut SnEngine, title_utf8: *const c_char) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        if let Some(s) = cstr_to_str(title_utf8) {
            if !s.trim().is_empty() {
                eng.doc.title = s.trim().to_string();
                eng.mark_doc_mutated();
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_page_count(engine: *const SnEngine) -> usize {
    // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
    ffi_guard(|| unsafe { engine.as_ref() }.map_or(0, |e| e.doc.pages().len()))
}

#[no_mangle]
pub extern "C" fn sn_doc_total_height(engine: *const SnEngine) -> f64 {
    // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
    ffi_guard(|| unsafe { engine.as_ref() }.map_or(0.0, |e| e.total_canvas_h))
}

#[no_mangle]
pub extern "C" fn sn_doc_max_width(engine: *const SnEngine) -> f64 {
    // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
    ffi_guard(|| unsafe { engine.as_ref() }.map_or(0.0, |e| e.max_canvas_w))
}

#[no_mangle]
pub extern "C" fn sn_doc_page_gap(engine: *const SnEngine) -> f64 {
    // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
    ffi_guard(|| unsafe { engine.as_ref() }.map_or(0.0, |e| e.doc.page_gap))
}

#[no_mangle]
pub extern "C" fn sn_doc_get_page_info(
    engine: *const SnEngine,
    page_index: usize,
    out_info: *mut SnPageInfo,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe { out_info.as_mut() })
        else {
            return false;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return false;
        };
        let Some(offset_y) = eng.page_offset_y(page_index) else {
            return false;
        };
        let (template_kind, template_spacing) = encode_paper_template(page.template);
        *out = SnPageInfo {
            id: page.id.0,
            width: page.size.width,
            height: page.size.height,
            offset_y,
            background: page.background.into(),
            template_kind,
            template_spacing,
            stroke_count: page.stroke_count(),
            image_count: page.images().len(),
            shape_count: page.shapes().len(),
            text_count: page.texts().len(),
            generation: eng.page_generations.get(&page.id).copied().unwrap_or(1),
        };
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_add_page(engine: *mut SnEngine) -> i32 {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return -1;
        };
        let pid = eng.doc.add_page();
        eng.page_generations.insert(pid, 1);
        if let Some(last) = eng.doc.pages().last() {
            let (w, h) = (last.size.width, last.size.height);
            eng.append_page_layout_entry(w, h);
        }
        eng.mark_doc_mutated();
        (eng.doc.pages().len().saturating_sub(1)) as i32
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_insert_page_after(engine: *mut SnEngine, after_index: usize) -> i32 {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return -1;
        };
        let Some((insert_at, new_id)) = eng.doc.insert_page_after(after_index) else {
            return -1;
        };
        eng.page_generations.insert(new_id, 1);
        eng.selection = None;
        eng.selected_image = None;
        eng.shape_transform = None;
        eng.text_transform = None;
        eng.wet = None;
        eng.rebuild_page_layout_cache();
        eng.mark_doc_mutated();
        insert_at as i32
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_duplicate_page(engine: *mut SnEngine, page_index: usize) -> i32 {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return -1;
        };
        let Some((insert_at, new_id)) = eng.doc.duplicate_page(page_index) else {
            return -1;
        };
        eng.page_generations.insert(new_id, 1);
        eng.selection = None;
        eng.selected_image = None;
        eng.shape_transform = None;
        eng.text_transform = None;
        eng.wet = None;
        eng.rebuild_page_layout_cache();
        eng.mark_doc_mutated();
        insert_at as i32
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_move_page(
    engine: *mut SnEngine,
    from_index: usize,
    to_index: usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        if !eng.doc.move_page(from_index, to_index) {
            return false;
        }
        eng.selection = None;
        eng.selected_image = None;
        eng.shape_transform = None;
        eng.text_transform = None;
        eng.wet = None;
        eng.rebuild_page_layout_cache();
        eng.mark_doc_mutated();
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_hit_test_page(
    engine: *const SnEngine,
    canvas_x: f64,
    canvas_y: f64,
) -> i32 {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return -1;
        };
        let pt = sanitized_canvas(canvas_x, canvas_y);
        if let Some((pid, _)) = eng.doc.canvas_to_page(pt) {
            eng.page_index_of(pid).map_or(-1, |i| i as i32)
        } else {
            -1
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_delete_page(engine: *mut SnEngine, page_index: usize) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(removed_id) = eng.doc.delete_page(page_index) else {
            return false;
        };
        eng.page_generations.remove(&removed_id);
        eng.undo = UndoStack::new(250);
        eng.selection = None;
        eng.selected_image = None;
        eng.shape_transform = None;
        eng.text_transform = None;
        eng.wet = None;
        eng.rebuild_page_layout_cache();
        eng.mark_doc_mutated();
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_set_page_paper(
    engine: *mut SnEngine,
    page_index: usize,
    template_kind: u32,
    spacing: f64,
    bg: SnColor,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(pid) = eng.doc.pages().get(page_index).map(|p| p.id) else {
            return false;
        };
        if let Ok(page) = eng.doc.page_mut(pid) {
            page.template = decode_paper_template(template_kind, spacing);
            page.background = bg.into();
            eng.bump_page_gen(pid);
            eng.dirty = true;
            return true;
        }
        false
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_clear_page(engine: *mut SnEngine, page_index: usize) -> SnDirtyResult {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return SnDirtyResult::default();
        };
        let Some((pid, strokes)) = eng.doc.pages().get(page_index).map(|p| {
            let all: Vec<Stroke> = p.strokes_in_order().cloned().collect();
            (p.id, all)
        }) else {
            return SnDirtyResult::default();
        };
        if strokes.is_empty() {
            return SnDirtyResult::default();
        }
        eng.selection = None;
        let cmd = Command::ReplaceStrokes {
            page_id: pid,
            removed: strokes,
            added: Vec::new(),
        };
        match eng.undo.apply(&mut eng.doc, cmd) {
            Ok(reg) => eng.dirty_from_region(reg),
            Err(e) => {
                eng.last_error = e.to_string();
                SnDirtyResult::default()
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_page_index_at_y(engine: *const SnEngine, canvas_y: f64) -> i32 {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        eng.page_index_at_y(canvas_y) as i32
    })
}

#[no_mangle]
pub extern "C" fn sn_tool_get_state(engine: *const SnEngine, out_state: *mut SnToolState) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe { out_state.as_mut() })
        else {
            return;
        };
        let ink_mode = match eng.ink_mode {
            FfiInkMode::Freehand => SN_INK_MODE_FREEHAND,
            FfiInkMode::StraightLine => SN_INK_MODE_STRAIGHT_LINE,
            FfiInkMode::InkToShape => SN_INK_MODE_INK_TO_SHAPE,
        };
        let ui_theme = match eng.ui_theme {
            UiThemeMode::System => SN_THEME_SYSTEM,
            UiThemeMode::Light => SN_THEME_LIGHT,
            UiThemeMode::Dark => SN_THEME_DARK,
        };
        let toolbar_layout = match eng.toolbar_layout {
            ToolbarLayout::FloatingPill => SN_LAYOUT_FLOATING_PILL,
            ToolbarLayout::PureTopBar => SN_LAYOUT_PURE_TOP_BAR,
        };
        let language = match eng.language {
            AppLanguage::English => SN_LANG_EN,
            AppLanguage::Vietnamese => SN_LANG_VI,
        };
        *out = SnToolState {
            active_tool: eng.active_tool,
            active_pen_slot: eng.active_pen_slot as u32,
            pen_slot_count: eng.pen_slots.len() as u32,
            eraser_mode: encode_eraser_mode(eng.eraser_mode),
            eraser_pencil_only: eng.eraser_pencil_only,
            ink_mode,
            stabilizer_preset: encode_stabilizer(eng.smoother.preset()),
            ui_theme,
            toolbar_layout,
            language,
            back_to_pen_after_erase: eng.back_to_pen,
            blackboard_mode: eng.blackboard_mode,
            hold_to_shape_enabled: eng.hold_to_shape_enabled,
            hold_to_shape_ms: eng.hold_to_shape_ms,
            auto_save_enabled: eng.auto_save_enabled,
            pen_only_palm_rejection: eng.pen_only_palm_rejection,
            can_undo: eng.undo.can_undo(),
            can_redo: eng.undo.can_redo(),
            dirty: eng.dirty,
            doc_rev: eng.doc_rev,
        };
    })
}

#[no_mangle]
pub extern "C" fn sn_tool_get_pen_slot(
    engine: *const SnEngine,
    slot_index: u32,
    out_style: *mut SnBrushStyle,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe { out_style.as_mut() })
        else {
            return false;
        };
        let Some(&style) = eng.pen_slots.get(slot_index as usize) else {
            return false;
        };
        *out = style.into();
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_tool_set_pen_slot(
    engine: *mut SnEngine,
    slot_index: u32,
    style: SnBrushStyle,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(slot) = eng.pen_slots.get_mut(slot_index as usize) else {
            return false;
        };
        *slot = style.into();
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_tool_select_pen_slot(engine: *mut SnEngine, slot_index: u32) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        if (slot_index as usize) >= eng.pen_slots.len() {
            return false;
        }
        eng.active_pen_slot = slot_index as usize;
        eng.active_tool = SN_TOOL_PEN;
        eng.selection = None;
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_tool_add_pen_slot(engine: *mut SnEngine, style: SnBrushStyle) -> i32 {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return -1;
        };
        if eng.pen_slots.len() >= MAX_PEN_SLOTS {
            return -1;
        }
        eng.pen_slots.push(style.into());
        let idx = eng.pen_slots.len() - 1;
        eng.active_pen_slot = idx;
        eng.active_tool = SN_TOOL_PEN;
        idx as i32
    })
}

#[no_mangle]
pub extern "C" fn sn_tool_remove_pen_slot(engine: *mut SnEngine, slot_index: u32) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let idx = slot_index as usize;
        if eng.pen_slots.len() <= 1 || idx >= eng.pen_slots.len() {
            return false;
        }
        eng.pen_slots.remove(idx);
        if eng.active_pen_slot >= eng.pen_slots.len() {
            eng.active_pen_slot = eng.pen_slots.len() - 1;
        }
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_tool_set_active(engine: *mut SnEngine, tool_kind: u32) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.active_tool = match tool_kind {
            SN_TOOL_ERASER => SN_TOOL_ERASER,
            SN_TOOL_LASSO => SN_TOOL_LASSO,
            SN_TOOL_LASER => SN_TOOL_LASER,
            SN_TOOL_SELECT => SN_TOOL_SELECT,
            SN_TOOL_SHAPE => SN_TOOL_SHAPE,
            SN_TOOL_TEXT => SN_TOOL_TEXT,
            SN_TOOL_SPACER => SN_TOOL_SPACER,
            _ => SN_TOOL_PEN,
        };
        if eng.active_tool != SN_TOOL_LASSO && eng.active_tool != SN_TOOL_SELECT {
            eng.selection = None;
            eng.selected_image = None;
            eng.lasso_polygon.clear();
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_tool_set_eraser_mode(engine: *mut SnEngine, eraser_mode: u32) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.eraser_mode = decode_eraser_mode(eraser_mode);
    })
}

#[no_mangle]
pub extern "C" fn sn_tool_set_eraser_pencil_only(engine: *mut SnEngine, pencil_only: bool) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.eraser_pencil_only = pencil_only;
    })
}

#[no_mangle]
pub extern "C" fn sn_tool_set_back_to_pen(engine: *mut SnEngine, enabled: bool) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.back_to_pen = enabled;
    })
}

#[no_mangle]
pub extern "C" fn sn_tool_set_ink_mode(engine: *mut SnEngine, ink_mode: u32) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.ink_mode = match ink_mode {
            SN_INK_MODE_STRAIGHT_LINE => FfiInkMode::StraightLine,
            SN_INK_MODE_INK_TO_SHAPE => FfiInkMode::InkToShape,
            _ => FfiInkMode::Freehand,
        };
    })
}

#[no_mangle]
pub extern "C" fn sn_tool_set_stabilizer(engine: *mut SnEngine, preset: u32) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.smoother.set_preset(decode_stabilizer(preset));
    })
}
