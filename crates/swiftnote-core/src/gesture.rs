//! Stylus micro-gesture recognition (Scribble-to-Erase) in pure Rust.
//!
//! Carefully tuned to detect deliberate back-and-forth scratch-out gestures while strictly
//! avoiding false positives on ordinary cursive handwriting (such as "m", "w", "n", circles,
//! or smooth waves).

use crate::{PagePoint, Rect, StrokePoint};

/// Analyzes a newly finished freehand stroke and returns its bounding box if it is a
/// deliberate back-and-forth **Scribble-to-Erase** scratch-out gesture.
#[must_use]
pub fn detect_scribble_gesture(points: &[StrokePoint]) -> Option<Rect> {
    if points.len() < 10 {
        return None;
    }

    // 1. Compute bounding box and total arc length
    let mut min_x = f64::INFINITY;
    let mut min_y = f64::INFINITY;
    let mut max_x = f64::NEG_INFINITY;
    let mut max_y = f64::NEG_INFINITY;
    let mut total_len = 0.0_f64;

    for (i, pt) in points.iter().enumerate() {
        min_x = min_x.min(pt.pos.x);
        min_y = min_y.min(pt.pos.y);
        max_x = max_x.max(pt.pos.x);
        max_y = max_y.max(pt.pos.y);
        if i > 0 {
            total_len += pt.pos.distance(points[i - 1].pos);
        }
    }

    let w = max_x - min_x;
    let h = max_y - min_y;
    let diag = (w * w + h * h).sqrt();
    if diag < 22.0 || w.max(h) < 20.0 || total_len < 65.0 {
        return None;
    }

    // Scribble back-and-forth has high path density relative to its bounding diagonal
    // (a single stroke or gentle wave has ratio ~1.0–1.8; a 3+ pass scratch-out has >= 2.4).
    let density = total_len / diag;
    if density < 2.35 {
        return None;
    }

    // 2. Resample coarse directional legs (step >= 7 px) to ignore micro hand jitter
    let mut coarse: Vec<PagePoint> = Vec::with_capacity(32);
    coarse.push(points[0].pos);
    for pt in &points[1..] {
        if let Some(&prev) = coarse.last() {
            if pt.pos.distance(prev) >= 7.0 {
                coarse.push(pt.pos);
            }
        }
    }
    if let Some(last_pt) = points.last() {
        if coarse
            .last()
            .is_none_or(|&p| p.distance(last_pt.pos) >= 2.0)
        {
            coarse.push(last_pt.pos);
        }
    }
    if coarse.len() < 6 {
        return None;
    }

    // 3. Count sharp directional reversals (> ~120 deg, dot < -0.50) between non-trivial segments
    let mut reversals: usize = 0;
    let mut prev_dir: Option<(f64, f64)> = None;
    for pair in coarse.windows(2) {
        let dx = pair[1].x - pair[0].x;
        let dy = pair[1].y - pair[0].y;
        let len = (dx * dx + dy * dy).sqrt();
        if len < 5.0 {
            continue;
        }
        let dir = (dx / len, dy / len);
        if let Some((px, py)) = prev_dir {
            let dot = px * dir.0 + py * dir.1;
            if dot < -0.45 {
                reversals += 1;
                prev_dir = Some(dir);
            } else if dot < 0.70 {
                prev_dir = Some(dir);
            }
        } else {
            prev_dir = Some(dir);
        }
    }

    if reversals < 3 {
        return None;
    }

    Some(
        Rect {
            min_x,
            min_y,
            max_x,
            max_y,
        }
        .expanded(4.0),
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    fn mk_pts(coords: &[(f64, f64)]) -> Vec<StrokePoint> {
        coords
            .iter()
            .enumerate()
            .map(|(i, &(x, y))| {
                StrokePoint::new(crate::PagePoint::new(x, y), 0.5, 0.0, 0.0, i as u64 * 8)
            })
            .collect()
    }

    #[test]
    fn detects_deliberate_zigzag_scribble_over_word() {
        // 5 back-and-forth horizontal passes across a 60x22 word box
        let mut pts = Vec::new();
        let passes = [
            (10.0, 10.0, 70.0, 14.0),
            (70.0, 14.0, 12.0, 18.0),
            (12.0, 18.0, 72.0, 22.0),
            (72.0, 22.0, 14.0, 26.0),
            (14.0, 26.0, 68.0, 30.0),
        ];
        for (ax, ay, bx, by) in passes {
            for step in 0..5 {
                let t = f64::from(step) / 4.0;
                pts.push((ax + (bx - ax) * t, ay + (by - ay) * t));
            }
        }
        let stroke_pts = mk_pts(&pts);
        let rect = detect_scribble_gesture(&stroke_pts);
        assert!(
            rect.is_some(),
            "deliberate back-and-forth scratch must be detected"
        );
    }

    #[test]
    fn ignores_normal_handwriting_waves_and_circles() {
        // 1. Smooth horizontal wave ("mmmm" cursive) — forward motion without 180-deg backtracks
        let wave: Vec<(f64, f64)> = (0..30)
            .map(|i| {
                let x = 10.0 + f64::from(i) * 5.0;
                let y = 40.0 + (f64::from(i) * 0.7).sin() * 12.0;
                (x, y)
            })
            .collect();
        assert!(
            detect_scribble_gesture(&mk_pts(&wave)).is_none(),
            "forward cursive wave must NOT trigger scribble erase"
        );

        // 2. Circle
        let circle: Vec<(f64, f64)> = (0..32)
            .map(|i| {
                let a = f64::from(i) * std::f64::consts::TAU / 31.0;
                (100.0 + a.cos() * 35.0, 100.0 + a.sin() * 35.0)
            })
            .collect();
        assert!(
            detect_scribble_gesture(&mk_pts(&circle)).is_none(),
            "circle must NOT trigger scribble erase"
        );
    }
}
