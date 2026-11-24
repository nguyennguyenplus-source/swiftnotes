# Swift Note (`swiftnote-ink`)

A fast, lightweight, low-latency handwriting and digital note-taking application for Linux, written in **Rust** with **GTK4 / Libadwaita** and inspired by *Scrble Ink*.

> **Status:** Early development / Work in progress (WIP)

## Core Goals
- **Ultra-low latency inking:** Wet/Dry ink rendering pipeline with virtualized GPU canvas (`wgpu` / `vello` / GTK4) for smooth writing even on large multi-page notes.
- **Full Stylus Support:** Pressure sensitivity, tilt, eraser tip, barrel buttons, and palm rejection on both Wayland and X11.
- **Signature Workflow Tools:**
  - Close-up **Writing Area** with palm guard and auto-scroll.
  - Interactive **Ruler & Protractor** with stroke snapping.
  - **Vertical Spacer** (single-page & cross-page) to insert or collapse space effortlessly.
  - Stroke & segment eraser with automatic *Back-to-Pen* toggle.
- **Open & Sync-Friendly Storage:** Folder-based notebooks with open vector/image page formats — no monolithic locked database.

## Tech Stack
- **Language:** Rust
- **UI & Input:** GTK4 (`gtk4-rs`) + Libadwaita
- **2D Rendering & Geometry:** `wgpu`, `vello`, `kurbo`, `rstar`
- **PDF & Export:** `pdfium-render` / `poppler`, `krilla`

## Building from Source
*(Coming soon — project scaffolding in progress)*

```bash
git clone [https://github.com/nguyennguyenplus-source/swiftnote-ink.git](https://github.com/nguyennguyenplus-source/swiftnote-ink.git)
cd swiftnote-ink
cargo run
