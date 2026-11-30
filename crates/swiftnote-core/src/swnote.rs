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
use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::{SystemTime, UNIX_EPOCH};

use flate2::read::DeflateDecoder;
use flate2::write::DeflateEncoder;
use flate2::Compression;
use serde::{Deserialize, Serialize};
use zip::write::SimpleFileOptions;
use zip::{CompressionMethod, ZipArchive, ZipWriter};

use crate::crypto::{CryptoHeader, VaultKeySession, CRYPTO_HEADER_ENTRY};
use crate::{
    sha256_hex, write_atomic_with, AudioClip, Color, CoreError, Document, ImageEntity, ImageId,
    Page, PageId, PageSize, PaperTemplate, PdfAsset, PdfPageRef, ShapeEntity, Stroke,
    StrokeAudioLink, TextEntity,
};

pub const SWNOTE_FORMAT_VERSION: u32 = 1;
pub const SWNOTE_MIMETYPE: &str = "application/vnd.swiftnote.document+zip";

#[derive(Debug, Clone, Serialize, Deserialize)]
struct SwnotePdfEntry {
    sha256: String,
    filename: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
struct SwnoteAudioEntry {
    id: String,
    label: String,
    sha256: String,
    started_at_ms: u64,
    duration_ms: u64,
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
    #[serde(default)]
    audio_clips: Vec<SwnoteAudioEntry>,
    #[serde(default)]
    audio_links: Vec<StrokeAudioLink>,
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

/// Lightweight metadata fingerprint of a `.swnote` file on disk for cloud conflict detection.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct FileFingerprint {
    pub len: u64,
    pub modified_ms: u64,
}

impl FileFingerprint {
    #[must_use]
    pub fn capture(path: &Path) -> Option<Self> {
        let meta = std::fs::metadata(path).ok()?;
        let modified_ms = meta
            .modified()
            .ok()
            .and_then(|t| t.duration_since(UNIX_EPOCH).ok())
            .map_or(0, |d| d.as_millis() as u64);
        Some(Self {
            len: meta.len(),
            modified_ms,
        })
    }
}

/// Outcome of a cloud-safe atomic `.swnote` save.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum SaveOutcome {
    /// Saved cleanly to the requested destination path.
    Saved {
        path: PathBuf,
        fingerprint: Option<FileFingerprint>,
    },
    /// External cloud modification detected (e.g. OneDrive / Google Drive synced from another PC);
    /// saved to a non-destructive conflict sibling path instead of overwriting remote edits.
    SavedConflictCopy {
        path: PathBuf,
        fingerprint: Option<FileFingerprint>,
    },
}

/// Streaming header-only summary of a `.swnote` file (never loads strokes or embedded PDFs).
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SwnoteSummary {
    pub title: String,
    pub page_count: u32,
    pub encrypted: bool,
    pub has_pdf: bool,
}

/// Fast O(1) check whether a `.swnote` file is E2EE encrypted (checks for `crypto_header.json`).
pub fn is_swnote_encrypted(path: &Path) -> Result<bool, CoreError> {
    let file =
        File::open(path).map_err(|e| CoreError::Storage(format!("open swnote failed: {e}")))?;
    let mut archive = ZipArchive::new(file)
        .map_err(|e| CoreError::Storage(format!("invalid swnote zip archive: {e}")))?;
    let encrypted = archive.by_name(CRYPTO_HEADER_ENTRY).is_ok();
    Ok(encrypted)
}

/// Reads lightweight metadata from a `.swnote` file without loading strokes, images, or PDFs.
pub fn read_swnote_summary(path: &Path) -> Result<SwnoteSummary, CoreError> {
    let file =
        File::open(path).map_err(|e| CoreError::Storage(format!("open swnote failed: {e}")))?;
    let mut archive = ZipArchive::new(file)
        .map_err(|e| CoreError::Storage(format!("invalid swnote zip archive: {e}")))?;

    if archive.by_name(CRYPTO_HEADER_ENTRY).is_ok() {
        let mut page_count: u32 = 0;
        let mut has_pdf = false;
        for i in 0..archive.len() {
            if let Ok(entry) = archive.by_index_raw(i) {
                let name = entry.name();
                if name.starts_with("pages/") && name.ends_with(".snpage.enc") {
                    page_count = page_count.saturating_add(1);
                } else if name.starts_with("assets/pdf/") && name.ends_with(".pdf.enc") {
                    has_pdf = true;
                }
            }
        }
        let stem = path
            .file_stem()
            .and_then(|s| s.to_str())
            .unwrap_or("Encrypted Note")
            .to_string();
        return Ok(SwnoteSummary {
            title: stem,
            page_count: page_count.max(1),
            encrypted: true,
            has_pdf,
        });
    }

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

    Ok(SwnoteSummary {
        title: manifest.title,
        page_count: manifest.page_order.len() as u32,
        encrypted: false,
        has_pdf: !manifest.pdf_assets.is_empty(),
    })
}

/// Saves `doc` atomically to a unified `.swnote` ZIP container (unique `.sntmp` -> `sync_all` -> `rename`).
pub fn save_swnote_atomic(
    doc: &Document,
    path: &Path,
    thumbnail_png: Option<&[u8]>,
) -> Result<(), CoreError> {
    save_swnote_maybe_encrypted_atomic(doc, path, thumbnail_png, None)
}

/// Saves `doc` atomically using Per-Shard Zero-Knowledge E2EE (`VaultKeySession`).
pub fn save_swnote_encrypted_atomic(
    doc: &Document,
    path: &Path,
    session: &VaultKeySession,
) -> Result<(), CoreError> {
    save_swnote_maybe_encrypted_atomic(doc, path, None, Some(session))
}

/// Saves `doc` atomically with optional E2EE session.
pub fn save_swnote_maybe_encrypted_atomic(
    doc: &Document,
    path: &Path,
    thumbnail_png: Option<&[u8]>,
    session: Option<&VaultKeySession>,
) -> Result<(), CoreError> {
    write_atomic_with(
        path,
        |tmp_path| write_swnote_to_file(doc, tmp_path, thumbnail_png, session),
        |e| CoreError::Storage(format!("atomic swnote save failed: {e}")),
    )
}

/// Cloud-conflict-safe atomic save for OneDrive / Google Drive / Syncthing vaults.
///
/// If `conflict_safe` is enabled and `expected_fp` no longer matches the file on disk (indicating
/// another device synced changes while this note was open), writes to a sibling conflict copy
/// instead of silently overwriting the remote edits.
pub fn save_swnote_cloud_safe(
    doc: &Document,
    path: &Path,
    thumbnail_png: Option<&[u8]>,
    session: Option<&VaultKeySession>,
    expected_fp: Option<FileFingerprint>,
    conflict_safe: bool,
) -> Result<SaveOutcome, CoreError> {
    if conflict_safe {
        if let (Some(expected), Some(actual)) = (expected_fp, FileFingerprint::capture(path)) {
            if actual != expected {
                let conflict_path = make_conflict_sibling_path(path);
                save_swnote_maybe_encrypted_atomic(doc, &conflict_path, thumbnail_png, session)?;
                let fp = FileFingerprint::capture(&conflict_path);
                return Ok(SaveOutcome::SavedConflictCopy {
                    path: conflict_path,
                    fingerprint: fp,
                });
            }
        }
    }
    save_swnote_maybe_encrypted_atomic(doc, path, thumbnail_png, session)?;
    let fp = FileFingerprint::capture(path);
    Ok(SaveOutcome::Saved {
        path: path.to_path_buf(),
        fingerprint: fp,
    })
}

fn make_conflict_sibling_path(path: &Path) -> PathBuf {
    let parent = path.parent().unwrap_or_else(|| Path::new("."));
    let stem = path.file_stem().and_then(|s| s.to_str()).unwrap_or("note");
    let ext = path
        .extension()
        .and_then(|s| s.to_str())
        .unwrap_or("swnote");
    let secs = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map_or(0, |d| d.as_secs());
    let mut candidate = parent.join(format!("{stem} (Conflict {secs}).{ext}"));
    let mut seq = 1u32;
    while candidate.exists() && seq < 1000 {
        candidate = parent.join(format!("{stem} (Conflict {secs}-{seq}).{ext}"));
        seq += 1;
    }
    candidate
}

fn deflate_bytes(raw: &[u8]) -> Result<Vec<u8>, CoreError> {
    let mut enc = DeflateEncoder::new(Vec::new(), Compression::default());
    enc.write_all(raw)
        .map_err(|e| CoreError::Storage(format!("deflate write: {e}")))?;
    enc.finish()
        .map_err(|e| CoreError::Storage(format!("deflate finish: {e}")))
}

fn inflate_bytes(compressed: &[u8]) -> Result<Vec<u8>, CoreError> {
    let mut dec = DeflateDecoder::new(compressed);
    let mut out = Vec::new();
    dec.read_to_end(&mut out)
        .map_err(|e| CoreError::Storage(format!("inflate failed: {e}")))?;
    Ok(out)
}

fn write_swnote_to_file(
    doc: &Document,
    file_path: &Path,
    thumbnail_png: Option<&[u8]>,
    session: Option<&VaultKeySession>,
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

    // 1b. If E2EE enabled, write unencrypted `crypto_header.json` (contains zero plaintext note data)
    if let Some(sess) = session {
        let header_json = serde_json::to_vec_pretty(sess.header())
            .map_err(|e| CoreError::Storage(format!("serialize crypto header: {e}")))?;
        zip.start_file(CRYPTO_HEADER_ENTRY, stored)
            .map_err(|e| CoreError::Storage(format!("zip crypto header start: {e}")))?;
        zip.write_all(&header_json)
            .map_err(|e| CoreError::Storage(format!("zip crypto header write: {e}")))?;
    }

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
            let logical_name = format!("assets/pdf/{sha}.pdf");
            if let Some(sess) = session {
                let enc_name = format!("{logical_name}.enc");
                let cache_key = format!("pdf:{sha}");
                let ct = sess.encrypt_or_reuse_asset(&cache_key, &logical_name, &asset.bytes)?;
                zip.start_file(&enc_name, stored)
                    .map_err(|e| CoreError::Storage(format!("zip enc pdf start: {e}")))?;
                zip.write_all(&ct)
                    .map_err(|e| CoreError::Storage(format!("zip enc pdf write: {e}")))?;
            } else {
                zip.start_file(&logical_name, stored)
                    .map_err(|e| CoreError::Storage(format!("zip pdf start: {e}")))?;
                zip.write_all(&asset.bytes)
                    .map_err(|e| CoreError::Storage(format!("zip pdf write: {e}")))?;
            }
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
                let logical_name = format!("assets/img/{sha}.png");
                if let Some(sess) = session {
                    let enc_name = format!("{logical_name}.enc");
                    let cache_key = format!("img:{sha}");
                    let ct =
                        sess.encrypt_or_reuse_asset(&cache_key, &logical_name, &img.png_bytes)?;
                    zip.start_file(&enc_name, stored)
                        .map_err(|e| CoreError::Storage(format!("zip enc img start: {e}")))?;
                    zip.write_all(&ct)
                        .map_err(|e| CoreError::Storage(format!("zip enc img write: {e}")))?;
                } else {
                    zip.start_file(&logical_name, stored)
                        .map_err(|e| CoreError::Storage(format!("zip img start: {e}")))?;
                    zip.write_all(&img.png_bytes)
                        .map_err(|e| CoreError::Storage(format!("zip img write: {e}")))?;
                }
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
        let logical_page = format!("pages/p_{}.snpage", page.id.0);
        if let Some(sess) = session {
            let compressed = deflate_bytes(&page_json)?;
            let ct = sess.encrypt_entry(&logical_page, &compressed)?;
            let enc_page = format!("{logical_page}.enc");
            zip.start_file(&enc_page, stored)
                .map_err(|e| CoreError::Storage(format!("zip enc snpage start: {e}")))?;
            zip.write_all(&ct)
                .map_err(|e| CoreError::Storage(format!("zip enc snpage write: {e}")))?;
        } else {
            zip.start_file(&logical_page, deflated)
                .map_err(|e| CoreError::Storage(format!("zip snpage start: {e}")))?;
            zip.write_all(&page_json)
                .map_err(|e| CoreError::Storage(format!("zip snpage write: {e}")))?;
        }
    }

    // 2b. Write embedded Audio Sync-to-Ink WAV clips (compressed or encrypted-cached under E2EE!)
    let mut audio_entries = Vec::with_capacity(doc.audio_clips.len());
    let mut written_audio: HashSet<String> = HashSet::new();
    for clip in &doc.audio_clips {
        audio_entries.push(SwnoteAudioEntry {
            id: clip.id.clone(),
            label: clip.label.clone(),
            sha256: clip.sha256.clone(),
            started_at_ms: clip.started_at_ms,
            duration_ms: clip.duration_ms,
        });
        if written_audio.insert(clip.sha256.clone()) {
            let logical_name = format!("assets/audio/{}.wav", clip.sha256);
            if let Some(sess) = session {
                let enc_name = format!("{logical_name}.enc");
                let cache_key = format!("audio:{}", clip.sha256);
                let ct = sess.encrypt_or_reuse_asset(&cache_key, &logical_name, &clip.wav_bytes)?;
                zip.start_file(&enc_name, stored)
                    .map_err(|e| CoreError::Storage(format!("zip enc audio start: {e}")))?;
                zip.write_all(&ct)
                    .map_err(|e| CoreError::Storage(format!("zip enc audio write: {e}")))?;
            } else {
                zip.start_file(&logical_name, deflated)
                    .map_err(|e| CoreError::Storage(format!("zip audio start: {e}")))?;
                zip.write_all(&clip.wav_bytes)
                    .map_err(|e| CoreError::Storage(format!("zip audio write: {e}")))?;
            }
        }
    }

    // 4. Manifest
    let manifest = SwnoteManifest {
        format_version: SWNOTE_FORMAT_VERSION,
        created_by: "sns".to_string(),
        title: doc.title.clone(),
        page_gap: doc.page_gap,
        page_order,
        pdf_assets: pdf_entries,
        audio_clips: audio_entries,
        audio_links: doc.audio_links.clone(),
        extensions: doc.extensions.clone(),
    };
    let manifest_json = serde_json::to_vec_pretty(&manifest)
        .map_err(|e| CoreError::Storage(format!("serialize manifest: {e}")))?;
    if let Some(sess) = session {
        let compressed = deflate_bytes(&manifest_json)?;
        let ct = sess.encrypt_entry("manifest.json", &compressed)?;
        zip.start_file("manifest.json.enc", stored)
            .map_err(|e| CoreError::Storage(format!("zip enc manifest start: {e}")))?;
        zip.write_all(&ct)
            .map_err(|e| CoreError::Storage(format!("zip enc manifest write: {e}")))?;
    } else {
        zip.start_file("manifest.json", deflated)
            .map_err(|e| CoreError::Storage(format!("zip manifest start: {e}")))?;
        zip.write_all(&manifest_json)
            .map_err(|e| CoreError::Storage(format!("zip manifest write: {e}")))?;

        // 5. Optional fast preview thumbnail (strictly omitted for E2EE notes for zero-knowledge privacy)
        if let Some(thumb) = thumbnail_png {
            if !thumb.is_empty() {
                zip.start_file("thumbnail.png", stored)
                    .map_err(|e| CoreError::Storage(format!("zip thumb start: {e}")))?;
                zip.write_all(thumb)
                    .map_err(|e| CoreError::Storage(format!("zip thumb write: {e}")))?;
            }
        }
    }

    let file = zip
        .finish()
        .map_err(|e| CoreError::Storage(format!("zip finish: {e}")))?;
    file.sync_all()
        .map_err(|e| CoreError::Storage(format!("fsync swnote failed: {e}")))?;
    Ok(())
}

/// Loads an unencrypted `.swnote` ZIP container into a `Document`.
/// Returns `Err(CoreError::EncryptedDocument)` if the file is E2EE encrypted.
pub fn load_swnote(path: &Path) -> Result<Document, CoreError> {
    let file =
        File::open(path).map_err(|e| CoreError::Storage(format!("open swnote failed: {e}")))?;
    let mut archive = ZipArchive::new(file)
        .map_err(|e| CoreError::Storage(format!("invalid swnote zip archive: {e}")))?;
    if archive.by_name(CRYPTO_HEADER_ENTRY).is_ok() {
        return Err(CoreError::EncryptedDocument);
    }
    read_swnote_from_archive(&mut archive, None)
}

/// Unlocks and loads an E2EE encrypted `.swnote` document using a passphrase.
pub fn load_swnote_with_passphrase(
    path: &Path,
    passphrase: &str,
) -> Result<(Document, VaultKeySession), CoreError> {
    let file =
        File::open(path).map_err(|e| CoreError::Storage(format!("open swnote failed: {e}")))?;
    let mut archive = ZipArchive::new(file)
        .map_err(|e| CoreError::Storage(format!("invalid swnote zip archive: {e}")))?;
    let header = read_crypto_header(&mut archive)?;
    let session = VaultKeySession::unlock_with_passphrase(header, passphrase)?;
    let doc = read_swnote_from_archive(&mut archive, Some(&session))?;
    Ok((doc, session))
}

/// Unlocks and loads an E2EE encrypted `.swnote` document using its Recovery Key.
pub fn load_swnote_with_recovery_key(
    path: &Path,
    recovery_key: &str,
) -> Result<(Document, VaultKeySession), CoreError> {
    let file =
        File::open(path).map_err(|e| CoreError::Storage(format!("open swnote failed: {e}")))?;
    let mut archive = ZipArchive::new(file)
        .map_err(|e| CoreError::Storage(format!("invalid swnote zip archive: {e}")))?;
    let header = read_crypto_header(&mut archive)?;
    let session = VaultKeySession::unlock_with_recovery_key(header, recovery_key)?;
    let doc = read_swnote_from_archive(&mut archive, Some(&session))?;
    Ok((doc, session))
}

fn read_crypto_header(archive: &mut ZipArchive<File>) -> Result<CryptoHeader, CoreError> {
    let mut hf = archive
        .by_name(CRYPTO_HEADER_ENTRY)
        .map_err(|e| CoreError::Storage(format!("missing {CRYPTO_HEADER_ENTRY}: {e}")))?;
    let mut buf = Vec::new();
    hf.read_to_end(&mut buf)
        .map_err(|e| CoreError::Storage(format!("read {CRYPTO_HEADER_ENTRY}: {e}")))?;
    serde_json::from_slice(&buf)
        .map_err(|e| CoreError::Storage(format!("parse {CRYPTO_HEADER_ENTRY}: {e}")))
}

fn read_swnote_from_archive(
    archive: &mut ZipArchive<File>,
    session: Option<&VaultKeySession>,
) -> Result<Document, CoreError> {
    // 1. Read manifest.json (or manifest.json.enc)
    let manifest: SwnoteManifest = if let Some(sess) = session {
        let mut mf = archive
            .by_name("manifest.json.enc")
            .map_err(|e| CoreError::Storage(format!("missing manifest.json.enc: {e}")))?;
        let mut ct = Vec::new();
        mf.read_to_end(&mut ct)
            .map_err(|e| CoreError::Storage(format!("read manifest.json.enc: {e}")))?;
        let compressed = sess.decrypt_entry("manifest.json", &ct)?;
        let raw = inflate_bytes(&compressed)?;
        serde_json::from_slice(&raw)
            .map_err(|e| CoreError::Storage(format!("parse manifest.json.enc: {e}")))?
    } else {
        let mut mf = archive
            .by_name("manifest.json")
            .map_err(|e| CoreError::Storage(format!("missing manifest.json: {e}")))?;
        let mut buf = Vec::new();
        mf.read_to_end(&mut buf)
            .map_err(|e| CoreError::Storage(format!("read manifest.json: {e}")))?;
        serde_json::from_slice(&buf)
            .map_err(|e| CoreError::Storage(format!("parse manifest.json: {e}")))?
    };

    // 2. Load embedded raw PDFs into Arc<[u8]> vault (zero-copy sharing; pre-populate ciphertext cache!)
    let mut pdf_assets: BTreeMap<String, PdfAsset> = BTreeMap::new();
    for entry in &manifest.pdf_assets {
        let logical_name = format!("assets/pdf/{}.pdf", entry.sha256);
        let bytes = if let Some(sess) = session {
            let zip_name = format!("{logical_name}.enc");
            let mut pf = archive.by_name(&zip_name).map_err(|e| {
                CoreError::Storage(format!("missing embedded pdf asset {zip_name}: {e}"))
            })?;
            let mut ct = Vec::with_capacity(pf.size() as usize);
            pf.read_to_end(&mut ct)
                .map_err(|e| CoreError::Storage(format!("read embedded pdf {zip_name}: {e}")))?;
            let plain = sess.decrypt_entry(&logical_name, &ct)?;
            sess.cache_encrypted_asset(format!("pdf:{}", entry.sha256), ct);
            plain
        } else {
            let mut pf = archive.by_name(&logical_name).map_err(|e| {
                CoreError::Storage(format!("missing embedded pdf asset {logical_name}: {e}"))
            })?;
            let mut raw = Vec::with_capacity(pf.size() as usize);
            pf.read_to_end(&mut raw).map_err(|e| {
                CoreError::Storage(format!("read embedded pdf {logical_name}: {e}"))
            })?;
            raw
        };
        if bytes.is_empty() {
            return Err(CoreError::Storage(format!(
                "empty embedded pdf asset {logical_name}"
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
        let logical_page = format!("pages/p_{page_id_num}.snpage");
        let pf: SwnotePageFile = if let Some(sess) = session {
            let entry_name = format!("{logical_page}.enc");
            let mut zf = archive
                .by_name(&entry_name)
                .map_err(|e| CoreError::Storage(format!("missing page shard {entry_name}: {e}")))?;
            let mut ct = Vec::new();
            zf.read_to_end(&mut ct)
                .map_err(|e| CoreError::Storage(format!("read page shard {entry_name}: {e}")))?;
            let compressed = sess.decrypt_entry(&logical_page, &ct)?;
            let raw = inflate_bytes(&compressed)?;
            serde_json::from_slice(&raw)
                .map_err(|e| CoreError::Storage(format!("parse page shard {entry_name}: {e}")))?
        } else {
            let mut zf = archive.by_name(&logical_page).map_err(|e| {
                CoreError::Storage(format!("missing page shard {logical_page}: {e}"))
            })?;
            let mut buf = Vec::new();
            zf.read_to_end(&mut buf)
                .map_err(|e| CoreError::Storage(format!("read page shard {logical_page}: {e}")))?;
            serde_json::from_slice(&buf)
                .map_err(|e| CoreError::Storage(format!("parse page shard {logical_page}: {e}")))?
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
                let logical_img = format!("assets/img/{}.png", img_ref.asset_sha256);
                let loaded = if let Some(sess) = session {
                    let img_entry = format!("{logical_img}.enc");
                    let mut izf = archive.by_name(&img_entry).map_err(|e| {
                        CoreError::Storage(format!("missing image asset {img_entry}: {e}"))
                    })?;
                    let mut ct = Vec::with_capacity(izf.size() as usize);
                    izf.read_to_end(&mut ct).map_err(|e| {
                        CoreError::Storage(format!("read image asset {img_entry}: {e}"))
                    })?;
                    let plain = sess.decrypt_entry(&logical_img, &ct)?;
                    sess.cache_encrypted_asset(format!("img:{}", img_ref.asset_sha256), ct);
                    plain
                } else {
                    let mut izf = archive.by_name(&logical_img).map_err(|e| {
                        CoreError::Storage(format!("missing image asset {logical_img}: {e}"))
                    })?;
                    let mut raw = Vec::with_capacity(izf.size() as usize);
                    izf.read_to_end(&mut raw).map_err(|e| {
                        CoreError::Storage(format!("read image asset {logical_img}: {e}"))
                    })?;
                    raw
                };
                if loaded.is_empty() {
                    return Err(CoreError::Storage(format!(
                        "empty image asset {logical_img}"
                    )));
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

    // 2b. Load embedded Audio Sync-to-Ink clips (if present)
    let mut audio_clips = Vec::with_capacity(manifest.audio_clips.len());
    for entry in &manifest.audio_clips {
        let logical_name = format!("assets/audio/{}.wav", entry.sha256);
        let loaded = if let Some(sess) = session {
            let zip_name = format!("{logical_name}.enc");
            if let Ok(mut af) = archive.by_name(&zip_name) {
                let mut ct = Vec::with_capacity(af.size() as usize);
                af.read_to_end(&mut ct)
                    .map_err(|e| CoreError::Storage(format!("read audio {zip_name}: {e}")))?;
                let plain = sess.decrypt_entry(&logical_name, &ct)?;
                sess.cache_encrypted_asset(format!("audio:{}", entry.sha256), ct);
                Some(plain)
            } else {
                None
            }
        } else if let Ok(mut af) = archive.by_name(&logical_name) {
            let mut raw = Vec::with_capacity(af.size() as usize);
            af.read_to_end(&mut raw)
                .map_err(|e| CoreError::Storage(format!("read audio {logical_name}: {e}")))?;
            Some(raw)
        } else {
            None
        };
        if let Some(wav_bytes) = loaded {
            audio_clips.push(AudioClip {
                id: entry.id.clone(),
                label: entry.label.clone(),
                sha256: entry.sha256.clone(),
                started_at_ms: entry.started_at_ms,
                duration_ms: entry.duration_ms,
                wav_bytes: Arc::from(wav_bytes.into_boxed_slice()),
            });
        }
    }

    let mut doc = Document::from_pages(manifest.title, manifest.page_gap, pages);
    doc.pdf_assets = pdf_assets;
    doc.audio_clips = audio_clips;
    doc.audio_links = manifest.audio_links;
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
                audio_clips: Vec::new(),
                audio_links: Vec::new(),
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
                audio_clips: Vec::new(),
                audio_links: Vec::new(),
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

    #[test]
    fn encrypted_swnote_roundtrip_hides_plaintext_and_supports_recovery_and_conflict_copy() {
        use crate::crypto::KdfParams;

        let tmp = std::env::temp_dir().join("swiftnote_v08_e2ee_test.swnote");
        let _ = std::fs::remove_file(&tmp);

        let mut doc = Document::new("Mật mã học nghiên cứu 2026");
        let fake_pdf =
            b"%PDF-1.4\n1 0 obj << /Title (Top Secret Paper) >> endobj\n%%EOF\n".to_vec();
        let pdf_sha = doc.embed_pdf_asset("secret_paper.pdf", fake_pdf.clone());
        let p1_id = doc.pages()[0].id;
        {
            let p1 = doc.page_mut(p1_id).unwrap();
            p1.pdf_bg = Some(PdfPageRef {
                asset_sha256: pdf_sha.clone(),
                page_index: 0,
            });
            let sid = p1.alloc_stroke_id();
            let stroke = Stroke::new(
                sid,
                BrushStyle::new(BrushKind::Pen, Color::BLUE, 1.2, 0.7),
                vec![
                    StrokePoint::simple(10.0, 20.0, 0.6),
                    StrokePoint::simple(80.0, 90.0, 0.8),
                ],
            )
            .unwrap();
            p1.insert_stroke(stroke);
        }

        let (session, recovery_key) =
            VaultKeySession::create_new_with_params("LabPass#2026", KdfParams::fast_for_tests())
                .unwrap();
        save_swnote_encrypted_atomic(&doc, &tmp, &session).unwrap();

        assert!(is_swnote_encrypted(&tmp).unwrap());
        let summary = read_swnote_summary(&tmp).unwrap();
        assert!(summary.encrypted);
        assert!(summary.has_pdf);
        assert_eq!(summary.page_count, 1);

        // Zero plaintext leak check: raw ZIP bytes must NOT contain title or PDF magic
        let raw_disk = std::fs::read(&tmp).unwrap();
        let raw_lossy = String::from_utf8_lossy(&raw_disk);
        assert!(!raw_lossy.contains("Top Secret Paper"));
        assert!(!raw_lossy.contains("secret_paper.pdf"));

        // Plain load_swnote must cleanly report EncryptedDocument
        assert!(matches!(
            load_swnote(&tmp),
            Err(CoreError::EncryptedDocument)
        ));

        // Wrong passphrase must fail
        assert!(matches!(
            load_swnote_with_passphrase(&tmp, "wrong-pass"),
            Err(CoreError::InvalidCredentials)
        ));

        // Unlock with passphrase restores everything bit-for-bit
        let (loaded, _sess2) = load_swnote_with_passphrase(&tmp, "LabPass#2026").unwrap();
        assert_eq!(loaded.title, "Mật mã học nghiên cứu 2026");
        assert_eq!(loaded.pages().len(), 1);
        assert_eq!(loaded.pages()[0].stroke_count(), 1);
        assert_eq!(
            loaded.pdf_assets.get(&pdf_sha).unwrap().bytes.as_ref(),
            fake_pdf.as_slice()
        );

        // Unlock with recovery key also works
        let (loaded_rec, sess_rec) = load_swnote_with_recovery_key(&tmp, &recovery_key).unwrap();
        assert_eq!(loaded_rec.title, doc.title);

        // Cloud conflict-safe save: simulate external modification by passing a stale fingerprint
        let stale_fp = FileFingerprint {
            len: 1,
            modified_ms: 1,
        };
        let outcome = save_swnote_cloud_safe(
            &loaded_rec,
            &tmp,
            None,
            Some(&sess_rec),
            Some(stale_fp),
            true,
        )
        .unwrap();
        match outcome {
            SaveOutcome::SavedConflictCopy {
                path: conflict_path,
                ..
            } => {
                assert!(conflict_path.exists());
                assert_ne!(conflict_path, tmp);
                assert!(is_swnote_encrypted(&conflict_path).unwrap());
                let _ = std::fs::remove_file(&conflict_path);
            }
            SaveOutcome::Saved { .. } => panic!("expected conflict copy on stale fingerprint"),
        }

        let _ = std::fs::remove_file(&tmp);
    }
}
