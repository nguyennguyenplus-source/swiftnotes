use crate::{BrushStyle, CoreError, EraserMode, EraserSize, InkMode, InputMode};

/// Active editor tool state (illegal combinations are unrepresentable).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ActiveTool {
    Pen {
        slot_index: usize,
    },
    Eraser {
        mode: EraserMode,
    },
    /// View & Laser Pointer mode matching Scrble Ink (`V`): fading laser trail without modifying ink.
    LaserPointer,
}

/// Manages active brush slots, eraser mode, ink mode, input mode, and Scrble Ink's signature
/// "Back to Pen after each erase" state machine.
#[derive(Debug, Clone)]
pub struct ToolState {
    active: ActiveTool,
    last_pen_slot: usize,
    last_eraser_mode: EraserMode,
    pen_slots: Vec<BrushStyle>,
    pub ink_mode: InkMode,
    pub input_mode: InputMode,
    /// Mirrors Scrble Ink's `backToPen`: automatically returns to the previous pen after
    /// completing an erase gesture that actually erased content.
    pub back_to_pen_after_erase: bool,
}

impl Default for ToolState {
    fn default() -> Self {
        Self::new()
    }
}

impl ToolState {
    #[must_use]
    pub fn new() -> Self {
        Self {
            active: ActiveTool::Pen { slot_index: 0 },
            last_pen_slot: 0,
            last_eraser_mode: EraserMode::Segment(EraserSize::Medium),
            pen_slots: BrushStyle::default_slots(),
            ink_mode: InkMode::Freehand,
            input_mode: InputMode::TouchOrMouse,
            back_to_pen_after_erase: false,
        }
    }

    #[must_use]
    pub const fn active(&self) -> ActiveTool {
        self.active
    }

    #[must_use]
    pub const fn last_pen_slot(&self) -> usize {
        self.last_pen_slot
    }

    #[must_use]
    pub const fn last_eraser_mode(&self) -> EraserMode {
        self.last_eraser_mode
    }

    #[must_use]
    pub fn pen_slots(&self) -> &[BrushStyle] {
        &self.pen_slots
    }

    #[must_use]
    pub fn current_pen_style(&self) -> BrushStyle {
        let idx = match self.active {
            ActiveTool::Pen { slot_index } => slot_index,
            ActiveTool::Eraser { .. } | ActiveTool::LaserPointer => self.last_pen_slot,
        };
        self.pen_slots
            .get(idx)
            .copied()
            .unwrap_or_else(|| BrushStyle::default_slots()[0])
    }

    pub fn select_pen_slot(&mut self, slot_index: usize) -> Result<(), CoreError> {
        if slot_index >= self.pen_slots.len() {
            return Err(CoreError::InvalidPenSlot {
                index: slot_index,
                len: self.pen_slots.len(),
            });
        }
        self.last_pen_slot = slot_index;
        self.active = ActiveTool::Pen { slot_index };
        Ok(())
    }

    pub fn update_pen_slot(
        &mut self,
        slot_index: usize,
        style: BrushStyle,
    ) -> Result<(), CoreError> {
        let len = self.pen_slots.len();
        let slot = self
            .pen_slots
            .get_mut(slot_index)
            .ok_or(CoreError::InvalidPenSlot {
                index: slot_index,
                len,
            })?;
        *slot = style;
        Ok(())
    }

    pub fn select_eraser(&mut self, mode: EraserMode) {
        self.last_eraser_mode = mode;
        self.active = ActiveTool::Eraser { mode };
    }

    pub fn select_last_eraser(&mut self) {
        self.active = ActiveTool::Eraser {
            mode: self.last_eraser_mode,
        };
    }

    pub fn select_last_pen(&mut self) {
        self.active = ActiveTool::Pen {
            slot_index: self.last_pen_slot,
        };
    }

    pub fn select_laser_pointer(&mut self) {
        self.active = ActiveTool::LaserPointer;
    }

    /// Resolves the effective tool for a pointer gesture, honoring hardware stylus eraser tips
    /// (`is_hardware_eraser_tip == true`) without overwriting the user's selected pen slot.
    #[must_use]
    pub const fn effective_tool(&self, is_hardware_eraser_tip: bool) -> ActiveTool {
        if is_hardware_eraser_tip {
            ActiveTool::Eraser {
                mode: self.last_eraser_mode,
            }
        } else {
            self.active
        }
    }

    /// Call when an erase gesture finishes. Returns `true` if `BackToPen` switched the tool back.
    pub fn on_erase_gesture_finished(
        &mut self,
        erased_anything: bool,
        was_hardware_eraser_tip: bool,
    ) -> bool {
        if was_hardware_eraser_tip {
            // Hardware eraser tip never changes `self.active`; user keeps their selected pen.
            return false;
        }
        if self.back_to_pen_after_erase
            && erased_anything
            && matches!(self.active, ActiveTool::Eraser { .. })
        {
            self.active = ActiveTool::Pen {
                slot_index: self.last_pen_slot,
            };
            return true;
        }
        false
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;

    #[test]
    fn back_to_pen_returns_to_previous_slot_only_when_erased() {
        let mut tool = ToolState::new();
        tool.back_to_pen_after_erase = true;
        tool.select_pen_slot(2).unwrap();
        tool.select_eraser(EraserMode::Stroke);

        // Erasing empty space keeps eraser active.
        assert!(!tool.on_erase_gesture_finished(false, false));
        assert!(matches!(tool.active(), ActiveTool::Eraser { .. }));

        // Erasing at least one stroke returns to slot 2.
        assert!(tool.on_erase_gesture_finished(true, false));
        assert_eq!(tool.active(), ActiveTool::Pen { slot_index: 2 });
    }

    #[test]
    fn hardware_eraser_tip_overrides_without_mutating_selected_pen() {
        let mut tool = ToolState::new();
        tool.select_pen_slot(1).unwrap();
        assert_eq!(
            tool.effective_tool(true),
            ActiveTool::Eraser {
                mode: tool.last_eraser_mode()
            }
        );
        assert!(!tool.on_erase_gesture_finished(true, true));
        assert_eq!(tool.active(), ActiveTool::Pen { slot_index: 1 });
    }
}
