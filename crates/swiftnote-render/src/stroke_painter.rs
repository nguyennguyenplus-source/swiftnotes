use swiftnote_core::{
    effective_radius, BrushKind, BrushStyle, Stroke, StrokeOutlineBuilder, StrokePoint,
};
use tiny_skia::{
    BlendMode, Color as SkiaColor, FillRule, LineCap, LineJoin, Paint, PathBuilder, PixmapMut,
    Stroke as SkiaStroke, Transform,
};

use crate::paper::to_skia_color;

/// Rasterizes a complete [`Stroke`] onto `pixmap` using reusable `scratch` buffers.
pub fn paint_stroke(
    pixmap: &mut PixmapMut<'_>,
    stroke: &Stroke,
    transform: Transform,
    is_dark_paper: bool,
    scratch: &mut StrokeOutlineBuilder,
) {
    paint_points(
        pixmap,
        &stroke.points,
        stroke.style,
        transform,
        is_dark_paper,
        scratch,
    );
}

/// Rasterizes a slice of [`StrokePoint`]s with `style`.
pub fn paint_points(
    pixmap: &mut PixmapMut<'_>,
    points: &[StrokePoint],
    style: BrushStyle,
    transform: Transform,
    is_dark_paper: bool,
    scratch: &mut StrokeOutlineBuilder,
) {
    let Some(first) = points.first() else {
        return;
    };

    match style.kind {
        BrushKind::HighlighterRound | BrushKind::HighlighterSquare => {
            paint_highlighter(pixmap, points, style, transform, is_dark_paper);
        }
        BrushKind::Pencil => {
            paint_pencil(pixmap, points, style, transform, scratch);
        }
        BrushKind::Pen | BrushKind::Calligraphy { .. } => {
            paint_variable_ribbon(pixmap, points, first, style, transform, scratch);
        }
    }
}

fn paint_variable_ribbon(
    pixmap: &mut PixmapMut<'_>,
    points: &[StrokePoint],
    first: &StrokePoint,
    style: BrushStyle,
    transform: Transform,
    scratch: &mut StrokeOutlineBuilder,
) {
    let mut paint = Paint {
        anti_alias: true,
        ..Paint::default()
    };
    paint.set_color(to_skia_color(style.color));

    if points.len() == 1 || !scratch.build_ribbon(points, style) {
        let r = effective_radius(style, *first, 1.0, 0.0) as f32;
        let mut pb = PathBuilder::new();
        pb.push_circle(first.pos.x as f32, first.pos.y as f32, r.max(0.45));
        if let Some(path) = pb.finish() {
            pixmap.fill_path(&path, &paint, FillRule::Winding, transform, None);
        }
        return;
    }

    // Fill smooth variable-width ribbon body + seamless outward semicircle end-caps in ONE
    // consistently-wound closed path (zero winding holes AND zero double-alpha endpoint blobs!).
    let mut pb = PathBuilder::new();
    let left = &scratch.left;
    let right = &scratch.right;

    pb.move_to(left[0].x as f32, left[0].y as f32);
    for i in 1..left.len() {
        let prev = left[i - 1];
        let curr = left[i];
        let mx = ((prev.x + curr.x) * 0.5) as f32;
        let my = ((prev.y + curr.y) * 0.5) as f32;
        pb.quad_to(prev.x as f32, prev.y as f32, mx, my);
    }
    if let Some(last_l) = left.last() {
        pb.line_to(last_l.x as f32, last_l.y as f32);
    }
    for cap_pt in &scratch.end_arc {
        pb.line_to(cap_pt.x as f32, cap_pt.y as f32);
    }

    if let Some(last_r) = right.last() {
        pb.line_to(last_r.x as f32, last_r.y as f32);
    }
    for i in (0..right.len().saturating_sub(1)).rev() {
        let next = right[i + 1];
        let curr = right[i];
        let mx = ((next.x + curr.x) * 0.5) as f32;
        let my = ((next.y + curr.y) * 0.5) as f32;
        pb.quad_to(next.x as f32, next.y as f32, mx, my);
    }
    pb.line_to(right[0].x as f32, right[0].y as f32);
    for cap_pt in &scratch.start_arc {
        pb.line_to(cap_pt.x as f32, cap_pt.y as f32);
    }
    pb.close();

    if let Some(path) = pb.finish() {
        pixmap.fill_path(&path, &paint, FillRule::Winding, transform, None);
    }
}

fn paint_highlighter(
    pixmap: &mut PixmapMut<'_>,
    points: &[StrokePoint],
    style: BrushStyle,
    transform: Transform,
    is_dark_paper: bool,
) {
    let mut paint = Paint {
        anti_alias: true,
        blend_mode: if is_dark_paper {
            BlendMode::SourceOver
        } else {
            BlendMode::Multiply
        },
        ..Paint::default()
    };
    // Exact 128 alpha cap shared with Wet Ink so lifting the pen never jumps brightness.
    let alpha = style.color.a.min(128);
    paint.set_color(SkiaColor::from_rgba8(
        style.color.r,
        style.color.g,
        style.color.b,
        alpha,
    ));

    let line_cap = match style.kind {
        BrushKind::HighlighterSquare => LineCap::Square,
        _ => LineCap::Round,
    };

    let stroke = SkiaStroke {
        width: style.width.max(2.0),
        line_cap,
        line_join: LineJoin::Round,
        ..SkiaStroke::default()
    };

    let mut pb = PathBuilder::new();
    pb.move_to(points[0].pos.x as f32, points[0].pos.y as f32);
    if points.len() == 1 {
        pb.line_to(points[0].pos.x as f32 + 0.01, points[0].pos.y as f32);
    } else {
        for i in 1..points.len() {
            let prev = points[i - 1].pos;
            let curr = points[i].pos;
            let mx = ((prev.x + curr.x) * 0.5) as f32;
            let my = ((prev.y + curr.y) * 0.5) as f32;
            pb.quad_to(prev.x as f32, prev.y as f32, mx, my);
        }
        if let Some(last) = points.last() {
            pb.line_to(last.pos.x as f32, last.pos.y as f32);
        }
    }

    if let Some(path) = pb.finish() {
        pixmap.stroke_path(&path, &paint, &stroke, transform, None);
    }
}

fn paint_pencil(
    pixmap: &mut PixmapMut<'_>,
    points: &[StrokePoint],
    style: BrushStyle,
    transform: Transform,
    scratch: &mut StrokeOutlineBuilder,
) {
    // Base soft graphite body (semi-transparent modulated by pressure)
    let avg_pressure =
        points.iter().map(|p| p.pressure).sum::<f32>() / (points.len().max(1) as f32);
    let body_alpha =
        ((f32::from(style.color.a) * (0.35 + 0.55 * avg_pressure)) as u8).clamp(32, 220);

    let base_style = BrushStyle {
        color: swiftnote_core::Color::rgba(style.color.r, style.color.g, style.color.b, body_alpha),
        ..style
    };
    paint_variable_ribbon(pixmap, points, &points[0], base_style, transform, scratch);

    // Deterministic graphite grain specks along the path.
    let mut grain_paint = Paint {
        anti_alias: true,
        ..Paint::default()
    };
    grain_paint.set_color(SkiaColor::from_rgba8(
        style.color.r,
        style.color.g,
        style.color.b,
        (body_alpha / 2).max(20),
    ));

    let mut pb = PathBuilder::new();
    for (idx, pt) in points.iter().enumerate() {
        let r = effective_radius(style, *pt, 1.0, 0.0) as f32;
        let hash = ((idx as u32).wrapping_mul(2_654_435_761)
            ^ (pt.pos.x.to_bits() as u32)
            ^ (pt.pos.y.to_bits() as u32))
            .rotate_left(7);
        let ox = (((hash & 0xFF) as f32 / 255.0) - 0.5) * r * 1.4;
        let oy = ((((hash >> 8) & 0xFF) as f32 / 255.0) - 0.5) * r * 1.4;
        pb.push_circle(
            pt.pos.x as f32 + ox,
            pt.pos.y as f32 + oy,
            (r * 0.35).clamp(0.4, 2.2),
        );
    }
    if let Some(path) = pb.finish() {
        pixmap.fill_path(&path, &grain_paint, FillRule::Winding, transform, None);
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use swiftnote_core::{Color, StrokeId};
    use tiny_skia::Pixmap;

    #[test]
    fn pen_stroke_start_and_end_caps_have_no_white_winding_holes() {
        let mut pm = Pixmap::new(200, 200).unwrap();
        pm.fill(SkiaColor::WHITE);

        let style = BrushStyle::new(BrushKind::Pen, Color::BLACK, 12.0, 0.5);
        let stroke = Stroke::new(
            StrokeId(1),
            style,
            vec![
                StrokePoint::simple(40.0, 100.0, 0.8),
                StrokePoint::simple(100.0, 100.0, 0.8),
                StrokePoint::simple(160.0, 100.0, 0.8),
            ],
        )
        .unwrap();

        let mut scratch = StrokeOutlineBuilder::with_capacity(64);
        paint_stroke(
            &mut pm.as_mut(),
            &stroke,
            Transform::identity(),
            false,
            &mut scratch,
        );

        // Regression test: start (40,100), middle (100,100), and end (160,100) MUST all be solid
        // dark ink — previously opposite winding punched a white hole at start and end caps!
        for (x, y) in [(40_u32, 100_u32), (100, 100), (160, 100)] {
            let idx = ((y * 200 + x) * 4) as usize;
            let r = pm.data()[idx];
            assert!(
                r < 60,
                "expected solid dark ink at ({x}, {y}), got r={r} (winding hole regression!)"
            );
        }
    }

    #[test]
    fn pencil_stroke_endpoints_have_no_double_alpha_dark_blobs() {
        let mut pm = Pixmap::new(200, 200).unwrap();
        pm.fill(SkiaColor::WHITE);

        // Semi-transparent ribbon (alpha=128) rendered with Pen kind (rounded caps, no grain noise)
        // proves single-contour semicircle caps never double-composite alpha at stroke endpoints.
        let style = BrushStyle::new(BrushKind::Pen, Color::rgba(0, 0, 0, 128), 16.0, 0.0);
        let stroke = Stroke::new(
            StrokeId(2),
            style,
            vec![
                StrokePoint::simple(40.0, 100.0, 0.5),
                StrokePoint::simple(100.0, 100.0, 0.5),
                StrokePoint::simple(160.0, 100.0, 0.5),
            ],
        )
        .unwrap();

        let mut scratch = StrokeOutlineBuilder::with_capacity(64);
        paint_stroke(
            &mut pm.as_mut(),
            &stroke,
            Transform::identity(),
            false,
            &mut scratch,
        );

        let mid_r = pm.data()[((100 * 200 + 100) * 4) as usize];
        let start_r = pm.data()[((100 * 200 + 40) * 4) as usize];
        let end_r = pm.data()[((100 * 200 + 160) * 4) as usize];
        assert!(
            mid_r > 100 && mid_r < 150,
            "expected ~50% gray body, got {mid_r}"
        );
        assert!(
            start_r.abs_diff(mid_r) <= 2 && end_r.abs_diff(mid_r) <= 2,
            "double-alpha endpoint blob detected: start={start_r}, mid={mid_r}, end={end_r}"
        );
    }
}
