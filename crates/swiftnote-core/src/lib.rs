//! OS-independent core engine for Swift Note.

pub mod brush;
pub mod coords;
pub mod document;
pub mod eraser;
pub mod error;
pub mod history;
pub mod shape;
pub mod spatial;
pub mod storage;
pub mod stroke;
pub mod tool;

pub use brush::{BrushKind, BrushStyle, Color, EraserMode, EraserSize, InputMode, PaperTemplate};
pub use coords::{CanvasPoint, PagePoint, Rect, ScreenPoint, ViewportTransform};
pub use document::{Document, Page, PageId, PageSize};
pub use eraser::{
    compute_segment_erase, find_strokes_to_erase, point_to_segment_dist_sq,
    segment_to_segment_dist_sq, split_stroke_by_capsule, stroke_hits_capsule, EraseDelta,
};
pub use error::CoreError;
pub use history::{Command, DirtyRegion, UndoStack};
pub use shape::{recognize_shape, snap_straight_line, InkMode};
pub use spatial::StrokeIndex;
pub use storage::{DocumentSnapshot, PageSnapshot, FORMAT_VERSION, PNG_VECTOR_CHUNK_TYPE};
pub use stroke::{
    compute_bounds, effective_radius, StabilizerPreset, Stroke, StrokeId, StrokeOutlineBuilder,
    StrokePoint, StrokeSmoother,
};
pub use tool::{ActiveTool, ToolState};
