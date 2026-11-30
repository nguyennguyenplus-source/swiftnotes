use std::io::{Read, Write};
use std::path::Path;

use flate2::read::ZlibDecoder;
use flate2::write::ZlibEncoder;
use flate2::Compression;
use swiftnote_core::{
    Document, DocumentSnapshot, Page, Rect, StrokeOutlineBuilder, StrokePattern,
    PNG_VECTOR_CHUNK_TYPE,
};
use tiny_skia::{
    FilterQuality, LineCap, LineJoin, Paint, PathBuilder, Pixmap, PixmapPaint,
    Stroke as SkiaStroke, StrokeDash, Transform,
};

use crate::error::RenderError;
use crate::paper::draw_paper;
use crate::stroke_painter::paint_stroke;

/// Encodes straight RGBA8 pixels into a lossless PNG byte buffer.
pub fn encode_png_rgba(width: u32, height: u32, rgba: &[u8]) -> Result<Vec<u8>, RenderError> {
    let expected = (width as usize)
        .checked_mul(height as usize)
        .and_then(|v| v.checked_mul(4))
        .ok_or_else(|| RenderError::Export("image dimensions overflow".into()))?;
    if rgba.len() < expected || width == 0 || height == 0 {
        return Err(RenderError::Export("invalid RGBA buffer length".into()));
    }
    let mut out = Vec::with_capacity(expected / 4);
    {
        let mut encoder = png::Encoder::new(&mut out, width, height);
        encoder.set_color(png::ColorType::Rgba);
        encoder.set_depth(png::BitDepth::Eight);
        let mut writer = encoder
            .write_header()
            .map_err(|e| RenderError::Export(e.to_string()))?;
        writer
            .write_image_data(&rgba[..expected])
            .map_err(|e| RenderError::Export(e.to_string()))?;
    }
    Ok(out)
}

/// Decodes any PNG byte buffer into straight RGBA8 `(width, height, rgba)`.
pub fn decode_png_rgba(png_bytes: &[u8]) -> Result<(u32, u32, Vec<u8>), RenderError> {
    let mut decoder = png::Decoder::new(png_bytes);
    decoder.set_transformations(png::Transformations::EXPAND | png::Transformations::STRIP_16);
    let mut reader = decoder
        .read_info()
        .map_err(|e| RenderError::Export(e.to_string()))?;
    let buf_size = reader.output_buffer_size();
    let mut raw = vec![0u8; buf_size];
    let info = reader
        .next_frame(&mut raw)
        .map_err(|e| RenderError::Export(e.to_string()))?;
    let bytes = &raw[..info.buffer_size()];
    let pixel_count = (info.width as usize)
        .checked_mul(info.height as usize)
        .ok_or_else(|| RenderError::Export("decoded image overflow".into()))?;
    let mut rgba = Vec::with_capacity(pixel_count * 4);
    match info.color_type {
        png::ColorType::Rgba => rgba.extend_from_slice(bytes),
        png::ColorType::Rgb => {
            for px in bytes.as_chunks::<3>().0 {
                rgba.extend_from_slice(&[px[0], px[1], px[2], 255]);
            }
        }
        png::ColorType::GrayscaleAlpha => {
            for px in bytes.as_chunks::<2>().0 {
                rgba.extend_from_slice(&[px[0], px[0], px[0], px[1]]);
            }
        }
        png::ColorType::Grayscale => {
            for &g in bytes {
                rgba.extend_from_slice(&[g, g, g, 255]);
            }
        }
        png::ColorType::Indexed => {
            return Err(RenderError::Export(
                "unexpected unexpanded indexed PNG".into(),
            ));
        }
    }
    Ok((info.width, info.height, rgba))
}

/// Renders an entire [`Page`] at `scale` (e.g., `2.0` for 192 DPI) into straight RGBA8 bytes.
pub fn render_page_rgba(page: &Page, scale: f64) -> Result<(u32, u32, Vec<u8>), RenderError> {
    render_page_rgba_themed(page, scale, false)
}

/// Renders an entire [`Page`] with optional Non-Destructive Blackboard theme (`#16181D` + smart
/// chroma-preserving color inversion) without modifying the page's stored stroke colors.
pub fn render_page_rgba_themed(
    page: &Page,
    scale: f64,
    blackboard: bool,
) -> Result<(u32, u32, Vec<u8>), RenderError> {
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

    let mut themed_page = page.clone();
    if blackboard {
        themed_page.background = swiftnote_core::Color::rgb(0x16, 0x18, 0x1D);
    }

    let mut pm = pixmap.as_mut();
    draw_paper(&mut pm, &themed_page, full_rect, transform);
    let is_dark = themed_page.background.is_dark();

    // Render PictureLayer images (crop & rotation aware) behind shapes & strokes!
    for img in page.images() {
        let Ok((iw, ih, rgba)) = decode_png_rgba(&img.png_bytes) else {
            continue;
        };
        if iw == 0 || ih == 0 || img.width <= 0.5 || img.height <= 0.5 {
            continue;
        }
        let cl = f64::from(img.crop_left).clamp(0.0, 0.98);
        let ct = f64::from(img.crop_top).clamp(0.0, 0.98);
        let cr = f64::from(img.crop_right).clamp(cl + 0.02, 1.0);
        let cb = f64::from(img.crop_bottom).clamp(ct + 0.02, 1.0);
        let x0 = ((cl * f64::from(iw)).floor() as u32).min(iw.saturating_sub(1));
        let y0 = ((ct * f64::from(ih)).floor() as u32).min(ih.saturating_sub(1));
        let x1 = ((cr * f64::from(iw)).ceil() as u32).clamp(x0 + 1, iw);
        let y1 = ((cb * f64::from(ih)).ceil() as u32).clamp(y0 + 1, ih);
        let cw = x1 - x0;
        let ch = y1 - y0;
        let Some(mut src_pm) = Pixmap::new(cw, ch) else {
            continue;
        };
        let dst = src_pm.data_mut();
        for py in 0..ch {
            let src_row = ((y0 + py) as usize) * (iw as usize);
            let dst_row = (py as usize) * (cw as usize);
            for px in 0..cw {
                let s = (src_row + (x0 + px) as usize) * 4;
                let d = (dst_row + px as usize) * 4;
                if s + 3 < rgba.len() && d + 3 < dst.len() {
                    let a = rgba[s + 3];
                    let af = f32::from(a) / 255.0;
                    dst[d] = (f32::from(rgba[s]) * af).round() as u8;
                    dst[d + 1] = (f32::from(rgba[s + 1]) * af).round() as u8;
                    dst[d + 2] = (f32::from(rgba[s + 2]) * af).round() as u8;
                    dst[d + 3] = a;
                }
            }
        }
        let sx = (img.width / f64::from(cw)) as f32;
        let sy = (img.height / f64::from(ch)) as f32;
        let local_xform = if img.rotation_rad.abs() > 1e-4 {
            let cx = (img.x + img.width * 0.5) as f32;
            let cy = (img.y + img.height * 0.5) as f32;
            let deg = img.rotation_rad.to_degrees() as f32;
            Transform::from_scale(sx, sy)
                .post_translate(img.x as f32, img.y as f32)
                .post_rotate_at(deg, cx, cy)
        } else {
            Transform::from_scale(sx, sy).post_translate(img.x as f32, img.y as f32)
        };
        let paint = PixmapPaint {
            quality: FilterQuality::Bilinear,
            ..PixmapPaint::default()
        };
        pm.draw_pixmap(
            0,
            0,
            src_pm.as_ref(),
            &paint,
            local_xform.post_concat(transform),
            None,
        );
    }

    // Render live vector ShapeEntity objects (including 3D dashed hidden edges)
    for sh in page.shapes() {
        let sc = if blackboard {
            sh.stroke_color.blackboard_mapped()
        } else {
            sh.stroke_color
        };
        let mut paint = Paint::default();
        paint.set_color_rgba8(
            sc.r,
            sc.g,
            sc.b,
            ((f32::from(sc.a) * sh.opacity).round().clamp(0.0, 255.0)) as u8,
        );
        paint.anti_alias = true;

        for edge in sh.local_edges() {
            let pa = sh.local_to_page(edge.a);
            let pb = sh.local_to_page(edge.b);
            let mut pb_path = PathBuilder::new();
            pb_path.move_to(pa.x as f32, pa.y as f32);
            pb_path.line_to(pb.x as f32, pb.y as f32);
            if let Some(path) = pb_path.finish() {
                let dash = if edge.dashed || sh.pattern == StrokePattern::Dashed {
                    StrokeDash::new(vec![6.0, 4.5], 0.0)
                } else if sh.pattern == StrokePattern::Dotted {
                    StrokeDash::new(vec![1.2, 4.5], 0.0)
                } else {
                    None
                };
                let stroke = SkiaStroke {
                    width: sh.stroke_width.max(1.0),
                    line_cap: LineCap::Round,
                    line_join: LineJoin::Round,
                    dash,
                    ..SkiaStroke::default()
                };
                pm.stroke_path(&path, &paint, &stroke, transform, None);
            }
        }
    }

    let mut scratch = StrokeOutlineBuilder::with_capacity(128);
    for stroke in page.strokes_in_order() {
        if blackboard {
            let mut s = stroke.clone();
            s.style.color = s.style.color.blackboard_mapped();
            paint_stroke(&mut pm, &s, transform, is_dark, &mut scratch);
        } else {
            paint_stroke(&mut pm, stroke, transform, is_dark, &mut scratch);
        }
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
    save_document_png_themed(doc, path, preview_scale, false)
}

/// Dual-export PNG saver: renders the visual preview in either Clean White (`blackboard = false`)
/// or Blackboard Dark (`blackboard = true`) while ALWAYS embedding the unmodified original vector
/// `swNK` chunk.
pub fn save_document_png_themed(
    doc: &Document,
    path: &Path,
    preview_scale: f64,
    blackboard: bool,
) -> Result<(), RenderError> {
    let first_page = doc
        .pages()
        .first()
        .ok_or_else(|| RenderError::Export("document has no pages".into()))?;
    let (width, height, rgba) = render_page_rgba_themed(first_page, preview_scale, blackboard)?;
    let png_bytes = encode_png_rgba(width, height, &rgba)?;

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

    // Atomic save via unique sibling temp file + fsync + bounded-retry rename.
    swiftnote_core::write_atomic_bytes(path, &out_bytes)
        .map_err(|e| RenderError::Export(format!("atomic PNG save failed: {e}")))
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

    #[test]
    fn png_export_composites_pasted_images_onto_page_preview() {
        let mut doc = Document::new("Image Preview");
        let p0_id = doc.pages()[0].id;
        let mut red_rgba = Vec::with_capacity(8 * 8 * 4);
        for _ in 0..(8 * 8) {
            red_rgba.extend_from_slice(&[240, 20, 20, 255]);
        }
        let png_bytes = encode_png_rgba(8, 8, &red_rgba).unwrap();
        {
            let page = doc.page_mut(p0_id).unwrap();
            page.background = Color::WHITE;
            let iid = page.alloc_image_id();
            page.insert_image(swiftnote_core::ImageEntity {
                id: iid,
                x: 20.0,
                y: 20.0,
                width: 40.0,
                height: 40.0,
                rotation_rad: 0.0,
                pixel_w: 8,
                pixel_h: 8,
                locked: false,
                crop_left: 0.0,
                crop_top: 0.0,
                crop_right: 1.0,
                crop_bottom: 1.0,
                png_bytes,
            });
        }
        let (w, _h, rgba) = render_page_rgba(&doc.pages()[0], 1.0).unwrap();
        let off = (35 * (w as usize) + 35) * 4;
        assert!(rgba[off] > 200 && rgba[off + 1] < 60 && rgba[off + 2] < 60);
    }
}
