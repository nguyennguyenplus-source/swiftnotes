//! Fast streaming Notebook Library, Vietnamese accent-insensitive search, and Cloud Vault discovery.
//!
//! Designed for 0% idle CPU and minimal RAM: scans `.swnote`, `.xopp`, and `.pdf` files in the
//! user's configured Vault folder (Local, OneDrive, Google Drive, or any custom folder) by reading
//! only lightweight header/manifest metadata without loading stroke arrays or PDF bitmaps.

use std::collections::HashSet;
use std::path::{Path, PathBuf};
use std::time::UNIX_EPOCH;

use crate::read_swnote_summary;

/// Kind of cloud or local storage root detected on the user's machine.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum CloudProviderKind {
    Local = 0,
    OneDrive = 1,
    GoogleDrive = 2,
    Custom = 3,
}

/// A discovered local or cloud-synced Vault candidate folder.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct CloudFolderInfo {
    pub provider: CloudProviderKind,
    pub label: String,
    pub path: PathBuf,
}

/// Supported document formats indexed in the Notebook Library.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum LibraryDocKind {
    Swnote = 0,
    Pdf = 1,
    Xopp = 2,
}

/// Filter category for the Notebook Library UI.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum LibraryFilter {
    #[default]
    All = 0,
    Pinned = 1,
    Encrypted = 2,
    Pdf = 3,
}

/// Lightweight entry returned by `scan_library_folder`.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct LibraryEntry {
    pub path: PathBuf,
    pub title: String,
    pub kind: LibraryDocKind,
    pub page_count: u32,
    pub encrypted: bool,
    pub has_pdf: bool,
    pub pinned: bool,
    pub modified_unix_secs: u64,
    pub file_size_bytes: u64,
}

/// Folds Vietnamese diacritics (including `đ`/`Đ`, all tone & vowel marks) and common Latin
/// accents to lowercase ASCII for instant accent-insensitive search.
///
/// Example: `"Giải tích 1 — Đại số tuyến tính"` -> `"giai tich 1 — dai so tuyen tinh"`.
#[must_use]
pub fn fold_vietnamese_ascii(input: &str) -> String {
    let mut out = String::with_capacity(input.len());
    for ch in input.chars() {
        let folded = match ch {
            'á' | 'à' | 'ả' | 'ã' | 'ạ' | 'ă' | 'ắ' | 'ằ' | 'ẳ' | 'ẵ' | 'ặ' | 'â' | 'ấ' | 'ầ'
            | 'ẩ' | 'ẫ' | 'ậ' | 'Á' | 'À' | 'Ả' | 'Ã' | 'Ạ' | 'Ă' | 'Ắ' | 'Ằ' | 'Ẳ' | 'Ẵ' | 'Ặ'
            | 'Â' | 'Ấ' | 'Ầ' | 'Ẩ' | 'Ẫ' | 'Ậ' | 'ä' | 'Ä' | 'å' | 'Å' => 'a',
            'đ' | 'Đ' => 'd',
            'é' | 'è' | 'ẻ' | 'ẽ' | 'ẹ' | 'ê' | 'ế' | 'ề' | 'ể' | 'ễ' | 'ệ' | 'É' | 'È' | 'Ẻ'
            | 'Ẽ' | 'Ẹ' | 'Ê' | 'Ế' | 'Ề' | 'Ể' | 'Ễ' | 'Ệ' | 'ë' | 'Ë' => 'e',
            'í' | 'ì' | 'ỉ' | 'ĩ' | 'ị' | 'Í' | 'Ì' | 'Ỉ' | 'Ĩ' | 'Ị' | 'î' | 'Î' | 'ï' | 'Ï' => {
                'i'
            }
            'ó' | 'ò' | 'ỏ' | 'õ' | 'ọ' | 'ô' | 'ố' | 'ồ' | 'ổ' | 'ỗ' | 'ộ' | 'ơ' | 'ớ' | 'ờ'
            | 'ở' | 'ỡ' | 'ợ' | 'Ó' | 'Ò' | 'Ỏ' | 'Õ' | 'Ọ' | 'Ô' | 'Ố' | 'Ồ' | 'Ổ' | 'Ỗ' | 'Ộ'
            | 'Ơ' | 'Ớ' | 'Ờ' | 'Ở' | 'Ỡ' | 'Ợ' | 'ö' | 'Ö' => 'o',
            'ú' | 'ù' | 'ủ' | 'ũ' | 'ụ' | 'ư' | 'ứ' | 'ừ' | 'ử' | 'ữ' | 'ự' | 'Ú' | 'Ù' | 'Ủ'
            | 'Ũ' | 'Ụ' | 'Ư' | 'Ứ' | 'Ừ' | 'Ử' | 'Ữ' | 'Ự' | 'û' | 'Û' | 'ü' | 'Ü' => {
                'u'
            }
            'ý' | 'ỳ' | 'ỷ' | 'ỹ' | 'ỵ' | 'Ý' | 'Ỳ' | 'Ỷ' | 'Ỹ' | 'Ỵ' | 'ÿ' => {
                'y'
            }
            'ñ' | 'Ñ' => 'n',
            'ç' | 'Ç' => 'c',
            // Strip combining diacritical marks (NFD decomposed input from macOS/Android/Windows)
            '\u{0300}'..='\u{036F}' => continue,
            other => {
                for lc in other.to_lowercase() {
                    out.push(lc);
                }
                continue;
            }
        };
        out.push(folded);
    }
    out
}

/// Checks if `haystack` matches `query` using Vietnamese accent-insensitive token matching.
/// All whitespace-separated tokens in `query` must appear somewhere in `haystack`.
#[must_use]
pub fn matches_vietnamese_query(haystack: &str, query: &str) -> bool {
    let q_folded = fold_vietnamese_ascii(query);
    let tokens: Vec<&str> = q_folded.split_whitespace().collect();
    if tokens.is_empty() {
        return true;
    }
    let h_folded = fold_vietnamese_ascii(haystack);
    tokens.iter().all(|tok| h_folded.contains(tok))
}

/// Returns the default local Vault directory (`<Documents>/Swift note`).
#[must_use]
pub fn default_local_vault_dir() -> PathBuf {
    if let Ok(profile) = std::env::var("USERPROFILE") {
        let docs = PathBuf::from(&profile).join("Documents");
        if docs.is_dir() {
            return docs.join("Swift note");
        }
        return PathBuf::from(profile).join("Swift note");
    }
    if let Ok(home) = std::env::var("HOME") {
        let docs = PathBuf::from(&home).join("Documents");
        if docs.is_dir() {
            return docs.join("Swift note");
        }
        return PathBuf::from(home).join("Swift note");
    }
    PathBuf::from("Swift note")
}

/// Detects available local & cloud-synced Vault folders (Local, OneDrive, Google Drive).
///
/// Only returns folders whose root actually exists on disk (except Local Default, which is
/// always offered so the user can fall back cleanly at any time).
#[must_use]
pub fn detect_cloud_folders() -> Vec<CloudFolderInfo> {
    let mut found = Vec::new();
    let mut seen: HashSet<String> = HashSet::new();

    let mut push_unique = |provider: CloudProviderKind, label: &str, path: PathBuf| {
        let key = path.to_string_lossy().to_lowercase();
        if seen.insert(key) {
            found.push(CloudFolderInfo {
                provider,
                label: label.to_string(),
                path,
            });
        }
    };

    // 1. Local Default Documents\Swift note
    push_unique(
        CloudProviderKind::Local,
        "Local Documents",
        default_local_vault_dir(),
    );

    // 2. Microsoft OneDrive (Consumer, Commercial, or default env var)
    for (env_name, label) in [
        ("OneDriveConsumer", "OneDrive"),
        ("OneDrive", "OneDrive"),
        ("OneDriveCommercial", "OneDrive Work"),
    ] {
        if let Ok(val) = std::env::var(env_name) {
            let root = PathBuf::from(val.trim());
            if root.is_dir() {
                push_unique(CloudProviderKind::OneDrive, label, root.join("Swift note"));
            }
        }
    }
    if let Ok(profile) = std::env::var("USERPROFILE") {
        let fallback_od = PathBuf::from(&profile).join("OneDrive");
        if fallback_od.is_dir() {
            push_unique(
                CloudProviderKind::OneDrive,
                "OneDrive",
                fallback_od.join("Swift note"),
            );
        }
    }

    // 3. Google Drive for Desktop (virtual drive letters G:..Z: or %USERPROFILE%\Google Drive)
    for letter in ['G', 'H', 'I', 'J', 'D', 'E', 'F'] {
        for sub in ["My Drive", "Drive của tôi"] {
            let candidate = PathBuf::from(format!("{letter}:\\{sub}"));
            if candidate.is_dir() {
                push_unique(
                    CloudProviderKind::GoogleDrive,
                    "Google Drive",
                    candidate.join("Swift note"),
                );
                break;
            }
        }
    }
    if let Ok(profile) = std::env::var("USERPROFILE") {
        for name in ["Google Drive", "My Drive"] {
            let candidate = PathBuf::from(&profile).join(name);
            if candidate.is_dir() {
                push_unique(
                    CloudProviderKind::GoogleDrive,
                    "Google Drive",
                    candidate.join("Swift note"),
                );
            }
        }
    }

    found
}

/// Scans `dir` (recursively up to depth 4, capped at 500 files for instant UI responsiveness)
/// for `.swnote`, `.xopp`, and `.pdf` notebooks matching `query` and `filter`.
#[must_use]
pub fn scan_library_folder(
    dir: &Path,
    query: &str,
    filter: LibraryFilter,
    pinned_paths: &[String],
    max_entries: usize,
) -> Vec<LibraryEntry> {
    let pinned_set: HashSet<String> = pinned_paths.iter().map(|p| normalize_path_key(p)).collect();
    let mut entries = Vec::new();
    let cap = max_entries.clamp(1, 2000);
    if dir.is_dir() {
        walk_dir_bounded(dir, 0, 4, cap, &pinned_set, &mut entries);
    }

    // Apply filter + Vietnamese accent-insensitive query
    entries.retain(|entry| {
        let pass_filter = match filter {
            LibraryFilter::All => true,
            LibraryFilter::Pinned => entry.pinned,
            LibraryFilter::Encrypted => entry.encrypted,
            LibraryFilter::Pdf => entry.kind == LibraryDocKind::Pdf || entry.has_pdf,
        };
        if !pass_filter {
            return false;
        }
        let file_name = entry
            .path
            .file_name()
            .and_then(|s| s.to_str())
            .unwrap_or("");
        matches_vietnamese_query(&entry.title, query) || matches_vietnamese_query(file_name, query)
    });

    // Sort: Pinned first, then most recently modified first, then title ascending.
    entries.sort_by(|a, b| {
        b.pinned
            .cmp(&a.pinned)
            .then_with(|| b.modified_unix_secs.cmp(&a.modified_unix_secs))
            .then_with(|| a.title.to_lowercase().cmp(&b.title.to_lowercase()))
    });
    entries
}

fn walk_dir_bounded(
    dir: &Path,
    depth: usize,
    max_depth: usize,
    cap: usize,
    pinned_set: &HashSet<String>,
    out: &mut Vec<LibraryEntry>,
) {
    if depth > max_depth || out.len() >= cap {
        return;
    }
    let Ok(rd) = std::fs::read_dir(dir) else {
        return;
    };
    for item in rd.flatten() {
        if out.len() >= cap {
            break;
        }
        let path = item.path();
        let Ok(ft) = item.file_type() else {
            continue;
        };
        if ft.is_dir() {
            // Skip hidden/system/temp folders
            if let Some(name) = path.file_name().and_then(|n| n.to_str()) {
                if name.starts_with('.') || name.eq_ignore_ascii_case("drafts") {
                    continue;
                }
            }
            walk_dir_bounded(&path, depth + 1, max_depth, cap, pinned_set, out);
            continue;
        }
        if !ft.is_file() {
            continue;
        }
        let Some(ext) = path.extension().and_then(|e| e.to_str()) else {
            continue;
        };
        let kind = if ext.eq_ignore_ascii_case("swnote") {
            LibraryDocKind::Swnote
        } else if ext.eq_ignore_ascii_case("pdf") {
            LibraryDocKind::Pdf
        } else if ext.eq_ignore_ascii_case("xopp") {
            LibraryDocKind::Xopp
        } else {
            continue;
        };

        let meta = item.metadata().ok();
        let modified_unix_secs = meta
            .as_ref()
            .and_then(|m| m.modified().ok())
            .and_then(|t| t.duration_since(UNIX_EPOCH).ok())
            .map_or(0, |d| d.as_secs());
        let file_size_bytes = meta.as_ref().map_or(0, std::fs::Metadata::len);
        let fallback_title = path
            .file_stem()
            .and_then(|s| s.to_str())
            .unwrap_or("Untitled")
            .to_string();

        let (title, page_count, encrypted, has_pdf) = match kind {
            LibraryDocKind::Swnote => match read_swnote_summary(&path) {
                Ok(s) => {
                    let t = if s.title.trim().is_empty() || s.title == "Untitled Note" {
                        fallback_title
                    } else {
                        s.title
                    };
                    (t, s.page_count, s.encrypted, s.has_pdf)
                }
                Err(_) => (fallback_title, 1, false, false),
            },
            LibraryDocKind::Pdf => (fallback_title, 0, false, true),
            LibraryDocKind::Xopp => (fallback_title, 0, false, false),
        };

        let path_key = normalize_path_key(&path.to_string_lossy());
        let pinned = pinned_set.contains(&path_key);

        out.push(LibraryEntry {
            path,
            title,
            kind,
            page_count,
            encrypted,
            has_pdf,
            pinned,
            modified_unix_secs,
            file_size_bytes,
        });
    }
}

#[must_use]
pub fn normalize_path_key(path: &str) -> String {
    path.trim().replace('/', "\\").to_lowercase()
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use crate::crypto::{KdfParams, VaultKeySession};
    use crate::{save_swnote_atomic, save_swnote_encrypted_atomic, Document};

    #[test]
    fn vietnamese_accent_insensitive_search_matches_all_diacritics() {
        assert_eq!(
            fold_vietnamese_ascii("Giải tích 1 — Đại số tuyến tính"),
            "giai tich 1 — dai so tuyen tinh"
        );
        assert!(matches_vietnamese_query("Giải tích 1.swnote", "giai tich"));
        assert!(matches_vietnamese_query(
            "Đề cương Vật lý đại cương",
            "dai cuong vat ly"
        ));
        assert!(matches_vietnamese_query("Nghiên cứu ỨNG DỤNG", "ung dung"));
        assert!(!matches_vietnamese_query("Giải tích 1", "hoa hoc"));
    }

    #[test]
    fn library_scan_indexes_encrypted_plain_and_pinned_notebooks() {
        let dir = std::env::temp_dir().join("swiftnote_v08_library_test");
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();

        let p_plain = dir.join("Giải tích 1.swnote");
        let doc1 = Document::new("Giải tích 1");
        save_swnote_atomic(&doc1, &p_plain, None).unwrap();

        let p_enc = dir.join("Đề tài bảo mật.swnote");
        let doc2 = Document::new("Đề tài bảo mật");
        let (sess, _) =
            VaultKeySession::create_new_with_params("secret123", KdfParams::fast_for_tests())
                .unwrap();
        save_swnote_encrypted_atomic(&doc2, &p_enc, &sess).unwrap();

        let p_pdf = dir.join("Bài giảng Vật lý.pdf");
        std::fs::write(&p_pdf, b"%PDF-1.4\n%%EOF\n").unwrap();

        let pinned = vec![p_enc.to_string_lossy().to_string()];

        // Search all with empty query: pinned item MUST be first!
        let all = scan_library_folder(&dir, "", LibraryFilter::All, &pinned, 100);
        assert_eq!(all.len(), 3);
        assert_eq!(all[0].path, p_enc);
        assert!(all[0].pinned);
        assert!(all[0].encrypted);

        // Search accent-insensitive Vietnamese query "giai tich"
        let matched = scan_library_folder(&dir, "giai tich", LibraryFilter::All, &pinned, 100);
        assert_eq!(matched.len(), 1);
        assert_eq!(matched[0].path, p_plain);
        assert!(!matched[0].encrypted);

        // Filter Encrypted only
        let enc_only = scan_library_folder(&dir, "", LibraryFilter::Encrypted, &pinned, 100);
        assert_eq!(enc_only.len(), 1);
        assert_eq!(enc_only[0].path, p_enc);

        // Filter PDF only
        let pdf_only = scan_library_folder(&dir, "vat ly", LibraryFilter::Pdf, &pinned, 100);
        assert_eq!(pdf_only.len(), 1);
        assert_eq!(pdf_only[0].path, p_pdf);

        let _ = std::fs::remove_dir_all(&dir);
    }
}
