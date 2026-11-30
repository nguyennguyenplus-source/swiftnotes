//! OS-independent 2D tiled & wet-ink rendering engine for Swift Note.

pub mod error;
pub mod export;
pub mod paper;
pub mod pdf_export;
mod pdf_font;
pub mod pdf_outline;
pub mod pdf_search;
pub mod pdf_text;
pub mod stroke_painter;
#[cfg(feature = "tile-cache")]
pub mod tile_cache;
pub mod wet_overlay;

pub use error::RenderError;
pub use export::{load_document_png, render_page_rgba, save_document_png};
pub use paper::draw_paper;
pub use pdf_export::{
    save_document_pdf_themed, save_document_pdf_with_rasterizer, PdfBgRasterizer,
};
pub use pdf_outline::{extract_pdf_outline, PdfOutlineEntry};
pub use pdf_search::{search_document, DocSearchHit};
pub use pdf_text::{extract_doc_page_pdf_text, extract_pdf_page_text};
pub use stroke_painter::{paint_points, paint_stroke};
#[cfg(feature = "tile-cache")]
pub use tile_cache::{
    render_tile, scale_for_bucket, visible_tile_keys, zoom_bucket_for, CompletedTile, TileBitmap,
    TileCache, TileKey, TileWorkerPool, DEFAULT_CACHE_MAX_BYTES, TILE_SIZE,
};
pub use wet_overlay::WetInkOverlay;
