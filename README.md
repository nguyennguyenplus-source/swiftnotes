<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/images/logo.svg">
  <img src="docs/images/logo.svg" alt="Swift note S" width="108">
</picture>

# Swift note S

**Write naturally. Ink that keeps up with your pen.**

A native, ultra-low-latency handwriting and PDF study app built from scratch in **Rust + C++20** for students, researchers, teachers, and anyone who thinks with a stylus.

[![CI](https://github.com/nguyennguyenplus-source/swiftnotes/actions/workflows/ci.yml/badge.svg)](https://github.com/nguyennguyenplus-source/swiftnotes/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/nguyennguyenplus-source/swiftnotes?include_prereleases&style=flat&label=release&color=007AFF)](https://github.com/nguyennguyenplus-source/swiftnotes/releases)
[![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11%20%7C%20Linux%20x64-18181B?style=flat)](#download--quick-start)
[![Installer](https://img.shields.io/badge/win64%20setup-~1.6%20MB-2E7D32?style=flat)](#download--quick-start)
[![Idle CPU](https://img.shields.io/badge/idle%20CPU-0%25-007AFF?style=flat)](#why-swift-note-s)
[![License](https://img.shields.io/badge/license-PolyForm%20NC%201.0.0-6E6E73?style=flat)](LICENSE)

**English** | [Tiếng Việt](README.vi.md)

[Official Website](https://nguyennguyenplus-source.github.io/swiftnotes/en.html) · [Download](#download--quick-start) · [Features](#features) · [Formats](#supported-formats) · [Shortcuts](#keyboard-shortcuts) · [Roadmap](#roadmap--known-limitations) · [FAQ](#faq) · [Feedback](#feedback--bug-reports)

<br>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/hero-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/images/hero-light.png">
  <img src="docs/images/hero-light.png" alt="Swift note S workspace" width="960">
</picture>

<sub>Automatically adapts to GitHub Light or Dark theme · Shown above: 240Hz vector ink, 3D geometry &amp; Non-Destructive Blackboard Mode</sub>

</div>

> [!NOTE]
> **Public Beta (`v0.9.7`) — Windows 10/11 & Linux x64:** **Swift note S** is ready for daily note-taking, large textbook PDF annotation, multi-tab study workflows, and community testing. Feedback, bug reports, and feature ideas are warmly welcomed in [GitHub Issues](https://github.com/nguyennguyenplus-source/swiftnotes/issues). *(macOS, iPadOS, and Android are not currently supported.)*

---

## Why Swift note S?

Most modern note-taking apps wrap a web browser in Electron, consume hundreds of megabytes of RAM, lag behind fast handwriting, or lock your notebooks inside proprietary cloud subscriptions. **Swift note S** is engineered from the ground up as a pure native desktop application:

| Metric | Swift note S (`v0.9.7`) | Why it matters |
|---|---|---|
| **Ultra-Lean Footprint** | **~1.6 MB** Win64 Setup · **~2.1 MB** Portable ZIP (0 external DLLs) | Instant download & cold start; install per-user or run from any USB drive |
| **Idle CPU Usage** | **0.0%** (`INFINITE` wait loop) | Zero background timers when you stop writing — preserves laptop battery |
| **Stylus & GPU Pipeline** | **240Hz+** raw `WM_POINTER` / Wayland | Direct2D 1.3 `ID2D1Ink` (Windows) · 2-tier GTK4 `GskVulkan` / Cairo (Linux) + Nib Prediction |
| **Wet-to-Dry Fidelity** | **0.00 px** shift (25%–800% zoom) | Live wet ink and committed dry ink share the exact same Bezier math & pressure curve |
| **Large PDF Engine** | **1,300+ pages** with bounded LRU cache | Opens massive textbooks in `< 20 ms` with Split-View, Outline & Vector PDF Export |
| **Workspace & Printing** | **Multi-Tab + Multi-Window + `Ctrl+P`** | Switch up to 12 tabs cleanly and print clean white vector pages straight from the OS |
| **Storage & Privacy** | **100% Offline** open `.swnote` ZIP | Zero telemetry; optional **Zero-Knowledge E2EE** (`Argon2id + AES-256-GCM`) & Cloud Vault |

---

## Download & Quick Start

All official **Windows** and **Linux** installers, portable bundles, and SHA-256 checksums are published on [**GitHub Releases (`v0.9.7`)**](https://github.com/nguyennguyenplus-source/swiftnotes/releases/latest) — no account, no subscription, and zero telemetry.

| Platform | Package | Size | Best For | Direct Link (`v0.9.7`) |
|---|---|---:|---|---|
| **Windows 10 / 11 (`x64`)** | **Setup Installer (`.exe`)** | ~1.6 MB | Recommended — one-click per-user install, Start Menu & `.swnote` association | [Download `SwiftNoteS-v0.9.7-win64-setup.exe`](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/SwiftNoteS-v0.9.7-win64-setup.exe) |
| **Windows 10 / 11 (`x64`)** | **Portable ZIP (`.zip`)** | ~2.1 MB | Zero-install / USB drive / corporate laptops without installers | [Download `SwiftNoteS-v0.9.7-win64.zip`](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/SwiftNoteS-v0.9.7-win64.zip) |
| **Linux Ubuntu / Zorin / Debian (`x64`)** | **Debian Package (`.deb`)** | ~3.1 MB | Recommended — auto-installs dependencies, app launcher & `.swnote` MIME | [Download `swiftnote_0.9.7_amd64.deb`](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/swiftnote_0.9.7_amd64.deb) |
| **Linux Universal (`x64`)** | **Portable Archive (`.tar.gz`)** | ~4.0 MB | Fedora, Arch, openSUSE, or running from any local folder | [Download `SwiftNoteS-v0.9.7-linux-x64.tar.gz`](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/SwiftNoteS-v0.9.7-linux-x64.tar.gz) |

### Windows 10 / 11 (`x64`)

#### Option A: One-Click Installer *(Recommended)*
1. Download [**`SwiftNoteS-v0.9.7-win64-setup.exe`**](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/SwiftNoteS-v0.9.7-win64-setup.exe).
2. Double-click the installer (installs per-user to `%LOCALAPPDATA%\Programs\SwiftNoteS` — **no Administrator / UAC prompt required**).
3. Choose optional Start Menu / Desktop shortcuts and automatic **`.swnote` file association**.
4. Launch **Swift note S** from the Start Menu, or double-click any `.swnote` document directly in Explorer. Uninstall anytime cleanly from Windows *Settings → Installed apps*.

#### Option B: Portable ZIP *(Zero-Install)*
1. Download [**`SwiftNoteS-v0.9.7-win64.zip`**](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/SwiftNoteS-v0.9.7-win64.zip).
2. Extract the ZIP to any folder (e.g. `D:\Apps\SwiftNoteS\`) and double-click **`SwiftNoteS.exe`**.
3. *(Optional)* Right-click `register-swnote-assoc.ps1` → **Run with PowerShell** to register `.swnote` double-click file association without admin rights.

> [!IMPORTANT]
> **Windows SmartScreen Notice:** Because **Swift note S** is an independent, free open-source project without a paid Authenticode code-signing certificate, Windows Defender SmartScreen may display *"Windows protected your PC"* on first launch. Click **More info → Run anyway**. Every release binary is compiled transparently on GitHub Actions directly from this public repository and includes a `.sha256` checksum you can verify in PowerShell:
> ```powershell
> Get-FileHash .\SwiftNoteS-v0.9.7-win64-setup.exe -Algorithm SHA256
> ```

---

### Linux (`x64` — Ubuntu 24.04, Zorin OS 18, Debian, Fedora, Arch…)

#### Option A: One-Click `.deb` Package *(Recommended for Ubuntu / Zorin OS / Debian)*
1. Download [**`swiftnote_0.9.7_amd64.deb`**](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/swiftnote_0.9.7_amd64.deb).
2. Install via terminal (automatically pulls GTK4, Cairo, Pango, and Poppler runtime libraries, adds **Swift note S** to your Applications menu, and registers `.swnote` MIME integration):
   ```bash
   sudo apt update
   sudo apt install ./swiftnote_0.9.7_amd64.deb
   ```
3. Launch **Swift note S** from your desktop application menu or run `SwiftNoteS` from terminal.

#### Option B: Portable `.tar.gz` *(Fedora, Arch, or manual folder run)*
1. Ensure runtime libraries are installed (one-time setup):
   - **Ubuntu / Zorin OS / Debian:**
     ```bash
     sudo apt update && sudo apt install -y libgtk-4-1 libcairo2 libpango-1.0-0 libpangocairo-1.0-0 libfontconfig1 libpoppler-glib8
     ```
   - **Fedora:**
     ```bash
     sudo dnf install -y gtk4 cairo pango fontconfig poppler-glib
     ```
   - **Arch Linux:**
     ```bash
     sudo pacman -S --needed gtk4 cairo pango fontconfig poppler-glib
     ```
2. Download and extract [**`SwiftNoteS-v0.9.7-linux-x64.tar.gz`**](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/SwiftNoteS-v0.9.7-linux-x64.tar.gz):
   ```bash
   tar -xzf SwiftNoteS-v0.9.7-linux-x64.tar.gz
   cd SwiftNoteS-v0.9.7-linux-x64
   ./SwiftNoteS
   ```
   - **GPU & VM Tips:** On real hardware GPUs, **Swift note S** automatically detects Vulkan (`libvulkan.so.1`) and engages GTK4's hardware `GskVulkan` pipeline. On VMs (such as VMware without 3D acceleration) or software rasterizers, it automatically falls back to Cairo — or you can force either backend explicitly with `./SwiftNoteS --renderer=cairo` or `./SwiftNoteS --renderer=vulkan` (or `GSK_RENDERER=cairo ./SwiftNoteS`).

> **Hardware note:** Works with any Windows Ink or Linux `libinput` stylus (Surface Pen, Wacom, Huion, XP-Pen, Lenovo/HP active pens). Mouse and trackpad are fully supported.

---

## Features

### Natural 240Hz ink, customizable brushes & saved colors

Choose from **Pen**, **Pencil** (natural graphite grain), **Calligraphy** (angled ribbon nib), and **Round / Square Highlighters** that layer cleanly behind your ink. Customize up to **10 quick pen slots**, line patterns (`Solid`, `Dashed`, `Dotted`), thickness presets, a live HSV/RGBA color picker with **Saved Custom Colors**, and a **cusp-preserving stabilizer** that smooths shaky lines without rounding off sharp corners.

<div align="center">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/writing-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/images/writing-light.png">
  <img src="docs/images/writing-light.png" alt="Four brush types and pen configuration popover" width="880">
</picture>
</div>

- **Smart Erasing:** Whole-stroke or pixel-accurate segment eraser, **Pencil-Only Eraser**, automatic **Back to Pen After Erase**, and opt-in **Scribble-to-Erase** zig-zag gesture (single atomic Undo step).
- **Custom Pressure Curve Gamma (`0.40 – 2.20`):** Tune pen feel from feather-light to firm with a live curve preview in Settings.
- **Zero-Lag Nib Prediction:** Optional damped-velocity wet preview without altering committed stroke geometry.

---

### STEM shapes, 3D solids & Pro Ruler / Protractor

Draw roughly and pause briefly (**Hold-to-Shape**) to snap clean lines, circles, and 90° rectangles — or pick from a clean **icon-only 14-shape palette** including 2D coordinate axes and **3D Cube & Pyramid** with automatic dashed hidden edges (clicking outside a newly created shape cleanly exits selection like `Esc`). Pair them with **7 paper templates** (`Math Grid`, `Ruled`, `Dotted`, `Cornell`, **`Isometric 3D`**, **`Music Staves`**, `Blank`), custom line spacing, and a magnetic **Pro Ruler & Protractor** (`R`) with 15° snap.

<div align="center">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/shapes-ruler-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/images/shapes-ruler-light.png">
  <img src="docs/images/shapes-ruler-light.png" alt="Isometric 3D shapes and Pro Ruler at 30 degrees" width="880">
</picture>
</div>

---

### Multi-Tab, Multi-Window, Split-View, 1,300+ page PDFs & Direct Printing

Open up to **12 documents in sleek Tabs** (`Ctrl+T` / `Ctrl+W` / `Ctrl+Tab` / `Ctrl+1–9`, zero chrome overhead when only 1 tab is open) or spawn independent windows (`Ctrl+Shift+N`) with automatic per-window crash-recovery draft isolation. Open massive textbooks instantaneously with lazy GPU paging, **PDF Table of Contents (`Outline`)** navigation, one-click **Insert Page** between any two pages, and **Side-by-Side Split-View (`Ctrl+\`)** with one-click **Copy PDF Page Text**.

<div align="center">
<img src="docs/images/splitview-pdf.png" alt="Side-by-Side Split-View with 1357-page Calculus textbook, Outline sidebar, and handwritten notes" width="880">
</div>

- **Direct OS Printing (`Ctrl+P`):** Prints clean white ink-saving vector pages (even while editing in Blackboard Mode) via native Windows Print Dialog (300 DPI) and Linux GTK4 `GtkPrintOperation` (pure vector Poppler rendering).
- **Lossless Searchable Vector PDF Export (`Ctrl+Shift+E`):** Overlays crisp variable-width vector ink, shapes, and Unicode text directly onto original PDF pages without rasterizing original text.
- **Audio Sync-to-Ink (`Ctrl+Shift+R`):** Record lecture audio directly inside `.swnote` files; every stroke written during recording is timestamp-linked and glows in sync during playback via the floating Audio Pill.
- **Drag & Drop Everywhere:** Drop one or multiple `.swnote`, `.pdf`, or `.xopp` files onto the window to open them across tabs, or drop `.png`, `.jpg`, `.bmp`, `.gif`, `.webp` images directly onto any page to insert, resize, rotate, or non-destructively crop them.

---

### Non-Destructive Blackboard Mode

Press **`B`** at any time to switch between crisp daylight paper and eye-friendly **Blackboard Mode**. Black and gray ink automatically invert to clean chalk white while chromatic blues, reds, greens, and highlighters stay vivid — and PDF pages invert cleanly on GPU while preserving chart colors. Your underlying ink is never altered, so you can print or export either a **Clean Print White PDF** or a **Blackboard PDF** from the exact same notebook.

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

### Smart selection, Custom RGBA recoloring, Vertical Spacer & Offline LaTeX

Drag a marquee (`S`) or lasso (`L`) to select strokes, shapes, text boxes, and cropped images together with a floating **Contextual Bar** featuring quick swatches **and a full Custom RGBA Color Picker (`+ Save`)** for live recoloring of handwritten strokes, multi-select groups, shapes, and text (1 atomic `Ctrl+Z` Undo step), plus duplication, rotation, and deletion. Need room mid-page? Use the **Vertical Spacer (`V`)** to shift strokes, shapes, text, and images down or up atomically in one drag.

<div align="center">
<img src="docs/images/select-text.png" alt="Unified selection, floating contextual bar, and native Vietnamese text box" width="880">
</div>

- **Offline LaTeX Math (`$...$` & `$$...$$`):** Type inline or display math inside any TextBox (e.g., `$\int_{-\infty}^{\infty} e^{-x^2} dx = \sqrt{\pi}$`) and see clean rendered notation live on canvas and in Vector PDF export — double-click to edit raw LaTeX anytime.
- **First-Class Vietnamese & Bilingual UI:** Native IME support for **UniKey, EVKey, Windows Telex/VNI** (Windows) and **Fcitx5 / IBus** (Linux), instant **Vietnamese accent-insensitive search** (`Ctrl+F` and Notebook Library: typing `"giai tich"` finds `"Giải tích"`), and one-click **English / Tiếng Việt** UI switching.
- **Presentation Ready (`P`):** Two-mode **Laser Pointer** (fading Trail + dim-surround Spotlight) and distraction-free **Focus Mode (`Tab`)**.

---

### Deep customization, Accessibility, Cloud Vault & Zero-Knowledge E2EE

Every workflow preference is configurable inside a 6-tab **Settings** modal (`Appearance`, `Pens & Ink`, `Shortcuts`, `Canvas`, `Vault & Security`, `Accessibility`) and persisted atomically in `settings.json`:

- **Accessibility (`Settings → Accessibility`):** WCAG AAA **High Contrast Mode**, **Reduced Motion** (auto-detected from OS settings on first boot), **UI Text Scale (`100% / 115% / 125%`)**, **`F6` Keyboard Toolbar Focus Navigation** with crisp focus rings, and native OS screen-reader announcements (`NotifyWinEvent` / GTK 4.14 `gtk_accessible_announce`).
- **Cloud Vault & E2EE:** Point your **Notebook Vault** to **OneDrive**, **Google Drive**, Syncthing, or any local folder with **Cloud Conflict-Safe Save**, background **Auto-Save + Crash Recovery**, **Unsaved Changes protection** on tab close / document switch / exit, and optional per-notebook **Zero-Knowledge End-to-End Encryption** (`Argon2id + AES-256-GCM` + 32-character Recovery Key).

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

## Supported Formats

| Format | Open / Import | Save / Export | Drag & Drop | Notes |
|---|:---:|:---:|:---:|---|
| **`.swnote`** (Native) | ✅ | ✅ | ✅ Open | Open ZIP container with vector shards, embedded PDFs, images, audio & optional E2EE |
| **`.pdf`** | ✅ | ✅ | ✅ Open | Lazy GPU viewer (1,300+ pages), direct OS Print (`Ctrl+P`) & lossless Vector PDF export |
| **`.xopp`** (Xournal++) | ✅ | ✅ | ✅ Open | Bidirectional multi-page import/export with companion PDF support |
| **`.png` / `.jpg` / `.bmp` / `.gif` / `.webp`** | ✅ | ✅ (`.png`) | ✅ Insert | Insert onto page with non-destructive crop; dual-theme editable PNG export |

---

## Keyboard Shortcuts

All single-key tool shortcuts can be rebound inside **Settings → Shortcuts**.

| Shortcut | Action | Shortcut | Action |
|---|---|---|---|
| `I` | Pen tool (`1–9`, `0` quick slots) | `E` | Eraser |
| `S` / `L` | Select marquee / Lasso | `G` | 14 STEM & 3D Shapes |
| `T` | Text box (with `$...$` LaTeX) | `V` | Vertical Spacer |
| `R` | Pro Ruler & Protractor | `P` | Laser Pointer (Trail / Spotlight) |
| `B` | Toggle Blackboard Mode | `Tab` | Toggle Focus Mode |
| `N` | Add new page | `F11` | Fullscreen |
| `F6` | Keyboard focus toolbar (`Arrows`/`Enter`/`Esc`) | `Ctrl+P` | Print document (Clean White PDF) |
| `Ctrl+T` / `Ctrl+W` | New tab / Close tab | `Ctrl+Tab` / `Ctrl+1–9` | Switch open document tabs |
| `Ctrl+Shift+N` | Open new window | `Ctrl+\` | Toggle Side-by-Side Split-View |
| `Ctrl+Shift+R` | Record / Stop Audio Sync-to-Ink | `Ctrl+F` | In-Document Find Bar |
| `Ctrl+B` | Toggle Page / Outline Sidebar | `Ctrl+S` | Save `.swnote` (`Ctrl+Shift+S` Save As) |
| `Ctrl+Shift+E` | Export Vector PDF | `Ctrl+Z` / `Ctrl+Y` | Undo / Redo |
| `Ctrl+D` | Duplicate selection | `Ctrl+V` | Paste clipboard image or text |
| `Shift` + draw | Snap straight line / 15° ruler | `Ctrl` + scroll | Smooth zoom (`Ctrl+0` reset 100%) |

---

## Architecture & Open `.swnote` Format

**Swift note S** separates OS-independent logic from platform GPU/input code across a strict, layout-verified C-ABI boundary (`swiftnote-ffi`, ABI v9, panic-guarded):

- **Rust Core (`crates/swiftnote-core`, `swiftnote-render`, `swiftnote-ffi`):** Document graph, `rstar` R-Tree spatial index, cusp-preserving stabilizer, pressure gamma, segment eraser, shape recognition, offline LaTeX typesetter, undo/redo stack, lossless Vector PDF overlay exporter, PDF outline & text extractor, background atomic auto-save, and Argon2id + AES-256-GCM E2EE.
- **C++20 Native Frontend (`native/`):** Shared editor controller (`src/app/`) paired with Direct3D 11 / Direct2D 1.3 + `WM_POINTER` + Win32 Print on Windows (`src/platform/win32/`) and GTK4 + 2-tier `GskVulkan` / Cairo + optional `SkiaVulkanRenderer` + Poppler-GLib + `GtkPrintOperation` on Linux (`src/platform/linux/`).
- **Open `.swnote` Container:** Standard ZIP archive storing `manifest.json`, per-page compressed `.snpage` vector shards, verbatim embedded PDFs (`assets/pdf/<sha256>.pdf`), lossless pasted images, and optional synchronized lecture audio (`assets/audio/<sha256>.wav`) — with unknown-field round-trip preservation for forward compatibility.

<details>
<summary><strong>Build from source (Developers — Windows &amp; Linux)</strong></summary>

**Windows (Rust stable + Visual Studio 2022 C++ / CMake / Ninja + optional NSIS):**
```powershell
git clone https://github.com/nguyennguyenplus-source/swiftnotes.git
cd swiftnotes
cargo test --workspace --exclude swiftnote-gtk
./scripts/build-win.ps1 -Test
./scripts/package-win.ps1 -SkipBuild -Installer
```

**Linux (Rust stable + GCC/Clang + CMake + Ninja + GTK4/Poppler dev headers):**
```bash
sudo apt install -y build-essential cmake ninja-build pkg-config \
  libgtk-4-dev libcairo2-dev libpango1.0-dev libfontconfig-dev libpoppler-glib-dev
git clone https://github.com/nguyennguyenplus-source/swiftnotes.git
cd swiftnotes
chmod +x ./scripts/build-linux.sh ./scripts/package-linux-deb.sh ./scripts/package-linux-appimage.sh
./scripts/build-linux.sh --test
./scripts/package-linux-deb.sh
./native/build-linux/SwiftNoteS
```
*(Optional Tier-2 Skia+Vulkan build: pass `-DSWIFTNOTE_SKIA_ROOT=/path/to/skia` to CMake.)*

See [CONTRIBUTING.md](CONTRIBUTING.md) for architecture boundaries, testing standards, and coding guidelines.

</details>

---

## Roadmap & Known Limitations

**Next toward `v1.0.0` (Stable Production Release):**
- Real-world community beta testing across diverse Windows 10/11 & Linux distributions, stylus hardware (Surface, Wacom, Huion, XP-Pen), and Wayland/X11 compositors.
- Publishing prebuilt Linux `AppImage` / Flatpak alongside `.deb` and portable `.tar.gz`.
- Final UX polish and bug fixes reported during the `v0.9.x` Public Beta.

**Current Scope / Known Limitations:**
- Desktop **Windows 10/11 (`x64`)** and **Linux (`x64`)** only (macOS, iPadOS, and Android are not supported).
- Windows releases are unsigned (`SmartScreen` notice on first launch; verify anytime via `.sha256` checksums).
- Linux Audio Sync-to-Ink requires PipeWire (`pw-record`/`pw-play`) or PulseAudio (`parec`/`paplay`) utilities installed on the system.

---

## FAQ

**Is Swift note S free?**
Yes. **Swift note S** is free for personal, educational, academic, and other noncommercial use under the [PolyForm Noncommercial License 1.0.0](LICENSE).

**Do I need an account or internet connection?**
No. **Swift note S** works 100% offline with zero telemetry. For cross-device sync, point your Vault folder in **Settings → Vault & Security** to OneDrive, Google Drive, Syncthing, or any synced directory.

**Why does Windows Defender SmartScreen show a warning?**
Microsoft charges an annual fee for Authenticode code-signing certificates. Because **Swift note S** is an independent, free open-source app, Windows initially marks newly released unsigned executables as unrecognized. You can inspect the source code, check the public GitHub Actions build logs, or verify the `.sha256` checksum before clicking **More info → Run anyway**.

**Can other people view my exported notes?**
- **PDF export (`Ctrl+Shift+E`) & Direct Print (`Ctrl+P`):** Opens in any PDF viewer on Windows, macOS, Linux, iOS, or Android with searchable vector ink and text.
- **`.swnote` file:** Opens natively in **Swift note S** across both Windows and Linux with full editability (strokes, shapes, PDF backgrounds, audio clips, and optional E2EE).

**Where are my settings and crash-recovery drafts stored?**
- **Windows:** `%APPDATA%\SwiftNoteS\settings.json` and `%LOCALAPPDATA%\SwiftNoteS\drafts\autosave.swnote`
- **Linux:** `~/.config/swiftnote/settings.json` and `~/.local/state/swiftnote/recovery_draft.swnote`

---

## Feedback & Bug Reports

Community testing directly shapes **Swift note S `v1.0.0`**! If you find a bug, visual glitch, or have a workflow suggestion:

- Open an issue on [**GitHub Issues**](https://github.com/nguyennguyenplus-source/swiftnotes/issues).
- Please include your **OS version** (e.g., Windows 11 24H2 / Zorin OS 18), **stylus/tablet model** (if applicable), **steps to reproduce**, and a screenshot if helpful.
- For security disclosures, see [SECURITY.md](SECURITY.md). Full release history is in [CHANGELOG.md](CHANGELOG.md).

## License

**Swift note S** is licensed under the [PolyForm Noncommercial License 1.0.0](LICENSE). Bundled open-source fonts and icons retain their respective licenses — see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

<div align="center">
<sub>Built with Rust &amp; C++20 · Direct2D 1.3 (Windows) · GTK4 GPU/Cairo (Linux) · Open <code>.swnote</code> format</sub>
</div>
