//! TrueType CIDFontType2 + Identity-H + ToUnicode CMap embedding for PDF 1.4+ export.
//!
//! Enables 100% native Vietnamese Unicode (`Ă Â Đ Ê Ô Ơ Ư` + all tone marks, math symbols,
//! bullets, typography) in exported PDFs — searchable, copy-pasteable, and measured with exact
//! glyph advance widths from the bundled OFL `PlusJakartaSans` TrueType fonts.
//!
//! Zero binary bloat: `.ttf` files are loaded lazily from `<exe_dir>/fonts/` (with dev fallback to
//! `native/assets/fonts/`) only when the exported document actually contains non-empty TextBoxes.

use std::collections::BTreeMap;
use std::fmt::Write as _;
use std::io::Write as _;
use std::path::PathBuf;

use flate2::write::ZlibEncoder;
use flate2::Compression;
use lopdf::{dictionary, Document as LopdfDoc, Object, ObjectId, Stream};
use swiftnote_core::Document;
use ttf_parser::Face;

use crate::error::RenderError;

/// Encoded PDF text string ready for `Tj`, along with its exact width in PDF points.
pub(crate) struct EncodedPdfRun {
    /// Either `<00410042...>` (TrueType Identity-H) or `(escaped)` (Type1 WinAnsi fallback).
    pub pdf_literal: String,
    /// Exact measured width in PDF points.
    pub width_pt: f64,
}

pub(crate) struct EmbeddedTrueTypeFont {
    pub postscript_name: String,
    pub ttf_bytes: Vec<u8>,
    pub units_per_em: u16,
    pub ascender: i16,
    pub descender: i16,
    pub cap_height: i16,
    pub bbox: [i16; 4],
    pub italic_angle: i16,
    pub stem_v: i16,
    /// `gid -> (width_in_1000_em_units, unicode_char)` for every glyph emitted in the document.
    pub used_glyphs: BTreeMap<u16, (u16, char)>,
}

impl EmbeddedTrueTypeFont {
    fn from_bytes(fallback_name: &str, ttf_bytes: Vec<u8>, is_bold: bool) -> Option<Self> {
        let face = Face::parse(&ttf_bytes, 0).ok()?;
        let upem = face.units_per_em();
        if upem == 0 {
            return None;
        }
        let scale = |v: i16| -> i16 {
            ((f64::from(v) * 1000.0) / f64::from(upem))
                .round()
                .clamp(-10_000.0, 10_000.0) as i16
        };
        let bb = face.global_bounding_box();
        let asc = scale(face.ascender());
        let desc = scale(face.descender());
        let cap = scale(face.capital_height().unwrap_or(face.ascender()));
        let bbox = [
            scale(bb.x_min),
            scale(bb.y_min),
            scale(bb.x_max),
            scale(bb.y_max),
        ];

        // Extract ASCII PostScript name if present; otherwise use clean fallback name.
        let ps_name = face
            .names()
            .into_iter()
            .find(|n| n.name_id == ttf_parser::name_id::POST_SCRIPT_NAME && n.is_unicode())
            .and_then(|n| n.to_string())
            .filter(|s| {
                !s.is_empty()
                    && s.bytes()
                        .all(|b| b.is_ascii_alphanumeric() || b == b'-' || b == b'_')
            })
            .unwrap_or_else(|| fallback_name.to_string());

        Some(Self {
            postscript_name: ps_name,
            ttf_bytes,
            units_per_em: upem,
            ascender: asc,
            descender: desc,
            cap_height: cap,
            bbox,
            italic_angle: 0,
            stem_v: if is_bold { 120 } else { 80 },
            used_glyphs: BTreeMap::new(),
        })
    }

    pub(crate) fn measure_width_pt(&self, text: &str, font_pt: f64) -> f64 {
        let Ok(face) = Face::parse(&self.ttf_bytes, 0) else {
            return (text.chars().count() as f64) * font_pt * 0.50;
        };
        let inv_upem = 1.0 / f64::from(self.units_per_em);
        let mut total_em = 0.0;
        for ch in text.chars() {
            let gid = face
                .glyph_index(ch)
                .or_else(|| face.glyph_index(' '))
                .unwrap_or(ttf_parser::GlyphId(0));
            let adv = face.glyph_hor_advance(gid).unwrap_or(self.units_per_em / 2);
            total_em += f64::from(adv) * inv_upem;
        }
        total_em * font_pt
    }

    pub(crate) fn encode_run(&mut self, text: &str, font_pt: f64) -> EncodedPdfRun {
        let Ok(face) = Face::parse(&self.ttf_bytes, 0) else {
            return EncodedPdfRun {
                pdf_literal: "<>".to_string(),
                width_pt: 0.0,
            };
        };
        let inv_upem = 1000.0 / f64::from(self.units_per_em);
        let mut hex = String::with_capacity(text.chars().count() * 4 + 2);
        hex.push('<');
        let mut total_1000 = 0.0;
        for ch in text.chars() {
            let gid = face
                .glyph_index(ch)
                .or_else(|| face.glyph_index(' '))
                .unwrap_or(ttf_parser::GlyphId(0));
            let adv = face.glyph_hor_advance(gid).unwrap_or(self.units_per_em / 2);
            let w1000 = (f64::from(adv) * inv_upem).round().clamp(0.0, 10_000.0) as u16;
            self.used_glyphs.entry(gid.0).or_insert((w1000, ch));
            let _ = write!(hex, "{:04X}", gid.0);
            total_1000 += f64::from(w1000);
        }
        hex.push('>');
        EncodedPdfRun {
            pdf_literal: hex,
            width_pt: (total_1000 / 1000.0) * font_pt,
        }
    }

    pub(crate) fn build_tounicode_cmap(&self) -> Vec<u8> {
        let mut cmap = String::with_capacity(512 + self.used_glyphs.len() * 18);
        cmap.push_str(
            "/CIDInit /ProcSet findresource begin\n\
             12 dict begin\n\
             begincmap\n\
             /CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def\n\
             /CMapName /Adobe-Identity-UCS def\n\
             /CMapType 2 def\n\
             1 begincodespacerange\n\
             <0000> <FFFF>\n\
             endcodespacerange\n",
        );

        let entries: Vec<(u16, char)> = self
            .used_glyphs
            .iter()
            .map(|(&gid, &(_, ch))| (gid, ch))
            .collect();
        for chunk in entries.chunks(100) {
            let _ = writeln!(cmap, "{} beginbfchar", chunk.len());
            for &(gid, ch) in chunk {
                let mut utf16 = [0u16; 2];
                let units = ch.encode_utf16(&mut utf16);
                let _ = write!(cmap, "<{gid:04X}> <");
                for &u in units.iter() {
                    let _ = write!(cmap, "{u:04X}");
                }
                cmap.push_str(">\n");
            }
            cmap.push_str("endbfchar\n");
        }
        cmap.push_str(
            "endcmap\n\
             CMapName currentdict /CMap defineresource pop\n\
             end\n\
             end\n",
        );
        cmap.into_bytes()
    }

    pub(crate) fn build_widths_pdf_str(&self) -> String {
        let mut out = String::with_capacity(self.used_glyphs.len() * 12 + 4);
        out.push('[');
        for (&gid, &(w, _)) in &self.used_glyphs {
            let _ = write!(out, "{gid} [{w}] ");
        }
        out.push(']');
        out
    }

    pub(crate) fn build_widths_lopdf(&self) -> Vec<Object> {
        let mut arr = Vec::with_capacity(self.used_glyphs.len() * 2);
        for (&gid, &(w, _)) in &self.used_glyphs {
            arr.push(Object::Integer(i64::from(gid)));
            arr.push(Object::Array(vec![Object::Integer(i64::from(w))]));
        }
        arr
    }

    pub(crate) fn compress_ttf(&self) -> Result<Vec<u8>, RenderError> {
        let mut enc = ZlibEncoder::new(Vec::new(), Compression::default());
        enc.write_all(&self.ttf_bytes)
            .map_err(|e| RenderError::Export(format!("ttf deflate failed: {e}")))?;
        enc.finish()
            .map_err(|e| RenderError::Export(format!("ttf deflate finish failed: {e}")))
    }

    /// Writes the full Type0 + CIDFontType2 + FontDescriptor + FontFile2 + ToUnicode chain into
    /// `orig` at the pre-allocated `type0_id`.
    pub(crate) fn emit_into_lopdf(
        &self,
        orig: &mut LopdfDoc,
        type0_id: ObjectId,
    ) -> Result<(), RenderError> {
        let compressed_ttf = self.compress_ttf()?;
        let font_file_id = orig.add_object(Stream::new(
            dictionary! {
                "Length" => Object::Integer(compressed_ttf.len() as i64),
                "Length1" => Object::Integer(self.ttf_bytes.len() as i64),
                "Filter" => "FlateDecode",
            },
            compressed_ttf,
        ));

        let descriptor_id = orig.add_object(dictionary! {
            "Type" => "FontDescriptor",
            "FontName" => self.postscript_name.as_str(),
            "Flags" => 32_i64,
            "FontBBox" => vec![
                Object::Integer(i64::from(self.bbox[0])),
                Object::Integer(i64::from(self.bbox[1])),
                Object::Integer(i64::from(self.bbox[2])),
                Object::Integer(i64::from(self.bbox[3])),
            ],
            "ItalicAngle" => i64::from(self.italic_angle),
            "Ascent" => i64::from(self.ascender),
            "Descent" => i64::from(self.descender),
            "CapHeight" => i64::from(self.cap_height),
            "StemV" => i64::from(self.stem_v),
            "FontFile2" => Object::Reference(font_file_id),
        });

        let cid_font_id = orig.add_object(dictionary! {
            "Type" => "Font",
            "Subtype" => "CIDFontType2",
            "BaseFont" => self.postscript_name.as_str(),
            "CIDSystemInfo" => dictionary! {
                "Registry" => Object::string_literal("Adobe"),
                "Ordering" => Object::string_literal("Identity"),
                "Supplement" => 0_i64,
            },
            "FontDescriptor" => Object::Reference(descriptor_id),
            "DW" => 500_i64,
            "W" => Object::Array(self.build_widths_lopdf()),
            "CIDToGIDMap" => "Identity",
        });

        let mut cmap_stream = Stream::new(dictionary! {}, self.build_tounicode_cmap());
        let _ = cmap_stream.compress();
        let cmap_id = orig.add_object(cmap_stream);

        let type0_dict = dictionary! {
            "Type" => "Font",
            "Subtype" => "Type0",
            "BaseFont" => self.postscript_name.as_str(),
            "Encoding" => "Identity-H",
            "DescendantFonts" => vec![Object::Reference(cid_font_id)],
            "ToUnicode" => Object::Reference(cmap_id),
        };
        orig.objects
            .insert(type0_id, Object::Dictionary(type0_dict));
        Ok(())
    }
}

/// Manages lazily loaded bundled TrueType fonts for one PDF export pass.
pub(crate) struct PdfFontRegistry {
    pub regular: Option<EmbeddedTrueTypeFont>,
    pub bold: Option<EmbeddedTrueTypeFont>,
    pub used_regular: bool,
    pub used_bold: bool,
}

impl PdfFontRegistry {
    /// Inspects `doc` and loads only the `.ttf` weights actually required by non-empty TextBoxes.
    /// Zero disk I/O and zero embedded font bloat when the document has no TextBoxes!
    pub(crate) fn load_for_document(doc: &Document) -> Self {
        let mut need_reg = false;
        let mut need_bold = false;
        for page in doc.pages() {
            for txt in page.texts() {
                if txt.text.trim().is_empty() {
                    continue;
                }
                if txt.bold {
                    need_bold = true;
                } else {
                    need_reg = true;
                }
            }
        }

        let regular = if need_reg || need_bold {
            locate_ttf_bytes("PlusJakartaSans-Regular.ttf").and_then(|bytes| {
                EmbeddedTrueTypeFont::from_bytes("PlusJakartaSans-Regular", bytes, false)
            })
        } else {
            None
        };

        let bold = if need_bold {
            locate_ttf_bytes("PlusJakartaSans-Bold.ttf")
                .and_then(|bytes| {
                    EmbeddedTrueTypeFont::from_bytes("PlusJakartaSans-Bold", bytes, true)
                })
                .or_else(|| {
                    // Fallback to Regular TTF if Bold file is missing on disk
                    locate_ttf_bytes("PlusJakartaSans-Regular.ttf").and_then(|bytes| {
                        EmbeddedTrueTypeFont::from_bytes("PlusJakartaSans-Regular", bytes, true)
                    })
                })
        } else {
            None
        };

        Self {
            regular,
            bold,
            used_regular: false,
            used_bold: false,
        }
    }

    pub(crate) fn has_truetype(&self, bold: bool) -> bool {
        if bold {
            self.bold.is_some()
        } else {
            self.regular.is_some()
        }
    }

    pub(crate) fn measure_width_pt(&self, bold: bool, text: &str, font_pt: f64) -> f64 {
        let font = if bold {
            self.bold.as_ref()
        } else {
            self.regular.as_ref()
        };
        if let Some(f) = font {
            f.measure_width_pt(text, font_pt)
        } else {
            (text.chars().count() as f64) * font_pt * 0.50
        }
    }

    pub(crate) fn encode_run(&mut self, bold: bool, text: &str, font_pt: f64) -> EncodedPdfRun {
        if bold {
            if let Some(f) = self.bold.as_mut() {
                self.used_bold = true;
                return f.encode_run(text, font_pt);
            }
        } else if let Some(f) = self.regular.as_mut() {
            self.used_regular = true;
            return f.encode_run(text, font_pt);
        }

        let escaped = pdf_escape_winansi_fallback(text);
        let approx_w = (text.chars().count() as f64) * font_pt * 0.50;
        EncodedPdfRun {
            pdf_literal: format!("({escaped})"),
            width_pt: approx_w,
        }
    }
}

fn locate_ttf_bytes(filename: &str) -> Option<Vec<u8>> {
    let mut candidates: Vec<PathBuf> = Vec::with_capacity(4);
    if let Ok(exe) = std::env::current_exe() {
        if let Some(dir) = exe.parent() {
            candidates.push(dir.join("fonts").join(filename));
        }
    }
    let manifest_fonts = PathBuf::from(env!("CARGO_MANIFEST_DIR"))
        .join("..")
        .join("..")
        .join("native")
        .join("assets")
        .join("fonts")
        .join(filename);
    candidates.push(manifest_fonts);
    candidates.push(PathBuf::from("fonts").join(filename));
    candidates.push(
        PathBuf::from("native")
            .join("assets")
            .join("fonts")
            .join(filename),
    );

    for path in candidates {
        if let Ok(bytes) = std::fs::read(&path) {
            if !bytes.is_empty() {
                return Some(bytes);
            }
        }
    }
    None
}

/// Fallback WinAnsi ASCII transliteration used ONLY if bundled `.ttf` fonts are unavailable on disk.
fn pdf_escape_winansi_fallback(input: &str) -> String {
    let mut out = String::with_capacity(input.len() + 8);
    for ch in input.chars() {
        let mapped = match ch {
            'à' | 'á' | 'ạ' | 'ả' | 'ã' | 'â' | 'ầ' | 'ấ' | 'ậ' | 'ẩ' | 'ẫ' | 'ă' | 'ằ' | 'ắ'
            | 'ặ' | 'ẳ' | 'ẵ' => 'a',
            'À' | 'Á' | 'Ạ' | 'Ả' | 'Ã' | 'Â' | 'Ầ' | 'Ấ' | 'Ậ' | 'Ẩ' | 'Ẫ' | 'Ă' | 'Ằ' | 'Ắ'
            | 'Ặ' | 'Ẳ' | 'Ẵ' => 'A',
            'è' | 'é' | 'ẹ' | 'ẻ' | 'ẽ' | 'ê' | 'ề' | 'ế' | 'ệ' | 'ể' | 'ễ' => {
                'e'
            }
            'È' | 'É' | 'Ẹ' | 'Ẻ' | 'Ẽ' | 'Ê' | 'Ề' | 'Ế' | 'Ệ' | 'Ể' | 'Ễ' => {
                'E'
            }
            'ì' | 'í' | 'ị' | 'ỉ' | 'ĩ' => 'i',
            'Ì' | 'Í' | 'Ị' | 'Ỉ' | 'Ĩ' => 'I',
            'ò' | 'ó' | 'ọ' | 'ỏ' | 'õ' | 'ô' | 'ồ' | 'ố' | 'ộ' | 'ổ' | 'ỗ' | 'ơ' | 'ờ' | 'ớ'
            | 'ợ' | 'ở' | 'ỡ' => 'o',
            'Ò' | 'Ó' | 'Ọ' | 'Ỏ' | 'Õ' | 'Ô' | 'Ồ' | 'Ố' | 'Ộ' | 'Ổ' | 'Ỗ' | 'Ơ' | 'Ờ' | 'Ớ'
            | 'Ợ' | 'Ở' | 'Ỡ' => 'O',
            'ù' | 'ú' | 'ụ' | 'ủ' | 'ũ' | 'ư' | 'ừ' | 'ứ' | 'ự' | 'ử' | 'ữ' => {
                'u'
            }
            'Ù' | 'Ú' | 'Ụ' | 'Ủ' | 'Ũ' | 'Ư' | 'Ừ' | 'Ứ' | 'Ự' | 'Ử' | 'Ữ' => {
                'U'
            }
            'ỳ' | 'ý' | 'ỵ' | 'ỷ' | 'ỹ' => 'y',
            'Ỳ' | 'Ý' | 'Ỵ' | 'Ỷ' | 'Ỹ' => 'Y',
            'đ' => 'd',
            'Đ' => 'D',
            '•' => '-',
            '–' | '—' => '-',
            '“' | '”' => '"',
            '‘' | '’' => '\'',
            c if c.is_ascii() && (c as u32) >= 0x20 => c,
            _ => ' ',
        };
        match mapped {
            '(' => out.push_str("\\("),
            ')' => out.push_str("\\)"),
            '\\' => out.push_str("\\\\"),
            c => out.push(c),
        }
    }
    out
}
