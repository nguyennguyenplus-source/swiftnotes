use std::collections::VecDeque;

use crate::{CoreError, Document, ImageEntity, PageId, Rect, ShapeEntity, Stroke, TextEntity};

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
    AddImage {
        page_id: PageId,
        image: ImageEntity,
    },
    RemoveImage {
        page_id: PageId,
        image: ImageEntity,
    },
    UpdateImage {
        page_id: PageId,
        before: ImageEntity,
        after: ImageEntity,
    },
    UpsertShape {
        page_id: PageId,
        before: Option<ShapeEntity>,
        after: ShapeEntity,
    },
    RemoveShape {
        page_id: PageId,
        shape: ShapeEntity,
    },
    /// Atomically replaces a `ShapeEntity` with tessellated/split strokes (Segment Eraser on Shape!).
    /// `Ctrl+Z` restores the exact original parametric `ShapeEntity` in a single step.
    ReplaceShapeWithStrokes {
        page_id: PageId,
        shape: ShapeEntity,
        added_strokes: Vec<Stroke>,
    },
    UpsertText {
        page_id: PageId,
        before: Option<TextEntity>,
        after: TextEntity,
    },
    RemoveText {
        page_id: PageId,
        text: TextEntity,
    },
    /// Atomic compound transaction (e.g. Multi-Select move, duplicate, or delete across layers).
    Batch(Vec<Command>),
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
        Command::AddImage { page_id, image } => {
            let page = doc.page_mut(*page_id)?;
            let rect = page.insert_image(image.clone());
            Ok(Some(DirtyRegion {
                page_id: *page_id,
                rect,
            }))
        }
        Command::RemoveImage { page_id, image } => {
            let page = doc.page_mut(*page_id)?;
            let dirty = page.remove_image(image.id).map(|old| DirtyRegion {
                page_id: *page_id,
                rect: old.bounds(),
            });
            Ok(dirty)
        }
        Command::UpdateImage {
            page_id,
            before,
            after,
        } => {
            let page = doc.page_mut(*page_id)?;
            let r1 = before.bounds();
            let r2 = page.insert_image(after.clone());
            Ok(Some(DirtyRegion {
                page_id: *page_id,
                rect: r1.union(r2),
            }))
        }
        Command::UpsertShape {
            page_id,
            before,
            after,
        } => {
            let page = doc.page_mut(*page_id)?;
            let r2 = page.insert_shape(after.clone());
            let rect = match before {
                Some(prev) => prev.bounds().union(r2),
                None => r2,
            };
            Ok(Some(DirtyRegion {
                page_id: *page_id,
                rect,
            }))
        }
        Command::RemoveShape { page_id, shape } => {
            let page = doc.page_mut(*page_id)?;
            let dirty = page.remove_shape(shape.id).map(|old| DirtyRegion {
                page_id: *page_id,
                rect: old.bounds(),
            });
            Ok(dirty)
        }
        Command::ReplaceShapeWithStrokes {
            page_id,
            shape,
            added_strokes,
        } => {
            let page = doc.page_mut(*page_id)?;
            let mut dirty = page.remove_shape(shape.id).map(|old| old.bounds());
            for s in added_strokes {
                let r = page.insert_stroke(s.clone());
                dirty = union_opt(dirty, r);
            }
            Ok(dirty.map(|rect| DirtyRegion {
                page_id: *page_id,
                rect,
            }))
        }
        Command::UpsertText {
            page_id,
            before,
            after,
        } => {
            let page = doc.page_mut(*page_id)?;
            let r2 = page.insert_text(after.clone());
            let rect = match before {
                Some(prev) => prev.bounds().union(r2),
                None => r2,
            };
            Ok(Some(DirtyRegion {
                page_id: *page_id,
                rect,
            }))
        }
        Command::RemoveText { page_id, text } => {
            let page = doc.page_mut(*page_id)?;
            let dirty = page.remove_text(text.id).map(|old| DirtyRegion {
                page_id: *page_id,
                rect: old.bounds(),
            });
            Ok(dirty)
        }
        Command::Batch(cmds) => {
            let mut out: Option<DirtyRegion> = None;
            for sub in cmds {
                if let Some(d) = execute_forward(doc, sub)? {
                    out = Some(match out {
                        Some(prev) if prev.page_id == d.page_id => DirtyRegion {
                            page_id: prev.page_id,
                            rect: prev.rect.union(d.rect),
                        },
                        _ => d,
                    });
                }
            }
            Ok(out)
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
        Command::AddImage { page_id, image } => {
            let page = doc.page_mut(*page_id)?;
            let dirty = page.remove_image(image.id).map(|old| DirtyRegion {
                page_id: *page_id,
                rect: old.bounds(),
            });
            Ok(dirty)
        }
        Command::RemoveImage { page_id, image } => {
            let page = doc.page_mut(*page_id)?;
            let rect = page.insert_image(image.clone());
            Ok(Some(DirtyRegion {
                page_id: *page_id,
                rect,
            }))
        }
        Command::UpdateImage {
            page_id,
            before,
            after,
        } => {
            let page = doc.page_mut(*page_id)?;
            let r1 = after.bounds();
            let r2 = page.insert_image(before.clone());
            Ok(Some(DirtyRegion {
                page_id: *page_id,
                rect: r1.union(r2),
            }))
        }
        Command::UpsertShape {
            page_id,
            before,
            after,
        } => {
            let page = doc.page_mut(*page_id)?;
            let r1 = after.bounds();
            let rect = match before {
                Some(prev) => r1.union(page.insert_shape(prev.clone())),
                None => {
                    page.remove_shape(after.id);
                    r1
                }
            };
            Ok(Some(DirtyRegion {
                page_id: *page_id,
                rect,
            }))
        }
        Command::RemoveShape { page_id, shape } => {
            let page = doc.page_mut(*page_id)?;
            let rect = page.insert_shape(shape.clone());
            Ok(Some(DirtyRegion {
                page_id: *page_id,
                rect,
            }))
        }
        Command::ReplaceShapeWithStrokes {
            page_id,
            shape,
            added_strokes,
        } => {
            let page = doc.page_mut(*page_id)?;
            let mut dirty = None;
            for s in added_strokes {
                if let Some(old) = page.remove_stroke(s.id) {
                    dirty = union_opt(dirty, old.bounds);
                }
            }
            let r = page.insert_shape(shape.clone());
            dirty = union_opt(dirty, r);
            Ok(dirty.map(|rect| DirtyRegion {
                page_id: *page_id,
                rect,
            }))
        }
        Command::UpsertText {
            page_id,
            before,
            after,
        } => {
            let page = doc.page_mut(*page_id)?;
            let r1 = after.bounds();
            let rect = match before {
                Some(prev) => r1.union(page.insert_text(prev.clone())),
                None => {
                    page.remove_text(after.id);
                    r1
                }
            };
            Ok(Some(DirtyRegion {
                page_id: *page_id,
                rect,
            }))
        }
        Command::RemoveText { page_id, text } => {
            let page = doc.page_mut(*page_id)?;
            let rect = page.insert_text(text.clone());
            Ok(Some(DirtyRegion {
                page_id: *page_id,
                rect,
            }))
        }
        Command::Batch(cmds) => {
            let mut out: Option<DirtyRegion> = None;
            for sub in cmds.iter().rev() {
                if let Some(d) = execute_backward(doc, sub)? {
                    out = Some(match out {
                        Some(prev) if prev.page_id == d.page_id => DirtyRegion {
                            page_id: prev.page_id,
                            rect: prev.rect.union(d.rect),
                        },
                        _ => d,
                    });
                }
            }
            Ok(out)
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

    #[test]
    fn undo_restores_parametric_shape_after_segment_erase() {
        let mut doc = Document::new("ShapeErase");
        let page_id = doc.pages()[0].id;
        let mut history = UndoStack::default();

        let sh_id = doc.page_mut(page_id).unwrap().alloc_shape_id();
        let cube =
            crate::ShapeEntity::new(sh_id, crate::ShapeKind::Cube3D, 100.0, 100.0, 120.0, 120.0);
        history
            .apply(
                &mut doc,
                Command::UpsertShape {
                    page_id,
                    before: None,
                    after: cube.clone(),
                },
            )
            .unwrap();
        assert_eq!(doc.page(page_id).unwrap().shapes().len(), 1);

        let mut next_s = 1u64;
        let strokes = cube.to_outline_strokes(|| {
            let id = crate::StrokeId(next_s);
            next_s += 1;
            id
        });
        assert_eq!(strokes.len(), 12);

        history
            .apply(
                &mut doc,
                Command::ReplaceShapeWithStrokes {
                    page_id,
                    shape: cube.clone(),
                    added_strokes: strokes,
                },
            )
            .unwrap();
        assert_eq!(doc.page(page_id).unwrap().shapes().len(), 0);
        assert_eq!(doc.page(page_id).unwrap().stroke_count(), 12);

        history.undo(&mut doc).unwrap();
        assert_eq!(doc.page(page_id).unwrap().shapes().len(), 1);
        assert_eq!(doc.page(page_id).unwrap().stroke_count(), 0);
        assert_eq!(doc.page(page_id).unwrap().get_shape(sh_id), Some(&cube));
    }
}
