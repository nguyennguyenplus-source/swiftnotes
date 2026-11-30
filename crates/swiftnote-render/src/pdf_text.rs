//! Pure-Rust PDF page text extraction for quick copy, highlight & Split-View excerpts (`v0.9.2`).

use swiftnote_core::Document;

/// Extracts readable UTF-8 text from an embedded PDF page (if the document page has a `pdf_bg`).
#[must_use]
pub fn extract_doc_page_pdf_text(doc: &Document, page_index: usize) -> String {
    let Some(page) = doc.pages().get(page_index) else {
        return String::new();
    };
    let Some(ref pref) = page.pdf_bg else {
        return String::new();
    };
    let Some(asset) = doc.pdf_asset(&pref.asset_sha256) else {
        return String::new();
    };
    extract_pdf_page_text(&asset.bytes, pref.page_index)
}

/// Extracts clean UTF-8 text for a 0-based page index inside raw PDF bytes using `lopdf`.
#[must_use]
pub fn extract_pdf_page_text(pdf_bytes: &[u8], pdf_page_index: u32) -> String {
    let Ok(lpdf) = lopdf::Document::load_mem(pdf_bytes) else {
        return String::new();
    };
    let page_num = pdf_page_index.saturating_add(1);
    let Ok(raw) = lpdf.extract_text(&[page_num]) else {
        return String::new();
    };
    normalize_extracted_text(&raw)
}

fn normalize_extracted_text(raw: &str) -> String {
    let mut lines = Vec::new();
    for line in raw.lines() {
        let collapsed: String = line.split_whitespace().collect::<Vec<_>>().join(" ");
        if !collapsed.is_empty() {
            lines.push(collapsed);
        }
    }
    lines.join("\n")
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn normalizes_extracted_pdf_whitespace_cleanly() {
        let cleaned =
            normalize_extracted_text("  Định   lý   Pythagoras \n\n   a^2 + b^2 = c^2  \n");
        assert_eq!(cleaned, "Định lý Pythagoras\na^2 + b^2 = c^2");
    }
}
