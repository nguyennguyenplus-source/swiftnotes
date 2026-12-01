//! OS-independent core engine for Swift Note.

pub mod audio;
pub mod brush;
pub mod coords;
pub mod crypto;
pub mod document;
pub mod entities;
pub mod eraser;
pub mod error;
pub mod gesture;
pub mod history;
pub mod latex;
pub mod library;
pub mod media;
pub mod settings;
pub mod shape;
pub mod spatial;
pub mod storage;
pub mod stroke;
pub mod swnote;
pub mod tool;
pub mod xopp;

pub use audio::{build_wav_pcm16, parse_wav_duration_ms, AudioClip, StrokeAudioLink};
pub use brush::{
    BrushKind, BrushStyle, Color, EraserMode, EraserSize, InputMode, PaperTemplate, StrokePattern,
};
pub use coords::{CanvasPoint, PagePoint, Rect, ScreenPoint, ViewportTransform};
pub use crypto::{
    normalize_recovery_key, CryptoHeader, KdfParams, VaultKeySession, CRYPTO_CIPHER_ID,
    CRYPTO_HEADER_ENTRY, CRYPTO_KDF_ID, CRYPTO_SCHEMA_VERSION,
};
pub use document::{sha256_hex, Document, Page, PageId, PageSize, PdfAsset, PdfPageRef};
pub use entities::{ShapeEdge, ShapeEntity, ShapeId, ShapeKind, TextAlign, TextEntity, TextId};
pub use eraser::{
    compute_segment_erase, compute_segment_erase_filtered, find_strokes_to_erase,
    find_strokes_to_erase_filtered, point_to_segment_dist_sq, segment_to_segment_dist_sq,
    split_stroke_by_capsule, stroke_hits_capsule, EraseDelta,
};
pub use error::CoreError;
pub use gesture::detect_scribble_gesture;
pub use history::{Command, DirtyRegion, UndoStack};
pub use latex::{contains_latex_math, convert_math_expr, render_latex_inline};
pub use library::{
    default_local_vault_dir, detect_cloud_folders, fold_vietnamese_ascii, matches_vietnamese_query,
    normalize_path_key, scan_library_folder, CloudFolderInfo, CloudProviderKind, LibraryDocKind,
    LibraryEntry, LibraryFilter,
};
pub use media::{decode_base64, encode_base64, normalize_clipboard_rgba, ImageEntity, ImageId};
pub use settings::{
    AppLanguage, AppSettings, ShortcutSettings, ToolbarLayout, UiThemeMode, MAX_CUSTOM_COLORS,
    MAX_PEN_SLOTS, MAX_RECENT_FILES, SETTINGS_SCHEMA_VERSION,
};
pub use shape::{
    recognize_shape, recognize_shape_descriptor, snap_straight_line, InkMode, RecognizedShape,
};
pub use spatial::StrokeIndex;
pub use storage::{
    write_atomic_bytes, write_atomic_with, DocumentSnapshot, PageSnapshot, FORMAT_VERSION,
    PNG_VECTOR_CHUNK_TYPE,
};
pub use stroke::{
    compute_bounds, effective_radius, effective_radius_with_gamma, StabilizerPreset, Stroke,
    StrokeId, StrokeOutlineBuilder, StrokePoint, StrokeSmoother,
};
pub use swnote::{
    is_swnote_encrypted, load_swnote, load_swnote_with_passphrase, load_swnote_with_recovery_key,
    read_swnote_summary, save_swnote_atomic, save_swnote_cloud_safe, save_swnote_encrypted_atomic,
    save_swnote_maybe_encrypted_atomic, FileFingerprint, SaveOutcome, SwnoteSummary,
    SWNOTE_FORMAT_VERSION, SWNOTE_MIMETYPE,
};
pub use tool::{ActiveTool, ToolState};
pub use xopp::{load_xopp, save_xopp, XoppLoadResult};
