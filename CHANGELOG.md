# Changelog

All notable changes to **Swift Note (`swiftnote-ink`)** are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Planned (v0.3.0)
- Close-up Writing Area with Palm Guard and auto-scroll (LTR & RTL).
- Interactive Ruler and Protractor with stroke snapping.
- Vertical Spacer (single-page and cross-page content shifting).
- Lasso & Rectangular Selection with move, scale, rotate, and crop adorners.

## [0.2.5] - 2026-11-24

### Fixed
- **`swiftnote-core`:** Added `ScreenPoint::distance_sq` and `ScreenPoint::distance` (with unit test), fixing the `swiftnote-gtk` build error on `v0.2.4`.
- **`swiftnote-gtk`:** Fixed `clippy::collapsible_match` on `Shift` key release in `window.rs`, achieving 100% zero-warning Ubuntu 24.04 + GTK 4.14 CI pass (`fmt`, full workspace `clippy -D warnings`, `xvfb-run cargo test`, and `cargo build --release`).
- **Process & CI:** Updated `.github/workflows/ci.yml` to emit structured JSON Clippy/rustc annotations and added a mandatory Ubuntu 24.04 CI green gate to `AGENTS.md` before announcing any GTK release.

## [0.2.4] - 2026-11-24

### Added
- **`swiftnote-core` & `swiftnote-gtk`:** Implemented Xournal++'s exact `StrokeStabilizer.cpp` algorithm — Deadzone Preprocessor with **Cusp Detection** (preserves crisp `>90°` corners such as `'2'` and `'x'`) + **Velocity-Integral Gaussian** (`exp(-(sum_v)^2 / (2 * sigma^2))`, default `Light` preset), plus Xournal++ `StrokeHandler.cpp` pressure-0 lift filtering and first-point pressure thickening.
- **`swiftnote-gtk`:** Added New Note button & shortcut (`Ctrl+N`), `PageUp` / `PageDown` page navigation, and optional `SWIFTNOTE_DEBUG_INPUT=1` live hardware event tracing.

### Fixed
- **CRITICAL (`swiftnote-gtk`):** Fixed dropped stroke starts on short rapid strokes (`"x + 2π"` missing top of `2`, bar of `+`, top of `π`) caused by GTK4/Wayland/XInput2 delivering `MotionNotify(BUTTON1_MASK)` before or without `ButtonPress` (identical to Rnote's `gtkgesturestylus.c:120` workaround) — switched `EventControllerLegacy` to `PropagationPhase::Capture`, immediately recovers missed stroke starts from the earliest coalesced backlog point, cleanly supersedes stale button-1 gestures instead of dropping new strokes, and isolates stylus input from stray core-mouse `MotionNotify` interference (`stylus_active` + `ProximityIn`/`ProximityOut` + single-finger touch handling).
- **Performance (`swiftnote-gtk`):** Throttled hover cursor redraws (~33 Hz / `>= 1.5px`) and guarded `grab_focus()` with `!canvas.has_focus()` so 200Hz digitizer hover traffic never saturates 2-core VMs between consecutive letters.

## [0.2.3] - 2026-11-24

### Fixed
- **`swiftnote-gtk`:** Fixed Linux build errors (`AdwApplicationWindowExt` import for `window.set_content`, and dropping temporary `Ref` borrow before moving `state` in `trigger_save_dialog`) and replaced deprecated `CssProvider::load_from_data` with GTK 4.12+ `load_from_string` for zero-warning compilation.

## [0.2.2] - 2026-11-24

### Fixed
- **CRITICAL (`swiftnote-render` & `swiftnote-gtk`):** Fixed a race condition where a stale in-flight background tile could clear `TileCache`'s dirty flag after a newer stroke/erase invalidated the same tile (causing fast strokes to vanish or erased ink to reappear); replaced `dirty` set with per-tile required-generation tracking (`dirty_gen`) and dispatched background tiles in parallel across the Rayon `ThreadPool`.
- **`swiftnote-render` & `swiftnote-gtk`:** Unified rounded Pen/Pencil stroke caps into a single consistently-wound closed semicircle contour (`start_arc`/`end_arc`) — eliminating dark double-alpha endpoint blobs on semi-transparent Pencil strokes while preserving zero winding holes in 1 draw call; matched Wet/Dry Highlighter alpha (`128`) so lifting the pen never shifts opacity.
- **`swiftnote-gtk` & `swiftnote-render`:** Moved PNG Save/Open off the GTK main thread via `gio::spawn_blocking`, made saves atomic (temp file + rename), added PNG `swNK` CRC-32 verification + 64 MiB zip-bomb decompression cap, and added native `gtk4::AlertDialog` error reporting instead of silent log failures.
- **`swiftnote-gtk`:** Fixed stuck `Space`/`Shift` modifiers and stuck drawing gestures when the window loses focus or a compositor `GrabBroken` event occurs; added live redraw on `Shift` press/release; tracked `active_button` so secondary mouse clicks can no longer corrupt or prematurely end an active stroke.
- **`swiftnote-gtk`:** Fixed LRU tile eviction by calling `tile_cache.touch(key)` on rendered visible tiles (and `contains` instead of `get` during texture pruning); bounded `drying_strokes` lifetime on zoom/scroll transitions; pre-computed surface-to-widget offset once per `MotionNotify` instead of per coalesced history sample.
- **`swiftnote-gtk`:** Fixed clicking an already-active Pen button leaving all tool buttons unhighlighted, ensured dragging `Stroke Size` while on Eraser/Laser switches back to the active pen, and wired live document title + unsaved indicator (`•`) into the OS window title.
- **`swiftnote-core`:** Fixed `BrushStyle::max_half_width()` under-inflation for tilted Pencil and wide brushes (preventing clipped tiles and missed eraser hits), accounted for stroke thickness in Segment Eraser, preserved exact original Z-order on Undo/Redo of erases via monotonic `StrokeId` ordering, and added polygon edge-fit + minimum-area validation in `recognize_shape` to stop false-positive snapping on messy loops.

## [0.2.1] - 2026-11-24

### Added
- **Automated Self-Testing & CI:**
  - Added end-to-end headless workflow stress tests (`crates/swiftnote-core/tests/workflow_stress.rs`) covering Ink-to-Shape + brush editing + stabilizer + Segment/Stroke Eraser + Back-to-Pen + Undo/Redo + NaN fuzzing.
  - Added GitHub Actions CI (`.github/workflows/ci.yml`) on `ubuntu-24.04` (matching Zorin OS 18.1 Core) compiling and linting the entire workspace including `swiftnote-gtk` with `libgtk-4-dev`, `libadwaita-1-dev`, and `xvfb`.

### Fixed
- **CRITICAL (`swiftnote-gtk`):** Eliminated the crash when clicking Shape, adjusting pen width, and drawing (caused by `sync_ui` calling `width_scale.set_value(...)` synchronously while `RefCell<EditorState>` was still mutably borrowed). All UI synchronization is now deferred cleanly to the next GLib idle tick via `glib::idle_add_local_once`, making re-entrant `RefCell` borrow panics structurally impossible across the entire app.
- **`swiftnote-render` & `swiftnote-gtk`:** Fixed dry ink appearing slightly softer/blurrier after pen release by upgrading tile quantization to exact `2.0x` integer supersampling (`2^(1/4)` bucket step with `ceil`) and removing the `floor`/`ceil` 1px stretch on tile destination rectangles; `drying_strokes` now also wait until every overlapping tile finishes rendering.

## [0.2.0] - 2026-11-24

### Added
- **Scrble Ink-Inspired Visual Layout (`swiftnote-gtk`):**
  - Custom GTK4 CSS styling (`style.css`) with circular live-colored pen swatch buttons, 16-color circular swatch palette grid, brush glyphs, dynamic Undo/Redo sensitivity, and a subtle bottom status bar (`Page X / Y`, active tool/mode/stabilizer badge, live `Zoom %` controls, Fullscreen toggle).
- **Ink-to-Shape & Straight Line (`swiftnote-core` & `swiftnote-gtk`):**
  - Pure-Rust geometric recognizer (`shape.rs`) snapping hand-drawn Lines, Circles, Ellipses, Rectangles, and Triangles (`G` toggle), plus live **`Shift`-hold straight line preview** while drawing.
- **View & Laser Pointer Mode (`V`):**
  - Glowing fading red laser pointer trail for presenting and reading without altering ink.
- **Editable PNG + Vector Persistence (`swiftnote-core` & `swiftnote-render` & `swiftnote-gtk`):**
  - Save (`Ctrl+S`) & Open (`Ctrl+O`) via native GTK4 `FileDialog` (`xdg-desktop-portal`) writing standard high-DPI viewable `.png` files with an embedded zlib-compressed **`swNK`** ancillary chunk preserving all pages, paper templates, and editable vector strokes.
- **Xournal++ Ergonomics:**
  - Precision live pen-nib dot cursor (matching active color & zoomed size), eraser radius ring, laser cursor, and effortless **Right-click / Middle-click / Spacebar** panning anywhere on canvas.

### Fixed
- **CRITICAL (`swiftnote-gtk`):** Fixed catastrophic diagonal line spikes caused by reading `gdk::TimeCoord::axes()` at indices `0`/`1` instead of GTK 4's actual `GdkAxisUse` indices (`1=X`, `2=Y`, `5=Pressure`, `6=Xtilt`, `7=Ytilt`), plus added a screen-space jump guard against corrupted virtual-tablet history packets.
- **`swiftnote-gtk`:** Snapped tile destination rects to integer pixel boundaries (`floor`/`ceil`), eliminating faint 1px tile boundary seams.

## [0.1.3] - 2026-11-24

### Added
- **`swiftnote-core`:** Integrated a **Xournal++-inspired dual-stage Stroke Stabilizer** (`Deadzone Preprocessor` + `Velocity-Adaptive Gaussian Weighted Averaging`) with `StabilizerPreset` (`Off`, `Light`, `Medium`, `Strong`) and exact tail-point flushing on pen lift (`StrokeSmoother::finish`).
- **`swiftnote-core`:** Added Catmull-Rom curve subdivision inside `StrokeOutlineBuilder` so sparse fast strokes (60Hz mouse or VMware tablets) render as smooth organic curves.
- **`swiftnote-gtk`:** Added a live **Stroke Stabilizer** selector (`Off / Light / Medium / Strong`) in the Paper & Input popover.

### Fixed
- **`swiftnote-render` & `swiftnote-gtk`:** Fixed white holes punched into the start and end caps of every stroke (caused by opposite contour winding when pushing cap circles into the same `FillRule::Winding` ribbon path); caps are now filled in a separate pass with a regression unit test (`pen_stroke_start_and_end_caps_have_no_white_winding_holes`).
- **`swiftnote-gtk`:** Replaced `GestureDrag` + `GestureClick` arbitration with zero-threshold **`EventControllerLegacy`** reading raw `ButtonPress`/`MotionNotify`/`ButtonRelease` + `event.history()` (eliminates the ~8px touch delay that dropped short fast strokes such as Vietnamese accents and `"xin chào"` on VMware-bridged XPPen Deco 640).

### Performance
- **`swiftnote-gtk`:** Replaced the per-motion 4 MB full-window `Pixmap`/`MemoryTexture` upload for Wet Ink with zero-copy GPU vector rendering via GTK 4.14 **`gsk::PathBuilder`** (`append_fill`/`append_stroke`) plus flicker-free `drying_strokes` handoff — wet ink now matches dry ink smoothness at a fraction of the CPU/VMware cost.

## [0.1.2] - 2026-11-24

### Fixed
- **`swiftnote-gtk`:** Fixed runtime `RefCell` re-entrant borrow panic when switching eraser modes (e.g. Stroke Eraser), changing brush types, triggering Back-to-Pen, or pressing `I`/`E` shortcuts by passing `ActiveTool` by value into `on_tool_changed` instead of re-borrowing `EditorState`.

## [0.1.1] - 2026-11-24

### Fixed
- **`swiftnote-gtk`:** Replaced invalid `gdk::InputSource::Eraser` enum variant in `canvas.rs` with `gdk::InputSource::Pen` check (GTK4 reports hardware eraser tips via `gdk::DeviceToolType::Eraser` on a `Pen` input source).
- **`swiftnote-gtk`:** Cleaned up `map(...).unwrap_or(false)` and nested `if` patterns to satisfy strict Rust 1.100 Clippy `-D warnings` checks.

## [0.1.0] - 2026-11-24

### Added
- **Workspace & Engineering Standards:**
  - Initialized 3-crate Rust workspace (`swiftnote-core`, `swiftnote-render`, `swiftnote-gtk`) under `GPL-3.0-or-later`.
  - Added project engineering, Rust, TDD, debugging, and release/versioning guidelines in `AGENTS.md` and `.agents/skills/`.
  - Added one-command Zorin OS 18.1 Core setup and verification script (`scripts/setup-zorin.sh`).
- **`swiftnote-core` (OS-Independent Ink & Document Engine):**
  - Distinct coordinate space newtypes (`ScreenPoint`, `CanvasPoint`, `PagePoint`, `Rect`) and `ViewportTransform` with anchor-preserving zoom (`proptest`-verified).
  - Brush system supporting `Pen`, `Pencil`, `Calligraphy` (nib angle), `HighlighterRound`, and `HighlighterSquare`, plus 5 default quick-access slots.
  - Velocity-adaptive `StrokeSmoother` and reusable scratch-buffer `StrokeOutlineBuilder` for zero hot-path allocations.
  - `rstar` R-Tree `StrokeIndex` (`proptest`-verified against brute-force oracle).
  - `StrokeEraser` and exact polyline-splitting `SegmentEraser` (Small / Medium / Large).
  - `ToolState` state machine with **Back to Pen after each erase** and hardware stylus tail-end eraser override.
  - Multi-page `Document` / `Page` model and bounded `UndoStack` with `DirtyRegion` reporting.
- **`swiftnote-render` (OS-Independent Tiled & Wet-Ink Renderer):**
  - Procedural crisp paper templates (`Blank`, `Ruled`, `MathGrid`, `Dotted`) with automatic contrast adaptation for **Black Paper**.
  - `tiny-skia` brush rasterization (including `Multiply` highlighter blending on light paper and procedural graphite grain for `Pencil`).
  - LRU-bounded `512×512` `TileCache` (128 MiB default ceiling) with `DirtyRect` invalidation and non-blocking `TileWorkerPool`.
  - $O(1)$ incremental `WetInkOverlay` for low-latency active-stroke rendering.
- **`swiftnote-gtk` (Linux Native GTK4 + Libadwaita UI):**
  - Custom GPU-composited `SwiftNoteInkCanvas` widget (`GtkSnapshot` + `gdk4::MemoryTexture` premultiplied RGBA8).
  - Full Wayland `zwp_tablet_v2` & X11 `XInput2` input via `GestureStylus` (pressure, tilt X/Y, high-frequency `backlog()`, hardware eraser tip), `GestureDrag` with Palm Rejection, `GestureZoom`, `Ctrl+Scroll` zoom, and double-tap zoom toggle.
  - Libadwaita `ToolbarView` + `HeaderBar` with 5 pen slots, brush/color/width popover, eraser & Back-to-Pen popover, paper/input settings popover, undo/redo, page management, and keyboard shortcuts (`I`, `E`, `Ctrl+Z`, `Ctrl+Y`, `Ctrl+0/+/-`, `F11`).

### Performance
- Measured with Criterion (release profile):
  - `ribbon_tessellate_500_pts`: ~21.7 µs
  - `rtree_stroke_eraser_10k_strokes`: ~6.9 µs
  - `rtree_segment_eraser_10k_strokes`: ~32.9 µs
  - `render_512x512_tile_200_strokes`: ~6.07 ms (background worker thread)

[Unreleased]: https://github.com/nguyennguyenplus-source/swiftnote-ink/compare/v0.2.1...HEAD
[0.2.1]: https://github.com/nguyennguyenplus-source/swiftnote-ink/compare/v0.2.0...v0.2.1
[0.2.0]: https://github.com/nguyennguyenplus-source/swiftnote-ink/compare/v0.1.3...v0.2.0
[0.1.3]: https://github.com/nguyennguyenplus-source/swiftnote-ink/compare/v0.1.2...v0.1.3
[0.1.2]: https://github.com/nguyennguyenplus-source/swiftnote-ink/compare/v0.1.1...v0.1.2
[0.1.1]: https://github.com/nguyennguyenplus-source/swiftnote-ink/compare/v0.1.0...v0.1.1
[0.1.0]: https://github.com/nguyennguyenplus-source/swiftnote-ink/releases/tag/v0.1.0
