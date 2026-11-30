//! C-ABI static library bridging `swiftnote-core` & `swiftnote-render` to the Swift Note S C++20
//! GPU frontend (`v0.7.0`).
//!
//! Crate root enforces the workspace `unsafe_code` lint: pure data/worker modules (`types`,
//! `autosave`) contain zero `unsafe` blocks, and `unsafe` pointer dereferencing is strictly
//! isolated inside the C-ABI boundary modules with explicit `// SAFETY:` invariants.

mod autosave;
mod engine;
mod guard;
mod inking;
mod objects;
mod persistence;
mod selection;
mod settings_doc;
pub mod types;
mod vault;

#[cfg(test)]
mod tests;

pub use engine::{
    sn_abi_layout, sn_abi_version, sn_engine_free, sn_engine_new, sn_last_error, SnEngine,
};
pub use inking::*;
pub use objects::*;
pub use persistence::*;
pub use selection::*;
pub use settings_doc::*;
pub use types::*;
pub use vault::*;
