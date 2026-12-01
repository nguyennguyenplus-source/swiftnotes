<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/images/logo.svg">
  <img src="docs/images/logo.svg" alt="Swift note" width="108">
</picture>

# Swift note

**Write naturally. Ink that keeps up with your pen.**

A native, ultra-low-latency handwriting and PDF study app built in **Rust + C++20** for students, researchers, teachers, and anyone who thinks with a stylus.

[![CI](https://github.com/nguyennguyenplus-source/swiftnotes/actions/workflows/ci.yml/badge.svg)](https://github.com/nguyennguyenplus-source/swiftnotes/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/nguyennguyenplus-source/swiftnotes?include_prereleases&style=flat&label=release&color=007AFF)](https://github.com/nguyennguyenplus-source/swiftnotes/releases)
[![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11%20%7C%20Linux%20x64-18181B?style=flat)](#download)
[![Bundle](https://img.shields.io/badge/portable%20zip-~2.0%20MB-2E7D32?style=flat)](#why-swift-note)
[![Idle CPU](https://img.shields.io/badge/idle%20CPU-0%25-007AFF?style=flat)](#why-swift-note)
[![License](https://img.shields.io/badge/license-PolyForm%20NC%201.0.0-6E6E73?style=flat)](LICENSE)

[Download](#download) · [Features](#features) · [Shortcuts](#keyboard-shortcuts) · [Architecture](#architecture--open-swnote-format) · [Changelog](CHANGELOG.md) · [FAQ](#faq)

<br>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/hero-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/images/hero-light.png">
  <img src="docs/images/hero-light.png" alt="Swift note workspace" width="960">
</picture>

<sub>Automatically adapts to your GitHub Light or Dark theme · Shown above: 240Hz vector ink, 3D geometry &amp; Non-Destructive Blackboard Mode</sub>

</div>

---

## Why Swift note?

Most modern note-taking apps wrap a web browser in Electron, consume hundreds of megabytes of RAM, lag behind fast handwriting, or lock your notebooks inside proprietary cloud subscriptions. **Swift note** is engineered from scratch as a pure native desktop application:

| Metric | Swift note S | Why it matters |
|---|---|---|
| **Portable Bundle** | **~2.0 MB** (0 external DLLs) | Instant download & cold start; runs straight from any folder or USB drive |
| **Idle CPU Usage** | **0.0%** (`INFINITE` wait loop) | Zero background timers when you stop writing — preserves laptop battery |
| **Stylus Pipeline** | **240Hz+** raw `WM_POINTER` / Wayland | Direct GPU `ID2D1Ink` (Windows) & cached dry-layer Cairo (Linux) with optional Nib Prediction |
| **Wet-to-Dry Fidelity** | **0.00 px** shift (25%–800% zoom) | Live wet ink and committed dry ink share the exact same Bezier math & pressure curve |
| **Storage & Privacy** | **100% Offline** open `.swnote` ZIP | Optional **Zero-Knowledge E2EE** (`Argon2id + AES-256-GCM`) & OneDrive / Google Drive Vault |

---

## Features

### Natural 240Hz ink & customizable brushes

Choose from **Pen**, **Pencil** (natural graphite grain), **Calligraphy** (angled ribbon nib), and **Round / Square Highlighters** that layer cleanly behind your ink. Customize up to 10 quick pen slots, line patterns (`Solid`, `Dashed`, `Dotted`), thickness presets, custom HSV/RGBA colors, and a **cusp-preserving stabilizer** that smooths shaky lines without rounding off sharp corners.

<div align="center">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/writing-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/images/writing-light.png">
  <img src="docs/images/writing-light.png" alt="Four brush types and pen configuration popover" width="880">
</picture>
</div>

- **Smart Erasing:** Whole-stroke or pixel-accurate segment eraser, **Pencil-Only Eraser**, automatic **Back to Pen After Erase**, and optional **Scribble-to-Erase** zig-zag gesture (single atomic Undo step).
- **Custom Pressure Curve Gamma (`0.40 – 2.20`):** Tune pen feel from feather-light to firm with a live curve preview in Settings.

---

### STEM shapes, 3D solids & Pro Ruler / Protractor

Draw roughly and pause briefly (**Hold-to-Shape**) to snap clean lines, circles, and 90° boxes — or insert 14 editable parametric shapes including 2D coordinate axes and **3D Cube & Pyramid** with automatic dashed hidden edges. Pair them with **7 paper templates** (Math Grid, Ruled, Dotted, Cornell, **Isometric 3D**, **Music Staves**, Blank), custom line spacing, and a magnetic **Pro Ruler & Protractor** (`R`) with 15° snap.

<div align="center">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/shapes-ruler-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/images/shapes-ruler-light.png">
  <img src="docs/images/shapes-ruler-light.png" alt="Isometric 3D shapes and Pro Ruler at 30 degrees" width="880">
</picture>
</div>

---

### Side-by-Side Split-View, 1,000+ page PDFs & Audio Sync-to-Ink

Open massive textbooks (1,300+ pages) instantaneously with lazy GPU paging and full **PDF Table of Contents (`Outline`)** navigation in the sidebar. Press **`Ctrl+\`** to open **Side-by-Side Split-View** — scroll and zoom your reference PDF independently on the right, copy PDF page text in one click, and write clean notes on the left.

<div align="center">
<img src="docs/images/splitview-pdf.png" alt="Side-by-Side Split-View with 1357-page Calculus textbook, Outline sidebar, and handwritten notes" width="880">
</div>

- **Lossless Vector PDF Export:** Exports crisp vector ink, shapes, and Unicode text directly over the original PDF pages without rasterizing text — keeping every exported PDF searchable and print-sharp.
- **Audio Sync-to-Ink (`Ctrl+Shift+R`):** Record lecture audio directly inside `.swnote` files; every stroke written during recording is timestamp-linked and glows in sync during playback via the floating Audio Pill.
- **Bidirectional `.xopp` & Editable PNG:** Open and save **Xournal++ (`.xopp`)** notebooks or export dual-theme **editable PNG** files.

---

### Non-Destructive Blackboard Mode

Press **`B`** at any time to switch between crisp daylight paper and eye-friendly **Blackboard Mode**. Black and gray ink automatically invert to clean chalk white while chromatic blues, reds, greens, and highlighters stay vivid — and your underlying ink is never altered, so you can export either a **Clean Print White PDF** or a **Blackboard PDF** from the exact same notebook.

<table>
<tr>
<td align="center" width="50%">
<img src="docs/images/hero-light.png" alt="Light Paper Mode"><br>
<sub><b>Porcelain Light Mode</b> · Print-ready daylight canvas</sub>
</td>
<td align="center" width="50%">
<img src="docs/images/hero-dark.png" alt="Non-Destructive Blackboard Mode"><br>
<sub><b>Blackboard Mode (<code>B</code>)</b> · Zero-glare dark study canvas</sub>
</td>
</tr>
</table>

---

### Smart selection, Vertical Spacer & Vietnamese first-class

Drag a marquee (`S`) or lasso (`L`) to select strokes, shapes, text boxes, and cropped images together with a floating **Contextual Bar** for instant styling, duplication, rotation, and deletion. Need room mid-page? Use the **Vertical Spacer (`V`)** to shift strokes, shapes, text, and images down or up atomically in one drag.

<div align="center">
<img src="docs/images/select-text.png" alt="Unified selection, floating contextual bar, and native Vietnamese text box" width="880">
</div>

- **First-Class Vietnamese & Bilingual UI:** Native IME support for **UniKey, EVKey, Windows Telex/VNI** (Windows) and **Fcitx5 / IBus** (Linux), instant **Vietnamese accent-insensitive search** (`Ctrl+F` and Notebook Library: typing `"giai tich"` finds `"Giải tích"`), and one-click English / Tiếng Việt UI switching.
- **Presentation Ready (`P`):** Two-mode **Laser Pointer** with classic fading Trail and dim-surround **Spotlight Mode**, plus distraction-free **Focus Mode (`Tab`)**.

---

### Deep customization, Cloud Vault & Zero-Knowledge E2EE

Every workflow feature is user-configurable inside a clean, macOS-inspired 5-tab **Settings** modal. Store your notebooks locally or point your **Notebook Vault** directly to **OneDrive**, **Google Drive**, or any custom folder with **Cloud Conflict-Safe Save** and optional per-notebook **Zero-Knowledge End-to-End Encryption** (`Argon2id + AES-256-GCM` + 32-character Recovery Key).

<table>
<tr>
<td align="center" width="50%">
<img src="docs/images/settings-pens.png" alt="Pens and Ink Settings with Pressure Curve Gamma"><br>
<sub><b>Pens &amp; Ink</b> · Nib Prediction, Scribble-to-Erase &amp; live Pressure Curve Gamma</sub>
</td>
<td align="center" width="50%">
<img src="docs/images/settings-vault.png" alt="Vault and Security Settings with Cloud Sync and E2EE"><br>
<sub><b>Vault &amp; Security</b> · Cloud folder presets, Conflict-Safe Save &amp; Argon2id E2EE</sub>
</td>
</tr>
</table>

---

## Download

Portable builds with SHA-256 checksums for **Windows** and **Linux** are published on the [**Releases**](https://github.com/nguyennguyenplus-source/swiftnotes/releases) page — no installer or account required.

| Platform | Architecture & Backend | Download & Run |
|---|---|---|
| **Windows 10 / 11** | `x86_64` · Direct3D 11 + Direct2D 1.3 + DirectWrite + `WM_POINTER` | Download `SwiftNoteS-v*-win64.zip`, extract, run `SwiftNoteS.exe` |
| **Linux** *(Ubuntu 24.04, Zorin OS 18, Fedora, Arch…)* | `x86_64` · Native C++20 GTK4 + Cairo + Pango + Poppler-GLib (Wayland & X11) | Download `SwiftNoteS-v*-linux-x64.tar.gz`, extract, run `./SwiftNoteS` |

> **Recommended:** Any Windows Ink or Linux libinput stylus device (Surface Pen, Wacom, Huion, XP-Pen, Lenovo/HP active pens). Mouse and trackpad are fully supported.
>
> **Windows SmartScreen note:** Because Swift note is a free, open-source app without a paid Authenticode certificate, Windows Defender SmartScreen may show *"Windows protected your PC"* on first launch. Click **More info → Run anyway** (all release binaries are built transparently via GitHub Actions and include `.sha256` checksums).

<details>
<summary><strong>Linux runtime dependencies (Ubuntu / Zorin OS / Debian)</strong></summary>

```bash
sudo apt update
sudo apt install -y libgtk-4-1 libcairo2 libpango-1.0-0 libpangocairo-1.0-0 libfontconfig1 libpoppler-glib8
```

*(If running inside a VM such as VMware without 3D acceleration, launch with `GSK_RENDERER=cairo ./SwiftNoteS`.)*

</details>

<details>
<summary><strong>Build from source (Developers — Windows &amp; Linux)</strong></summary>

**Windows (Rust stable + Visual Studio 2022 C++ / CMake / Ninja):**
```powershell
git clone https://github.com/nguyennguyenplus-source/swiftnotes.git
cd swiftnotes
cargo test --workspace --exclude swiftnote-gtk
./scripts/build-win.ps1 -Test
./scripts/package-win.ps1 -SkipBuild
```

**Linux (Rust stable + GCC/Clang + CMake + Ninja + GTK4/Poppler dev headers):**
```bash
sudo apt install -y build-essential cmake ninja-build pkg-config \
  libgtk-4-dev libcairo2-dev libpango1.0-dev libfontconfig-dev libpoppler-glib-dev
git clone https://github.com/nguyennguyenplus-source/swiftnotes.git
cd swiftnotes
chmod +x ./scripts/build-linux.sh
./scripts/build-linux.sh --test
./native/build-linux/SwiftNoteS
```

See [CONTRIBUTING.md](CONTRIBUTING.md) for architecture boundaries, testing, and coding guidelines.

</details>

---

## Keyboard shortcuts

All single-key tool shortcuts can be rebound inside **Settings → Shortcuts**.

| Shortcut | Action | Shortcut | Action |
|---|---|---|---|
| `I` | Pen tool (`1–9`, `0` quick slots) | `E` | Eraser |
| `S` / `L` | Select marquee / Lasso | `G` | 14 STEM & 3D Shapes |
| `T` | Text box | `V` | Vertical Spacer |
| `R` | Pro Ruler & Protractor | `P` | Laser Pointer (Trail / Spotlight) |
| `B` | Toggle Blackboard Mode | `Tab` | Toggle Focus Mode |
| `N` | Add new page | `F11` | Fullscreen |
| `Ctrl+\` | Toggle Side-by-Side Split-View | `Ctrl+Shift+R` | Record / Stop Audio Sync-to-Ink |
| `Ctrl+F` | In-Document Find Bar | `Ctrl+B` | Toggle Page / Outline Sidebar |
| `Ctrl+S` | Save `.swnote` (`Ctrl+Shift+S` Save As) | `Ctrl+Shift+E` | Export Vector PDF |
| `Ctrl+Z` / `Ctrl+Y` | Undo / Redo | `Ctrl+D` | Duplicate selection |
| `Ctrl+V` | Paste clipboard image or text | `Shift` + draw | Snap straight line / 15° ruler |
| `Ctrl` + scroll | Smooth zoom (`Ctrl+0` reset 100%) | `Space` + drag | Pan canvas |

---

## Architecture & open `.swnote` format

Swift note separates OS-independent logic from platform GPU/input code across a strict, layout-verified C-ABI boundary (`swiftnote-ffi`, panic-guarded):

- **Rust Core (`crates/swiftnote-core`, `swiftnote-render`, `swiftnote-ffi`):** Document graph, `rstar` R-Tree spatial index, cusp-preserving stabilizer, pressure gamma, segment eraser, shape recognition, undo/redo command stack, lossless Vector PDF overlay exporter, PDF outline & text extractor, background atomic auto-save, and Argon2id + AES-256-GCM E2EE.
- **C++20 Native Frontend (`native/`):** Shared editor controller (`src/app/`) paired with Direct3D 11 / Direct2D 1.3 + `WM_POINTER` on Windows (`src/platform/win32/`) and GTK4 + Cairo/Pango + Poppler-GLib on Linux (`src/platform/linux/`).
- **Open `.swnote` Container:** Standard ZIP archive storing `manifest.json`, per-page compressed `.snpage` vector shards, verbatim embedded PDFs (`assets/pdf/<sha256>.pdf`), lossless pasted images, and optional synchronized lecture audio (`assets/audio/<sha256>.wav`) — with unknown-field round-trip preservation for future compatibility.

---

## FAQ

**Is Swift note free?**
Yes. Swift note is completely free for personal, educational, academic, and other noncommercial use under the [PolyForm Noncommercial License 1.0.0](LICENSE).

**Do I need an account or internet connection?**
No. Swift note works 100% offline with zero telemetry. If you want cross-device sync, simply point your Vault folder to OneDrive, Google Drive, Syncthing, or any synced directory.

**Can other people view my exported notes?**
- **PDF export (`Ctrl+Shift+E`):** Opens in any PDF viewer on Windows, macOS, Linux, iOS, or Android with searchable vector ink and text.
- **`.swnote` file:** Opens natively in Swift note across both Windows and Linux with full editability (strokes, shapes, PDF backgrounds, audio clips, and optional E2EE).

**Which styluses are supported?**
Any Windows Ink-compatible pen (Surface Pen, Wacom, Huion, XP-Pen, active laptop styluses) and Linux Wayland/XInput2 graphics tablets.

---

## Feedback & Security

- Found a bug or have a feature idea? Open an [issue](https://github.com/nguyennguyenplus-source/swiftnotes/issues).
- Security disclosures: see [SECURITY.md](SECURITY.md).
- Full release history: see [CHANGELOG.md](CHANGELOG.md).

## License

Swift note is licensed under the [PolyForm Noncommercial License 1.0.0](LICENSE). Bundled open-source fonts and icons retain their respective licenses — see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

<div align="center">
<sub>Built with Rust &amp; C++20 · Direct2D 1.3 (Windows) · GTK4 + Cairo (Linux) · Open <code>.swnote</code> format</sub>
</div>
