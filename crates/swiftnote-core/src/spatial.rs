use rstar::{RTree, RTreeObject, AABB};

use crate::{PagePoint, Rect, Stroke, StrokeId};

#[derive(Debug, Clone, Copy, PartialEq)]
struct IndexedStroke {
    id: StrokeId,
    bounds: Rect,
}

impl RTreeObject for IndexedStroke {
    type Envelope = AABB<[f64; 2]>;

    fn envelope(&self) -> Self::Envelope {
        AABB::from_corners(
            [self.bounds.min_x, self.bounds.min_y],
            [self.bounds.max_x, self.bounds.max_y],
        )
    }
}

/// R-Tree spatial index accelerating viewport culling and eraser hit-testing to O(log N).
#[derive(Debug, Clone, Default)]
pub struct StrokeIndex {
    tree: RTree<IndexedStroke>,
}

impl StrokeIndex {
    #[must_use]
    pub fn new() -> Self {
        Self { tree: RTree::new() }
    }

    #[must_use]
    pub fn len(&self) -> usize {
        self.tree.size()
    }

    #[must_use]
    pub fn is_empty(&self) -> bool {
        self.tree.size() == 0
    }

    pub fn insert(&mut self, stroke: &Stroke) {
        self.tree.insert(IndexedStroke {
            id: stroke.id,
            bounds: stroke.bounds,
        });
    }

    pub fn remove(&mut self, stroke: &Stroke) -> bool {
        self.tree
            .remove(&IndexedStroke {
                id: stroke.id,
                bounds: stroke.bounds,
            })
            .is_some()
    }

    pub fn clear(&mut self) {
        self.tree = RTree::new();
    }

    /// Returns all stroke IDs whose conservative AABB intersects `rect`.
    pub fn query_rect(&self, rect: Rect) -> impl Iterator<Item = StrokeId> + '_ {
        let env = AABB::from_corners([rect.min_x, rect.min_y], [rect.max_x, rect.max_y]);
        self.tree
            .locate_in_envelope_intersecting(&env)
            .map(|entry| entry.id)
    }

    /// Returns candidate stroke IDs whose AABB intersects the padded segment `(p0, p1)`.
    pub fn query_segment(
        &self,
        p0: PagePoint,
        p1: PagePoint,
        radius: f64,
    ) -> impl Iterator<Item = StrokeId> + '_ {
        let rect = Rect::from_points(p0, p1).expanded(radius);
        self.query_rect(rect)
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use std::collections::BTreeSet;

    use proptest::prelude::*;

    use super::*;
    use crate::{BrushKind, BrushStyle, Color, StrokePoint};

    proptest! {
        #[test]
        fn rtree_matches_bruteforce_oracle(
            stroke_coords in prop::collection::vec(
                (0.0_f64..1000.0, 0.0_f64..1000.0, 0.0_f64..1000.0, 0.0_f64..1000.0),
                1..60
            ),
            qx0 in 0.0_f64..900.0,
            qy0 in 0.0_f64..900.0,
            qw in 1.0_f64..200.0,
            qh in 1.0_f64..200.0,
        ) {
            let style = BrushStyle::new(BrushKind::Pen, Color::BLACK, 3.0, 0.5);
            let mut index = StrokeIndex::new();
            let mut strokes = Vec::with_capacity(stroke_coords.len());

            for (i, (x0, y0, x1, y1)) in stroke_coords.into_iter().enumerate() {
                let s = Stroke::new(
                    StrokeId(i as u64 + 1),
                    style,
                    vec![StrokePoint::simple(x0, y0, 0.5), StrokePoint::simple(x1, y1, 0.5)],
                ).unwrap();
                index.insert(&s);
                strokes.push(s);
            }

            let query = Rect::from_xywh(qx0, qy0, qw, qh);
            let from_tree: BTreeSet<StrokeId> = index.query_rect(query).collect();
            let from_brute: BTreeSet<StrokeId> = strokes
                .iter()
                .filter(|s| s.bounds.intersects(query))
                .map(|s| s.id)
                .collect();

            prop_assert_eq!(from_tree, from_brute);
        }
    }
}
