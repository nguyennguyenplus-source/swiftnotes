use serde::{Deserialize, Serialize};

/// Point in logical screen/widget coordinates (device-independent pixels).
#[derive(Debug, Clone, Copy, PartialEq, Default, Serialize, Deserialize)]
pub struct ScreenPoint {
    pub x: f64,
    pub y: f64,
}

impl ScreenPoint {
    #[must_use]
    pub const fn new(x: f64, y: f64) -> Self {
        Self { x, y }
    }

    #[must_use]
    pub fn distance_sq(self, other: Self) -> f64 {
        let dx = self.x - other.x;
        let dy = self.y - other.y;
        dx * dx + dy * dy
    }

    #[must_use]
    pub fn distance(self, other: Self) -> f64 {
        self.distance_sq(other).sqrt()
    }
}

/// Point in the continuous document canvas space (across vertically stacked pages).
#[derive(Debug, Clone, Copy, PartialEq, Default, Serialize, Deserialize)]
pub struct CanvasPoint {
    pub x: f64,
    pub y: f64,
}

impl CanvasPoint {
    #[must_use]
    pub const fn new(x: f64, y: f64) -> Self {
        Self { x, y }
    }
}

/// Point in page-local coordinates where `(0.0, 0.0)` is the top-left of a page.
#[derive(Debug, Clone, Copy, PartialEq, Default, Serialize, Deserialize)]
pub struct PagePoint {
    pub x: f64,
    pub y: f64,
}

impl PagePoint {
    #[must_use]
    pub const fn new(x: f64, y: f64) -> Self {
        Self { x, y }
    }

    /// Sanitizes non-finite coordinates by replacing `NaN`/`Inf` with `0.0`.
    #[must_use]
    pub fn sanitized(x: f64, y: f64) -> Self {
        Self {
            x: if x.is_finite() { x } else { 0.0 },
            y: if y.is_finite() { y } else { 0.0 },
        }
    }

    #[must_use]
    pub fn distance_sq(self, other: Self) -> f64 {
        let dx = self.x - other.x;
        let dy = self.y - other.y;
        dx * dx + dy * dy
    }

    #[must_use]
    pub fn distance(self, other: Self) -> f64 {
        self.distance_sq(other).sqrt()
    }

    #[must_use]
    pub fn lerp(self, other: Self, t: f64) -> Self {
        Self {
            x: self.x + (other.x - self.x) * t,
            y: self.y + (other.y - self.y) * t,
        }
    }
}

/// Axis-aligned bounding rectangle in page or canvas coordinates.
#[derive(Debug, Clone, Copy, PartialEq, Serialize, Deserialize)]
pub struct Rect {
    pub min_x: f64,
    pub min_y: f64,
    pub max_x: f64,
    pub max_y: f64,
}

impl Rect {
    #[must_use]
    pub fn from_points(a: PagePoint, b: PagePoint) -> Self {
        Self {
            min_x: a.x.min(b.x),
            min_y: a.y.min(b.y),
            max_x: a.x.max(b.x),
            max_y: a.y.max(b.y),
        }
    }

    #[must_use]
    pub const fn from_xywh(x: f64, y: f64, width: f64, height: f64) -> Self {
        Self {
            min_x: x,
            min_y: y,
            max_x: x + width,
            max_y: y + height,
        }
    }

    #[must_use]
    pub fn width(self) -> f64 {
        (self.max_x - self.min_x).max(0.0)
    }

    #[must_use]
    pub fn height(self) -> f64 {
        (self.max_y - self.min_y).max(0.0)
    }

    #[must_use]
    pub fn expanded(self, margin: f64) -> Self {
        let m = if margin.is_finite() && margin > 0.0 {
            margin
        } else {
            0.0
        };
        Self {
            min_x: self.min_x - m,
            min_y: self.min_y - m,
            max_x: self.max_x + m,
            max_y: self.max_y + m,
        }
    }

    #[must_use]
    pub fn union(self, other: Self) -> Self {
        Self {
            min_x: self.min_x.min(other.min_x),
            min_y: self.min_y.min(other.min_y),
            max_x: self.max_x.max(other.max_x),
            max_y: self.max_y.max(other.max_y),
        }
    }

    #[must_use]
    pub fn intersects(self, other: Self) -> bool {
        self.min_x <= other.max_x
            && self.max_x >= other.min_x
            && self.min_y <= other.max_y
            && self.max_y >= other.min_y
    }

    #[must_use]
    pub fn contains_point(self, p: PagePoint) -> bool {
        p.x >= self.min_x && p.x <= self.max_x && p.y >= self.min_y && p.y <= self.max_y
    }
}

/// Camera transform mapping between [`ScreenPoint`] and [`CanvasPoint`].
///
/// Formula: `screen = canvas * zoom + pan`.
#[derive(Debug, Clone, Copy, PartialEq, Serialize, Deserialize)]
pub struct ViewportTransform {
    pub pan_x: f64,
    pub pan_y: f64,
    pub zoom: f64,
}

impl ViewportTransform {
    pub const MIN_ZOOM: f64 = 0.25;
    pub const MAX_ZOOM: f64 = 8.0;

    #[must_use]
    pub fn new(pan_x: f64, pan_y: f64, zoom: f64) -> Self {
        Self {
            pan_x: if pan_x.is_finite() { pan_x } else { 0.0 },
            pan_y: if pan_y.is_finite() { pan_y } else { 0.0 },
            zoom: Self::clamp_zoom(zoom),
        }
    }

    #[must_use]
    pub fn clamp_zoom(zoom: f64) -> f64 {
        if zoom.is_finite() {
            zoom.clamp(Self::MIN_ZOOM, Self::MAX_ZOOM)
        } else {
            1.0
        }
    }

    #[must_use]
    pub fn screen_to_canvas(self, p: ScreenPoint) -> CanvasPoint {
        CanvasPoint {
            x: (p.x - self.pan_x) / self.zoom,
            y: (p.y - self.pan_y) / self.zoom,
        }
    }

    #[must_use]
    pub fn canvas_to_screen(self, p: CanvasPoint) -> ScreenPoint {
        ScreenPoint {
            x: p.x * self.zoom + self.pan_x,
            y: p.y * self.zoom + self.pan_y,
        }
    }

    /// Pan by a delta in screen coordinates.
    pub fn pan_by(&mut self, dx: f64, dy: f64) {
        if dx.is_finite() {
            self.pan_x += dx;
        }
        if dy.is_finite() {
            self.pan_y += dy;
        }
    }

    /// Zoom by `factor` while keeping `anchor` fixed on screen.
    pub fn zoom_at(&mut self, anchor: ScreenPoint, factor: f64) {
        if !factor.is_finite() || factor <= 0.0 {
            return;
        }
        let canvas_before = self.screen_to_canvas(anchor);
        self.zoom = Self::clamp_zoom(self.zoom * factor);
        self.pan_x = anchor.x - canvas_before.x * self.zoom;
        self.pan_y = anchor.y - canvas_before.y * self.zoom;
    }

    /// Set absolute zoom level while keeping `anchor` fixed on screen.
    pub fn set_zoom_at(&mut self, anchor: ScreenPoint, new_zoom: f64) {
        let clamped = Self::clamp_zoom(new_zoom);
        let canvas_before = self.screen_to_canvas(anchor);
        self.zoom = clamped;
        self.pan_x = anchor.x - canvas_before.x * self.zoom;
        self.pan_y = anchor.y - canvas_before.y * self.zoom;
    }
}

impl Default for ViewportTransform {
    fn default() -> Self {
        Self {
            pan_x: 0.0,
            pan_y: 0.0,
            zoom: 1.0,
        }
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use proptest::prelude::*;

    proptest! {
        #[test]
        fn screen_canvas_roundtrip(
            sx in -10_000.0_f64..10_000.0,
            sy in -10_000.0_f64..10_000.0,
            pan_x in -5_000.0_f64..5_000.0,
            pan_y in -5_000.0_f64..5_000.0,
            zoom in 0.25_f64..8.0,
        ) {
            let vp = ViewportTransform::new(pan_x, pan_y, zoom);
            let s = ScreenPoint::new(sx, sy);
            let c = vp.screen_to_canvas(s);
            let s2 = vp.canvas_to_screen(c);
            prop_assert!((s.x - s2.x).abs() < 1e-7);
            prop_assert!((s.y - s2.y).abs() < 1e-7);
        }

        #[test]
        fn zoom_at_preserves_anchor_canvas_point(
            ax in -2_000.0_f64..2_000.0,
            ay in -2_000.0_f64..2_000.0,
            pan_x in -2_000.0_f64..2_000.0,
            pan_y in -2_000.0_f64..2_000.0,
            zoom in 0.5_f64..4.0,
            factor in 0.5_f64..2.0,
        ) {
            let mut vp = ViewportTransform::new(pan_x, pan_y, zoom);
            let anchor = ScreenPoint::new(ax, ay);
            let before = vp.screen_to_canvas(anchor);
            vp.zoom_at(anchor, factor);
            let after = vp.screen_to_canvas(anchor);
            prop_assert!((before.x - after.x).abs() < 1e-7);
            prop_assert!((before.y - after.y).abs() < 1e-7);
        }
    }

    #[test]
    fn non_finite_inputs_are_sanitized() {
        let p = PagePoint::sanitized(f64::NAN, f64::INFINITY);
        assert_eq!(p, PagePoint::new(0.0, 0.0));

        let mut vp = ViewportTransform::new(f64::NAN, f64::NEG_INFINITY, f64::NAN);
        assert_eq!(vp, ViewportTransform::default());
        vp.zoom_at(ScreenPoint::new(100.0, 100.0), f64::NAN);
        assert_eq!(vp.zoom, 1.0);
    }

    #[test]
    fn screen_point_distance_matches_euclidean_metric() {
        let a = ScreenPoint::new(10.0, 20.0);
        let b = ScreenPoint::new(13.0, 24.0);
        assert!((a.distance_sq(b) - 25.0).abs() < 1e-9);
        assert!((a.distance(b) - 5.0).abs() < 1e-9);
    }
}
