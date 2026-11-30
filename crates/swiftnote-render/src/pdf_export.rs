//! Pure-Rust Vector PDF 1.4 Exporter with Dual-Theme Support (Clean White Print vs Blackboard Dark).
//!
//! Emits real infinitely-sharp vector ink paths, crisp vector paper rulings, and Flate-compressed
//! embedded images (including imported PDF background pages and pasted screenshots) with zero
//! external dependencies.

use std::fmt::Write as _;
use std::io::Write as _;
use std::path::Path;

use flate2::write::ZlibEncoder;
use flate2::Compression;
use lopdf::{dictionary, Document as LoPdfDoc, Object, ObjectId, Stream};
use swiftnote_core::{
    BrushKind, Color, Document, ImageEntity, Page, PagePoint, PaperTemplate, ShapeKind,
    StrokeOutlineBuilder, StrokePattern, TextAlign,
};

use crate::error::RenderError;
use crate::export::decode_png_rgba;
use crate::pdf_font::{EmbeddedTrueTypeFont, PdfFontRegistry};

const PX_TO_PT: f64 = 595.28 / 820.0;

struct PdfWriter {
    objects: Vec<Vec<u8>>,
}

impl PdfWriter {
    fn new() -> Self {
        Self {
            objects: Vec::with_capacity(64),
        }
    }

    /// Reserves an object ID (`1`-based) and returns it.
    fn alloc_id(&mut self) -> usize {
        self.objects.push(Vec::new());
        self.objects.len()
    }

    fn set_object(&mut self, id: usize, body: Vec<u8>) {
        if let Some(slot) = self.objects.get_mut(id.saturating_sub(1)) {
            *slot = body;
        }
    }

    fn push_object(&mut self, body: Vec<u8>) -> usize {
        let id = self.alloc_id();
        self.set_object(id, body);
        id
    }

    fn finish(self, catalog_id: usize) -> Vec<u8> {
        let mut out = Vec::with_capacity(64 * 1024);
        out.extend_from_slice(b"%PDF-1.4\n%\xE2\xE3\xCF\xD3\n");

        let mut offsets = Vec::with_capacity(self.objects.len() + 1);
        offsets.push(0_usize);
        for (i, body) in self.objects.iter().enumerate() {
            offsets.push(out.len());
            let id = i + 1;
            let _ = writeln!(out, "{id} 0 obj");
            out.extend_from_slice(body);
            if !body.ends_with(b"\n") {
                out.push(b'\n');
            }
            out.extend_from_slice(b"endobj\n");
        }

        let xref_pos = out.len();
        let count = self.objects.len() + 1;
        let _ = writeln!(out, "xref\n0 {count}");
        let _ = writeln!(out, "0000000000 65535 f ");
        for &off in offsets.iter().skip(1) {
            let _ = writeln!(out, "{off:010} 00000 n ");
        }
        let _ = write!(
            out,
            "trailer\n<< /Size {count} /Root {catalog_id} 0 R >>\nstartxref\n{xref_pos}\n%%EOF\n"
        );
        out
    }
}

fn zlib_compress(data: &[u8]) -> Result<Vec<u8>, RenderError> {
    let mut enc = ZlibEncoder::new(Vec::new(), Compression::default());
    enc.write_all(data)
        .map_err(|e| RenderError::Export(format!("pdf flate write failed: {e}")))?;
    enc.finish()
        .map_err(|e| RenderError::Export(format!("pdf flate finish failed: {e}")))
}

fn pdf_stream_obj(dict_entries: &str, raw_stream: &[u8]) -> Result<Vec<u8>, RenderError> {
    let compressed = zlib_compress(raw_stream)?;
    let mut buf = Vec::with_capacity(compressed.len() + dict_entries.len() + 64);
    let _ = write!(
        buf,
        "<< {dict_entries} /Filter /FlateDecode /Length {} >>\nstream\n",
        compressed.len()
    );
    buf.extend_from_slice(&compressed);
    buf.extend_from_slice(b"\nendstream");
    Ok(buf)
}

fn rgb_f(c: Color) -> (f64, f64, f64) {
    (
        f64::from(c.r) / 255.0,
        f64::from(c.g) / 255.0,
        f64::from(c.b) / 255.0,
    )
}

fn write_strokes_pdf_ops(
    ops: &mut String,
    page: &Page,
    scale_x: f64,
    scale_y: f64,
    h_pt: f64,
    blackboard: bool,
    outline_scratch: &mut StrokeOutlineBuilder,
) {
    let w_scale = (scale_x + scale_y) * 0.5;
    for pass_hl in [true, false] {
        for stroke in page.strokes_in_order() {
            let is_hl = matches!(
                stroke.style.kind,
                BrushKind::HighlighterRound | BrushKind::HighlighterSquare
            );
            if is_hl != pass_hl || stroke.points.is_empty() {
                continue;
            }
            let mapped = if blackboard {
                stroke.style.color.blackboard_mapped()
            } else {
                stroke.style.color
            };
            let (sr, sg, sb) = rgb_f(mapped);
            let gs = if is_hl {
                "/GS_HL"
            } else if stroke.style.kind == BrushKind::Pencil {
                "/GS_PN"
            } else {
                "/GS_OK"
            };

            if stroke.style.pattern != StrokePattern::Solid || is_hl || stroke.points.len() == 1 {
                let sw = (f64::from(stroke.style.width) * w_scale).max(0.5);
                let dash = match stroke.style.pattern {
                    StrokePattern::Solid => "[] 0 d",
                    StrokePattern::Dashed => "[6 4] 0 d",
                    StrokePattern::Dotted => "[0.5 4] 0 d",
                };
                let _ = writeln!(
                    ops,
                    "q {gs} gs 1 J 1 j {dash} {sw:.2} w {sr:.4} {sg:.4} {sb:.4} RG"
                );
                let p0 = stroke.points[0].pos;
                let _ = writeln!(ops, "{:.2} {:.2} m", p0.x * scale_x, h_pt - p0.y * scale_y);
                if stroke.points.len() == 1 {
                    let _ = writeln!(
                        ops,
                        "{:.2} {:.2} l S Q",
                        p0.x * scale_x + 0.1,
                        h_pt - p0.y * scale_y
                    );
                } else {
                    for pt in stroke.points.iter().skip(1) {
                        let _ = writeln!(
                            ops,
                            "{:.2} {:.2} l",
                            pt.pos.x * scale_x,
                            h_pt - pt.pos.y * scale_y
                        );
                    }
                    ops.push_str("S Q\n");
                }
            } else if outline_scratch.build_ribbon(&stroke.points, stroke.style)
                && !outline_scratch.left.is_empty()
            {
                let _ = writeln!(ops, "q {gs} gs {sr:.4} {sg:.4} {sb:.4} rg");
                let p0 = outline_scratch.left[0];
                let _ = writeln!(ops, "{:.2} {:.2} m", p0.x * scale_x, h_pt - p0.y * scale_y);
                for pt in outline_scratch.left.iter().skip(1) {
                    let _ = writeln!(ops, "{:.2} {:.2} l", pt.x * scale_x, h_pt - pt.y * scale_y);
                }
                for pt in &outline_scratch.end_arc {
                    let _ = writeln!(ops, "{:.2} {:.2} l", pt.x * scale_x, h_pt - pt.y * scale_y);
                }
                for pt in outline_scratch.right.iter().rev() {
                    let _ = writeln!(ops, "{:.2} {:.2} l", pt.x * scale_x, h_pt - pt.y * scale_y);
                }
                for pt in &outline_scratch.start_arc {
                    let _ = writeln!(ops, "{:.2} {:.2} l", pt.x * scale_x, h_pt - pt.y * scale_y);
                }
                ops.push_str("h f Q\n");
            }
        }
    }
}

fn write_shapes_pdf_ops(
    ops: &mut String,
    page: &Page,
    scale_x: f64,
    scale_y: f64,
    h_pt: f64,
    blackboard: bool,
) {
    let w_scale = (scale_x + scale_y) * 0.5;
    for sh in page.shapes() {
        let stroke_col = if blackboard {
            sh.stroke_color.blackboard_mapped()
        } else {
            sh.stroke_color
        };
        let fill_col = if blackboard && sh.fill_color.a > 2 {
            let m = sh.fill_color.blackboard_mapped();
            Color::rgba(m.r, m.g, m.b, sh.fill_color.a)
        } else {
            sh.fill_color
        };

        // 1. Optional interior fill for closed 2D shapes
        if fill_col.a > 2 && !sh.kind.is_open_line() && !sh.kind.is_3d() {
            let (fr, fg, fb) = rgb_f(fill_col);
            let gs = if fill_col.a < 180 { "/GS_HL" } else { "/GS_OK" };
            let _ = writeln!(ops, "q {gs} gs {fr:.4} {fg:.4} {fb:.4} rg");
            if sh.kind == ShapeKind::Ellipse {
                let cx = sh.width * 0.5;
                let cy = sh.height * 0.5;
                let rx = sh.width * 0.5;
                let ry = sh.height * 0.5;
                const STEPS: usize = 48;
                for i in 0..STEPS {
                    let ang = std::f64::consts::TAU * (i as f64) / (STEPS as f64);
                    let lp = PagePoint::new(cx + rx * ang.cos(), cy + ry * ang.sin());
                    let pp = sh.local_to_page(lp);
                    let op = if i == 0 { "m" } else { "l" };
                    let _ = writeln!(
                        ops,
                        "{:.2} {:.2} {op}",
                        pp.x * scale_x,
                        h_pt - pp.y * scale_y
                    );
                }
                ops.push_str("h f Q\n");
            } else {
                let edges = sh.local_edges();
                if let Some(first) = edges.first() {
                    let p0 = sh.local_to_page(first.a);
                    let _ = writeln!(ops, "{:.2} {:.2} m", p0.x * scale_x, h_pt - p0.y * scale_y);
                    for edge in &edges {
                        let pb = sh.local_to_page(edge.b);
                        let _ =
                            writeln!(ops, "{:.2} {:.2} l", pb.x * scale_x, h_pt - pb.y * scale_y);
                    }
                    ops.push_str("h f Q\n");
                } else {
                    ops.push_str("Q\n");
                }
            }
        }

        // 2. Vector edges (including dashed 3D hidden edges for Cube3D / Pyramid3D)
        let edges = sh.local_edges();
        if edges.is_empty() {
            continue;
        }
        let (sr, sg, sb) = rgb_f(stroke_col);
        let sw = (f64::from(sh.stroke_width) * w_scale).max(0.5);
        let gs = if sh.opacity < 0.75 {
            "/GS_HL"
        } else {
            "/GS_OK"
        };
        let _ = writeln!(
            ops,
            "q {gs} gs 1 J 1 j {sw:.2} w {sr:.4} {sg:.4} {sb:.4} RG"
        );
        let mut cur_dash: u8 = 255;
        for edge in edges {
            let dash_kind: u8 = if edge.dashed || sh.pattern == StrokePattern::Dashed {
                1
            } else if sh.pattern == StrokePattern::Dotted {
                2
            } else {
                0
            };
            if dash_kind != cur_dash {
                let dash_str = match dash_kind {
                    1 => "[4 3] 0 d",
                    2 => "[0.5 3.5] 0 d",
                    _ => "[] 0 d",
                };
                let _ = writeln!(ops, "{dash_str}");
                cur_dash = dash_kind;
            }
            let pa = sh.local_to_page(edge.a);
            let pb = sh.local_to_page(edge.b);
            let _ = writeln!(
                ops,
                "{:.2} {:.2} m {:.2} {:.2} l S",
                pa.x * scale_x,
                h_pt - pa.y * scale_y,
                pb.x * scale_x,
                h_pt - pb.y * scale_y
            );
        }
        ops.push_str("Q\n");
    }
}

fn wrap_pdf_lines(
    text: &str,
    bullet_list: bool,
    box_w_pt: f64,
    font_pt: f64,
    bold: bool,
    fonts: &PdfFontRegistry,
) -> Vec<String> {
    let bullet_prefix = if fonts.has_truetype(bold) {
        "• "
    } else {
        "- "
    };
    let max_w = (box_w_pt - 4.0).max(font_pt * 2.0);
    let mut lines = Vec::new();
    for raw in text.split('\n') {
        let mut line_src = String::new();
        if bullet_list && !raw.trim().is_empty() {
            line_src.push_str(bullet_prefix);
        }
        line_src.push_str(raw);
        if fonts.measure_width_pt(bold, &line_src, font_pt) <= max_w {
            lines.push(line_src);
            continue;
        }
        let mut current = String::new();
        for word in line_src.split_whitespace() {
            if current.is_empty() {
                current.push_str(word);
            } else {
                let candidate = format!("{current} {word}");
                if fonts.measure_width_pt(bold, &candidate, font_pt) <= max_w {
                    current = candidate;
                } else {
                    lines.push(current);
                    current = word.to_string();
                }
            }
        }
        if !current.is_empty() {
            lines.push(current);
        }
    }
    lines
}

fn write_texts_pdf_ops(
    ops: &mut String,
    page: &Page,
    scale_x: f64,
    scale_y: f64,
    h_pt: f64,
    blackboard: bool,
    fonts: &mut PdfFontRegistry,
) {
    let w_scale = (scale_x + scale_y) * 0.5;
    for txt in page.texts() {
        if txt.text.trim().is_empty() {
            continue;
        }
        let col = if blackboard {
            txt.color.blackboard_mapped()
        } else {
            txt.color
        };
        let (tr, tg, tb) = rgb_f(col);
        let use_tt = fonts.has_truetype(txt.bold);
        let font_name = if use_tt {
            if txt.bold {
                "/F_SN_BOLD"
            } else {
                "/F_SN_REG"
            }
        } else {
            match (txt.bold, txt.italic) {
                (true, true) => "/F_SN_BI",
                (true, false) => "/F_SN_BOLD",
                (false, true) => "/F_SN_ITAL",
                (false, false) => "/F_SN_REG",
            }
        };
        let font_pt = (f64::from(txt.font_size) * w_scale).clamp(6.0, 144.0);
        let line_h = font_pt * 1.32;
        let box_w_pt = (txt.width * scale_x).max(20.0);
        let box_h_pt = (txt.height * scale_y).max(line_h);
        let rendered_math = swiftnote_core::render_latex_inline(&txt.text);
        let lines = wrap_pdf_lines(
            &rendered_math,
            txt.bullet_list,
            box_w_pt,
            font_pt,
            txt.bold,
            fonts,
        );

        let c = txt.center();
        let cx_pt = c.x * scale_x;
        let cy_pt = h_pt - c.y * scale_y;

        let _ = writeln!(
            ops,
            "q /GS_OK gs {tr:.4} {tg:.4} {tb:.4} rg {tr:.4} {tg:.4} {tb:.4} RG"
        );
        if txt.rotation_rad.abs() > 1e-4 {
            let ang = -txt.rotation_rad;
            let ca = ang.cos();
            let sa = ang.sin();
            let _ = writeln!(
                ops,
                "1 0 0 1 {cx_pt:.2} {cy_pt:.2} cm {ca:.5} {sa:.5} {:.5} {ca:.5} 0 0 cm 1 0 0 1 {:.2} {:.2} cm",
                -sa,
                -box_w_pt * 0.5,
                -box_h_pt * 0.5
            );
        } else {
            let bx = txt.x * scale_x;
            let by = h_pt - (txt.y + txt.height) * scale_y;
            let _ = writeln!(ops, "1 0 0 1 {bx:.2} {by:.2} cm");
        }

        let skew = if use_tt && txt.italic { 0.2126 } else { 0.0 };
        let mut cursor_y = box_h_pt - font_pt * 0.92;
        for line in &lines {
            let run = fonts.encode_run(txt.bold, line, font_pt);
            let lx = match txt.align {
                TextAlign::Left => 2.0,
                TextAlign::Center => ((box_w_pt - run.width_pt) * 0.5).max(2.0),
                TextAlign::Right => (box_w_pt - run.width_pt - 2.0).max(2.0),
            };
            if skew > 0.0 {
                let _ = writeln!(
                    ops,
                    "BT {font_name} {font_pt:.2} Tf 1 0 {skew:.4} 1 {lx:.2} {cursor_y:.2} Tm {} Tj ET",
                    run.pdf_literal
                );
            } else {
                let _ = writeln!(
                    ops,
                    "BT {font_name} {font_pt:.2} Tf 1 0 0 1 {lx:.2} {cursor_y:.2} Tm {} Tj ET",
                    run.pdf_literal
                );
            }
            if txt.underline && run.width_pt > 1.0 {
                let uy = cursor_y - font_pt * 0.14;
                let uw = run.width_pt.min(box_w_pt - lx);
                let _ = writeln!(
                    ops,
                    "{:.2} w {lx:.2} {uy:.2} m {:.2} {uy:.2} l S",
                    (font_pt * 0.07).max(0.6),
                    lx + uw
                );
            }
            cursor_y -= line_h;
        }
        ops.push_str("Q\n");
    }
}

fn emit_truetype_into_pdf_writer(
    pdf: &mut PdfWriter,
    font: &EmbeddedTrueTypeFont,
    type0_id: usize,
) -> Result<(), RenderError> {
    let compressed_ttf = font.compress_ttf()?;
    let mut ff_obj = Vec::with_capacity(compressed_ttf.len() + 96);
    let ff_hdr = format!(
        "<< /Length {} /Length1 {} /Filter /FlateDecode >>\nstream\n",
        compressed_ttf.len(),
        font.ttf_bytes.len()
    );
    ff_obj.extend_from_slice(ff_hdr.as_bytes());
    ff_obj.extend_from_slice(&compressed_ttf);
    ff_obj.extend_from_slice(b"\nendstream");
    let font_file_id = pdf.push_object(ff_obj);

    let desc_dict = format!(
        "<< /Type /FontDescriptor /FontName /{} /Flags 32 /FontBBox [{} {} {} {}] /ItalicAngle {} /Ascent {} /Descent {} /CapHeight {} /StemV {} /FontFile2 {font_file_id} 0 R >>",
        font.postscript_name,
        font.bbox[0],
        font.bbox[1],
        font.bbox[2],
        font.bbox[3],
        font.italic_angle,
        font.ascender,
        font.descender,
        font.cap_height,
        font.stem_v
    );
    let desc_id = pdf.push_object(desc_dict.into_bytes());

    let widths = font.build_widths_pdf_str();
    let cid_dict = format!(
        "<< /Type /Font /Subtype /CIDFontType2 /BaseFont /{} /CIDSystemInfo << /Registry (Adobe) /Ordering (Identity) /Supplement 0 >> /FontDescriptor {desc_id} 0 R /DW 500 /W {widths} /CIDToGIDMap /Identity >>",
        font.postscript_name
    );
    let cid_id = pdf.push_object(cid_dict.into_bytes());

    let cmap_id = pdf.push_object(pdf_stream_obj("", &font.build_tounicode_cmap())?);
    let type0_dict = format!(
        "<< /Type /Font /Subtype /Type0 /BaseFont /{} /Encoding /Identity-H /DescendantFonts [{cid_id} 0 R] /ToUnicode {cmap_id} 0 R >>",
        font.postscript_name
    );
    pdf.set_object(type0_id, type0_dict.into_bytes());
    Ok(())
}

struct CroppedImagePlanes {
    width: u32,
    height: u32,
    rgb: Vec<u8>,
    alpha: Vec<u8>,
    has_alpha: bool,
}

/// Crops decoded RGBA pixels according to `ImageEntity`'s normalized `[0..1]` crop bounds and
/// splits them into PDF RGB + optional Alpha SMask buffers.
fn extract_cropped_rgb_alpha(
    iw: u32,
    ih: u32,
    rgba: &[u8],
    img: &ImageEntity,
) -> Option<CroppedImagePlanes> {
    let pixel_count = (iw as usize).checked_mul(ih as usize)?;
    if pixel_count == 0 || rgba.len() < pixel_count * 4 {
        return None;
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
    let out_px = (cw as usize).checked_mul(ch as usize)?;
    let mut rgb = Vec::with_capacity(out_px * 3);
    let mut alpha = Vec::with_capacity(out_px);
    let mut any_trans = false;
    for py in y0..y1 {
        let row_start = (py as usize) * (iw as usize);
        for px in x0..x1 {
            let off = (row_start + px as usize) * 4;
            rgb.push(rgba[off]);
            rgb.push(rgba[off + 1]);
            rgb.push(rgba[off + 2]);
            let a = rgba[off + 3];
            alpha.push(a);
            if a < 255 {
                any_trans = true;
            }
        }
    }
    Some(CroppedImagePlanes {
        width: cw,
        height: ch,
        rgb,
        alpha,
        has_alpha: any_trans,
    })
}

fn resolve_inherited_page_attr<'a>(
    pdf: &'a LoPdfDoc,
    start_id: ObjectId,
    key: &[u8],
) -> Option<&'a Object> {
    let mut cur = start_id;
    for _ in 0..16 {
        let dict = pdf.get_dictionary(cur).ok()?;
        if let Ok(obj) = dict.get(key) {
            return Some(obj);
        }
        cur = dict.get(b"Parent").ok()?.as_reference().ok()?;
    }
    None
}

fn parse_pdf_box_obj(pdf: &LoPdfDoc, obj: &Object) -> Option<(f64, f64, f64, f64)> {
    let arr = match obj {
        Object::Array(a) => a,
        Object::Reference(r) => match pdf.get_object(*r).ok()? {
            Object::Array(a) => a,
            _ => return None,
        },
        _ => return None,
    };
    if arr.len() < 4 {
        return None;
    }
    let to_f = |o: &Object| -> f64 {
        match o {
            Object::Real(v) => f64::from(*v),
            Object::Integer(v) => *v as f64,
            _ => 0.0,
        }
    };
    let x0 = to_f(&arr[0]);
    let y0 = to_f(&arr[1]);
    let x1 = to_f(&arr[2]);
    let y1 = to_f(&arr[3]);
    let min_x = x0.min(x1);
    let min_y = y0.min(y1);
    let max_x = x0.max(x1);
    let max_y = y0.max(y1);
    if (max_x - min_x) > 10.0 && (max_y - min_y) > 10.0 {
        Some((min_x, min_y, max_x, max_y))
    } else {
        None
    }
}

/// Resolves effective page box (`/CropBox` falling back to inherited `/MediaBox`) and inherited
/// `/Rotate` (normalized to `0 | 90 | 180 | 270` degrees clockwise).
fn read_pdf_page_box_and_rotate(pdf: &LoPdfDoc, page_id: ObjectId) -> ((f64, f64, f64, f64), i32) {
    let fallback = (0.0, 0.0, 595.28, 841.89);
    let rect = resolve_inherited_page_attr(pdf, page_id, b"CropBox")
        .and_then(|o| parse_pdf_box_obj(pdf, o))
        .or_else(|| {
            resolve_inherited_page_attr(pdf, page_id, b"MediaBox")
                .and_then(|o| parse_pdf_box_obj(pdf, o))
        })
        .unwrap_or(fallback);

    let rot = resolve_inherited_page_attr(pdf, page_id, b"Rotate")
        .and_then(|o| match o {
            Object::Integer(v) => Some(*v as i32),
            Object::Reference(r) => pdf
                .get_object(*r)
                .ok()
                .and_then(|v| v.as_i64().ok())
                .map(|v| v as i32),
            _ => None,
        })
        .map_or(0, |r| r.rem_euclid(360));
    let norm_rot = match rot {
        90 | 180 | 270 => rot,
        _ => 0,
    };
    (rect, norm_rot)
}

fn write_paper_bg_and_template_ops(
    ops: &mut String,
    page: &Page,
    w_pt: f64,
    h_pt: f64,
    blackboard: bool,
) {
    let bg = if blackboard {
        Color::rgb(0x16, 0x18, 0x1D)
    } else {
        page.background
    };
    let (br, bgc, bb) = rgb_f(bg);
    let _ = writeln!(
        ops,
        "q {br:.4} {bgc:.4} {bb:.4} rg 0 0 {w_pt:.2} {h_pt:.2} re f Q"
    );

    let is_dark = blackboard
        || (f64::from(bg.r) * 0.3 + f64::from(bg.g) * 0.59 + f64::from(bg.b) * 0.11 < 110.0);
    let line_c = if is_dark {
        Color::rgb(0x2A, 0x2F, 0x3A)
    } else {
        Color::rgb(0xDC, 0xE2, 0xEB)
    };
    let (lr, lg, lb) = rgb_f(line_c);
    match page.template {
        PaperTemplate::Blank => {}
        PaperTemplate::Ruled { spacing_px } => {
            let step = (spacing_px * PX_TO_PT).max(10.0);
            let _ = writeln!(ops, "q {lr:.4} {lg:.4} {lb:.4} RG 0.6 w");
            let mut y = step;
            while y < h_pt {
                let py = h_pt - y;
                let _ = writeln!(ops, "0 {py:.2} m {w_pt:.2} {py:.2} l S");
                y += step;
            }
            ops.push_str("Q\n");
        }
        PaperTemplate::MathGrid { spacing_px } => {
            let step = (spacing_px * PX_TO_PT).max(10.0);
            let _ = writeln!(ops, "q {lr:.4} {lg:.4} {lb:.4} RG 0.55 w");
            let mut x = step;
            while x < w_pt {
                let _ = writeln!(ops, "{x:.2} 0 m {x:.2} {h_pt:.2} l S");
                x += step;
            }
            let mut y = step;
            while y < h_pt {
                let py = h_pt - y;
                let _ = writeln!(ops, "0 {py:.2} m {w_pt:.2} {py:.2} l S");
                y += step;
            }
            ops.push_str("Q\n");
        }
        PaperTemplate::Dotted { spacing_px } => {
            let step = (spacing_px * PX_TO_PT).max(10.0);
            let _ = writeln!(ops, "q {lr:.4} {lg:.4} {lb:.4} rg");
            let mut y = step;
            while y < h_pt {
                let py = h_pt - y;
                let mut x = step;
                while x < w_pt {
                    let _ = writeln!(ops, "{:.2} {:.2} 1.4 1.4 re f", x - 0.7, py - 0.7);
                    x += step;
                }
                y += step;
            }
            ops.push_str("Q\n");
        }
        PaperTemplate::Cornell { spacing_px } => {
            let step = (spacing_px * PX_TO_PT).max(10.0);
            let cue_x = w_pt * 0.28;
            let head_y = h_pt - h_pt * 0.11;
            let foot_y = h_pt * 0.16;
            let _ = writeln!(ops, "q {lr:.4} {lg:.4} {lb:.4} RG 0.6 w");
            let mut y = h_pt * 0.11 + step;
            while y < h_pt * 0.84 {
                let py = h_pt - y;
                let _ = writeln!(ops, "{cue_x:.2} {py:.2} m {w_pt:.2} {py:.2} l S");
                y += step;
            }
            ops.push_str("Q\n");
            let _ = writeln!(
                ops,
                "q 0.85 0.35 0.38 RG 1.0 w {cue_x:.2} {foot_y:.2} m {cue_x:.2} {head_y:.2} l S 0 {head_y:.2} m {w_pt:.2} {head_y:.2} l S 0 {foot_y:.2} m {w_pt:.2} {foot_y:.2} l S Q"
            );
        }
        PaperTemplate::Isometric { spacing_px } => {
            let step = (spacing_px * PX_TO_PT).max(10.0);
            let cos30 = 0.866_025_403_784_438_6_f64;
            let tan30 = 0.577_350_269_189_625_7_f64;
            let dx = step * cos30;
            let dy_span = w_pt * tan30;
            let _ = writeln!(
                ops,
                "q 0 0 {w_pt:.2} {h_pt:.2} re W n {lr:.4} {lg:.4} {lb:.4} RG 0.5 w"
            );
            let mut x = dx;
            while x < w_pt {
                let _ = writeln!(ops, "{x:.2} 0 m {x:.2} {h_pt:.2} l S");
                x += dx;
            }
            let mut y0 = -dy_span;
            while y0 <= h_pt + dy_span {
                let py0 = h_pt - y0;
                let py_down = h_pt - (y0 + dy_span);
                let py_up = h_pt - (y0 - dy_span);
                let _ = writeln!(ops, "0 {py0:.2} m {w_pt:.2} {py_down:.2} l S");
                let _ = writeln!(ops, "0 {py0:.2} m {w_pt:.2} {py_up:.2} l S");
                y0 += step;
            }
            ops.push_str("Q\n");
        }
        PaperTemplate::MusicStaves { spacing_px } => {
            let step = (spacing_px * PX_TO_PT).max(10.0);
            let line_gap = (step * 0.30).clamp(4.0, 11.0);
            let staff_h = line_gap * 4.0;
            let staff_stride = staff_h + (step * 1.65).max(28.0);
            let margin_x = (w_pt * 0.065).clamp(18.0, 52.0);
            let _ = writeln!(ops, "q {lr:.4} {lg:.4} {lb:.4} RG 0.6 w");
            let mut top_y = (step * 1.8).max(36.0);
            while top_y + staff_h <= h_pt - 20.0 {
                for k in 0..5 {
                    let py = h_pt - (top_y + f64::from(k) * line_gap);
                    let _ = writeln!(
                        ops,
                        "{margin_x:.2} {py:.2} m {:.2} {py:.2} l S",
                        w_pt - margin_x
                    );
                }
                top_y += staff_stride;
            }
            ops.push_str("Q\n");
        }
    }
}

fn write_image_draw_op(
    ops: &mut String,
    img: &ImageEntity,
    xname: &str,
    scale_x: f64,
    scale_y: f64,
    h_pt: f64,
) {
    let dx = img.x * scale_x;
    let dw = img.width * scale_x;
    let dh = img.height * scale_y;
    let dy = h_pt - (img.y + img.height) * scale_y;
    if img.rotation_rad.abs() > 1e-4 {
        let cx = dx + dw * 0.5;
        let cy = dy + dh * 0.5;
        let ang = -img.rotation_rad;
        let ca = ang.cos();
        let sa = ang.sin();
        let _ = writeln!(
            ops,
            "q 1 0 0 1 {cx:.2} {cy:.2} cm {ca:.5} {sa:.5} {:.5} {ca:.5} 0 0 cm {dw:.2} 0 0 {dh:.2} {:.2} {:.2} cm /{xname} Do Q",
            -sa,
            -dw * 0.5,
            -dh * 0.5
        );
    } else {
        let _ = writeln!(
            ops,
            "q {dw:.2} 0 0 {dh:.2} {dx:.2} {dy:.2} cm /{xname} Do Q"
        );
    }
}

fn add_lopdf_images(
    orig: &mut LoPdfDoc,
    ops: &mut String,
    page: &Page,
    scale_x: f64,
    scale_y: f64,
    h_pt: f64,
) -> Result<Vec<(String, ObjectId)>, RenderError> {
    let mut xobjs = Vec::new();
    for (idx, img) in page.images().iter().enumerate() {
        let Ok((iw, ih, rgba)) = decode_png_rgba(&img.png_bytes) else {
            continue;
        };
        let Some(planes) = extract_cropped_rgb_alpha(iw, ih, &rgba, img) else {
            continue;
        };
        let mut img_dict = dictionary! {
            "Type" => "XObject",
            "Subtype" => "Image",
            "Width" => planes.width as i64,
            "Height" => planes.height as i64,
            "ColorSpace" => "DeviceRGB",
            "BitsPerComponent" => 8,
            "Filter" => "FlateDecode",
        };
        if planes.has_alpha {
            let smask_compressed = zlib_compress(&planes.alpha)?;
            let smask_id = orig.add_object(Stream::new(
                dictionary! {
                    "Type" => "XObject",
                    "Subtype" => "Image",
                    "Width" => planes.width as i64,
                    "Height" => planes.height as i64,
                    "ColorSpace" => "DeviceGray",
                    "BitsPerComponent" => 8,
                    "Filter" => "FlateDecode",
                },
                smask_compressed,
            ));
            img_dict.set("SMask", Object::Reference(smask_id));
        }
        let rgb_compressed = zlib_compress(&planes.rgb)?;
        let img_id = orig.add_object(Stream::new(img_dict, rgb_compressed));
        let xname = format!("ImSn{idx}");
        write_image_draw_op(ops, img, &xname, scale_x, scale_y, h_pt);
        xobjs.push((xname, img_id));
    }
    Ok(xobjs)
}

fn find_lopdf_root_pages_id(orig: &LoPdfDoc) -> Option<ObjectId> {
    let root_id = orig.trailer.get(b"Root").ok()?.as_reference().ok()?;
    let catalog = orig.get_dictionary(root_id).ok()?;
    catalog.get(b"Pages").ok()?.as_reference().ok()
}

/// Applies the exact same Smart Dark PDF inversion (obsidian paper `#16181D`, crisp chalk `#ECEFF4`,
/// and 180-degree hue rotation preserving chart colors) as the Direct2D GPU shader.
fn apply_smart_dark_pdf_rgb(rgb: &mut [u8]) {
    for px in rgb.as_chunks_mut::<3>().0 {
        let r = f32::from(px[0]) / 255.0;
        let g = f32::from(px[1]) / 255.0;
        let b = f32::from(px[2]) / 255.0;
        // Step 1: Soft luminance inversion
        let ir = (0.925 - 0.839 * r).clamp(0.0, 1.0);
        let ig = (0.937 - 0.843 * g).clamp(0.0, 1.0);
        let ib = (0.957 - 0.843 * b).clamp(0.0, 1.0);
        // Step 2: 180-degree hue rotation matrix
        let hr = (-0.574 * ir + 1.430 * ig + 0.144 * ib).clamp(0.0, 1.0);
        let hg = (0.426 * ir + 0.430 * ig + 0.144 * ib).clamp(0.0, 1.0);
        let hb = (0.426 * ir + 1.430 * ig - 0.856 * ib).clamp(0.0, 1.0);
        px[0] = (hr * 255.0).round() as u8;
        px[1] = (hg * 255.0).round() as u8;
        px[2] = (hb * 255.0).round() as u8;
    }
}

/// Optional platform callback that rasterizes a single embedded PDF page into straight RGBA8
/// `(width, height, rgba_bytes)` for Blackboard PDF or non-overlay fallback export.
pub type PdfBgRasterizer<'a> = &'a dyn Fn(&str, &[u8], u32, u32) -> Option<(u32, u32, Vec<u8>)>;

/// Lossless Vector-Overlay PDF Exporter:
/// Loads the verbatim embedded PDF from `doc.pdf_assets` via `lopdf`, reconstructs `/Pages /Kids`
/// in exact `doc.pages()` order (supporting reordered, deleted, duplicated, and inserted blank
/// pages!), preserves pasted `ImageEntity` overlays, and respects inherited `/MediaBox`, `/CropBox`,
/// and `/Rotate` while keeping 100% of original PDF text searchable & vector-sharp!
fn try_export_lossless_pdf_overlay(doc: &Document, path: &Path) -> Result<bool, RenderError> {
    let first_sha = match doc
        .pages()
        .iter()
        .find_map(|p| p.pdf_bg.as_ref().map(|r| r.asset_sha256.clone()))
    {
        Some(sha) => sha,
        None => return Ok(false),
    };
    let Some(asset) = doc.pdf_asset(&first_sha) else {
        return Ok(false);
    };
    // Support single-PDF documents WITH arbitrary blank note pages mixed in (only reject multi-PDF mix)
    let all_compatible = doc.pages().iter().all(|p| {
        p.pdf_bg
            .as_ref()
            .is_none_or(|r| r.asset_sha256 == first_sha)
    });
    if !all_compatible {
        return Ok(false);
    }

    let Ok(mut orig) = LoPdfDoc::load_mem(&asset.bytes) else {
        return Ok(false);
    };
    if orig.is_encrypted() {
        return Ok(false);
    }
    let Some(root_pages_id) = find_lopdf_root_pages_id(&orig) else {
        return Ok(false);
    };

    let gs_ok = orig.add_object(dictionary! {
        "Type" => "ExtGState",
        "ca" => 1.0_f32,
        "CA" => 1.0_f32,
    });
    let gs_pn = orig.add_object(dictionary! {
        "Type" => "ExtGState",
        "ca" => 0.82_f32,
        "CA" => 0.82_f32,
    });
    let gs_hl = orig.add_object(dictionary! {
        "Type" => "ExtGState",
        "ca" => 0.46_f32,
        "CA" => 0.46_f32,
    });
    let f_reg = orig.add_object(dictionary! {
        "Type" => "Font",
        "Subtype" => "Type1",
        "BaseFont" => "Helvetica",
        "Encoding" => "WinAnsiEncoding",
    });
    let f_bold = orig.add_object(dictionary! {
        "Type" => "Font",
        "Subtype" => "Type1",
        "BaseFont" => "Helvetica-Bold",
        "Encoding" => "WinAnsiEncoding",
    });
    let f_ital = orig.add_object(dictionary! {
        "Type" => "Font",
        "Subtype" => "Type1",
        "BaseFont" => "Helvetica-Oblique",
        "Encoding" => "WinAnsiEncoding",
    });
    let f_bi = orig.add_object(dictionary! {
        "Type" => "Font",
        "Subtype" => "Type1",
        "BaseFont" => "Helvetica-BoldOblique",
        "Encoding" => "WinAnsiEncoding",
    });

    let mut fonts = PdfFontRegistry::load_for_document(doc);
    let orig_pages = orig.get_pages();
    let mut used_page_ids = std::collections::HashSet::<ObjectId>::new();
    let mut new_kids: Vec<Object> = Vec::with_capacity(doc.pages().len());
    let mut outline_scratch = StrokeOutlineBuilder::with_capacity(256);

    for page in doc.pages() {
        if let Some(ref pref) = page.pdf_bg {
            let pdf_page_num = pref.page_index + 1;
            let Some(&src_page_id) = orig_pages.get(&pdf_page_num) else {
                return Ok(false);
            };

            let ((x0, y0, x1, y1), rot) = read_pdf_page_box_and_rotate(&orig, src_page_id);
            let raw_w = (x1 - x0).abs();
            let raw_h = (y1 - y0).abs();
            let (disp_w, disp_h) = if rot == 90 || rot == 270 {
                (raw_h, raw_w)
            } else {
                (raw_w, raw_h)
            };

            // If this source PDF page is duplicated in the document, clone its /Page dict into a
            // fresh ObjectId so each copy carries independent annotations & `/Resources`!
            let target_page_id = if used_page_ids.insert(src_page_id) {
                src_page_id
            } else {
                let mut cloned_dict = orig
                    .get_dictionary(src_page_id)
                    .cloned()
                    .unwrap_or_default();
                // Materialize inherited MediaBox/CropBox/Rotate/Resources before reparenting
                if cloned_dict.get(b"MediaBox").is_err() {
                    if let Some(mb) =
                        resolve_inherited_page_attr(&orig, src_page_id, b"MediaBox").cloned()
                    {
                        cloned_dict.set("MediaBox", mb);
                    }
                }
                if cloned_dict.get(b"Resources").is_err() {
                    if let Some(rs) =
                        resolve_inherited_page_attr(&orig, src_page_id, b"Resources").cloned()
                    {
                        cloned_dict.set("Resources", rs);
                    }
                }
                if rot != 0 && cloned_dict.get(b"Rotate").is_err() {
                    cloned_dict.set("Rotate", Object::Integer(i64::from(rot)));
                }
                orig.add_object(Object::Dictionary(cloned_dict))
            };

            // Ensure inherited attributes survive reparenting directly under `root_pages_id`
            let inherited_mb = if orig
                .get_dictionary(target_page_id)
                .ok()
                .and_then(|d| d.get(b"MediaBox").ok())
                .is_none()
            {
                resolve_inherited_page_attr(&orig, src_page_id, b"MediaBox").cloned()
            } else {
                None
            };
            let inherited_res = if orig
                .get_dictionary(target_page_id)
                .ok()
                .and_then(|d| d.get(b"Resources").ok())
                .is_none()
            {
                resolve_inherited_page_attr(&orig, src_page_id, b"Resources").cloned()
            } else {
                None
            };
            let inherited_rot = if rot != 0
                && orig
                    .get_dictionary(target_page_id)
                    .ok()
                    .and_then(|d| d.get(b"Rotate").ok())
                    .is_none()
            {
                Some(Object::Integer(i64::from(rot)))
            } else {
                None
            };
            if let Ok(pd) = orig.get_dictionary_mut(target_page_id) {
                if let Some(mb) = inherited_mb {
                    pd.set("MediaBox", mb);
                }
                if let Some(rs) = inherited_res {
                    pd.set("Resources", rs);
                }
                if let Some(rt) = inherited_rot {
                    pd.set("Rotate", rt);
                }
                pd.set("Parent", Object::Reference(root_pages_id));
            }

            let has_overlay = page.stroke_count() > 0
                || !page.images().is_empty()
                || !page.shapes().is_empty()
                || !page.texts().is_empty();
            if has_overlay {
                let sx = disp_w / page.size.width.max(1.0);
                let sy = disp_h / page.size.height.max(1.0);

                let mut ops = String::with_capacity(4096);
                let cm = match rot {
                    90 => format!("0 1 -1 0 {x1:.2} {y0:.2} cm"),
                    180 => format!("-1 0 0 -1 {x1:.2} {y1:.2} cm"),
                    270 => format!("0 -1 1 0 {x0:.2} {y1:.2} cm"),
                    _ => format!("1 0 0 1 {x0:.2} {y0:.2} cm"),
                };
                let _ = writeln!(ops, "Q\nq {cm}");
                let xobjs = add_lopdf_images(&mut orig, &mut ops, page, sx, sy, disp_h)?;
                write_shapes_pdf_ops(&mut ops, page, sx, sy, disp_h, false);
                write_strokes_pdf_ops(&mut ops, page, sx, sy, disp_h, false, &mut outline_scratch);
                write_texts_pdf_ops(&mut ops, page, sx, sy, disp_h, false, &mut fonts);
                ops.push_str("Q\n");

                let prefix_id = orig.add_object(Stream::new(dictionary! {}, b"q\n".to_vec()));
                let mut ink_stream = Stream::new(dictionary! {}, ops.into_bytes());
                let _ = ink_stream.compress();
                let suffix_id = orig.add_object(ink_stream);

                let res_ref_id = orig
                    .get_dictionary(target_page_id)
                    .ok()
                    .and_then(|d| d.get(b"Resources").ok())
                    .and_then(|o| o.as_reference().ok());

                let mut res_dict = if let Some(rid) = res_ref_id {
                    orig.get_dictionary(rid).cloned().unwrap_or_default()
                } else {
                    orig.get_dictionary(target_page_id)
                        .ok()
                        .and_then(|d| d.get(b"Resources").ok())
                        .and_then(|o| o.as_dict().ok())
                        .cloned()
                        .unwrap_or_default()
                };

                let ext_ref_id = res_dict
                    .get(b"ExtGState")
                    .ok()
                    .and_then(|o| o.as_reference().ok());
                let mut ext_dict = if let Some(eid) = ext_ref_id {
                    orig.get_dictionary(eid).cloned().unwrap_or_default()
                } else {
                    res_dict
                        .get(b"ExtGState")
                        .ok()
                        .and_then(|o| o.as_dict().ok())
                        .cloned()
                        .unwrap_or_default()
                };
                ext_dict.set("GS_OK", Object::Reference(gs_ok));
                ext_dict.set("GS_PN", Object::Reference(gs_pn));
                ext_dict.set("GS_HL", Object::Reference(gs_hl));
                res_dict.set("ExtGState", Object::Dictionary(ext_dict));

                if !xobjs.is_empty() {
                    let xobj_ref_id = res_dict
                        .get(b"XObject")
                        .ok()
                        .and_then(|o| o.as_reference().ok());
                    let mut xobj_dict = if let Some(xid) = xobj_ref_id {
                        orig.get_dictionary(xid).cloned().unwrap_or_default()
                    } else {
                        res_dict
                            .get(b"XObject")
                            .ok()
                            .and_then(|o| o.as_dict().ok())
                            .cloned()
                            .unwrap_or_default()
                    };
                    for (name, id) in xobjs {
                        xobj_dict.set(name, Object::Reference(id));
                    }
                    res_dict.set("XObject", Object::Dictionary(xobj_dict));
                }

                if !page.texts().is_empty() {
                    let font_ref_id = res_dict
                        .get(b"Font")
                        .ok()
                        .and_then(|o| o.as_reference().ok());
                    let mut font_dict = if let Some(fid) = font_ref_id {
                        orig.get_dictionary(fid).cloned().unwrap_or_default()
                    } else {
                        res_dict
                            .get(b"Font")
                            .ok()
                            .and_then(|o| o.as_dict().ok())
                            .cloned()
                            .unwrap_or_default()
                    };
                    font_dict.set("F_SN_REG", Object::Reference(f_reg));
                    font_dict.set("F_SN_BOLD", Object::Reference(f_bold));
                    font_dict.set("F_SN_ITAL", Object::Reference(f_ital));
                    font_dict.set("F_SN_BI", Object::Reference(f_bi));
                    res_dict.set("Font", Object::Dictionary(font_dict));
                }

                let existing_contents = orig
                    .get_dictionary(target_page_id)
                    .ok()
                    .and_then(|d| d.get(b"Contents").ok())
                    .cloned();
                let new_contents = match existing_contents {
                    Some(Object::Array(mut arr)) => {
                        arr.insert(0, Object::Reference(prefix_id));
                        arr.push(Object::Reference(suffix_id));
                        Object::Array(arr)
                    }
                    Some(Object::Reference(r)) => Object::Array(vec![
                        Object::Reference(prefix_id),
                        Object::Reference(r),
                        Object::Reference(suffix_id),
                    ]),
                    _ => Object::Array(vec![
                        Object::Reference(prefix_id),
                        Object::Reference(suffix_id),
                    ]),
                };

                if let Ok(page_dict) = orig.get_dictionary_mut(target_page_id) {
                    page_dict.set("Resources", Object::Dictionary(res_dict));
                    page_dict.set("Contents", new_contents);
                }
            }

            new_kids.push(Object::Reference(target_page_id));
        } else {
            // Inserted non-PDF note page inside a PDF document: emit a full vector page inside `orig`!
            let w_pt = page.size.width * PX_TO_PT;
            let h_pt = page.size.height * PX_TO_PT;
            let mut ops = String::with_capacity(4096);
            write_paper_bg_and_template_ops(&mut ops, page, w_pt, h_pt, false);
            let xobjs = add_lopdf_images(&mut orig, &mut ops, page, PX_TO_PT, PX_TO_PT, h_pt)?;
            write_shapes_pdf_ops(&mut ops, page, PX_TO_PT, PX_TO_PT, h_pt, false);
            write_strokes_pdf_ops(
                &mut ops,
                page,
                PX_TO_PT,
                PX_TO_PT,
                h_pt,
                false,
                &mut outline_scratch,
            );
            write_texts_pdf_ops(&mut ops, page, PX_TO_PT, PX_TO_PT, h_pt, false, &mut fonts);

            let mut content_stream = Stream::new(dictionary! {}, ops.into_bytes());
            let _ = content_stream.compress();
            let content_id = orig.add_object(content_stream);

            let mut res_dict = dictionary! {
                "ExtGState" => dictionary! {
                    "GS_OK" => Object::Reference(gs_ok),
                    "GS_PN" => Object::Reference(gs_pn),
                    "GS_HL" => Object::Reference(gs_hl),
                },
                "Font" => dictionary! {
                    "F_SN_REG" => Object::Reference(f_reg),
                    "F_SN_BOLD" => Object::Reference(f_bold),
                    "F_SN_ITAL" => Object::Reference(f_ital),
                    "F_SN_BI" => Object::Reference(f_bi),
                },
            };
            if !xobjs.is_empty() {
                let mut xobj_dict = lopdf::Dictionary::new();
                for (name, id) in xobjs {
                    xobj_dict.set(name, Object::Reference(id));
                }
                res_dict.set("XObject", Object::Dictionary(xobj_dict));
            }
            let blank_page_id = orig.add_object(dictionary! {
                "Type" => "Page",
                "Parent" => Object::Reference(root_pages_id),
                "MediaBox" => vec![0.into(), 0.into(), (w_pt as f32).into(), (h_pt as f32).into()],
                "Resources" => Object::Dictionary(res_dict),
                "Contents" => Object::Reference(content_id),
            });
            new_kids.push(Object::Reference(blank_page_id));
        }
    }

    if fonts.used_regular {
        if let Some(ref tt) = fonts.regular {
            tt.emit_into_lopdf(&mut orig, f_reg)?;
        }
    }
    if fonts.used_bold {
        if let Some(ref tt) = fonts.bold {
            tt.emit_into_lopdf(&mut orig, f_bold)?;
        }
    }

    if let Ok(pages_dict) = orig.get_dictionary_mut(root_pages_id) {
        pages_dict.set("Count", Object::Integer(new_kids.len() as i64));
        pages_dict.set("Kids", Object::Array(new_kids));
    }

    swiftnote_core::write_atomic_with(
        path,
        |tmp_path| {
            let mut file = std::fs::File::create(tmp_path)
                .map_err(|e| RenderError::Export(format!("create pdf tmp failed: {e}")))?;
            orig.save_to(&mut file)
                .map_err(|e| RenderError::Export(format!("lopdf overlay save failed: {e}")))?;
            file.sync_all()
                .map_err(|e| RenderError::Export(format!("fsync pdf overlay failed: {e}")))?;
            Ok(())
        },
        |e| RenderError::Export(format!("atomic pdf overlay save failed: {e}")),
    )?;
    Ok(true)
}

/// Exports the entire multi-page `Document` to a vector PDF 1.4 file.
pub fn save_document_pdf_themed(
    doc: &Document,
    path: &Path,
    blackboard: bool,
) -> Result<(), RenderError> {
    save_document_pdf_with_rasterizer(doc, path, blackboard, None)
}

/// Exports the entire multi-page `Document` to a vector PDF 1.4 file, optionally using a platform
/// PDF page rasterizer for Blackboard PDF export or non-overlay fallback (so embedded PDF pages
/// are NEVER silently exported blank!).
pub fn save_document_pdf_with_rasterizer(
    doc: &Document,
    path: &Path,
    blackboard: bool,
    pdf_bg_rasterizer: Option<PdfBgRasterizer<'_>>,
) -> Result<(), RenderError> {
    if !blackboard && try_export_lossless_pdf_overlay(doc, path)? {
        return Ok(());
    }
    let mut pdf = PdfWriter::new();
    let catalog_id = pdf.alloc_id();
    let pages_id = pdf.alloc_id();

    // Pre-register clean ExtGState objects for alpha opacity steps (0.25, 0.45, 0.65, 0.85, 1.0)
    let gs_full = pdf.push_object(b"<< /Type /ExtGState /ca 1.0 /CA 1.0 >>".to_vec());
    let gs_pencil = pdf.push_object(b"<< /Type /ExtGState /ca 0.82 /CA 0.82 >>".to_vec());
    let gs_hl = pdf.push_object(
        if blackboard {
            b"<< /Type /ExtGState /ca 0.40 /CA 0.40 >>".as_slice()
        } else {
            b"<< /Type /ExtGState /ca 0.46 /CA 0.46 >>".as_slice()
        }
        .to_vec(),
    );
    let f_reg = pdf.push_object(
        b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>"
            .to_vec(),
    );
    let f_bold = pdf.push_object(
        b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>"
            .to_vec(),
    );
    let f_ital = pdf.push_object(
        b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Oblique /Encoding /WinAnsiEncoding >>"
            .to_vec(),
    );
    let f_bi = pdf.push_object(
        b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-BoldOblique /Encoding /WinAnsiEncoding >>"
            .to_vec(),
    );

    let mut fonts = PdfFontRegistry::load_for_document(doc);
    let mut page_ids = Vec::with_capacity(doc.pages().len());
    let mut outline_scratch = StrokeOutlineBuilder::with_capacity(256);

    for page in doc.pages() {
        let w_pt = page.size.width * PX_TO_PT;
        let h_pt = page.size.height * PX_TO_PT;

        let mut ops = String::with_capacity(8192);
        let mut xobject_refs = Vec::new();

        // 1 & 2. Page Background Fill + Vector Paper Template
        write_paper_bg_and_template_ops(&mut ops, page, w_pt, h_pt, blackboard);

        // 2.5. Embedded PDF Background (Blackboard Smart Dark PDF or non-overlay fallback)
        if let Some(ref pref) = page.pdf_bg {
            let asset = doc.pdf_asset(&pref.asset_sha256).ok_or_else(|| {
                RenderError::Export(format!(
                    "embedded PDF asset '{}' is missing for page {}",
                    pref.asset_sha256,
                    pref.page_index + 1
                ))
            })?;
            let rasterizer = pdf_bg_rasterizer.ok_or_else(|| {
                RenderError::Export(
                    "cannot export embedded PDF background in this mode without PDF rasterizer"
                        .into(),
                )
            })?;
            let (bw, bh, rgba) =
                rasterizer(&pref.asset_sha256, &asset.bytes, pref.page_index, 1800).ok_or_else(
                    || {
                        RenderError::Export(format!(
                            "failed to rasterize embedded PDF page {}",
                            pref.page_index + 1
                        ))
                    },
                )?;
            let pixel_count = (bw as usize)
                .checked_mul(bh as usize)
                .ok_or_else(|| RenderError::Export("rasterized PDF dimensions overflow".into()))?;
            if pixel_count == 0 || rgba.len() < pixel_count * 4 {
                return Err(RenderError::Export(
                    "invalid rasterized PDF RGBA buffer".into(),
                ));
            }
            let mut rgb = Vec::with_capacity(pixel_count * 3);
            for px in rgba[..pixel_count * 4].as_chunks::<4>().0 {
                rgb.push(px[0]);
                rgb.push(px[1]);
                rgb.push(px[2]);
            }
            if blackboard {
                apply_smart_dark_pdf_rgb(&mut rgb);
            }
            let bg_dict = format!(
                "/Type /XObject /Subtype /Image /Width {bw} /Height {bh} /ColorSpace /DeviceRGB /BitsPerComponent 8"
            );
            let bg_id = pdf.push_object(pdf_stream_obj(&bg_dict, &rgb)?);
            xobject_refs.push(("ImPdfBg".to_string(), bg_id));
            let _ = writeln!(ops, "q {w_pt:.2} 0 0 {h_pt:.2} 0 0 cm /ImPdfBg Do Q");
        }

        // 3. Embedded Images (PictureLayer & Imported PDF Backgrounds) behind strokes (crop & rotation aware!)
        for (idx, img) in page.images().iter().enumerate() {
            let Ok((iw, ih, rgba)) = decode_png_rgba(&img.png_bytes) else {
                continue;
            };
            let Some(planes) = extract_cropped_rgb_alpha(iw, ih, &rgba, img) else {
                continue;
            };
            let cw = planes.width;
            let ch = planes.height;
            let smask_entry = if planes.has_alpha {
                let smask_dict = format!(
                    "/Type /XObject /Subtype /Image /Width {cw} /Height {ch} /ColorSpace /DeviceGray /BitsPerComponent 8"
                );
                let smask_id = pdf.push_object(pdf_stream_obj(&smask_dict, &planes.alpha)?);
                format!(" /SMask {smask_id} 0 R")
            } else {
                String::new()
            };
            let img_dict = format!(
                "/Type /XObject /Subtype /Image /Width {cw} /Height {ch} /ColorSpace /DeviceRGB /BitsPerComponent 8{smask_entry}"
            );
            let img_id = pdf.push_object(pdf_stream_obj(&img_dict, &planes.rgb)?);
            let xname = format!("Im{idx}");
            xobject_refs.push((xname.clone(), img_id));

            let dx = img.x * PX_TO_PT;
            let dw = img.width * PX_TO_PT;
            let dh = img.height * PX_TO_PT;
            let dy = h_pt - (img.y + img.height) * PX_TO_PT;
            if img.rotation_rad.abs() > 1e-4 {
                let cx = dx + dw * 0.5;
                let cy = dy + dh * 0.5;
                let ang = -img.rotation_rad;
                let ca = ang.cos();
                let sa = ang.sin();
                let _ = writeln!(
                    ops,
                    "q 1 0 0 1 {cx:.2} {cy:.2} cm {ca:.5} {sa:.5} {:.5} {ca:.5} 0 0 cm {dw:.2} 0 0 {dh:.2} {:.2} {:.2} cm /{xname} Do Q",
                    -sa,
                    -dw * 0.5,
                    -dh * 0.5
                );
            } else {
                let _ = writeln!(
                    ops,
                    "q {dw:.2} 0 0 {dh:.2} {dx:.2} {dy:.2} cm /{xname} Do Q"
                );
            }
        }

        // 4. Vector Shapes (14 STEM + 3D Shapes with dashed hidden edges)
        write_shapes_pdf_ops(&mut ops, page, PX_TO_PT, PX_TO_PT, h_pt, blackboard);

        // 5. Vector Strokes (Highlighters first, then opaque Pen / Pencil / Calligraphy)
        write_strokes_pdf_ops(
            &mut ops,
            page,
            PX_TO_PT,
            PX_TO_PT,
            h_pt,
            blackboard,
            &mut outline_scratch,
        );

        // 6. Vector TextBoxes
        write_texts_pdf_ops(
            &mut ops, page, PX_TO_PT, PX_TO_PT, h_pt, blackboard, &mut fonts,
        );

        let content_id = pdf.push_object(pdf_stream_obj("", ops.as_bytes())?);
        let mut xobj_dict = String::new();
        if !xobject_refs.is_empty() {
            xobj_dict.push_str(" /XObject <<");
            for (name, id) in &xobject_refs {
                let _ = write!(xobj_dict, " /{name} {id} 0 R");
            }
            xobj_dict.push_str(" >>");
        }
        let page_dict = format!(
            "<< /Type /Page /Parent {pages_id} 0 R /MediaBox [0 0 {w_pt:.2} {h_pt:.2}] /Resources << /Font << /F_SN_REG {f_reg} 0 R /F_SN_BOLD {f_bold} 0 R /F_SN_ITAL {f_ital} 0 R /F_SN_BI {f_bi} 0 R >> /ExtGState << /GS_OK {gs_full} 0 R /GS_PN {gs_pencil} 0 R /GS_HL {gs_hl} 0 R >>{xobj_dict} >> /Contents {content_id} 0 R >>"
        );
        let page_id = pdf.push_object(page_dict.into_bytes());
        page_ids.push(page_id);
    }

    if fonts.used_regular {
        if let Some(ref tt) = fonts.regular {
            emit_truetype_into_pdf_writer(&mut pdf, tt, f_reg)?;
        }
    }
    if fonts.used_bold {
        if let Some(ref tt) = fonts.bold {
            emit_truetype_into_pdf_writer(&mut pdf, tt, f_bold)?;
        }
    }

    let mut kids = String::new();
    for id in &page_ids {
        let _ = write!(kids, "{id} 0 R ");
    }
    let pages_dict = format!(
        "<< /Type /Pages /Kids [ {kids}] /Count {} >>",
        page_ids.len()
    );
    pdf.set_object(pages_id, pages_dict.into_bytes());

    let catalog_dict = format!("<< /Type /Catalog /Pages {pages_id} 0 R >>");
    pdf.set_object(catalog_id, catalog_dict.into_bytes());

    let bytes = pdf.finish(catalog_id);
    swiftnote_core::write_atomic_bytes(path, &bytes)
        .map_err(|e| RenderError::Export(format!("failed to write PDF file: {e}")))
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use swiftnote_core::{BrushStyle, PaperTemplate, Stroke, StrokePoint};

    #[test]
    fn exports_valid_dual_theme_vector_pdf_with_strokes() {
        let mut doc = Document::new("Calculus");
        let p0_id = doc.pages()[0].id;
        {
            let p0 = doc.page_mut(p0_id).unwrap();
            p0.template = PaperTemplate::MathGrid { spacing_px: 36.0 };
            let sid = p0.alloc_stroke_id();
            let style = BrushStyle::new(BrushKind::Pen, Color::rgb(0x18, 0x18, 0x1B), 1.1, 0.65);
            p0.insert_stroke(
                Stroke::new(
                    sid,
                    style,
                    vec![
                        StrokePoint::simple(50.0, 60.0, 0.5),
                        StrokePoint::simple(160.0, 120.0, 0.8),
                        StrokePoint::simple(260.0, 90.0, 0.6),
                    ],
                )
                .unwrap(),
            );
        }

        let tmp_w = std::env::temp_dir().join("swiftnote_s_clean.pdf");
        let tmp_b = std::env::temp_dir().join("swiftnote_s_dark.pdf");
        save_document_pdf_themed(&doc, &tmp_w, false).unwrap();
        save_document_pdf_themed(&doc, &tmp_b, true).unwrap();

        let bytes_w = std::fs::read(&tmp_w).unwrap();
        let bytes_b = std::fs::read(&tmp_b).unwrap();
        assert!(bytes_w.starts_with(b"%PDF-1.4\n"));
        assert!(bytes_w.ends_with(b"%%EOF\n"));
        assert!(bytes_b.starts_with(b"%PDF-1.4\n"));
        assert!(bytes_b.ends_with(b"%%EOF\n"));
        assert_ne!(bytes_w, bytes_b);

        let _ = std::fs::remove_file(tmp_w);
        let _ = std::fs::remove_file(tmp_b);
    }

    #[test]
    fn exports_lossless_vector_overlay_preserving_original_pdf_text() {
        // Build a minimal real PDF containing searchable text "Hello Calculus"
        let mut base = LoPdfDoc::with_version("1.4");
        let pages_id = base.new_object_id();
        let font_id = base.add_object(dictionary! {
            "Type" => "Font",
            "Subtype" => "Type1",
            "BaseFont" => "Helvetica",
        });
        let res_id = base.add_object(dictionary! {
            "Font" => dictionary! { "F1" => font_id },
        });
        let content_id = base.add_object(Stream::new(
            dictionary! {},
            b"BT /F1 18 Tf 72 720 Td (Hello Calculus) Tj ET".to_vec(),
        ));
        let page_id = base.add_object(dictionary! {
            "Type" => "Page",
            "Parent" => pages_id,
            "Contents" => content_id,
            "Resources" => res_id,
            "MediaBox" => vec![0.into(), 0.into(), 595.into(), 842.into()],
        });
        base.objects.insert(
            pages_id,
            Object::Dictionary(dictionary! {
                "Type" => "Pages",
                "Kids" => vec![page_id.into()],
                "Count" => 1,
            }),
        );
        let catalog_id = base.add_object(dictionary! {
            "Type" => "Catalog",
            "Pages" => pages_id,
        });
        base.trailer.set("Root", catalog_id);
        let mut orig_bytes = Vec::new();
        base.save_to(&mut orig_bytes).unwrap();

        let mut doc = Document::new("Lecture");
        let sha = doc.embed_pdf_asset("lecture.pdf", orig_bytes);
        let p0_id = doc.pages()[0].id;
        {
            let p0 = doc.page_mut(p0_id).unwrap();
            p0.pdf_bg = Some(swiftnote_core::PdfPageRef {
                asset_sha256: sha,
                page_index: 0,
            });
            let sid = p0.alloc_stroke_id();
            let style = BrushStyle::new(BrushKind::Pen, Color::BLUE, 1.2, 0.65);
            p0.insert_stroke(
                Stroke::new(
                    sid,
                    style,
                    vec![
                        StrokePoint::simple(40.0, 50.0, 0.5),
                        StrokePoint::simple(200.0, 140.0, 0.8),
                    ],
                )
                .unwrap(),
            );
        }

        let out = std::env::temp_dir().join("swiftnote_s_overlay_test.pdf");
        save_document_pdf_themed(&doc, &out, false).unwrap();
        let merged = LoPdfDoc::load(&out).unwrap();
        let text = merged.extract_text(&[1]).unwrap_or_default();
        assert!(
            text.contains("Hello Calculus"),
            "Expected searchable original PDF text to survive overlay export, got: {text:?}"
        );
        let _ = std::fs::remove_file(out);
    }

    #[test]
    fn exports_3d_shapes_with_dashed_hidden_edges_text_and_cropped_image() {
        let mut doc = Document::new("STEM 3D");
        let p0_id = doc.pages()[0].id;
        {
            let p0 = doc.page_mut(p0_id).unwrap();
            let sid = p0.alloc_shape_id();
            let cube = swiftnote_core::ShapeEntity::new(
                sid,
                ShapeKind::Cube3D,
                100.0,
                120.0,
                180.0,
                160.0,
            );
            p0.insert_shape(cube);

            let tid = p0.alloc_text_id();
            let mut txt = swiftnote_core::TextEntity::new(
                tid,
                100.0,
                320.0,
                260.0,
                80.0,
                Color::rgb(0x18, 0x18, 0x1B),
            );
            txt.text = "Hinh lap phuong 3D".to_string();
            txt.bold = true;
            p0.insert_text(txt);

            let png_4x4 = crate::export::encode_png_rgba(4, 4, &[200u8; 4 * 4 * 4]).unwrap();
            let iid = p0.alloc_image_id();
            let mut img = ImageEntity {
                id: iid,
                x: 400.0,
                y: 100.0,
                width: 120.0,
                height: 120.0,
                rotation_rad: 0.0,
                pixel_w: 4,
                pixel_h: 4,
                locked: false,
                crop_left: 0.0,
                crop_top: 0.0,
                crop_right: 1.0,
                crop_bottom: 1.0,
                png_bytes: png_4x4,
            };
            img.set_crop(0.25, 0.25, 0.75, 0.75);
            p0.insert_image(img);
        }

        let mut ops = String::new();
        write_shapes_pdf_ops(&mut ops, &doc.pages()[0], PX_TO_PT, PX_TO_PT, 760.0, false);
        assert!(
            ops.contains("[4 3] 0 d"),
            "Cube3D hidden edges must emit PDF dashed line operator"
        );

        let out = std::env::temp_dir().join("swiftnote_s_v07_stem_test.pdf");
        save_document_pdf_themed(&doc, &out, false).unwrap();
        let parsed = LoPdfDoc::load(&out).unwrap();
        let extracted = parsed.extract_text(&[1]).unwrap_or_default();
        assert!(
            extracted.contains("Hinh lap phuong 3D"),
            "Expected exported TextEntity in PDF, got: {extracted:?}"
        );
        let _ = std::fs::remove_file(out);
    }

    #[test]
    fn pdf_overlay_preserves_pasted_images_reordered_duplicated_deleted_and_mixed_blank_pages() {
        let mut base = LoPdfDoc::with_version("1.4");
        let pages_id = base.new_object_id();
        let font_id = base.add_object(dictionary! {
            "Type" => "Font",
            "Subtype" => "Type1",
            "BaseFont" => "Helvetica",
        });
        let res_id = base.add_object(dictionary! {
            "Font" => dictionary! { "F1" => font_id },
        });
        let c1 = base.add_object(Stream::new(
            dictionary! {},
            b"BT /F1 18 Tf 72 720 Td (Page One Original) Tj ET".to_vec(),
        ));
        let c2 = base.add_object(Stream::new(
            dictionary! {},
            b"BT /F1 18 Tf 72 720 Td (Page Two Original) Tj ET".to_vec(),
        ));
        let p1 = base.add_object(dictionary! {
            "Type" => "Page",
            "Parent" => pages_id,
            "Contents" => c1,
            "Resources" => res_id,
            "MediaBox" => vec![0.into(), 0.into(), 595.into(), 842.into()],
        });
        let p2 = base.add_object(dictionary! {
            "Type" => "Page",
            "Parent" => pages_id,
            "Contents" => c2,
            "Resources" => res_id,
            "MediaBox" => vec![0.into(), 0.into(), 595.into(), 842.into()],
        });
        base.objects.insert(
            pages_id,
            Object::Dictionary(dictionary! {
                "Type" => "Pages",
                "Kids" => vec![p1.into(), p2.into()],
                "Count" => 2,
            }),
        );
        let catalog_id = base.add_object(dictionary! {
            "Type" => "Catalog",
            "Pages" => pages_id,
        });
        base.trailer.set("Root", catalog_id);
        let mut orig_bytes = Vec::new();
        base.save_to(&mut orig_bytes).unwrap();

        let mut doc = Document::new("Mixed Reordered");
        let sha = doc.embed_pdf_asset("two_pages.pdf", orig_bytes);

        // Page 0: PDF page 2 (reordered, PDF page 1 deleted!) + pasted image ONLY
        let doc_p0 = doc.pages()[0].id;
        {
            let p = doc.page_mut(doc_p0).unwrap();
            p.pdf_bg = Some(swiftnote_core::PdfPageRef {
                asset_sha256: sha.clone(),
                page_index: 1,
            });
            let png = crate::export::encode_png_rgba(4, 4, &[255u8; 4 * 4 * 4]).unwrap();
            let iid = p.alloc_image_id();
            p.insert_image(ImageEntity {
                id: iid,
                x: 40.0,
                y: 40.0,
                width: 100.0,
                height: 80.0,
                rotation_rad: 0.0,
                pixel_w: 4,
                pixel_h: 4,
                locked: false,
                crop_left: 0.0,
                crop_top: 0.0,
                crop_right: 1.0,
                crop_bottom: 1.0,
                png_bytes: png,
            });
        }

        // Page 1: Inserted blank ruled note page (no pdf_bg!)
        let doc_p1 = doc.add_page();
        {
            let p = doc.page_mut(doc_p1).unwrap();
            p.pdf_bg = None;
            p.template = PaperTemplate::Ruled { spacing_px: 36.0 };
        }

        // Page 2: Duplicated PDF page 2 with a stroke
        let doc_p2 = doc.add_page();
        {
            let p = doc.page_mut(doc_p2).unwrap();
            p.pdf_bg = Some(swiftnote_core::PdfPageRef {
                asset_sha256: sha,
                page_index: 1,
            });
            let sid = p.alloc_stroke_id();
            p.insert_stroke(
                Stroke::new(
                    sid,
                    BrushStyle::new(BrushKind::Pen, Color::RED, 2.0, 0.5),
                    vec![
                        StrokePoint::simple(20.0, 20.0, 0.5),
                        StrokePoint::simple(120.0, 90.0, 0.7),
                    ],
                )
                .unwrap(),
            );
        }

        let out = std::env::temp_dir().join("swiftnote_phase3_mixed_overlay.pdf");
        save_document_pdf_themed(&doc, &out, false).unwrap();

        let merged = LoPdfDoc::load(&out).unwrap();
        let pages_map = merged.get_pages();
        assert_eq!(
            pages_map.len(),
            3,
            "must output exactly 3 pages (reordered + blank + dup)"
        );
        assert!(merged
            .extract_text(&[1])
            .unwrap_or_default()
            .contains("Page Two Original"));
        assert!(merged
            .extract_text(&[3])
            .unwrap_or_default()
            .contains("Page Two Original"));

        // Verify pasted image XObject `ImSn0` was embedded into Page 1 Resources
        let p1_obj = merged.get_dictionary(pages_map[&1]).unwrap();
        let res_dict = p1_obj.get(b"Resources").unwrap().as_dict().unwrap();
        let xobj_dict = res_dict.get(b"XObject").unwrap().as_dict().unwrap();
        assert!(
            xobj_dict.get(b"ImSn0").is_ok(),
            "pasted image must be preserved in lossless PDF overlay"
        );
        let _ = std::fs::remove_file(out);
    }

    #[test]
    fn pdf_export_respects_inherited_mediabox_and_page_rotation() {
        let mut base = LoPdfDoc::with_version("1.4");
        let pages_id = base.new_object_id();
        let page_id = base.add_object(dictionary! {
            "Type" => "Page",
            "Parent" => pages_id,
        });
        // MediaBox and Rotate live ONLY on parent /Pages node (inherited by child /Page)
        base.objects.insert(
            pages_id,
            Object::Dictionary(dictionary! {
                "Type" => "Pages",
                "Kids" => vec![page_id.into()],
                "Count" => 1,
                "MediaBox" => vec![0.into(), 0.into(), 612.into(), 792.into()],
                "Rotate" => 90,
            }),
        );
        let catalog_id = base.add_object(dictionary! {
            "Type" => "Catalog",
            "Pages" => pages_id,
        });
        base.trailer.set("Root", catalog_id);

        let ((x0, y0, x1, y1), rot) = read_pdf_page_box_and_rotate(&base, page_id);
        assert_eq!((x0, y0, x1, y1), (0.0, 0.0, 612.0, 792.0));
        assert_eq!(rot, 90);
    }

    #[test]
    fn pdf_export_blackboard_with_pdf_bg_requires_rasterizer_and_embeds_inverted_bg() {
        let mut doc = Document::new("Blackboard PDF");
        let sha = doc.embed_pdf_asset(
            "slides.pdf",
            b"%PDF-1.4\n1 0 obj <<>> endobj\n%%EOF\n".to_vec(),
        );
        let p0_id = doc.pages()[0].id;
        doc.page_mut(p0_id).unwrap().pdf_bg = Some(swiftnote_core::PdfPageRef {
            asset_sha256: sha,
            page_index: 0,
        });

        let out = std::env::temp_dir().join("swiftnote_phase3_bb_pdf.pdf");
        // Without rasterizer, MUST return Err rather than silently writing a blank PDF!
        assert!(save_document_pdf_with_rasterizer(&doc, &out, true, None).is_err());

        // With rasterizer callback, succeeds and embeds `/ImPdfBg`!
        let mock_raster =
            |_sha: &str, _bytes: &[u8], _idx: u32, _w: u32| -> Option<(u32, u32, Vec<u8>)> {
                Some((4, 4, vec![255u8; 4 * 4 * 4]))
            };
        save_document_pdf_with_rasterizer(&doc, &out, true, Some(&mock_raster)).unwrap();
        let parsed = LoPdfDoc::load(&out).unwrap();
        let pages_map = parsed.get_pages();
        assert_eq!(pages_map.len(), 1);
        let p1_dict = parsed.get_dictionary(pages_map[&1]).unwrap();
        let res = p1_dict.get(b"Resources").unwrap().as_dict().unwrap();
        let xobj = res.get(b"XObject").unwrap().as_dict().unwrap();
        assert!(xobj.get(b"ImPdfBg").is_ok());
        let _ = std::fs::remove_file(out);
    }

    #[test]
    fn pdf_export_preserves_full_vietnamese_unicode_truetype_and_tounicode() {
        let mut doc = Document::new("Tiếng Việt PDF");
        let p0_id = doc.pages()[0].id;
        {
            let p0 = doc.page_mut(p0_id).unwrap();
            let tid1 = p0.alloc_text_id();
            let mut t1 =
                swiftnote_core::TextEntity::new(tid1, 60.0, 80.0, 620.0, 100.0, Color::BLACK);
            t1.font_size = 18.0;
            t1.text = "Đề bài Toán học: Phương trình bậc hai".to_string();
            p0.insert_text(t1);

            let tid2 = p0.alloc_text_id();
            let mut t2 =
                swiftnote_core::TextEntity::new(tid2, 60.0, 200.0, 620.0, 100.0, Color::BLACK);
            t2.font_size = 18.0;
            t2.bold = true;
            t2.italic = true;
            t2.text = "Ưu tiên Ă Â Đ Ê Ô Ơ Ư".to_string();
            p0.insert_text(t2);
        }

        let out = std::env::temp_dir().join("swiftnote_phase6_vietnamese_unicode.pdf");
        save_document_pdf_themed(&doc, &out, false).unwrap();

        let raw = std::fs::read(&out).unwrap();
        let raw_lossy = String::from_utf8_lossy(&raw);
        assert!(
            raw_lossy.contains("/CIDFontType2"),
            "Expected embedded TrueType CIDFontType2 in exported PDF"
        );
        assert!(
            raw_lossy.contains("/ToUnicode"),
            "Expected /ToUnicode CMap for searchable/copyable Vietnamese text"
        );

        let parsed = LoPdfDoc::load(&out).unwrap();
        let extracted = parsed.extract_text(&[1]).unwrap_or_default();
        assert!(
            extracted.contains("Đề bài Toán học") && extracted.contains("Phương trình bậc hai"),
            "Expected Regular Vietnamese Unicode diacritics preserved, got: {extracted:?}"
        );
        assert!(
            extracted.contains("Ưu tiên Ă Â Đ Ê Ô Ơ Ư"),
            "Expected Bold+Italic Vietnamese Unicode diacritics preserved, got: {extracted:?}"
        );
        let _ = std::fs::remove_file(out);
    }

    #[test]
    fn pdf_export_overlay_preserves_vietnamese_unicode_text_over_original_pdf() {
        let mut base = LoPdfDoc::with_version("1.4");
        let pages_id = base.new_object_id();
        let font_id = base.add_object(dictionary! {
            "Type" => "Font",
            "Subtype" => "Type1",
            "BaseFont" => "Helvetica",
        });
        let resources_id = base.add_object(dictionary! {
            "Font" => dictionary! { "F1" => font_id },
        });
        let content_id = base.add_object(Stream::new(
            dictionary! {},
            b"BT /F1 16 Tf 72 720 Td (Original Calculus) Tj ET".to_vec(),
        ));
        let page_id = base.add_object(dictionary! {
            "Type" => "Page",
            "Parent" => pages_id,
            "MediaBox" => vec![0.into(), 0.into(), 595.into(), 842.into()],
            "Resources" => resources_id,
            "Contents" => content_id,
        });
        base.objects.insert(
            pages_id,
            Object::Dictionary(dictionary! {
                "Type" => "Pages",
                "Kids" => vec![page_id.into()],
                "Count" => 1,
            }),
        );
        let catalog_id = base.add_object(dictionary! {
            "Type" => "Catalog",
            "Pages" => pages_id,
        });
        base.trailer.set("Root", catalog_id);
        let mut orig_bytes = Vec::new();
        base.save_to(&mut orig_bytes).unwrap();

        let mut doc = Document::new("Overlay Tiếng Việt");
        let sha = doc.embed_pdf_asset("bai_giang.pdf", orig_bytes);
        let p0_id = doc.pages()[0].id;
        {
            let p0 = doc.page_mut(p0_id).unwrap();
            p0.pdf_bg = Some(swiftnote_core::PdfPageRef {
                asset_sha256: sha,
                page_index: 0,
            });
            let tid = p0.alloc_text_id();
            let mut txt =
                swiftnote_core::TextEntity::new(tid, 50.0, 120.0, 620.0, 100.0, Color::BLACK);
            txt.font_size = 18.0;
            txt.text = "Ghi chú Tiếng Việt: Ă Â Đ Ê Ô Ơ Ư".to_string();
            p0.insert_text(txt);
        }

        let out = std::env::temp_dir().join("swiftnote_phase6_overlay_vi.pdf");
        save_document_pdf_themed(&doc, &out, false).unwrap();

        let parsed = LoPdfDoc::load(&out).unwrap();
        let extracted = parsed.extract_text(&[1]).unwrap_or_default();
        assert!(
            extracted.contains("Original Calculus"),
            "Expected original PDF text preserved, got: {extracted:?}"
        );
        assert!(
            extracted.contains("Ghi chú Tiếng Việt: Ă Â Đ Ê Ô Ơ Ư"),
            "Expected Vietnamese overlay text preserved, got: {extracted:?}"
        );
        let _ = std::fs::remove_file(out);
    }
}
