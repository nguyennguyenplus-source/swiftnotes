use serde::{Deserialize, Serialize};

/// Straight (non-premultiplied) 8-bit RGBA color.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize)]
pub struct Color {
    pub r: u8,
    pub g: u8,
    pub b: u8,
    pub a: u8,
}

impl Color {
    pub const BLACK: Self = Self::rgb(0x18, 0x18, 0x1B);
    pub const WHITE: Self = Self::rgb(0xFF, 0xFF, 0xFF);
    pub const BLUE: Self = Self::rgb(0x12, 0x56, 0x87);
    pub const RED: Self = Self::rgb(0xD3, 0x2F, 0x2F);
    pub const GREEN: Self = Self::rgb(0x2E, 0x7D, 0x32);
    pub const HIGHLIGHTER_YELLOW: Self = Self::rgba(0xFF, 0xEB, 0x3B, 0x80);
    pub const PENCIL_GRAPHITE: Self = Self::rgba(0x37, 0x41, 0x51, 0xD8);
    pub const PAPER_CREAM: Self = Self::rgb(0xFD, 0xFB, 0xF0);
    pub const PAPER_BLACK: Self = Self::rgb(0x14, 0x16, 0x1A);

    #[must_use]
    pub const fn rgb(r: u8, g: u8, b: u8) -> Self {
        Self { r, g, b, a: 255 }
    }

    #[must_use]
    pub const fn rgba(r: u8, g: u8, b: u8, a: u8) -> Self {
        Self { r, g, b, a }
    }

    /// Relative luminance heuristic in `[0.0, 1.0]` used to adapt ruled/grid line contrast.
    #[must_use]
    pub fn is_dark(self) -> bool {
        let luma =
            0.2126 * f64::from(self.r) + 0.7152 * f64::from(self.g) + 0.0722 * f64::from(self.b);
        luma < 110.0
    }
}

/// Brush tip types mirroring Scrble Ink v6.8.6.0 (`PenPen`, `PenPencil`, `PenCalligraphy`,
/// `PenHighlighter` round and squared).
#[derive(Debug, Clone, Copy, PartialEq, Serialize, Deserialize)]
pub enum BrushKind {
    Pen,
    Pencil,
    Calligraphy {
        /// Nib angle in radians (default ~40 degrees = ~0.698 rad).
        nib_angle_rad: f32,
    },
    HighlighterRound,
    HighlighterSquare,
}

impl BrushKind {
    pub const DEFAULT_CALLIGRAPHY_ANGLE: f32 = 0.698_131_7; // 40 degrees

    #[must_use]
    pub const fn is_highlighter(self) -> bool {
        matches!(self, Self::HighlighterRound | Self::HighlighterSquare)
    }
}

/// Full visual and pressure configuration for a brush slot.
#[derive(Debug, Clone, Copy, PartialEq, Serialize, Deserialize)]
pub struct BrushStyle {
    pub kind: BrushKind,
    pub color: Color,
    /// Base stroke width in page-local logical pixels.
    pub width: f32,
    /// Pressure sensitivity in `[0.0, 1.0]` (`0.0` = uniform width).
    pub pressure_sensitivity: f32,
}

impl BrushStyle {
    pub const MIN_WIDTH: f32 = 0.5;
    pub const MAX_WIDTH: f32 = 80.0;

    #[must_use]
    pub fn new(kind: BrushKind, color: Color, width: f32, pressure_sensitivity: f32) -> Self {
        let safe_width = if width.is_finite() {
            width.clamp(Self::MIN_WIDTH, Self::MAX_WIDTH)
        } else {
            2.5
        };
        let safe_sens = if pressure_sensitivity.is_finite() {
            pressure_sensitivity.clamp(0.0, 1.0)
        } else {
            0.5
        };
        Self {
            kind,
            color,
            width: safe_width,
            pressure_sensitivity: safe_sens,
        }
    }

    /// Maximum half-width used to inflate bounding boxes conservatively so tilted pencils,
    /// high-pressure strokes, square highlighter caps, and Catmull-Rom curves never clip.
    #[must_use]
    pub fn max_half_width(self) -> f64 {
        let w = f64::from(self.width);
        match self.kind {
            BrushKind::Pencil => w * 1.35 + 2.5,
            BrushKind::HighlighterRound | BrushKind::HighlighterSquare => w * 0.85 + 1.0,
            BrushKind::Pen | BrushKind::Calligraphy { .. } => w * 0.90 + 1.0,
        }
    }

    /// Default 5 quick-access pen slots modeled after Scrble Ink's PenToolbar.
    #[must_use]
    pub fn default_slots() -> Vec<Self> {
        vec![
            Self::new(BrushKind::Pen, Color::BLACK, 2.8, 0.65),
            Self::new(BrushKind::Pen, Color::BLUE, 2.8, 0.65),
            Self::new(BrushKind::Pen, Color::RED, 2.8, 0.65),
            Self::new(
                BrushKind::HighlighterRound,
                Color::HIGHLIGHTER_YELLOW,
                20.0,
                0.0,
            ),
            Self::new(BrushKind::Pencil, Color::PENCIL_GRAPHITE, 3.5, 0.75),
        ]
    }
}

/// Segment eraser sizes matching Scrble Ink (`EraserSegmentSmall/Medium/Large`).
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize)]
pub enum EraserSize {
    Small,
    Medium,
    Large,
}

impl EraserSize {
    /// Eraser radius in page-local logical pixels.
    #[must_use]
    pub const fn radius_px(self) -> f64 {
        match self {
            Self::Small => 6.0,
            Self::Medium => 14.0,
            Self::Large => 28.0,
        }
    }
}

/// Eraser behavior modes matching Scrble Ink.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize)]
pub enum EraserMode {
    Stroke,
    Segment(EraserSize),
}

impl EraserMode {
    /// Hit radius in page-local logical pixels.
    #[must_use]
    pub const fn radius_px(self) -> f64 {
        match self {
            Self::Stroke => 8.0,
            Self::Segment(size) => size.radius_px(),
        }
    }
}

/// Input modes matching Scrble Ink (`DigitizerPen`, `DigitizerPenNoPressure`, `FingerCapacitivePen`).
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize)]
pub enum InputMode {
    /// Stylus inks with pressure/tilt; touch pans/zooms only (palm rejection).
    DigitizerPen,
    /// Stylus inks with fixed pressure = 0.5; touch pans/zooms only.
    DigitizerNoPressure,
    /// Touch, capacitive pen, and mouse all draw directly.
    TouchOrMouse,
}

/// Procedural crisp paper backgrounds available in Phase 1.
#[derive(Debug, Clone, Copy, PartialEq, Serialize, Deserialize)]
pub enum PaperTemplate {
    Blank,
    Ruled { spacing_px: f64 },
    MathGrid { spacing_px: f64 },
    Dotted { spacing_px: f64 },
}

impl Default for PaperTemplate {
    fn default() -> Self {
        Self::Ruled { spacing_px: 32.0 }
    }
}
