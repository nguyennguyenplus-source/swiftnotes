use std::collections::VecDeque;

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
        let tc = t.clamp(0.0, 1.0);
        let tf = tc as f32;
        let ts = if other.timestamp_ms >= self.timestamp_ms {
            self.timestamp_ms + ((other.timestamp_ms - self.timestamp_ms) as f64 * tc) as u64
        } else {
            self.timestamp_ms
        };
        Self::new(
            self.pos.lerp(other.pos, tc),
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
        .expanded(style.max_half_width() + 2.0),
    )
}

/// Computes effective stroke half-width at a sample given brush style and stroke direction.
#[must_use]
pub fn effective_radius(style: BrushStyle, point: StrokePoint, dir_x: f64, dir_y: f64) -> f64 {
    let base_radius = f64::from(style.width) * 0.5;
    let sens = f64::from(style.pressure_sensitivity);
    // Smooth pressure curve: pressure 0.5 => ~1.0x, 0.0 => (1 - 0.70*sens), 1.0 => (1 + 0.45*sens)
    let p = f64::from(point.pressure).clamp(0.0, 1.0);
    let pressure_scale = (1.0 - 0.70 * sens) + (1.15 * sens) * p.powf(0.85);

    match style.kind {
        BrushKind::Pen => (base_radius * pressure_scale).max(0.4),
        BrushKind::Pencil => {
            let tilt_mag =
                f64::from((point.tilt_x * point.tilt_x + point.tilt_y * point.tilt_y).sqrt())
                    .clamp(0.0, 1.0);
            let tilt_boost = 1.0 + 0.5 * tilt_mag;
            (base_radius * pressure_scale * tilt_boost).max(0.45)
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
            let nib_factor = 0.28 + 0.82 * cross;
            (base_radius * pressure_scale * nib_factor).max(0.4)
        }
        BrushKind::HighlighterRound | BrushKind::HighlighterSquare => base_radius.max(1.0),
    }
}

/// Stabilization presets modeled after Xournal++'s Deadzone + Velocity-Gaussian pipeline.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default, Serialize, Deserialize)]
pub enum StabilizerPreset {
    /// Raw minimal dedupe only (lowest latency).
    Off,
    /// Light deadzone + fast Gaussian averaging (crisp fast handwriting).
    Light,
    /// Xournal++ balanced feel: Deadzone + Velocity-adaptive Gaussian averaging (default).
    #[default]
    Medium,
    /// Strong smoothing for slow diagrams and calligraphy.
    Strong,
}

impl StabilizerPreset {
    #[must_use]
    pub const fn params(self) -> (f64, usize, f64) {
        // (deadzone_radius_px, gaussian_window_len, base_sigma)
        match self {
            Self::Off => (0.25, 1, 0.2),
            Self::Light => (0.45, 3, 0.85),
            Self::Medium => (0.65, 5, 1.35),
            Self::Strong => (1.1, 7, 2.0),
        }
    }
}

/// Xournal++-inspired dual-stage stroke stabilizer:
/// 1. **Deadzone Preprocessor** — suppresses hand micro-tremors when stationary while shifting
///    smoothly on exit (never drops the initial `down` sample).
/// 2. **Velocity-Adaptive Gaussian Averaging** — averages recent points with Gaussian weights
///    whose spread narrows automatically during fast strokes so lag stays near zero.
#[derive(Debug, Clone)]
pub struct StrokeSmoother {
    preset: StabilizerPreset,
    deadzone_radius: f64,
    window_len: usize,
    base_sigma: f64,
    deadzone_anchor: Option<PagePoint>,
    window: VecDeque<StrokePoint>,
    last_emitted: Option<StrokePoint>,
    last_raw: Option<StrokePoint>,
}

impl Default for StrokeSmoother {
    fn default() -> Self {
        Self::from_preset(StabilizerPreset::default())
    }
}

impl StrokeSmoother {
    /// Creates a smoother from a [`StabilizerPreset`].
    #[must_use]
    pub fn from_preset(preset: StabilizerPreset) -> Self {
        let (deadzone_radius, window_len, base_sigma) = preset.params();
        Self {
            preset,
            deadzone_radius,
            window_len,
            base_sigma,
            deadzone_anchor: None,
            window: VecDeque::with_capacity(window_len + 1),
            last_emitted: None,
            last_raw: None,
        }
    }

    /// Creates a smoother with custom minimum deadzone radius (backwards-compatible constructor).
    #[must_use]
    pub fn new(min_distance: f64) -> Self {
        let d = if min_distance.is_finite() && min_distance >= 0.0 {
            min_distance
        } else {
            0.65
        };
        let mut s = Self::from_preset(StabilizerPreset::Medium);
        s.deadzone_radius = d;
        s
    }

    #[must_use]
    pub const fn preset(&self) -> StabilizerPreset {
        self.preset
    }

    pub fn set_preset(&mut self, preset: StabilizerPreset) {
        let (deadzone_radius, window_len, base_sigma) = preset.params();
        self.preset = preset;
        self.deadzone_radius = deadzone_radius;
        self.window_len = window_len;
        self.base_sigma = base_sigma;
        self.reset();
    }

    pub fn reset(&mut self) {
        self.deadzone_anchor = None;
        self.window.clear();
        self.last_emitted = None;
        self.last_raw = None;
    }

    /// Feeds one raw sample and returns a stabilized point if it exited the deadzone.
    /// The very first sample after `reset()` is ALWAYS emitted immediately (0px delay).
    #[must_use]
    pub fn push(&mut self, raw: StrokePoint) -> Option<StrokePoint> {
        self.last_raw = Some(raw);

        let Some(anchor) = self.deadzone_anchor else {
            self.deadzone_anchor = Some(raw.pos);
            self.window.push_back(raw);
            self.last_emitted = Some(raw);
            return Some(raw);
        };

        // Stage 1: Xournal++ Deadzone Preprocessor
        let dist = anchor.distance(raw.pos);
        if dist < self.deadzone_radius {
            return None;
        }

        // Pull the deadzone center forward to the trailing edge of the circle around `raw.pos`
        // (exact Xournal++ Deadzone mechanics: preserves exact direction without sudden jumps).
        let pull = ((dist - self.deadzone_radius) / dist).clamp(0.0, 1.0);
        let preprocessed_pos = if self.preset == StabilizerPreset::Off {
            raw.pos
        } else {
            anchor.lerp(raw.pos, pull)
        };
        self.deadzone_anchor = Some(preprocessed_pos);

        let preprocessed = StrokePoint::new(
            preprocessed_pos,
            raw.pressure,
            raw.tilt_x,
            raw.tilt_y,
            raw.timestamp_ms,
        );

        self.window.push_back(preprocessed);
        while self.window.len() > self.window_len {
            self.window.pop_front();
        }

        // Stage 2: Velocity-Adaptive Gaussian Weighted Averaging
        let stabilized = if self.window.len() <= 1 || self.preset == StabilizerPreset::Off {
            preprocessed
        } else {
            // Fast motion shrinks sigma so the stroke stays tightly glued to the pen tip.
            let velocity_factor = (dist / 14.0).clamp(0.0, 1.0);
            let sigma = (self.base_sigma * (1.0 - 0.65 * velocity_factor)).max(0.35);
            let two_sigma_sq = 2.0 * sigma * sigma;

            let mut sum_w = 0.0_f64;
            let mut sum_x = 0.0_f64;
            let mut sum_y = 0.0_f64;
            let mut sum_p = 0.0_f64;
            let mut sum_tx = 0.0_f64;
            let mut sum_ty = 0.0_f64;

            let n = self.window.len();
            for (idx, pt) in self.window.iter().enumerate() {
                let age = (n - 1 - idx) as f64;
                let w = (-(age * age) / two_sigma_sq).exp();
                sum_w += w;
                sum_x += pt.pos.x * w;
                sum_y += pt.pos.y * w;
                sum_p += f64::from(pt.pressure) * w;
                sum_tx += f64::from(pt.tilt_x) * w;
                sum_ty += f64::from(pt.tilt_y) * w;
            }

            if sum_w > 1e-9 {
                StrokePoint::new(
                    PagePoint::new(sum_x / sum_w, sum_y / sum_w),
                    (sum_p / sum_w) as f32,
                    (sum_tx / sum_w) as f32,
                    (sum_ty / sum_w) as f32,
                    raw.timestamp_ms,
                )
            } else {
                preprocessed
            }
        };

        // Guard against near-duplicate output coordinates
        if let Some(prev) = self.last_emitted {
            if prev.pos.distance_sq(stabilized.pos) < 0.04 {
                return None;
            }
        }
        self.last_emitted = Some(stabilized);
        Some(stabilized)
    }

    /// Flushes the final exact raw lift point when the pen lifts so fast strokes never fall
    /// short of the cursor due to deadzone/averaging tail lag.
    #[must_use]
    pub fn finish(&mut self) -> Option<StrokePoint> {
        let raw = self.last_raw?;
        let emit = match self.last_emitted {
            Some(prev) if prev.pos.distance_sq(raw.pos) >= 0.25 => Some(raw),
            None => Some(raw),
            _ => None,
        };
        self.reset();
        emit
    }
}

/// Reusable scratch buffer for variable-width stroke ribbon tessellation (zero hot-path allocs).
///
/// Produces smooth, miter-safe left/right outline vertices by subdividing sparse segments with
/// Catmull-Rom interpolation so fast strokes stay silky smooth without polygonal kinks.
#[derive(Debug, Default)]
pub struct StrokeOutlineBuilder {
    pub left: Vec<PagePoint>,
    pub right: Vec<PagePoint>,
    /// Start/end cap centers and radii (used for 1-point dot fallback and inspection).
    pub start_cap: Option<(PagePoint, f64)>,
    pub end_cap: Option<(PagePoint, f64)>,
    /// Outward semicircle arc vertices connecting `right[0] -> left[0]` in a single closed contour
    /// (zero winding holes AND zero double-alpha endpoint blobs on semi-transparent Pencil ink!).
    pub start_arc: Vec<PagePoint>,
    /// Outward semicircle arc vertices connecting `left[last] -> right[last]`.
    pub end_arc: Vec<PagePoint>,
    subdivided: Vec<StrokePoint>,
}

impl StrokeOutlineBuilder {
    #[must_use]
    pub fn with_capacity(points_capacity: usize) -> Self {
        Self {
            left: Vec::with_capacity(points_capacity),
            right: Vec::with_capacity(points_capacity),
            start_cap: None,
            end_cap: None,
            start_arc: Vec::with_capacity(6),
            end_arc: Vec::with_capacity(6),
            subdivided: Vec::with_capacity(points_capacity),
        }
    }

    /// Builds smooth left/right ribbon offset vertices for `points` into internal scratch buffers.
    ///
    /// Returns `false` if fewer than 2 distinct points exist (caller should render `start_cap`).
    pub fn build_ribbon(&mut self, points: &[StrokePoint], style: BrushStyle) -> bool {
        self.left.clear();
        self.right.clear();
        self.start_cap = None;
        self.end_cap = None;
        self.start_arc.clear();
        self.end_arc.clear();
        self.subdivided.clear();

        let Some(first) = points.first() else {
            return false;
        };

        if points.len() == 1 {
            let r = effective_radius(style, *first, 1.0, 0.0);
            self.start_cap = Some((first.pos, r));
            return false;
        }

        // Subdivide long segments using centripetal-style Catmull-Rom splines so sparse fast
        // hardware samples (e.g. 60Hz mouse or VMware tablet) become smooth organic curves.
        self.subdivide_catmull_rom(points);

        if self.subdivided.len() < 2 {
            let r = effective_radius(style, *first, 1.0, 0.0);
            self.start_cap = Some((first.pos, r));
            return false;
        }

        let pts = &self.subdivided;
        self.left.reserve(pts.len());
        self.right.reserve(pts.len());

        let mut first_dir = (1.0_f64, 0.0_f64);
        let mut last_dir = (1.0_f64, 0.0_f64);
        let mut first_radius = 0.0_f64;
        let mut last_radius = 0.0_f64;

        for i in 0..pts.len() {
            let (dx, dy) = if i == 0 {
                (pts[1].pos.x - pts[0].pos.x, pts[1].pos.y - pts[0].pos.y)
            } else if i == pts.len() - 1 {
                (
                    pts[i].pos.x - pts[i - 1].pos.x,
                    pts[i].pos.y - pts[i - 1].pos.y,
                )
            } else {
                // Average unit tangents of incoming and outgoing segments for kink-free normals.
                let dx1 = pts[i].pos.x - pts[i - 1].pos.x;
                let dy1 = pts[i].pos.y - pts[i - 1].pos.y;
                let l1 = (dx1 * dx1 + dy1 * dy1).sqrt();
                let dx2 = pts[i + 1].pos.x - pts[i].pos.x;
                let dy2 = pts[i + 1].pos.y - pts[i].pos.y;
                let l2 = (dx2 * dx2 + dy2 * dy2).sqrt();
                if l1 > 1e-6 && l2 > 1e-6 {
                    (dx1 / l1 + dx2 / l2, dy1 / l1 + dy2 / l2)
                } else {
                    (dx1 + dx2, dy1 + dy2)
                }
            };

            let len = (dx * dx + dy * dy).sqrt();
            let (ux, uy) = if len > 1e-6 {
                let u = (dx / len, dy / len);
                last_dir = u;
                u
            } else {
                last_dir
            };
            if i == 0 {
                first_dir = (ux, uy);
            }

            let nx = -uy;
            let ny = ux;
            let r = effective_radius(style, pts[i], ux, uy);
            if i == 0 {
                first_radius = r;
            }
            last_radius = r;

            let p = pts[i].pos;
            self.left.push(PagePoint::new(p.x + nx * r, p.y + ny * r));
            self.right.push(PagePoint::new(p.x - nx * r, p.y - ny * r));
        }

        self.start_cap = Some((pts[0].pos, first_radius));
        if let Some(last) = pts.last() {
            self.end_cap = Some((last.pos, last_radius));
            if matches!(style.kind, BrushKind::Pen | BrushKind::Pencil) {
                const CAP_STEPS: usize = 6;
                // End cap arc: sweeps outward from left[last] (theta=0) to right[last] (theta=PI)
                let (eux, euy) = last_dir;
                let (enx, eny) = (-euy, eux);
                for k in 1..CAP_STEPS {
                    let theta = (k as f64 / CAP_STEPS as f64) * std::f64::consts::PI;
                    let (st, ct) = theta.sin_cos();
                    self.end_arc.push(PagePoint::new(
                        last.pos.x + (ct * enx + st * eux) * last_radius,
                        last.pos.y + (ct * eny + st * euy) * last_radius,
                    ));
                }
                // Start cap arc: sweeps outward from right[0] (theta=0) to left[0] (theta=PI)
                let (sux, suy) = first_dir;
                let (snx, sny) = (-suy, sux);
                for k in 1..CAP_STEPS {
                    let theta = (k as f64 / CAP_STEPS as f64) * std::f64::consts::PI;
                    let (st, ct) = theta.sin_cos();
                    self.start_arc.push(PagePoint::new(
                        pts[0].pos.x + (-ct * snx - st * sux) * first_radius,
                        pts[0].pos.y + (-ct * sny - st * suy) * first_radius,
                    ));
                }
            }
        }
        true
    }

    fn subdivide_catmull_rom(&mut self, points: &[StrokePoint]) {
        const MAX_STEP_PX: f64 = 3.5;

        self.subdivided.push(points[0]);
        let n = points.len();
        for i in 0..(n - 1) {
            let p0 = points[i.saturating_sub(1)];
            let p1 = points[i];
            let p2 = points[i + 1];
            let p3 = points[(i + 2).min(n - 1)];

            let seg_len = p1.pos.distance(p2.pos);
            if seg_len <= 1e-4 {
                continue;
            }

            let steps = ((seg_len / MAX_STEP_PX).ceil() as usize).clamp(1, 16);
            if steps == 1 {
                self.subdivided.push(p2);
                continue;
            }

            for s in 1..=steps {
                let t = s as f64 / steps as f64;
                if s == steps {
                    self.subdivided.push(p2);
                } else {
                    let pos = catmull_rom_point(p0.pos, p1.pos, p2.pos, p3.pos, t);
                    let interp = p1.lerp(p2, t);
                    self.subdivided.push(StrokePoint::new(
                        pos,
                        interp.pressure,
                        interp.tilt_x,
                        interp.tilt_y,
                        interp.timestamp_ms,
                    ));
                }
            }
        }
    }
}

/// Evaluates a uniform Catmull-Rom spline between `p1` and `p2` at parameter `t in [0, 1]`.
#[inline]
fn catmull_rom_point(
    p0: PagePoint,
    p1: PagePoint,
    p2: PagePoint,
    p3: PagePoint,
    t: f64,
) -> PagePoint {
    let t2 = t * t;
    let t3 = t2 * t;
    let x = 0.5
        * ((2.0 * p1.x)
            + (-p0.x + p2.x) * t
            + (2.0 * p0.x - 5.0 * p1.x + 4.0 * p2.x - p3.x) * t2
            + (-p0.x + 3.0 * p1.x - 3.0 * p2.x + p3.x) * t3);
    let y = 0.5
        * ((2.0 * p1.y)
            + (-p0.y + p2.y) * t
            + (2.0 * p0.y - 5.0 * p1.y + 4.0 * p2.y - p3.y) * t2
            + (-p0.y + 3.0 * p1.y - 3.0 * p2.y + p3.y) * t3);
    PagePoint::sanitized(x, y)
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
    fn smoother_deduplicates_zero_distance_points_and_flushes_end() {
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
        // Final lift flushes exact endpoint so fast strokes never stop short
        let tail = smoother.finish();
        assert!(tail.is_some());
        assert!((tail.unwrap().pos.x - 15.0).abs() < 1e-6);
    }

    #[test]
    fn ribbon_builder_subdivides_sparse_curve_and_sets_caps() {
        let style = BrushStyle::new(BrushKind::Pen, Color::BLACK, 4.0, 0.5);
        let pts = vec![
            StrokePoint::simple(0.0, 0.0, 0.5),
            StrokePoint::simple(20.0, 15.0, 0.6),
            StrokePoint::simple(40.0, 0.0, 0.7),
        ];
        let mut builder = StrokeOutlineBuilder::with_capacity(8);
        assert!(builder.build_ribbon(&pts, style));
        // Long 25px segments must be subdivided into smooth curve samples
        assert!(builder.left.len() > 8);
        assert_eq!(builder.left.len(), builder.right.len());
        assert!(builder.start_cap.is_some());
        assert!(builder.end_cap.is_some());
        for p in builder.left.iter().chain(builder.right.iter()) {
            assert!(p.x.is_finite() && p.y.is_finite());
        }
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
        for p in builder.left.iter().chain(builder.right.iter()) {
            assert!(p.x.is_finite() && p.y.is_finite());
        }
    }

    #[test]
    fn max_half_width_covers_max_effective_radius_for_all_brushes() {
        let extreme = StrokePoint::new(PagePoint::new(50.0, 50.0), 1.0, 1.0, 1.0, 100);
        let kinds = [
            BrushKind::Pen,
            BrushKind::Pencil,
            BrushKind::Calligraphy {
                nib_angle_rad: BrushKind::DEFAULT_CALLIGRAPHY_ANGLE,
            },
            BrushKind::HighlighterRound,
            BrushKind::HighlighterSquare,
        ];
        for kind in kinds {
            let style = BrushStyle::new(kind, Color::BLACK, 12.0, 1.0);
            let max_r = effective_radius(style, extreme, 0.0, 1.0)
                .max(effective_radius(style, extreme, 1.0, 0.0));
            assert!(
                style.max_half_width() >= max_r,
                "max_half_width {} < effective_radius {} for {:?}",
                style.max_half_width(),
                max_r,
                kind
            );
        }
    }
}
