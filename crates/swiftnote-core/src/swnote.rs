//! Unified `.swnote` ZIP container format shared by Swift Note S (SNS) and Swift Note X (SNX).
//!
//! Layout inside `<document>.swnote`:
//! - `mimetype`                     (`Stored`: `application/vnd.swiftnote.document+zip`)
//! - `manifest.json`                (`Deflated`: document metadata, page order, PDF vault index, extensions)
//! - `pages/p_<id>.snpage`          (`Deflated`: per-page vector strokes, image refs, PDF page ref, extensions)
//! - `assets/pdf/<sha256>.pdf`      (`Stored`: verbatim original PDF, 0 recompression CPU, searchable text preserved)
//! - `assets/img/<sha256>.png`      (`Stored`: SHA-256 deduplicated lossless PNG assets)
//! - `thumbnail.png`                (`Stored`, optional fast OS/Recent preview)

use std::collections::{BTreeMap, HashSet};
use std::fs::File;
use std::io::{Read, Write};
use std::path::Path;
use std::sync::Arc;

use serde::{Deserialize, Serialize};
use zip::write::SimpleFileOptions;
use zip::{CompressionMethod, ZipArchive, ZipWriter};

use crate::{
    sha256_hex, write_atomic_with, Color, CoreError, Document, ImageEntity, ImageId, Page, PageId,
    PageSize, PaperTemplate, PdfAsset, PdfPageRef, ShapeEntity, Stroke, TextEntity,
};

pub const SWNOTE_FORMAT_VERSION: u32 = 1;
pub const SWNOTE_MIMETYPE: &str = "application/vnd.swiftnote.document+zip";

#[derive(Debug, Clone, Serialize, Deserialize)]
struct SwnotePdfEntry {
    sha256: String,
    filename: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
struct SwnoteManifest {
    format_version: u32,
    #[serde(default = "default_created_by")]
    created_by: String,
    title: String,
    page_gap: f64,
    page_order: Vec<u64>,
    #[serde(default)]
    pdf_assets: Vec<SwnotePdfEntry>,
    #[serde(flatten)]
    extensions: BTreeMap<String, serde_json::Value>,
}

fn default_created_by() -> String {
    "sns".to_string()
}

fn default_one_f32() -> f32 {
    1.0
}

#[derive(Debug, Clone, Serialize, Deserialize)]
struct SwnoteImageRef {
    id: ImageId,
    x: f64,
    y: f64,
    width: f64,
    height: f64,
    #[serde(default)]
    rotation_rad: f64,
    pixel_w: u32,
    pixel_h: u32,
    #[serde(default)]
    locked: bool,
    #[serde(default)]
    crop_left: f32,
    #[serde(default)]
    crop_top: f32,
    #[serde(default = "default_one_f32")]
    crop_right: f32,
    #[serde(default = "default_one_f32")]
    crop_bottom: f32,
    asset_sha256: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
struct SwnotePageFile {
    id: PageId,
    size: PageSize,
    background: Color,
    template: PaperTemplate,
    show_border_lines: bool,
    #[serde(default)]
    pdf_bg: Option<PdfPageRef>,
    strokes: Vec<Stroke>,
    #[serde(default)]
    images: Vec<SwnoteImageRef>,
    #[serde(default)]
    shapes: Vec<ShapeEntity>,
    #[serde(default)]
    texts: Vec<TextEntity>,
    #[serde(flatten)]
    extensions: BTreeMap<String, serde_json::Value>,
}

/// Saves `doc` atomically to a unified `.swnote` ZIP container (unique `.sntmp` -> `sync_all` -> `rename`).
pub fn save_swnote_atomic(
    doc: &Document,
    path: &Path,
    thumbnail_png: Option<&[u8]>,
) -> Result<(), CoreError> {
    write_atomic_with(
        path,
        |tmp_path| write_swnote_to_file(doc, tmp_path, thumbnail_png),
        |e| CoreError::Storage(format!("atomic swnote save failed: {e}")),
    )
}

fn write_swnote_to_file(
    doc: &Document,
    file_path: &Path,
    thumbnail_png: Option<&[u8]>,
) -> Result<(), CoreError> {
    let file = File::create(file_path)
        .map_err(|e| CoreError::Storage(format!("create swnote tmp failed: {e}")))?;
    let mut zip = ZipWriter::new(file);

    let stored = SimpleFileOptions::default().compression_method(CompressionMethod::Stored);
    let deflated = SimpleFileOptions::default().compression_method(CompressionMethod::Deflated);

    // 1. Uncompressed `mimetype` first (OpenDocument / EPUB / Krita ZIP best practice)
    zip.start_file("mimetype", stored)
        .map_err(|e| CoreError::Storage(format!("zip mimetype start: {e}")))?;
    zip.write_all(SWNOTE_MIMETYPE.as_bytes())
        .map_err(|e| CoreError::Storage(format!("zip mimetype write: {e}")))?;

    // 2. Collect referenced PDFs (prune unreferenced orphan PDFs so deleted PDF pages don't bloat files)
    let mut referenced_pdfs: HashSet<String> = HashSet::new();
    for p in doc.pages() {
        if let Some(ref pref) = p.pdf_bg {
            referenced_pdfs.insert(pref.asset_sha256.clone());
        }
    }

    let mut pdf_entries = Vec::new();
    for (sha, asset) in &doc.pdf_assets {
        if referenced_pdfs.contains(sha) {
            pdf_entries.push(SwnotePdfEntry {
                sha256: sha.clone(),
                filename: asset.filename.clone(),
            });
            let entry_name = format!("assets/pdf/{sha}.pdf");
            zip.start_file(&entry_name, stored)
                .map_err(|e| CoreError::Storage(format!("zip pdf start: {e}")))?;
            zip.write_all(&asset.bytes)
                .map_err(|e| CoreError::Storage(format!("zip pdf write: {e}")))?;
        }
    }

    // 3. Write deduplicated PNG images + per-page `.snpage` vector shards
    let mut written_imgs: HashSet<String> = HashSet::new();
    let mut page_order = Vec::with_capacity(doc.pages().len());

    for page in doc.pages() {
        page_order.push(page.id.0);
        let mut img_refs = Vec::with_capacity(page.images().len());
        for img in page.images() {
            let sha = sha256_hex(&img.png_bytes);
            if written_imgs.insert(sha.clone()) {
                let entry_name = format!("assets/img/{sha}.png");
                zip.start_file(&entry_name, stored)
                    .map_err(|e| CoreError::Storage(format!("zip img start: {e}")))?;
                zip.write_all(&img.png_bytes)
                    .map_err(|e| CoreError::Storage(format!("zip img write: {e}")))?;
            }
            img_refs.push(SwnoteImageRef {
                id: img.id,
                x: img.x,
                y: img.y,
                width: img.width,
                height: img.height,
                rotation_rad: img.rotation_rad,
                pixel_w: img.pixel_w,
                pixel_h: img.pixel_h,
                locked: img.locked,
                crop_left: img.crop_left,
                crop_top: img.crop_top,
                crop_right: img.crop_right,
                crop_bottom: img.crop_bottom,
                asset_sha256: sha,
            });
        }

        let page_file = SwnotePageFile {
            id: page.id,
            size: page.size,
            background: page.background,
            template: page.template,
            show_border_lines: page.show_border_lines,
            pdf_bg: page.pdf_bg.clone(),
            strokes: page.strokes_in_order().cloned().collect(),
            images: img_refs,
            shapes: page.shapes().to_vec(),
            texts: page.texts().to_vec(),
            extensions: page.extensions.clone(),
        };
        let page_json = serde_json::to_vec(&page_file)
            .map_err(|e| CoreError::Storage(format!("serialize snpage: {e}")))?;
        let page_name = format!("pages/p_{}.snpage", page.id.0);
        zip.start_file(&page_name, deflated)
            .map_err(|e| CoreError::Storage(format!("zip snpage start: {e}")))?;
        zip.write_all(&page_json)
            .map_err(|e| CoreError::Storage(format!("zip snpage write: {e}")))?;
    }

    // 4. Manifest
    let manifest = SwnoteManifest {
        format_version: SWNOTE_FORMAT_VERSION,
        created_by: "sns".to_string(),
        title: doc.title.clone(),
        page_gap: doc.page_gap,
        page_order,
        pdf_assets: pdf_entries,
        extensions: doc.extensions.clone(),
    };
    let manifest_json = serde_json::to_vec_pretty(&manifest)
        .map_err(|e| CoreError::Storage(format!("serialize manifest: {e}")))?;
    zip.start_file("manifest.json", deflated)
        .map_err(|e| CoreError::Storage(format!("zip manifest start: {e}")))?;
    zip.write_all(&manifest_json)
        .map_err(|e| CoreError::Storage(format!("zip manifest write: {e}")))?;

    // 5. Optional fast preview thumbnail
    if let Some(thumb) = thumbnail_png {
        if !thumb.is_empty() {
            zip.start_file("thumbnail.png", stored)
                .map_err(|e| CoreError::Storage(format!("zip thumb start: {e}")))?;
            zip.write_all(thumb)
                .map_err(|e| CoreError::Storage(format!("zip thumb write: {e}")))?;
        }
    }

    let file = zip
        .finish()
        .map_err(|e| CoreError::Storage(format!("zip finish: {e}")))?;
    file.sync_all()
        .map_err(|e| CoreError::Storage(format!("fsync swnote failed: {e}")))?;
    Ok(())
}

/// Loads a unified `.swnote` ZIP container into a `Document`, preserving embedded PDFs & extensions.
pub fn load_swnote(path: &Path) -> Result<Document, CoreError> {
    let file =
        File::open(path).map_err(|e| CoreError::Storage(format!("open swnote failed: {e}")))?;
    let mut archive = ZipArchive::new(file)
        .map_err(|e| CoreError::Storage(format!("invalid swnote zip archive: {e}")))?;

    // 1. Read manifest.json
    let manifest: SwnoteManifest = {
        let mut mf = archive
            .by_name("manifest.json")
            .map_err(|e| CoreError::Storage(format!("missing manifest.json: {e}")))?;
        let mut buf = Vec::new();
        mf.read_to_end(&mut buf)
            .map_err(|e| CoreError::Storage(format!("read manifest.json: {e}")))?;
        serde_json::from_slice(&buf)
            .map_err(|e| CoreError::Storage(format!("parse manifest.json: {e}")))?
    };

    // 2. Load embedded raw PDFs into Arc<[u8]> vault (zero-copy sharing; fail loudly if corrupt/missing!)
    let mut pdf_assets: BTreeMap<String, PdfAsset> = BTreeMap::new();
    for entry in &manifest.pdf_assets {
        let zip_name = format!("assets/pdf/{}.pdf", entry.sha256);
        let mut pf = archive.by_name(&zip_name).map_err(|e| {
            CoreError::Storage(format!("missing embedded pdf asset {zip_name}: {e}"))
        })?;
        let mut bytes = Vec::with_capacity(pf.size() as usize);
        pf.read_to_end(&mut bytes)
            .map_err(|e| CoreError::Storage(format!("read embedded pdf {zip_name}: {e}")))?;
        if bytes.is_empty() {
            return Err(CoreError::Storage(format!(
                "empty embedded pdf asset {zip_name}"
            )));
        }
        pdf_assets.insert(
            entry.sha256.clone(),
            PdfAsset {
                sha256: entry.sha256.clone(),
                filename: entry.filename.clone(),
                bytes: Arc::from(bytes.into_boxed_slice()),
            },
        );
    }

    // 3. Cache image blobs lazily by SHA-256 while reading pages
    let mut img_cache: BTreeMap<String, Vec<u8>> = BTreeMap::new();
    let mut pages = Vec::with_capacity(manifest.page_order.len());

    for page_id_num in &manifest.page_order {
        let entry_name = format!("pages/p_{page_id_num}.snpage");
        let pf: SwnotePageFile = {
            let mut zf = archive
                .by_name(&entry_name)
                .map_err(|e| CoreError::Storage(format!("missing page shard {entry_name}: {e}")))?;
            let mut buf = Vec::new();
            zf.read_to_end(&mut buf)
                .map_err(|e| CoreError::Storage(format!("read page shard {entry_name}: {e}")))?;
            serde_json::from_slice(&buf)
                .map_err(|e| CoreError::Storage(format!("parse page shard {entry_name}: {e}")))?
        };

        let mut page = Page::new(pf.id, pf.size);
        page.background = pf.background;
        page.template = pf.template;
        page.show_border_lines = pf.show_border_lines;
        page.pdf_bg = pf.pdf_bg;
        page.extensions = pf.extensions;

        for stroke in pf.strokes {
            page.insert_stroke(stroke);
        }
        for img_ref in pf.images {
            let png_bytes = if let Some(cached) = img_cache.get(&img_ref.asset_sha256) {
                cached.clone()
            } else {
                let img_entry = format!("assets/img/{}.png", img_ref.asset_sha256);
                let mut izf = archive.by_name(&img_entry).map_err(|e| {
                    CoreError::Storage(format!("missing image asset {img_entry}: {e}"))
                })?;
                let mut loaded = Vec::with_capacity(izf.size() as usize);
                izf.read_to_end(&mut loaded).map_err(|e| {
                    CoreError::Storage(format!("read image asset {img_entry}: {e}"))
                })?;
                if loaded.is_empty() {
                    return Err(CoreError::Storage(format!("empty image asset {img_entry}")));
                }
                img_cache.insert(img_ref.asset_sha256.clone(), loaded.clone());
                loaded
            };
            page.insert_image(ImageEntity {
                id: img_ref.id,
                x: img_ref.x,
                y: img_ref.y,
                width: img_ref.width,
                height: img_ref.height,
                rotation_rad: img_ref.rotation_rad,
                pixel_w: img_ref.pixel_w,
                pixel_h: img_ref.pixel_h,
                png_bytes,
                locked: img_ref.locked,
                crop_left: img_ref.crop_left,
                crop_top: img_ref.crop_top,
                crop_right: img_ref.crop_right,
                crop_bottom: img_ref.crop_bottom,
            });
        }
        for shape in pf.shapes {
            page.insert_shape(shape);
        }
        for text in pf.texts {
            page.insert_text(text);
        }
        pages.push(page);
    }

    let mut doc = Document::from_pages(manifest.title, manifest.page_gap, pages);
    doc.pdf_assets = pdf_assets;
    doc.extensions = manifest.extensions;
    Ok(doc)
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use crate::{BrushKind, BrushStyle, StrokePoint};

    #[test]
    fn swnote_atomic_roundtrip_preserves_pdf_vault_strokes_images_and_snx_extensions() {
        let tmp = std::env::temp_dir().join("swiftnote_v06_test.swnote");
        let _ = std::fs::remove_file(&tmp);

        let mut doc = Document::new("Calculus Notes");
        doc.extensions.insert(
            "snx".to_string(),
            serde_json::json!({"folder": "Semester 1", "pinned": true}),
        );

        let fake_pdf = b"%PDF-1.4\n1 0 obj <<>> endobj\n%%EOF\n".to_vec();
        let pdf_sha = doc.embed_pdf_asset("lecture01.pdf", fake_pdf.clone());

        let p1_id = doc.pages()[0].id;
        {
            let p1 = doc.page_mut(p1_id).unwrap();
            p1.template = PaperTemplate::Dotted { spacing_px: 28.0 };
            p1.pdf_bg = Some(PdfPageRef {
                asset_sha256: pdf_sha.clone(),
                page_index: 0,
            });
            p1.extensions.insert(
                "snx_shapes".to_string(),
                serde_json::json!([{"kind": "axis", "x": 100}]),
            );
            let sid = p1.alloc_stroke_id();
            let stroke = Stroke::new(
                sid,
                BrushStyle::new(BrushKind::Pen, Color::BLUE, 1.1, 0.65),
                vec![
                    StrokePoint::simple(12.0, 24.0, 0.5),
                    StrokePoint::simple(96.0, 140.0, 0.8),
                ],
            )
            .unwrap();
            p1.insert_stroke(stroke);

            let iid = p1.alloc_image_id();
            p1.insert_image(ImageEntity {
                id: iid,
                x: 40.0,
                y: 50.0,
                width: 120.0,
                height: 80.0,
                rotation_rad: 0.0,
                pixel_w: 240,
                pixel_h: 160,
                png_bytes: vec![137, 80, 78, 71, 13, 10, 26, 10, 1, 2, 3, 4],
                locked: false,
                crop_left: 0.1,
                crop_top: 0.2,
                crop_right: 0.9,
                crop_bottom: 0.85,
            });
            let sh_id = p1.alloc_shape_id();
            let mut cube =
                crate::ShapeEntity::new(sh_id, crate::ShapeKind::Cube3D, 180.0, 60.0, 120.0, 120.0);
            cube.param_x = 0.32;
            p1.insert_shape(cube);
            let tx_id = p1.alloc_text_id();
            let mut tb = crate::TextEntity::new(tx_id, 60.0, 200.0, 240.0, 48.0, Color::BLACK);
            tb.text = "Xin chào Toán học 3D!".to_string();
            tb.bold = true;
            p1.insert_text(tb);
        }
        let p2_id = doc.add_page();
        doc.page_mut(p2_id).unwrap().pdf_bg = Some(PdfPageRef {
            asset_sha256: pdf_sha.clone(),
            page_index: 1,
        });

        save_swnote_atomic(&doc, &tmp, Some(&[1, 2, 3, 4])).unwrap();
        assert!(!tmp.with_extension("swnote.tmp").exists());

        let loaded = load_swnote(&tmp).unwrap();
        assert_eq!(loaded.title, "Calculus Notes");
        assert_eq!(loaded.pages().len(), 2);
        assert_eq!(
            loaded.extensions.get("snx"),
            Some(&serde_json::json!({"folder": "Semester 1", "pinned": true}))
        );
        let asset = loaded.pdf_asset(&pdf_sha).unwrap();
        assert_eq!(asset.filename, "lecture01.pdf");
        assert_eq!(asset.bytes.as_ref(), fake_pdf.as_slice());

        let lp1 = loaded.page(p1_id).unwrap();
        assert_eq!(lp1.stroke_count(), 1);
        assert_eq!(lp1.images().len(), 1);
        assert!((lp1.images()[0].crop_left - 0.1).abs() < 1e-5);
        assert!((lp1.images()[0].crop_bottom - 0.85).abs() < 1e-5);
        assert_eq!(lp1.shapes().len(), 1);
        assert_eq!(lp1.shapes()[0].kind, crate::ShapeKind::Cube3D);
        assert_eq!(lp1.texts().len(), 1);
        assert_eq!(lp1.texts()[0].text, "Xin chào Toán học 3D!");
        assert_eq!(
            lp1.pdf_bg,
            Some(PdfPageRef {
                asset_sha256: pdf_sha,
                page_index: 0,
            })
        );
        assert!(lp1.extensions.contains_key("snx_shapes"));

        let _ = std::fs::remove_file(&tmp);
    }

    #[test]
    fn swnote_prunes_unreferenced_orphan_pdf_assets() {
        let tmp = std::env::temp_dir().join("swiftnote_orphan_pdf_test.swnote");
        let _ = std::fs::remove_file(&tmp);

        let mut doc = Document::new("No PDF Pages Left");
        let fake_pdf = b"%PDF-1.4\n1 0 obj <<>> endobj\n%%EOF\n".to_vec();
        let sha = doc.embed_pdf_asset("deleted.pdf", fake_pdf);
        // No page references `sha` via `pdf_bg`: save must prune it rather than bloat the archive.
        save_swnote_atomic(&doc, &tmp, None).unwrap();

        let loaded = load_swnote(&tmp).unwrap();
        assert!(
            loaded.pdf_asset(&sha).is_none(),
            "unreferenced orphan PDF must be pruned on save"
        );
        let _ = std::fs::remove_file(&tmp);
    }

    #[test]
    fn swnote_rejects_corrupt_or_missing_asset_entries() {
        let tmp_missing_pdf = std::env::temp_dir().join("swiftnote_missing_pdf.swnote");
        let tmp_missing_img = std::env::temp_dir().join("swiftnote_missing_img.swnote");
        let _ = std::fs::remove_file(&tmp_missing_pdf);
        let _ = std::fs::remove_file(&tmp_missing_img);

        let stored = SimpleFileOptions::default().compression_method(CompressionMethod::Stored);
        let deflated = SimpleFileOptions::default().compression_method(CompressionMethod::Deflated);

        // Case 1: manifest references a PDF entry that is absent from ZIP
        {
            let file = File::create(&tmp_missing_pdf).unwrap();
            let mut zip = ZipWriter::new(file);
            zip.start_file("mimetype", stored).unwrap();
            zip.write_all(SWNOTE_MIMETYPE.as_bytes()).unwrap();
            let manifest = SwnoteManifest {
                format_version: SWNOTE_FORMAT_VERSION,
                created_by: "sns".to_string(),
                title: "Broken PDF".to_string(),
                page_gap: 28.0,
                page_order: vec![1],
                pdf_assets: vec![SwnotePdfEntry {
                    sha256: "deadbeef".to_string(),
                    filename: "gone.pdf".to_string(),
                }],
                extensions: BTreeMap::new(),
            };
            zip.start_file("manifest.json", deflated).unwrap();
            zip.write_all(&serde_json::to_vec(&manifest).unwrap())
                .unwrap();
            zip.finish().unwrap();
        }
        let err_pdf = load_swnote(&tmp_missing_pdf).unwrap_err();
        assert!(
            err_pdf.to_string().contains("missing embedded pdf asset"),
            "unexpected error: {err_pdf}"
        );

        // Case 2: page shard references an image asset missing from ZIP
        {
            let file = File::create(&tmp_missing_img).unwrap();
            let mut zip = ZipWriter::new(file);
            zip.start_file("mimetype", stored).unwrap();
            zip.write_all(SWNOTE_MIMETYPE.as_bytes()).unwrap();
            let manifest = SwnoteManifest {
                format_version: SWNOTE_FORMAT_VERSION,
                created_by: "sns".to_string(),
                title: "Broken Img".to_string(),
                page_gap: 28.0,
                page_order: vec![1],
                pdf_assets: Vec::new(),
                extensions: BTreeMap::new(),
            };
            zip.start_file("manifest.json", deflated).unwrap();
            zip.write_all(&serde_json::to_vec(&manifest).unwrap())
                .unwrap();
            let pf = SwnotePageFile {
                id: PageId(1),
                size: PageSize::LETTER_PORTRAIT,
                background: Color::WHITE,
                template: PaperTemplate::Blank,
                show_border_lines: false,
                pdf_bg: None,
                strokes: Vec::new(),
                images: vec![SwnoteImageRef {
                    id: ImageId(1),
                    x: 0.0,
                    y: 0.0,
                    width: 100.0,
                    height: 100.0,
                    rotation_rad: 0.0,
                    pixel_w: 10,
                    pixel_h: 10,
                    locked: false,
                    crop_left: 0.0,
                    crop_top: 0.0,
                    crop_right: 1.0,
                    crop_bottom: 1.0,
                    asset_sha256: "missingimg".to_string(),
                }],
                shapes: Vec::new(),
                texts: Vec::new(),
                extensions: BTreeMap::new(),
            };
            zip.start_file("pages/p_1.snpage", deflated).unwrap();
            zip.write_all(&serde_json::to_vec(&pf).unwrap()).unwrap();
            zip.finish().unwrap();
        }
        let err_img = load_swnote(&tmp_missing_img).unwrap_err();
        assert!(
            err_img.to_string().contains("missing image asset"),
            "unexpected error: {err_img}"
        );

        let _ = std::fs::remove_file(&tmp_missing_pdf);
        let _ = std::fs::remove_file(&tmp_missing_img);
    }
}
