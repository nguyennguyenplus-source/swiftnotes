use std::collections::{HashMap, HashSet, VecDeque};
use std::sync::mpsc::{self, Receiver, SyncSender};
use std::sync::{Arc, Mutex};

use rayon::{ThreadPool, ThreadPoolBuilder};
use swiftnote_core::{Page, PageId, Rect, StrokeOutlineBuilder};
use tiny_skia::{Pixmap, Transform};

use crate::error::RenderError;
use crate::paper::draw_paper;
use crate::stroke_painter::paint_stroke;

/// Tile edge length in physical pixels (`512x512` => 1 MiB premultiplied RGBA8 per tile).
pub const TILE_SIZE: u32 = 512;

/// Default hard memory ceiling for cached tiles (128 MiB -> 128 tiles, friendly to 5.8 GiB VMs).
pub const DEFAULT_CACHE_MAX_BYTES: usize = 128 * 1024 * 1024;

// Power-of-two fractional step (`2^(1/4)`) so buckets 0, 4, 8, 12 hit EXACT 1x, 2x, 4x, 8x
// scales with clean integer supersampling (zero fractional blur when Wet Ink dries to tiles!).
const ZOOM_BUCKET_BASE: f64 = 1.189_207_115_002_721; // 2_f64.powf(0.25)

/// Quantizes continuous `zoom * scale_factor` into logarithmic zoom buckets with 2x supersampling
/// (`ceil` so dry tiles are NEVER upscaled from a lower resolution than the screen).
#[must_use]
pub fn zoom_bucket_for(effective_scale: f64) -> i16 {
    let clamped = if effective_scale.is_finite() {
        effective_scale.clamp(0.25, 8.0)
    } else {
        1.0
    };
    let supersampled = (clamped * 2.0).clamp(1.0, 8.0);
    ((supersampled.ln() / ZOOM_BUCKET_BASE.ln()) - 1e-9).ceil() as i16
}

/// Converts a quantized zoom bucket back to its rasterization scale (pixels per page unit).
#[must_use]
pub fn scale_for_bucket(bucket: i16) -> f64 {
    ZOOM_BUCKET_BASE.powi(i32::from(bucket)).clamp(0.5, 8.0)
}

/// Unique key identifying a rasterized page tile.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub struct TileKey {
    pub page_id: PageId,
    pub tx: i32,
    pub ty: i32,
    pub zoom_bucket: i16,
}

impl TileKey {
    /// Returns the page-space rectangle covered by this tile.
    #[must_use]
    pub fn page_rect(self) -> Rect {
        let scale = scale_for_bucket(self.zoom_bucket);
        let tile_page_span = f64::from(TILE_SIZE) / scale;
        let min_x = f64::from(self.tx) * tile_page_span;
        let min_y = f64::from(self.ty) * tile_page_span;
        Rect::from_xywh(min_x, min_y, tile_page_span, tile_page_span)
    }
}

/// Rasterized premultiplied RGBA8 tile bitmap (zero-copy compatible with `gdk4::MemoryTexture`).
#[derive(Debug, Clone)]
pub struct TileBitmap {
    pub width: u32,
    pub height: u32,
    pub generation: u64,
    pub rgba_premul: Vec<u8>,
}

impl TileBitmap {
    #[must_use]
    pub fn byte_len(&self) -> usize {
        self.rgba_premul.len()
    }
}

/// Renders a single tile synchronously using `tiny-skia`.
pub fn render_tile(page: &Page, key: TileKey, generation: u64) -> Result<TileBitmap, RenderError> {
    let mut pixmap = Pixmap::new(TILE_SIZE, TILE_SIZE).ok_or(RenderError::PixmapAllocation {
        width: TILE_SIZE,
        height: TILE_SIZE,
    })?;

    let scale = scale_for_bucket(key.zoom_bucket);
    let tile_page_rect = key.page_rect();
    let transform = Transform::from_scale(scale as f32, scale as f32).pre_translate(
        -(tile_page_rect.min_x as f32),
        -(tile_page_rect.min_y as f32),
    );

    let mut pm = pixmap.as_mut();
    draw_paper(&mut pm, page, tile_page_rect, transform);

    let is_dark = page.background.is_dark();
    let mut scratch = StrokeOutlineBuilder::with_capacity(128);
    // Slightly inflate query rect so anti-aliased edges right on tile borders stay seamless.
    let query_rect = tile_page_rect.expanded(2.0 / scale);
    for stroke in page.strokes_in_rect_ordered(query_rect) {
        paint_stroke(&mut pm, stroke, transform, is_dark, &mut scratch);
    }

    Ok(TileBitmap {
        width: TILE_SIZE,
        height: TILE_SIZE,
        generation,
        rgba_premul: pixmap.take(),
    })
}

/// Returns all [`TileKey`]s needed to cover `visible_page_rect` on `page` at `zoom_bucket`.
#[must_use]
pub fn visible_tile_keys(page: &Page, visible_page_rect: Rect, zoom_bucket: i16) -> Vec<TileKey> {
    let min_x = visible_page_rect.min_x.max(0.0);
    let min_y = visible_page_rect.min_y.max(0.0);
    let max_x = visible_page_rect.max_x.min(page.size.width);
    let max_y = visible_page_rect.max_y.min(page.size.height);
    if max_x <= min_x || max_y <= min_y {
        return Vec::new();
    }

    let scale = scale_for_bucket(zoom_bucket);
    let span = f64::from(TILE_SIZE) / scale;

    let tx0 = (min_x / span).floor().max(0.0) as i32;
    let ty0 = (min_y / span).floor().max(0.0) as i32;
    let tx1 = ((max_x / span).ceil() as i32 - 1).max(tx0);
    let ty1 = ((max_y / span).ceil() as i32 - 1).max(ty0);

    let mut keys = Vec::with_capacity(((tx1 - tx0 + 1) * (ty1 - ty0 + 1)) as usize);
    for ty in ty0..=ty1 {
        for tx in tx0..=tx1 {
            keys.push(TileKey {
                page_id: page.id,
                tx,
                ty,
                zoom_bucket,
            });
        }
    }
    keys
}

/// LRU-bounded cache of rasterized tiles with per-tile dirty generation tracking.
#[derive(Debug)]
pub struct TileCache {
    max_bytes: usize,
    current_bytes: usize,
    generation: u64,
    entries: HashMap<TileKey, TileBitmap>,
    lru: VecDeque<TileKey>,
    /// Tracks the minimum required generation for each invalidated tile so a stale in-flight
    /// background render can NEVER falsely clear a newer invalidation!
    dirty_gen: HashMap<TileKey, u64>,
}

impl Default for TileCache {
    fn default() -> Self {
        Self::new(DEFAULT_CACHE_MAX_BYTES)
    }
}

impl TileCache {
    #[must_use]
    pub fn new(max_bytes: usize) -> Self {
        let min_one_tile = (TILE_SIZE as usize) * (TILE_SIZE as usize) * 4;
        Self {
            max_bytes: max_bytes.max(min_one_tile),
            current_bytes: 0,
            generation: 1,
            entries: HashMap::new(),
            lru: VecDeque::new(),
            dirty_gen: HashMap::new(),
        }
    }

    #[must_use]
    pub const fn generation(&self) -> u64 {
        self.generation
    }

    #[must_use]
    pub const fn current_bytes(&self) -> usize {
        self.current_bytes
    }

    #[must_use]
    pub fn len(&self) -> usize {
        self.entries.len()
    }

    #[must_use]
    pub fn is_empty(&self) -> bool {
        self.entries.is_empty()
    }

    /// Returns `true` if `key` is present in the cache (without altering LRU order).
    #[must_use]
    pub fn contains(&self, key: TileKey) -> bool {
        self.entries.contains_key(&key)
    }

    /// Marks `key` as recently used if cached (call during frame rendering so visible tiles stay hot).
    pub fn touch(&mut self, key: TileKey) {
        if self.entries.contains_key(&key) {
            self.touch_lru(key);
        }
    }

    /// Returns a cached tile and marks it recently used. Note: may return a dirty stale tile
    /// so the UI can keep displaying it while a fresh background rasterization completes.
    pub fn get(&mut self, key: TileKey) -> Option<&TileBitmap> {
        if self.entries.contains_key(&key) {
            self.touch_lru(key);
            self.entries.get(&key)
        } else {
            None
        }
    }

    /// Returns `true` if `key` needs rasterization (either missing or invalidated).
    #[must_use]
    pub fn needs_render(&self, key: TileKey) -> bool {
        !self.entries.contains_key(&key) || self.dirty_gen.contains_key(&key)
    }

    /// Inserts a newly rasterized tile and enforces the hard memory ceiling via LRU eviction.
    /// Returns `true` if the tile STILL requires a newer generation render (stale arrival).
    pub fn insert(&mut self, key: TileKey, bitmap: TileBitmap) -> bool {
        if let Some(prev) = self.entries.get(&key) {
            if bitmap.generation < prev.generation {
                return self.needs_render(key);
            }
            self.current_bytes = self.current_bytes.saturating_sub(prev.byte_len());
        }
        let gen = bitmap.generation;
        self.current_bytes += bitmap.byte_len();
        self.entries.insert(key, bitmap);

        if let Some(&required_gen) = self.dirty_gen.get(&key) {
            if gen >= required_gen {
                self.dirty_gen.remove(&key);
            }
        }

        self.touch_lru(key);
        self.evict_to_budget();
        self.dirty_gen.contains_key(&key)
    }

    /// Marks every cached tile on `page_id` intersecting `dirty_rect` as needing re-render.
    pub fn invalidate_rect(&mut self, page_id: PageId, dirty_rect: Rect) {
        self.generation += 1;
        let gen = self.generation;
        for &key in self.entries.keys() {
            if key.page_id == page_id && key.page_rect().intersects(dirty_rect) {
                self.dirty_gen.insert(key, gen);
            }
        }
    }

    /// Marks every cached tile on `page_id` as dirty (e.g. after changing paper color/template).
    pub fn invalidate_page(&mut self, page_id: PageId) {
        self.generation += 1;
        let gen = self.generation;
        for &key in self.entries.keys() {
            if key.page_id == page_id {
                self.dirty_gen.insert(key, gen);
            }
        }
    }

    fn touch_lru(&mut self, key: TileKey) {
        if self.lru.back() == Some(&key) {
            return;
        }
        self.lru.retain(|k| *k != key);
        self.lru.push_back(key);
    }

    fn evict_to_budget(&mut self) {
        while self.current_bytes > self.max_bytes {
            let Some(oldest) = self.lru.pop_front() else {
                break;
            };
            if let Some(removed) = self.entries.remove(&oldest) {
                self.current_bytes = self.current_bytes.saturating_sub(removed.byte_len());
                self.dirty_gen.remove(&oldest);
            }
        }
    }
}

/// Completed background tile job delivered back to the UI thread.
#[derive(Debug)]
pub struct CompletedTile {
    pub key: TileKey,
    pub bitmap: TileBitmap,
}

struct TileJob {
    page: Arc<Page>,
    key: TileKey,
    generation: u64,
}

/// Non-blocking background tile rasterizer backed by a bounded channel and Rayon thread pool.
pub struct TileWorkerPool {
    pool: Arc<ThreadPool>,
    tx: SyncSender<TileJob>,
    rx: Receiver<CompletedTile>,
    in_flight: Arc<Mutex<HashSet<TileKey>>>,
}

impl TileWorkerPool {
    /// Creates a worker pool with `num_threads` (0 = auto-detect, capped at 4 for low-RAM VMs).
    pub fn new(num_threads: usize) -> Result<Self, RenderError> {
        let threads = if num_threads == 0 {
            std::thread::available_parallelism()
                .map(|n| n.get().clamp(1, 4))
                .unwrap_or(2)
        } else {
            num_threads
        };

        let pool = Arc::new(
            ThreadPoolBuilder::new()
                .num_threads(threads)
                .thread_name(|i| format!("swiftnote-tile-{i}"))
                .build()
                .map_err(|e| RenderError::ThreadPoolInit(e.to_string()))?,
        );

        let (job_tx, job_rx) = mpsc::sync_channel::<TileJob>(64);
        let (done_tx, done_rx) = mpsc::sync_channel::<CompletedTile>(64);
        let in_flight = Arc::new(Mutex::new(HashSet::new()));

        let pool_clone = Arc::clone(&pool);
        let in_flight_clone = Arc::clone(&in_flight);
        std::thread::Builder::new()
            .name("swiftnote-tile-dispatcher".into())
            .spawn(move || {
                while let Ok(job) = job_rx.recv() {
                    let done = done_tx.clone();
                    let flight = Arc::clone(&in_flight_clone);
                    pool_clone.spawn(move || {
                        if let Ok(bitmap) = render_tile(&job.page, job.key, job.generation) {
                            let _ = done.try_send(CompletedTile {
                                key: job.key,
                                bitmap,
                            });
                        }
                        if let Ok(mut guard) = flight.lock() {
                            guard.remove(&job.key);
                        }
                    });
                }
            })
            .map_err(|e| RenderError::ThreadPoolInit(e.to_string()))?;

        Ok(Self {
            pool,
            tx: job_tx,
            rx: done_rx,
            in_flight,
        })
    }

    /// Queues a tile for background rasterization if not already in-flight (non-blocking).
    pub fn schedule(&self, page: Arc<Page>, key: TileKey, generation: u64) -> bool {
        let Ok(mut guard) = self.in_flight.lock() else {
            return false;
        };
        if !guard.insert(key) {
            return false;
        }
        drop(guard);

        let sent = self
            .tx
            .try_send(TileJob {
                page,
                key,
                generation,
            })
            .is_ok();
        if !sent {
            if let Ok(mut guard) = self.in_flight.lock() {
                guard.remove(&key);
            }
        }
        sent
    }

    /// Drains all completed tiles without blocking the UI thread.
    pub fn drain_completed(&self, out: &mut Vec<CompletedTile>) {
        while let Ok(tile) = self.rx.try_recv() {
            out.push(tile);
        }
    }

    /// Renders a batch of tiles in parallel synchronously (useful for initial first-frame warmup).
    pub fn render_batch_parallel(
        &self,
        page: &Page,
        keys: &[TileKey],
        generation: u64,
    ) -> Vec<CompletedTile> {
        use rayon::prelude::*;
        self.pool.install(|| {
            keys.par_iter()
                .filter_map(|&key| {
                    render_tile(page, key, generation)
                        .ok()
                        .map(|bitmap| CompletedTile { key, bitmap })
                })
                .collect()
        })
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;
    use swiftnote_core::{BrushKind, BrushStyle, Color, PageSize, Stroke, StrokePoint};

    #[test]
    fn tile_cache_enforces_lru_memory_budget() {
        let one_tile_bytes = (TILE_SIZE as usize) * (TILE_SIZE as usize) * 4;
        let mut cache = TileCache::new(one_tile_bytes * 2);

        for tx in 0..4 {
            let key = TileKey {
                page_id: PageId(1),
                tx,
                ty: 0,
                zoom_bucket: 0,
            };
            cache.insert(
                key,
                TileBitmap {
                    width: TILE_SIZE,
                    height: TILE_SIZE,
                    generation: 1,
                    rgba_premul: vec![0; one_tile_bytes],
                },
            );
        }

        assert_eq!(cache.len(), 2);
        assert!(cache.current_bytes() <= one_tile_bytes * 2);
        // Oldest tiles (0, 1) evicted; newest (2, 3) retained.
        assert!(cache
            .get(TileKey {
                page_id: PageId(1),
                tx: 0,
                ty: 0,
                zoom_bucket: 0
            })
            .is_none());
        assert!(cache
            .get(TileKey {
                page_id: PageId(1),
                tx: 3,
                ty: 0,
                zoom_bucket: 0
            })
            .is_some());
    }

    #[test]
    fn dirty_rect_invalidates_only_overlapping_tiles() {
        let one_tile_bytes = (TILE_SIZE as usize) * (TILE_SIZE as usize) * 4;
        let mut cache = TileCache::new(one_tile_bytes * 8);
        let k0 = TileKey {
            page_id: PageId(1),
            tx: 0,
            ty: 0,
            zoom_bucket: 0,
        };
        let k1 = TileKey {
            page_id: PageId(1),
            tx: 1,
            ty: 1,
            zoom_bucket: 0,
        };
        for k in [k0, k1] {
            cache.insert(
                k,
                TileBitmap {
                    width: TILE_SIZE,
                    height: TILE_SIZE,
                    generation: 1,
                    rgba_premul: vec![0; one_tile_bytes],
                },
            );
        }
        assert!(!cache.needs_render(k0));
        assert!(!cache.needs_render(k1));

        cache.invalidate_rect(PageId(1), Rect::from_xywh(10.0, 10.0, 50.0, 50.0));
        assert!(cache.needs_render(k0));
        assert!(!cache.needs_render(k1));
    }

    #[test]
    fn render_tile_draws_non_blank_stroke_pixels() {
        let mut page = Page::new(PageId(1), PageSize::LETTER_PORTRAIT);
        page.background = Color::WHITE;
        let style = BrushStyle::new(BrushKind::Pen, Color::BLACK, 6.0, 0.5);
        let id = page.alloc_stroke_id();
        let stroke = Stroke::new(
            id,
            style,
            vec![
                StrokePoint::simple(40.0, 40.0, 0.8),
                StrokePoint::simple(160.0, 160.0, 0.8),
            ],
        )
        .unwrap();
        page.insert_stroke(stroke);

        let key = TileKey {
            page_id: PageId(1),
            tx: 0,
            ty: 0,
            zoom_bucket: 0,
        };
        let bmp = render_tile(&page, key, 1).unwrap();
        assert_eq!(bmp.rgba_premul.len(), (TILE_SIZE * TILE_SIZE * 4) as usize);

        // Verify dark ink pixels exist along the diagonal around (100, 100)
        let px_idx = ((100 * TILE_SIZE + 100) * 4) as usize;
        assert!(
            bmp.rgba_premul[px_idx] < 60,
            "expected dark ink pixel at (100, 100)"
        );
    }

    #[test]
    fn zoom_bucket_supersamples_exactly_2x_at_100_percent() {
        let bucket_100 = zoom_bucket_for(1.0);
        let scale_100 = scale_for_bucket(bucket_100);
        assert!(
            (scale_100 - 2.0).abs() < 1e-6,
            "expected exact 2.0x supersampling at 100% zoom, got {scale_100}"
        );
        // HiDPI 2x display at 100% zoom should supersample cleanly to 4.0x
        let bucket_hidpi = zoom_bucket_for(2.0);
        let scale_hidpi = scale_for_bucket(bucket_hidpi);
        assert!(
            (scale_hidpi - 4.0).abs() < 1e-6,
            "expected exact 4.0x supersampling at 2.0 effective scale, got {scale_hidpi}"
        );
    }

    #[test]
    fn stale_inflight_tile_does_not_clear_newer_dirty_invalidation() {
        let one_tile_bytes = (TILE_SIZE as usize) * (TILE_SIZE as usize) * 4;
        let mut cache = TileCache::new(one_tile_bytes * 4);
        let key = TileKey {
            page_id: PageId(1),
            tx: 0,
            ty: 0,
            zoom_bucket: 0,
        };
        let make_bmp = |generation| TileBitmap {
            width: TILE_SIZE,
            height: TILE_SIZE,
            generation,
            rgba_premul: vec![0; one_tile_bytes],
        };

        // Initial clean tile at gen 1
        assert!(!cache.insert(key, make_bmp(1)));
        assert!(!cache.needs_render(key));

        // Stroke A invalidates -> gen 2; background job for gen 2 starts
        cache.invalidate_rect(PageId(1), Rect::from_xywh(10.0, 10.0, 40.0, 40.0));
        let gen_a = cache.generation();
        // Stroke B invalidates before gen 2 completes -> gen 3
        cache.invalidate_rect(PageId(1), Rect::from_xywh(20.0, 20.0, 40.0, 40.0));
        let gen_b = cache.generation();
        assert!(gen_b > gen_a);

        // Stale gen 2 completes: MUST NOT mark tile clean!
        assert!(cache.insert(key, make_bmp(gen_a)));
        assert!(
            cache.needs_render(key),
            "stale in-flight tile falsely cleared dirty flag!"
        );

        // Fresh gen 3 completes: NOW tile becomes clean!
        assert!(!cache.insert(key, make_bmp(gen_b)));
        assert!(!cache.needs_render(key));
    }

    #[test]
    fn touch_keeps_visible_tile_hot_against_lru_eviction() {
        let one_tile_bytes = (TILE_SIZE as usize) * (TILE_SIZE as usize) * 4;
        let mut cache = TileCache::new(one_tile_bytes * 2);
        let k = |tx| TileKey {
            page_id: PageId(1),
            tx,
            ty: 0,
            zoom_bucket: 0,
        };
        let bmp = || TileBitmap {
            width: TILE_SIZE,
            height: TILE_SIZE,
            generation: 1,
            rgba_premul: vec![0; one_tile_bytes],
        };

        cache.insert(k(0), bmp());
        cache.insert(k(1), bmp());
        // Simulate rendering frame touching k(0) so k(1) becomes LRU
        cache.touch(k(0));
        cache.insert(k(2), bmp());

        assert!(cache.contains(k(0)), "touched visible tile was evicted!");
        assert!(!cache.contains(k(1)), "LRU tile should have been evicted");
        assert!(cache.contains(k(2)));
    }
}
