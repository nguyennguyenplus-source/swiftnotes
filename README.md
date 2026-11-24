# Swift Note (`swiftnote-ink`)

A fast, lightweight, low-latency handwriting and digital note-taking application for Linux, written in **Rust** with **GTK4 / Libadwaita** and inspired by *Scrble Ink*.

> **Status:** `v0.2.0` — Scrble Ink Visual Layout + Xournal++ Stabilizer & Zero-Latency Input + Ink-to-Shape + Laser Pointer + Editable PNG Save/Open

## Core Goals
- **Ultra-low latency inking:** Wet/Dry ink rendering pipeline with tiled virtualized canvas (and extensible GPU backend) for smooth writing even on large multi-page notes.
- **Full Stylus Support:** Pressure sensitivity, tilt, hardware eraser tip, high-frequency stylus backlog, and palm rejection on both Wayland (`zwp_tablet_v2`) and X11 (`XInput2`).
- **Signature Workflow Tools:**
  - Close-up **Writing Area** with palm guard and auto-scroll *(Phase 2)*.
  - Interactive **Ruler & Protractor** with stroke snapping *(Phase 2)*.
  - **Vertical Spacer** (single-page & cross-page) to insert or collapse space effortlessly *(Phase 2)*.
  - Stroke & segment eraser with automatic **Back to Pen** toggle *(Implemented in v0.1.0)*.
- **Open & Sync-Friendly Storage:** Folder-based notebooks with open vector/image page formats — no monolithic locked database *(Phase 4)*.

## Architecture & Workspace Layout

```text
crates/
├── swiftnote-core/     # OS-independent ink geometry, smoothing, rstar R-Tree, Segment/Stroke Eraser, ToolState, UndoStack
├── swiftnote-render/   # OS-independent procedural paper, tiny-skia brushes, LRU TileCache + worker pool, WetInkOverlay
└── swiftnote-gtk/      # Linux native GTK4 + Libadwaita UI (binary: swiftnote)
```

## Tech Stack
- **Language:** Rust (Workspace, Edition 2021)
- **UI & Input:** GTK4 (`gtk4-rs` 0.9 / GTK 4.14) + Libadwaita (`0.7` / 1.5)
- **2D Rendering & Geometry:** `tiny-skia`, `rayon`, `rstar` (R-Tree spatial index)
- **Testing & Benchmarks:** `proptest`, `rstest`, `criterion`
- **Planned PDF & Export:** `pdfium-render` / `poppler`, `krilla`

## Building from Source (Linux — Zorin OS 18.1 Core / Ubuntu 24.04+)

```bash
git clone https://github.com/nguyennguyenplus-source/swiftnote-ink.git
cd swiftnote-ink
chmod +x scripts/setup-zorin.sh
./scripts/setup-zorin.sh
cargo run --release -p swiftnote-gtk --bin swiftnote
```

> **Tip for VMware Shared Folders:** Set `export CARGO_TARGET_DIR="$HOME/swiftnote-target"` before building so Cargo compiles on the Linux filesystem instead of the shared mount.

### Headless Tests & Benchmarks (Linux or Windows)

```bash
cargo fmt --all --check
cargo clippy -p swiftnote-core -p swiftnote-render --all-targets -- -D warnings
cargo test -p swiftnote-core -p swiftnote-render
cargo bench -p swiftnote-core --bench ink_benchmarks
cargo bench -p swiftnote-render --bench render_benchmarks
```

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `I` | Switch to active Pen |
| `E` | Switch to Eraser |
| `V` | Switch to Laser Pointer / View |
| `G` | Toggle Ink-to-Shape & Line |
| Hold `Shift` (while drawing) | Live Straight-Line Snap |
| Hold `Space` / Right-Click / Middle-Click | Pan Canvas |
| `Ctrl+S` / `Ctrl+Shift+S` | Save / Save As Editable PNG |
| `Ctrl+O` | Open Editable PNG |
| `Ctrl+Z` / `Ctrl+Y` | Undo / Redo |
| `Ctrl+Scroll` / `Ctrl++` / `Ctrl+-` | Zoom In / Out |
| `Ctrl+0` | Reset Zoom to 100% |
| `F11` | Toggle Full Screen |

## Releases & Changelog

See [CHANGELOG.md](CHANGELOG.md) for detailed version history following Semantic Versioning.

## License

Licensed under the [GNU General Public License v3.0](LICENSE) (`GPL-3.0-or-later`).
