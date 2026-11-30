use swiftnote_core::{Color, Page, PaperTemplate, Rect};
use tiny_skia::{
    Color as SkiaColor, Paint, PathBuilder, PixmapMut, Stroke as SkiaStroke, Transform,
};

#[must_use]
pub(crate) fn to_skia_color(c: Color) -> SkiaColor {
    SkiaColor::from_rgba8(c.r, c.g, c.b, c.a)
}

/// Renders the page background fill, procedural paper pattern, and optional border lines
/// inside `tile_page_rect` onto `pixmap` using `transform` (page-space -> tile pixel space).
pub fn draw_paper(
    pixmap: &mut PixmapMut<'_>,
    page: &Page,
    tile_page_rect: Rect,
    transform: Transform,
) {
    // 1. Fill page background clipped to page bounds.
    let mut bg_paint = Paint {
        anti_alias: false,
        ..Paint::default()
    };
    bg_paint.set_color(to_skia_color(page.background));

    if let Some(page_rect) =
        tiny_skia::Rect::from_xywh(0.0, 0.0, page.size.width as f32, page.size.height as f32)
    {
        let mut pb = PathBuilder::new();
        pb.push_rect(page_rect);
        if let Some(path) = pb.finish() {
            pixmap.fill_path(
                &path,
                &bg_paint,
                tiny_skia::FillRule::Winding,
                transform,
                None,
            );
        }
    }

    let dark = page.background.is_dark();
    let minor_color = if dark {
        SkiaColor::from_rgba8(255, 255, 255, 34)
    } else {
        SkiaColor::from_rgba8(148, 163, 184, 95)
    };
    let margin_color = if dark {
        SkiaColor::from_rgba8(248, 113, 113, 75)
    } else {
        SkiaColor::from_rgba8(239, 68, 68, 90)
    };

    let clip_min_x = tile_page_rect.min_x.max(0.0);
    let clip_max_x = tile_page_rect.max_x.min(page.size.width);
    let clip_min_y = tile_page_rect.min_y.max(0.0);
    let clip_max_y = tile_page_rect.max_y.min(page.size.height);
    if clip_max_x <= clip_min_x || clip_max_y <= clip_min_y {
        return;
    }

    let mut line_paint = Paint {
        anti_alias: true,
        ..Paint::default()
    };
    line_paint.set_color(minor_color);

    let thin_stroke = SkiaStroke {
        width: 1.0,
        ..SkiaStroke::default()
    };

    match page.template {
        PaperTemplate::Blank => {}
        PaperTemplate::Ruled { spacing_px } => {
            let step = spacing_px.max(8.0);
            let first_y = ((clip_min_y / step).floor().max(1.0)) * step;
            let mut pb = PathBuilder::new();
            let mut y = first_y;
            while y <= clip_max_y && y < page.size.height {
                pb.move_to(clip_min_x as f32, y as f32);
                pb.line_to(clip_max_x as f32, y as f32);
                y += step;
            }
            if let Some(path) = pb.finish() {
                pixmap.stroke_path(&path, &line_paint, &thin_stroke, transform, None);
            }

            // Classic vertical margin line (96px from left edge)
            let margin_x = 96.0_f64;
            if margin_x >= clip_min_x && margin_x <= clip_max_x {
                let mut mpb = PathBuilder::new();
                mpb.move_to(margin_x as f32, clip_min_y as f32);
                mpb.line_to(margin_x as f32, clip_max_y as f32);
                if let Some(path) = mpb.finish() {
                    let mut mp = Paint {
                        anti_alias: true,
                        ..Paint::default()
                    };
                    mp.set_color(margin_color);
                    pixmap.stroke_path(&path, &mp, &thin_stroke, transform, None);
                }
            }
        }
        PaperTemplate::MathGrid { spacing_px } => {
            let step = spacing_px.max(8.0);
            let mut pb = PathBuilder::new();

            let mut x = ((clip_min_x / step).floor().max(1.0)) * step;
            while x <= clip_max_x && x < page.size.width {
                pb.move_to(x as f32, clip_min_y as f32);
                pb.line_to(x as f32, clip_max_y as f32);
                x += step;
            }

            let mut y = ((clip_min_y / step).floor().max(1.0)) * step;
            while y <= clip_max_y && y < page.size.height {
                pb.move_to(clip_min_x as f32, y as f32);
                pb.line_to(clip_max_x as f32, y as f32);
                y += step;
            }

            if let Some(path) = pb.finish() {
                pixmap.stroke_path(&path, &line_paint, &thin_stroke, transform, None);
            }
        }
        PaperTemplate::Dotted { spacing_px } => {
            let step = spacing_px.max(8.0);
            let dot_r = 1.25_f32;
            let mut pb = PathBuilder::new();

            let start_x = ((clip_min_x / step).floor().max(1.0)) * step;
            let start_y = ((clip_min_y / step).floor().max(1.0)) * step;
            let mut y = start_y;
            while y <= clip_max_y && y < page.size.height {
                let mut x = start_x;
                while x <= clip_max_x && x < page.size.width {
                    pb.push_circle(x as f32, y as f32, dot_r);
                    x += step;
                }
                y += step;
            }

            if let Some(path) = pb.finish() {
                pixmap.fill_path(
                    &path,
                    &line_paint,
                    tiny_skia::FillRule::Winding,
                    transform,
                    None,
                );
            }
        }
        PaperTemplate::Cornell { spacing_px } => {
            let step = spacing_px.max(10.0);
            let header_y = page.size.height * 0.12;
            let summary_y = page.size.height * 0.84;
            let cue_x = page.size.width * 0.28;

            // Ruled lines inside the main notes zone
            let mut pb = PathBuilder::new();
            let mut y = (header_y + step).max(((clip_min_y / step).floor()) * step);
            while y < summary_y && y <= clip_max_y {
                if y >= header_y && y >= clip_min_y {
                    pb.move_to(clip_min_x.max(cue_x) as f32, y as f32);
                    pb.line_to(clip_max_x as f32, y as f32);
                }
                y += step;
            }
            if let Some(path) = pb.finish() {
                pixmap.stroke_path(&path, &line_paint, &thin_stroke, transform, None);
            }

            // Accent Cornell dividers (header, summary, left cue column)
            let mut mpb = PathBuilder::new();
            mpb.move_to(0.0, header_y as f32);
            mpb.line_to(page.size.width as f32, header_y as f32);
            mpb.move_to(0.0, summary_y as f32);
            mpb.line_to(page.size.width as f32, summary_y as f32);
            mpb.move_to(cue_x as f32, header_y as f32);
            mpb.line_to(cue_x as f32, summary_y as f32);
            if let Some(path) = mpb.finish() {
                let mut mp = Paint {
                    anti_alias: true,
                    ..Paint::default()
                };
                mp.set_color(margin_color);
                pixmap.stroke_path(&path, &mp, &thin_stroke, transform, None);
            }
        }
        PaperTemplate::Isometric { spacing_px } => {
            let step = spacing_px.max(12.0);
            let cos30 = 0.866_025_403_784_438_6_f64;
            let tan30 = 0.577_350_269_189_625_7_f64;
            let dx = step * cos30;
            let mut pb = PathBuilder::new();

            // 1. Vertical lines
            let mut x = ((clip_min_x / dx).floor().max(1.0)) * dx;
            while x <= clip_max_x && x < page.size.width {
                pb.move_to(x as f32, clip_min_y as f32);
                pb.line_to(x as f32, clip_max_y as f32);
                x += dx;
            }
            // 2. +30 deg & -30 deg diagonal lines across page width
            let w = page.size.width;
            let h = page.size.height;
            let dy_span = w * tan30;
            let mut y0 = -dy_span;
            while y0 <= h + dy_span {
                pb.move_to(0.0, y0 as f32);
                pb.line_to(w as f32, (y0 + dy_span) as f32);
                pb.move_to(0.0, y0 as f32);
                pb.line_to(w as f32, (y0 - dy_span) as f32);
                y0 += step;
            }
            if let Some(path) = pb.finish() {
                pixmap.stroke_path(&path, &line_paint, &thin_stroke, transform, None);
            }
        }
        PaperTemplate::MusicStaves { spacing_px } => {
            let step = spacing_px.max(12.0);
            let line_gap = (step * 0.30).clamp(5.0, 14.0);
            let staff_h = line_gap * 4.0;
            let staff_stride = staff_h + (step * 1.65).max(38.0);
            let margin_x = (page.size.width * 0.065).clamp(24.0, 72.0);
            let x0 = margin_x.max(clip_min_x);
            let x1 = (page.size.width - margin_x).min(clip_max_x);
            if x1 > x0 {
                let mut pb = PathBuilder::new();
                let mut top_y = (step * 1.8).max(48.0);
                while top_y + staff_h <= page.size.height - 28.0 {
                    if top_y + staff_h >= clip_min_y && top_y <= clip_max_y {
                        for k in 0..5 {
                            let ly = top_y + f64::from(k) * line_gap;
                            pb.move_to(x0 as f32, ly as f32);
                            pb.line_to(x1 as f32, ly as f32);
                        }
                    }
                    top_y += staff_stride;
                }
                if let Some(path) = pb.finish() {
                    pixmap.stroke_path(&path, &line_paint, &thin_stroke, transform, None);
                }
            }
        }
    }

    if page.show_border_lines {
        if let Some(border_rect) = tiny_skia::Rect::from_xywh(
            0.5,
            0.5,
            (page.size.width - 1.0).max(0.0) as f32,
            (page.size.height - 1.0).max(0.0) as f32,
        ) {
            let mut bp = PathBuilder::new();
            bp.push_rect(border_rect);
            if let Some(path) = bp.finish() {
                let mut border_paint = Paint {
                    anti_alias: false,
                    ..Paint::default()
                };
                border_paint.set_color(if dark {
                    SkiaColor::from_rgba8(255, 255, 255, 45)
                } else {
                    SkiaColor::from_rgba8(100, 116, 139, 80)
                });
                pixmap.stroke_path(&path, &border_paint, &thin_stroke, transform, None);
            }
        }
    }
}
