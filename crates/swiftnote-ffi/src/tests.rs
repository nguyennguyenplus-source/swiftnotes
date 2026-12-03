#![allow(unsafe_code, clippy::unwrap_used, clippy::expect_used)]

use std::ffi::{c_char, c_void, CStr};

use swiftnote_core::{load_swnote, ShapeKind};

use crate::engine::SnEngine;
use crate::guard::ffi_guard;
use crate::*;

#[test]
fn ffi_v04_features_hold_shape_blackboard_images_slots_and_settings() {
    let eng = sn_engine_new();
    assert!(!eng.is_null());

    // Dynamic pen slots: 5 defaults, add up to 10 max, then remove cleanly
    let mut ts = SnToolState::default();
    sn_tool_get_state(eng, &mut ts);
    assert_eq!(ts.pen_slot_count, 5);
    let extra = SnBrushStyle {
        kind: SN_BRUSH_PEN,
        color: SnColor {
            r: 0x2E,
            g: 0x7D,
            b: 0x32,
            a: 255,
        },
        width: 3.0,
        pressure_sensitivity: 0.6,
        nib_angle_rad: 0.0,
        pattern: SN_PATTERN_DASHED,
    };
    assert_eq!(sn_tool_add_pen_slot(eng, extra), 5);
    assert!(sn_tool_remove_pen_slot(eng, 5));

    // Non-Destructive Blackboard color mapping preserves chromatic red & inverts black
    let mapped_black = sn_color_blackboard_map(SnColor {
        r: 24,
        g: 24,
        b: 27,
        a: 255,
    });
    assert!(mapped_black.r > 210 && mapped_black.g > 210 && mapped_black.b > 210);
    let mapped_red = sn_color_blackboard_map(SnColor {
        r: 224,
        g: 47,
        b: 58,
        a: 255,
    });
    assert!(mapped_red.r > 200 && mapped_red.g < 120);

    // Hold-to-Shape on a hand-drawn straight line
    let start = SnInputSample {
        canvas_x: -100.0,
        canvas_y: 120.0,
        pressure: 0.6,
        tilt_x: 0.0,
        tilt_y: 0.0,
        timestamp_ms: 10,
    };
    assert_eq!(sn_ink_begin(eng, start, false), 0);
    let pts: Vec<SnInputSample> = (1u32..=12u32)
        .map(|i| SnInputSample {
            canvas_x: -100.0 + f64::from(i) * 18.0,
            canvas_y: 120.0 + if i % 2 == 0 { 1.2 } else { -1.2 },
            pressure: 0.6,
            tilt_x: 0.0,
            tilt_y: 0.0,
            timestamp_ms: 10 + u64::from(i) * 8,
        })
        .collect();
    assert!(sn_ink_push_samples(eng, pts.as_ptr(), pts.len(), false));
    assert!(sn_ink_try_hold_shape(eng));
    let commit = sn_ink_end(eng, false);
    assert!(commit.committed);

    // Lossless clipboard RGBA paste with CF_DIB alpha=0 bug auto-repaired + PNG roundtrip
    let dib_rgba = vec![
        20u8, 140, 240, 0, 240, 60, 80, 0, 40, 200, 90, 0, 250, 220, 40, 0,
    ];
    let img_id = sn_image_paste_rgba(eng, 0, 0.0, 200.0, 2, 2, dib_rgba.as_ptr(), dib_rgba.len());
    assert!(img_id > 0);
    assert_eq!(sn_page_image_count(eng, 0), 1);

    let mut decoded = vec![0u8; 16];
    let mut dw = 0u32;
    let mut dh = 0u32;
    assert_eq!(
        sn_page_decode_image_rgba(eng, 0, img_id, &mut dw, &mut dh, decoded.as_mut_ptr(), 16),
        16
    );
    assert_eq!((dw, dh), (2, 2));
    assert_eq!(decoded[3], 255); // Alpha repaired!

    // Dual Export (Blackboard preview) + reload retains strokes AND images untouched
    let tmp = std::env::temp_dir().join("swiftnote_s_v04_roundtrip.png");
    let cpath = std::ffi::CString::new(tmp.to_str().unwrap()).unwrap();
    assert!(sn_doc_save_png_themed(eng, cpath.as_ptr(), 1.5, true));
    assert!(sn_doc_load_png(eng, cpath.as_ptr()));
    assert_eq!(sn_page_image_count(eng, 0), 1);
    let mut pi = SnPageInfo::default();
    assert!(sn_doc_get_page_info(eng, 0, &mut pi));
    // Hold-to-Shape in v0.7.0 commits a live editable ShapeEntity!
    assert_eq!(pi.shape_count, 1);

    let _ = std::fs::remove_file(tmp);
    sn_engine_free(eng);
}

#[test]
fn ffi_v07_shapes_text_multiselect_crop_and_pencil_eraser() {
    let eng = sn_engine_new();
    assert!(!eng.is_null());

    // 1. Create Cube3D + TextBox
    let cube_view = SnShapeView {
        kind: ShapeKind::Cube3D as u32,
        x: 100.0,
        y: 100.0,
        width: 140.0,
        height: 140.0,
        stroke_color: SnColor {
            r: 24,
            g: 24,
            b: 27,
            a: 255,
        },
        stroke_width: 2.0,
        opacity: 1.0,
        param_x: 0.28,
        param_y: -0.24,
        ..Default::default()
    };
    let cube_id = sn_shape_create(eng, 0, cube_view, true);
    assert!(cube_id > 0);
    assert_eq!(sn_page_shape_count(eng, 0), 1);

    let mut edges = [SnShapeEdge::default(); 16];
    let edge_cnt = sn_shape_compute_local_edges(
        ShapeKind::Cube3D as u32,
        140.0,
        140.0,
        0.0,
        0.28,
        -0.24,
        edges.as_mut_ptr(),
        16,
    );
    assert_eq!(edge_cnt, 12);
    assert_eq!(edges[..12].iter().filter(|e| e.dashed).count(), 3);

    let font = std::ffi::CString::new("Plus Jakarta Sans").unwrap();
    let txt_id = sn_text_create(
        eng,
        0,
        100.0,
        280.0,
        220.0,
        40.0,
        SnColor {
            r: 24,
            g: 24,
            b: 27,
            a: 255,
        },
        font.as_ptr(),
        18.0,
    );
    assert!(txt_id > 0);
    let content = std::ffi::CString::new("Hình lập phương 3D").unwrap();
    assert!(sn_text_set_content(
        eng,
        0,
        txt_id,
        content.as_ptr(),
        40.0,
        true
    ));

    // 2. Strict Full-Containment Square Select + Additive Multi-Select + Group Transform/Recolor
    let mut sel = SnSelectionInfo::default();
    // Partial overlap on Cube (100..240, 100..220) must NOT select it!
    let n_partial = sn_select_rect(
        eng,
        SnRect {
            min_x: -408.0 + 80.0,
            min_y: 80.0,
            max_x: -408.0 + 180.0,
            max_y: 250.0,
        },
        false,
    );
    assert_eq!(n_partial, 0);

    // Full containment selects Cube cleanly!
    let n_sel = sn_select_rect(
        eng,
        SnRect {
            min_x: -408.0 + 80.0,
            min_y: 80.0,
            max_x: -408.0 + 260.0,
            max_y: 250.0,
        },
        false,
    );
    assert_eq!(n_sel, 1); // Cube selected
                          // Additive click on TextBox adds it without dropping Cube!
    assert!(sn_select_point(eng, -408.0 + 150.0, 295.0, true));
    assert!(sn_selection_get_info(eng, &mut sel));
    assert_eq!(sel.shape_count, 1);
    assert_eq!(sel.text_count, 1);
    assert_eq!(sel.single_kind, SN_SEL_MULTI);

    // Group scale + recolor works atomically and Undo restores!
    assert!(sn_selection_transform_begin(eng));
    let tr = sn_selection_transform_update(eng, 150.0, 200.0, 1.25, 1.25, 0.25);
    assert!(tr.changed);
    let te = sn_selection_transform_end(eng);
    assert!(te.changed);
    let rc = sn_selection_set_color(
        eng,
        SnColor {
            r: 220,
            g: 40,
            b: 50,
            a: 255,
        },
    );
    assert!(rc.changed);
    assert!(sn_undo(eng).changed); // Undo recolor
    assert!(sn_undo(eng).changed); // Undo group transform

    // 3. Segment Eraser on ShapeEntity splits it AND Ctrl+Z restores parametric Cube3D!
    sn_tool_set_eraser_mode(eng, SN_ERASER_SEGMENT_MEDIUM);
    sn_tool_set_eraser_pencil_only(eng, true);
    // With Pencil-Only ON, erasing Cube3D must NOT touch it!
    sn_erase_begin(eng, -408.0 + 150.0, 134.0, false);
    let r_ignored = sn_erase_end(eng);
    assert!(!r_ignored.erased_any);
    assert_eq!(sn_page_shape_count(eng, 0), 1);

    // With Pencil-Only OFF, Segment Eraser splits Cube3D into strokes, and Undo restores Cube3D!
    sn_tool_set_eraser_pencil_only(eng, false);
    sn_erase_begin(eng, -408.0 + 150.0, 134.0, false);
    sn_erase_move(eng, -408.0 + 150.0, 136.0, false);
    let r_erased = sn_erase_end(eng);
    assert!(r_erased.erased_any);
    assert_eq!(sn_page_shape_count(eng, 0), 0);
    let mut pi = SnPageInfo::default();
    assert!(sn_doc_get_page_info(eng, 0, &mut pi));
    assert!(pi.stroke_count >= 11);

    // Undo restores the intact Cube3D!
    let u = sn_undo(eng);
    assert!(u.changed);
    assert_eq!(sn_page_shape_count(eng, 0), 1);

    sn_engine_free(eng);
}

#[test]
fn ffi_page_mutations_preserve_pdf_vault_and_bump_doc_rev() {
    let tmp_pdf = std::env::temp_dir().join("swiftnote_ffi_pdf_vault_test.pdf");
    let fake_pdf = b"%PDF-1.4\n1 0 obj <<>> endobj\n%%EOF\n";
    std::fs::write(&tmp_pdf, fake_pdf).unwrap();

    let eng = sn_engine_new();
    let title_c = std::ffi::CString::new("Lecture PDF").unwrap();
    sn_doc_begin_pdf_import(eng, title_c.as_ptr());

    let pdf_path_c = std::ffi::CString::new(tmp_pdf.to_string_lossy().as_ref()).unwrap();
    let mut sha_buf = [0 as c_char; 96];
    assert!(sn_doc_embed_pdf_file(
        eng,
        pdf_path_c.as_ptr(),
        sha_buf.as_mut_ptr(),
        sha_buf.len()
    ));
    assert!(sn_doc_append_lazy_pdf_page(
        eng,
        0,
        sha_buf.as_ptr(),
        0,
        595.28,
        841.89
    ));

    let get_rev = |e: *const SnEngine| {
        let mut ts = SnToolState::default();
        sn_tool_get_state(e, &mut ts);
        ts.doc_rev
    };
    let assert_pdf_intact = |e: *const SnEngine| {
        let mut ptr: *const u8 = std::ptr::null();
        let mut len: usize = 0;
        assert!(sn_doc_get_pdf_asset_bytes(
            e,
            sha_buf.as_ptr(),
            &mut ptr,
            &mut len
        ));
        assert_eq!(len, fake_pdf.len());
        assert!(!ptr.is_null());
    };

    let mut prev_rev = get_rev(eng);
    let r_title = std::ffi::CString::new("Renamed Lecture").unwrap();
    sn_doc_set_title(eng, r_title.as_ptr());
    assert!(get_rev(eng) > prev_rev, "set_title must bump doc_rev");
    prev_rev = get_rev(eng);

    assert_eq!(sn_doc_add_page(eng), 1);
    assert!(get_rev(eng) > prev_rev, "add_page must bump doc_rev");
    assert_pdf_intact(eng);
    prev_rev = get_rev(eng);

    assert_eq!(sn_doc_duplicate_page(eng, 0), 1);
    assert!(get_rev(eng) > prev_rev, "duplicate_page must bump doc_rev");
    assert_pdf_intact(eng);
    prev_rev = get_rev(eng);

    assert!(sn_doc_move_page(eng, 1, 0));
    assert!(get_rev(eng) > prev_rev, "move_page must bump doc_rev");
    assert_pdf_intact(eng);
    prev_rev = get_rev(eng);

    assert!(sn_doc_delete_page(eng, 1));
    assert!(get_rev(eng) > prev_rev, "delete_page must bump doc_rev");
    assert_pdf_intact(eng);

    sn_engine_free(eng);
    let _ = std::fs::remove_file(&tmp_pdf);
}

#[test]
fn ffi_autosave_serializes_with_manual_save_and_surfaces_errors() {
    let dir = std::env::temp_dir().join(format!(
        "swiftnote_ffi_autosave_test_{}",
        std::process::id()
    ));
    let _ = std::fs::remove_dir_all(&dir);
    std::fs::create_dir_all(&dir).unwrap();
    let target_path = dir.join("note.swnote");
    let target_c = std::ffi::CString::new(target_path.to_string_lossy().as_ref()).unwrap();

    let eng = sn_engine_new();

    // 1. Enqueue background autosave on rev with 1 page, then immediately add a 2nd page and Ctrl+S!
    let old_title = std::ffi::CString::new("Old Rev").unwrap();
    sn_doc_set_title(eng, old_title.as_ptr());
    assert!(sn_autosave_enqueue(eng, target_c.as_ptr(), false));

    let new_title = std::ffi::CString::new("Newest Manual Save").unwrap();
    sn_doc_set_title(eng, new_title.as_ptr());
    assert_eq!(sn_doc_add_page(eng), 1);
    assert!(sn_doc_save_swnote(eng, target_c.as_ptr()));
    sn_autosave_flush(eng);

    // Disk MUST contain the newer manual save (never rolled back by earlier autosave!)
    let on_disk = load_swnote(&target_path).unwrap();
    assert_eq!(on_disk.title, "Newest Manual Save");
    assert_eq!(on_disk.pages().len(), 2);

    // 2. Enqueue autosave to an invalid target (an existing directory path) -> must report failure + error message!
    let dir_c = std::ffi::CString::new(dir.to_string_lossy().as_ref()).unwrap();
    assert!(sn_autosave_enqueue(eng, dir_c.as_ptr(), false));
    sn_autosave_flush(eng);

    let mut saving = true;
    let mut saved_rev = 0_u64;
    let mut was_draft = false;
    let mut failed = false;
    sn_autosave_get_status(
        eng,
        &mut saving,
        &mut saved_rev,
        &mut was_draft,
        &mut failed,
    );
    assert!(!saving);
    assert!(failed, "autosave to directory path must report failed=true");

    let mut err_buf = [0 as c_char; 256];
    let err_len = sn_autosave_last_error(eng, err_buf.as_mut_ptr(), err_buf.len());
    assert!(
        err_len > 0,
        "sn_autosave_last_error must return a non-empty diagnostic message"
    );

    // 3. Subsequent retry to valid path clears failure state & error string!
    assert!(sn_autosave_enqueue(eng, target_c.as_ptr(), false));
    sn_autosave_flush(eng);
    sn_autosave_get_status(
        eng,
        &mut saving,
        &mut saved_rev,
        &mut was_draft,
        &mut failed,
    );
    assert!(!saving);
    assert!(!failed, "retry to valid path must clear failed flag");
    assert_eq!(
        sn_autosave_last_error(eng, err_buf.as_mut_ptr(), err_buf.len()),
        0
    );

    sn_engine_free(eng);
    let _ = std::fs::remove_dir_all(&dir);
}

#[test]
fn ffi_copy_str_to_c_preserves_valid_utf8_on_vietnamese_truncation() {
    let sample = "Toán học giải tích 3D — Nguyễn Văn Ánh (Đà Nẵng)";
    let full_len = sample.len();
    for cap in 1..=(full_len + 4) {
        let mut buf = vec![0x7F_u8 as c_char; cap];
        let reported = SnEngine::copy_str_to_c(sample, buf.as_mut_ptr(), cap);
        assert_eq!(reported, full_len);
        let cstr = unsafe { CStr::from_ptr(buf.as_ptr()) };
        let decoded = cstr
            .to_str()
            .expect("truncated C string must always remain valid UTF-8");
        assert!(
            sample.starts_with(decoded),
            "cap={cap}: decoded={decoded:?} is not a prefix of sample"
        );
        assert!(decoded.len() < cap);
    }
}

#[test]
fn ffi_panic_guard_converts_panic_to_last_error_without_abort() {
    let eng = sn_engine_new();

    let res: bool = ffi_guard(|| {
        panic!("simulated internal invariant breach");
    });
    assert!(!res);

    let mut err_buf = [0 as c_char; 256];
    let n = sn_last_error(eng, err_buf.as_mut_ptr(), err_buf.len());
    assert!(n > 0);
    let msg = unsafe { CStr::from_ptr(err_buf.as_ptr()) }
        .to_str()
        .unwrap();
    assert!(
        msg.contains("simulated internal invariant breach"),
        "expected panic message in sn_last_error, got: {msg:?}"
    );

    // Next clean FFI call clears thread-local panic slot.
    assert_eq!(sn_doc_page_count(eng), 1);
    assert_eq!(sn_last_error(eng, err_buf.as_mut_ptr(), err_buf.len()), 0);

    sn_engine_free(eng);
}

#[test]
fn ffi_embed_pdf_bytes_and_vietnamese_swnote_path_roundtrip() {
    let dir = std::env::temp_dir()
        .join(format!("swiftnote_vi_test_{}", std::process::id()))
        .join("Thư mục Tiếng Việt");
    let _ = std::fs::remove_dir_all(&dir);
    let note_path = dir.join("Bài giảng Giải tích 1.swnote");
    let note_c = std::ffi::CString::new(note_path.to_string_lossy().as_ref()).unwrap();

    let fake_pdf = b"%PDF-1.4\n1 0 obj <<>> endobj\n%%EOF\n";
    let eng = sn_engine_new();
    let title_c = std::ffi::CString::new("Bài giảng Giải tích").unwrap();
    sn_doc_begin_pdf_import(eng, title_c.as_ptr());

    let fname_c = std::ffi::CString::new("Giải tích.pdf").unwrap();
    let mut sha_buf = [0 as c_char; 96];
    assert!(sn_doc_embed_pdf_bytes(
        eng,
        fname_c.as_ptr(),
        fake_pdf.as_ptr(),
        fake_pdf.len(),
        sha_buf.as_mut_ptr(),
        sha_buf.len()
    ));
    assert!(sn_doc_append_lazy_pdf_page(
        eng,
        0,
        sha_buf.as_ptr(),
        0,
        595.28,
        841.89
    ));
    assert!(sn_doc_save_swnote(eng, note_c.as_ptr()));
    assert!(note_path.exists());

    let eng2 = sn_engine_new();
    assert!(sn_doc_load_swnote(eng2, note_c.as_ptr()));
    let mut ptr: *const u8 = std::ptr::null();
    let mut len: usize = 0;
    assert!(sn_doc_get_pdf_asset_bytes(
        eng2,
        sha_buf.as_ptr(),
        &mut ptr,
        &mut len
    ));
    assert_eq!(len, fake_pdf.len());

    sn_engine_free(eng);
    sn_engine_free(eng2);
    let _ = std::fs::remove_dir_all(dir.parent().unwrap());
}

#[test]
fn ffi_stroke_meta_one_pass_and_fast_image_size_query() {
    let eng = sn_engine_new();
    let start = SnInputSample {
        canvas_x: -300.0,
        canvas_y: 40.0,
        pressure: 0.6,
        tilt_x: 0.0,
        tilt_y: 0.0,
        timestamp_ms: 10,
    };
    assert_eq!(sn_ink_begin(eng, start, false), 0);
    let samples = [
        SnInputSample {
            canvas_x: -260.0,
            canvas_y: 80.0,
            pressure: 0.7,
            tilt_x: 0.0,
            tilt_y: 0.0,
            timestamp_ms: 20,
        },
        SnInputSample {
            canvas_x: -220.0,
            canvas_y: 120.0,
            pressure: 0.8,
            tilt_x: 0.0,
            tilt_y: 0.0,
            timestamp_ms: 30,
        },
    ];
    assert!(sn_ink_push_samples(
        eng,
        samples.as_ptr(),
        samples.len(),
        false
    ));
    let committed = sn_ink_end(eng, false);
    assert!(committed.committed);

    let mut meta_seen: Vec<(u64, usize, bool)> = Vec::new();
    extern "C" fn collect_meta(view: *const SnStrokeView, ud: *mut c_void) {
        let v = unsafe { &*view };
        let out = unsafe { &mut *(ud as *mut Vec<(u64, usize, bool)>) };
        out.push((v.id, v.point_count, v.points.is_null()));
    }
    let q = SnRect {
        min_x: 0.0,
        min_y: 0.0,
        max_x: 820.0,
        max_y: 1060.0,
    };
    sn_page_for_each_stroke_meta_in_rect(
        eng,
        0,
        q,
        Some(collect_meta),
        (&mut meta_seen as *mut Vec<(u64, usize, bool)>).cast::<c_void>(),
    );
    assert_eq!(meta_seen.len(), 1);
    assert_eq!(meta_seen[0].0, committed.stroke_id);
    assert!(meta_seen[0].1 >= 2);
    assert!(meta_seen[0].2, "meta pass must pass null points pointer");

    // Fast metadata-only image decode query
    let rgba = [120u8; 4 * 4 * 4];
    let img_id = sn_image_paste_rgba(eng, 0, 200.0, 200.0, 4, 4, rgba.as_ptr(), rgba.len());
    assert!(img_id > 0);
    let mut w = 0u32;
    let mut h = 0u32;
    let bytes_needed =
        sn_page_decode_image_rgba(eng, 0, img_id, &mut w, &mut h, std::ptr::null_mut(), 0);
    assert_eq!((w, h, bytes_needed), (4, 4, 64));

    sn_engine_free(eng);
}

#[test]
fn ffi_abi_version_and_layout_match_rust_sizes() {
    assert_eq!(sn_abi_version(), SN_ABI_VERSION);
    let mut layout = SnAbiLayout::default();
    sn_abi_layout(&mut layout);
    assert_eq!(layout, SnAbiLayout::current());
    assert_eq!(layout.abi_version, SN_ABI_VERSION);
    assert_eq!(layout.struct_count, 25);
    assert!(layout.sz_rect > 0);
    assert!(layout.sz_tool_state > 0);
    assert!(layout.sz_vault_settings > 0);
    assert!(layout.sz_library_entry > 0);
    assert!(layout.sz_outline_item > 0);
    assert!(layout.sz_ink_prefs > 0);
    assert!(layout.sz_search_hit > 0);
    assert!(layout.sz_audio_clip_info > 0);
    assert!(layout.sz_ui_prefs > 0);
}

#[test]
fn ffi_v085_multi_entity_spacer_and_new_paper_templates() {
    let eng = sn_engine_new();
    assert!(!eng.is_null());

    // 1. Isometric & Music paper templates roundtrip cleanly with custom spacing
    let white = SnColor {
        r: 255,
        g: 255,
        b: 255,
        a: 255,
    };
    sn_doc_set_page_paper(eng, 0, SN_PAPER_ISOMETRIC, 42.0, white);
    let mut pi = SnPageInfo::default();
    assert!(sn_doc_get_page_info(eng, 0, &mut pi));
    assert_eq!(pi.template_kind, SN_PAPER_ISOMETRIC);
    assert!((pi.template_spacing - 42.0).abs() < 1e-6);

    sn_doc_set_page_paper(eng, 0, SN_PAPER_MUSIC, 28.0, white);
    assert!(sn_doc_get_page_info(eng, 0, &mut pi));
    assert_eq!(pi.template_kind, SN_PAPER_MUSIC);
    assert!((pi.template_spacing - 28.0).abs() < 1e-6);

    // 2. Add a Shape, TextBox, and unlocked Image below y = 180
    let shape_id = sn_shape_create(
        eng,
        0,
        SnShapeView {
            kind: ShapeKind::Rectangle as u32,
            x: 120.0,
            y: 220.0,
            width: 100.0,
            height: 60.0,
            stroke_color: SnColor {
                r: 0,
                g: 0,
                b: 0,
                a: 255,
            },
            stroke_width: 2.0,
            opacity: 1.0,
            ..Default::default()
        },
        false,
    );
    assert!(shape_id > 0);

    let font = std::ffi::CString::new("Plus Jakarta Sans").unwrap();
    let text_id = sn_text_create(
        eng,
        0,
        120.0,
        320.0,
        200.0,
        40.0,
        SnColor {
            r: 0,
            g: 0,
            b: 0,
            a: 255,
        },
        font.as_ptr(),
        18.0,
    );
    assert!(text_id > 0);

    let rgba = [200u8; 4 * 4 * 4];
    let img_id = sn_image_paste_rgba(eng, 0, 120.0, 420.0, 4, 4, rgba.as_ptr(), rgba.len());
    assert!(img_id > 0);
    let mut iv_before = SnImageView::default();
    assert!(sn_page_get_image(eng, 0, 0, &mut iv_before));
    let orig_img_y = iv_before.y;

    // 3. Apply Vertical Spacer shift (+80 px below y = 200) -> all 3 entities move down together!
    let dr = sn_spacer_shift(eng, 0, 200.0, 80.0);
    assert!(dr.changed);

    let mut sv = SnShapeView::default();
    assert!(sn_page_get_shape_by_id(eng, 0, shape_id, &mut sv));
    assert!((sv.y - 300.0).abs() < 1e-3);

    let mut tv = SnTextView::default();
    assert!(sn_page_get_text_by_id(eng, 0, text_id, &mut tv));
    assert!((tv.y - 400.0).abs() < 1e-3);

    let mut iv = SnImageView::default();
    assert!(sn_page_get_image(eng, 0, 0, &mut iv));
    assert!((iv.y - (orig_img_y + 80.0)).abs() < 1e-3);

    // 4. Single Ctrl+Z atomically restores ALL shifted layers!
    let undo_res = sn_undo(eng);
    assert!(undo_res.changed);
    assert!(sn_page_get_shape_by_id(eng, 0, shape_id, &mut sv));
    assert!((sv.y - 220.0).abs() < 1e-3);
    assert!(sn_page_get_text_by_id(eng, 0, text_id, &mut tv));
    assert!((tv.y - 320.0).abs() < 1e-3);
    assert!(sn_page_get_image(eng, 0, 0, &mut iv));
    assert!((iv.y - orig_img_y).abs() < 1e-3);

    sn_engine_free(eng);
}

#[test]
fn ffi_v08_e2ee_vault_library_and_autosave_roundtrip() {
    let eng = sn_engine_new();
    assert!(!eng.is_null());

    let vault_dir = std::env::temp_dir().join("swiftnote_v08_ffi_vault");
    let _ = std::fs::remove_dir_all(&vault_dir);
    std::fs::create_dir_all(&vault_dir).unwrap();

    let c_dir = std::ffi::CString::new(vault_dir.to_str().unwrap()).unwrap();
    assert!(sn_vault_set_dir(eng, c_dir.as_ptr()));
    assert!(sn_vault_refresh_cloud_folders(eng) >= 1);

    // Enable E2EE encryption on the active document
    assert!(!sn_doc_is_encrypted(eng));
    let c_pass = std::ffi::CString::new("ResearchLab#2026").unwrap();
    let mut rec_buf = [0 as c_char; 64];
    assert!(sn_doc_enable_encryption(
        eng,
        c_pass.as_ptr(),
        rec_buf.as_mut_ptr(),
        rec_buf.len()
    ));
    assert!(sn_doc_is_encrypted(eng));
    let rec_key = unsafe { CStr::from_ptr(rec_buf.as_ptr()) }
        .to_str()
        .unwrap()
        .to_string();
    assert_eq!(rec_key.len(), 39);

    // Save encrypted note into the vault via background Auto-Save
    let note_path = vault_dir.join("Nghiên cứu Mật mã.swnote");
    let c_note = std::ffi::CString::new(note_path.to_str().unwrap()).unwrap();
    assert!(sn_autosave_enqueue(eng, c_note.as_ptr(), false));
    sn_autosave_flush(eng);
    assert!(sn_swnote_file_is_encrypted(c_note.as_ptr()));

    // Library scan with Vietnamese accent-insensitive query ("mat ma") finds it as encrypted!
    let c_query = std::ffi::CString::new("mat ma").unwrap();
    let count = sn_library_scan(eng, c_query.as_ptr(), SN_LIB_FILTER_ENCRYPTED);
    assert_eq!(count, 1);
    let mut entry = SnLibraryEntry::default();
    let mut path_buf = [0 as c_char; 512];
    let mut title_buf = [0 as c_char; 256];
    assert!(sn_library_get_entry(
        eng,
        0,
        &mut entry,
        path_buf.as_mut_ptr(),
        path_buf.len(),
        title_buf.as_mut_ptr(),
        title_buf.len()
    ));
    assert!(entry.encrypted);
    assert!(!entry.pinned);

    // Pin toggle works and persists across scan
    assert!(sn_library_toggle_pin(eng, c_note.as_ptr()));
    assert_eq!(
        sn_library_scan(eng, c_query.as_ptr(), SN_LIB_FILTER_PINNED),
        1
    );

    // Lock & close wipes active session, then unlock with Recovery Key restores it!
    sn_doc_lock_and_close(eng);
    assert!(!sn_doc_is_encrypted(eng));

    let c_rec = std::ffi::CString::new(rec_key).unwrap();
    assert!(sn_doc_load_swnote_recovery(
        eng,
        c_note.as_ptr(),
        c_rec.as_ptr()
    ));
    assert!(sn_doc_is_encrypted(eng));

    let _ = std::fs::remove_dir_all(&vault_dir);
    sn_engine_free(eng);
}

#[test]
fn ffi_v090_ink_prefs_prediction_scribble_erase_and_search() {
    let eng = sn_engine_new();
    assert!(!eng.is_null());

    // 1. ABI layout check
    let mut layout = SnAbiLayout::default();
    sn_abi_layout(&mut layout);
    assert_eq!(layout.abi_version, SN_ABI_VERSION);
    assert_eq!(layout.struct_count, 25);
    assert_eq!(layout.sz_ink_prefs, std::mem::size_of::<SnInkPrefs>());
    assert_eq!(layout.sz_search_hit, std::mem::size_of::<SnSearchHit>());
    assert_eq!(
        layout.sz_audio_clip_info,
        std::mem::size_of::<SnAudioClipInfo>()
    );

    // 2. Ink prefs roundtrip + gamma clamping
    let mut prefs = SnInkPrefs::default();
    sn_ink_prefs_get(eng, &mut prefs);
    assert!(prefs.nib_prediction_enabled);
    assert!(!prefs.scribble_erase_enabled);
    assert!(!prefs.laser_spotlight);
    assert!((prefs.pressure_gamma - 1.0).abs() < 1e-4);

    prefs.scribble_erase_enabled = true;
    prefs.laser_spotlight = true;
    prefs.pressure_gamma = 1.65;
    sn_ink_prefs_set(eng, prefs);

    let mut prefs2 = SnInkPrefs::default();
    sn_ink_prefs_get(eng, &mut prefs2);
    assert!(prefs2.scribble_erase_enabled);
    assert!(prefs2.laser_spotlight);
    assert!((prefs2.pressure_gamma - 1.65).abs() < 1e-4);

    // 3. Draw a base stroke, verify Nib Prediction extends wet view without mutating committed points
    let mut p0 = SnInputSample {
        canvas_x: 100.0,
        canvas_y: 120.0,
        pressure: 0.6,
        tilt_x: 0.0,
        tilt_y: 0.0,
        timestamp_ms: 1000,
    };
    assert_eq!(sn_ink_begin(eng, p0, false), 0);
    let mut samples = Vec::new();
    for i in 1..=8 {
        samples.push(SnInputSample {
            canvas_x: 100.0 + (i as f64) * 14.0,
            canvas_y: 120.0,
            pressure: 0.6,
            tilt_x: 0.0,
            tilt_y: 0.0,
            timestamp_ms: 1000 + (i as u64) * 8,
        });
    }
    assert!(sn_ink_push_samples(
        eng,
        samples.as_ptr(),
        samples.len(),
        false
    ));
    let mut wet_view = SnStrokeView {
        id: 0,
        style: SnBrushStyle::default(),
        bounds: SnRect::default(),
        points: std::ptr::null(),
        point_count: 0,
        selected: false,
    };
    let mut wet_pidx = -1;
    assert!(sn_ink_get_wet(eng, &mut wet_pidx, &mut wet_view));
    assert!(wet_view.point_count >= 2);
    let commit = sn_ink_end(eng, false);
    assert!(commit.committed);
    assert!(commit.stroke_id > 0);
    let page_strokes = |e: *const SnEngine| {
        let mut pinfo = SnPageInfo::default();
        assert!(sn_doc_get_page_info(e, 0, &mut pinfo));
        pinfo.stroke_count
    };
    assert_eq!(page_strokes(eng), 1);

    // 4. Scribble-to-Erase zig-zag over that stroke erases it atomically (1 Undo step)!
    sn_tool_set_stabilizer(eng, SN_STABILIZER_NONE);
    p0.canvas_x = 110.0;
    p0.canvas_y = 115.0;
    p0.timestamp_ms = 2000;
    assert_eq!(sn_ink_begin(eng, p0, false), 0);
    let mut zig = Vec::new();
    for i in 1..=28 {
        let dir = if i % 2 == 0 { 1.0 } else { -1.0 };
        zig.push(SnInputSample {
            canvas_x: 150.0 + dir * 32.0,
            canvas_y: 112.0 + (i as f64) * 0.8,
            pressure: 0.65,
            tilt_x: 0.0,
            tilt_y: 0.0,
            timestamp_ms: 2000 + (i as u64) * 12,
        });
    }
    assert!(sn_ink_push_samples(eng, zig.as_ptr(), zig.len(), false));
    let scribble_res = sn_ink_end(eng, false);
    assert!(scribble_res.committed);
    assert_eq!(
        scribble_res.stroke_id, 0,
        "scribble erase commits stroke_id=0"
    );
    assert_eq!(page_strokes(eng), 0, "target stroke must be erased");

    // Undo restores the erased stroke in a single step!
    let undo_res = sn_undo(eng);
    assert!(undo_res.changed);
    assert_eq!(page_strokes(eng), 1);

    // 5. In-Document Vietnamese accent-insensitive search finds TextEntity
    let font = std::ffi::CString::new("Plus Jakarta Sans").unwrap();
    let tid = sn_text_create(
        eng,
        0,
        80.0,
        80.0,
        260.0,
        40.0,
        SnColor {
            r: 0,
            g: 0,
            b: 0,
            a: 255,
        },
        font.as_ptr(),
        18.0,
    );
    assert!(tid > 0);
    let txt = std::ffi::CString::new("Định lý Pythagoras và giải tích").unwrap();
    assert!(sn_text_set_content(eng, 0, tid, txt.as_ptr(), 40.0, true));

    let q = std::ffi::CString::new("giai tich").unwrap();
    assert_eq!(sn_doc_search(eng, q.as_ptr()), 1);
    let mut hit = SnSearchHit::default();
    let mut snip_buf = [0 as c_char; 128];
    assert!(sn_doc_search_get_hit(
        eng,
        0,
        &mut hit,
        snip_buf.as_mut_ptr(),
        snip_buf.len()
    ));
    assert_eq!(hit.page_index, 0);
    assert_eq!(hit.entity_id, tid);
    assert!(!hit.is_pdf);
    let snip = unsafe { CStr::from_ptr(snip_buf.as_ptr()) }
        .to_str()
        .unwrap();
    assert!(snip.contains("giải tích"));

    sn_engine_free(eng);
}

#[test]
fn ffi_v092_latex_render_audio_sync_and_swnote_roundtrip() {
    let eng = sn_engine_new();
    assert!(!eng.is_null());

    // 1. LaTeX auto-render toggle in SnInkPrefs + sn_page_get_text_rendered
    let mut prefs = SnInkPrefs::default();
    sn_ink_prefs_get(eng, &mut prefs);
    assert!(prefs.latex_auto_render);
    assert!(prefs.audio_ink_sync_highlight);

    let font = std::ffi::CString::new("Plus Jakarta Sans").unwrap();
    let tid = sn_text_create(
        eng,
        0,
        60.0,
        60.0,
        360.0,
        48.0,
        SnColor {
            r: 0,
            g: 0,
            b: 0,
            a: 255,
        },
        font.as_ptr(),
        18.0,
    );
    assert!(tid > 0);
    let raw_latex = std::ffi::CString::new(r"Tích phân: $$\int_0^\infty e^{-x^2} dx$$").unwrap();
    assert!(sn_text_set_content(
        eng,
        0,
        tid,
        raw_latex.as_ptr(),
        48.0,
        true
    ));

    let mut out_buf = [0 as c_char; 256];
    let n1 = sn_page_get_text_rendered(eng, 0, tid, out_buf.as_mut_ptr(), out_buf.len());
    assert!(n1 > 0);
    let rendered = unsafe { CStr::from_ptr(out_buf.as_ptr()) }
        .to_str()
        .unwrap();
    assert!(
        rendered.contains('∫'),
        "expected integral sign, got {rendered:?}"
    );
    assert!(
        rendered.contains('∞'),
        "expected infinity sign, got {rendered:?}"
    );
    assert!(!rendered.contains("$$"));

    // Turning latex_auto_render off returns raw LaTeX verbatim
    prefs.latex_auto_render = false;
    sn_ink_prefs_set(eng, prefs);
    let n2 = sn_page_get_text_rendered(eng, 0, tid, out_buf.as_mut_ptr(), out_buf.len());
    assert!(n2 > 0);
    let raw_back = unsafe { CStr::from_ptr(out_buf.as_ptr()) }
        .to_str()
        .unwrap();
    assert!(raw_back.contains(r"\int_0^\infty"));

    // 2. Audio Sync-to-Ink: record session -> draw stroke -> commit PCM16 -> save/load .swnote (plain & E2EE)
    sn_audio_set_recording_state(eng, true, 1000);
    let p0 = SnInputSample {
        canvas_x: -200.0,
        canvas_y: 120.0,
        pressure: 0.6,
        tilt_x: 0.0,
        tilt_y: 0.0,
        timestamp_ms: 1450,
    };
    assert_eq!(sn_ink_begin(eng, p0, false), 0);
    let samples = [
        SnInputSample {
            canvas_x: -160.0,
            canvas_y: 120.0,
            pressure: 0.6,
            tilt_x: 0.0,
            tilt_y: 0.0,
            timestamp_ms: 1480,
        },
        SnInputSample {
            canvas_x: -120.0,
            canvas_y: 120.0,
            pressure: 0.6,
            tilt_x: 0.0,
            tilt_y: 0.0,
            timestamp_ms: 1510,
        },
    ];
    assert!(sn_ink_push_samples(
        eng,
        samples.as_ptr(),
        samples.len(),
        false
    ));
    let commit = sn_ink_end(eng, false);
    assert!(commit.committed);
    assert!(commit.stroke_id > 0);

    // Commit 1 second of 16kHz mono PCM16 audio
    let pcm: Vec<i16> = (0..16_000).map(|i| ((i % 64) as i16) * 120).collect();
    let label = std::ffi::CString::new("Bài giảng 1").unwrap();
    let clip_idx = sn_audio_commit_clip_pcm16(
        eng,
        label.as_ptr(),
        16_000,
        1,
        pcm.as_ptr(),
        pcm.len(),
        1_700_000_000_000,
    );
    assert_eq!(clip_idx, 0);
    assert_eq!(sn_audio_clip_count(eng), 1);

    let mut info = SnAudioClipInfo::default();
    let mut lbl_buf = [0 as c_char; 64];
    assert!(sn_audio_get_clip_info(
        eng,
        0,
        &mut info,
        lbl_buf.as_mut_ptr(),
        lbl_buf.len()
    ));
    assert_eq!(info.started_at_ms, 1_700_000_000_000);
    assert_eq!(info.duration_ms, 1000);
    assert_eq!(info.byte_len, 44 + 16_000 * 2);

    // Save plain .swnote and reload in fresh engine
    let tmp_plain = std::env::temp_dir().join(format!(
        "swiftnote_v092_audio_plain_{}.swnote",
        std::process::id()
    ));
    let c_plain = std::ffi::CString::new(tmp_plain.to_str().unwrap()).unwrap();
    assert!(sn_doc_save_swnote(eng, c_plain.as_ptr()));

    // Also test E2EE encrypted .swnote audio roundtrip!
    let pw = std::ffi::CString::new("SwiftNoteV092!").unwrap();
    let mut rec_buf = [0 as c_char; 128];
    assert!(sn_doc_enable_encryption(
        eng,
        pw.as_ptr(),
        rec_buf.as_mut_ptr(),
        rec_buf.len()
    ));
    let tmp_enc = std::env::temp_dir().join(format!(
        "swiftnote_v092_audio_enc_{}.swnote",
        std::process::id()
    ));
    let c_enc = std::ffi::CString::new(tmp_enc.to_str().unwrap()).unwrap();
    assert!(sn_doc_save_swnote(eng, c_enc.as_ptr()));

    let eng2 = sn_engine_new();
    assert!(sn_doc_load_swnote_passphrase(
        eng2,
        c_enc.as_ptr(),
        pw.as_ptr()
    ));
    assert_eq!(sn_audio_clip_count(eng2), 1);

    let mut wav_ptr: *const u8 = std::ptr::null();
    let mut wav_len: usize = 0;
    assert!(sn_audio_get_clip_wav_bytes(
        eng2,
        0,
        &mut wav_ptr,
        &mut wav_len
    ));
    assert!(!wav_ptr.is_null());
    assert_eq!(wav_len, 44 + 16_000 * 2);

    // Playback highlight near offset ~500ms highlights the linked stroke via view.selected!
    sn_audio_set_playback_highlight(eng2, true, 0, 500);
    extern "C" fn collect_selected(view: *const SnStrokeView, ud: *mut c_void) {
        let v = unsafe { &*view };
        let out = unsafe { &mut *(ud as *mut Vec<(u64, bool)>) };
        out.push((v.id, v.selected));
    }
    let mut seen: Vec<(u64, bool)> = Vec::new();
    let q = SnRect {
        min_x: 0.0,
        min_y: 0.0,
        max_x: 900.0,
        max_y: 1100.0,
    };
    sn_page_for_each_stroke_meta_in_rect(
        eng2,
        0,
        q,
        Some(collect_selected),
        (&mut seen as *mut Vec<(u64, bool)>).cast::<c_void>(),
    );
    assert_eq!(seen.len(), 1);
    assert!(
        seen[0].1,
        "stroke drawn at t=510ms must glow selected when playback is at 500ms"
    );

    // Moving playback away (> 2000ms) clears glow highlight
    sn_audio_set_playback_highlight(eng2, true, 0, 3000);
    seen.clear();
    sn_page_for_each_stroke_meta_in_rect(
        eng2,
        0,
        q,
        Some(collect_selected),
        (&mut seen as *mut Vec<(u64, bool)>).cast::<c_void>(),
    );
    assert_eq!(seen.len(), 1);
    assert!(!seen[0].1);

    let _ = std::fs::remove_file(&tmp_plain);
    let _ = std::fs::remove_file(&tmp_enc);
    sn_engine_free(eng);
    sn_engine_free(eng2);
}

#[test]
fn ffi_insert_page_after_and_large_doc_o1_layout_cache() {
    let eng = sn_engine_new();
    assert!(!eng.is_null());

    // Simulate a 1,400-page PDF textbook to verify O(1) offset cache + O(log N) binary search
    let title = std::ffi::CString::new("Calculus 7E").unwrap();
    sn_doc_begin_pdf_import(eng, title.as_ptr());
    let fake_pdf = b"%PDF-1.4\n1 0 obj <<>> endobj\n%%EOF\n";
    let fname = std::ffi::CString::new("calc.pdf").unwrap();
    let mut sha = [0 as c_char; 96];
    assert!(sn_doc_embed_pdf_bytes(
        eng,
        fname.as_ptr(),
        fake_pdf.as_ptr(),
        fake_pdf.len(),
        sha.as_mut_ptr(),
        sha.len()
    ));
    for i in 0..1400usize {
        assert!(sn_doc_append_lazy_pdf_page(
            eng,
            i,
            sha.as_ptr(),
            i as u32,
            595.28,
            841.89
        ));
    }
    assert_eq!(sn_doc_page_count(eng), 1400);

    // Insert a writable note sheet right after page 3 (index 2 -> becomes index 3)
    let inserted = sn_doc_insert_page_after(eng, 2);
    assert_eq!(inserted, 3);
    assert_eq!(sn_doc_page_count(eng), 1401);

    let mut p_ins = SnPageInfo::default();
    assert!(sn_doc_get_page_info(eng, 3, &mut p_ins));
    assert_eq!(p_ins.template_kind, SN_PAPER_GRID);
    assert!(!sn_page_get_pdf_bg(
        eng,
        3,
        std::ptr::null_mut(),
        0,
        std::ptr::null_mut()
    ));

    // Verify O(log N) sn_doc_page_index_at_y matches exact offset at beginning, middle, and end
    for idx in [0usize, 3, 700, 1400] {
        let mut pi = SnPageInfo::default();
        assert!(sn_doc_get_page_info(eng, idx, &mut pi));
        assert_eq!(
            sn_doc_page_index_at_y(eng, pi.offset_y + pi.height * 0.5),
            idx as i32
        );
    }

    sn_engine_free(eng);
}

#[test]
fn ffi_settings_persist_tools_and_custom_colors_roundtrip() {
    let tmp = std::env::temp_dir().join(format!(
        "swiftnote_ffi_tool_persist_{}.json",
        std::process::id()
    ));
    let _ = std::fs::remove_file(&tmp);
    let path_c = std::ffi::CString::new(tmp.to_string_lossy().as_ref()).unwrap();

    let eng = sn_engine_new();
    let custom_red = SnColor {
        r: 0xC3,
        g: 0x00,
        b: 0x02,
        a: 255,
    };
    let custom_teal = SnColor {
        r: 0x10,
        g: 0xB9,
        b: 0x81,
        a: 180,
    };

    let mut st = SnBrushStyle::default();
    assert!(sn_tool_get_pen_slot(eng, 0, &mut st));
    st.color = custom_red;
    st.width = 1.65;
    st.pressure_sensitivity = 0.42;
    st.pattern = SN_PATTERN_DASHED;
    assert!(sn_tool_set_pen_slot(eng, 0, st));
    assert!(sn_tool_select_pen_slot(eng, 2));
    sn_tool_set_eraser_mode(eng, SN_ERASER_WHOLE_STROKE);
    sn_tool_set_ink_mode(eng, SN_INK_MODE_INK_TO_SHAPE);
    assert!(sn_settings_add_custom_color(eng, custom_red));
    assert!(sn_settings_add_custom_color(eng, custom_teal));
    assert_eq!(sn_settings_custom_color_count(eng), 2);
    assert!(sn_settings_save(eng, path_c.as_ptr()));
    sn_engine_free(eng);

    // Reload into a brand-new engine and verify EVERY tool customization & custom color survived!
    let eng2 = sn_engine_new();
    assert!(sn_settings_load(eng2, path_c.as_ptr()));
    let mut ts = SnToolState::default();
    sn_tool_get_state(eng2, &mut ts);
    assert_eq!(ts.active_pen_slot, 2);
    assert_eq!(ts.eraser_mode, SN_ERASER_WHOLE_STROKE);
    assert_eq!(ts.ink_mode, SN_INK_MODE_INK_TO_SHAPE);

    let mut st2 = SnBrushStyle::default();
    assert!(sn_tool_get_pen_slot(eng2, 0, &mut st2));
    assert_eq!(st2.color, custom_red);
    assert!((st2.width - 1.65).abs() < 1e-4);
    assert!((st2.pressure_sensitivity - 0.42).abs() < 1e-4);
    assert_eq!(st2.pattern, SN_PATTERN_DASHED);

    assert_eq!(sn_settings_custom_color_count(eng2), 2);
    let mut c0 = SnColor::default();
    let mut c1 = SnColor::default();
    assert!(sn_settings_get_custom_color(eng2, 0, &mut c0));
    assert!(sn_settings_get_custom_color(eng2, 1, &mut c1));
    assert_eq!(c0, custom_teal);
    assert_eq!(c1, custom_red);

    assert!(sn_settings_remove_custom_color(eng2, 0));
    assert_eq!(sn_settings_custom_color_count(eng2), 1);

    sn_engine_free(eng2);
    let _ = std::fs::remove_file(&tmp);
}

#[test]
fn ffi_v096_ui_prefs_abi_v8_and_multi_tab_settings_sync() {
    assert_eq!(sn_abi_version(), 9);
    let mut layout = SnAbiLayout::default();
    sn_abi_layout(&mut layout);
    assert_eq!(layout.abi_version, 9);
    assert_eq!(layout.struct_count, 25);
    assert_eq!(layout.sz_ui_prefs, std::mem::size_of::<SnUiPrefs>());

    let tab1 = sn_engine_new();
    let tab2 = sn_engine_new();
    let prefs = SnUiPrefs {
        high_contrast: true,
        reduced_motion: true,
        ui_scale: 1.25,
        linux_renderer_pref: SN_LINUX_RENDERER_GPU_VULKAN,
    };
    sn_ui_prefs_set(tab1, prefs);
    sn_tool_set_active(tab1, SN_TOOL_ERASER);
    assert!(sn_settings_copy_from(tab2, tab1));

    let mut out = SnUiPrefs::default();
    sn_ui_prefs_get(tab2, &mut out);
    assert_eq!(out, prefs);
    let mut ts2 = SnToolState::default();
    sn_tool_get_state(tab2, &mut ts2);
    assert_eq!(ts2.active_tool, SN_TOOL_ERASER);

    // Verify sn_selection_set_color_ex live drag preview + single atomic Undo step!
    sn_tool_set_active(tab1, SN_TOOL_PEN);
    let s0 = SnInputSample {
        canvas_x: 0.0,
        canvas_y: 120.0,
        pressure: 0.6,
        tilt_x: 0.0,
        tilt_y: 0.0,
        timestamp_ms: 10,
    };
    let s1 = SnInputSample {
        canvas_x: 80.0,
        canvas_y: 120.0,
        pressure: 0.6,
        tilt_x: 0.0,
        tilt_y: 0.0,
        timestamp_ms: 20,
    };
    assert_eq!(sn_ink_begin(tab1, s0, false), 0);
    assert!(sn_ink_push_samples(tab1, &s1, 1, false));
    let commit = sn_ink_end(tab1, false);
    assert!(commit.committed);
    assert!(sn_select_point(tab1, 40.0, 120.0, false));

    let custom_mid = SnColor {
        r: 0x10,
        g: 0xB9,
        b: 0x81,
        a: 200,
    };
    let custom_final = SnColor {
        r: 0x9B,
        g: 0x4D,
        b: 0xCA,
        a: 185,
    };
    assert!(sn_selection_set_color_ex(tab1, custom_mid, false).changed);
    assert!(sn_selection_set_color_ex(tab1, custom_final, true).changed);

    // Single Undo restores original pre-drag color in 1 step!
    assert!(sn_undo(tab1).changed);

    sn_engine_free(tab1);
    sn_engine_free(tab2);
}
