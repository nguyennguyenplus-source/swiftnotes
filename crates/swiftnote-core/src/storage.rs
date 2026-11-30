use std::fs::File;
use std::io::Write;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};
use std::time::Duration;

use serde::{Deserialize, Serialize};

use crate::{
    Color, Document, ImageEntity, Page, PageId, PageSize, PaperTemplate, ShapeEntity, Stroke,
    TextEntity,
};

static ATOMIC_TMP_SEQ: AtomicU64 = AtomicU64::new(0);

/// Atomically writes a file by writing to a unique sibling temp file (`<path>.<pid>.<seq>.sntmp`)
/// and renaming it into place with bounded retries for transient Windows sharing/AV locks.
///
/// Never truncates the destination file in-place: if the final rename fails, the existing target
/// file remains intact and the temp file is cleaned up.
pub fn write_atomic_with<E, F, M>(path: &Path, write_fn: F, map_io: M) -> Result<(), E>
where
    F: FnOnce(&Path) -> Result<(), E>,
    M: Fn(std::io::Error) -> E,
{
    if let Some(parent) = path.parent() {
        if !parent.as_os_str().is_empty() {
            std::fs::create_dir_all(parent).map_err(&map_io)?;
        }
    }

    let seq = ATOMIC_TMP_SEQ.fetch_add(1, Ordering::Relaxed);
    let pid = std::process::id();
    let mut tmp_os = path.as_os_str().to_os_string();
    tmp_os.push(format!(".{pid}.{seq}.sntmp"));
    let tmp_path = PathBuf::from(tmp_os);

    if let Err(err) = write_fn(&tmp_path) {
        let _ = std::fs::remove_file(&tmp_path);
        return Err(err);
    }

    const RETRY_DELAYS_MS: [u64; 6] = [10, 20, 40, 80, 120, 150];
    let mut last_err: Option<std::io::Error> = None;
    for (attempt, delay_ms) in std::iter::once(0_u64).chain(RETRY_DELAYS_MS).enumerate() {
        if attempt > 0 {
            std::thread::sleep(Duration::from_millis(delay_ms));
        }
        match std::fs::rename(&tmp_path, path) {
            Ok(()) => return Ok(()),
            Err(e) => {
                let retryable = e.kind() == std::io::ErrorKind::PermissionDenied
                    || matches!(e.raw_os_error(), Some(5 | 32));
                last_err = Some(e);
                if !retryable {
                    break;
                }
            }
        }
    }

    let _ = std::fs::remove_file(&tmp_path);
    Err(map_io(last_err.unwrap_or_else(|| {
        std::io::Error::other("atomic rename failed")
    })))
}

/// Atomically writes `bytes` to `path` with `sync_all()` durability before rename.
pub fn write_atomic_bytes(path: &Path, bytes: &[u8]) -> Result<(), std::io::Error> {
    write_atomic_with(
        path,
        |tmp_path| {
            let mut file = File::create(tmp_path)?;
            file.write_all(bytes)?;
            file.sync_all()?;
            Ok(())
        },
        |e| e,
    )
}

/// Current Swift Note document serialization schema version.
pub const FORMAT_VERSION: u32 = 1;

/// Ancillary PNG chunk type storing zlib-compressed JSON vector note data inside standard `.png`
/// files (following Scrble Ink's open self-contained image+vector philosophy).
pub const PNG_VECTOR_CHUNK_TYPE: [u8; 4] = *b"swNK";

/// Serializable snapshot of a single page.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct PageSnapshot {
    pub id: PageId,
    pub size: PageSize,
    pub background: Color,
    pub template: PaperTemplate,
    pub show_border_lines: bool,
    pub strokes: Vec<Stroke>,
    #[serde(default)]
    pub images: Vec<ImageEntity>,
    #[serde(default)]
    pub shapes: Vec<ShapeEntity>,
    #[serde(default)]
    pub texts: Vec<TextEntity>,
}

/// Serializable snapshot of an entire multi-page Swift Note document.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct DocumentSnapshot {
    pub version: u32,
    pub title: String,
    pub page_gap: f64,
    pub pages: Vec<PageSnapshot>,
}

impl DocumentSnapshot {
    #[must_use]
    pub fn from_document(doc: &Document) -> Self {
        let pages = doc
            .pages()
            .iter()
            .map(|p| PageSnapshot {
                id: p.id,
                size: p.size,
                background: p.background,
                template: p.template,
                show_border_lines: p.show_border_lines,
                strokes: p.strokes_in_order().cloned().collect(),
                images: p.images().to_vec(),
                shapes: p.shapes().to_vec(),
                texts: p.texts().to_vec(),
            })
            .collect();
        Self {
            version: FORMAT_VERSION,
            title: doc.title.clone(),
            page_gap: doc.page_gap,
            pages,
        }
    }

    #[must_use]
    pub fn into_document(self) -> Document {
        let pages: Vec<Page> = self
            .pages
            .into_iter()
            .map(|ps| {
                let mut page = Page::new(ps.id, ps.size);
                page.background = ps.background;
                page.template = ps.template;
                page.show_border_lines = ps.show_border_lines;
                for stroke in ps.strokes {
                    page.insert_stroke(stroke);
                }
                for image in ps.images {
                    page.insert_image(image);
                }
                for shape in ps.shapes {
                    page.insert_shape(shape);
                }
                for text in ps.texts {
                    page.insert_text(text);
                }
                page
            })
            .collect();
        Document::from_pages(self.title, self.page_gap, pages)
    }

    pub fn to_json_bytes(&self) -> Result<Vec<u8>, serde_json::Error> {
        serde_json::to_vec(self)
    }

    pub fn from_json_bytes(bytes: &[u8]) -> Result<Self, serde_json::Error> {
        serde_json::from_slice(bytes)
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use crate::{BrushKind, BrushStyle, StrokePoint};

    #[test]
    fn document_snapshot_roundtrips_pages_and_strokes() {
        let mut doc = Document::new("Lecture 1");
        let p1 = doc.pages()[0].id;
        let style = BrushStyle::new(BrushKind::Pen, Color::BLUE, 3.2, 0.7);
        {
            let page = doc.page_mut(p1).unwrap();
            page.background = Color::PAPER_CREAM;
            page.template = PaperTemplate::MathGrid { spacing_px: 24.0 };
            let sid = page.alloc_stroke_id();
            let stroke = Stroke::new(
                sid,
                style,
                vec![
                    StrokePoint::simple(10.0, 20.0, 0.4),
                    StrokePoint::simple(50.0, 80.0, 0.9),
                ],
            )
            .unwrap();
            page.insert_stroke(stroke);
        }
        let _p2 = doc.add_page();

        let snap = DocumentSnapshot::from_document(&doc);
        let bytes = snap.to_json_bytes().unwrap();
        let restored = DocumentSnapshot::from_json_bytes(&bytes)
            .unwrap()
            .into_document();

        assert_eq!(restored.title, "Lecture 1");
        assert_eq!(restored.pages().len(), 2);
        let rp1 = restored.page(p1).unwrap();
        assert_eq!(rp1.background, Color::PAPER_CREAM);
        assert_eq!(rp1.template, PaperTemplate::MathGrid { spacing_px: 24.0 });
        assert_eq!(rp1.stroke_count(), 1);
        assert_eq!(rp1.index.len(), 1);
    }

    #[test]
    fn write_atomic_bytes_handles_concurrent_writers_without_corruption() {
        let dir =
            std::env::temp_dir().join(format!("swiftnote_atomic_conc_{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        let target = dir.join("concurrent.dat");

        let handles: Vec<_> = (0..8_u8)
            .map(|tid| {
                let p = target.clone();
                std::thread::spawn(move || {
                    for iter in 0..15_u8 {
                        let byte = tid.wrapping_mul(17).wrapping_add(iter);
                        let payload = vec![byte; 4096];
                        write_atomic_bytes(&p, &payload).unwrap();
                    }
                })
            })
            .collect();

        for h in handles {
            h.join().unwrap();
        }

        let final_bytes = std::fs::read(&target).unwrap();
        assert_eq!(final_bytes.len(), 4096);
        assert!(
            final_bytes.iter().all(|&b| b == final_bytes[0]),
            "atomic write must never interleave partial payloads"
        );
        let leftover_tmp = std::fs::read_dir(&dir)
            .unwrap()
            .filter_map(Result::ok)
            .filter(|e| e.file_name().to_string_lossy().ends_with(".sntmp"))
            .count();
        assert_eq!(leftover_tmp, 0, "no temporary .sntmp files should remain");
        let _ = std::fs::remove_dir_all(&dir);
    }
}
