use serde::{Deserialize, Serialize};

use crate::{Color, Document, Page, PageId, PageSize, PaperTemplate, Stroke};

/// Current Swift Note document serialization schema version.
pub const FORMAT_VERSION: u32 = 1;

/// Ancillary PNG chunk type storing zlib-compressed JSON vector note data inside standard `.png`
/// files (following Scrble Ink's open self-contained image+vector philosophy).
pub const PNG_VECTOR_CHUNK_TYPE: [u8; 4] = *b"swNK";

/// Serializable snapshot of a single page.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct PageSnapshot {
    pub id: PageId,
    pub size: PageSize,
    pub background: Color,
    pub template: PaperTemplate,
    pub show_border_lines: bool,
    pub strokes: Vec<Stroke>,
}

/// Serializable snapshot of an entire multi-page Swift Note document.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct DocumentSnapshot {
    pub version: u32,
    pub title: String,
    pub page_gap: f64,
    pub pages: Vec<PageSnapshot>,
}

impl DocumentSnapshot {
    #[must_use]
    pub fn from_document(doc: &Document) -> Self {
        let pages = doc
            .pages()
            .iter()
            .map(|p| PageSnapshot {
                id: p.id,
                size: p.size,
                background: p.background,
                template: p.template,
                show_border_lines: p.show_border_lines,
                strokes: p.strokes_in_order().cloned().collect(),
            })
            .collect();
        Self {
            version: FORMAT_VERSION,
            title: doc.title.clone(),
            page_gap: doc.page_gap,
            pages,
        }
    }

    #[must_use]
    pub fn into_document(self) -> Document {
        let pages: Vec<Page> = self
            .pages
            .into_iter()
            .map(|ps| {
                let mut page = Page::new(ps.id, ps.size);
                page.background = ps.background;
                page.template = ps.template;
                page.show_border_lines = ps.show_border_lines;
                for stroke in ps.strokes {
                    page.insert_stroke(stroke);
                }
                page
            })
            .collect();
        Document::from_pages(self.title, self.page_gap, pages)
    }

    pub fn to_json_bytes(&self) -> Result<Vec<u8>, serde_json::Error> {
        serde_json::to_vec(self)
    }

    pub fn from_json_bytes(bytes: &[u8]) -> Result<Self, serde_json::Error> {
        serde_json::from_slice(bytes)
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use crate::{BrushKind, BrushStyle, StrokePoint};

    #[test]
    fn document_snapshot_roundtrips_pages_and_strokes() {
        let mut doc = Document::new("Lecture 1");
        let p1 = doc.pages()[0].id;
        let style = BrushStyle::new(BrushKind::Pen, Color::BLUE, 3.2, 0.7);
        {
            let page = doc.page_mut(p1).unwrap();
            page.background = Color::PAPER_CREAM;
            page.template = PaperTemplate::MathGrid { spacing_px: 24.0 };
            let sid = page.alloc_stroke_id();
            let stroke = Stroke::new(
                sid,
                style,
                vec![
                    StrokePoint::simple(10.0, 20.0, 0.4),
                    StrokePoint::simple(50.0, 80.0, 0.9),
                ],
            )
            .unwrap();
            page.insert_stroke(stroke);
        }
        let _p2 = doc.add_page();

        let snap = DocumentSnapshot::from_document(&doc);
        let bytes = snap.to_json_bytes().unwrap();
        let restored = DocumentSnapshot::from_json_bytes(&bytes)
            .unwrap()
            .into_document();

        assert_eq!(restored.title, "Lecture 1");
        assert_eq!(restored.pages().len(), 2);
        let rp1 = restored.page(p1).unwrap();
        assert_eq!(rp1.background, Color::PAPER_CREAM);
        assert_eq!(rp1.template, PaperTemplate::MathGrid { spacing_px: 24.0 });
        assert_eq!(rp1.stroke_count(), 1);
        assert_eq!(rp1.index.len(), 1);
    }
}
