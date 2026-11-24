use std::f64::consts::TAU;

use serde::{Deserialize, Serialize};

use crate::{point_to_segment_dist_sq, PagePoint, StrokePoint};

/// Inking mode matching Scrble Ink (`InkFreehand`, `InkToShapeAndLine`).
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default, Serialize, Deserialize)]
pub enum InkMode {
    #[default]
    Freehand,
    /// Automatically snaps hand-drawn lines, rectangles, triangles, circles, and ellipses.
    InkToShapeAndLine,
}

/// Snaps a stroke cleanly into a straight line between its start and end points (`Shift` hold).
#[must_use]
pub fn snap_straight_line(points: &[StrokePoint]) -> Vec<StrokePoint> {
    let (Some(first), Some(last)) = (points.first(), points.last()) else {
        return Vec::new();
    };
    let avg_p = (first.pressure + last.pressure) * 0.5;
    let dist = first.pos.distance(last.pos);
    if dist < 1e-4 {
        return vec![*first];
    }
    let steps = ((dist / 8.0).ceil() as usize).clamp(2, 64);
    (0..=steps)
        .map(|i| {
            let t = i as f64 / steps as f64;
            let p = first.pos.lerp(last.pos, t);
            StrokePoint::new(p, avg_p, first.tilt_x, first.tilt_y, first.timestamp_ms)
        })
        .collect()
}

/// Attempts to recognize a clean geometric primitive (Line, Circle, Ellipse, Rectangle, Triangle)
/// from a hand-drawn stroke. Returns `None` for normal freehand handwriting.
#[must_use]
pub fn recognize_shape(points: &[StrokePoint]) -> Option<Vec<StrokePoint>> {
    if points.len() < 4 {
        return None;
    }

    let first = points[0];
    let last = *points.last()?;
    let avg_p =
        (points.iter().map(|p| f64::from(p.pressure)).sum::<f64>() / points.len() as f64) as f32;

    let mut min_x = f64::INFINITY;
    let mut min_y = f64::INFINITY;
    let mut max_x = f64::NEG_INFINITY;
    let mut max_y = f64::NEG_INFINITY;
    let mut arc_len = 0.0_f64;

    for i in 0..points.len() {
        let p = points[i].pos;
        min_x = min_x.min(p.x);
        min_y = min_y.min(p.y);
        max_x = max_x.max(p.x);
        max_y = max_y.max(p.y);
        if i > 0 {
            arc_len += points[i - 1].pos.distance(p);
        }
    }

    let width = max_x - min_x;
    let height = max_y - min_y;
    let diag = (width * width + height * height).sqrt();
    if diag < 14.0 || arc_len < 14.0 {
        return None;
    }

    // 1. Straight line check (open stroke with low perpendicular deviation)
    let chord = first.pos.distance(last.pos);
    if chord > 14.0 && arc_len / chord < 1.12 {
        let max_dev_sq = points
            .iter()
            .map(|pt| point_to_segment_dist_sq(pt.pos, first.pos, last.pos))
            .fold(0.0_f64, f64::max);
        let tol = (chord * 0.055).max(4.5);
        if max_dev_sq <= tol * tol {
            return Some(snap_straight_line(points));
        }
    }

    // 2. Closed shape checks (Circle / Ellipse / Rectangle / Triangle)
    let close_dist = first.pos.distance(last.pos);
    if close_dist > (diag * 0.28).max(20.0) || width < 14.0 || height < 14.0 {
        return None;
    }

    let cx = (min_x + max_x) * 0.5;
    let cy = (min_y + max_y) * 0.5;
    let rx = width * 0.5;
    let ry = height * 0.5;

    // 2a. Ellipse / Circle normalized radial error test
    let ellipse_err: f64 = points
        .iter()
        .map(|pt| {
            let nx = (pt.pos.x - cx) / rx;
            let ny = (pt.pos.y - cy) / ry;
            let r = (nx * nx + ny * ny).sqrt();
            (r - 1.0).abs()
        })
        .sum::<f64>()
        / points.len() as f64;

    if ellipse_err < 0.14 {
        let aspect = (rx / ry).max(ry / rx);
        let (final_rx, final_ry) = if aspect <= 1.22 {
            let avg_r = (rx + ry) * 0.5;
            (avg_r, avg_r)
        } else {
            (rx, ry)
        };
        return Some(sample_ellipse(cx, cy, final_rx, final_ry, avg_p));
    }

    // 2b. Polygon simplification (RDP) for Rectangle / Triangle
    let raw_pts: Vec<PagePoint> = points.iter().map(|p| p.pos).collect();
    let simplified = rdp_simplify(&raw_pts, (diag * 0.075).max(6.0));
    // Remove closing duplicate vertex if close to first
    let mut corners = simplified;
    if corners.len() > 2 && corners[0].distance(*corners.last()?) < (diag * 0.22).max(16.0) {
        corners.pop();
    }

    if corners.len() == 4 {
        // Check if roughly rectangular (axis-aligned bounding rect fit)
        let rect_err: f64 = points
            .iter()
            .map(|pt| {
                let dx = (pt.pos.x - min_x).abs().min((pt.pos.x - max_x).abs());
                let dy = (pt.pos.y - min_y).abs().min((pt.pos.y - max_y).abs());
                dx.min(dy)
            })
            .sum::<f64>()
            / points.len() as f64;
        if rect_err < (diag * 0.065).max(5.0) {
            let rect_corners = [
                PagePoint::new(min_x, min_y),
                PagePoint::new(max_x, min_y),
                PagePoint::new(max_x, max_y),
                PagePoint::new(min_x, max_y),
            ];
            return Some(sample_closed_polygon(&rect_corners, avg_p));
        }
        if polygon_fit_is_valid(points, &corners, diag) {
            return Some(sample_closed_polygon(&corners, avg_p));
        }
    }

    if corners.len() == 3 && polygon_fit_is_valid(points, &corners, diag) {
        return Some(sample_closed_polygon(&corners, avg_p));
    }

    None
}

/// Validates that `corners` forms a non-degenerate polygon with sufficient area and that the
/// user's raw stroke samples closely follow the polygon edges (prevents snapping messy loops).
fn polygon_fit_is_valid(points: &[StrokePoint], corners: &[PagePoint], diag: f64) -> bool {
    if corners.len() < 3 || points.is_empty() {
        return false;
    }
    // Shoelace area must be meaningful relative to bounding box diagonal.
    let mut area2 = 0.0_f64;
    for i in 0..corners.len() {
        let a = corners[i];
        let b = corners[(i + 1) % corners.len()];
        area2 += a.x * b.y - b.x * a.y;
    }
    let area = area2.abs() * 0.5;
    if area < (diag * diag * 0.06).max(120.0) {
        return false;
    }

    // Average distance from every raw stroke point to the nearest polygon edge must be small.
    let avg_err: f64 = points
        .iter()
        .map(|pt| {
            let mut best_sq = f64::INFINITY;
            for i in 0..corners.len() {
                let a = corners[i];
                let b = corners[(i + 1) % corners.len()];
                best_sq = best_sq.min(point_to_segment_dist_sq(pt.pos, a, b));
            }
            best_sq.sqrt()
        })
        .sum::<f64>()
        / points.len() as f64;
    avg_err < (diag * 0.075).max(5.5)
}

fn sample_ellipse(cx: f64, cy: f64, rx: f64, ry: f64, pressure: f32) -> Vec<StrokePoint> {
    const SEGMENTS: usize = 64;
    (0..=SEGMENTS)
        .map(|i| {
            let angle = (i as f64 / SEGMENTS as f64) * TAU;
            StrokePoint::simple(cx + rx * angle.cos(), cy + ry * angle.sin(), pressure)
        })
        .collect()
}

fn sample_closed_polygon(corners: &[PagePoint], pressure: f32) -> Vec<StrokePoint> {
    let mut out = Vec::with_capacity(corners.len() * 8 + 1);
    for i in 0..corners.len() {
        let a = corners[i];
        let b = corners[(i + 1) % corners.len()];
        let steps = ((a.distance(b) / 10.0).ceil() as usize).clamp(2, 32);
        for s in 0..steps {
            let t = s as f64 / steps as f64;
            out.push(StrokePoint::new(a.lerp(b, t), pressure, 0.0, 0.0, 0));
        }
    }
    if let Some(&first) = corners.first() {
        out.push(StrokePoint::new(first, pressure, 0.0, 0.0, 0));
    }
    out
}

fn rdp_simplify(pts: &[PagePoint], epsilon: f64) -> Vec<PagePoint> {
    if pts.len() <= 2 {
        return pts.to_vec();
    }
    let first = pts[0];
    let last = pts[pts.len() - 1];
    let mut max_d_sq = 0.0_f64;
    let mut max_idx = 0_usize;

    for (i, &p) in pts.iter().enumerate().skip(1).take(pts.len() - 2) {
        let d_sq = point_to_segment_dist_sq(p, first, last);
        if d_sq > max_d_sq {
            max_d_sq = d_sq;
            max_idx = i;
        }
    }

    if max_d_sq > epsilon * epsilon {
        let mut left = rdp_simplify(&pts[..=max_idx], epsilon);
        let right = rdp_simplify(&pts[max_idx..], epsilon);
        left.pop();
        left.extend(right);
        left
    } else {
        vec![first, last]
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;

    #[test]
    fn recognizes_hand_drawn_straight_line() {
        let pts: Vec<StrokePoint> = (0..20)
            .map(|i| {
                let x = i as f64 * 10.0;
                let wobble = if i % 2 == 0 { 1.2 } else { -1.2 };
                StrokePoint::simple(x, 50.0 + wobble, 0.5)
            })
            .collect();
        let snapped = recognize_shape(&pts).unwrap();
        assert!((snapped.first().unwrap().pos.x - 0.0).abs() < 1e-6);
        assert!((snapped.last().unwrap().pos.x - 190.0).abs() < 1e-6);
        // All points lie collinearly
        for p in &snapped {
            assert!((p.pos.y - 50.0).abs() < 2.0);
        }
    }

    #[test]
    fn recognizes_hand_drawn_circle() {
        let pts: Vec<StrokePoint> = (0..=48)
            .map(|i| {
                let a = (i as f64 / 48.0) * TAU;
                let jitter = if i % 3 == 0 { 1.5 } else { -1.0 };
                StrokePoint::simple(
                    100.0 + (50.0 + jitter) * a.cos(),
                    100.0 + (50.0 + jitter) * a.sin(),
                    0.6,
                )
            })
            .collect();
        let snapped = recognize_shape(&pts).unwrap();
        assert_eq!(snapped.len(), 65);
    }

    #[test]
    fn recognizes_hand_drawn_rectangle() {
        let corners = [
            PagePoint::new(10.0, 10.0),
            PagePoint::new(150.0, 10.0),
            PagePoint::new(150.0, 90.0),
            PagePoint::new(10.0, 90.0),
        ];
        let pts = sample_closed_polygon(&corners, 0.5);
        let snapped = recognize_shape(&pts).unwrap();
        assert!(snapped.len() >= 8);
    }

    #[test]
    fn leaves_freehand_wave_unrecognized() {
        let pts: Vec<StrokePoint> = (0..40)
            .map(|i| {
                let x = i as f64 * 5.0;
                let y = 50.0 + (i as f64 * 0.7).sin() * 30.0;
                StrokePoint::simple(x, y, 0.5)
            })
            .collect();
        assert!(recognize_shape(&pts).is_none());
    }

    #[test]
    fn rejects_degenerate_messy_closed_loop_polygon() {
        // Figure-8 closed loop should NOT be falsely mangled into a triangle or quad.
        let pts: Vec<StrokePoint> = (0..=48)
            .map(|i| {
                let t = (i as f64 / 48.0) * TAU;
                StrokePoint::simple(120.0 + 45.0 * t.sin(), 120.0 + 45.0 * (2.0 * t).sin(), 0.5)
            })
            .collect();
        assert!(recognize_shape(&pts).is_none());
    }
}
