use serde::{Deserialize, Serialize};

use crate::{BrushKind, BrushStyle, PagePoint, Rect};

/// Unique identifier for a stroke within a page.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord, Serialize, Deserialize)]
pub struct StrokeId(pub u64);

/// A single sampled stylus/pointer point along a stroke.
#[derive(Debug, Clone, Copy, PartialEq, Serialize, Deserialize)]
pub struct StrokePoint {
    pub pos: PagePoint,
    /// Normalized stylus pressure in `[0.0, 1.0]`.
    pub pressure: f32,
    /// Normalized X tilt in `[-1.0, 1.0]`.
    pub tilt_x: f32,
    /// Normalized Y tilt in `[-1.0, 1.0]`.
    pub tilt_y: f32,
    /// Event timestamp in milliseconds.
    pub timestamp_ms: u64,
}

impl StrokePoint {
    #[must_use]
    pub fn new(pos: PagePoint, pressure: f32, tilt_x: f32, tilt_y: f32, timestamp_ms: u64) -> Self {
        let safe_pos = PagePoint::sanitized(pos.x, pos.y);
        let safe_pressure = if pressure.is_finite() {
            pressure.clamp(0.0, 1.0)
        } else {
            0.5
        };
        let safe_tx = if tilt_x.is_finite() {
            tilt_x.clamp(-1.0, 1.0)
        } else {
            0.0
        };
        let safe_ty = if tilt_y.is_finite() {
            tilt_y.clamp(-1.0, 1.0)
        } else {
            0.0
        };
        Self {
            pos: safe_pos,
            pressure: safe_pressure,
            tilt_x: safe_tx,
            tilt_y: safe_ty,
            timestamp_ms,
        }
    }

    #[must_use]
    pub fn simple(x: f64, y: f64, pressure: f32) -> Self {
        Self::new(PagePoint::sanitized(x, y), pressure, 0.0, 0.0, 0)
    }

    #[must_use]
    pub fn lerp(self, other: Self, t: f64) -> Self {
        let tf = t.clamp(0.0, 1.0) as f32;
        let ts = if other.timestamp_ms >= self.timestamp_ms {
            self.timestamp_ms
                + ((other.timestamp_ms - self.timestamp_ms) as f64 * t.clamp(0.0, 1.0)) as u64
        } else {
            self.timestamp_ms
        };
        Self::new(
            self.pos.lerp(other.pos, t.clamp(0.0, 1.0)),
            self.pressure + (other.pressure - self.pressure) * tf,
            self.tilt_x + (other.tilt_x - self.tilt_x) * tf,
            self.tilt_y + (other.tilt_y - self.tilt_y) * tf,
            ts,
        )
    }
}

/// Complete vector ink stroke with cached conservative bounding box.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Stroke {
    pub id: StrokeId,
    pub style: BrushStyle,
    pub points: Vec<StrokePoint>,
    pub bounds: Rect,
}

impl Stroke {
    #[must_use]
    pub fn new(id: StrokeId, style: BrushStyle, points: Vec<StrokePoint>) -> Option<Self> {
        let bounds = compute_bounds(&points, style)?;
        Some(Self {
            id,
            style,
            points,
            bounds,
        })
    }

    /// Recomputes and updates cached bounds after mutating points.
    pub fn recompute_bounds(&mut self) {
        if let Some(bounds) = compute_bounds(&self.points, self.style) {
            self.bounds = bounds;
        }
    }
}

#[must_use]
pub fn compute_bounds(points: &[StrokePoint], style: BrushStyle) -> Option<Rect> {
    let first = points.first()?;
    let mut min_x = first.pos.x;
    let mut min_y = first.pos.y;
    let mut max_x = first.pos.x;
    let mut max_y = first.pos.y;
    for pt in &points[1..] {
        min_x = min_x.min(pt.pos.x);
        min_y = min_y.min(pt.pos.y);
        max_x = max_x.max(pt.pos.x);
        max_y = max_y.max(pt.pos.y);
    }
    Some(
        Rect {
            min_x,
            min_y,
            max_x,
            max_y,
        }
        .expanded(style.max_half_width() + 1.0),
    )
}

/// Computes effective stroke half-width at a sample given brush style and stroke direction.
#[must_use]
pub fn effective_radius(style: BrushStyle, point: StrokePoint, dir_x: f64, dir_y: f64) -> f64 {
    let base_radius = f64::from(style.width) * 0.5;
    let sens = f64::from(style.pressure_sensitivity);
    // Smooth pressure curve: pressure 0.5 => ~1.0x, 0.0 => (1 - 0.75*sens), 1.0 => (1 + 0.45*sens)
    let p = f64::from(point.pressure).clamp(0.0, 1.0);
    let pressure_scale = (1.0 - 0.75 * sens) + (1.2 * sens) * p.powf(0.85);

    match style.kind {
        BrushKind::Pen => (base_radius * pressure_scale).max(0.35),
        BrushKind::Pencil => {
            let tilt_mag =
                f64::from((point.tilt_x * point.tilt_x + point.tilt_y * point.tilt_y).sqrt())
                    .clamp(0.0, 1.0);
            let tilt_boost = 1.0 + 0.5 * tilt_mag;
            (base_radius * pressure_scale * tilt_boost).max(0.4)
        }
        BrushKind::Calligraphy { nib_angle_rad } => {
            let angle = f64::from(nib_angle_rad);
            let nx = angle.cos();
            let ny = angle.sin();
            let len = (dir_x * dir_x + dir_y * dir_y).sqrt();
            let cross = if len > 1e-6 {
                ((dir_x * ny - dir_y * nx) / len).abs()
            } else {
                0.7
            };
            // Thin along nib axis, wide perpendicular to nib axis.
            let nib_factor = 0.25 + 0.85 * cross;
            (base_radius * pressure_scale * nib_factor).max(0.35)
        }
        BrushKind::HighlighterRound | BrushKind::HighlighterSquare => base_radius.max(1.0),
    }
}

/// Low-latency velocity-adaptive point smoother (One-Euro inspired) for raw digitizer input.
#[derive(Debug, Clone)]
pub struct StrokeSmoother {
    min_distance_sq: f64,
    last: Option<StrokePoint>,
}

impl StrokeSmoother {
    /// Creates a smoother with minimum spacing `min_distance` in page pixels.
    #[must_use]
    pub fn new(min_distance: f64) -> Self {
        let d = if min_distance.is_finite() && min_distance >= 0.0 {
            min_distance
        } else {
            0.5
        };
        Self {
            min_distance_sq: d * d,
            last: None,
        }
    }

    pub fn reset(&mut self) {
        self.last = None;
    }

    /// Feeds one raw sample and returns a smoothed point if it moved enough to emit.
    #[must_use]
    pub fn push(&mut self, raw: StrokePoint) -> Option<StrokePoint> {
        let Some(prev) = self.last else {
            self.last = Some(raw);
            return Some(raw);
        };

        let dist_sq = prev.pos.distance_sq(raw.pos);
        if dist_sq < self.min_distance_sq {
            return None;
        }

        // Velocity-adaptive alpha: slow movement smooths jitter strongly (0.35),
        // fast movement follows raw stylus closely (up to 0.88) to keep latency minimal.
        let dist = dist_sq.sqrt();
        let alpha = (0.35 + (dist / 18.0) * 0.53).clamp(0.35, 0.88);
        let p_alpha = 0.45_f32;

        let smoothed = StrokePoint::new(
            prev.pos.lerp(raw.pos, alpha),
            prev.pressure + (raw.pressure - prev.pressure) * p_alpha,
            prev.tilt_x + (raw.tilt_x - prev.tilt_x) * p_alpha,
            prev.tilt_y + (raw.tilt_y - prev.tilt_y) * p_alpha,
            raw.timestamp_ms,
        );
        self.last = Some(smoothed);
        Some(smoothed)
    }
}

/// Reusable scratch buffer for variable-width stroke ribbon tessellation (zero hot-path allocs).
#[derive(Debug, Default)]
pub struct StrokeOutlineBuilder {
    pub left: Vec<PagePoint>,
    pub right: Vec<PagePoint>,
}

impl StrokeOutlineBuilder {
    #[must_use]
    pub fn with_capacity(points_capacity: usize) -> Self {
        Self {
            left: Vec::with_capacity(points_capacity),
            right: Vec::with_capacity(points_capacity),
        }
    }

    /// Builds left/right ribbon offset vertices for `points` into internal scratch buffers.
    ///
    /// Returns `false` if fewer than 2 points exist (caller should render a dot/cap instead).
    pub fn build_ribbon(&mut self, points: &[StrokePoint], style: BrushStyle) -> bool {
        self.left.clear();
        self.right.clear();

        if points.len() < 2 {
            return false;
        }

        self.left.reserve(points.len());
        self.right.reserve(points.len());

        let mut last_dir = (1.0_f64, 0.0_f64);

        for i in 0..points.len() {
            let (dx, dy) = if i == 0 {
                (
                    points[1].pos.x - points[0].pos.x,
                    points[1].pos.y - points[0].pos.y,
                )
            } else if i == points.len() - 1 {
                (
                    points[i].pos.x - points[i - 1].pos.x,
                    points[i].pos.y - points[i - 1].pos.y,
                )
            } else {
                (
                    points[i + 1].pos.x - points[i - 1].pos.x,
                    points[i + 1].pos.y - points[i - 1].pos.y,
                )
            };

            let len = (dx * dx + dy * dy).sqrt();
            let (ux, uy) = if len > 1e-6 {
                let u = (dx / len, dy / len);
                last_dir = u;
                u
            } else {
                last_dir
            };

            // Perpendicular normal
            let nx = -uy;
            let ny = ux;
            let r = effective_radius(style, points[i], ux, uy);
            let p = points[i].pos;
            self.left.push(PagePoint::new(p.x + nx * r, p.y + ny * r));
            self.right.push(PagePoint::new(p.x - nx * r, p.y - ny * r));
        }

        true
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use crate::Color;

    #[test]
    fn pressure_and_nan_are_clamped_and_sanitized() {
        let pt = StrokePoint::new(PagePoint::new(f64::NAN, 10.0), 5.0, -3.0, f32::NAN, 100);
        assert_eq!(pt.pos, PagePoint::new(0.0, 10.0));
        assert_eq!(pt.pressure, 1.0);
        assert_eq!(pt.tilt_x, -1.0);
        assert_eq!(pt.tilt_y, 0.0);
    }

    #[test]
    fn pressure_increases_pen_radius_monotonically() {
        let style = BrushStyle::new(BrushKind::Pen, Color::BLACK, 4.0, 0.8);
        let r_low = effective_radius(style, StrokePoint::simple(0.0, 0.0, 0.1), 1.0, 0.0);
        let r_mid = effective_radius(style, StrokePoint::simple(0.0, 0.0, 0.5), 1.0, 0.0);
        let r_high = effective_radius(style, StrokePoint::simple(0.0, 0.0, 1.0), 1.0, 0.0);
        assert!(r_low < r_mid && r_mid < r_high);
    }

    #[test]
    fn calligraphy_varies_with_stroke_direction() {
        let style = BrushStyle::new(
            BrushKind::Calligraphy { nib_angle_rad: 0.0 },
            Color::BLACK,
            6.0,
            0.0,
        );
        let p = StrokePoint::simple(0.0, 0.0, 0.5);
        let along_nib = effective_radius(style, p, 1.0, 0.0);
        let across_nib = effective_radius(style, p, 0.0, 1.0);
        assert!(across_nib > along_nib * 2.5);
    }

    #[test]
    fn smoother_deduplicates_zero_distance_points() {
        let mut smoother = StrokeSmoother::new(0.75);
        assert!(smoother
            .push(StrokePoint::simple(10.0, 10.0, 0.5))
            .is_some());
        assert!(smoother
            .push(StrokePoint::simple(10.1, 10.1, 0.5))
            .is_none());
        assert!(smoother
            .push(StrokePoint::simple(15.0, 10.0, 0.8))
            .is_some());
    }

    #[test]
    fn ribbon_builder_handles_coincident_points_without_nan() {
        let style = BrushStyle::new(BrushKind::Pen, Color::BLACK, 4.0, 0.5);
        let pts = vec![
            StrokePoint::simple(5.0, 5.0, 0.5),
            StrokePoint::simple(5.0, 5.0, 0.5),
            StrokePoint::simple(10.0, 5.0, 0.7),
        ];
        let mut builder = StrokeOutlineBuilder::with_capacity(8);
        assert!(builder.build_ribbon(&pts, style));
        assert_eq!(builder.left.len(), 3);
        assert_eq!(builder.right.len(), 3);
        for p in builder.left.iter().chain(builder.right.iter()) {
            assert!(p.x.is_finite() && p.y.is_finite());
        }
    }
}
