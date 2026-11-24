use std::collections::HashMap;

use serde::{Deserialize, Serialize};

use crate::{
    CanvasPoint, Color, CoreError, PagePoint, PaperTemplate, Rect, Stroke, StrokeId, StrokeIndex,
};

/// Unique identifier for a page within a document.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord, Serialize, Deserialize)]
pub struct PageId(pub u64);

/// Standard page sizes at 96 logical DPI (matching Scrble Ink's `Letter` & `A4` standards).
#[derive(Debug, Clone, Copy, PartialEq, Serialize, Deserialize)]
pub struct PageSize {
    pub width: f64,
    pub height: f64,
}

impl PageSize {
    /// US Letter (8.5 x 11 in @ 96 DPI = 816 x 1056).
    pub const LETTER_PORTRAIT: Self = Self {
        width: 816.0,
        height: 1056.0,
    };

    /// ISO A4 (210 x 297 mm @ 96 DPI ≈ 794 x 1123).
    pub const A4_PORTRAIT: Self = Self {
        width: 794.0,
        height: 1123.0,
    };
}

/// A single sheet/page containing paper metadata, ordered vector strokes, and an R-Tree index.
#[derive(Debug, Clone)]
pub struct Page {
    pub id: PageId,
    pub size: PageSize,
    pub background: Color,
    pub template: PaperTemplate,
    pub show_border_lines: bool,
    stroke_order: Vec<StrokeId>,
    strokes: HashMap<StrokeId, Stroke>,
    pub index: StrokeIndex,
    next_stroke_id: u64,
}

impl Page {
    #[must_use]
    pub fn new(id: PageId, size: PageSize) -> Self {
        Self {
            id,
            size,
            background: Color::WHITE,
            template: PaperTemplate::default(),
            show_border_lines: true,
            stroke_order: Vec::new(),
            strokes: HashMap::new(),
            index: StrokeIndex::new(),
            next_stroke_id: 1,
        }
    }

    #[must_use]
    pub fn alloc_stroke_id(&mut self) -> StrokeId {
        let id = StrokeId(self.next_stroke_id);
        self.next_stroke_id += 1;
        id
    }

    #[must_use]
    pub const fn bounds(&self) -> Rect {
        Rect::from_xywh(0.0, 0.0, self.size.width, self.size.height)
    }

    #[must_use]
    pub fn stroke_count(&self) -> usize {
        self.strokes.len()
    }

    #[must_use]
    pub fn get_stroke(&self, id: StrokeId) -> Option<&Stroke> {
        self.strokes.get(&id)
    }

    /// Iterates strokes in deterministic Z-order (oldest first).
    pub fn strokes_in_order(&self) -> impl Iterator<Item = &Stroke> {
        self.stroke_order
            .iter()
            .filter_map(|id| self.strokes.get(id))
    }

    /// Returns strokes whose bounding box intersects `rect`, sorted in Z-order.
    #[must_use]
    pub fn strokes_in_rect_ordered(&self, rect: Rect) -> Vec<&Stroke> {
        let hits: std::collections::HashSet<StrokeId> = self.index.query_rect(rect).collect();
        if hits.is_empty() {
            return Vec::new();
        }
        self.stroke_order
            .iter()
            .filter(|id| hits.contains(id))
            .filter_map(|id| self.strokes.get(id))
            .collect()
    }

    pub fn insert_stroke(&mut self, stroke: Stroke) -> Rect {
        let bounds = stroke.bounds;
        if stroke.id.0 >= self.next_stroke_id {
            self.next_stroke_id = stroke.id.0 + 1;
        }
        if let Some(old) = self.strokes.insert(stroke.id, stroke.clone()) {
            self.index.remove(&old);
        } else {
            // Keep `stroke_order` sorted by monotonic `StrokeId` so Undo/Redo of erases always
            // restores strokes at their exact original Z-order (e.g. highlighters stay behind ink).
            match self.stroke_order.binary_search(&stroke.id) {
                Ok(_) => {}
                Err(pos) => self.stroke_order.insert(pos, stroke.id),
            }
        }
        self.index.insert(&stroke);
        bounds
    }

    pub fn remove_stroke(&mut self, id: StrokeId) -> Option<Stroke> {
        let removed = self.strokes.remove(&id)?;
        self.index.remove(&removed);
        self.stroke_order.retain(|s| *s != id);
        Some(removed)
    }
}

/// Vertically stacked multi-page document (mirroring Scrble Ink's `_PagesVerticalStack`).
#[derive(Debug, Clone)]
pub struct Document {
    pub title: String,
    pub page_gap: f64,
    pages: Vec<Page>,
    next_page_id: u64,
}

impl Default for Document {
    fn default() -> Self {
        Self::new("Untitled")
    }
}

impl Document {
    pub const DEFAULT_PAGE_GAP: f64 = 28.0;

    #[must_use]
    pub fn new(title: impl Into<String>) -> Self {
        let first_page = Page::new(PageId(1), PageSize::LETTER_PORTRAIT);
        Self {
            title: title.into(),
            page_gap: Self::DEFAULT_PAGE_GAP,
            pages: vec![first_page],
            next_page_id: 2,
        }
    }

    #[must_use]
    pub fn from_pages(title: impl Into<String>, page_gap: f64, mut pages: Vec<Page>) -> Self {
        if pages.is_empty() {
            pages.push(Page::new(PageId(1), PageSize::LETTER_PORTRAIT));
        }
        let max_id = pages.iter().map(|p| p.id.0).max().unwrap_or(1);
        Self {
            title: title.into(),
            page_gap: if page_gap.is_finite() && page_gap >= 0.0 {
                page_gap
            } else {
                Self::DEFAULT_PAGE_GAP
            },
            pages,
            next_page_id: max_id + 1,
        }
    }

    #[must_use]
    pub fn pages(&self) -> &[Page] {
        &self.pages
    }

    #[must_use]
    pub fn page(&self, id: PageId) -> Option<&Page> {
        self.pages.iter().find(|p| p.id == id)
    }

    pub fn page_mut(&mut self, id: PageId) -> Result<&mut Page, CoreError> {
        self.pages
            .iter_mut()
            .find(|p| p.id == id)
            .ok_or(CoreError::PageNotFound(id))
    }

    /// Appends a new blank page inheriting the last page's size, background, and template.
    pub fn add_page(&mut self) -> PageId {
        let id = PageId(self.next_page_id);
        self.next_page_id += 1;
        let mut page = if let Some(last) = self.pages.last() {
            let mut p = Page::new(id, last.size);
            p.background = last.background;
            p.template = last.template;
            p.show_border_lines = last.show_border_lines;
            p
        } else {
            Page::new(id, PageSize::LETTER_PORTRAIT)
        };
        page.id = id;
        self.pages.push(page);
        id
    }

    /// Computes `(origin_x, origin_y)` of each page in continuous canvas space.
    /// Pages are horizontally centered around `x = 0.0` (so `-width/2 .. +width/2`).
    #[must_use]
    pub fn page_rect_in_canvas(&self, page_id: PageId) -> Option<Rect> {
        let mut y = 0.0;
        for page in &self.pages {
            let x = -page.size.width * 0.5;
            if page.id == page_id {
                return Some(Rect::from_xywh(x, y, page.size.width, page.size.height));
            }
            y += page.size.height + self.page_gap;
        }
        None
    }

    /// Returns total canvas bounding box enclosing all stacked pages.
    #[must_use]
    pub fn total_canvas_bounds(&self) -> Rect {
        let mut max_half_w = 0.0_f64;
        let mut total_h = 0.0_f64;
        for (i, page) in self.pages.iter().enumerate() {
            max_half_w = max_half_w.max(page.size.width * 0.5);
            total_h += page.size.height;
            if i + 1 < self.pages.len() {
                total_h += self.page_gap;
            }
        }
        Rect::from_xywh(-max_half_w, 0.0, max_half_w * 2.0, total_h)
    }

    /// Finds which page (if any) contains `canvas_pt` and returns `(PageId, PagePoint)`.
    #[must_use]
    pub fn canvas_to_page(&self, canvas_pt: CanvasPoint) -> Option<(PageId, PagePoint)> {
        let mut y = 0.0;
        for page in &self.pages {
            let x0 = -page.size.width * 0.5;
            if canvas_pt.x >= x0
                && canvas_pt.x <= x0 + page.size.width
                && canvas_pt.y >= y
                && canvas_pt.y <= y + page.size.height
            {
                return Some((page.id, PagePoint::new(canvas_pt.x - x0, canvas_pt.y - y)));
            }
            y += page.size.height + self.page_gap;
        }
        None
    }

    /// Converts a canvas point into the coordinate frame of a specific `page_id` (even if
    /// slightly outside the page margin while dragging a stroke).
    #[must_use]
    pub fn canvas_to_specific_page(
        &self,
        page_id: PageId,
        canvas_pt: CanvasPoint,
    ) -> Option<PagePoint> {
        let rect = self.page_rect_in_canvas(page_id)?;
        Some(PagePoint::new(
            canvas_pt.x - rect.min_x,
            canvas_pt.y - rect.min_y,
        ))
    }

    /// Returns `(PageId, Rect)` in canvas space for every page intersecting `visible_canvas_rect`.
    #[must_use]
    pub fn visible_pages(&self, visible_canvas_rect: Rect) -> Vec<(PageId, Rect)> {
        let mut out = Vec::new();
        let mut y = 0.0;
        for page in &self.pages {
            let rect =
                Rect::from_xywh(-page.size.width * 0.5, y, page.size.width, page.size.height);
            if rect.intersects(visible_canvas_rect) {
                out.push((page.id, rect));
            }
            y += page.size.height + self.page_gap;
        }
        out
    }
}
