//! Accent-insensitive Vietnamese in-document search across `TextEntity` blocks and embedded PDFs.

use std::collections::HashMap;

use lopdf::Document as LoPdfDoc;
use swiftnote_core::{fold_vietnamese_ascii, matches_vietnamese_query, Document};

/// A single search hit inside the currently open `Document`.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DocSearchHit {
    /// 0-based page index inside the live `Document`.
    pub page_index: usize,
    /// `TextId.0` if the match came from a `TextEntity`, or `0` if from an embedded PDF page.
    pub entity_id: u64,
    /// `true` when matched inside embedded PDF text, `false` when matched inside a `TextEntity`.
    pub is_pdf: bool,
    /// Short human-readable snippet around the match for UI display.
    pub snippet: String,
}

/// Searches all `TextEntity` boxes and embedded PDF pages in `doc` using accent-insensitive
/// Vietnamese token matching (`"tich phan"` matches `"Định nghĩa tích phân"`).
#[must_use]
pub fn search_document(doc: &Document, query: &str, max_hits: usize) -> Vec<DocSearchHit> {
    let trimmed = query.trim();
    if trimmed.is_empty() || max_hits == 0 {
        return Vec::new();
    }

    let mut hits = Vec::new();
    let mut parsed_pdfs: HashMap<String, Option<LoPdfDoc>> = HashMap::new();

    for (page_idx, page) in doc.pages().iter().enumerate() {
        if hits.len() >= max_hits {
            break;
        }

        // 1. Search editable vector TextBoxes on this page
        for tb in page.texts() {
            if hits.len() >= max_hits {
                break;
            }
            if matches_vietnamese_query(&tb.text, trimmed) {
                hits.push(DocSearchHit {
                    page_index: page_idx,
                    entity_id: tb.id.0,
                    is_pdf: false,
                    snippet: extract_snippet(&tb.text, trimmed),
                });
            }
        }

        if hits.len() >= max_hits {
            break;
        }

        // 2. Search embedded PDF text on this page (if page has a PDF background)
        if let Some(ref pref) = page.pdf_bg {
            let pdf_opt = parsed_pdfs
                .entry(pref.asset_sha256.clone())
                .or_insert_with(|| {
                    doc.pdf_asset(&pref.asset_sha256)
                        .and_then(|asset| LoPdfDoc::load_mem(&asset.bytes).ok())
                });
            if let Some(pdf_doc) = pdf_opt.as_ref() {
                let page_num_1based = pref.page_index.saturating_add(1);
                if let Ok(page_text) = pdf_doc.extract_text(&[page_num_1based]) {
                    if matches_vietnamese_query(&page_text, trimmed) {
                        hits.push(DocSearchHit {
                            page_index: page_idx,
                            entity_id: 0,
                            is_pdf: true,
                            snippet: extract_snippet(&page_text, trimmed),
                        });
                    }
                }
            }
        }
    }

    hits
}

fn extract_snippet(source: &str, query: &str) -> String {
    let collapsed: String = source.split_whitespace().collect::<Vec<_>>().join(" ");
    if collapsed.is_empty() {
        return String::new();
    }
    let folded_src = fold_vietnamese_ascii(&collapsed);
    let first_tok = fold_vietnamese_ascii(query)
        .split_whitespace()
        .next()
        .unwrap_or("")
        .to_string();

    // Map match byte offset approximately onto char index for safe UTF-8 slicing
    let match_char_idx = if !first_tok.is_empty() {
        folded_src
            .find(&first_tok)
            .map_or(0, |b| folded_src[..b].chars().count())
    } else {
        0
    };

    let chars: Vec<char> = collapsed.chars().collect();
    let start = match_char_idx.saturating_sub(18);
    let end = (start + 64).min(chars.len());
    let mut out = String::new();
    if start > 0 {
        out.push_str("...");
    }
    for &c in &chars[start..end] {
        out.push(c);
    }
    if end < chars.len() {
        out.push_str("...");
    }
    out
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use swiftnote_core::{Color, TextEntity};

    #[test]
    fn searches_vietnamese_textboxes_accent_insensitively() {
        let mut doc = Document::new("Notes");
        let p0 = doc.pages()[0].id;
        {
            let page = doc.page_mut(p0).unwrap();
            let tid = page.alloc_text_id();
            let mut te = TextEntity::new(tid, 50.0, 50.0, 300.0, 60.0, Color::BLACK);
            te.text = "Định lý cơ bản của Giải tích hàm một biến".to_string();
            page.insert_text(te);
        }
        let p1 = doc.add_page();
        {
            let page = doc.page_mut(p1).unwrap();
            let tid = page.alloc_text_id();
            let mut te = TextEntity::new(tid, 50.0, 50.0, 300.0, 60.0, Color::BLACK);
            te.text = "Phương trình vi phân tuyến tính cấp hai".to_string();
            page.insert_text(te);
        }

        let hits = search_document(&doc, "giai tich", 50);
        assert_eq!(hits.len(), 1);
        assert_eq!(hits[0].page_index, 0);
        assert!(!hits[0].is_pdf);
        assert!(hits[0].snippet.contains("Giải tích"));

        let hits2 = search_document(&doc, "vi phan", 50);
        assert_eq!(hits2.len(), 1);
        assert_eq!(hits2[0].page_index, 1);
    }
}
