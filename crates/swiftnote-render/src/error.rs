use thiserror::Error;

/// Typed errors produced by the 2D rendering engine.
#[derive(Debug, Error)]
pub enum RenderError {
    #[error("failed to allocate pixmap of size {width}x{height}")]
    PixmapAllocation { width: u32, height: u32 },

    #[error("failed to initialize tile worker pool: {0}")]
    ThreadPoolInit(String),

    #[error("export/import error: {0}")]
    Export(String),
}
