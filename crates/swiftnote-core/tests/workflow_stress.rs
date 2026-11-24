#![allow(clippy::unwrap_used, clippy::expect_used)]

use std::f64::consts::TAU;

use swiftnote_core::{
    compute_segment_erase, find_strokes_to_erase, recognize_shape, snap_straight_line, ActiveTool,
    BrushKind, BrushStyle, Color, Command, Document, DocumentSnapshot, EraserMode, EraserSize,
    InkMode, PagePoint, PaperTemplate, StabilizerPreset, Stroke, StrokeId, StrokeOutlineBuilder,
    StrokePoint, StrokeSmoother, ToolState, UndoStack,
};

#[test]
fn shape_mode_edit_brush_draw_erase_undo_redo_end_to_end() {
    let mut doc = Document::new("Stress Note");
    let mut history = UndoStack::default();
    let mut tool = ToolState::new();
    let mut smoother = StrokeSmoother::from_preset(StabilizerPreset::Medium);
    let mut outline = StrokeOutlineBuilder::with_capacity(256);

    // 1. User enables Ink-to-Shape, edits pen brush & width, then draws a circle & straight line
    tool.ink_mode = InkMode::InkToShapeAndLine;
    let slot = tool.last_pen_slot();
    let custom_style = BrushStyle::new(
        BrushKind::Calligraphy {
            nib_angle_rad: BrushKind::DEFAULT_CALLIGRAPHY_ANGLE,
        },
        Color::RED,
        11.5,
        0.7,
    );
    tool.update_pen_slot(slot, custom_style).unwrap();
    tool.select_pen_slot(slot).unwrap();

    let page_id = doc.pages()[0].id;

    // Draw a hand-drawn circle through the Xournal++ stabilizer
    smoother.reset();
    let mut raw_circle = Vec::new();
    for i in 0..=48 {
        let a = (i as f64 / 48.0) * TAU;
        let pt = StrokePoint::new(
            PagePoint::new(200.0 + 60.0 * a.cos(), 200.0 + 60.0 * a.sin()),
            0.65,
            0.1,
            -0.1,
            i as u64 * 4,
        );
        if let Some(p) = smoother.push(pt) {
            raw_circle.push(p);
        }
    }
    if let Some(tail) = smoother.finish() {
        raw_circle.push(tail);
    }
    let final_pts = recognize_shape(&raw_circle).unwrap_or(raw_circle);
    assert!(outline.build_ribbon(&final_pts, tool.current_pen_style()));
    assert!(outline.start_cap.is_some() && outline.end_cap.is_some());

    let sid1 = doc.page_mut(page_id).unwrap().alloc_stroke_id();
    let circle_stroke = Stroke::new(sid1, tool.current_pen_style(), final_pts).unwrap();
    history
        .apply(
            &mut doc,
            Command::AddStroke {
                page_id,
                stroke: circle_stroke,
            },
        )
        .unwrap();
    assert_eq!(doc.page(page_id).unwrap().stroke_count(), 1);

    // 2. Draw a Shift-snapped straight line across the circle
    let line_pts = snap_straight_line(&[
        StrokePoint::simple(100.0, 200.0, 0.5),
        StrokePoint::simple(300.0, 200.0, 0.8),
    ]);
    let sid2 = doc.page_mut(page_id).unwrap().alloc_stroke_id();
    let line_stroke = Stroke::new(sid2, BrushStyle::default_slots()[0], line_pts).unwrap();
    history
        .apply(
            &mut doc,
            Command::AddStroke {
                page_id,
                stroke: line_stroke,
            },
        )
        .unwrap();
    assert_eq!(doc.page(page_id).unwrap().stroke_count(), 2);

    // 3. Switch to Segment Eraser with Back-to-Pen enabled and cut the middle of the line
    tool.back_to_pen_after_erase = true;
    tool.select_eraser(EraserMode::Segment(EraserSize::Medium));
    let mut temp_id = 5000_u64;
    let delta = compute_segment_erase(
        doc.page(page_id).unwrap(),
        PagePoint::new(200.0, 195.0),
        PagePoint::new(200.0, 205.0),
        14.0,
        &mut || {
            temp_id += 1;
            StrokeId(temp_id)
        },
    );
    assert!(!delta.is_empty());
    history
        .apply(
            &mut doc,
            Command::ReplaceStrokes {
                page_id,
                removed: delta.removed,
                added: delta.added,
            },
        )
        .unwrap();
    assert!(tool.on_erase_gesture_finished(true, false));
    assert_eq!(tool.active(), ActiveTool::Pen { slot_index: slot });

    // 4. Switch to Laser Pointer, then Stroke Eraser, then Undo all back to 0 strokes
    tool.select_laser_pointer();
    assert_eq!(tool.active(), ActiveTool::LaserPointer);

    let hits = find_strokes_to_erase(
        doc.page(page_id).unwrap(),
        PagePoint::new(140.0, 200.0),
        PagePoint::new(145.0, 200.0),
        10.0,
    );
    assert!(!hits.is_empty());

    // Undo segment erase + line + circle -> 0 strokes, R-Tree empty
    assert!(history.undo(&mut doc).unwrap().is_some());
    assert!(history.undo(&mut doc).unwrap().is_some());
    assert!(history.undo(&mut doc).unwrap().is_some());
    assert_eq!(doc.page(page_id).unwrap().stroke_count(), 0);
    assert_eq!(doc.page(page_id).unwrap().index.len(), 0);

    // Redo all 3 -> back to split strokes, snapshot roundtrips cleanly
    assert!(history.redo(&mut doc).unwrap().is_some());
    assert!(history.redo(&mut doc).unwrap().is_some());
    assert!(history.redo(&mut doc).unwrap().is_some());

    doc.page_mut(page_id).unwrap().template = PaperTemplate::Dotted { spacing_px: 24.0 };
    let _p2 = doc.add_page();
    let json = DocumentSnapshot::from_document(&doc)
        .to_json_bytes()
        .unwrap();
    let restored = DocumentSnapshot::from_json_bytes(&json)
        .unwrap()
        .into_document();
    assert_eq!(restored.pages().len(), 2);
    assert_eq!(
        restored.page(page_id).unwrap().stroke_count(),
        doc.page(page_id).unwrap().stroke_count()
    );
}

#[test]
fn rapid_240hz_and_nan_fuzz_never_panics_across_all_stabilizer_presets() {
    let mut outline = StrokeOutlineBuilder::with_capacity(512);
    for preset in [
        StabilizerPreset::Off,
        StabilizerPreset::Light,
        StabilizerPreset::Medium,
        StabilizerPreset::Strong,
    ] {
        let mut smoother = StrokeSmoother::from_preset(preset);
        let mut pts = Vec::new();
        for i in 0..400 {
            let raw = if i % 37 == 0 {
                StrokePoint::new(
                    PagePoint::new(f64::NAN, f64::INFINITY),
                    f32::NAN,
                    9.0,
                    -9.0,
                    i,
                )
            } else {
                StrokePoint::new(
                    PagePoint::new(i as f64 * 1.5, (i as f64 * 0.25).sin() * 25.0 + 100.0),
                    (i % 100) as f32 / 100.0,
                    0.2,
                    -0.2,
                    i * 4,
                )
            };
            if let Some(p) = smoother.push(raw) {
                pts.push(p);
            }
        }
        if let Some(tail) = smoother.finish() {
            pts.push(tail);
        }
        for style in BrushStyle::default_slots() {
            let _ = outline.build_ribbon(&pts, style);
            for p in outline.left.iter().chain(outline.right.iter()) {
                assert!(p.x.is_finite() && p.y.is_finite());
            }
        }
    }
}
