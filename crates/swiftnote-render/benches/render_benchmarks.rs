#![allow(clippy::unwrap_used, clippy::expect_used)]

use criterion::{black_box, criterion_group, criterion_main, Criterion};
use swiftnote_core::{BrushKind, BrushStyle, Color, Page, PageId, PageSize, Stroke, StrokePoint};
use swiftnote_render::{render_tile, TileKey};

fn bench_tile_rasterization(c: &mut Criterion) {
    let mut page = Page::new(PageId(1), PageSize::LETTER_PORTRAIT);
    let style = BrushStyle::new(BrushKind::Pen, Color::BLACK, 2.8, 0.65);

    // 200 strokes concentrated inside tile (0, 0) [0..512, 0..512]
    for i in 0..200 {
        let row = (i / 20) as f64;
        let col = (i % 20) as f64;
        let x0 = 16.0 + col * 24.0;
        let y0 = 16.0 + row * 48.0;
        let pts: Vec<StrokePoint> = (0..12)
            .map(|k| {
                let t = k as f64 / 11.0;
                StrokePoint::simple(
                    x0 + t * 20.0,
                    y0 + (t * std::f64::consts::TAU).sin() * 6.0,
                    0.3 + 0.5 * t as f32,
                )
            })
            .collect();
        let id = page.alloc_stroke_id();
        if let Some(stroke) = Stroke::new(id, style, pts) {
            page.insert_stroke(stroke);
        }
    }

    let key = TileKey {
        page_id: PageId(1),
        tx: 0,
        ty: 0,
        zoom_bucket: 0,
    };

    c.bench_function("render_512x512_tile_200_strokes", |b| {
        b.iter(|| {
            let tile = render_tile(black_box(&page), black_box(key), 1).unwrap();
            black_box(tile.rgba_premul.len());
        });
    });
}

criterion_group!(benches, bench_tile_rasterization);
criterion_main!(benches);
