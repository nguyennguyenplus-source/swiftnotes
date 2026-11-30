# Swift Note S

**Ultra-smooth, lightweight handwriting & note-taking app with GPU-accelerated, ultra-low-latency inking — Windows-first, Linux-ready.**

> **Status:** `v0.7.0` (pre-1.0, active development). Source code will be published here soon.

Swift Note S (`SNS`, binary `SwiftNoteS.exe`) is a simple and effective note-taking app for stylus users, students and STEM learners. It aims to match or beat the ink smoothness, sharpness and input-to-photon latency of Scrble Ink, while keeping RAM and idle CPU usage minimal (`0%` idle CPU, bounded GPU/PDF caches, background auto-save with no jank).

## Highlights

- **Ultra-low-latency inking:** raw `WM_POINTER` stylus input (240 Hz+, HIMETRIC precision), Direct3D 11 + Direct2D 1.3 `ID2D1Ink`, DXGI flip-model swap chain. Wet and dry ink share the same Bézier math, so there is no wet-to-dry shift and ink stays vector-sharp from 25% to 800% zoom.
- **Pens & eraser:** pen, pencil, calligraphy, highlighter, cusp-preserving stabilizer, stroke and segment eraser (with auto "back to pen"), and a pencil-only eraser mode.
- **Editable vector shapes:** 14 parametric shapes (line, arrow, rectangle, ellipse, triangles, polygons, 2D axes, `Cube3D`, `Pyramid3D` with automatic dashed hidden edges). Hold-to-Shape and Ink-to-Shape create live editable objects.
- **Text with Vietnamese IME:** DirectWrite vector textboxes with native Telex/VNI support (UniKey, EVKey, Windows IME), 7 curated fonts and rich formatting.
- **Pro-grade selection:** marquee and additive multi-select, group move/duplicate/delete as atomic undo steps, non-destructive image crop, and a floating contextual formatting bar.
- **Blackboard mode:** non-destructive dark canvas with smart ink color mapping. Export to a clean white PDF or a blackboard PDF.
- **PDF & export:** vector PDF export (shapes, text, cropped and rotated images) and PNG export.
- **Open `.swnote` format:** a ZIP container that embeds the original PDFs verbatim, stores per-page compressed vector shards and content-addressed assets, and round-trips unknown fields.

## Architecture

| Layer | Technology | Role |
|---|---|---|
| Core (`swiftnote-core`) | Rust | Document model, multi-page sheets, `rstar` R-Tree spatial index, stabilizer, erasers, lasso, Ink-to-Shape, undo/redo |
| Render (`swiftnote-render`) | Rust | Procedural paper, brushes, tile cache |
| FFI (`swiftnote-ffi`) | Rust `staticlib` | Zero-alloc C ABI between Rust and C++ |
| Frontend (`native/`) | C++20 | Cross-platform editor controller, Win32 Direct2D/DirectWrite backend, future Linux backend (Skia/Vulkan, Wayland/X11) |

## Roadmap

- Close-Up Writing Area with palm guard and auto-advance
- Vertical Spacer across strokes, shapes, text and images
- Linux GPU backend (Skia/Vulkan + Wayland/XInput2)
- `.xopp` (Xournal++) import
- `v1.0.0`: full Scrble Ink parity and production-ready Windows + Linux builds

## Versioning

Follows [Semantic Versioning](https://semver.org/). Release notes are kept in `CHANGELOG.md` ([Keep a Changelog](https://keepachangelog.com/en/1.1.0/) format).

## License

Licensed under the [PolyForm Noncommercial License 1.0.0](LICENSE) — free for personal, educational and other **noncommercial** use. Commercial use requires separate permission.

Bundled third-party assets (Plus Jakarta Sans, Patrick Hand, Microsoft Fluent System Icons, etc.) keep their own licenses; see `THIRD_PARTY_NOTICES.md` once the source is published.
