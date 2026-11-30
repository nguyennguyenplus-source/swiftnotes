//! Native bidirectional Xournal++ (`.xopp` / `.xoj`) importer and exporter.
//!
//! `.xopp` files are GZip-compressed UTF-8 XML documents (`<xournal fileversion="4">`).
//! This codec requires zero external XML dependencies and interoperates cleanly with
//! Xournal++ and Swift Note X (SNX).

use std::fmt::Write as _;
use std::io::{Read, Write};
use std::path::Path;

use flate2::read::GzDecoder;
use flate2::write::GzEncoder;
use flate2::Compression;

use crate::{
    decode_base64, encode_base64, BrushKind, BrushStyle, Color, CoreError, Document, ImageEntity,
    PagePoint, PageSize, PaperTemplate, Stroke, StrokePattern, StrokePoint,
};

/// Result of importing a `.xopp` document, including an optional companion PDF background path
/// referenced by `<background type="pdf" filename="..."/>`.
#[derive(Debug)]
pub struct XoppLoadResult {
    pub document: Document,
    pub companion_pdf_path: Option<String>,
}

/// Loads a Xournal++ `.xopp` (GZip XML or plain XML) file into a Swift Note S `Document`.
pub fn load_xopp(path: &Path) -> Result<XoppLoadResult, CoreError> {
    let raw = std::fs::read(path)
        .map_err(|e| CoreError::Storage(format!("failed to read xopp file: {e}")))?;

    let xml = if raw.len() >= 2 && raw[0] == 0x1F && raw[1] == 0x8B {
        let mut decoder = GzDecoder::new(&raw[..]);
        let mut s = String::new();
        decoder
            .read_to_string(&mut s)
            .map_err(|e| CoreError::Storage(format!("failed to decompress xopp gzip: {e}")))?;
        s
    } else {
        String::from_utf8(raw)
            .map_err(|e| CoreError::Storage(format!("invalid UTF-8 in xopp file: {e}")))?
    };

    let title = path
        .file_stem()
        .and_then(|s| s.to_str())
        .filter(|s| !s.is_empty())
        .unwrap_or("Imported Note");

    parse_xopp_xml(&xml, title, path.parent())
}

/// Parses Xournal++ XML text into a `Document`.
pub fn parse_xopp_xml(
    xml: &str,
    default_title: &str,
    base_dir: Option<&Path>,
) -> Result<XoppLoadResult, CoreError> {
    let mut doc = Document::new(default_title);
    let mut companion_pdf_path: Option<String> = None;
    let mut first_page_used = false;
    let mut current_page_id = doc
        .pages()
        .first()
        .map(|p| p.id)
        .ok_or_else(|| CoreError::Storage("document has no initial page".into()))?;
    let mut page_scale = 1.0_f64;

    let mut pos = 0_usize;
    let bytes = xml.as_bytes();
    while pos < bytes.len() {
        let Some(lt_rel) = xml[pos..].find('<') else {
            break;
        };
        let lt = pos + lt_rel;
        if xml[lt..].starts_with("<!--") {
            if let Some(end_rel) = xml[lt + 4..].find("-->") {
                pos = lt + 4 + end_rel + 3;
                continue;
            }
            break;
        }
        if xml[lt..].starts_with("<?") {
            if let Some(end_rel) = xml[lt + 2..].find("?>") {
                pos = lt + 2 + end_rel + 2;
                continue;
            }
            break;
        }
        let Some(gt_rel) = xml[lt..].find('>') else {
            break;
        };
        let gt = lt + gt_rel;
        let tag_content = xml[lt + 1..gt].trim();
        pos = gt + 1;

        if tag_content.is_empty() || tag_content.starts_with('/') {
            continue;
        }
        let self_closing = tag_content.ends_with('/');
        let tag_body = tag_content.trim_end_matches('/').trim();
        let (tag_name, attr_str) = match tag_body.find(|c: char| c.is_ascii_whitespace()) {
            Some(idx) => (&tag_body[..idx], tag_body[idx..].trim()),
            None => (tag_body, ""),
        };

        match tag_name {
            "page" => {
                let w_pt = parse_attr_f64(attr_str, "width").unwrap_or(595.28);
                let h_pt = parse_attr_f64(attr_str, "height").unwrap_or(841.89);
                // Scale cleanly so standard A4 (595.28pt) maps to comfortable ~820px SNS canvas width
                page_scale = if w_pt > 10.0 {
                    (820.0 / w_pt).clamp(0.5, 2.5)
                } else {
                    1.0
                };
                let size = PageSize {
                    width: (w_pt * page_scale).clamp(240.0, 2400.0),
                    height: (h_pt * page_scale).clamp(240.0, 3200.0),
                };

                if !first_page_used {
                    first_page_used = true;
                    if let Ok(p) = doc.page_mut(current_page_id) {
                        p.size = size;
                        p.template = PaperTemplate::Blank;
                        p.background = Color::WHITE;
                    }
                } else {
                    current_page_id = doc.add_page();
                    if let Ok(p) = doc.page_mut(current_page_id) {
                        p.size = size;
                        p.template = PaperTemplate::Blank;
                        p.background = Color::WHITE;
                    }
                }
            }
            "background" => {
                let bg_type = parse_attr(attr_str, "type").unwrap_or("solid");
                if bg_type == "pdf" {
                    if companion_pdf_path.is_none() {
                        if let Some(fname) = parse_attr(attr_str, "filename") {
                            let resolved = resolve_pdf_path(fname, base_dir);
                            companion_pdf_path = Some(resolved);
                        }
                    }
                    if let Ok(p) = doc.page_mut(current_page_id) {
                        p.template = PaperTemplate::Blank;
                        p.background = Color::WHITE;
                    }
                } else {
                    let style = parse_attr(attr_str, "style").unwrap_or("plain");
                    let color = parse_attr(attr_str, "color")
                        .and_then(parse_xopp_color)
                        .unwrap_or(Color::WHITE);
                    let template = match style {
                        "graph" => PaperTemplate::MathGrid { spacing_px: 36.0 },
                        "lined" | "ruled" => PaperTemplate::Ruled { spacing_px: 36.0 },
                        "dotted" => PaperTemplate::Dotted { spacing_px: 36.0 },
                        _ => PaperTemplate::Blank,
                    };
                    if let Ok(p) = doc.page_mut(current_page_id) {
                        p.template = template;
                        p.background = color;
                    }
                }
            }
            "stroke" if !self_closing => {
                let Some(close_rel) = xml[pos..].find("</stroke>") else {
                    continue;
                };
                let body = xml[pos..pos + close_rel].trim();
                pos = pos + close_rel + "</stroke>".len();

                let tool = parse_attr(attr_str, "tool").unwrap_or("pen");
                if tool == "eraser" {
                    continue;
                }
                let mut color = parse_attr(attr_str, "color")
                    .and_then(parse_xopp_color)
                    .unwrap_or(Color::BLACK);
                let kind = if tool == "highlighter" {
                    if color.a == 255 {
                        color.a = 128;
                    }
                    BrushKind::HighlighterRound
                } else {
                    BrushKind::Pen
                };
                let pattern = match parse_attr(attr_str, "style").unwrap_or("solid") {
                    "dash" | "dashdot" => StrokePattern::Dashed,
                    "dot" => StrokePattern::Dotted,
                    _ => StrokePattern::Solid,
                };

                let widths: Vec<f32> = parse_attr(attr_str, "width")
                    .map(|w| {
                        w.split_ascii_whitespace()
                            .filter_map(|t| t.parse::<f32>().ok())
                            .collect()
                    })
                    .unwrap_or_default();
                let base_width = widths.first().copied().unwrap_or(1.8) * (page_scale as f32);

                let nums: Vec<f64> = body
                    .split_ascii_whitespace()
                    .filter_map(|t| t.parse::<f64>().ok())
                    .collect();
                if nums.len() < 4 {
                    continue;
                }

                let has_variable_pressure = widths.len() > 1;
                let mut pts = Vec::with_capacity(nums.len() / 2);
                for (idx, pair) in nums.as_chunks::<2>().0.iter().enumerate() {
                    let px = pair[0] * page_scale;
                    let py = pair[1] * page_scale;
                    let pressure = if has_variable_pressure {
                        let seg_w = widths.get(idx).copied().unwrap_or(widths[0]);
                        let ratio = if base_width > 0.01 {
                            (seg_w * (page_scale as f32)) / base_width
                        } else {
                            1.0
                        };
                        (ratio * 0.55).clamp(0.12, 1.0)
                    } else {
                        0.55
                    };
                    pts.push(StrokePoint::new(
                        PagePoint::new(px, py),
                        pressure,
                        0.0,
                        0.0,
                        idx as u64,
                    ));
                }

                let style = BrushStyle::new(
                    kind,
                    color,
                    base_width.clamp(0.4, 48.0),
                    if has_variable_pressure && kind == BrushKind::Pen {
                        0.65
                    } else {
                        0.0
                    },
                )
                .with_pattern(pattern);

                if let Ok(page) = doc.page_mut(current_page_id) {
                    let sid = page.alloc_stroke_id();
                    if let Some(stroke) = Stroke::new(sid, style, pts) {
                        page.insert_stroke(stroke);
                    }
                }
            }
            "image" if !self_closing => {
                let Some(close_rel) = xml[pos..].find("</image>") else {
                    continue;
                };
                let body = xml[pos..pos + close_rel].trim();
                pos = pos + close_rel + "</image>".len();

                let left = parse_attr_f64(attr_str, "left").unwrap_or(0.0) * page_scale;
                let top = parse_attr_f64(attr_str, "top").unwrap_or(0.0) * page_scale;
                let right = parse_attr_f64(attr_str, "right").unwrap_or(200.0) * page_scale;
                let bottom = parse_attr_f64(attr_str, "bottom").unwrap_or(200.0) * page_scale;
                if let Ok(png_bytes) = decode_base64(body) {
                    if let Some((pw, ph)) = sniff_png_dimensions(&png_bytes) {
                        if let Ok(page) = doc.page_mut(current_page_id) {
                            let id = page.alloc_image_id();
                            page.insert_image(ImageEntity {
                                id,
                                x: left,
                                y: top,
                                width: (right - left).max(16.0),
                                height: (bottom - top).max(16.0),
                                rotation_rad: 0.0,
                                pixel_w: pw,
                                pixel_h: ph,
                                locked: false,
                                crop_left: 0.0,
                                crop_top: 0.0,
                                crop_right: 1.0,
                                crop_bottom: 1.0,
                                png_bytes,
                            });
                        }
                    }
                }
            }
            _ => {}
        }
    }

    if !first_page_used {
        return Err(CoreError::Storage(
            "xopp file contained no valid <page> elements".into(),
        ));
    }

    Ok(XoppLoadResult {
        document: doc,
        companion_pdf_path,
    })
}

/// Saves a Swift Note S `Document` as a standard GZip-compressed Xournal++ `.xopp` file (v4).
pub fn save_xopp(doc: &Document, path: &Path) -> Result<(), CoreError> {
    let xml = serialize_xopp_xml(doc);
    let mut encoder = GzEncoder::new(Vec::new(), Compression::default());
    encoder
        .write_all(xml.as_bytes())
        .map_err(|e| CoreError::Storage(format!("failed to gzip xopp xml: {e}")))?;
    let gz = encoder
        .finish()
        .map_err(|e| CoreError::Storage(format!("failed to finish xopp gzip: {e}")))?;
    crate::write_atomic_bytes(path, &gz)
        .map_err(|e| CoreError::Storage(format!("failed to write xopp file: {e}")))
}

/// Serializes a `Document` into Xournal++ v4 XML text.
#[must_use]
pub fn serialize_xopp_xml(doc: &Document) -> String {
    let mut xml = String::with_capacity(16 * 1024);
    xml.push_str("<?xml version=\"1.0\" standalone=\"no\"?>\n");
    xml.push_str("<xournal creator=\"Swift Note S 0.5.0\" fileversion=\"4\">\n");
    let _ = writeln!(xml, "<title>{}</title>", escape_xml(&doc.title));

    // Convert SNS canvas pixels (820px width) to standard PDF/Xournal++ points (595.28pt A4 width)
    const PX_TO_PT: f64 = 595.28 / 820.0;

    for page in doc.pages() {
        let w_pt = page.size.width * PX_TO_PT;
        let h_pt = page.size.height * PX_TO_PT;
        let _ = writeln!(xml, "<page width=\"{w_pt:.2}\" height=\"{h_pt:.2}\">");

        let style = match page.template {
            PaperTemplate::MathGrid { .. } | PaperTemplate::Isometric { .. } => "graph",
            PaperTemplate::Ruled { .. }
            | PaperTemplate::Cornell { .. }
            | PaperTemplate::MusicStaves { .. } => "ruled",
            PaperTemplate::Dotted { .. } => "dotted",
            PaperTemplate::Blank => "plain",
        };
        let bg = page.background;
        let _ = writeln!(
            xml,
            "<background type=\"solid\" color=\"#{:02x}{:02x}{:02x}{:02x}\" style=\"{style}\"/>",
            bg.r, bg.g, bg.b, bg.a
        );
        xml.push_str("<layer>\n");

        // Embedded images (including imported PDF backgrounds!)
        for img in page.images() {
            let l = img.x * PX_TO_PT;
            let t = img.y * PX_TO_PT;
            let r = (img.x + img.width) * PX_TO_PT;
            let b = (img.y + img.height) * PX_TO_PT;
            let b64 = encode_base64(&img.png_bytes);
            let _ = writeln!(
                xml,
                "<image left=\"{l:.2}\" top=\"{t:.2}\" right=\"{r:.2}\" bottom=\"{b:.2}\">{b64}</image>"
            );
        }

        // Vector strokes with per-point pressure widths
        for stroke in page.strokes_in_order() {
            if stroke.points.len() < 2 {
                continue;
            }
            let tool = match stroke.style.kind {
                BrushKind::HighlighterRound | BrushKind::HighlighterSquare => "highlighter",
                BrushKind::Pen | BrushKind::Pencil | BrushKind::Calligraphy { .. } => "pen",
            };
            let pat = match stroke.style.pattern {
                StrokePattern::Solid => "",
                StrokePattern::Dashed => " style=\"dash\"",
                StrokePattern::Dotted => " style=\"dot\"",
            };
            let c = stroke.style.color;
            let base_w = (f64::from(stroke.style.width) * PX_TO_PT).max(0.35);

            let _ = write!(
                xml,
                "<stroke tool=\"{tool}\"{pat} color=\"#{:02x}{:02x}{:02x}{:02x}\" width=\"{base_w:.2}",
                c.r, c.g, c.b, c.a
            );
            if stroke.style.pressure_sensitivity > 0.05 && tool == "pen" {
                for pt in stroke.points.iter().skip(1) {
                    let w = (base_w * (0.45 + f64::from(pt.pressure) * 1.1)).max(0.25);
                    let _ = write!(xml, " {w:.2}");
                }
            }
            xml.push_str("\">");
            for (i, pt) in stroke.points.iter().enumerate() {
                if i > 0 {
                    xml.push(' ');
                }
                let _ = write!(xml, "{:.2} {:.2}", pt.pos.x * PX_TO_PT, pt.pos.y * PX_TO_PT);
            }
            xml.push_str("</stroke>\n");
        }

        xml.push_str("</layer>\n</page>\n");
    }

    xml.push_str("</xournal>\n");
    xml
}

fn escape_xml(s: &str) -> String {
    let mut out = String::with_capacity(s.len());
    for ch in s.chars() {
        match ch {
            '&' => out.push_str("&amp;"),
            '<' => out.push_str("&lt;"),
            '>' => out.push_str("&gt;"),
            '"' => out.push_str("&quot;"),
            _ => out.push(ch),
        }
    }
    out
}

fn parse_attr<'a>(attrs: &'a str, key: &str) -> Option<&'a str> {
    let needle = format!("{key}=\"");
    let start = attrs.find(&needle)? + needle.len();
    let rest = &attrs[start..];
    let end = rest.find('"')?;
    Some(&rest[..end])
}

fn parse_attr_f64(attrs: &str, key: &str) -> Option<f64> {
    parse_attr(attrs, key)?.trim().parse::<f64>().ok()
}

fn parse_xopp_color(s: &str) -> Option<Color> {
    let t = s.trim();
    if let Some(hex) = t.strip_prefix('#') {
        if hex.len() == 8 {
            let r = u8::from_str_radix(&hex[0..2], 16).ok()?;
            let g = u8::from_str_radix(&hex[2..4], 16).ok()?;
            let b = u8::from_str_radix(&hex[4..6], 16).ok()?;
            let a = u8::from_str_radix(&hex[6..8], 16).ok()?;
            return Some(Color::rgba(r, g, b, a));
        }
        if hex.len() == 6 {
            let r = u8::from_str_radix(&hex[0..2], 16).ok()?;
            let g = u8::from_str_radix(&hex[2..4], 16).ok()?;
            let b = u8::from_str_radix(&hex[4..6], 16).ok()?;
            return Some(Color::rgb(r, g, b));
        }
    }
    match t.to_ascii_lowercase().as_str() {
        "black" => Some(Color::rgb(0x18, 0x18, 0x1B)),
        "blue" => Some(Color::rgb(0x00, 0x7A, 0xFF)),
        "red" => Some(Color::rgb(0xE5, 0x39, 0x35)),
        "green" => Some(Color::rgb(0x2E, 0x7D, 0x32)),
        "gray" | "grey" => Some(Color::rgb(0x80, 0x80, 0x80)),
        "lightblue" => Some(Color::rgb(0x32, 0xAD, 0xE6)),
        "lightgreen" => Some(Color::rgb(0x34, 0xC7, 0x59)),
        "magenta" => Some(Color::rgb(0xAF, 0x52, 0xDE)),
        "orange" => Some(Color::rgb(0xFF, 0x95, 0x00)),
        "yellow" => Some(Color::rgb(0xFF, 0xD6, 0x0A)),
        "white" => Some(Color::WHITE),
        _ => None,
    }
}

fn resolve_pdf_path(raw: &str, base_dir: Option<&Path>) -> String {
    let p = Path::new(raw);
    if p.is_absolute() && p.exists() {
        return raw.to_string();
    }
    if let Some(dir) = base_dir {
        let joined = dir.join(raw);
        if joined.exists() {
            return joined.to_string_lossy().into_owned();
        }
        if let Some(name) = p.file_name() {
            let sibling = dir.join(name);
            if sibling.exists() {
                return sibling.to_string_lossy().into_owned();
            }
        }
    }
    raw.to_string()
}

fn sniff_png_dimensions(bytes: &[u8]) -> Option<(u32, u32)> {
    // Standard PNG signature (8 bytes) + IHDR length (4) + "IHDR" (4) + width (4) + height (4)
    if bytes.len() < 24 || &bytes[0..8] != b"\x89PNG\r\n\x1a\n" || &bytes[12..16] != b"IHDR" {
        return None;
    }
    let w = u32::from_be_bytes([bytes[16], bytes[17], bytes[18], bytes[19]]);
    let h = u32::from_be_bytes([bytes[20], bytes[21], bytes[22], bytes[23]]);
    if w == 0 || h == 0 {
        return None;
    }
    Some((w, h))
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;

    #[test]
    fn xopp_gzip_save_and_load_roundtrips_pages_strokes_and_templates() {
        let mut doc = Document::new("Physics Notes");
        let p0_id = doc.pages()[0].id;
        {
            let p0 = doc.page_mut(p0_id).unwrap();
            p0.template = PaperTemplate::MathGrid { spacing_px: 36.0 };
            let sid = p0.alloc_stroke_id();
            let style = BrushStyle::new(BrushKind::Pen, Color::rgb(0x00, 0x7A, 0xFF), 1.2, 0.65);
            let pts = vec![
                StrokePoint::simple(40.0, 50.0, 0.4),
                StrokePoint::simple(120.0, 90.0, 0.8),
                StrokePoint::simple(200.0, 140.0, 0.6),
            ];
            p0.insert_stroke(Stroke::new(sid, style, pts).unwrap());
        }
        let p1_id = doc.add_page();
        {
            let p1 = doc.page_mut(p1_id).unwrap();
            p1.template = PaperTemplate::Ruled { spacing_px: 36.0 };
            p1.background = Color::WHITE;
            let sid = p1.alloc_stroke_id();
            let hl = BrushStyle::new(
                BrushKind::HighlighterRound,
                Color::rgba(0xFF, 0xE6, 0x38, 140),
                18.0,
                0.0,
            );
            p1.insert_stroke(
                Stroke::new(
                    sid,
                    hl,
                    vec![
                        StrokePoint::simple(20.0, 80.0, 0.5),
                        StrokePoint::simple(280.0, 80.0, 0.5),
                    ],
                )
                .unwrap(),
            );
        }

        let tmp = std::env::temp_dir().join("swiftnote_s_test_roundtrip.xopp");
        save_xopp(&doc, &tmp).unwrap();
        let loaded = load_xopp(&tmp).unwrap();
        assert_eq!(loaded.document.pages().len(), 2);
        assert_eq!(loaded.document.pages()[0].stroke_count(), 1);
        assert_eq!(loaded.document.pages()[1].stroke_count(), 1);
        assert!(matches!(
            loaded.document.pages()[0].template,
            PaperTemplate::MathGrid { .. }
        ));
        assert!(matches!(
            loaded.document.pages()[1].template,
            PaperTemplate::Ruled { .. }
        ));
        let _ = std::fs::remove_file(tmp);
    }
}
