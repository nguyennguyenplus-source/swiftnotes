use std::f64::consts::TAU;

use serde::{Deserialize, Serialize};

use crate::{point_to_segment_dist_sq, PagePoint, ShapeKind, StrokePoint};

/// Parametric descriptor emitted by `recognize_shape_descriptor` so Hold-to-Shape can commit
/// a live editable `ShapeEntity` instead of a static stroke.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct RecognizedShape {
    pub kind: ShapeKind,
    pub x: f64,
    pub y: f64,
    pub width: f64,
    pub height: f64,
    pub rotation_rad: f64,
}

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
/// from a hand-drawn stroke. Uses competitive error scoring so hand-drawn squares/rectangles with
/// slightly rounded corners snap cleanly to razor-sharp 90-degree corners instead of ellipses.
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
    if close_dist > (diag * 0.30).max(24.0) || width < 14.0 || height < 14.0 {
        return None;
    }

    let cx = (min_x + max_x) * 0.5;
    let cy = (min_y + max_y) * 0.5;
    let rx = width * 0.5;
    let ry = height * 0.5;

    // 2a. Normalized Axis-Aligned Rectangle fit error (fraction of diagonal)
    let rect_err_norm: f64 = points
        .iter()
        .map(|pt| {
            let dx = (pt.pos.x - min_x).abs().min((pt.pos.x - max_x).abs());
            let dy = (pt.pos.y - min_y).abs().min((pt.pos.y - max_y).abs());
            dx.min(dy)
        })
        .sum::<f64>()
        / (points.len() as f64 * diag);

    // Check that all 4 sides of the bounding box are actually visited (prevents matching a C-shape or triangle!)
    let side_tol = (diag * 0.14).max(12.0);
    let mut hit_top = false;
    let mut hit_bot = false;
    let mut hit_left = false;
    let mut hit_right = false;
    for pt in points {
        if (pt.pos.y - min_y).abs() <= side_tol && (pt.pos.x - cx).abs() < rx * 0.65 {
            hit_top = true;
        }
        if (pt.pos.y - max_y).abs() <= side_tol && (pt.pos.x - cx).abs() < rx * 0.65 {
            hit_bot = true;
        }
        if (pt.pos.x - min_x).abs() <= side_tol && (pt.pos.y - cy).abs() < ry * 0.65 {
            hit_left = true;
        }
        if (pt.pos.x - max_x).abs() <= side_tol && (pt.pos.y - cy).abs() < ry * 0.65 {
            hit_right = true;
        }
    }
    let covers_four_sides = hit_top && hit_bot && hit_left && hit_right;
    // Also check polygon area vs bounding box area (a true square/rect fills ~0.78..1.05 of bbox; a circle fills ~0.785; a figure-8 fills ~0.0)
    let raw_pts: Vec<PagePoint> = points.iter().map(|p| p.pos).collect();
    let poly_area = shoelace_area(&raw_pts);
    let bbox_area = (width * height).max(1.0);
    let fill_ratio = poly_area / bbox_area;

    // 2b. Normalized Ellipse / Circle radial error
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

    // Competitive decision between Axis-Aligned Rectangle/Square vs Circle/Ellipse:
    // A hand-drawn square has fill_ratio > 0.84 and very low rect_err_norm (< 0.055),
    // whereas a circle has fill_ratio ~ 0.785 and ellipse_err < 0.10.
    let rect_candidate = covers_four_sides && fill_ratio > 0.72 && rect_err_norm < 0.068;
    let ellipse_candidate = fill_ratio > 0.62 && ellipse_err < 0.135;

    if rect_candidate && (!ellipse_candidate || rect_err_norm * 2.1 < ellipse_err) {
        // Snap near-squares (aspect <= 1.12) to a crisp exact square!
        let aspect = (width / height).max(height / width);
        let (x0, y0, x1, y1) = if aspect <= 1.12 {
            let side = (width + height) * 0.5;
            (
                cx - side * 0.5,
                cy - side * 0.5,
                cx + side * 0.5,
                cy + side * 0.5,
            )
        } else {
            (min_x, min_y, max_x, max_y)
        };
        let rect_corners = [
            PagePoint::new(x0, y0),
            PagePoint::new(x1, y0),
            PagePoint::new(x1, y1),
            PagePoint::new(x0, y1),
        ];
        return Some(sample_closed_polygon(&rect_corners, avg_p));
    }

    if ellipse_candidate {
        let aspect = (rx / ry).max(ry / rx);
        let (final_rx, final_ry) = if aspect <= 1.18 {
            let avg_r = (rx + ry) * 0.5;
            (avg_r, avg_r)
        } else {
            (rx, ry)
        };
        return Some(sample_ellipse(cx, cy, final_rx, final_ry, avg_p));
    }

    // 2c. General Polygon simplification (RDP + collinear vertex merge) for rotated rectangles / triangles
    let mut corners = rdp_simplify(&raw_pts, (diag * 0.068).max(6.0));
    if corners.len() > 2 && corners[0].distance(*corners.last()?) < (diag * 0.22).max(16.0) {
        corners.pop();
    }
    // If start/end split one edge into 2 collinear pieces (e.g. 5 corners -> 4), merge the flattest vertex!
    while corners.len() > 4 {
        let Some(flat_idx) = find_flattest_vertex(&corners, 0.86) else {
            break;
        };
        corners.remove(flat_idx);
    }

    if (corners.len() == 4 || corners.len() == 3) && polygon_fit_is_valid(points, &corners, diag) {
        return Some(sample_closed_polygon(&corners, avg_p));
    }

    None
}

/// Recognizes a hand-drawn stroke into a live parametric `RecognizedShape` (Line, Rectangle,
/// Ellipse, or TriangleIso) so Hold-to-Shape produces a fully editable `ShapeEntity`.
#[must_use]
pub fn recognize_shape_descriptor(points: &[StrokePoint]) -> Option<RecognizedShape> {
    if points.len() < 4 {
        return None;
    }
    let first = points[0];
    let last = *points.last()?;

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

    // 1. Straight line
    let chord = first.pos.distance(last.pos);
    if chord > 14.0 && arc_len / chord < 1.12 {
        let max_dev_sq = points
            .iter()
            .map(|pt| point_to_segment_dist_sq(pt.pos, first.pos, last.pos))
            .fold(0.0_f64, f64::max);
        let tol = (chord * 0.055).max(4.5);
        if max_dev_sq <= tol * tol {
            let cx = (first.pos.x + last.pos.x) * 0.5;
            let cy = (first.pos.y + last.pos.y) * 0.5;
            let ang = (last.pos.y - first.pos.y).atan2(last.pos.x - first.pos.x);
            let h = 20.0;
            return Some(RecognizedShape {
                kind: ShapeKind::Line,
                x: cx - chord * 0.5,
                y: cy - h * 0.5,
                width: chord,
                height: h,
                rotation_rad: ang,
            });
        }
    }

    let close_dist = first.pos.distance(last.pos);
    if close_dist > (diag * 0.30).max(24.0) || width < 14.0 || height < 14.0 {
        return None;
    }

    let cx = (min_x + max_x) * 0.5;
    let cy = (min_y + max_y) * 0.5;
    let rx = width * 0.5;
    let ry = height * 0.5;

    let rect_err_norm: f64 = points
        .iter()
        .map(|pt| {
            let dx = (pt.pos.x - min_x).abs().min((pt.pos.x - max_x).abs());
            let dy = (pt.pos.y - min_y).abs().min((pt.pos.y - max_y).abs());
            dx.min(dy)
        })
        .sum::<f64>()
        / (points.len() as f64 * diag);

    let side_tol = (diag * 0.14).max(12.0);
    let mut hit_top = false;
    let mut hit_bot = false;
    let mut hit_left = false;
    let mut hit_right = false;
    for pt in points {
        if (pt.pos.y - min_y).abs() <= side_tol && (pt.pos.x - cx).abs() < rx * 0.65 {
            hit_top = true;
        }
        if (pt.pos.y - max_y).abs() <= side_tol && (pt.pos.x - cx).abs() < rx * 0.65 {
            hit_bot = true;
        }
        if (pt.pos.x - min_x).abs() <= side_tol && (pt.pos.y - cy).abs() < ry * 0.65 {
            hit_left = true;
        }
        if (pt.pos.x - max_x).abs() <= side_tol && (pt.pos.y - cy).abs() < ry * 0.65 {
            hit_right = true;
        }
    }
    let covers_four_sides = hit_top && hit_bot && hit_left && hit_right;
    let raw_pts: Vec<PagePoint> = points.iter().map(|p| p.pos).collect();
    let poly_area = shoelace_area(&raw_pts);
    let fill_ratio = poly_area / (width * height).max(1.0);

    let ellipse_err: f64 = points
        .iter()
        .map(|pt| {
            let nx = (pt.pos.x - cx) / rx;
            let ny = (pt.pos.y - cy) / ry;
            ((nx * nx + ny * ny).sqrt() - 1.0).abs()
        })
        .sum::<f64>()
        / points.len() as f64;

    let rect_candidate = covers_four_sides && fill_ratio > 0.72 && rect_err_norm < 0.068;
    let ellipse_candidate = fill_ratio > 0.62 && ellipse_err < 0.135;

    if rect_candidate && (!ellipse_candidate || rect_err_norm * 2.1 < ellipse_err) {
        let aspect = (width / height).max(height / width);
        let (x, y, w, h) = if aspect <= 1.12 {
            let side = (width + height) * 0.5;
            (cx - side * 0.5, cy - side * 0.5, side, side)
        } else {
            (min_x, min_y, width, height)
        };
        return Some(RecognizedShape {
            kind: ShapeKind::Rectangle,
            x,
            y,
            width: w,
            height: h,
            rotation_rad: 0.0,
        });
    }

    if ellipse_candidate {
        let aspect = (rx / ry).max(ry / rx);
        let (frx, fry) = if aspect <= 1.18 {
            let avg = (rx + ry) * 0.5;
            (avg, avg)
        } else {
            (rx, ry)
        };
        return Some(RecognizedShape {
            kind: ShapeKind::Ellipse,
            x: cx - frx,
            y: cy - fry,
            width: frx * 2.0,
            height: fry * 2.0,
            rotation_rad: 0.0,
        });
    }

    let mut corners = rdp_simplify(&raw_pts, (diag * 0.068).max(6.0));
    if corners.len() > 2 && corners[0].distance(*corners.last()?) < (diag * 0.22).max(16.0) {
        corners.pop();
    }
    while corners.len() > 4 {
        let Some(flat_idx) = find_flattest_vertex(&corners, 0.86) else {
            break;
        };
        corners.remove(flat_idx);
    }
    if (corners.len() == 3 || corners.len() == 4) && polygon_fit_is_valid(points, &corners, diag) {
        return Some(RecognizedShape {
            kind: if corners.len() == 3 {
                ShapeKind::TriangleIso
            } else {
                ShapeKind::Rectangle
            },
            x: min_x,
            y: min_y,
            width,
            height,
            rotation_rad: 0.0,
        });
    }

    None
}

fn shoelace_area(pts: &[PagePoint]) -> f64 {
    if pts.len() < 3 {
        return 0.0;
    }
    let mut area2 = 0.0_f64;
    for i in 0..pts.len() {
        let a = pts[i];
        let b = pts[(i + 1) % pts.len()];
        area2 += a.x * b.y - b.x * a.y;
    }
    area2.abs() * 0.5
}

fn find_flattest_vertex(corners: &[PagePoint], min_cos: f64) -> Option<usize> {
    let n = corners.len();
    if n < 4 {
        return None;
    }
    let mut best_cos = min_cos;
    let mut best_idx = None;
    for i in 0..n {
        let prev = corners[(i + n - 1) % n];
        let curr = corners[i];
        let next = corners[(i + 1) % n];
        let v1x = curr.x - prev.x;
        let v1y = curr.y - prev.y;
        let v2x = next.x - curr.x;
        let v2y = next.y - curr.y;
        let l1 = (v1x * v1x + v1y * v1y).sqrt();
        let l2 = (v2x * v2x + v2y * v2y).sqrt();
        if l1 < 1e-6 || l2 < 1e-6 {
            return Some(i);
        }
        let cos_a = (v1x * v2x + v1y * v2y) / (l1 * l2);
        if cos_a > best_cos {
            best_cos = cos_a;
            best_idx = Some(i);
        }
    }
    best_idx
}

/// Validates that `corners` forms a non-degenerate polygon with sufficient area and that the
/// user's raw stroke samples closely follow the polygon edges (prevents snapping messy loops).
fn polygon_fit_is_valid(points: &[StrokePoint], corners: &[PagePoint], diag: f64) -> bool {
    if corners.len() < 3 || points.is_empty() {
        return false;
    }
    let area = shoelace_area(corners);
    if area < (diag * diag * 0.06).max(120.0) {
        return false;
    }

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

/// Emits razor-sharp geometric polygon vertices with crisp edge subdivisions so every vertex
/// angle is preserved at exact 90°/sharp geometry without Catmull-Rom pillowing.
fn sample_closed_polygon(corners: &[PagePoint], pressure: f32) -> Vec<StrokePoint> {
    let mut out = Vec::with_capacity(corners.len() * 8 + 1);
    for i in 0..corners.len() {
        let a = corners[i];
        let b = corners[(i + 1) % corners.len()];
        let steps = ((a.distance(b) / 14.0).ceil() as usize).clamp(2, 24);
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
    fn recognizes_noisy_hand_drawn_square_with_rounded_corners_and_wobble() {
        // Reproduces user screenshot: freehand square starting mid-edge with wavy sides & soft corners
        let mut pts = Vec::new();
        // Top edge (slightly wavy)
        for i in 0..=20 {
            let t = i as f64 / 20.0;
            pts.push(StrokePoint::simple(
                100.0 + t * 200.0,
                100.0 + (t * std::f64::consts::PI).sin() * 4.5,
                0.55,
            ));
        }
        // Right edge
        for i in 1..=20 {
            let t = i as f64 / 20.0;
            pts.push(StrokePoint::simple(
                300.0 + (t * 4.0).sin() * 4.0,
                100.0 + t * 195.0,
                0.55,
            ));
        }
        // Bottom edge
        for i in 1..=20 {
            let t = i as f64 / 20.0;
            pts.push(StrokePoint::simple(
                300.0 - t * 202.0,
                295.0 + (t * 3.5).cos() * 3.5,
                0.55,
            ));
        }
        // Left edge closing near start
        for i in 1..=19 {
            let t = i as f64 / 20.0;
            pts.push(StrokePoint::simple(
                98.0 + (t * 2.5).sin() * 3.0,
                295.0 - t * 190.0,
                0.55,
            ));
        }
        let snapped = recognize_shape(&pts).expect("wobbly hand-drawn square must snap");
        // Verify crisp exact horizontal/vertical edges (not an ellipse!)
        let min_x = snapped
            .iter()
            .map(|p| p.pos.x)
            .fold(f64::INFINITY, f64::min);
        let max_x = snapped
            .iter()
            .map(|p| p.pos.x)
            .fold(f64::NEG_INFINITY, f64::max);
        let min_y = snapped
            .iter()
            .map(|p| p.pos.y)
            .fold(f64::INFINITY, f64::min);
        let max_y = snapped
            .iter()
            .map(|p| p.pos.y)
            .fold(f64::NEG_INFINITY, f64::max);
        // Should snap to an exact square!
        assert!(((max_x - min_x) - (max_y - min_y)).abs() < 1e-4);
        // Every snapped point must lie strictly on one of the 4 straight edges!
        for p in &snapped {
            let on_v = (p.pos.x - min_x).abs() < 1e-4 || (p.pos.x - max_x).abs() < 1e-4;
            let on_h = (p.pos.y - min_y).abs() < 1e-4 || (p.pos.y - max_y).abs() < 1e-4;
            assert!(on_v || on_h, "point {p:?} not on exact rectangle edge");
        }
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
        let pts: Vec<StrokePoint> = (0..=48)
            .map(|i| {
                let t = (i as f64 / 48.0) * TAU;
                StrokePoint::simple(120.0 + 45.0 * t.sin(), 120.0 + 45.0 * (2.0 * t).sin(), 0.5)
            })
            .collect();
        assert!(recognize_shape(&pts).is_none());
    }
}
