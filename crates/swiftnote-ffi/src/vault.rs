//! Vault Settings, Cloud Folder Detection (OneDrive / Google Drive / Local),
//! Notebook Library (Vietnamese accent-insensitive search), and Per-Shard E2EE C-ABI entrypoints.

#![allow(unsafe_code, clippy::not_unsafe_ptr_arg_deref)]

use std::ffi::c_char;
use std::path::{Path, PathBuf};
use std::sync::Arc;

use swiftnote_core::{
    default_local_vault_dir, detect_cloud_folders, is_swnote_encrypted,
    load_swnote_with_passphrase, load_swnote_with_recovery_key, normalize_path_key,
    scan_library_folder, CloudProviderKind, Color, Document, FileFingerprint, LibraryDocKind,
    LibraryFilter, PaperTemplate, VaultKeySession,
};

use crate::engine::SnEngine;
use crate::guard::{cstr_to_str, ffi_guard};
use crate::types::{
    SnAudioClipInfo, SnInkPrefs, SnLibraryEntry, SnOutlineItem, SnSearchHit, SnVaultSettings,
    SN_CLOUD_CUSTOM, SN_CLOUD_GOOGLE_DRIVE, SN_CLOUD_LOCAL, SN_CLOUD_ONEDRIVE, SN_LIB_DOC_PDF,
    SN_LIB_DOC_SWNOTE, SN_LIB_DOC_XOPP, SN_LIB_FILTER_ENCRYPTED, SN_LIB_FILTER_PDF,
    SN_LIB_FILTER_PINNED,
};

fn effective_vault_path(eng: &SnEngine) -> PathBuf {
    if eng.vault_dir.trim().is_empty() {
        default_local_vault_dir()
    } else {
        PathBuf::from(eng.vault_dir.trim())
    }
}

#[no_mangle]
pub extern "C" fn sn_vault_get_settings(
    engine: *const SnEngine,
    out_settings: *mut SnVaultSettings,
) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes valid pointers (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe { out_settings.as_mut() })
        else {
            return;
        };
        *out = SnVaultSettings {
            cloud_conflict_safe: eng.cloud_conflict_safe,
            e2ee_auto_lock_minimize: eng.e2ee_auto_lock_minimize,
        };
    })
}

#[no_mangle]
pub extern "C" fn sn_vault_set_settings(engine: *mut SnEngine, settings: SnVaultSettings) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.cloud_conflict_safe = settings.cloud_conflict_safe;
        eng.e2ee_auto_lock_minimize = settings.e2ee_auto_lock_minimize;
    })
}

#[no_mangle]
pub extern "C" fn sn_vault_get_dir(
    engine: *const SnEngine,
    out_buf: *mut c_char,
    buf_cap: usize,
) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        let p = effective_vault_path(eng);
        SnEngine::copy_str_to_c(&p.to_string_lossy(), out_buf, buf_cap)
    })
}

#[no_mangle]
pub extern "C" fn sn_vault_set_dir(engine: *mut SnEngine, dir_utf8: *const c_char) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let dir = cstr_to_str(dir_utf8).unwrap_or("").trim();
        eng.vault_dir = dir.to_string();
        let target = effective_vault_path(eng);
        let _ = std::fs::create_dir_all(&target);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_vault_refresh_cloud_folders(engine: *mut SnEngine) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return 0;
        };
        eng.cloud_folders_cache = detect_cloud_folders();
        eng.cloud_folders_cache.len()
    })
}

#[no_mangle]
pub extern "C" fn sn_vault_get_cloud_folder(
    engine: *const SnEngine,
    index: usize,
    out_provider: *mut u32,
    out_label: *mut c_char,
    label_cap: usize,
    out_path: *mut c_char,
    path_cap: usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return false;
        };
        let Some(info) = eng.cloud_folders_cache.get(index) else {
            return false;
        };
        if !out_provider.is_null() {
            let prov = match info.provider {
                CloudProviderKind::Local => SN_CLOUD_LOCAL,
                CloudProviderKind::OneDrive => SN_CLOUD_ONEDRIVE,
                CloudProviderKind::GoogleDrive => SN_CLOUD_GOOGLE_DRIVE,
                CloudProviderKind::Custom => SN_CLOUD_CUSTOM,
            };
            // SAFETY: Caller provides valid mutable u32 pointer when non-null.
            unsafe { *out_provider = prov };
        }
        SnEngine::copy_str_to_c(&info.label, out_label, label_cap);
        SnEngine::copy_str_to_c(&info.path.to_string_lossy(), out_path, path_cap);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_library_scan(
    engine: *mut SnEngine,
    query_utf8: *const c_char,
    filter_kind: u32,
) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return 0;
        };
        let query = cstr_to_str(query_utf8).unwrap_or("");
        let filter = match filter_kind {
            SN_LIB_FILTER_PINNED => LibraryFilter::Pinned,
            SN_LIB_FILTER_ENCRYPTED => LibraryFilter::Encrypted,
            SN_LIB_FILTER_PDF => LibraryFilter::Pdf,
            _ => LibraryFilter::All,
        };
        let dir = effective_vault_path(eng);
        let _ = std::fs::create_dir_all(&dir);
        eng.library_cache = scan_library_folder(&dir, query, filter, &eng.pinned_notebooks, 400);
        eng.library_cache.len()
    })
}

#[no_mangle]
pub extern "C" fn sn_library_entry_count(engine: *const SnEngine) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        eng.library_cache.len()
    })
}

#[no_mangle]
pub extern "C" fn sn_library_get_entry(
    engine: *const SnEngine,
    index: usize,
    out_entry: *mut SnLibraryEntry,
    out_path: *mut c_char,
    path_cap: usize,
    out_title: *mut c_char,
    title_cap: usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return false;
        };
        let Some(item) = eng.library_cache.get(index) else {
            return false;
        };
        if let Some(out) = unsafe { out_entry.as_mut() } {
            *out = SnLibraryEntry {
                kind: match item.kind {
                    LibraryDocKind::Swnote => SN_LIB_DOC_SWNOTE,
                    LibraryDocKind::Pdf => SN_LIB_DOC_PDF,
                    LibraryDocKind::Xopp => SN_LIB_DOC_XOPP,
                },
                page_count: item.page_count,
                encrypted: item.encrypted,
                has_pdf: item.has_pdf,
                pinned: item.pinned,
                modified_unix_secs: item.modified_unix_secs,
                file_size_bytes: item.file_size_bytes,
            };
        }
        SnEngine::copy_str_to_c(&item.path.to_string_lossy(), out_path, path_cap);
        SnEngine::copy_str_to_c(&item.title, out_title, title_cap);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_library_toggle_pin(engine: *mut SnEngine, path_utf8: *const c_char) -> bool {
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
        let target_key = normalize_path_key(path);
        if let Some(pos) = eng
            .pinned_notebooks
            .iter()
            .position(|p| normalize_path_key(p) == target_key)
        {
            eng.pinned_notebooks.remove(pos);
            false
        } else {
            eng.pinned_notebooks.push(path.to_string());
            true
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_swnote_file_is_encrypted(path_utf8: *const c_char) -> bool {
    ffi_guard(|| {
        let Some(path) = cstr_to_str(path_utf8) else {
            return false;
        };
        is_swnote_encrypted(Path::new(path)).unwrap_or(false)
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_is_encrypted(engine: *const SnEngine) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return false;
        };
        eng.vault_session.is_some()
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_enable_encryption(
    engine: *mut SnEngine,
    passphrase_utf8: *const c_char,
    out_recovery_key: *mut c_char,
    recovery_cap: usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(pass) = cstr_to_str(passphrase_utf8) else {
            eng.last_error = "invalid UTF-8 passphrase".into();
            return false;
        };
        eng.autosave.flush();
        match VaultKeySession::create_new(pass) {
            Ok((session, recovery_key)) => {
                eng.vault_session = Some(Arc::new(session));
                eng.mark_doc_mutated();
                SnEngine::copy_str_to_c(&recovery_key, out_recovery_key, recovery_cap);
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
pub extern "C" fn sn_doc_change_passphrase(
    engine: *mut SnEngine,
    new_passphrase_utf8: *const c_char,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let Some(pass) = cstr_to_str(new_passphrase_utf8) else {
            eng.last_error = "invalid UTF-8 passphrase".into();
            return false;
        };
        eng.autosave.flush();
        let Some(ref current) = eng.vault_session else {
            eng.last_error = "document is not encrypted".into();
            return false;
        };
        match current.with_rotated_passphrase(pass) {
            Ok(rotated) => {
                eng.vault_session = Some(Arc::new(rotated));
                eng.mark_doc_mutated();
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
pub extern "C" fn sn_doc_disable_encryption(engine: *mut SnEngine) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        eng.autosave.flush();
        if eng.vault_session.take().is_some() {
            eng.mark_doc_mutated();
            eng.last_error.clear();
            true
        } else {
            false
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_load_swnote_passphrase(
    engine: *mut SnEngine,
    path_utf8: *const c_char,
    passphrase_utf8: *const c_char,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let (Some(path_str), Some(pass)) = (cstr_to_str(path_utf8), cstr_to_str(passphrase_utf8))
        else {
            eng.last_error = "invalid UTF-8 argument".into();
            return false;
        };
        let path = Path::new(path_str);
        match load_swnote_with_passphrase(path, pass) {
            Ok((doc, session)) => {
                eng.replace_document(doc);
                eng.vault_session = Some(Arc::new(session));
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
pub extern "C" fn sn_doc_load_swnote_recovery(
    engine: *mut SnEngine,
    path_utf8: *const c_char,
    recovery_key_utf8: *const c_char,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return false;
        };
        let (Some(path_str), Some(key)) = (cstr_to_str(path_utf8), cstr_to_str(recovery_key_utf8))
        else {
            eng.last_error = "invalid UTF-8 argument".into();
            return false;
        };
        let path = Path::new(path_str);
        match load_swnote_with_recovery_key(path, key) {
            Ok((doc, session)) => {
                eng.replace_document(doc);
                eng.vault_session = Some(Arc::new(session));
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

/// Immediately flushes background saves, wipes the in-memory E2EE key (`Zeroizing`),
/// and replaces the open canvas with a fresh blank note.
#[no_mangle]
pub extern "C" fn sn_doc_lock_and_close(engine: *mut SnEngine) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        let mut blank = Document::new("grid");
        if let Some(pid) = blank.pages().first().map(|p| p.id) {
            if let Ok(page) = blank.page_mut(pid) {
                page.template = PaperTemplate::MathGrid { spacing_px: 36.0 };
                page.background = Color::WHITE;
            }
        }
        eng.replace_document(blank);
    })
}

/// Extracts Table of Contents / Outline bookmarks from all embedded PDFs referenced by pages
/// and maps each bookmark's source PDF page index to the live document page index.
#[no_mangle]
pub extern "C" fn sn_doc_refresh_outline(engine: *mut SnEngine) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return 0;
        };
        eng.outline_cache.clear();

        // Collect unique referenced PDF SHA-256 assets in first-appearance order
        let mut seen_shas: Vec<String> = Vec::new();
        for p in eng.doc.pages() {
            if let Some(ref pref) = p.pdf_bg {
                if !seen_shas.contains(&pref.asset_sha256) {
                    seen_shas.push(pref.asset_sha256.clone());
                }
            }
        }

        for sha in &seen_shas {
            let Some(asset) = eng.doc.pdf_asset(sha) else {
                continue;
            };
            let entries = swiftnote_render::extract_pdf_outline(&asset.bytes);
            for entry in entries {
                if let Some(doc_page_idx) = eng.doc.pages().iter().position(|p| {
                    p.pdf_bg.as_ref().is_some_and(|r| {
                        r.asset_sha256 == *sha && r.page_index == entry.pdf_page_index
                    })
                }) {
                    eng.outline_cache
                        .push((entry.title, doc_page_idx, entry.depth));
                }
            }
        }
        eng.outline_cache.len()
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_get_outline_item(
    engine: *const SnEngine,
    index: usize,
    out_item: *mut SnOutlineItem,
    out_title: *mut c_char,
    title_cap: usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes valid pointers (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return false;
        };
        let Some((title, page_idx, depth)) = eng.outline_cache.get(index) else {
            return false;
        };
        if let Some(out) = unsafe { out_item.as_mut() } {
            *out = SnOutlineItem {
                page_index: *page_idx,
                depth: *depth,
            };
        }
        SnEngine::copy_str_to_c(title, out_title, title_cap);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_ink_prefs_get(engine: *const SnEngine, out_prefs: *mut SnInkPrefs) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes valid pointers (or null, checked immediately).
        let (Some(eng), Some(out)) = (unsafe { engine.as_ref() }, unsafe { out_prefs.as_mut() })
        else {
            return;
        };
        *out = SnInkPrefs {
            nib_prediction_enabled: eng.nib_prediction_enabled,
            scribble_erase_enabled: eng.scribble_erase_enabled,
            laser_spotlight: eng.laser_spotlight,
            latex_auto_render: eng.latex_auto_render,
            audio_ink_sync_highlight: eng.audio_ink_sync_highlight,
            pressure_gamma: eng.pressure_gamma,
        };
    })
}

#[no_mangle]
pub extern "C" fn sn_ink_prefs_set(engine: *mut SnEngine, prefs: SnInkPrefs) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        let new_gamma = if prefs.pressure_gamma.is_finite() {
            prefs.pressure_gamma.clamp(0.4, 2.2)
        } else {
            1.0
        };
        let visual_changed = (eng.pressure_gamma - new_gamma).abs() > 1e-4
            || eng.latex_auto_render != prefs.latex_auto_render;
        eng.nib_prediction_enabled = prefs.nib_prediction_enabled;
        eng.scribble_erase_enabled = prefs.scribble_erase_enabled;
        eng.laser_spotlight = prefs.laser_spotlight;
        eng.latex_auto_render = prefs.latex_auto_render;
        eng.audio_ink_sync_highlight = prefs.audio_ink_sync_highlight;
        eng.pressure_gamma = new_gamma;
        if visual_changed {
            let pids: Vec<_> = eng.doc.pages().iter().map(|p| p.id).collect();
            for pid in pids {
                eng.bump_page_gen(pid);
            }
        }
    })
}

/// Returns display-ready UTF-8 text for a `TextEntity` (rendering inline/display `$...$` LaTeX
/// math when `latex_auto_render` is enabled; raw source remains untouched for editing).
#[no_mangle]
pub extern "C" fn sn_page_get_text_rendered(
    engine: *const SnEngine,
    page_index: usize,
    text_id: u64,
    out_buf: *mut c_char,
    buf_cap: usize,
) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes valid pointers (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        let Some(page) = eng.doc.pages().get(page_index) else {
            return 0;
        };
        let Some(txt) = page.get_text(swiftnote_core::TextId(text_id)) else {
            return 0;
        };
        if eng.latex_auto_render && swiftnote_core::contains_latex_math(&txt.text) {
            let rendered = swiftnote_core::render_latex_inline(&txt.text);
            SnEngine::copy_str_to_c(&rendered, out_buf, buf_cap)
        } else {
            SnEngine::copy_str_to_c(&txt.text, out_buf, buf_cap)
        }
    })
}

/// Extracts readable UTF-8 text from an embedded PDF page (if present) for copy or Split-View excerpt.
#[no_mangle]
pub extern "C" fn sn_pdf_extract_page_text(
    engine: *const SnEngine,
    page_index: usize,
    out_buf: *mut c_char,
    buf_cap: usize,
) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes valid pointers (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        let text = swiftnote_render::extract_doc_page_pdf_text(&eng.doc, page_index);
        SnEngine::copy_str_to_c(&text, out_buf, buf_cap)
    })
}

#[no_mangle]
pub extern "C" fn sn_audio_set_recording_state(
    engine: *mut SnEngine,
    active: bool,
    started_at_ms: u64,
) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        eng.audio_recording_active = active;
        if active {
            eng.audio_recording_started_ms = started_at_ms;
            eng.pending_audio_links.clear();
        }
    })
}

#[no_mangle]
pub extern "C" fn sn_audio_commit_clip_pcm16(
    engine: *mut SnEngine,
    label_utf8: *const c_char,
    sample_rate: u32,
    channels: u16,
    samples: *const i16,
    sample_count: usize,
    started_at_ms: u64,
) -> i32 {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes valid pointers (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return -1;
        };
        if samples.is_null() || sample_count == 0 {
            eng.audio_recording_active = false;
            eng.pending_audio_links.clear();
            return -1;
        }
        // SAFETY: caller guarantees `samples` points to `sample_count` valid `i16` values.
        let pcm = unsafe { std::slice::from_raw_parts(samples, sample_count) };
        let label = cstr_to_str(label_utf8).unwrap_or("Lecture Audio");
        let wav = swiftnote_core::build_wav_pcm16(sample_rate, channels, pcm);
        let clip_id = eng.doc.add_audio_clip(label, started_at_ms, wav);
        let pending = std::mem::take(&mut eng.pending_audio_links);
        for (pid, sid, off_ms) in pending {
            eng.doc.add_audio_link(pid, sid, clip_id.clone(), off_ms);
        }
        eng.audio_recording_active = false;
        eng.mark_doc_mutated();
        (eng.doc.audio_clips.len().saturating_sub(1)) as i32
    })
}

#[no_mangle]
pub extern "C" fn sn_audio_clip_count(engine: *const SnEngine) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return 0;
        };
        eng.doc.audio_clips.len()
    })
}

#[no_mangle]
pub extern "C" fn sn_audio_get_clip_info(
    engine: *const SnEngine,
    index: usize,
    out_info: *mut SnAudioClipInfo,
    out_label: *mut c_char,
    label_cap: usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes valid pointers (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return false;
        };
        let Some(clip) = eng.doc.audio_clips.get(index) else {
            return false;
        };
        if let Some(out) = unsafe { out_info.as_mut() } {
            *out = SnAudioClipInfo {
                started_at_ms: clip.started_at_ms,
                duration_ms: clip.duration_ms,
                byte_len: clip.wav_bytes.len(),
            };
        }
        SnEngine::copy_str_to_c(&clip.label, out_label, label_cap);
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_audio_get_clip_wav_bytes(
    engine: *const SnEngine,
    index: usize,
    out_ptr: *mut *const u8,
    out_len: *mut usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes valid pointers (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return false;
        };
        let Some(clip) = eng.doc.audio_clips.get(index) else {
            return false;
        };
        if let Some(p) = unsafe { out_ptr.as_mut() } {
            *p = clip.wav_bytes.as_ptr();
        }
        if let Some(l) = unsafe { out_len.as_mut() } {
            *l = clip.wav_bytes.len();
        }
        true
    })
}

#[no_mangle]
pub extern "C" fn sn_audio_set_playback_highlight(
    engine: *mut SnEngine,
    active: bool,
    clip_index: usize,
    playhead_ms: u64,
) {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return;
        };
        if active {
            if let Some(clip) = eng.doc.audio_clips.get(clip_index) {
                eng.audio_playback_active = true;
                eng.audio_playback_clip_id = clip.id.clone();
                eng.audio_playback_ms = playhead_ms;
                return;
            }
        }
        eng.audio_playback_active = false;
        eng.audio_playback_clip_id.clear();
        eng.audio_playback_ms = 0;
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_search(engine: *mut SnEngine, query_utf8: *const c_char) -> usize {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes a valid aligned pointer (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_mut() }) else {
            return 0;
        };
        let query = cstr_to_str(query_utf8).unwrap_or("");
        eng.search_hits_cache = swiftnote_render::search_document(&eng.doc, query, 200);
        eng.search_hits_cache.len()
    })
}

#[no_mangle]
pub extern "C" fn sn_doc_search_get_hit(
    engine: *const SnEngine,
    index: usize,
    out_hit: *mut SnSearchHit,
    out_snippet: *mut c_char,
    snippet_cap: usize,
) -> bool {
    ffi_guard(|| {
        // SAFETY: C-ABI caller passes valid pointers (or null, checked immediately).
        let Some(eng) = (unsafe { engine.as_ref() }) else {
            return false;
        };
        let Some(hit) = eng.search_hits_cache.get(index) else {
            return false;
        };
        if let Some(out) = unsafe { out_hit.as_mut() } {
            *out = SnSearchHit {
                page_index: hit.page_index,
                entity_id: hit.entity_id,
                is_pdf: hit.is_pdf,
            };
        }
        SnEngine::copy_str_to_c(&hit.snippet, out_snippet, snippet_cap);
        true
    })
}
