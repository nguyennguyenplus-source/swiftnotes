//! Pure-Rust PDF Table of Contents (Outline / Bookmarks) extractor built on `lopdf`.
//!
//! Resolves `/Root -> /Outlines` recursively with cycle protection, decodes UTF-16BE / UTF-8 /
//! PDFDocEncoding chapter titles (full Vietnamese & Unicode support), and resolves `/Dest` arrays,
//! `/A /GoTo` actions, and named destinations (`/Names /Dests` & legacy `/Dests`) to exact
//! 0-based PDF page indices.

use std::collections::{HashMap, HashSet};

use lopdf::{Document as LoPdfDoc, Object, ObjectId};

const MAX_OUTLINE_DEPTH: u8 = 6;
const MAX_OUTLINE_ENTRIES: usize = 2000;

/// A single resolved bookmark / chapter heading inside an embedded PDF document.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct PdfOutlineEntry {
    pub title: String,
    /// 0-based page index inside the source PDF.
    pub pdf_page_index: u32,
    /// Nesting level (`0` = top-level chapter, `1` = section, `2` = subsection, ...).
    pub depth: u8,
}

/// Extracts the flattened Table of Contents from raw PDF bytes.
/// Returns an empty `Vec` gracefully if the PDF has no `/Outlines` or cannot be parsed.
#[must_use]
pub fn extract_pdf_outline(pdf_bytes: &[u8]) -> Vec<PdfOutlineEntry> {
    let Ok(pdf) = LoPdfDoc::load_mem(pdf_bytes) else {
        return Vec::new();
    };
    extract_pdf_outline_from_doc(&pdf)
}

#[must_use]
fn extract_pdf_outline_from_doc(pdf: &LoPdfDoc) -> Vec<PdfOutlineEntry> {
    // Map ObjectId -> 0-based PDF page index
    let mut page_map: HashMap<ObjectId, u32> = HashMap::new();
    for (page_num, obj_id) in pdf.get_pages() {
        if page_num >= 1 {
            page_map.insert(obj_id, page_num - 1);
        }
    }
    if page_map.is_empty() {
        return Vec::new();
    }

    let Ok(catalog) = pdf.catalog() else {
        return Vec::new();
    };

    let Ok(outlines_obj) = catalog.get(b"Outlines") else {
        return Vec::new();
    };
    let Some(outlines_dict) = resolve_dict(pdf, outlines_obj) else {
        return Vec::new();
    };
    let Ok(first_obj) = outlines_dict.get(b"First") else {
        return Vec::new();
    };
    let Ok(first_id) = first_obj.as_reference() else {
        return Vec::new();
    };

    // Pre-collect named destinations (if any) lazily
    let named_dests = collect_named_dests(pdf, catalog);

    let mut out = Vec::new();
    let mut visited = HashSet::new();
    walk_outline_siblings(
        pdf,
        first_id,
        0,
        &page_map,
        &named_dests,
        &mut visited,
        &mut out,
    );
    out
}

fn walk_outline_siblings(
    pdf: &LoPdfDoc,
    start_id: ObjectId,
    depth: u8,
    page_map: &HashMap<ObjectId, u32>,
    named_dests: &HashMap<Vec<u8>, Object>,
    visited: &mut HashSet<ObjectId>,
    out: &mut Vec<PdfOutlineEntry>,
) {
    let mut current = Some(start_id);
    while let Some(id) = current {
        if out.len() >= MAX_OUTLINE_ENTRIES || !visited.insert(id) {
            break;
        }
        let Ok(obj) = pdf.get_object(id) else {
            break;
        };
        let Ok(dict) = obj.as_dict() else {
            break;
        };

        let title = dict
            .get(b"Title")
            .ok()
            .and_then(|o| resolve_obj(pdf, o))
            .map(decode_pdf_string)
            .unwrap_or_default();
        let trimmed = title.trim();

        let page_idx = resolve_outline_page_index(pdf, dict, page_map, named_dests);
        if !trimmed.is_empty() {
            if let Some(pidx) = page_idx {
                out.push(PdfOutlineEntry {
                    title: trimmed.to_string(),
                    pdf_page_index: pidx,
                    depth,
                });
            }
        }

        // Recurse into children (`/First`)
        if depth < MAX_OUTLINE_DEPTH {
            if let Ok(child_ref) = dict.get(b"First").and_then(Object::as_reference) {
                walk_outline_siblings(
                    pdf,
                    child_ref,
                    depth + 1,
                    page_map,
                    named_dests,
                    visited,
                    out,
                );
            }
        }

        // Advance to next sibling (`/Next`)
        current = dict.get(b"Next").and_then(Object::as_reference).ok();
    }
}

fn resolve_outline_page_index(
    pdf: &LoPdfDoc,
    dict: &lopdf::Dictionary,
    page_map: &HashMap<ObjectId, u32>,
    named_dests: &HashMap<Vec<u8>, Object>,
) -> Option<u32> {
    if let Ok(dest) = dict.get(b"Dest") {
        if let Some(p) = resolve_dest_to_page(pdf, dest, page_map, named_dests) {
            return Some(p);
        }
    }
    if let Ok(action_obj) = dict.get(b"A") {
        if let Some(action) = resolve_dict(pdf, action_obj) {
            let is_goto = action
                .get(b"S")
                .ok()
                .and_then(|o| resolve_obj(pdf, o))
                .and_then(|o| o.as_name().ok())
                .is_some_and(|n| n == b"GoTo");
            if is_goto {
                if let Ok(d_obj) = action.get(b"D") {
                    return resolve_dest_to_page(pdf, d_obj, page_map, named_dests);
                }
            }
        }
    }
    None
}

fn resolve_dest_to_page(
    pdf: &LoPdfDoc,
    dest_obj: &Object,
    page_map: &HashMap<ObjectId, u32>,
    named_dests: &HashMap<Vec<u8>, Object>,
) -> Option<u32> {
    let resolved = resolve_obj(pdf, dest_obj)?;
    match resolved {
        Object::Array(arr) => resolve_dest_array(arr, page_map),
        Object::String(name, _) | Object::Name(name) => {
            let target = named_dests.get(name)?;
            let target_res = resolve_obj(pdf, target)?;
            match target_res {
                Object::Array(arr) => resolve_dest_array(arr, page_map),
                Object::Dictionary(d) => {
                    let d_arr = d.get(b"D").ok().and_then(|o| resolve_obj(pdf, o))?;
                    if let Object::Array(arr) = d_arr {
                        resolve_dest_array(arr, page_map)
                    } else {
                        None
                    }
                }
                _ => None,
            }
        }
        _ => None,
    }
}

fn resolve_dest_array(arr: &[Object], page_map: &HashMap<ObjectId, u32>) -> Option<u32> {
    let first = arr.first()?;
    match first {
        Object::Reference(id) => page_map.get(id).copied(),
        Object::Integer(n) if *n >= 0 => u32::try_from(*n).ok(),
        _ => None,
    }
}

fn collect_named_dests(pdf: &LoPdfDoc, catalog: &lopdf::Dictionary) -> HashMap<Vec<u8>, Object> {
    let mut map = HashMap::new();
    // 1. Legacy `/Catalog /Dests` dictionary
    if let Ok(dests_obj) = catalog.get(b"Dests") {
        if let Some(dests_dict) = resolve_dict(pdf, dests_obj) {
            for (k, v) in dests_dict.iter() {
                map.insert(k.clone(), v.clone());
            }
        }
    }
    // 2. Modern `/Catalog /Names /Dests` Name Tree
    if let Ok(names_obj) = catalog.get(b"Names") {
        if let Some(names_dict) = resolve_dict(pdf, names_obj) {
            if let Ok(dests_tree) = names_dict.get(b"Dests") {
                let mut visited = HashSet::new();
                collect_name_tree(pdf, dests_tree, &mut visited, &mut map);
            }
        }
    }
    map
}

fn collect_name_tree(
    pdf: &LoPdfDoc,
    node_obj: &Object,
    visited: &mut HashSet<ObjectId>,
    out: &mut HashMap<Vec<u8>, Object>,
) {
    if out.len() >= 10_000 {
        return;
    }
    if let Ok(id) = node_obj.as_reference() {
        if !visited.insert(id) {
            return;
        }
    }
    let Some(dict) = resolve_dict(pdf, node_obj) else {
        return;
    };
    if let Ok(names_obj) = dict.get(b"Names") {
        if let Some(Object::Array(arr)) = resolve_obj(pdf, names_obj) {
            for pair in arr.as_chunks::<2>().0 {
                if let Object::String(k, _) | Object::Name(k) = &pair[0] {
                    out.insert(k.clone(), pair[1].clone());
                }
            }
        }
    }
    if let Ok(kids_obj) = dict.get(b"Kids") {
        if let Some(Object::Array(kids)) = resolve_obj(pdf, kids_obj) {
            for kid in kids {
                collect_name_tree(pdf, kid, visited, out);
            }
        }
    }
}

fn resolve_obj<'a>(pdf: &'a LoPdfDoc, obj: &'a Object) -> Option<&'a Object> {
    match obj {
        Object::Reference(id) => pdf.get_object(*id).ok(),
        other => Some(other),
    }
}

fn resolve_dict<'a>(pdf: &'a LoPdfDoc, obj: &'a Object) -> Option<&'a lopdf::Dictionary> {
    resolve_obj(pdf, obj)?.as_dict().ok()
}

fn decode_pdf_string(obj: &Object) -> String {
    let bytes = match obj {
        Object::String(b, _) | Object::Name(b) => b.as_slice(),
        _ => return String::new(),
    };
    // UTF-16BE with BOM (standard for Vietnamese & international PDF bookmarks)
    if bytes.len() >= 2 && bytes[0] == 0xFE && bytes[1] == 0xFF {
        let mut units = Vec::with_capacity((bytes.len() - 2) / 2);
        for &chunk in bytes[2..].as_chunks::<2>().0 {
            units.push(u16::from_be_bytes(chunk));
        }
        return String::from_utf16_lossy(&units);
    }
    // UTF-16LE with BOM (rare)
    if bytes.len() >= 2 && bytes[0] == 0xFF && bytes[1] == 0xFE {
        let mut units = Vec::with_capacity((bytes.len() - 2) / 2);
        for &chunk in bytes[2..].as_chunks::<2>().0 {
            units.push(u16::from_le_bytes(chunk));
        }
        return String::from_utf16_lossy(&units);
    }
    // UTF-8 with BOM (PDF 2.0)
    if bytes.len() >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF {
        return String::from_utf8_lossy(&bytes[3..]).into_owned();
    }
    if let Ok(utf8) = std::str::from_utf8(bytes) {
        return utf8.to_string();
    }
    // PDFDocEncoding / Latin-1 fallback
    bytes.iter().map(|&b| char::from(b)).collect()
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use lopdf::{dictionary, StringFormat};

    fn encode_utf16be_bom(s: &str) -> Vec<u8> {
        let mut out = vec![0xFE, 0xFF];
        for u in s.encode_utf16() {
            out.extend_from_slice(&u.to_be_bytes());
        }
        out
    }

    #[test]
    fn extracts_nested_vietnamese_utf16be_pdf_outline_via_dest_and_goto() {
        let mut doc = LoPdfDoc::with_version("1.5");
        let pages_id = doc.new_object_id();
        let p0 = doc.add_object(dictionary! {
            "Type" => "Page",
            "Parent" => pages_id,
            "MediaBox" => vec![0.into(), 0.into(), 595.into(), 842.into()],
        });
        let p1 = doc.add_object(dictionary! {
            "Type" => "Page",
            "Parent" => pages_id,
            "MediaBox" => vec![0.into(), 0.into(), 595.into(), 842.into()],
        });
        let p2 = doc.add_object(dictionary! {
            "Type" => "Page",
            "Parent" => pages_id,
            "MediaBox" => vec![0.into(), 0.into(), 595.into(), 842.into()],
        });
        doc.objects.insert(
            pages_id,
            Object::Dictionary(dictionary! {
                "Type" => "Pages",
                "Kids" => vec![p0.into(), p1.into(), p2.into()],
                "Count" => 3,
            }),
        );

        let outlines_id = doc.new_object_id();
        let ch1_id = doc.new_object_id();
        let sec1_1_id = doc.new_object_id();
        let ch2_id = doc.new_object_id();

        doc.objects.insert(
            sec1_1_id,
            Object::Dictionary(dictionary! {
                "Title" => Object::String(encode_utf16be_bom("1.1 Định nghĩa tích phân"), StringFormat::Literal),
                "Parent" => ch1_id,
                "Dest" => vec![p1.into(), Object::Name(b"Fit".to_vec())],
            }),
        );
        doc.objects.insert(
            ch1_id,
            Object::Dictionary(dictionary! {
                "Title" => Object::String(encode_utf16be_bom("Chương 1: Giải tích cơ bản"), StringFormat::Literal),
                "Parent" => outlines_id,
                "First" => sec1_1_id,
                "Last" => sec1_1_id,
                "Next" => ch2_id,
                "Dest" => vec![p0.into(), Object::Name(b"Fit".to_vec())],
            }),
        );
        doc.objects.insert(
            ch2_id,
            Object::Dictionary(dictionary! {
                "Title" => Object::String(encode_utf16be_bom("Chương 2: Phương trình vi phân"), StringFormat::Literal),
                "Parent" => outlines_id,
                "A" => dictionary! {
                    "S" => "GoTo",
                    "D" => vec![p2.into(), Object::Name(b"Fit".to_vec())],
                },
            }),
        );
        doc.objects.insert(
            outlines_id,
            Object::Dictionary(dictionary! {
                "Type" => "Outlines",
                "First" => ch1_id,
                "Last" => ch2_id,
                "Count" => 3,
            }),
        );

        let catalog_id = doc.add_object(dictionary! {
            "Type" => "Catalog",
            "Pages" => pages_id,
            "Outlines" => outlines_id,
        });
        doc.trailer.set("Root", catalog_id);

        let mut bytes = Vec::new();
        doc.save_to(&mut bytes).unwrap();

        let outline = extract_pdf_outline(&bytes);
        assert_eq!(outline.len(), 3);
        assert_eq!(outline[0].title, "Chương 1: Giải tích cơ bản");
        assert_eq!((outline[0].pdf_page_index, outline[0].depth), (0, 0));
        assert_eq!(outline[1].title, "1.1 Định nghĩa tích phân");
        assert_eq!((outline[1].pdf_page_index, outline[1].depth), (1, 1));
        assert_eq!(outline[2].title, "Chương 2: Phương trình vi phân");
        assert_eq!((outline[2].pdf_page_index, outline[2].depth), (2, 0));
    }
}
