use std::io::{Read, Write};
use std::path::Path;

use flate2::read::ZlibDecoder;
use flate2::write::ZlibEncoder;
use flate2::Compression;
use swiftnote_core::{
    Document, DocumentSnapshot, Page, Rect, StrokeOutlineBuilder, PNG_VECTOR_CHUNK_TYPE,
};
use tiny_skia::{Pixmap, Transform};

use crate::error::RenderError;
use crate::paper::draw_paper;
use crate::stroke_painter::paint_stroke;

/// Renders an entire [`Page`] at `scale` (e.g., `2.0` for 192 DPI) into straight RGBA8 bytes.
pub fn render_page_rgba(page: &Page, scale: f64) -> Result<(u32, u32, Vec<u8>), RenderError> {
    let safe_scale = if scale.is_finite() {
        scale.clamp(0.5, 4.0)
    } else {
        1.5
    };
    let width = ((page.size.width * safe_scale).round() as u32).max(1);
    let height = ((page.size.height * safe_scale).round() as u32).max(1);

    let mut pixmap =
        Pixmap::new(width, height).ok_or(RenderError::PixmapAllocation { width, height })?;
    let transform = Transform::from_scale(safe_scale as f32, safe_scale as f32);
    let full_rect = Rect::from_xywh(0.0, 0.0, page.size.width, page.size.height);

    let mut pm = pixmap.as_mut();
    draw_paper(&mut pm, page, full_rect, transform);
    let is_dark = page.background.is_dark();
    let mut scratch = StrokeOutlineBuilder::with_capacity(128);
    for stroke in page.strokes_in_order() {
        paint_stroke(&mut pm, stroke, transform, is_dark, &mut scratch);
    }

    // Un-premultiply RGBA for standard PNG output.
    let mut rgba = pixmap.take();
    for px in rgba.as_chunks_mut::<4>().0 {
        let a = px[3];
        if a > 0 && a < 255 {
            let af = f32::from(a) / 255.0;
            px[0] = ((f32::from(px[0]) / af).min(255.0)) as u8;
            px[1] = ((f32::from(px[1]) / af).min(255.0)) as u8;
            px[2] = ((f32::from(px[2]) / af).min(255.0)) as u8;
        }
    }
    Ok((width, height, rgba))
}

/// Saves a Swift Note document as a standard viewable `.png` image (first page preview) with an
/// embedded zlib-compressed `swNK` vector chunk preserving all pages, paper templates, and strokes.
pub fn save_document_png(
    doc: &Document,
    path: &Path,
    preview_scale: f64,
) -> Result<(), RenderError> {
    let first_page = doc
        .pages()
        .first()
        .ok_or_else(|| RenderError::Export("document has no pages".into()))?;
    let (width, height, rgba) = render_page_rgba(first_page, preview_scale)?;

    // Encode standard PNG into memory
    let mut png_bytes = Vec::with_capacity(rgba.len() / 4);
    {
        let mut encoder = png::Encoder::new(&mut png_bytes, width, height);
        encoder.set_color(png::ColorType::Rgba);
        encoder.set_depth(png::BitDepth::Eight);
        let mut writer = encoder
            .write_header()
            .map_err(|e| RenderError::Export(e.to_string()))?;
        writer
            .write_image_data(&rgba)
            .map_err(|e| RenderError::Export(e.to_string()))?;
    }

    // Serialize + zlib-compress DocumentSnapshot
    let snapshot = DocumentSnapshot::from_document(doc);
    let json_bytes = snapshot
        .to_json_bytes()
        .map_err(|e| RenderError::Export(e.to_string()))?;
    let mut zenc = ZlibEncoder::new(Vec::new(), Compression::default());
    zenc.write_all(&json_bytes)
        .map_err(|e| RenderError::Export(e.to_string()))?;
    let compressed = zenc
        .finish()
        .map_err(|e| RenderError::Export(e.to_string()))?;

    // Inject ancillary `swNK` chunk right before the final `IEND` chunk (12 bytes at end of PNG)
    let out_bytes = inject_png_chunk(&png_bytes, PNG_VECTOR_CHUNK_TYPE, &compressed)?;

    // Atomic save via sibling temp file + rename so crashes or full disk NEVER corrupt notes.
    let tmp_path = {
        let mut os = path.as_os_str().to_os_string();
        os.push(".swiftnote.tmp");
        std::path::PathBuf::from(os)
    };
    std::fs::write(&tmp_path, &out_bytes).map_err(|e| RenderError::Export(e.to_string()))?;
    if let Err(rename_err) = std::fs::rename(&tmp_path, path) {
        // Fallback for filesystems where rename over existing target fails (e.g. certain mounts).
        if let Err(write_err) = std::fs::write(path, &out_bytes) {
            let _ = std::fs::remove_file(&tmp_path);
            return Err(RenderError::Export(format!(
                "atomic rename failed ({rename_err}); direct write failed ({write_err})"
            )));
        }
        let _ = std::fs::remove_file(&tmp_path);
    }
    Ok(())
}

/// Hard cap on decompressed `swNK` vector JSON payload (64 MiB) to defend against zip bombs.
const MAX_VECTOR_JSON_BYTES: u64 = 64 * 1024 * 1024;

/// Loads an editable Swift Note document from a `.png` file containing a `swNK` vector chunk.
pub fn load_document_png(path: &Path) -> Result<Document, RenderError> {
    let raw = std::fs::read(path).map_err(|e| RenderError::Export(e.to_string()))?;
    let payload = extract_png_chunk(&raw, PNG_VECTOR_CHUNK_TYPE)?.ok_or_else(|| {
        RenderError::Export("PNG does not contain Swift Note vector data (swNK)".into())
    })?;

    let decoder = ZlibDecoder::new(payload);
    let mut json_bytes = Vec::new();
    decoder
        .take(MAX_VECTOR_JSON_BYTES + 1)
        .read_to_end(&mut json_bytes)
        .map_err(|e| RenderError::Export(e.to_string()))?;
    if json_bytes.len() as u64 > MAX_VECTOR_JSON_BYTES {
        return Err(RenderError::Export(
            "Swift Note vector payload exceeds safety size limit".into(),
        ));
    }

    let snapshot = DocumentSnapshot::from_json_bytes(&json_bytes)
        .map_err(|e| RenderError::Export(e.to_string()))?;
    Ok(snapshot.into_document())
}

const PNG_SIGNATURE: &[u8; 8] = b"\x89PNG\r\n\x1a\n";

fn inject_png_chunk(
    png_bytes: &[u8],
    chunk_type: [u8; 4],
    payload: &[u8],
) -> Result<Vec<u8>, RenderError> {
    if png_bytes.len() < 20 || &png_bytes[..8] != PNG_SIGNATURE {
        return Err(RenderError::Export("invalid PNG header".into()));
    }
    // Locate IEND chunk start
    let mut pos = 8_usize;
    let mut iend_pos = None;
    while pos + 12 <= png_bytes.len() {
        let len = u32::from_be_bytes([
            png_bytes[pos],
            png_bytes[pos + 1],
            png_bytes[pos + 2],
            png_bytes[pos + 3],
        ]) as usize;
        let ctype = &png_bytes[pos + 4..pos + 8];
        if ctype == b"IEND" {
            iend_pos = Some(pos);
            break;
        }
        pos = pos
            .checked_add(12)
            .and_then(|v| v.checked_add(len))
            .ok_or_else(|| RenderError::Export("corrupt PNG chunk length".into()))?;
    }
    let insert_at =
        iend_pos.ok_or_else(|| RenderError::Export("missing IEND chunk in PNG".into()))?;

    let mut out = Vec::with_capacity(png_bytes.len() + payload.len() + 12);
    out.extend_from_slice(&png_bytes[..insert_at]);
    let len_u32 = u32::try_from(payload.len())
        .map_err(|_| RenderError::Export("vector payload exceeds PNG chunk size limit".into()))?;
    out.extend_from_slice(&len_u32.to_be_bytes());
    out.extend_from_slice(&chunk_type);
    out.extend_from_slice(payload);
    let crc = crc32_png(&chunk_type, payload);
    out.extend_from_slice(&crc.to_be_bytes());
    out.extend_from_slice(&png_bytes[insert_at..]);
    Ok(out)
}

fn extract_png_chunk(png_bytes: &[u8], target: [u8; 4]) -> Result<Option<&[u8]>, RenderError> {
    if png_bytes.len() < 20 || &png_bytes[..8] != PNG_SIGNATURE {
        return Err(RenderError::Export("not a valid PNG file".into()));
    }
    let mut pos = 8_usize;
    while pos + 12 <= png_bytes.len() {
        let len = u32::from_be_bytes([
            png_bytes[pos],
            png_bytes[pos + 1],
            png_bytes[pos + 2],
            png_bytes[pos + 3],
        ]) as usize;
        let ctype = &png_bytes[pos + 4..pos + 8];
        let data_start = pos + 8;
        let data_end = data_start
            .checked_add(len)
            .ok_or_else(|| RenderError::Export("corrupt PNG chunk length".into()))?;
        if data_end + 4 > png_bytes.len() {
            return Err(RenderError::Export("truncated PNG chunk".into()));
        }
        if ctype == target {
            let stored_crc = u32::from_be_bytes([
                png_bytes[data_end],
                png_bytes[data_end + 1],
                png_bytes[data_end + 2],
                png_bytes[data_end + 3],
            ]);
            let payload = &png_bytes[data_start..data_end];
            let expected_crc = crc32_png(&target, payload);
            if stored_crc != expected_crc {
                return Err(RenderError::Export(
                    "corrupted Swift Note vector chunk (CRC mismatch)".into(),
                ));
            }
            return Ok(Some(payload));
        }
        if ctype == b"IEND" {
            break;
        }
        pos = data_end + 4;
    }
    Ok(None)
}

fn crc32_png(chunk_type: &[u8; 4], data: &[u8]) -> u32 {
    let mut crc = 0xFFFF_FFFF_u32;
    for &b in chunk_type.iter().chain(data.iter()) {
        crc ^= u32::from(b);
        for _ in 0..8 {
            let mask = (crc & 1).wrapping_neg();
            crc = (crc >> 1) ^ (0xEDB8_8320 & mask);
        }
    }
    !crc
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use swiftnote_core::{BrushKind, BrushStyle, Color, Stroke, StrokePoint};

    #[test]
    fn save_and_load_png_preserves_viewable_image_and_vector_strokes() {
        let mut doc = Document::new("Physics Notes");
        let p1 = doc.pages()[0].id;
        let style = BrushStyle::new(BrushKind::Pen, Color::RED, 4.0, 0.6);
        {
            let page = doc.page_mut(p1).unwrap();
            let sid = page.alloc_stroke_id();
            let s = Stroke::new(
                sid,
                style,
                vec![
                    StrokePoint::simple(25.0, 30.0, 0.5),
                    StrokePoint::simple(120.0, 90.0, 0.8),
                ],
            )
            .unwrap();
            page.insert_stroke(s);
        }

        let tmp = std::env::temp_dir().join("swiftnote_roundtrip_test.png");
        save_document_png(&doc, &tmp, 1.0).unwrap();

        // Standard PNG decoder must read it cleanly as a normal image!
        let file = std::fs::File::open(&tmp).unwrap();
        let decoder = png::Decoder::new(file);
        let reader = decoder.read_info().unwrap();
        assert_eq!(reader.info().width, 816);
        assert_eq!(reader.info().height, 1056);

        // Swift Note loader recovers exact editable vector strokes!
        let loaded = load_document_png(&tmp).unwrap();
        assert_eq!(loaded.title, "Physics Notes");
        assert_eq!(loaded.page(p1).unwrap().stroke_count(), 1);
        let _ = std::fs::remove_file(&tmp);
    }

    #[test]
    fn corrupted_png_chunk_crc_is_rejected() {
        let doc = Document::new("CRC Check");
        let tmp = std::env::temp_dir().join("swiftnote_crc_corrupt_test.png");
        save_document_png(&doc, &tmp, 1.0).unwrap();

        let mut bytes = std::fs::read(&tmp).unwrap();
        let pos = bytes
            .windows(4)
            .position(|w| w == PNG_VECTOR_CHUNK_TYPE)
            .expect("swNK chunk present");
        // Flip one bit inside the chunk payload without updating CRC
        bytes[pos + 5] ^= 0xFF;
        std::fs::write(&tmp, &bytes).unwrap();

        let err = load_document_png(&tmp).unwrap_err();
        assert!(
            err.to_string().contains("CRC"),
            "expected CRC mismatch error, got: {err}"
        );
        let _ = std::fs::remove_file(&tmp);
    }
}
