//! OS-independent 2D tiled & wet-ink rendering engine for Swift Note.

pub mod error;
pub mod export;
pub mod paper;
pub mod stroke_painter;
pub mod tile_cache;
pub mod wet_overlay;

pub use error::RenderError;
pub use export::{load_document_png, render_page_rgba, save_document_png};
pub use paper::draw_paper;
pub use stroke_painter::{paint_points, paint_stroke};
pub use tile_cache::{
    render_tile, scale_for_bucket, visible_tile_keys, zoom_bucket_for, CompletedTile, TileBitmap,
    TileCache, TileKey, TileWorkerPool, DEFAULT_CACHE_MAX_BYTES, TILE_SIZE,
};
pub use wet_overlay::WetInkOverlay;
