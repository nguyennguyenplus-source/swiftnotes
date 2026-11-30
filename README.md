<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/images/logo.svg">
  <img src="docs/images/logo.svg" alt="Swift note" width="112">
</picture>

# Swift note

**Write naturally. Ink that keeps up with your pen.**

A fast, lightweight, completely free handwriting and note-taking app for students, researchers, teachers and anyone who thinks with a stylus.

[![CI](https://github.com/nguyennguyenplus-source/swiftnotes/actions/workflows/ci.yml/badge.svg)](https://github.com/nguyennguyenplus-source/swiftnotes/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/nguyennguyenplus-source/swiftnotes?include_prereleases&label=version)](https://github.com/nguyennguyenplus-source/swiftnotes/releases)
[![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11%20%7C%20Linux%20x64-0078D4)](#download)
[![License](https://img.shields.io/badge/license-PolyForm%20Noncommercial%201.0.0-blue)](LICENSE)

[Download](#download) · [Features](#features) · [Shortcuts](#keyboard-shortcuts) · [Changelog](CHANGELOG.md) · [Contributing](CONTRIBUTING.md) · [FAQ](#faq)

<img src="docs/images/hero.png" alt="Swift note main window" width="900">

</div>

---

## Why Swift note?

- **Ink that feels like paper.** Strokes follow your pen with almost no delay, stay razor-sharp at any zoom level, and look the same while you write and after you lift the pen.
- **Light on your computer.** It starts quickly, uses little memory, and uses `0%` CPU while you are not writing, so it will not drain your laptop battery.
- **Made for study and STEM.** Perfect shapes, 3D solids, graph paper, Cornell notes and lossless PDF annotation are built in.
- **Private & Researcher-Ready (E2EE + Cloud Vault).** Everything is saved in open `.swnote` files with optional **Zero-Knowledge End-to-End Encryption (`Argon2id + AES-256-GCM`)**, recovery keys, and user-configurable **OneDrive / Google Drive / Local** vault folders with conflict-safe saving.
- **Vietnamese first-class.** Type with UniKey, EVKey or the Windows Vietnamese keyboard (Telex/VNI) directly in text boxes, search your Notebook Library without typing accents (`"giai tich"` → `"Giải tích 1.swnote"`), and switch seamlessly between English and Vietnamese UI.

## Features

### Natural writing

Pen, pencil, calligraphy and highlighter, each with adjustable color, thickness and pressure sensitivity. Built-in stabilization smooths shaky lines without rounding off sharp corners.

<img src="docs/images/writing.png" alt="Handwriting with different pens" width="800">

### Erase exactly what you want

Erase a whole stroke or just the part you touch. After erasing, the app switches back to your pen automatically. You can also erase pencil strokes only and leave pens and highlights untouched.

### Perfect shapes in one gesture

Draw roughly and hold the pen, and your sketch snaps into a clean shape. Shapes stay editable: resize, rotate, change corner radius and color at any time.

14 shapes are included: lines, arrows, rectangles, ellipses, triangles, diamond, parallelogram, pentagon, hexagon, 2D axes, and **3D cube and pyramid** with automatic dashed hidden edges, which is ideal for geometry notes.

<img src="docs/images/shapes.png" alt="Editable shapes and 3D solids" width="800">

### Text, Offline LaTeX Math (`$...$`), Audio Sync & Split-View

Click anywhere to add a text box with full Vietnamese typing (UniKey/EVKey/Fcitx5/IBus), 7 fonts, bold, italic, underline, alignment, bullet lists, and **offline LaTeX math rendering** (`$...$` / `$$...$$`, e.g., `$$\int_0^\infty e^{-x^2} dx$$` rendered live and exported to Vector PDF). Press `Ctrl+\` for **Side-by-Side Split-View** with a draggable divider and one-click **Copy PDF Page Text**, or `Ctrl+Shift+R` for **Audio Sync-to-Ink** lecture recording that highlights your handwritten strokes in sync with playback.

### Select, move and format

Drag a box around anything to select strokes, shapes, text and images together. A floating bar appears next to your selection for quick color, thickness, style, duplicate and delete. Pasted images can be moved, rotated and cropped without losing the original.

<img src="docs/images/select.png" alt="Selection and floating toolbar" width="800">

### Blackboard mode

Switch to a dark canvas in one key press. Black and gray ink flips to white while your blue, red, green and highlight colors stay the same. Export a clean white PDF for printing, or a blackboard PDF, from the same note.

<table>
<tr>
<td><img src="docs/images/blackboard-light.png" alt="Light mode"></td>
<td><img src="docs/images/blackboard-dark.png" alt="Blackboard mode"></td>
</tr>
</table>

### PDF annotation, `.xopp` & vector export

Open multi-page PDFs (even 1,000+ page textbooks with lazy GPU paging) and write on top of them. Export your notes to **searchable vector PDF** (overlaying vector ink directly onto the original PDF without rasterizing text), **Blackboard PDF**, or **editable PNG**. Bidirectional **Xournal++ (`.xopp`)** import/export is also supported.

### Multiple pages and quick navigation

A page sidebar shows thumbnails of every page. Drag to scroll with smooth momentum, jump to a page, and add pages as you go.

### Notebook Library, Cloud Vault & End-to-End Encryption (E2EE)

Click the **Swift note** logo to open your Notebook Library with instant **Vietnamese accent-insensitive search**, filter pills (`All`, `Pinned`, `Encrypted`, `PDF`), and pin-to-top favorites. Configure your Vault folder in **Settings → Vault & Security** (pick **OneDrive**, **Google Drive**, **Local Documents**, or any custom folder), enable **Cloud Conflict-Safe Save**, and optionally protect sensitive research notes with **Zero-Knowledge Per-Shard E2EE (`Argon2id + AES-256-GCM`)** and a 32-character Recovery Key.

## Download

> Swift note is in active development (`v0.9.2`). Portable Windows & Linux x64 builds and checksums are published on the [Releases](https://github.com/nguyennguyenplus-source/swiftnotes/releases) page.

| Platform | Status |
|---|---|
| Windows 10 / 11 (64-bit) | Available now (Direct2D 1.3 + DirectWrite + `WM_POINTER` 240Hz+) |
| Linux (64-bit, Wayland & X11) | Available now (Native C++20 GTK4 + Cairo + Pango + Poppler-GLib; Skia/Vulkan GPU upgrade planned for `v0.9.2`) |

**Recommended:** a Windows or Linux device with a stylus or touch screen. Mouse and trackpad also work.

<details>
<summary><strong>Build from source (Developers)</strong></summary>

```powershell
# Windows (requires Rust stable + Visual Studio 2022 C++ / CMake / Ninja)
git clone https://github.com/nguyennguyenplus-source/swiftnotes.git
cd swiftnotes
cargo test
./scripts/build-win.ps1 -Test
./scripts/package-win.ps1 -SkipBuild
```

See [CONTRIBUTING.md](CONTRIBUTING.md) for architecture details, Linux build instructions, and coding guidelines.

</details>

## Keyboard shortcuts

| Key | Action | Key | Action |
|---|---|---|---|
| `I` | Pen | `T` | Text |
| `E` | Eraser | `S` | Select |
| `G` | Shapes | `B` | Blackboard mode |
| `V` | Vertical Spacer | `R` | Ruler & Protractor |
| `Shift` + draw | Straight line | `Space` + drag | Pan canvas |
| `Ctrl+Z` / `Ctrl+Y` | Undo / Redo | `Ctrl+S` | Save |
| `Ctrl+D` | Duplicate | `Ctrl+V` | Paste text or image |
| `Ctrl` + scroll | Zoom | `Ctrl+0` | Reset zoom to 100% |

All single-key tool shortcuts can be customized inside **Settings → Shortcuts**.

## Coming soon

- Cross-platform Linux C++20 GPU backend (Skia / Vulkan + Wayland/X11)
- PDF text highlighting, Split-View excerpts with backlinks, and offline LaTeX
- Audio Sync-to-Ink (Opus) & Direct Cloud Delta Sync (Google Drive / OneDrive / WebDAV)
- Android Native low-latency stylus app

## FAQ

**Is it free?**
Yes! Swift note is completely free for personal, educational and other noncommercial use. See [License](#license).

**Do I need an account or internet connection?**
No. Swift note works 100% offline and stores your notes locally or in your chosen OneDrive / Google Drive folder — with optional End-to-End Encryption.

**Where are my notes stored?**
In open `.swnote` files inside your chosen Vault folder (Local, OneDrive, Google Drive, or any custom directory). The original PDF is embedded unchanged, so your annotations never alter it.

**Which pens are supported?**
Any Windows Ink-compatible stylus (Surface Pen, Wacom, Huion, XP-Pen, and active pens on touch laptops).

## Feedback & Security

- Found a bug or have an idea? Please open an [issue](https://github.com/nguyennguyenplus-source/swiftnotes/issues).
- For security issues, see [SECURITY.md](SECURITY.md).
- For release history, see [CHANGELOG.md](CHANGELOG.md).

## License

Swift note is licensed under the [PolyForm Noncommercial License 1.0.0](LICENSE). It is free for noncommercial use, and commercial use requires separate permission. Bundled fonts and icons keep their own open-source licenses — see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

<sub>Built with Rust and C++20 · Direct2D 1.3 / DirectWrite · `.swnote` document format</sub>
