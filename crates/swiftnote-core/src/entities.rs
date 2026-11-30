//! Live editable vector entities (`ShapeEntity` & `TextEntity`) for Swift Note S & X (`v0.7.0`).
//!
//! - Supports 14 practical STEM & 3D shapes (including `Cube3D` / rectangular prism and `Pyramid3D`
//!   with hidden-edge dashed rendering and live depth/apex deformation).
//! - Local rotated-space hit-testing (`hit_test`) for accurate interaction at any `rotation_rad`.
//! - Supports clean lazy tessellation (`to_outline_strokes`) so the Segment Eraser can erase
//!   individual edge segments of any `ShapeEntity` with 100% Undo fidelity.

use std::f64::consts::PI;

use serde::{Deserialize, Serialize};

use crate::{
    BrushKind, BrushStyle, Color, PagePoint, Rect, Stroke, StrokeId, StrokePattern, StrokePoint,
};

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord, Serialize, Deserialize)]
pub struct ShapeId(pub u64);

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord, Serialize, Deserialize)]
pub struct TextId(pub u64);

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
pub enum ShapeKind {
    Line = 0,
    Arrow = 1,
    DoubleArrow = 2,
    Rectangle = 3,
    Ellipse = 4,
    TriangleIso = 5,
    TriangleRight = 6,
    Diamond = 7,
    Parallelogram = 8,
    Pentagon = 9,
    Hexagon = 10,
    Axes2D = 11,
    /// 3D Rectangular Prism / Cube / Oblique Prism with dashed hidden edges and editable depth offset.
    Cube3D = 12,
    /// 3D Square/Rectangular Pyramid with dashed hidden edges and editable apex offset.
    Pyramid3D = 13,
}

impl ShapeKind {
    #[must_use]
    pub const fn from_u32(v: u32) -> Self {
        match v {
            0 => Self::Line,
            1 => Self::Arrow,
            2 => Self::DoubleArrow,
            3 => Self::Rectangle,
            4 => Self::Ellipse,
            5 => Self::TriangleIso,
            6 => Self::TriangleRight,
            7 => Self::Diamond,
            8 => Self::Parallelogram,
            9 => Self::Pentagon,
            10 => Self::Hexagon,
            11 => Self::Axes2D,
            12 => Self::Cube3D,
            13 => Self::Pyramid3D,
            _ => Self::Rectangle,
        }
    }

    #[must_use]
    pub const fn is_3d(self) -> bool {
        matches!(self, Self::Cube3D | Self::Pyramid3D)
    }

    #[must_use]
    pub const fn is_open_line(self) -> bool {
        matches!(
            self,
            Self::Line | Self::Arrow | Self::DoubleArrow | Self::Axes2D
        )
    }
}

/// Parametric vector shape stored in `ShapeLayer` (fully editable via `S` tool).
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct ShapeEntity {
    pub id: ShapeId,
    pub kind: ShapeKind,
    pub x: f64,
    pub y: f64,
    pub width: f64,
    pub height: f64,
    #[serde(default)]
    pub rotation_rad: f64,
    #[serde(default)]
    pub corner_radius: f64,
    pub stroke_color: Color,
    #[serde(default = "Color::transparent")]
    pub fill_color: Color,
    pub stroke_width: f32,
    #[serde(default = "default_opacity")]
    pub opacity: f32,
    #[serde(default)]
    pub pattern: StrokePattern,
    /// Normalized 3D deformation X (`Cube3D`: depth dx fraction [-0.6..0.6]; `Pyramid3D`: apex x [0..1]).
    #[serde(default = "default_param_x")]
    pub param_x: f32,
    /// Normalized 3D deformation Y (`Cube3D`: depth dy fraction [-0.6..0.6]; `Pyramid3D`: base depth [0.1..0.5]).
    #[serde(default = "default_param_y")]
    pub param_y: f32,
}

fn default_opacity() -> f32 {
    1.0
}

fn default_param_x() -> f32 {
    0.28
}

fn default_param_y() -> f32 {
    -0.24
}

/// Single line segment in local shape coordinates (0..width, 0..height), optionally forced dashed (3D hidden edges).
#[derive(Debug, Clone, Copy)]
pub struct ShapeEdge {
    pub a: PagePoint,
    pub b: PagePoint,
    pub dashed: bool,
}

impl ShapeEntity {
    #[must_use]
    pub fn new(id: ShapeId, kind: ShapeKind, x: f64, y: f64, width: f64, height: f64) -> Self {
        let (px, py) = match kind {
            ShapeKind::Cube3D => (0.28_f32, -0.24_f32),
            ShapeKind::Pyramid3D => (0.50_f32, 0.26_f32),
            _ => (0.0_f32, 0.0_f32),
        };
        Self {
            id,
            kind,
            x,
            y,
            width: width.max(2.0),
            height: height.max(2.0),
            rotation_rad: 0.0,
            corner_radius: 0.0,
            stroke_color: Color::rgb(0x18, 0x18, 0x1B),
            fill_color: Color::rgba(0, 0, 0, 0),
            stroke_width: 2.0,
            opacity: 1.0,
            pattern: StrokePattern::Solid,
            param_x: px,
            param_y: py,
        }
    }

    #[must_use]
    pub fn center(&self) -> PagePoint {
        PagePoint::new(self.x + self.width * 0.5, self.y + self.height * 0.5)
    }

    /// Transforms a page-space point into the shape's unrotated local space `(0..width, 0..height)`.
    #[must_use]
    pub fn page_to_local(&self, pt: PagePoint) -> PagePoint {
        let c = self.center();
        let dx = pt.x - c.x;
        let dy = pt.y - c.y;
        let cos_a = (-self.rotation_rad).cos();
        let sin_a = (-self.rotation_rad).sin();
        let lx = dx * cos_a - dy * sin_a + self.width * 0.5;
        let ly = dx * sin_a + dy * cos_a + self.height * 0.5;
        PagePoint::new(lx, ly)
    }

    /// Transforms a local-space point `(0..width, 0..height)` back into page space.
    #[must_use]
    pub fn local_to_page(&self, local: PagePoint) -> PagePoint {
        let c = self.center();
        let dx = local.x - self.width * 0.5;
        let dy = local.y - self.height * 0.5;
        let cos_a = self.rotation_rad.cos();
        let sin_a = self.rotation_rad.sin();
        PagePoint::new(c.x + dx * cos_a - dy * sin_a, c.y + dx * sin_a + dy * cos_a)
    }

    /// Axis-aligned bounding box in page space enclosing all rotated corners + stroke padding.
    #[must_use]
    pub fn bounds(&self) -> Rect {
        let pad = f64::from(self.stroke_width).max(2.0) + 4.0;
        let corners = [
            self.local_to_page(PagePoint::new(0.0, 0.0)),
            self.local_to_page(PagePoint::new(self.width, 0.0)),
            self.local_to_page(PagePoint::new(self.width, self.height)),
            self.local_to_page(PagePoint::new(0.0, self.height)),
        ];
        let mut min_x = f64::INFINITY;
        let mut min_y = f64::INFINITY;
        let mut max_x = f64::NEG_INFINITY;
        let mut max_y = f64::NEG_INFINITY;
        for pt in corners {
            min_x = min_x.min(pt.x);
            min_y = min_y.min(pt.y);
            max_x = max_x.max(pt.x);
            max_y = max_y.max(pt.y);
        }
        Rect {
            min_x: min_x - pad,
            min_y: min_y - pad,
            max_x: max_x + pad,
            max_y: max_y + pad,
        }
    }

    /// Returns local-space polyline edges for geometric rendering, PDF export, and segment-eraser splitting.
    #[must_use]
    pub fn local_edges(&self) -> Vec<ShapeEdge> {
        let w = self.width.max(2.0);
        let h = self.height.max(2.0);
        let mut edges = Vec::with_capacity(16);
        let mut push = |ax: f64, ay: f64, bx: f64, by: f64, dashed: bool| {
            edges.push(ShapeEdge {
                a: PagePoint::new(ax, ay),
                b: PagePoint::new(bx, by),
                dashed,
            });
        };

        match self.kind {
            ShapeKind::Line => {
                push(0.0, h * 0.5, w, h * 0.5, false);
            }
            ShapeKind::Arrow | ShapeKind::DoubleArrow => {
                let y = h * 0.5;
                let head = (w.min(h) * 0.35).clamp(8.0, 24.0);
                push(0.0, y, w, y, false);
                push(w, y, w - head, y - head * 0.55, false);
                push(w, y, w - head, y + head * 0.55, false);
                if self.kind == ShapeKind::DoubleArrow {
                    push(0.0, y, head, y - head * 0.55, false);
                    push(0.0, y, head, y + head * 0.55, false);
                }
            }
            ShapeKind::Rectangle => {
                let r = self.corner_radius.clamp(0.0, w.min(h) * 0.5);
                if r < 1.0 {
                    push(0.0, 0.0, w, 0.0, false);
                    push(w, 0.0, w, h, false);
                    push(w, h, 0.0, h, false);
                    push(0.0, h, 0.0, 0.0, false);
                } else {
                    // Approximate rounded rectangle cleanly for segment-eraser & PDF fallback
                    let segs = 4usize;
                    let mut pts = Vec::with_capacity(segs * 4 + 4);
                    let arcs = [
                        (w - r, r, -PI * 0.5, 0.0),
                        (w - r, h - r, 0.0, PI * 0.5),
                        (r, h - r, PI * 0.5, PI),
                        (r, r, PI, PI * 1.5),
                    ];
                    for (cx, cy, a0, a1) in arcs {
                        for s in 0..=segs {
                            let t = s as f64 / segs as f64;
                            let ang = a0 + (a1 - a0) * t;
                            pts.push(PagePoint::new(cx + r * ang.cos(), cy + r * ang.sin()));
                        }
                    }
                    for i in 0..pts.len() {
                        let next = pts[(i + 1) % pts.len()];
                        push(pts[i].x, pts[i].y, next.x, next.y, false);
                    }
                }
            }
            ShapeKind::Ellipse => {
                let n = 40usize;
                let rx = w * 0.5;
                let ry = h * 0.5;
                for i in 0..n {
                    let a0 = (i as f64 / n as f64) * 2.0 * PI;
                    let a1 = ((i + 1) as f64 / n as f64) * 2.0 * PI;
                    push(
                        rx + rx * a0.cos(),
                        ry + ry * a0.sin(),
                        rx + rx * a1.cos(),
                        ry + ry * a1.sin(),
                        false,
                    );
                }
            }
            ShapeKind::TriangleIso => {
                push(w * 0.5, 0.0, w, h, false);
                push(w, h, 0.0, h, false);
                push(0.0, h, w * 0.5, 0.0, false);
            }
            ShapeKind::TriangleRight => {
                push(0.0, 0.0, 0.0, h, false);
                push(0.0, h, w, h, false);
                push(w, h, 0.0, 0.0, false);
            }
            ShapeKind::Diamond => {
                push(w * 0.5, 0.0, w, h * 0.5, false);
                push(w, h * 0.5, w * 0.5, h, false);
                push(w * 0.5, h, 0.0, h * 0.5, false);
                push(0.0, h * 0.5, w * 0.5, 0.0, false);
            }
            ShapeKind::Parallelogram => {
                let skew = w * 0.22;
                push(skew, 0.0, w, 0.0, false);
                push(w, 0.0, w - skew, h, false);
                push(w - skew, h, 0.0, h, false);
                push(0.0, h, skew, 0.0, false);
            }
            ShapeKind::Pentagon | ShapeKind::Hexagon => {
                let sides = if self.kind == ShapeKind::Pentagon {
                    5
                } else {
                    6
                };
                let rx = w * 0.5;
                let ry = h * 0.5;
                let start = -PI * 0.5;
                for i in 0..sides {
                    let a0 = start + (i as f64 / f64::from(sides)) * 2.0 * PI;
                    let a1 = start + (((i + 1) % sides) as f64 / f64::from(sides)) * 2.0 * PI;
                    push(
                        rx + rx * a0.cos(),
                        ry + ry * a0.sin(),
                        rx + rx * a1.cos(),
                        ry + ry * a1.sin(),
                        false,
                    );
                }
            }
            ShapeKind::Axes2D => {
                let ox = w * 0.14;
                let oy = h * 0.86;
                let head = (w.min(h) * 0.08).clamp(7.0, 16.0);
                // X axis + arrow
                push(0.0, oy, w, oy, false);
                push(w, oy, w - head, oy - head * 0.55, false);
                push(w, oy, w - head, oy + head * 0.55, false);
                // Y axis + arrow
                push(ox, h, ox, 0.0, false);
                push(ox, 0.0, ox - head * 0.55, head, false);
                push(ox, 0.0, ox + head * 0.55, head, false);
                // Subtle tick marks
                let step = (w.min(h) / 6.0).clamp(18.0, 48.0);
                let mut tx = ox + step;
                while tx < w - head * 1.5 {
                    push(tx, oy - 4.0, tx, oy + 4.0, false);
                    tx += step;
                }
                let mut ty = oy - step;
                while ty > head * 1.5 {
                    push(ox - 4.0, ty, ox + 4.0, ty, false);
                    ty -= step;
                }
            }
            ShapeKind::Cube3D => {
                // Parametric 3D Rectangular Prism / Cube / Oblique Prism!
                // param_x in [-0.48..0.48], param_y in [-0.48..0.48] control back-face offset!
                let dx = w * f64::from(self.param_x.clamp(-0.48, 0.48));
                let dy = h * f64::from(self.param_y.clamp(-0.48, 0.48));
                let fx0 = if dx >= 0.0 { 0.0 } else { -dx };
                let fy0 = if dy >= 0.0 { 0.0 } else { -dy };
                let fw = (w - dx.abs()).max(8.0);
                let fh = (h - dy.abs()).max(8.0);
                let fx1 = fx0 + fw;
                let fy1 = fy0 + fh;

                let bx0 = fx0 + dx;
                let by0 = fy0 + dy;
                let bx1 = fx1 + dx;
                let by1 = fy1 + dy;

                // Front face (all 4 solid)
                push(fx0, fy0, fx1, fy0, false);
                push(fx1, fy0, fx1, fy1, false);
                push(fx1, fy1, fx0, fy1, false);
                push(fx0, fy1, fx0, fy0, false);

                // Back face & connecting edges: determine hidden corner from (dx, dy) quadrant!
                // Back vertex hidden behind front face is the one opposite the protrusion direction.
                let hide_left = dx >= 0.0;
                let hide_bot = dy <= 0.0;
                // Back vertices: 0=(bx0,by0) TL, 1=(bx1,by0) TR, 2=(bx1,by1) BR, 3=(bx0,by1) BL
                let hidden_v: usize = match (hide_left, hide_bot) {
                    (true, true) => 3,   // BL back corner is hidden (standard top-right projection)
                    (false, true) => 2,  // BR back corner is hidden (top-left projection)
                    (true, false) => 0,  // TL back corner is hidden (bottom-right projection)
                    (false, false) => 1, // TR back corner is hidden (bottom-left projection)
                };
                let bpts = [(bx0, by0), (bx1, by0), (bx1, by1), (bx0, by1)];
                let fpts = [(fx0, fy0), (fx1, fy0), (fx1, fy1), (fx0, fy1)];
                for i in 0..4 {
                    let j = (i + 1) % 4;
                    let is_hidden_edge = i == hidden_v || j == hidden_v;
                    push(bpts[i].0, bpts[i].1, bpts[j].0, bpts[j].1, is_hidden_edge);
                    let is_hidden_conn = i == hidden_v;
                    push(fpts[i].0, fpts[i].1, bpts[i].0, bpts[i].1, is_hidden_conn);
                }
            }
            ShapeKind::Pyramid3D => {
                // Parametric 3D Pyramid (regular or oblique via apex param_x, base depth param_y)!
                let ax = w * f64::from(self.param_x.clamp(0.05, 0.95));
                let ay = 0.0;
                let depth_h = h * f64::from(self.param_y.clamp(0.12, 0.45));
                let skew_x = w * 0.24;

                // Base quadrilateral (parallelogram in perspective):
                // Front-Left (0, h), Front-Right (w - skew_x, h), Back-Right (w, h - depth_h), Back-Left (skew_x, h - depth_h)
                let fl = (0.0, h);
                let fr = (w - skew_x, h);
                let br = (w, h - depth_h);
                let bl = (skew_x, h - depth_h);

                // Visible front base edges & right base edge
                push(fl.0, fl.1, fr.0, fr.1, false);
                push(fr.0, fr.1, br.0, br.1, false);
                // Hidden back base edges (dashed!)
                push(br.0, br.1, bl.0, bl.1, true);
                push(bl.0, bl.1, fl.0, fl.1, true);
                // Lateral edges from apex: FL, FR, BR visible; BL hidden behind pyramid body (dashed!)
                push(ax, ay, fl.0, fl.1, false);
                push(ax, ay, fr.0, fr.1, false);
                push(ax, ay, br.0, br.1, false);
                push(ax, ay, bl.0, bl.1, true);
            }
        }
        edges
    }

    /// Hit-tests `page_pt` against the shape (solid fill interior OR edges within `tolerance`).
    #[must_use]
    pub fn hit_test(&self, page_pt: PagePoint, tolerance: f64) -> bool {
        let lp = self.page_to_local(page_pt);
        let tol = tolerance.max(f64::from(self.stroke_width) * 0.5 + 5.0);
        if lp.x < -tol || lp.x > self.width + tol || lp.y < -tol || lp.y > self.height + tol {
            return false;
        }
        // If filled (or closed 3D/2D shape clicked comfortably inside), allow easy selection!
        if !self.kind.is_open_line()
            && self.fill_color.a > 12
            && lp.x >= 0.0
            && lp.x <= self.width
            && lp.y >= 0.0
            && lp.y <= self.height
        {
            return true;
        }
        let tol_sq = tol * tol;
        for edge in self.local_edges() {
            if crate::point_to_segment_dist_sq(lp, edge.a, edge.b) <= tol_sq {
                return true;
            }
        }
        false
    }

    /// Converts each edge of this `ShapeEntity` into crisp vector `Stroke`s so the Segment Eraser
    /// can smoothly erase partial segments of a shape while preserving `Ctrl+Z` restoration!
    #[must_use]
    pub fn to_outline_strokes(&self, mut alloc_id: impl FnMut() -> StrokeId) -> Vec<Stroke> {
        let edges = self.local_edges();
        let mut out = Vec::with_capacity(edges.len());
        let mut base_color = self.stroke_color;
        base_color.a =
            ((f32::from(base_color.a) * self.opacity.clamp(0.05, 1.0)).round() as u8).max(1);

        for edge in edges {
            let pa = self.local_to_page(edge.a);
            let pb = self.local_to_page(edge.b);
            let dist = pa.distance(pb);
            let steps = ((dist / 6.0).ceil() as usize).clamp(2, 64);
            let mut pts = Vec::with_capacity(steps + 1);
            for i in 0..=steps {
                let t = i as f64 / steps as f64;
                pts.push(StrokePoint::simple(
                    pa.x + (pb.x - pa.x) * t,
                    pa.y + (pb.y - pa.y) * t,
                    0.5,
                ));
            }
            let mut style = BrushStyle::new(BrushKind::Pen, base_color, self.stroke_width, 0.0);
            style.pattern = if edge.dashed {
                StrokePattern::Dashed
            } else {
                self.pattern
            };
            if let Some(stroke) = Stroke::new(alloc_id(), style, pts) {
                out.push(stroke);
            }
        }
        out
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default, Serialize, Deserialize)]
pub enum TextAlign {
    #[default]
    Left = 0,
    Center = 1,
    Right = 2,
}

impl TextAlign {
    #[must_use]
    pub const fn from_u32(v: u32) -> Self {
        match v {
            1 => Self::Center,
            2 => Self::Right,
            _ => Self::Left,
        }
    }
}

/// Editable DirectWrite vector text box stored in `TextLayer`.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct TextEntity {
    pub id: TextId,
    pub x: f64,
    pub y: f64,
    pub width: f64,
    pub height: f64,
    #[serde(default)]
    pub rotation_rad: f64,
    pub text: String,
    #[serde(default = "default_font_family")]
    pub font_family: String,
    #[serde(default = "default_font_size")]
    pub font_size: f32,
    pub color: Color,
    #[serde(default)]
    pub bold: bool,
    #[serde(default)]
    pub italic: bool,
    #[serde(default)]
    pub underline: bool,
    #[serde(default)]
    pub align: TextAlign,
    #[serde(default)]
    pub bullet_list: bool,
}

fn default_font_family() -> String {
    "Plus Jakarta Sans".to_string()
}

fn default_font_size() -> f32 {
    16.0
}

impl TextEntity {
    #[must_use]
    pub fn new(id: TextId, x: f64, y: f64, width: f64, height: f64, color: Color) -> Self {
        Self {
            id,
            x,
            y,
            width: width.max(80.0),
            height: height.max(32.0),
            rotation_rad: 0.0,
            text: String::new(),
            font_family: default_font_family(),
            font_size: default_font_size(),
            color,
            bold: false,
            italic: false,
            underline: false,
            align: TextAlign::Left,
            bullet_list: false,
        }
    }

    #[must_use]
    pub fn center(&self) -> PagePoint {
        PagePoint::new(self.x + self.width * 0.5, self.y + self.height * 0.5)
    }

    #[must_use]
    pub fn page_to_local(&self, pt: PagePoint) -> PagePoint {
        let c = self.center();
        let dx = pt.x - c.x;
        let dy = pt.y - c.y;
        let cos_a = (-self.rotation_rad).cos();
        let sin_a = (-self.rotation_rad).sin();
        PagePoint::new(
            dx * cos_a - dy * sin_a + self.width * 0.5,
            dx * sin_a + dy * cos_a + self.height * 0.5,
        )
    }

    #[must_use]
    pub fn local_to_page(&self, local: PagePoint) -> PagePoint {
        let c = self.center();
        let dx = local.x - self.width * 0.5;
        let dy = local.y - self.height * 0.5;
        let cos_a = self.rotation_rad.cos();
        let sin_a = self.rotation_rad.sin();
        PagePoint::new(c.x + dx * cos_a - dy * sin_a, c.y + dx * sin_a + dy * cos_a)
    }

    #[must_use]
    pub fn bounds(&self) -> Rect {
        let corners = [
            self.local_to_page(PagePoint::new(0.0, 0.0)),
            self.local_to_page(PagePoint::new(self.width, 0.0)),
            self.local_to_page(PagePoint::new(self.width, self.height)),
            self.local_to_page(PagePoint::new(0.0, self.height)),
        ];
        let mut min_x = f64::INFINITY;
        let mut min_y = f64::INFINITY;
        let mut max_x = f64::NEG_INFINITY;
        let mut max_y = f64::NEG_INFINITY;
        for pt in corners {
            min_x = min_x.min(pt.x);
            min_y = min_y.min(pt.y);
            max_x = max_x.max(pt.x);
            max_y = max_y.max(pt.y);
        }
        Rect {
            min_x,
            min_y,
            max_x,
            max_y,
        }
    }

    #[must_use]
    pub fn hit_test(&self, page_pt: PagePoint, pad: f64) -> bool {
        let lp = self.page_to_local(page_pt);
        lp.x >= -pad && lp.x <= self.width + pad && lp.y >= -pad && lp.y <= self.height + pad
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;

    #[test]
    fn cube3d_and_pyramid3d_emit_solid_front_and_dashed_hidden_edges() {
        let cube = ShapeEntity::new(ShapeId(1), ShapeKind::Cube3D, 10.0, 20.0, 120.0, 120.0);
        let ce = cube.local_edges();
        assert_eq!(ce.len(), 12);
        assert_eq!(ce.iter().filter(|e| e.dashed).count(), 3);
        assert_eq!(ce.iter().filter(|e| !e.dashed).count(), 9);

        let pyr = ShapeEntity::new(ShapeId(2), ShapeKind::Pyramid3D, 10.0, 20.0, 120.0, 140.0);
        let pe = pyr.local_edges();
        assert_eq!(pe.len(), 8);
        assert_eq!(pe.iter().filter(|e| e.dashed).count(), 3);
        assert_eq!(pe.iter().filter(|e| !e.dashed).count(), 5);
    }

    #[test]
    fn rotated_shape_hit_test_and_outline_tessellation_work() {
        let mut rect =
            ShapeEntity::new(ShapeId(3), ShapeKind::Rectangle, 100.0, 100.0, 100.0, 60.0);
        rect.rotation_rad = PI * 0.25;
        let top_mid = rect.local_to_page(PagePoint::new(50.0, 0.0));
        assert!(rect.hit_test(top_mid, 6.0));
        assert!(!rect.hit_test(PagePoint::new(0.0, 0.0), 4.0));

        let mut next = 1u64;
        let strokes = rect.to_outline_strokes(|| {
            let id = StrokeId(next);
            next += 1;
            id
        });
        assert_eq!(strokes.len(), 4);
    }
}
