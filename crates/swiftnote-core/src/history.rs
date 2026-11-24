use std::collections::VecDeque;

use crate::{CoreError, Document, PageId, Rect, Stroke};

/// Reversible document mutation applied through [`UndoStack`].
#[derive(Debug, Clone)]
pub enum Command {
    AddStroke {
        page_id: PageId,
        stroke: Stroke,
    },
    /// Replaces `removed` strokes with `added` strokes (handles both StrokeEraser & SegmentEraser).
    ReplaceStrokes {
        page_id: PageId,
        removed: Vec<Stroke>,
        added: Vec<Stroke>,
    },
}

/// Dirty region produced by applying, undoing, or redoing a [`Command`].
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct DirtyRegion {
    pub page_id: PageId,
    pub rect: Rect,
}

/// Bounded undo/redo stack keeping document state and R-Tree indices strictly synchronized.
#[derive(Debug, Clone)]
pub struct UndoStack {
    max_entries: usize,
    undo: VecDeque<Command>,
    redo: Vec<Command>,
}

impl Default for UndoStack {
    fn default() -> Self {
        Self::new(200)
    }
}

impl UndoStack {
    #[must_use]
    pub fn new(max_entries: usize) -> Self {
        Self {
            max_entries: max_entries.max(1),
            undo: VecDeque::with_capacity(max_entries.min(256)),
            redo: Vec::new(),
        }
    }

    #[must_use]
    pub fn can_undo(&self) -> bool {
        !self.undo.is_empty()
    }

    #[must_use]
    pub fn can_redo(&self) -> bool {
        !self.redo.is_empty()
    }

    pub fn apply(
        &mut self,
        doc: &mut Document,
        cmd: Command,
    ) -> Result<Option<DirtyRegion>, CoreError> {
        let dirty = execute_forward(doc, &cmd)?;
        if self.undo.len() >= self.max_entries {
            self.undo.pop_front();
        }
        self.undo.push_back(cmd);
        self.redo.clear();
        Ok(dirty)
    }

    pub fn undo(&mut self, doc: &mut Document) -> Result<Option<DirtyRegion>, CoreError> {
        let Some(cmd) = self.undo.pop_back() else {
            return Ok(None);
        };
        let dirty = execute_backward(doc, &cmd)?;
        self.redo.push(cmd);
        Ok(dirty)
    }

    pub fn redo(&mut self, doc: &mut Document) -> Result<Option<DirtyRegion>, CoreError> {
        let Some(cmd) = self.redo.pop() else {
            return Ok(None);
        };
        let dirty = execute_forward(doc, &cmd)?;
        self.undo.push_back(cmd);
        Ok(dirty)
    }
}

fn union_opt(acc: Option<Rect>, r: Rect) -> Option<Rect> {
    Some(match acc {
        Some(prev) => prev.union(r),
        None => r,
    })
}

fn execute_forward(doc: &mut Document, cmd: &Command) -> Result<Option<DirtyRegion>, CoreError> {
    match cmd {
        Command::AddStroke { page_id, stroke } => {
            let page = doc.page_mut(*page_id)?;
            let rect = page.insert_stroke(stroke.clone());
            Ok(Some(DirtyRegion {
                page_id: *page_id,
                rect,
            }))
        }
        Command::ReplaceStrokes {
            page_id,
            removed,
            added,
        } => {
            let page = doc.page_mut(*page_id)?;
            let mut dirty = None;
            for s in removed {
                if let Some(old) = page.remove_stroke(s.id) {
                    dirty = union_opt(dirty, old.bounds);
                }
            }
            for s in added {
                let r = page.insert_stroke(s.clone());
                dirty = union_opt(dirty, r);
            }
            Ok(dirty.map(|rect| DirtyRegion {
                page_id: *page_id,
                rect,
            }))
        }
    }
}

fn execute_backward(doc: &mut Document, cmd: &Command) -> Result<Option<DirtyRegion>, CoreError> {
    match cmd {
        Command::AddStroke { page_id, stroke } => {
            let page = doc.page_mut(*page_id)?;
            let dirty = page.remove_stroke(stroke.id).map(|s| DirtyRegion {
                page_id: *page_id,
                rect: s.bounds,
            });
            Ok(dirty)
        }
        Command::ReplaceStrokes {
            page_id,
            removed,
            added,
        } => {
            let page = doc.page_mut(*page_id)?;
            let mut dirty = None;
            for s in added {
                if let Some(old) = page.remove_stroke(s.id) {
                    dirty = union_opt(dirty, old.bounds);
                }
            }
            for s in removed {
                let r = page.insert_stroke(s.clone());
                dirty = union_opt(dirty, r);
            }
            Ok(dirty.map(|rect| DirtyRegion {
                page_id: *page_id,
                rect,
            }))
        }
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use crate::{compute_segment_erase, BrushKind, BrushStyle, Color, PagePoint, StrokePoint};

    #[test]
    fn undo_and_redo_restore_segment_erased_stroke_bit_exact() {
        let mut doc = Document::new("Test");
        let page_id = doc.pages()[0].id;
        let mut history = UndoStack::default();

        let style = BrushStyle::new(BrushKind::Pen, Color::BLACK, 4.0, 0.5);
        let original_id = doc.page_mut(page_id).unwrap().alloc_stroke_id();
        let original_pts: Vec<StrokePoint> = (0..=20)
            .map(|i| StrokePoint::simple(i as f64 * 10.0, 100.0, 0.5))
            .collect();
        let original = Stroke::new(original_id, style, original_pts).unwrap();

        history
            .apply(
                &mut doc,
                Command::AddStroke {
                    page_id,
                    stroke: original.clone(),
                },
            )
            .unwrap();
        assert_eq!(doc.page(page_id).unwrap().stroke_count(), 1);

        // Segment-erase middle of stroke
        let mut next_id = 1000_u64;
        let delta = compute_segment_erase(
            doc.page(page_id).unwrap(),
            PagePoint::new(100.0, 90.0),
            PagePoint::new(100.0, 110.0),
            12.0,
            &mut || {
                next_id += 1;
                crate::StrokeId(next_id)
            },
        );
        assert_eq!(delta.removed.len(), 1);
        assert_eq!(delta.added.len(), 2);

        history
            .apply(
                &mut doc,
                Command::ReplaceStrokes {
                    page_id,
                    removed: delta.removed,
                    added: delta.added,
                },
            )
            .unwrap();
        assert_eq!(doc.page(page_id).unwrap().stroke_count(), 2);
        assert_eq!(doc.page(page_id).unwrap().index.len(), 2);

        // Undo segment erase -> original stroke restored bit-exact
        history.undo(&mut doc).unwrap();
        let page = doc.page(page_id).unwrap();
        assert_eq!(page.stroke_count(), 1);
        assert_eq!(page.index.len(), 1);
        assert_eq!(page.get_stroke(original_id), Some(&original));

        // Redo segment erase -> 2 split strokes restored
        history.redo(&mut doc).unwrap();
        let page = doc.page(page_id).unwrap();
        assert_eq!(page.stroke_count(), 2);
        assert_eq!(page.index.len(), 2);
    }

    #[test]
    fn undo_erase_preserves_original_z_order() {
        let mut doc = Document::new("Z-Order");
        let page_id = doc.pages()[0].id;
        let mut history = UndoStack::default();

        let hl_style = BrushStyle::new(
            BrushKind::HighlighterRound,
            Color::HIGHLIGHTER_YELLOW,
            20.0,
            0.0,
        );
        let pen_style = BrushStyle::new(BrushKind::Pen, Color::BLACK, 3.0, 0.5);

        let id1 = doc.page_mut(page_id).unwrap().alloc_stroke_id();
        let s1 = Stroke::new(
            id1,
            hl_style,
            vec![
                StrokePoint::simple(10.0, 10.0, 0.5),
                StrokePoint::simple(80.0, 10.0, 0.5),
            ],
        )
        .unwrap();
        let id2 = doc.page_mut(page_id).unwrap().alloc_stroke_id();
        let s2 = Stroke::new(
            id2,
            pen_style,
            vec![
                StrokePoint::simple(10.0, 10.0, 0.5),
                StrokePoint::simple(80.0, 10.0, 0.5),
            ],
        )
        .unwrap();

        history
            .apply(
                &mut doc,
                Command::AddStroke {
                    page_id,
                    stroke: s1.clone(),
                },
            )
            .unwrap();
        history
            .apply(
                &mut doc,
                Command::AddStroke {
                    page_id,
                    stroke: s2,
                },
            )
            .unwrap();
        // Erase s1 (underneath) then Undo
        history
            .apply(
                &mut doc,
                Command::ReplaceStrokes {
                    page_id,
                    removed: vec![s1],
                    added: vec![],
                },
            )
            .unwrap();
        history.undo(&mut doc).unwrap();

        let ids: Vec<crate::StrokeId> = doc
            .page(page_id)
            .unwrap()
            .strokes_in_order()
            .map(|s| s.id)
            .collect();
        assert_eq!(ids, vec![id1, id2]);
    }
}
