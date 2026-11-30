use crate::{BrushKind, Page, PagePoint, Stroke, StrokeId, StrokePoint};

/// Result of a segment-erase step: removed original strokes and newly created split sub-strokes.
#[derive(Debug, Clone, Default)]
pub struct EraseDelta {
    pub removed: Vec<Stroke>,
    pub added: Vec<Stroke>,
}

impl EraseDelta {
    #[must_use]
    pub fn is_empty(&self) -> bool {
        self.removed.is_empty() && self.added.is_empty()
    }
}

/// Squared distance from point `p` to line segment `ab`.
#[must_use]
pub fn point_to_segment_dist_sq(p: PagePoint, a: PagePoint, b: PagePoint) -> f64 {
    let abx = b.x - a.x;
    let aby = b.y - a.y;
    let len_sq = abx * abx + aby * aby;
    if len_sq <= 1e-12 {
        return p.distance_sq(a);
    }
    let t = (((p.x - a.x) * abx + (p.y - a.y) * aby) / len_sq).clamp(0.0, 1.0);
    let proj = PagePoint::new(a.x + abx * t, a.y + aby * t);
    p.distance_sq(proj)
}

/// Squared minimum distance between two line segments `a0-a1` and `b0-b1`.
#[must_use]
pub fn segment_to_segment_dist_sq(
    a0: PagePoint,
    a1: PagePoint,
    b0: PagePoint,
    b1: PagePoint,
) -> f64 {
    if segments_intersect(a0, a1, b0, b1) {
        return 0.0;
    }
    point_to_segment_dist_sq(a0, b0, b1)
        .min(point_to_segment_dist_sq(a1, b0, b1))
        .min(point_to_segment_dist_sq(b0, a0, a1))
        .min(point_to_segment_dist_sq(b1, a0, a1))
}

fn orient(a: PagePoint, b: PagePoint, c: PagePoint) -> f64 {
    (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)
}

fn on_segment(a: PagePoint, b: PagePoint, p: PagePoint) -> bool {
    p.x >= a.x.min(b.x) - 1e-9
        && p.x <= a.x.max(b.x) + 1e-9
        && p.y >= a.y.min(b.y) - 1e-9
        && p.y <= a.y.max(b.y) + 1e-9
}

fn segments_intersect(a0: PagePoint, a1: PagePoint, b0: PagePoint, b1: PagePoint) -> bool {
    let o1 = orient(a0, a1, b0);
    let o2 = orient(a0, a1, b1);
    let o3 = orient(b0, b1, a0);
    let o4 = orient(b0, b1, a1);

    if (o1 > 0.0) != (o2 > 0.0) && (o3 > 0.0) != (o4 > 0.0) {
        return true;
    }
    if o1.abs() <= 1e-9 && on_segment(a0, a1, b0) {
        return true;
    }
    if o2.abs() <= 1e-9 && on_segment(a0, a1, b1) {
        return true;
    }
    if o3.abs() <= 1e-9 && on_segment(b0, b1, a0) {
        return true;
    }
    if o4.abs() <= 1e-9 && on_segment(b0, b1, a1) {
        return true;
    }
    false
}

/// Checks whether a stroke intersects the eraser capsule `(e0, e1, radius)`.
#[must_use]
pub fn stroke_hits_capsule(stroke: &Stroke, e0: PagePoint, e1: PagePoint, radius: f64) -> bool {
    let hit_r = radius + f64::from(stroke.style.width) * 0.5;
    let hit_r_sq = hit_r * hit_r;

    if stroke.points.len() == 1 {
        return point_to_segment_dist_sq(stroke.points[0].pos, e0, e1) <= hit_r_sq;
    }

    for seg in stroke.points.windows(2) {
        if segment_to_segment_dist_sq(seg[0].pos, seg[1].pos, e0, e1) <= hit_r_sq {
            return true;
        }
    }
    false
}

/// Finds all whole strokes on `page` intersecting the eraser capsule `(e0, e1, radius)`.
#[must_use]
pub fn find_strokes_to_erase(
    page: &Page,
    e0: PagePoint,
    e1: PagePoint,
    radius: f64,
) -> Vec<StrokeId> {
    find_strokes_to_erase_filtered(page, e0, e1, radius, false)
}

/// Finds whole strokes on `page` intersecting `(e0, e1, radius)`, optionally restricting
/// to `BrushKind::Pencil` strokes when `pencil_only` is true.
#[must_use]
pub fn find_strokes_to_erase_filtered(
    page: &Page,
    e0: PagePoint,
    e1: PagePoint,
    radius: f64,
    pencil_only: bool,
) -> Vec<StrokeId> {
    let mut hits = Vec::new();
    for id in page.index.query_segment(e0, e1, radius) {
        if let Some(stroke) = page.get_stroke(id) {
            if pencil_only && stroke.style.kind != BrushKind::Pencil {
                continue;
            }
            if stroke_hits_capsule(stroke, e0, e1, radius) {
                hits.push(id);
            }
        }
    }
    hits
}

/// Computes the t-interval `[t_enter, t_exit]` within `[0, 1]` where line segment `p0 -> p1`
/// lies inside the circle centered at `center` with radius `r`.
fn segment_circle_interval(
    p0: PagePoint,
    p1: PagePoint,
    center: PagePoint,
    r: f64,
) -> Option<(f64, f64)> {
    let dx = p1.x - p0.x;
    let dy = p1.y - p0.y;
    let fx = p0.x - center.x;
    let fy = p0.y - center.y;
    let a = dx * dx + dy * dy;
    let r_sq = r * r;

    if a <= 1e-12 {
        return if fx * fx + fy * fy <= r_sq {
            Some((0.0, 1.0))
        } else {
            None
        };
    }

    let b = 2.0 * (fx * dx + fy * dy);
    let c = fx * fx + fy * fy - r_sq;
    let disc = b * b - 4.0 * a * c;
    if disc < 0.0 {
        return None;
    }
    let sqrt_d = disc.sqrt();
    let t0 = ((-b - sqrt_d) / (2.0 * a)).clamp(0.0, 1.0);
    let t1 = ((-b + sqrt_d) / (2.0 * a)).clamp(0.0, 1.0);
    if t1 < t0
        || (t1 == 0.0 && c > 0.0)
        || (t0 == 1.0 && (fx + dx).powi(2) + (fy + dy).powi(2) > r_sq)
    {
        return None;
    }
    Some((t0, t1))
}

/// Computes the erased parameter interval `[t0, t1]` along segment `p0 -> p1` against eraser
/// capsule `(e0, e1, radius)` by sampling the capsule endpoints and midpoint (and exact line slab).
fn segment_capsule_erased_interval(
    p0: PagePoint,
    p1: PagePoint,
    e0: PagePoint,
    e1: PagePoint,
    radius: f64,
) -> Option<(f64, f64)> {
    let r_sq = radius * radius;
    if segment_to_segment_dist_sq(p0, p1, e0, e1) > r_sq {
        return None;
    }

    // Approximate capsule as dense sequence of circles along (e0 -> e1) so we get exact
    // smooth split boundaries even when dragging the eraser rapidly.
    let dist = e0.distance(e1);
    let steps = ((dist / (radius * 0.35).max(1.0)).ceil() as usize).clamp(1, 32);

    let mut min_t = 1.0_f64;
    let mut max_t = 0.0_f64;
    let mut found = false;

    for i in 0..=steps {
        let u = i as f64 / steps as f64;
        let c = e0.lerp(e1, u);
        if let Some((t0, t1)) = segment_circle_interval(p0, p1, c, radius) {
            min_t = min_t.min(t0);
            max_t = max_t.max(t1);
            found = true;
        }
    }

    if found && max_t >= min_t {
        Some((min_t, max_t))
    } else {
        None
    }
}

/// Splits a single stroke by removing all parts intersecting the eraser capsule `(e0, e1, radius)`.
///
/// Returns `None` if the stroke was untouched, or `Some(pieces)` (which may be empty if the
/// entire stroke was erased).
#[must_use]
pub fn split_stroke_by_capsule(
    stroke: &Stroke,
    e0: PagePoint,
    e1: PagePoint,
    radius: f64,
    alloc_id: &mut impl FnMut() -> StrokeId,
) -> Option<Vec<Stroke>> {
    if stroke.points.is_empty() {
        return None;
    }

    // Single-point dot stroke
    if stroke.points.len() == 1 {
        let hit_r = radius + f64::from(stroke.style.width) * 0.5;
        if point_to_segment_dist_sq(stroke.points[0].pos, e0, e1) <= hit_r * hit_r {
            return Some(Vec::new());
        }
        return None;
    }

    let mut touched = false;
    let mut pieces: Vec<Vec<StrokePoint>> = Vec::new();
    let mut current: Vec<StrokePoint> = Vec::new();

    // Account for visible stroke thickness when slicing so wide brushes (like highlighters)
    // respond cleanly at their visible edges without overly wide gouges.
    let eff_radius = radius + (f64::from(stroke.style.width) * 0.25).min(6.0);

    for seg in stroke.points.windows(2) {
        let a = seg[0];
        let b = seg[1];
        if let Some((t0, t1)) = segment_capsule_erased_interval(a.pos, b.pos, e0, e1, eff_radius) {
            touched = true;
            // Keep leading surviving part `[0, t0]` if non-degenerate.
            if t0 > 1e-4 {
                if current.is_empty() {
                    current.push(a);
                }
                let cut_start = a.lerp(b, t0);
                if current
                    .last()
                    .is_none_or(|last| last.pos.distance_sq(cut_start.pos) > 1e-6)
                {
                    current.push(cut_start);
                }
            }
            // Close the active piece at the cut boundary.
            if current.len() >= 2 {
                pieces.push(std::mem::take(&mut current));
            } else {
                current.clear();
            }

            // Start trailing surviving part `[t1, 1]` if non-degenerate.
            if t1 < 1.0 - 1e-4 {
                let cut_end = a.lerp(b, t1);
                current.push(cut_end);
                if cut_end.pos.distance_sq(b.pos) > 1e-6 {
                    current.push(b);
                }
            }
        } else {
            if current.is_empty() {
                current.push(a);
            }
            if current
                .last()
                .is_none_or(|last| last.pos.distance_sq(b.pos) > 1e-6)
            {
                current.push(b);
            }
        }
    }

    if current.len() >= 2 {
        pieces.push(current);
    }

    if !touched {
        return None;
    }

    let new_strokes = pieces
        .into_iter()
        .filter_map(|pts| Stroke::new(alloc_id(), stroke.style, pts))
        .collect();
    Some(new_strokes)
}

/// Computes the segment-erase delta for all strokes on `page` intersecting `(e0, e1, radius)`.
pub fn compute_segment_erase(
    page: &Page,
    e0: PagePoint,
    e1: PagePoint,
    radius: f64,
    alloc_id: &mut impl FnMut() -> StrokeId,
) -> EraseDelta {
    compute_segment_erase_filtered(page, e0, e1, radius, false, alloc_id)
}

/// Computes the segment-erase delta, optionally restricting to `BrushKind::Pencil` strokes.
pub fn compute_segment_erase_filtered(
    page: &Page,
    e0: PagePoint,
    e1: PagePoint,
    radius: f64,
    pencil_only: bool,
    alloc_id: &mut impl FnMut() -> StrokeId,
) -> EraseDelta {
    let mut delta = EraseDelta::default();
    let candidate_ids: Vec<StrokeId> = page.index.query_segment(e0, e1, radius).collect();

    for id in candidate_ids {
        if let Some(stroke) = page.get_stroke(id) {
            if pencil_only && stroke.style.kind != BrushKind::Pencil {
                continue;
            }
            if let Some(pieces) = split_stroke_by_capsule(stroke, e0, e1, radius, alloc_id) {
                delta.removed.push(stroke.clone());
                delta.added.extend(pieces);
            }
        }
    }
    delta
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use crate::{BrushKind, BrushStyle, Color};

    fn make_horizontal_stroke(id: u64, y: f64, x0: f64, x1: f64, steps: usize) -> Stroke {
        let style = BrushStyle::new(BrushKind::Pen, Color::BLACK, 4.0, 0.5);
        let pts = (0..=steps)
            .map(|i| {
                let t = i as f64 / steps as f64;
                StrokePoint::simple(x0 + (x1 - x0) * t, y, 0.2 + 0.6 * t as f32)
            })
            .collect();
        Stroke::new(StrokeId(id), style, pts).unwrap()
    }

    #[test]
    fn segment_eraser_splits_middle_into_two_pieces() {
        let stroke = make_horizontal_stroke(1, 50.0, 0.0, 100.0, 20);
        let mut next_id = 100_u64;
        let pieces = split_stroke_by_capsule(
            &stroke,
            PagePoint::new(50.0, 40.0),
            PagePoint::new(50.0, 60.0),
            10.0,
            &mut || {
                next_id += 1;
                StrokeId(next_id)
            },
        )
        .unwrap();

        assert_eq!(pieces.len(), 2);
        assert!(pieces[0].points.last().unwrap().pos.x <= 41.0);
        assert!(pieces[1].points.first().unwrap().pos.x >= 59.0);
        assert!(pieces.iter().all(|p| p.points.len() >= 2));
    }

    #[test]
    fn segment_eraser_trims_endpoint_into_one_piece() {
        let stroke = make_horizontal_stroke(1, 50.0, 0.0, 100.0, 20);
        let mut next_id = 100_u64;
        let pieces = split_stroke_by_capsule(
            &stroke,
            PagePoint::new(0.0, 50.0),
            PagePoint::new(15.0, 50.0),
            8.0,
            &mut || {
                next_id += 1;
                StrokeId(next_id)
            },
        )
        .unwrap();

        assert_eq!(pieces.len(), 1);
        assert!(pieces[0].points.first().unwrap().pos.x >= 22.0);
        assert!((pieces[0].points.last().unwrap().pos.x - 100.0).abs() < 1e-6);
    }

    #[test]
    fn segment_eraser_removes_single_point_stroke_cleanly() {
        let style = BrushStyle::new(BrushKind::Pen, Color::BLACK, 4.0, 0.5);
        let dot = Stroke::new(
            StrokeId(1),
            style,
            vec![StrokePoint::simple(20.0, 20.0, 0.5)],
        )
        .unwrap();
        let mut next_id = 10_u64;
        let pieces = split_stroke_by_capsule(
            &dot,
            PagePoint::new(20.0, 20.0),
            PagePoint::new(21.0, 20.0),
            5.0,
            &mut || {
                next_id += 1;
                StrokeId(next_id)
            },
        )
        .unwrap();
        assert!(pieces.is_empty());
    }

    #[test]
    fn segment_eraser_returns_none_when_missed() {
        let stroke = make_horizontal_stroke(1, 50.0, 0.0, 100.0, 10);
        let mut next_id = 10_u64;
        let res = split_stroke_by_capsule(
            &stroke,
            PagePoint::new(50.0, 200.0),
            PagePoint::new(55.0, 205.0),
            10.0,
            &mut || {
                next_id += 1;
                StrokeId(next_id)
            },
        );
        assert!(res.is_none());
    }

    #[test]
    fn pencil_only_eraser_ignores_pen_and_erases_only_pencil() {
        let mut page = crate::Page::new(crate::PageId(1), crate::PageSize::LETTER_PORTRAIT);
        let pen_id = page.alloc_stroke_id();
        let pencil_id = page.alloc_stroke_id();
        let pen = Stroke::new(
            pen_id,
            BrushStyle::new(BrushKind::Pen, Color::BLACK, 3.0, 0.5),
            vec![
                StrokePoint::simple(0.0, 50.0, 0.5),
                StrokePoint::simple(100.0, 50.0, 0.5),
            ],
        )
        .unwrap();
        let pencil = Stroke::new(
            pencil_id,
            BrushStyle::new(BrushKind::Pencil, Color::PENCIL_GRAPHITE, 3.0, 0.5),
            vec![
                StrokePoint::simple(0.0, 50.0, 0.5),
                StrokePoint::simple(100.0, 50.0, 0.5),
            ],
        )
        .unwrap();
        page.insert_stroke(pen);
        page.insert_stroke(pencil);

        let hits = find_strokes_to_erase_filtered(
            &page,
            PagePoint::new(50.0, 40.0),
            PagePoint::new(50.0, 60.0),
            10.0,
            true,
        );
        assert_eq!(hits, vec![pencil_id]);

        let mut next = 100u64;
        let delta = compute_segment_erase_filtered(
            &page,
            PagePoint::new(50.0, 40.0),
            PagePoint::new(50.0, 60.0),
            10.0,
            true,
            &mut || {
                next += 1;
                StrokeId(next)
            },
        );
        assert_eq!(delta.removed.len(), 1);
        assert_eq!(delta.removed[0].id, pencil_id);
    }
}
