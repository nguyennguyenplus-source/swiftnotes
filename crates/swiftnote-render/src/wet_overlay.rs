use swiftnote_core::{BrushStyle, PageId, StrokeOutlineBuilder, StrokePoint};
use tiny_skia::{Color as SkiaColor, Pixmap, Transform};

use crate::error::RenderError;
use crate::stroke_painter::paint_points;

/// Low-latency O(1) incremental wet-ink buffer for the single stroke currently being drawn.
///
/// Mirrors Scrble Ink's `InkCanvas` wet-ink layer: avoids re-rasterizing any dry page tiles
/// while the stylus is moving, then hands off seamlessly to the dry tile cache on stroke end.
pub struct WetInkOverlay {
    pixmap: Option<Pixmap>,
    active_page: Option<PageId>,
    active_style: Option<BrushStyle>,
    active_dark_paper: bool,
    points: Vec<StrokePoint>,
    drawn_count: usize,
    scratch: StrokeOutlineBuilder,
    transform: Transform,
    dirty: bool,
}

impl Default for WetInkOverlay {
    fn default() -> Self {
        Self::new()
    }
}

impl WetInkOverlay {
    #[must_use]
    pub fn new() -> Self {
        Self {
            pixmap: None,
            active_page: None,
            active_style: None,
            active_dark_paper: false,
            points: Vec::with_capacity(256),
            drawn_count: 0,
            scratch: StrokeOutlineBuilder::with_capacity(64),
            transform: Transform::identity(),
            dirty: false,
        }
    }

    #[must_use]
    pub const fn is_active(&self) -> bool {
        self.active_page.is_some()
    }

    #[must_use]
    pub const fn active_page(&self) -> Option<PageId> {
        self.active_page
    }

    #[must_use]
    pub fn points(&self) -> &[StrokePoint] {
        &self.points
    }

    #[must_use]
    pub const fn is_dirty(&self) -> bool {
        self.dirty
    }

    pub fn mark_uploaded(&mut self) {
        self.dirty = false;
    }

    /// Ensures the backing pixmap matches `(width_px, height_px)` in physical pixels.
    pub fn ensure_size(&mut self, width_px: u32, height_px: u32) -> Result<(), RenderError> {
        let w = width_px.max(1);
        let h = height_px.max(1);
        let needs_alloc = match &self.pixmap {
            Some(pm) => pm.width() != w || pm.height() != h,
            None => true,
        };
        if needs_alloc {
            let pm = Pixmap::new(w, h).ok_or(RenderError::PixmapAllocation {
                width: w,
                height: h,
            })?;
            self.pixmap = Some(pm);
            self.dirty = true;
        }
        Ok(())
    }

    /// Begins a new wet stroke on `page_id` with page-to-screen-pixel `transform`.
    pub fn begin_stroke(
        &mut self,
        page_id: PageId,
        style: BrushStyle,
        is_dark_paper: bool,
        transform: Transform,
        first_point: StrokePoint,
    ) {
        if let Some(pm) = self.pixmap.as_mut() {
            pm.fill(SkiaColor::TRANSPARENT);
        }
        self.active_page = Some(page_id);
        self.active_style = Some(style);
        self.active_dark_paper = is_dark_paper;
        self.transform = transform;
        self.points.clear();
        self.points.push(first_point);
        self.drawn_count = 0;
        self.paint_incremental();
    }

    /// Appends a batch of smoothed points (e.g. from 240Hz stylus backlog) in O(batch_len).
    pub fn push_points(&mut self, new_points: &[StrokePoint]) {
        if new_points.is_empty() || self.active_style.is_none() {
            return;
        }
        self.points.extend_from_slice(new_points);
        self.paint_incremental();
    }

    /// Ends the wet stroke and returns `(page_id, style, points)` ready to commit to Dry Ink.
    pub fn finish_stroke(&mut self) -> Option<(PageId, BrushStyle, Vec<StrokePoint>)> {
        let page_id = self.active_page.take()?;
        let style = self.active_style.take()?;
        let pts = std::mem::take(&mut self.points);
        self.drawn_count = 0;
        if let Some(pm) = self.pixmap.as_mut() {
            pm.fill(SkiaColor::TRANSPARENT);
        }
        self.dirty = true;
        Some((page_id, style, pts))
    }

    /// Cancels any in-progress wet stroke (e.g. palm rejected mid-gesture).
    pub fn cancel(&mut self) {
        self.active_page = None;
        self.active_style = None;
        self.points.clear();
        self.drawn_count = 0;
        if let Some(pm) = self.pixmap.as_mut() {
            pm.fill(SkiaColor::TRANSPARENT);
        }
        self.dirty = true;
    }

    /// Accesses the premultiplied RGBA8 buffer for zero-copy texture upload to GTK4.
    #[must_use]
    pub fn pixmap(&self) -> Option<&Pixmap> {
        self.pixmap.as_ref()
    }

    fn paint_incremental(&mut self) {
        let (Some(pm), Some(style)) = (self.pixmap.as_mut(), self.active_style) else {
            return;
        };
        if self.points.is_empty() {
            return;
        }

        // For highlighters (alpha blending), re-draw cleanly onto the wet buffer so overlapping
        // incremental segments never double-darken! For opaque pens/calligraphy/pencil, paint
        // strictly the newly added tail with 2-point overlap for seamless tangent continuity.
        if style.kind.is_highlighter() {
            pm.fill(SkiaColor::TRANSPARENT);
            paint_points(
                &mut pm.as_mut(),
                &self.points,
                style,
                self.transform,
                self.active_dark_paper,
                &mut self.scratch,
            );
        } else {
            let start = self.drawn_count.saturating_sub(2);
            let slice = &self.points[start..];
            paint_points(
                &mut pm.as_mut(),
                slice,
                style,
                self.transform,
                self.active_dark_paper,
                &mut self.scratch,
            );
        }
        self.drawn_count = self.points.len();
        self.dirty = true;
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use swiftnote_core::{BrushKind, Color};

    #[test]
    fn wet_overlay_paints_incrementally_and_clears_on_finish() {
        let mut wet = WetInkOverlay::new();
        wet.ensure_size(256, 256).unwrap();
        let style = BrushStyle::new(BrushKind::Pen, Color::RED, 6.0, 0.5);

        wet.begin_stroke(
            PageId(1),
            style,
            false,
            Transform::identity(),
            StrokePoint::simple(20.0, 20.0, 0.6),
        );
        wet.push_points(&[
            StrokePoint::simple(60.0, 20.0, 0.7),
            StrokePoint::simple(100.0, 20.0, 0.8),
        ]);

        let pm = wet.pixmap().unwrap();
        let non_zero_pixels = pm
            .data()
            .iter()
            .skip(3)
            .step_by(4)
            .filter(|&&a| a > 0)
            .count();
        assert!(non_zero_pixels > 50);

        let (pid, _, pts) = wet.finish_stroke().unwrap();
        assert_eq!(pid, PageId(1));
        assert_eq!(pts.len(), 3);
        assert!(!wet.is_active());
    }
}
