//! Persistence & Export (`.swnote`, `.xopp`, PNG `swNK`, PDF vector/raster, lazy PDF vault,
//! and background Auto-Save) C-ABI entrypoints.

#![allow(unsafe_code, clippy::not_unsafe_ptr_arg_deref)]

use std::ffi::{c_char, c_void};
use std::path::{Path, PathBuf};

use swiftnote_core::{
    load_swnote, load_xopp, save_swnote_cloud_safe, save_xopp, Color, Document, FileFingerprint,
    ImageEntity, PageSize, PaperTemplate, PdfPageRef, SaveOutcome,
};
use swiftnote_render::export::{decode_png_rgba, load_document_png, save_document_png_themed};
use swiftnote_render::{save_document_pdf_themed, save_document_pdf_with_rasterizer};

use crate::engine::SnEngine;
use crate::guard::{cstr_to_str, ffi_guard};
use crate::types::SnPdfBgRasterizeCallback;

#[no_mangle]
pub extern "C" fn sn_doc_save_png(
    engine: *mut SnEngine,
    path_utf8: *const c_char,
    preview_scale: f64,
) -> bool {
    ffi_guard(|| sn_doc_save_png_themed(engine, path_utf8, preview_scale, false))
}

#[no_mangle]
pub extern "C" fn sn_doc_save_png_themed(
    engine: *mut SnEngine,
    path_utf8: *const c_char,
    preview_scale: f64,
    blackboard: bool,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(path_str) = cstr_to_str(path_utf8) else {
            eng.last_error = "invalid UTF-8 file path".into();
            return false;
        };
        let scale = if preview_scale.is_finite() {
            preview_scale.clamp(1.0, 3.0)
        } else {
            2.0
        };
        match save_document_png_themed(&eng.doc, Path::new(path_str), scale, blackboard) {
            Ok(()) => {
                eng.dirty = false;
                true
            }
            Err(e) => {
                eng.last_error = e.to_string();
                false
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_load_png(engine: *mut SnEngine, path_utf8: *const c_char) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(path_str) = cstr_to_str(path_utf8) else {
            eng.last_error = "invalid UTF-8 file path".into();
            return false;
        };
        match load_document_png(Path::new(path_str)) {
            Ok(doc) => {
                eng.replace_document(doc);
                true
            }
            Err(e) => {
                eng.last_error = e.to_string();
                false
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_save_pdf_themed(
    engine: *mut SnEngine,
    path_utf8: *const c_char,
    blackboard: bool,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(path) = cstr_to_str(path_utf8) else {
            eng.last_error = "invalid UTF-8 file path".into();
            return false;
        };
        match save_document_pdf_themed(&eng.doc, Path::new(path), blackboard) {
            Ok(()) => {
                eng.last_error.clear();
                true
            }
            Err(e) => {
                eng.last_error = e.to_string();
                false
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_save_pdf_themed_ex(
    engine: *mut SnEngine,
    path_utf8: *const c_char,
    blackboard: bool,
    rasterizer_cb: Option<SnPdfBgRasterizeCallback>,
    user_data: *mut c_void,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(path) = cstr_to_str(path_utf8) else {
            eng.last_error = "invalid UTF-8 file path".into();
            return false;
        };
        let res = if let Some(cb) = rasterizer_cb {
            let adapter = |sha: &str,
                           bytes: &[u8],
                           page_idx: u32,
                           target_w: u32|
             -> Option<(u32, u32, Vec<u8>)> {
                let c_sha = std::ffi::CString::new(sha).ok()?;
                let mut w: u32 = 0;
                let mut h: u32 = 0;
                let mut ptr: *const u8 = std::ptr::null();
                let mut len: usize = 0;
                if !cb(
                    c_sha.as_ptr(),
                    bytes.as_ptr(),
                    bytes.len(),
                    page_idx,
                    target_w,
                    &mut w,
                    &mut h,
                    &mut ptr,
                    &mut len,
                    user_data,
                ) || w == 0
                    || h == 0
                    || ptr.is_null()
                    || len < (w as usize).saturating_mul(h as usize).saturating_mul(4)
                {
                    return None;
                }
                // SAFETY: Callback contract guarantees `ptr` points to `len` valid RGBA8 bytes
                // until the next callback invocation.
                let rgba = unsafe { std::slice::from_raw_parts(ptr, len) }.to_vec();
                Some((w, h, rgba))
            };
            save_document_pdf_with_rasterizer(&eng.doc, Path::new(path), blackboard, Some(&adapter))
        } else {
            save_document_pdf_with_rasterizer(&eng.doc, Path::new(path), blackboard, None)
        };
        match res {
            Ok(()) => {
                eng.last_error.clear();
                true
            }
            Err(e) => {
                eng.last_error = e.to_string();
                false
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_save_xopp(engine: *mut SnEngine, path_utf8: *const c_char) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(path) = cstr_to_str(path_utf8) else {
            eng.last_error = "invalid UTF-8 file path".into();
            return false;
        };
        match save_xopp(&eng.doc, Path::new(path)) {
            Ok(()) => {
                eng.dirty = false;
                eng.last_error.clear();
                true
            }
            Err(e) => {
                eng.last_error = e.to_string();
                false
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_load_xopp(
    engine: *mut SnEngine,
    path_utf8: *const c_char,
    out_companion_pdf: *mut c_char,
    companion_cap: usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(path) = cstr_to_str(path_utf8) else {
            eng.last_error = "invalid UTF-8 file path".into();
            return false;
        };
        if !out_companion_pdf.is_null() && companion_cap > 0 {
            // SAFETY: Caller provides writable buffer of at least `companion_cap` bytes.
            unsafe {
                *out_companion_pdf = 0;
            }
        }
        match load_xopp(Path::new(path)) {
            Ok(res) => {
                eng.replace_document(res.document);
                if let Some(pdf_path) = res.companion_pdf_path {
                    SnEngine::copy_str_to_c(&pdf_path, out_companion_pdf, companion_cap);
                }
                true
            }
            Err(e) => {
                eng.last_error = e.to_string();
                false
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_begin_pdf_import(engine: *mut SnEngine, title_utf8: *const c_char) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        let title = cstr_to_str(title_utf8).unwrap_or("PDF Document");
        eng.replace_document(Document::new(title));
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_append_pdf_page_png(
    engine: *mut SnEngine,
    page_index: usize,
    pdf_w_pt: f64,
    pdf_h_pt: f64,
    png_bytes: *const u8,
    png_len: usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        if png_bytes.is_null() || png_len < 24 {
            return false;
        }
        // SAFETY: Caller passes valid PNG buffer of length `png_len`.
        let raw = unsafe { std::slice::from_raw_parts(png_bytes, png_len) };
        let Ok((pw, ph, _)) = decode_png_rgba(raw) else {
            return false;
        };

        let aspect = if pdf_w_pt > 1.0 && pdf_h_pt > 1.0 {
            pdf_h_pt / pdf_w_pt
        } else {
            f64::from(ph) / f64::from(pw.max(1))
        };
        let width = 820.0_f64;
        let height = (width * aspect).clamp(240.0, 2800.0);
        let size = PageSize { width, height };

        let pid = if page_index == 0 {
            let Some(first_id) = eng.doc.pages().first().map(|p| p.id) else {
                return false;
            };
            if let Ok(p) = eng.doc.page_mut(first_id) {
                p.size = size;
                p.template = PaperTemplate::Blank;
                p.background = Color::WHITE;
            }
            first_id
        } else {
            let new_id = eng.doc.add_page();
            if let Ok(p) = eng.doc.page_mut(new_id) {
                p.size = size;
                p.template = PaperTemplate::Blank;
                p.background = Color::WHITE;
            }
            new_id
        };

        if let Ok(page) = eng.doc.page_mut(pid) {
            let id = page.alloc_image_id();
            page.insert_image(ImageEntity {
                id,
                x: 0.0,
                y: 0.0,
                width,
                height,
                rotation_rad: 0.0,
                pixel_w: pw,
                pixel_h: ph,
                locked: true,
                crop_left: 0.0,
                crop_top: 0.0,
                crop_right: 1.0,
                crop_bottom: 1.0,
                png_bytes: raw.to_vec(),
            });
            if page_index == 0 {
                eng.rebuild_page_layout_cache();
            } else {
                eng.append_page_layout_entry(width, height);
            }
            eng.bump_page_gen(pid);
            return true;
        }
        false
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_set_page_pdf_background_png(
    engine: *mut SnEngine,
    page_index: usize,
    png_bytes: *const u8,
    png_len: usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        if png_bytes.is_null() || png_len < 24 {
            return false;
        }
        let Some((pid, size)) = eng.doc.pages().get(page_index).map(|p| (p.id, p.size)) else {
            return false;
        };
        // SAFETY: Caller passes valid PNG buffer of length `png_len`.
        let raw = unsafe { std::slice::from_raw_parts(png_bytes, png_len) };
        let Ok((pw, ph, _)) = decode_png_rgba(raw) else {
            return false;
        };
        if let Ok(page) = eng.doc.page_mut(pid) {
            let id = page.alloc_image_id();
            page.insert_image(ImageEntity {
                id,
                x: 0.0,
                y: 0.0,
                width: size.width,
                height: size.height,
                rotation_rad: 0.0,
                pixel_w: pw,
                pixel_h: ph,
                locked: true,
                crop_left: 0.0,
                crop_top: 0.0,
                crop_right: 1.0,
                crop_bottom: 1.0,
                png_bytes: raw.to_vec(),
            });
            if page_index == 0 {
                eng.rebuild_page_layout_cache();
            } else {
                eng.append_page_layout_entry(size.width, size.height);
            }
            eng.bump_page_gen(pid);
            return true;
        }
        false
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_save_swnote(engine: *mut SnEngine, path_utf8: *const c_char) -> bool {
    ffi_guard(|| {
        sn_doc_save_swnote_ex(
            engine,
            path_utf8,
            std::ptr::null_mut(),
            0,
            std::ptr::null_mut(),
        )
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_save_swnote_ex(
    engine: *mut SnEngine,
    path_utf8: *const c_char,
    out_actual_path: *mut c_char,
    actual_path_cap: usize,
    out_was_conflict: *mut bool,
) -> bool {
    ffi_guard(|| {
        if !out_was_conflict.is_null() {
            // SAFETY: Caller provides valid mutable bool pointer when non-null.
            unsafe { *out_was_conflict = false };
        }
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(path_str) = cstr_to_str(path_utf8) else {
            eng.last_error = "invalid UTF-8 file path".into();
            return false;
        };
        let path = Path::new(path_str);
        // Serialize with any in-flight background Auto-Save so an older rev can never overwrite Ctrl+S!
        eng.autosave.flush();
        let expected_fp = if eng.last_saved_path.as_deref() == Some(path) {
            eng.last_saved_fp
        } else {
            None
        };
        match save_swnote_cloud_safe(
            &eng.doc,
            path,
            None,
            eng.vault_session.as_deref(),
            expected_fp,
            eng.cloud_conflict_safe,
        ) {
            Ok(SaveOutcome::Saved {
                path: saved_path,
                fingerprint,
            }) => {
                eng.last_saved_path = Some(saved_path.clone());
                eng.last_saved_fp = fingerprint;
                if !out_actual_path.is_null() && actual_path_cap > 0 {
                    SnEngine::copy_str_to_c(
                        &saved_path.to_string_lossy(),
                        out_actual_path,
                        actual_path_cap,
                    );
                }
                eng.dirty = false;
                eng.last_error.clear();
                true
            }
            Ok(SaveOutcome::SavedConflictCopy {
                path: conflict_path,
                fingerprint,
            }) => {
                eng.last_saved_path = Some(conflict_path.clone());
                eng.last_saved_fp = fingerprint;
                if !out_actual_path.is_null() && actual_path_cap > 0 {
                    SnEngine::copy_str_to_c(
                        &conflict_path.to_string_lossy(),
                        out_actual_path,
                        actual_path_cap,
                    );
                }
                if !out_was_conflict.is_null() {
                    // SAFETY: Caller provides valid mutable bool pointer when non-null.
                    unsafe { *out_was_conflict = true };
                }
                eng.dirty = false;
                eng.last_error.clear();
                true
            }
            Err(e) => {
                eng.last_error = e.to_string();
                false
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_load_swnote(engine: *mut SnEngine, path_utf8: *const c_char) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(path_str) = cstr_to_str(path_utf8) else {
            eng.last_error = "invalid UTF-8 file path".into();
            return false;
        };
        let path = Path::new(path_str);
        match load_swnote(path) {
            Ok(doc) => {
                eng.replace_document(doc);
                eng.last_saved_path = Some(path.to_path_buf());
                eng.last_saved_fp = FileFingerprint::capture(path);
                true
            }
            Err(e) => {
                eng.last_error = e.to_string();
                false
            }
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_embed_pdf_file(
    engine: *mut SnEngine,
    pdf_path_utf8: *const c_char,
    out_sha256: *mut c_char,
    sha_cap: usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(path_str) = cstr_to_str(pdf_path_utf8) else {
            eng.last_error = "invalid UTF-8 PDF path".into();
            return false;
        };
        let path = Path::new(path_str);
        let Ok(bytes) = std::fs::read(path) else {
            eng.last_error = format!("failed to read PDF file: {path_str}");
            return false;
        };
        if bytes.len() < 16 {
            eng.last_error = "empty or invalid PDF file".into();
            return false;
        }
        let fname = path
            .file_name()
            .and_then(|s| s.to_str())
            .unwrap_or("document.pdf");
        let sha = eng.doc.embed_pdf_asset(fname, bytes);
        SnEngine::copy_str_to_c(&sha, out_sha256, sha_cap);
        eng.last_error.clear();
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_embed_pdf_bytes(
    engine: *mut SnEngine,
    filename_utf8: *const c_char,
    pdf_bytes: *const u8,
    pdf_len: usize,
    out_sha256: *mut c_char,
    sha_cap: usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        if pdf_bytes.is_null() || pdf_len < 16 {
            eng.last_error = "empty or invalid PDF byte buffer".into();
            return false;
        }
        let fname = cstr_to_str(filename_utf8)
            .filter(|s| !s.trim().is_empty())
            .unwrap_or("document.pdf");
        // SAFETY: Caller passes a valid readable buffer of `pdf_len` bytes.
        let bytes = unsafe { std::slice::from_raw_parts(pdf_bytes, pdf_len) }.to_vec();
        let sha = eng.doc.embed_pdf_asset(fname, bytes);
        SnEngine::copy_str_to_c(&sha, out_sha256, sha_cap);
        eng.last_error.clear();
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_append_lazy_pdf_page(
    engine: *mut SnEngine,
    page_index: usize,
    pdf_sha256: *const c_char,
    pdf_page_index: u32,
    pdf_w_pt: f64,
    pdf_h_pt: f64,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(sha) = cstr_to_str(pdf_sha256) else {
            return false;
        };
        let aspect = if pdf_w_pt > 1.0 && pdf_h_pt > 1.0 {
            pdf_h_pt / pdf_w_pt
        } else {
            841.89 / 595.28
        };
        let width = 820.0_f64;
        let height = (width * aspect).clamp(240.0, 2800.0);
        let size = PageSize { width, height };

        let pid = if page_index == 0 {
            let Some(first_id) = eng.doc.pages().first().map(|p| p.id) else {
                return false;
            };
            first_id
        } else {
            eng.doc.add_page()
        };

        if let Ok(page) = eng.doc.page_mut(pid) {
            page.size = size;
            page.template = PaperTemplate::Blank;
            page.background = Color::WHITE;
            page.pdf_bg = Some(PdfPageRef {
                asset_sha256: sha.to_string(),
                page_index: pdf_page_index,
            });
            if page_index == 0 {
                eng.rebuild_page_layout_cache();
            } else {
                eng.append_page_layout_entry(width, height);
            }
            eng.bump_page_gen(pid);
            return true;
        }
        false
    })
}

#[no_mangle]
pub extern "C" fn sn_page_get_pdf_bg(
    engine: *const SnEngine,
    page_index: usize,
    out_sha256: *mut c_char,
    sha_cap: usize,
    out_pdf_page_index: *mut u32,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return false;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return false;
        };
        let Some(ref pref) = page.pdf_bg else {
            return false;
        };
        SnEngine::copy_str_to_c(&pref.asset_sha256, out_sha256, sha_cap);
        if !out_pdf_page_index.is_null() {
            // SAFETY: Caller provides valid mutable pointer for output u32.
            unsafe {
                *out_pdf_page_index = pref.page_index;
            }
        }
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_get_pdf_asset_bytes(
    engine: *const SnEngine,
    pdf_sha256: *const c_char,
    out_ptr: *mut *const u8,
    out_len: *mut usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return false;
        };
        let Some(sha) = cstr_to_str(pdf_sha256) else {
            return false;
        };
        let Some(asset) = eng.doc.pdf_asset(sha) else {
            return false;
        };
        if !out_ptr.is_null() {
            // SAFETY: Pointer remains valid while the document's `Arc<[u8]>` stays in `doc.pdf_assets`.
            unsafe {
                *out_ptr = asset.bytes.as_ptr();
            }
        }
        if !out_len.is_null() {
            // SAFETY: Caller provides valid writable usize pointer.
            unsafe {
                *out_len = asset.bytes.len();
            }
        }
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_autosave_enqueue(
    engine: *mut SnEngine,
    path_utf8: *const c_char,
    is_draft: bool,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(path) = cstr_to_str(path_utf8) else {
            return false;
        };
        if path.trim().is_empty() {
            return false;
        }
        // `PdfAsset.bytes` is `Arc<[u8]>`, so cloning `Document` shares PDF bytes with zero copy!
        // Encrypted notes also share `Arc<VaultKeySession>` with cached immutable PDF/Image ciphertext.
        let snapshot = eng.doc.clone();
        let rev = eng.doc_rev;
        let crypto = eng.vault_session.clone();
        eng.autosave
            .enqueue(snapshot, PathBuf::from(path), rev, is_draft, crypto);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_autosave_flush(engine: *mut SnEngine) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.autosave.flush();
    })
}

#[no_mangle]
pub extern "C" fn sn_autosave_get_status(
    engine: *const SnEngine,
    out_saving: *mut bool,
    out_saved_rev: *mut u64,
    out_was_draft: *mut bool,
    out_failed: *mut bool,
) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return;
        };
        let (saving, saved_rev, was_draft, failed) = eng.autosave.status();
        if !out_saving.is_null() {
            // SAFETY: Caller provides valid output pointers.
            unsafe { *out_saving = saving };
        }
        if !out_saved_rev.is_null() {
            // SAFETY: Caller provides valid output pointers.
            unsafe { *out_saved_rev = saved_rev };
        }
        if !out_was_draft.is_null() {
            // SAFETY: Caller provides valid output pointers.
            unsafe { *out_was_draft = was_draft };
        }
        if !out_failed.is_null() {
            // SAFETY: Caller provides valid output pointers.
            unsafe { *out_failed = failed };
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_autosave_last_error(
    engine: *const SnEngine,
    out_buf: *mut c_char,
    buf_cap: usize,
) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        let err = eng.autosave.last_error();
        SnEngine::copy_str_to_c(&err, out_buf, buf_cap)
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_mark_clean_if_rev(engine: *mut SnEngine, saved_rev: u64) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        if eng.doc_rev == saved_rev {
            eng.dirty = false;
        }
    })
}
