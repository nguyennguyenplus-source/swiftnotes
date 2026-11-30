use thiserror::Error;

use crate::{PageId, StrokeId};

/// Typed errors produced by the core document and ink engine.
#[derive(Debug, Error, Clone, PartialEq, Eq)]
pub enum CoreError {
    #[error("page {0:?} not found")]
    PageNotFound(PageId),

    #[error("stroke {0:?} not found")]
    StrokeNotFound(StrokeId),

    #[error("pen slot index {index} out of bounds (len {len})")]
    InvalidPenSlot { index: usize, len: usize },

    #[error("storage error: {0}")]
    Storage(String),

    #[error("encryption error: {0}")]
    Crypto(String),

    #[error("document is encrypted; unlock passphrase or recovery key required")]
    EncryptedDocument,

    #[error("invalid passphrase or recovery key")]
    InvalidCredentials,
}
