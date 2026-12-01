use std::collections::{BTreeMap, HashMap};
use std::sync::Arc;

use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};

use crate::{
    AudioClip, CanvasPoint, Color, CoreError, ImageEntity, ImageId, PagePoint, PaperTemplate, Rect,
    ShapeEntity, ShapeId, Stroke, StrokeAudioLink, StrokeId, StrokeIndex, TextEntity, TextId,
};

/// Embedded raw PDF file stored once per document (content-addressed by SHA-256, zero-copy `Arc`).
#[derive(Debug, Clone)]
pub struct PdfAsset {
    pub sha256: String,
    pub filename: String,
    pub bytes: Arc<[u8]>,
}

/// Lightweight pointer on a `Page` referencing a specific 0-based page inside an embedded `PdfAsset`.
/// Keeps RAM tiny even on 1,000-page textbooks by avoiding eager PNG rasterization!
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct PdfPageRef {
    pub asset_sha256: String,
    pub page_index: u32,
}

/// Computes lowercase hex SHA-256 digest of a byte slice.
#[must_use]
pub fn sha256_hex(bytes: &[u8]) -> String {
    let digest = Sha256::digest(bytes);
    let mut out = String::with_capacity(64);
    for b in digest {
        use std::fmt::Write as _;
        let _ = write!(out, "{b:02x}");
    }
    out
}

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
    pub pdf_bg: Option<PdfPageRef>,
    /// Preserves app-specific extensions verbatim on SNS <-> SNX `.swnote` round-trip.
    pub extensions: BTreeMap<String, serde_json::Value>,
    stroke_order: Vec<StrokeId>,
    strokes: HashMap<StrokeId, Stroke>,
    pub index: StrokeIndex,
    next_stroke_id: u64,
    images: Vec<ImageEntity>,
    next_image_id: u64,
    shapes: Vec<ShapeEntity>,
    next_shape_id: u64,
    texts: Vec<TextEntity>,
    next_text_id: u64,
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
            pdf_bg: None,
            extensions: BTreeMap::new(),
            stroke_order: Vec::new(),
            strokes: HashMap::new(),
            index: StrokeIndex::new(),
            next_stroke_id: 1,
            images: Vec::new(),
            next_image_id: 1,
            shapes: Vec::new(),
            next_shape_id: 1,
            texts: Vec::new(),
            next_text_id: 1,
        }
    }

    #[must_use]
    pub fn alloc_shape_id(&mut self) -> ShapeId {
        let id = ShapeId(self.next_shape_id);
        self.next_shape_id += 1;
        id
    }

    #[must_use]
    pub fn shapes(&self) -> &[ShapeEntity] {
        &self.shapes
    }

    #[must_use]
    pub fn get_shape(&self, id: ShapeId) -> Option<&ShapeEntity> {
        self.shapes.iter().find(|s| s.id == id)
    }

    pub fn insert_shape(&mut self, shape: ShapeEntity) -> Rect {
        let bounds = shape.bounds();
        if shape.id.0 >= self.next_shape_id {
            self.next_shape_id = shape.id.0 + 1;
        }
        if let Some(slot) = self.shapes.iter_mut().find(|s| s.id == shape.id) {
            *slot = shape;
        } else {
            self.shapes.push(shape);
        }
        bounds
    }

    pub fn remove_shape(&mut self, id: ShapeId) -> Option<ShapeEntity> {
        let pos = self.shapes.iter().position(|s| s.id == id)?;
        Some(self.shapes.remove(pos))
    }

    #[must_use]
    pub fn alloc_text_id(&mut self) -> TextId {
        let id = TextId(self.next_text_id);
        self.next_text_id += 1;
        id
    }

    #[must_use]
    pub fn texts(&self) -> &[TextEntity] {
        &self.texts
    }

    #[must_use]
    pub fn get_text(&self, id: TextId) -> Option<&TextEntity> {
        self.texts.iter().find(|t| t.id == id)
    }

    pub fn insert_text(&mut self, text: TextEntity) -> Rect {
        let bounds = text.bounds();
        if text.id.0 >= self.next_text_id {
            self.next_text_id = text.id.0 + 1;
        }
        if let Some(slot) = self.texts.iter_mut().find(|t| t.id == text.id) {
            *slot = text;
        } else {
            self.texts.push(text);
        }
        bounds
    }

    pub fn remove_text(&mut self, id: TextId) -> Option<TextEntity> {
        let pos = self.texts.iter().position(|t| t.id == id)?;
        Some(self.texts.remove(pos))
    }

    #[must_use]
    pub fn alloc_image_id(&mut self) -> ImageId {
        let id = ImageId(self.next_image_id);
        self.next_image_id += 1;
        id
    }

    #[must_use]
    pub fn images(&self) -> &[ImageEntity] {
        &self.images
    }

    #[must_use]
    pub fn get_image(&self, id: ImageId) -> Option<&ImageEntity> {
        self.images.iter().find(|img| img.id == id)
    }

    pub fn insert_image(&mut self, image: ImageEntity) -> Rect {
        let bounds = image.bounds();
        if image.id.0 >= self.next_image_id {
            self.next_image_id = image.id.0 + 1;
        }
        if let Some(slot) = self.images.iter_mut().find(|i| i.id == image.id) {
            *slot = image;
        } else {
            self.images.push(image);
        }
        bounds
    }

    pub fn remove_image(&mut self, id: ImageId) -> Option<ImageEntity> {
        let pos = self.images.iter().position(|img| img.id == id)?;
        Some(self.images.remove(pos))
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

/// Vertically stacked multi-page document with shared `.swnote` PDF asset vault.
#[derive(Debug, Clone)]
pub struct Document {
    pub title: String,
    pub page_gap: f64,
    pub pdf_assets: BTreeMap<String, PdfAsset>,
    /// Embedded lecture/voice audio clips (stored in `.swnote` under `assets/audio/<sha256>.wav`).
    pub audio_clips: Vec<AudioClip>,
    /// Timestamp anchors linking strokes to audio playback offsets for Audio Sync-to-Ink.
    pub audio_links: Vec<StrokeAudioLink>,
    /// Preserves app-specific document extensions verbatim on SNS <-> SNX `.swnote` round-trip.
    pub extensions: BTreeMap<String, serde_json::Value>,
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
            pdf_assets: BTreeMap::new(),
            audio_clips: Vec::new(),
            audio_links: Vec::new(),
            extensions: BTreeMap::new(),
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
            pdf_assets: BTreeMap::new(),
            audio_clips: Vec::new(),
            audio_links: Vec::new(),
            extensions: BTreeMap::new(),
            pages,
            next_page_id: max_id + 1,
        }
    }

    /// Appends an embedded WAV audio clip and returns its unique clip ID.
    pub fn add_audio_clip(
        &mut self,
        label: impl Into<String>,
        started_at_ms: u64,
        wav_bytes: Vec<u8>,
    ) -> String {
        let sha = sha256_hex(&wav_bytes);
        let duration_ms = crate::parse_wav_duration_ms(&wav_bytes);
        let id = format!("clip_{}", self.audio_clips.len() + 1);
        self.audio_clips.push(AudioClip {
            id: id.clone(),
            label: label.into(),
            sha256: sha,
            started_at_ms,
            duration_ms,
            wav_bytes: Arc::from(wav_bytes.into_boxed_slice()),
        });
        id
    }

    pub fn add_audio_link(
        &mut self,
        page_id: PageId,
        stroke_id: StrokeId,
        clip_id: impl Into<String>,
        offset_ms: u64,
    ) {
        self.audio_links.push(StrokeAudioLink {
            page_id,
            stroke_id,
            clip_id: clip_id.into(),
            offset_ms,
        });
    }

    /// Returns the audio offset in ms if `(page_id, stroke_id)` belongs to `clip_id`.
    #[must_use]
    pub fn stroke_audio_offset_ms(
        &self,
        page_id: PageId,
        stroke_id: StrokeId,
        clip_id: &str,
    ) -> Option<u64> {
        self.audio_links
            .iter()
            .find(|l| l.page_id == page_id && l.stroke_id == stroke_id && l.clip_id == clip_id)
            .map(|l| l.offset_ms)
    }

    /// Embeds a raw PDF binary once (deduplicated by SHA-256) and returns its hex SHA-256 key.
    pub fn embed_pdf_asset(&mut self, filename: impl Into<String>, bytes: Vec<u8>) -> String {
        let hash = sha256_hex(&bytes);
        self.pdf_assets
            .entry(hash.clone())
            .or_insert_with(|| PdfAsset {
                sha256: hash.clone(),
                filename: filename.into(),
                bytes: Arc::from(bytes.into_boxed_slice()),
            });
        hash
    }

    #[must_use]
    pub fn pdf_asset(&self, sha256: &str) -> Option<&PdfAsset> {
        self.pdf_assets.get(sha256)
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

    /// Inserts a new blank writable page right after `after_index`, inheriting the page size and
    /// background of the reference page (using a clean Math Grid template when inserting after a
    /// PDF page so the user immediately gets a crisp note sheet).
    pub fn insert_page_after(&mut self, after_index: usize) -> Option<(usize, PageId)> {
        let ref_page = self.pages.get(after_index)?;
        let id = PageId(self.next_page_id);
        self.next_page_id += 1;

        let mut page = Page::new(id, ref_page.size);
        page.background = ref_page.background;
        page.template = if ref_page.pdf_bg.is_some() {
            PaperTemplate::MathGrid { spacing_px: 36.0 }
        } else {
            ref_page.template
        };
        page.show_border_lines = ref_page.show_border_lines;

        let insert_at = (after_index + 1).min(self.pages.len());
        self.pages.insert(insert_at, page);
        Some((insert_at, id))
    }

    /// Duplicates the page at `page_index`, inserting the copy right after it while preserving
    /// the document's shared `pdf_assets` vault and `extensions`.
    pub fn duplicate_page(&mut self, page_index: usize) -> Option<(usize, PageId)> {
        let src = self.pages.get(page_index)?.clone();
        let new_id = PageId(self.next_page_id);
        self.next_page_id += 1;

        let mut dup = Page::new(new_id, src.size);
        dup.background = src.background;
        dup.template = src.template;
        dup.show_border_lines = src.show_border_lines;
        dup.pdf_bg = src.pdf_bg.clone();
        dup.extensions = src.extensions.clone();
        for s in src.strokes_in_order() {
            let _ = dup.insert_stroke(s.clone());
        }
        for img in src.images() {
            let _ = dup.insert_image(img.clone());
        }
        for sh in src.shapes() {
            let _ = dup.insert_shape(sh.clone());
        }
        for tx in src.texts() {
            let _ = dup.insert_text(tx.clone());
        }

        let insert_at = page_index + 1;
        self.pages.insert(insert_at, dup);
        Some((insert_at, new_id))
    }

    /// Moves a page from `from_index` to `to_index` in-place while preserving `pdf_assets`
    /// and `extensions`.
    pub fn move_page(&mut self, from_index: usize, to_index: usize) -> bool {
        let len = self.pages.len();
        if from_index >= len || to_index >= len || from_index == to_index {
            return false;
        }
        let moved = self.pages.remove(from_index);
        self.pages.insert(to_index, moved);
        true
    }

    /// Deletes the page at `page_index` (keeping at least 1 page) while preserving `pdf_assets`
    /// and `extensions`.
    pub fn delete_page(&mut self, page_index: usize) -> Option<PageId> {
        if self.pages.len() <= 1 || page_index >= self.pages.len() {
            return None;
        }
        let removed = self.pages.remove(page_index);
        Some(removed.id)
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

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;

    #[test]
    fn pdf_vault_and_extensions_survive_page_duplicate_move_delete() {
        let mut doc = Document::new("Linear Algebra");
        doc.extensions
            .insert("snx".to_string(), serde_json::json!({"pinned": true}));
        let pdf_bytes = b"%PDF-1.4\n1 0 obj <<>> endobj\n%%EOF\n".to_vec();
        let sha = doc.embed_pdf_asset("algebra.pdf", pdf_bytes.clone());

        let p0_id = doc.pages()[0].id;
        {
            let p0 = doc.page_mut(p0_id).unwrap();
            p0.pdf_bg = Some(PdfPageRef {
                asset_sha256: sha.clone(),
                page_index: 0,
            });
            p0.extensions
                .insert("snx_page".to_string(), serde_json::json!({"tag": "ch1"}));
        }

        let (dup_idx, dup_id) = doc.duplicate_page(0).expect("duplicate succeeds");
        assert_eq!(dup_idx, 1);
        assert_eq!(doc.pages().len(), 2);
        assert_eq!(
            doc.pdf_asset(&sha).unwrap().bytes.as_ref(),
            pdf_bytes.as_slice()
        );
        assert_eq!(
            doc.extensions.get("snx"),
            Some(&serde_json::json!({"pinned": true}))
        );
        assert_eq!(
            doc.page(dup_id)
                .unwrap()
                .pdf_bg
                .as_ref()
                .unwrap()
                .asset_sha256,
            sha
        );
        assert!(doc
            .page(dup_id)
            .unwrap()
            .extensions
            .contains_key("snx_page"));

        assert!(doc.move_page(1, 0));
        assert_eq!(doc.pages()[0].id, dup_id);
        assert_eq!(
            doc.pdf_asset(&sha).unwrap().bytes.as_ref(),
            pdf_bytes.as_slice()
        );
        assert_eq!(
            doc.extensions.get("snx"),
            Some(&serde_json::json!({"pinned": true}))
        );

        assert_eq!(doc.delete_page(0), Some(dup_id));
        assert_eq!(doc.pages().len(), 1);
        assert_eq!(
            doc.pdf_asset(&sha).unwrap().bytes.as_ref(),
            pdf_bytes.as_slice()
        );
        assert_eq!(
            doc.extensions.get("snx"),
            Some(&serde_json::json!({"pinned": true}))
        );
        assert!(doc.delete_page(0).is_none());
    }
}
