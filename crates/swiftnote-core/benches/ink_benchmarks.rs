#![allow(clippy::unwrap_used, clippy::expect_used)]

use criterion::{black_box, criterion_group, criterion_main, Criterion};
use swiftnote_core::{
    compute_segment_erase, find_strokes_to_erase, BrushKind, BrushStyle, Color, Page, PageId,
    PagePoint, PageSize, Stroke, StrokeId, StrokeOutlineBuilder, StrokePoint,
};

fn build_dense_page(count: usize) -> Page {
    let mut page = Page::new(PageId(1), PageSize::LETTER_PORTRAIT);
    let style = BrushStyle::new(BrushKind::Pen, Color::BLACK, 2.5, 0.6);

    for i in 0..count {
        let row = (i / 100) as f64;
        let col = (i % 100) as f64;
        let x0 = 20.0 + col * 7.5;
        let y0 = 20.0 + row * 10.0;
        let pts = vec![
            StrokePoint::simple(x0, y0, 0.4),
            StrokePoint::simple(x0 + 3.0, y0 + 2.0, 0.7),
            StrokePoint::simple(x0 + 6.0, y0 + 1.0, 0.5),
        ];
        let id = page.alloc_stroke_id();
        if let Some(stroke) = Stroke::new(id, style, pts) {
            page.insert_stroke(stroke);
        }
    }
    page
}

fn bench_ribbon_tessellation(c: &mut Criterion) {
    let style = BrushStyle::new(BrushKind::Pen, Color::BLACK, 3.0, 0.7);
    let pts: Vec<StrokePoint> = (0..500)
        .map(|i| {
            let t = i as f64 * 0.1;
            StrokePoint::simple(t * 8.0, (t * 0.5).sin() * 40.0 + 100.0, 0.5)
        })
        .collect();
    let mut builder = StrokeOutlineBuilder::with_capacity(512);

    c.bench_function("ribbon_tessellate_500_pts", |b| {
        b.iter(|| {
            let ok = builder.build_ribbon(black_box(&pts), black_box(style));
            black_box(ok);
            black_box(builder.left.len());
        });
    });
}

fn bench_rtree_eraser_10k(c: &mut Criterion) {
    let page = build_dense_page(10_000);
    let e0 = PagePoint::new(380.0, 480.0);
    let e1 = PagePoint::new(410.0, 505.0);

    c.bench_function("rtree_stroke_eraser_10k_strokes", |b| {
        b.iter(|| {
            let hits = find_strokes_to_erase(
                black_box(&page),
                black_box(e0),
                black_box(e1),
                black_box(12.0),
            );
            black_box(hits.len());
        });
    });

    c.bench_function("rtree_segment_eraser_10k_strokes", |b| {
        b.iter(|| {
            let mut next = 100_000_u64;
            let delta = compute_segment_erase(
                black_box(&page),
                black_box(e0),
                black_box(e1),
                black_box(14.0),
                &mut || {
                    next += 1;
                    StrokeId(next)
                },
            );
            black_box(delta.added.len());
        });
    });
}

criterion_group!(benches, bench_ribbon_tessellation, bench_rtree_eraser_10k);
criterion_main!(benches);
