//! Atomic JSON (`schema_version = 2`) settings persistence for Swift Note S.

use std::path::Path;

use serde::{Deserialize, Serialize};

use crate::{
    BrushKind, BrushStyle, Color, EraserMode, EraserSize, PaperTemplate, StabilizerPreset,
};

pub const SETTINGS_SCHEMA_VERSION: u32 = 2;
pub const MAX_PEN_SLOTS: usize = 10;
pub const MAX_RECENT_FILES: usize = 8;
pub const MAX_CUSTOM_COLORS: usize = 6;

/// Independent UI chrome theme mode (decoupled from Non-Destructive Blackboard view).
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default, Serialize, Deserialize)]
pub enum UiThemeMode {
    #[default]
    System,
    Light,
    Dark,
}

/// User-selectable toolbar layout (2 Apple-grade layouts).
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default, Serialize, Deserialize)]
pub enum ToolbarLayout {
    #[default]
    FloatingPill,
    PureTopBar,
}

/// User-selectable UI language.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default, Serialize, Deserialize)]
pub enum AppLanguage {
    #[default]
    English,
    Vietnamese,
}

/// Customizable single-key keyboard shortcuts (ASCII uppercase virtual key codes).
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
#[serde(default)]
pub struct ShortcutSettings {
    pub pen: u8,
    pub eraser: u8,
    pub select: u8,
    pub lasso: u8,
    pub shape: u8,
    pub text: u8,
    pub ink_mode: u8,
    pub ruler: u8,
    pub spacer: u8,
    pub laser: u8,
    pub blackboard: u8,
    pub add_page: u8,
    pub focus_mode: u8,
    pub fullscreen: u8,
}

impl Default for ShortcutSettings {
    fn default() -> Self {
        Self {
            pen: b'I',
            eraser: b'E',
            select: b'S',
            lasso: b'L',
            shape: b'G',
            text: b'T',
            ink_mode: b'K',
            ruler: b'R',
            spacer: b'V',
            laser: b'P',
            blackboard: b'B',
            add_page: b'N',
            focus_mode: 0x09, // Tab
            fullscreen: b'F',
        }
    }
}

/// Complete persisted user settings (`schema_version = 2`).
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct AppSettings {
    pub schema_version: u32,
    pub pen_slots: Vec<BrushStyle>,
    pub active_pen_slot: usize,
    pub ui_theme: UiThemeMode,
    pub toolbar_layout: ToolbarLayout,
    pub language: AppLanguage,
    pub blackboard_mode: bool,
    pub default_paper: PaperTemplate,
    pub stabilizer: StabilizerPreset,
    pub back_to_pen_after_erase: bool,
    pub eraser_pencil_only: bool,
    pub pen_only_palm_rejection: bool,
    pub hold_to_shape_enabled: bool,
    pub hold_to_shape_ms: u32,
    pub auto_save_enabled: bool,
    pub shortcuts: ShortcutSettings,
    pub recent_files: Vec<String>,
    /// User-configurable Vault / Library directory (empty = default local Documents/Swift note).
    pub vault_dir: String,
    /// User-configurable cloud conflict-safe save protection for OneDrive / Google Drive folders.
    pub cloud_conflict_safe: bool,
    /// User-configurable auto-lock for encrypted notebooks when window is minimized.
    pub e2ee_auto_lock_minimize: bool,
    /// Pinned notebook paths shown at the top of the Notebook Library.
    pub pinned_notebooks: Vec<String>,
    /// User-configurable 1-2 frame damped-velocity wet ink prediction (default true).
    pub nib_prediction_enabled: bool,
    /// User-configurable Scribble-to-Erase zig-zag gesture (default false, opt-in).
    pub scribble_erase_enabled: bool,
    /// User-configurable Laser Pointer Spotlight mode (default false = fading trail).
    pub laser_spotlight: bool,
    /// User-configurable custom stylus pressure curve gamma (`0.40..=2.20`, default `1.0`).
    pub pressure_gamma: f32,
    /// User-configurable automatic offline LaTeX math rendering inside `$...$` / `$$...$$` (default `true`).
    pub latex_auto_render: bool,
    /// User-configurable real-time ink glow highlight during Audio Sync-to-Ink playback (default `true`).
    pub audio_ink_sync_highlight: bool,
    /// Persisted active eraser behavior (Segment Small/Medium/Large or Whole Stroke).
    pub eraser_mode: EraserMode,
    /// Persisted active ink mode (`0` = Freehand, `1` = Straight Line, `2` = Instant Ink-to-Shape).
    pub ink_mode: u32,
    /// User-saved custom RGBA swatches shared across Pen Config and Text Color Picker (max 6).
    pub custom_colors: Vec<Color>,
    /// Accessibility: high-contrast UI chrome & crisp focus outlines (WCAG AAA, default `false`).
    pub high_contrast: bool,
    /// Accessibility: reduce/disable spring glide & micro-animations (default `false`).
    pub reduced_motion: bool,
    /// Accessibility: UI chrome scale multiplier (`1.00`, `1.15`, `1.25`, default `1.0`).
    pub ui_scale: f32,
    /// Linux renderer backend preference (`0` = Auto, `1` = Cairo, `2` = GPU/Vulkan, default `0`).
    pub linux_renderer_pref: u32,
}

impl AppSettings {
    /// Clean Apple-minimal default 5 pen slots (user may add up to `MAX_PEN_SLOTS` = 10).
    #[must_use]
    pub fn default_pen_slots() -> Vec<BrushStyle> {
        vec![
            BrushStyle::new(BrushKind::Pen, Color::rgb(0x18, 0x18, 0x1B), 2.5, 0.65),
            BrushStyle::new(BrushKind::Pen, Color::rgb(0x00, 0x7A, 0xFF), 2.5, 0.65),
            BrushStyle::new(BrushKind::Pen, Color::rgb(0xE5, 0x39, 0x35), 2.5, 0.65),
            BrushStyle::new(
                BrushKind::HighlighterRound,
                Color::rgba(0xFF, 0xD6, 0x0A, 0x8C),
                18.0,
                0.0,
            ),
            BrushStyle::new(BrushKind::Pencil, Color::rgb(0x3A, 0x3F, 0x4B), 3.4, 0.72),
        ]
    }

    pub fn push_recent_file(&mut self, path: String) {
        if path.trim().is_empty() {
            return;
        }
        self.recent_files.retain(|existing| existing != &path);
        self.recent_files.insert(0, path);
        self.recent_files.truncate(MAX_RECENT_FILES);
    }

    pub fn push_custom_color(&mut self, color: Color) {
        self.custom_colors.retain(|existing| *existing != color);
        self.custom_colors.insert(0, color);
        self.custom_colors.truncate(MAX_CUSTOM_COLORS);
    }

    pub fn remove_custom_color(&mut self, index: usize) -> bool {
        if index < self.custom_colors.len() {
            self.custom_colors.remove(index);
            true
        } else {
            false
        }
    }

    pub fn sanitize(&mut self) {
        self.schema_version = SETTINGS_SCHEMA_VERSION;
        if self.pen_slots.is_empty() {
            self.pen_slots = Self::default_pen_slots();
        }
        if self.pen_slots.len() > MAX_PEN_SLOTS {
            self.pen_slots.truncate(MAX_PEN_SLOTS);
        }
        if self.active_pen_slot >= self.pen_slots.len() {
            self.active_pen_slot = 0;
        }
        self.hold_to_shape_ms = self.hold_to_shape_ms.clamp(180, 1200);
        self.recent_files.retain(|s| !s.trim().is_empty());
        self.recent_files.truncate(MAX_RECENT_FILES);
        self.vault_dir = self.vault_dir.trim().to_string();
        self.pinned_notebooks.retain(|s| !s.trim().is_empty());
        self.pinned_notebooks.truncate(128);
        self.pressure_gamma = if self.pressure_gamma.is_finite() {
            self.pressure_gamma.clamp(0.4, 2.2)
        } else {
            1.0
        };
        if self.ink_mode > 2 {
            self.ink_mode = 0;
        }
        let mut dedup_colors = Vec::with_capacity(self.custom_colors.len().min(MAX_CUSTOM_COLORS));
        for &c in &self.custom_colors {
            if !dedup_colors.contains(&c) {
                dedup_colors.push(c);
                if dedup_colors.len() >= MAX_CUSTOM_COLORS {
                    break;
                }
            }
        }
        self.custom_colors = dedup_colors;
        self.ui_scale = if self.ui_scale.is_finite() {
            self.ui_scale.clamp(1.0, 1.25)
        } else {
            1.0
        };
        if self.linux_renderer_pref > 2 {
            self.linux_renderer_pref = 0;
        }
    }

    #[must_use]
    pub fn load_or_default(path: &Path) -> Self {
        let Ok(bytes) = std::fs::read(path) else {
            return Self::default();
        };
        let Ok(mut parsed) = serde_json::from_slice::<Self>(&bytes) else {
            return Self::default();
        };
        parsed.sanitize();
        parsed
    }

    pub fn save_atomic(&self, path: &Path) -> Result<(), std::io::Error> {
        let mut clean = self.clone();
        clean.sanitize();
        let json = serde_json::to_vec_pretty(&clean)
            .map_err(|e| std::io::Error::new(std::io::ErrorKind::InvalidData, e))?;
        crate::write_atomic_bytes(path, &json)
    }
}

impl Default for AppSettings {
    fn default() -> Self {
        Self {
            schema_version: SETTINGS_SCHEMA_VERSION,
            pen_slots: Self::default_pen_slots(),
            active_pen_slot: 0,
            ui_theme: UiThemeMode::System,
            toolbar_layout: ToolbarLayout::FloatingPill,
            language: AppLanguage::English,
            blackboard_mode: false,
            default_paper: PaperTemplate::MathGrid { spacing_px: 36.0 },
            stabilizer: StabilizerPreset::Off,
            back_to_pen_after_erase: false,
            eraser_pencil_only: false,
            pen_only_palm_rejection: false,
            hold_to_shape_enabled: true,
            hold_to_shape_ms: 380,
            auto_save_enabled: true,
            shortcuts: ShortcutSettings::default(),
            recent_files: Vec::new(),
            vault_dir: String::new(),
            cloud_conflict_safe: true,
            e2ee_auto_lock_minimize: false,
            pinned_notebooks: Vec::new(),
            nib_prediction_enabled: true,
            scribble_erase_enabled: false,
            laser_spotlight: false,
            pressure_gamma: 1.0,
            latex_auto_render: true,
            audio_ink_sync_highlight: true,
            eraser_mode: EraserMode::Segment(EraserSize::Medium),
            ink_mode: 0,
            custom_colors: Vec::new(),
            high_contrast: false,
            reduced_motion: false,
            ui_scale: 1.0,
            linux_renderer_pref: 0,
        }
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;

    #[test]
    fn settings_atomic_save_and_load_roundtrips() {
        let tmp = std::env::temp_dir().join("swiftnote_s_settings_v2_test.json");
        let mut s = AppSettings::default();
        assert_eq!(s.pen_slots.len(), 5);
        s.ui_theme = UiThemeMode::Dark;
        s.toolbar_layout = ToolbarLayout::PureTopBar;
        s.blackboard_mode = true;
        s.hold_to_shape_ms = 420;
        s.eraser_mode = EraserMode::Stroke;
        s.ink_mode = 2;
        s.pen_slots[0].color = Color::rgba(0xC3, 0x00, 0x02, 0xFF);
        s.pen_slots[0].width = 1.4;
        s.push_custom_color(Color::rgba(0xC3, 0x00, 0x02, 0xFF));
        s.push_custom_color(Color::rgba(0x10, 0xB9, 0x81, 0xC0));
        s.high_contrast = true;
        s.reduced_motion = true;
        s.ui_scale = 1.25;
        s.linux_renderer_pref = 2;
        s.push_recent_file("C:/notes/math.png".into());
        s.save_atomic(&tmp).unwrap();

        let loaded = AppSettings::load_or_default(&tmp);
        assert_eq!(loaded.schema_version, SETTINGS_SCHEMA_VERSION);
        assert_eq!(loaded.ui_theme, UiThemeMode::Dark);
        assert_eq!(loaded.toolbar_layout, ToolbarLayout::PureTopBar);
        assert!(loaded.blackboard_mode);
        assert!(loaded.high_contrast);
        assert!(loaded.reduced_motion);
        assert!((loaded.ui_scale - 1.25).abs() < 1e-4);
        assert_eq!(loaded.linux_renderer_pref, 2);
        assert_eq!(loaded.hold_to_shape_ms, 420);
        assert_eq!(loaded.eraser_mode, EraserMode::Stroke);
        assert_eq!(loaded.ink_mode, 2);
        assert_eq!(loaded.pen_slots.len(), 5);
        assert_eq!(
            loaded.pen_slots[0].color,
            Color::rgba(0xC3, 0x00, 0x02, 0xFF)
        );
        assert!((loaded.pen_slots[0].width - 1.4).abs() < 1e-4);
        assert_eq!(
            loaded.custom_colors,
            vec![
                Color::rgba(0x10, 0xB9, 0x81, 0xC0),
                Color::rgba(0xC3, 0x00, 0x02, 0xFF),
            ]
        );
        assert_eq!(loaded.recent_files, vec!["C:/notes/math.png".to_string()]);
        let _ = std::fs::remove_file(tmp);
    }
}
