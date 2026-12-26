# Changelog

All notable changes to **Swift note (`swiftnotes`)** are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Planned (v1.0.0)
- Community beta testing & final release polish for `v1.0.0`.

## [0.9.11] - 2026-12-26

### Performance
- **Phase-1 Dry-Page GPU Vector Cache for Heavy-File Scrolling (`d2d_renderer.cpp`, `d2d_renderer.hpp`, `renderer.hpp`, `app.cpp`, `app.hpp`):**
  - Added a bounded LRU offscreen `ID2D1Bitmap1` cache (≤ 48 MB VRAM, max 6 pages, baked strictly in Phase 1 before `begin_frame()` at max 1 page/frame) for pages with dense dry vector content (images, shapes, strokes, text), turning hundreds/thousands of per-frame `DrawInk` and `PushLayer` calls into a single `DrawBitmap` during smooth scrolling.
  - Automatically bypasses cache for pages zoomed above 2048px (> ~200% zoom, keeping 200%–800% vector-sharp), pages with active lasso selection or text editing, and during audio sync playback highlight, with `0.00px` wet-to-dry ink alignment preserved.
- **Viewport-Culled Paper Templates (`d2d_renderer.cpp`):**
  - Clipped Ruled, Grid, Dotted, Cornell, Isometric, and Music Staff paper template draw loops to the visible viewport rectangle instead of drawing offscreen dots and lines on every scroll frame.
- **Throttled Async PDF Bitmap Uploads During Active Scrolling (`d2d_renderer.cpp`, `app.cpp`):**
  - Queued ready background PDF bitmaps in `pending_pdf_uploads_` and capped uploads to 1 bitmap/frame while actively scrolling/panning so bursts of completed PDF renders never hitch the UI thread mid-glide.

## [0.9.10] - 2026-12-06

### Added
- **Import Image from File (`Ctrl+Shift+I` & Main Menu → Import Image from File...):**
  - Added native OS image picker dialogs on Windows (`IFileOpenDialog` in `win32_main.cpp`) and Linux (`GtkFileDialog` with image MIME filters in `linux_main.cpp`) supporting `.png`, `.jpg`, `.jpeg`, `.bmp`, `.gif`, and `.webp` files via `PlatformHost::show_open_image_dialog` + `action_import_image_file()`.

### Fixed
- **Viewport-Centered Image Import, Paste (`Ctrl+V`) & Drop in Selected State (`app.cpp`):**
  - Fixed a coordinate-space double-subtraction bug where pasted/dropped images were shifted toward the right edge or top of page 2+. Both imported and pasted images now appear immediately in Select mode (`SN_TOOL_SELECT`) with active resize/rotate/crop handles centered right at the user's current visible viewport.
- **Preserve Single & Multi-Object Selection During Pen/Background Panning (`object_editor.cpp`, `app.cpp`):**
  - Dragging/scrolling on the canvas background outside a page with Pen (or background pan) no longer clears 1 or multiple selected objects across Select, Shape, Text, and Lasso modes.
  - Added C++ regression tests (`test_image_import_paste_viewport_center_and_pen_bg_pan_keeps_selection`) verifying viewport-centered import/paste and selection preservation across single- and multi-object background panning.

## [0.9.9] - 2026-12-06

### Fixed
- **Silky Mouse Wheel Scrolling Without Initial Pause or Lurch (`app.cpp`):**
  - Replaced the 2nd-order wheel spring (which hesitated on frame 1 at `v0 = 0` and then accelerated sharply) with a frame-rate-independent 1st-order exponential ease-out glide (`1 - exp(-16 * dt)`) across both the main canvas and Split-View reference pane, delivering immediate frame-1 response and smooth monotonic deceleration with zero overshoot.
- **Stutter-Resilient Mouse & Pen Panning With VSync-Locked Frame Pacing (`app.hpp`, `app.cpp`, `sidebar.cpp`):**
  - Replaced single-packet `dcx / dt` EMA pan velocity estimation (which spiked 3×–8× when pointer packets arrived in bursts after a brief stutter or pen `dwTime` jitter) with a zero-allocation 75ms sliding-window ring buffer (`pan_history_`) using a unified monotonic clock, a `55 DIP/s` release deadzone, a `55ms` pause-before-lift stop check, and a `2400 DIP/s` velocity cap.
  - Decoupled `panning_` from `is_active_inking()` so panning stays VSync-locked (`Present1(1, 0)`) with full per-frame input coalescing instead of toggling tearing mode on drag/release (while continuing to defer background auto-save during panning).
  - Deferred synchronous sidebar thumbnail baking during kinetic pan coasting and Split-View scrolling/panning to prevent mid-coast frame hitches.
  - Added C++ regression tests (`test_smooth_wheel_and_stutter_resilient_pan_physics`) verifying frame-1 wheel responsiveness, monotonic deceleration, VSync-locked panning, and post-stutter burst velocity bounds.

## [0.9.8] - 2026-12-04

### Added
- **Background GitHub Release Auto-Updater & Silent NSIS Relaunch (`win32_updater.{hpp,cpp}`, `app.cpp`):**
  - Automatically checks GitHub Releases in the background on launch (`Settings → About → Check for Updates`), downloads the signed release installer with SHA-256 verification, and silently updates & relaunches the Windows installed app cleanly.
- **Vietnamese README (`README.vi.md`):**
  - Added full Vietnamese documentation and language switcher in `README.md`.

### Fixed
- **Crisp 1:1 Native PDF Rendering at Deep Zoom (25%–800%, Windows & Linux):**
  - Added a 2-layer PDF pipeline combining a lean full-page Base layer (`1024 / 1600 px`) with a viewport-clipped **HD Detail Crop** layer (`WinRT PdfPageRenderOptions::SourceRect` on Windows, `Poppler` clipped `cairo_translate` on Linux) so embedded PDF text and formulas stay razor-sharp up to 800% zoom without distortion or proportional clipping bugs on ultra-tall pages.

### Performance
- **~75% Lower PDF RAM Footprint with Hard Byte-Budget LRU Caches (`<= 80 MB` ceiling):**
  - Enforced strict byte-budget LRU caps across Windows & Linux (`<= 48 MB` Base cache + `<= 32 MB` HD Detail cache), eliminated redundant full-page base upgrades during deep zoom, tightened overscan (`+12%`) and exact-fit effective density (`1.04×`), and added immediate auto-eviction of detail crops when zooming back out to base tier.
  - Added persistent `PopplerDocument*` reuse and lazy Blackboard dark-surface inversion on Linux (eliminating per-job full-PDF byte copies and cutting Linux PDF RAM in half).
- **Zero-Stutter Interactive PDF Zoom & Single-Pass GPU Dark PDF (`d2d_renderer.cpp`, `linux_renderer.cpp`):**
  - Collapsed the 2-stage Blackboard PDF effect chain (`ColorMatrix` + `HueRotation`) into a single analytical `CLSID_D2D1ColorMatrix` GPU pass (matching `#15181D` obsidian paper with zero intermediate render target).
  - Eliminated Base+Detail double-overdraw, restricted GPU shading strictly to the visible viewport sub-rect, switched to hardware `LINEAR` / `MULTI_SAMPLE_LINEAR` interpolation, and added a 70ms post-zoom/pan settle debounce (`pending_pdf_settle_ms()`, preserving `0%` idle CPU) with bounded 4-job worker queues and Latest-Wins result coalescing for smooth performance on 1,000+ page PDFs.

## [0.9.7] - 2026-12-03

### Added
- **Custom RGBA Color Picker for Selected Ink Strokes, Multi-Select & Shapes (`object_editor.cpp`, `selection.rs`):**
  - Extended the full **Color Palette + Saved Custom Colors + Interactive GPU SV/Hue/Alpha RGBA Picker** (`+ Save`) to selected handwritten strokes, multi-object selections, and shapes — not just TextBoxes — with real-time live recoloring during slider drag and a single atomic `Ctrl+Z` Undo step on release (`sn_selection_set_color_ex`).
- **Multi-Tab & Multi-Window Document Workspace (`Ctrl+T`, `Ctrl+W`, `Ctrl+Tab`, `Ctrl+1–9`, `Ctrl+Shift+N`):**
  - Added a sleek, zero-overhead minimalist **Document Tab Strip** (`30px`, hidden when 1 tab is open, visible when 2–12 tabs are open) with independent per-tab `SnEngine`, camera, Split-View, outline, dirty badge `•`, per-tab Unsaved Changes guard, and shared settings synchronization (`sn_settings_copy_from`).
  - Added **New Window** (`Ctrl+Shift+N` / `--new-window`) on both Windows (`CreateProcessW`) and Linux (`g_spawn_async`) with automatic per-PID crash-recovery draft isolation so concurrent windows never overwrite each other's autosave drafts.
  - Dragging & dropping multiple `.swnote`/`.pdf`/`.xopp` files opens additional documents in new tabs automatically.
- **Direct OS Printing (`Ctrl+P`):**
  - Added native OS Print Dialog integration exporting clean white ink-saving Vector PDFs (even while editing in Blackboard Mode): Windows uses built-in `PrintDlgW` + 300 DPI WinRT PDF rasterization (`win32_print.cpp`, 0 external DLLs) and Linux uses GTK4 `GtkPrintOperation` + pure vector Poppler-GLib printing (`linux_print.cpp`).
- **2-Tier Linux Hardware GPU Backend Option (`linux_gpu_backend.{hpp,cpp}`, `skia_vulkan_renderer.cpp`):**
  - Added zero-dependency runtime Vulkan loader & hardware GPU probing (`dlopen("libvulkan.so.1")`) automatically engaging GTK 4.14's native `GskVulkanRenderer` on hardware GPUs while falling back transparently to Cairo on VMs / software rasterizers (`llvmpipe`).
  - Added optional compile-time Tier-2 **`SkiaVulkanRenderer`** (`-DSWIFTNOTE_SKIA_ROOT=/path/to/skia`) plus `--renderer=auto|cairo|vulkan`, `SWIFTNOTE_RENDERER`, and persisted Settings selection.
- **One-Click Installers (Alongside Portable Builds):**
  - Added Windows per-user NSIS Setup installer (`scripts/installer-win.nsi`, `./scripts/package-win.ps1 -Installer`) with Start Menu / Desktop shortcuts, automatic `.swnote` file association, and clean Add/Remove Programs uninstaller.
  - Added Linux `.deb` (`scripts/package-linux-deb.sh`) and `AppImage` (`scripts/package-linux-appimage.sh`) packaging with FreeDesktop `.desktop` launcher, scalable SVG icon, `.swnote` MIME registration, and system/AppDir font path lookup.
- **Accessibility & Final Polish (`Settings → Accessibility`):**
  - Added persisted **High Contrast Mode (WCAG AAA)**, **Reduced Motion** (instant transitions, zero spring bounce, auto-detected from OS preferences on first boot), and **UI Text Scale (`100% / 115% / 125%`)**.
  - Added **`F6` Keyboard Toolbar Focus Navigation** (`Left`/`Right`/`Tab` traversal, `Enter`/`Space` activation, `Esc` return to canvas) with crisp visual focus rings and native screen-reader announcements (Win32 `NotifyWinEvent` / GTK 4.14 `gtk_accessible_announce`).

### Changed
- **Icon-Only Minimalist Shape Picker (`toolbar.cpp`):** Removed unnecessary text labels under all 14 shape buttons in the Shape Picker popover and centered the vector glyphs cleanly inside compact cards.
- **C-ABI Contract:** Bumped `SN_ABI_VERSION` to `9` (`25` layout-verified `#[repr(C)]` structs) adding `SnUiPrefs`, `sn_ui_prefs_get/set`, `sn_settings_copy_from`, and `sn_selection_set_color_ex`.
- **Dynamic Version Display:** Replaced hardcoded version string in Settings Modal with `SN_VERSION_STR`.

### Fixed
- **Shape Outside-Click Deselection (`object_editor.cpp`):** After dragging to create a shape (which leaves it selected), clicking outside its hitbox now cleanly exits selection (matching `Esc`) instead of immediately creating another shape on that click.
- **Linux UI Horizontal Streaks on Non-English Locales (`linux_renderer.cpp`):** Replaced locale-sensitive `std::strtod()` in `draw_svg_path()` with a pure ASCII decimal parser and pre-parsed SVG command cache (`svg_path_cache_`), eliminating horizontal icon/logo streak corruption on Vietnamese (`vi_VN.UTF-8`) and European (`de_DE`, `fr_FR`, etc.) Linux systems where `LC_NUMERIC` uses `,` as the decimal separator.
- **Linux Blurry Dry Ink After Pen-Up at High Zoom (`linux_renderer.cpp`):** Replaced the 2200px-capped full-page dry bitmap cache with a **viewport-clipped 1:1 native-device-pixel dry backing cache** with R-Tree spatial stroke culling (`sn_page_for_each_stroke_in_rect`), keeping Dry Ink 100% razor-sharp from 25%–800% zoom with `0.00px` wet-to-dry shift.
- **Linux Stiff / Kinked Strokes (`linux_renderer.cpp`):** Ported Windows `D2D1Renderer`'s corner-preserving Catmull-Rom cubic Bezier math (`compute_catmull_rom_segment()`) with single-path `cairo_stroke()` for uniform/highlighter/patterned strokes and a zero-alloc single-fill adaptive-subdivided variable-width ribbon (`cairo_fill()`) for pressure-sensitive strokes.
- **Linux GTK4 Stylus Backlog Coordinate Offset (`linux_main.cpp`):** Eliminated double-offsetting of GTK4 `gdk_time_coord` stylus history coordinates.
- **Linux Bundled Font Discovery (`linux_renderer.cpp`):** Registered bundled `PlusJakartaSans-Medium` and `PlusJakartaSans-SemiBold` weights and added `/usr/share/swiftnote/fonts` + `<exe>/../share/swiftnote/fonts` search paths for `.deb` and `AppImage` installs.

### Performance
- **Linux Input & Frame Latency (`linux_main.cpp`, `linux_renderer.cpp`):** Added O(1) incremental dry stroke stamping, wet-ink backing surface cache, opaque `RGB24` fast blits, Pango text layout caching, `gdk_event_get_history()` coalesced motion batching with `350px` jump-guard, and cached parsed SVG icon paths.

## [0.9.3] - 2026-12-01

### Added
- **Cross-Platform File Drag & Drop (Windows `WM_DROPFILES` + Linux `GtkDropTarget`):**
  - Drop `.swnote`, `.pdf`, or `.xopp` files directly onto the Swift note window to open them (protected by the Unsaved Changes modal when the current note has unsaved edits).
  - Drop `.png`, `.jpg`/`.jpeg`, `.bmp`, `.gif`, or `.webp` images directly onto any page to insert them at the drop location as editable `ImageEntity` objects (decoded via built-in Windows WIC / GTK4 `GdkTexture` with zero new external dependencies).
- **Window Close Unsaved Changes Guard (`WM_CLOSE` & GTK4 `close-request`):**
  - Closing the application window when Auto-Save is disabled and unsaved changes exist now opens the native bilingual **Unsaved Changes** modal (`Save` / `Don't Save` / `Cancel`) instead of silently discarding edits, while keeping zero-friction instant flush when Auto-Save is enabled.
- **README Windows SmartScreen Guidance:**
  - Added clear first-launch SmartScreen verification instructions alongside `.sha256` checksums for Windows portable releases.

### Fixed
- **Linux Startup File Open (`linux_main.cpp`):** Fixed `on_open_files` opening a command-line/file-manager startup file twice on cold launch.
- **Linux E2EE Auto-Lock on Minimize (`linux_main.cpp`):** Connected `GdkToplevel` `notify::state` (`GDK_TOPLEVEL_STATE_MINIMIZED`) to `SwiftNoteApp::on_window_minimized()` for full parity with Windows.

## [0.9.2] - 2026-11-30

### Added
- **Offline LaTeX Math Rendering (`$...$` & `$$...$$`, `swiftnote-core/src/latex.rs`):**
  - Zero-dependency pure-Rust LaTeX-to-Unicode math typesetter supporting Greek letters, calculus/integral/summation/limit operators, set & logic symbols, `\frac`, `\sqrt`, nested superscripts/subscripts (`e^{-x^2}` → `e⁻ˣ²`), vectors/hats/bars, and blackboard bold (`\mathbb{R}` → `ℝ`) while safely preserving Vietnamese prose and currency literals (`$10`).
  - Live rendered display in TextBoxes across Windows Direct2D, Linux Cairo/Pango, and searchable Vector PDF export — double-clicking a TextBox seamlessly reveals raw LaTeX for editing.
  - User-customizable **Auto-Render LaTeX Math (`$...$`)** toggle in **Settings → Canvas**.
- **Audio Sync-to-Ink (`swiftnote-core/src/audio.rs`, `win32_audio.cpp`, `linux_main.cpp`):**
  - Record synchronized lecture audio (`Ctrl+Shift+R` or MainMenu) directly inside `.swnote` ZIP containers (`assets/audio/<sha256>.wav`) with automatic E2EE ciphertext caching when notebook encryption is active.
  - Every stroke written during recording is timestamp-anchored (`StrokeAudioLink`); playing back audio via the floating **Audio Pill** highlights strokes in real time with an Apple Blue ink glow (`Audio Sync Ink Highlight` toggle in **Settings → Canvas**), while maintaining `0%` idle CPU when stopped.
  - Zero-dependency platform audio bridges: built-in Windows SDK `winmm` (`waveIn`/`PlaySoundW`, 0 external DLLs) and Linux PipeWire/PulseAudio runtime bridge (`parec`/`pw-record` + `paplay`/`pw-play`/`aplay`).
- **Side-by-Side Split-View (`Ctrl+\`) & PDF Text Extraction (`swiftnote-render/src/pdf_text.rs`):**
  - Independent dual-camera Split-View with a draggable center divider (`30%–72%`), independent right-pane pan/wheel/zoom, quick page stepping (`< / >`), and one-click **Copy PDF Page Text** extraction straight to the system clipboard (works identically on Windows and Linux).
- **Large-PDF Engine Optimization (1,300+ Page Textbooks) & Fast Page Navigation:**
  - Eliminated PDF page flickering during Split-View and end-of-book scrolling with a memory-balanced GPU PDF LRU cache (`8` pages on Windows Direct2D, `10` on Linux Cairo, `32` thumbnails), zero-copy WinRT PDF worker (releasing temporary PDF buffers immediately after load), stale lower-res overwrite protection, and expanded async PDF queue (`4 → 12`).
  - Added O(1) prefix-sum page layout cache and O(log N) binary-search visible-page culling across Rust FFI (`engine.rs`) and both main + Split-View C++20 render passes (~1,000× fewer per-frame FFI calls on 1,357-page PDFs), plus scroll-aware virtualized Sidebar thumbnail baking.
  - Upgraded mouse wheel scrolling (main canvas & Split-View right pane) to a closed-form critically-damped 2nd-order spring (`omega = 24`) with idle wake `dt` clamping so short flicks start smoothly with zero initial stutter.
  - Added **one-click Insert Page between any two pages** in the Sidebar (hover/left-click the gap/number strip below any page thumbnail to insert a writable note sheet right after it via `sn_doc_insert_page_after`).
  - Added an interactive draggable **Sidebar Scrollbar** (for both `Pages` and `Outline` tabs) and a direct **"Go to Page" number input** + scrollable windowed list inside the `Pages` (`1/1357`) toolbar popover.
- **Full Tool Persistence, Shared Saved Custom RGBA Colors & Text Color Picker:**
  - Persisted `eraser_mode`, `ink_mode`, active pen slot, paper spacing, and up to `6` user-saved custom RGBA swatches (`custom_colors`) atomically in `settings.json`, flushing on every tool change, slider/picker release, pointer cancel, and popover dismiss.
  - Added **`+ Save` Custom RGBA** and a shared **Saved Colors** row (left-click to apply, right-click to remove) in both **Pen Config** and the new **Text Color Palette + Custom RGBA Popover** on the TextBox Contextual Bar (12 presets + saved colors + live GPU SV/Hue/Alpha picker + hex readout).
  - Enabled smooth **background drag-to-scroll** in **Select (`S`)** mode when dragging on the canvas margin outside a page (while dragging empty space inside a page continues to draw the marquee box).
- **Zero-Data-Loss Unsaved Changes Confirmation Modal (`FlyoutKind::UnsavedModal`):**
  - Guards every document-switching flow (`New Note`, `Open...`, `Recent Notes`, `Notebook Library`, and Explorer startup file opens) when the current note only exists as a temporary Auto-Save draft (or has unsaved edits on a PDF/PNG/XOPP or with Auto-Save disabled).
  - Presents a native Apple-grade bilingual modal (`Save` / `Don't Save` / `Cancel`, with `Enter`/`Esc` keyboard support) that saves the current note to `.swnote` before seamlessly completing the pending open/new action — while bound `.swnote` files with Auto-Save enabled flush automatically with zero interruption.
- **Linux Cached Dry-Layer Backing Surface Engine (`native/src/platform/linux/linux_renderer.cpp`):**
  - Bounded 6-page LRU Cairo dry-layer backing surface cache keyed by `(page_id, generation, blackboard, zoom_bucket)` — reducing Linux 240Hz stylus writing & scroll dry-layer compositing to an O(1) ~0.15ms blit with zero new external dependencies.

### Changed
- **C-ABI Contract:** Bumped `SN_ABI_VERSION` to `7` (`24` layout-verified `#[repr(C)]` structs) adding `SnAudioClipInfo`, `SnInkPrefs.{latex_auto_render, audio_ink_sync_highlight}`, `sn_doc_insert_page_after`, `sn_page_get_text_rendered`, `sn_pdf_extract_page_text`, `sn_audio_*`, and `sn_settings_custom_color_*` entrypoints.

## [0.9.0] - 2026-11-30

### Added
- **Linux Native C++20 Backend (`native/src/platform/linux/` — GTK4 + Cairo + Pango + Poppler-GLib):**
  - Full native Linux port reusing 100% of the shared C++20 `SwiftNoteApp` controller (`app.cpp`, `object_editor.cpp`, `toolbar.cpp`, `settings_modal.cpp`, `sidebar.cpp`) and `swiftnote-ffi` staticlib.
  - **`LinuxRenderer` (`IGpuRenderer`):** Cairo + Pango + Fontconfig (auto-loading bundled `Plus Jakarta Sans` & `Patrick Hand`), 2-phase offscreen thumbnail sync, Poppler-GLib async lazy PDF rendering with bounded LRU cache + Smart Dark Blackboard inversion, Microsoft Fluent SVG icons & calligraphy logo, all 7 paper templates, 14 shapes, and Pro Ruler/Protractor.
  - **Thin GTK4 Host (`linux_main.cpp`):** `GtkGestureStylus` with 240Hz+ Wayland `zwp_tablet_v2` / XInput2 backlog draining & hardware eraser-tip detection, `GtkIMMulticontext` for native Vietnamese Fcitx5/IBus typing, `GtkFileDialog` (XDG Portal), `GdkClipboard` (UTF-8 + PNG), XDG config/state paths, and `0%` idle CPU timer cadence.
  - Added `./scripts/build-linux.sh`, Linux CMake targets (`SwiftNoteS` + `SwiftNoteS_Tests`), headless Linux platform tests (`native/tests/linux_platform_tests.cpp`), and automated Ubuntu 24.04 CI + Release packaging (`tar.gz` + `.sha256`).
- **Custom Pressure Curve Gamma (`0.40 – 2.20`):**
  - Shared `effective_radius_with_gamma` across Wet Ink & Dry Ink (`0.00px` wet-to-dry shift) with a live slider and miniature real-time curve preview inside **Settings → Pens & Ink**.
- **Nib Prediction (Zero-Lag Wet Preview):**
  - Toggleable damped-velocity 1–2 frame extrapolation applied strictly on the wet ink render buffer (never mutating committed stroke points) for ultra-responsive stylus feel.
- **Scribble-to-Erase Gesture:**
  - Opt-in zig-zag scratch-out detector (`swiftnote-core/src/gesture.rs`) that atomically erases underlying strokes in a single Undo step while safely ignoring normal handwriting and blank paper.
- **In-Document Search (`Ctrl+F`):**
  - Pure-Rust Vietnamese accent-insensitive search (`swiftnote-render/src/pdf_search.rs`) scanning both `TextEntity` boxes and embedded PDF pages, paired with a floating Apple-style Find Bar (`prev/next`, hit counter `3 / 12`, snippet preview, smooth scroll to page).
- **Laser Pointer 2 Modes (`P`):**
  - Added **Spotlight Mode** (circular teaching dim cutout with warm luminous halo) alongside classic fading **Trail Mode** — toggleable directly by clicking the active Laser button or in **Settings → Pens & Ink**.

### Changed
- **C-ABI Contract:** Bumped `SN_ABI_VERSION` to `4` (`23` layout-verified `#[repr(C)]` structs) adding `SnInkPrefs`, `SnSearchHit`, `sn_ink_prefs_get/set`, and `sn_doc_search/sn_doc_search_get_hit`.

## [0.8.5] - 2026-11-30

### Added
- **Multi-Entity Vertical Spacer (`V` tool — `SN_TOOL_SPACER`):**
  - Drag downward on any page to insert clean vertical whitespace or drag upward to collapse space — atomically shifting **strokes, `ShapeEntity`, `TextEntity`, and unlocked `ImageEntity`** together (`Command::Batch`, preserving locked PDF backgrounds untouched) with single-step `Ctrl+Z` / `Ctrl+Y` Undo/Redo and safe top-margin clamping.
  - Crisp GPU hover guide line, live translucent insertion (Apple Blue) / collapse (Warm Amber) band, and floating pixel delta pill (`+120 px` / `-48 px`), plus customizable shortcut `V` inside **Settings → Shortcuts**.
- **Pro Interactive Ruler & Protractor (`R`):**
  - Dual-end rotation knobs (both left and right ends rotate smoothly), numeric centimeter ticks, **magnetic `15°` angle snap** (exact `15°` steps when holding `Shift`), and a **live circular Protractor degree arc** with radial ticks and green cardinal snap indicator while rotating.
- **PDF Table of Contents / Outline in Sidebar (`swiftnote-render/src/pdf_outline.rs`, `sidebar.cpp`):**
  - Pure-Rust PDF `/Outlines` parser supporting nested Vietnamese/Unicode UTF-16BE chapter titles, `/Dest` arrays, `/A /GoTo` actions, and named destinations (`/Names /Dests` & legacy `/Dests`), mapped accurately to live document pages even after adding/reordering pages.
  - Adaptive **Pages | Outline (`Trang | Mục lục`)** segmented switcher in the Sidebar header with indented chapter rows, page badges, smooth mouse-wheel scroll, and one-click smooth jump-to-page.
- **Isometric 3D Grid & Music Staves Paper Templates + Custom Line/Grid Spacing Slider:**
  - Added `PaperTemplate::Isometric` (`30°/150°` 3D triangle grid) and `PaperTemplate::MusicStaves` (5-line musical staves) consistently across Direct2D GPU rendering, PNG export (`paper.rs`), and Vector PDF export (`pdf_export.rs`).
  - Upgraded the Paper Template Popover to all 7 visual preview cards (`Math Grid`, `Ruled`, `Dotted`, `Cornell`, `Isometric`, `Music`, `Blank`) plus a live **Line / Grid Spacing slider (`18–56 px`)**.

### Changed
- **C-ABI Contract:** Bumped `SN_ABI_VERSION` to `3` (`21` layout-verified `#[repr(C)]` structs) adding `SnShortcuts.spacer`, `SnOutlineItem`, `SN_TOOL_SPACER`, `SN_PAPER_ISOMETRIC`, and `SN_PAPER_MUSIC`.

## [0.8.0] - 2026-11-30

### Added
- **Per-Shard Zero-Knowledge End-to-End Encryption (E2EE) for `.swnote` (`swiftnote-core/src/crypto.rs`, `swnote.rs`):**
  - Optional per-notebook encryption using pure-Rust **Argon2id** (memory-hard KDF) + **AES-256-GCM** (hardware AES-NI AEAD) with domain-bound AAD (`swnote:e2ee:v1:<doc_id>:<entry_name>`) preventing cross-document or cross-page substitution.
  - Generates a 160-bit **32-character Crockford Base32 Recovery Key** (`XXXX-XXXX-...`) wrapping the same 256-bit DEK — enabling instant O(1) passphrase rotation without re-encrypting pages or PDFs, and full recovery if a passphrase is forgotten.
  - **Zero-Reencryption PDF/Image Ciphertext Cache:** Immutable encrypted PDF and image blobs are cached in `VaultKeySession`, so background Auto-Save encrypts ONLY the tiny `manifest.json` + `.snpage` shards (`< 0.1 ms`, `0.00 ms` impact on 240Hz stylus inking).
  - **Memory Hygiene (`zeroize`):** Encryption keys are wrapped in `Zeroizing<[u8; 32]>` and wiped immediately on lock/close or window minimize (when enabled in Settings).
- **Cloud-Ready Vault (OneDrive / Google Drive / Custom Folder) & Conflict-Safe Save:**
  - Automatically detects local **OneDrive**, **Google Drive**, and **Local Documents** vault paths, with full user customization inside **Settings → Vault & Security** (`Browse...` native Win32 folder picker + one-click cloud preset chips).
  - **Cloud Conflict-Safe Save** (`save_swnote_cloud_safe`, toggleable in Settings): checks file length & mtime fingerprint before overwriting so externally synced edits from another device are preserved in a sibling conflict copy instead of silently lost.
- **Notebook Library with Accent-Insensitive Vietnamese Search (`swiftnote-core/src/library.rs`, `toolbar.cpp`):**
  - Upgraded the left-cluster brand menu into a streaming **Notebook Library** indexing `.swnote`, `.pdf`, and `.xopp` without loading strokes or PDFs into RAM.
  - Instant Vietnamese diacritics-insensitive search (e.g. typing `"giai tich"` finds `"Giải tích 1.swnote"`), 4 filter pills (`All`, `Pinned`, `Encrypted`, `PDF`), pin/unpin stars, format/E2EE badges, and direct GPU **Unlock Passphrase / Recovery Key Modal**.
- **5th Settings Tab — `Vault & Security` (`Kho lưu & Bảo mật`):**
  - Every Vault, Cloud Conflict-Safe Save, Auto-Lock on Minimize, and E2EE option is 100% user-configurable in Settings and persisted atomically in `settings.json`.

### Changed
- **Brand Standardization:** Standardized official application branding to **Swift note** (lowercase `n`) across window titles, Settings, menus, `app.rc`, and documentation.
- **C-ABI Contract:** Bumped `SN_ABI_VERSION` to `2` (`20` layout-verified `#[repr(C)]` structs) covering `SnVaultSettings` and `SnLibraryEntry`.

## [0.7.0] - 2026-11-30

### Added
- **14 Editable STEM & 3D Vector Shapes (`ShapeEntity` in `ShapeLayer`, `G` tool):**
  - Parametric vector shapes stored natively inside `.swnote`: `Line`, `Arrow`, `DoubleArrow`, `Rectangle` (editable corner radius), `Ellipse`, `TriangleIso`, `TriangleRight`, `Diamond`, `Parallelogram`, `Pentagon`, `Hexagon`, `Axes2D`, **`Cube3D`** (rectangular/oblique prism with editable 3D depth `param_x, param_y` and **automatic dashed hidden edges**), and **`Pyramid3D`** (square/rectangular pyramid with editable apex & base depth and **automatic dashed hidden edges**).
  - Live 8-handle resizing, smooth rotation handle with `15°` snap + floating angle readout pill, orange corner-radius handle for rectangles, and cyan 3D depth/apex morph handle for `Cube3D` / `Pyramid3D`.
  - **Hold-to-Shape & Ink-to-Shape** now produce live editable `ShapeEntity` objects instead of static strokes.
  - **Segment Eraser works on `ShapeEntity`:** lazily tessellates the touched shape into crisp vector strokes and erases ONLY the touched segment, while committing an atomic Undo transaction (`Command::ReplaceShapeWithStrokes`) so `Ctrl+Z` restores the intact parametric `ShapeEntity`.
- **DirectWrite Vector `TextEntity` (`TextLayer`, `T` tool) with Native Vietnamese IME:**
  - Drag a frame or click to place editable vector textboxes supporting `WM_CHAR` + `WM_IME_STARTCOMPOSITION` (`imm32.lib` caret tracking for UniKey/EVKey/Windows Telex & VNI).
  - Supports 7 curated fonts (`Plus Jakarta Sans`, `Segoe UI Variable`, `Georgia`, `Cambria Math`, `Consolas`, `Segoe Print`, `Arial`), Bold/Italic/Underline, Left/Center/Right alignment, Bullet list, mouse caret positioning & drag selection, `Ctrl+C/V/X/A/B/I/U`, double-click to edit, Blackboard smart color mapping, `.swnote` persistence, and Vector PDF export.
- **Pro-Grade Select (`S`) — Windows-Style Marquee & Additive Multi-Selection:**
  - Dragging on empty canvas draws a translucent blue desktop marquee selecting strokes, shapes, textboxes, and unlocked images together.
  - Supports additive multi-selection while an active selection exists via **`Shift+Click` / `Shift+Marquee`** OR the tactile **`+ Add / + Thêm`** toggle pill in the Floating Contextual Bar (stylus-only tablet friendly).
  - Unified group drag-move, `Ctrl+D` duplicate, and `Delete`/`Backspace` delete — all atomic via `Command::Batch`.
- **Auto-Select & Non-Destructive Crop for Pasted Images (`ImageEntity`):**
  - Pasting an image (`Ctrl+V`) automatically switches to `Select (S)` with the image selected so users can immediately move, resize, rotate, or **Crop** it (and re-select it anytime in `S` mode).
  - Non-destructive normalized `[0..1]` crop bounds (`crop_left/top/right/bottom`) with interactive orange Crop mode handles + Reset in the Contextual Bar, GPU Direct2D source-rect clipping, `.swnote` persistence, and Vector PDF export cropping.
- **Apple-Style Floating Contextual Formatting Bar (`object_editor.cpp`):**
  - Appears cleanly above/below selected objects with quick color swatches, stroke width, line pattern (`Solid/Dashed/Dotted`), fill toggle, font family/size/style/align/bullet controls, image Crop toggle, `+ Add` multi-select toggle, Duplicate, and Delete.
- **Pencil-Only Eraser Mode (`Chỉ tẩy nét bút chì / Erase Pencil strokes only`):**
  - New toggle inside the Eraser popover (persisted in `settings.json`); when enabled, both whole-stroke and segment erasers affect ONLY `BrushKind::Pencil` strokes, preserving Pen, Calligraphy, Highlighter, and Shapes untouched.
- **Sidebar Margin Kinetic Drag-to-Scroll (`sidebar.cpp`):**
  - Dragging on empty background/margins/gaps inside the Page Preview Sidebar (outside thumbnail cards) smoothly scrolls the page preview list with kinetic momentum.
- **Vector PDF & PNG Export Support (`pdf_export.rs`, `export.rs`):**
  - Both Pure PDF 1.4 and lossless `lopdf` Vector-Overlay modes now export all 14 `ShapeEntity` shapes (preserving `[4 3] 0 d` vector dashed hidden edges on `Cube3D`/`Pyramid3D`), cropped/rotated `ImageEntity` objects, and `TextEntity` blocks.

### Changed
- **Standardized Mouse Input on Canvas:** Swapped mouse canvas bindings so **Left-Click = Active Tool** (Draw / Select / Shape / Text / Lasso / Laser) and **Right-Click = Quick Erase**.
- **Toolbar & Shortcuts:** Added `Select (S)`, `Shapes (G)`, and `Text (T)` to the center pill and 12-item customizable Shortcuts tab in Settings (`Ink-to-Shape` shortcut moved to `K`).

## [0.6.0] - 2026-11-30

### Added
- **Unified Native `.swnote` Format (Shared between SNS & SNX — `swiftnote-core/src/swnote.rs`):**
  - Standard ZIP container (`mimetype: application/vnd.swiftnote.document+zip`) storing per-page Deflate `.snpage` shards, SHA-256 deduplicated images (`assets/img/<sha256>.png`, `Stored`), and **verbatim embedded original PDFs** (`assets/pdf/<sha256>.pdf`, `Stored` — 0 recompression CPU, ~200× less RAM than eager PNG bitmaps).
  - Preserves unknown app-specific `extensions` verbatim on SNS ↔ SNX round-trip (`#[serde(flatten)]`).
  - Atomic save protocol (`.tmp` → `fsync` / `sync_all()` → OS atomic rename) making file corruption impossible on power loss.
- **Zero-Jank Background Auto-Save & Automatic Crash Recovery (`swiftnote-ffi`, `app.cpp`):**
  - Dedicated sleeping background `Condvar` saver thread (**0.00% idle CPU**, **0.00 ms stylus impact**, zero-copy `Arc<[u8]>` PDF sharing) saving atomically `1.8s` after pen lift, on Alt+Tab (`WM_ACTIVATEAPP`), and on app close (`WM_CLOSE`).
  - Unsaved notes & newly opened PDFs continuously auto-save to `%LOCALAPPDATA%\SwiftNoteS\drafts\autosave.swnote` and automatically recover on startup after any crash or power outage.
  - Configurable `Background Auto-Save (.swnote)` toggle inside **Settings → Canvas**.
- **Unlimited Lazy GPU PDF Engine & Hardware Smart Dark PDF (`win32_pdf.cpp`, `d2d_renderer.cpp`):**
  - Removed the 120-page PDF cap: opening any PDF (including 500–2,000+ page textbooks) probes page dimensions in `< 20 ms` and embeds the raw PDF once in `Arc<[u8]>`.
  - Bounded **LRU GPU PDF Bitmap Cache (max 8 pages in VRAM = ~35 MB cap)** with fast zero-zlib 32-bit BMP transfer (~10× faster than PNG decode) and 3 crisp zoom tiers (`1100 / 1800 / 2800 px`).
  - **Hardware GPU Smart Dark PDF (`B`):** Direct2D 1.3 `CLSID_D2D1ColorMatrix` + `CLSID_D2D1HueRotation(180°)` transforms white PDF pages into obsidian `#16181D` paper with crisp `#ECEFF4` text while preserving original hues of colored charts/diagrams (**0% extra CPU, 0 extra RAM**).
- **Lossless Vector-Overlay Searchable PDF Export (`lopdf` MIT in `swiftnote-render/src/pdf_export.rs`):**
  - Exporting a PDF-backed note (`Ctrl+Shift+E`) overlays Swift Note's variable-width vector ink stream directly onto the original embedded PDF pages — keeping 100% of original PDF text **selectable, copyable, Ctrl+F searchable, and vector-sharp**!

## [0.5.1] - 2026-11-30

### Changed & Legal Compliance
- **License Adopted:** Switched project license to **PolyForm Noncommercial License 1.0.0** ([LICENSE](LICENSE), `Cargo.toml`).
- **Third-Party Compliance:** Bundled verbatim upstream `SIL OFL 1.1` ([native/assets/fonts/OFL.txt](native/assets/fonts/OFL.txt)) for *Plus Jakarta Sans* and created [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) covering *Microsoft Fluent System Icons (MIT)*, *Plus Jakarta Sans (OFL 1.1)*, and all Rust crates; auto-copied beside `SwiftNoteS.exe` post-build.
- **Ergonomic Thickness Polish:** Expanded writing brush range to `0.40 – 14.00 px` (`t^2.15`, keeping `0.80 – 1.20 px` ultra-fine while unlocking headings up to `14 px`) and highlighters to `6.0 – 36.0 px`; restored dedicated `Export Blackboard PNG` shortcut inside **Settings → Canvas**.
- **Idle CPU Optimization:** Reduced idle Win32 message-loop wakeups from 83 Hz (`12 ms`) to 2 Hz (`500 ms` when idle, `150 ms` during Auto-Save debounce) for near-`0.0%` idle CPU.

## [0.5.0] - 2026-11-29

### Added
- **Full PDF & Xournal++ (`.xopp`) Document Ecosystem:**
  - **Native Windows 10/11 PDF Import (`win32_pdf.cpp`, zero external DLLs):** Open multi-page study PDFs via hardware `Windows.Data.Pdf.PdfDocument` on a dedicated MTA worker thread, rendering crisp retina page backgrounds as locked `PictureLayer` entities behind vector ink.
  - **Pure-Rust Dual-Theme Vector PDF 1.4 Export (`swiftnote-render/src/pdf_export.rs`):** Export multi-page true variable-width vector ink polygons, vector paper rulings/grids/dots, and Flate-compressed embedded images/PDF pages in **Clean White Print PDF** or **Blackboard Dark PDF**.
  - **Bidirectional Xournal++ (`.xopp`) Support (`swiftnote-core/src/xopp.rs`):** Native pure-Rust GZip XML `.xopp` reader & writer preserving multi-page sizes, templates, strokes, colors, line styles, and automatic companion PDF background attachment.
- **Vietnamese (`Tiếng Việt`) & English (`English`) Localization (`i18n.hpp`):**
  - User-selectable interface language inside **Settings → Appearance → Language** persisted in `settings.json`, switching 100% of menus, popovers, Settings tabs, Sidebar, and status toasts instantaneously with full Vietnamese diacritics via bundled `Plus Jakarta Sans`.
- **Ergonomic Non-Linear Brush Thickness Slider & Quick Size Chips:**
  - Re-calibrated normal writing brushes (`Pen`, `Pencil`, `Calligraphy`) to `0.40 – 8.00 px` with a non-linear `t^1.85` response curve (`0.05 px` steps below `2.0 px`) + 4 one-tap quick chips (`0.8 | 1.0 | 1.2 | 2.0 px`) tailored for everyday handwriting; highlighters use a dedicated `6.0 – 32.0 px` (`t^1.4`) range with chips (`10 | 14 | 18 | 24 px`).
- **Apple-Grade Solid Minimalism UI Overhaul (100% Opaque Surfaces, 1px Hairlines):**
  - **2 Shared 3-Cluster Layouts:** **Floating Pill (Default)** — 3 opaque floating pills (`radius 19px`, `height 38px`) over full-bleed canvas inspired by Apple Freeform — and **Pure Top Bar (`42px`)**, switching seamlessly in Settings with zero state loss.
  - **Official Microsoft Fluent System Icons (`MIT`) & Official Logo (`swiftnote-ink_logo.svg`):** Replaced all hand-drawn icons with 27 paired **Regular ↔ Filled** GPU-cached SVG `ID2D1PathGeometry` icons; embedded `swiftnote-ink_logo.svg` directly on GPU inside the Left Cluster squircle (opens Recent Notes Quick Switcher) and compiled multi-resolution `swiftnote_s.ico` (`16–256px`) into `SwiftNoteS.exe`.
  - **Bundled `Plus Jakarta Sans` (`SIL OFL 1.1`) Typography:** Loaded directly via DirectWrite `IDWriteFactory5` font set builder (`Regular/Medium/SemiBold/Bold`) with `Segoe UI Variable Text` fallback.
  - **Independent UI Theme (`System / Light / Dark`):** Decoupled from Non-Destructive Blackboard (`B`), auto-detecting Windows system theme via `AppsUseLightTheme` and syncing Windows titlebar dark mode.
  - **Custom RGBA Color Picker & Lean Paper Popover:** Added expandable GPU HSV 2D SV-square + Rainbow Hue bar + Checkerboard Alpha bar + live `#RRGGBB` / Alpha readout persisted per pen slot in `settings.json`; added crisp visual Paper Template Popover (`Math Grid`, `Ruled`, `Dotted`, `Blank` + `Apply to all pages`).
  - **macOS Inset-Grouped 2-Pane Settings Modal & Spring Micro-Animations:** Redesigned Settings with left Fluent-icon sidebar, spring-sliding active pills across **every** segmented control (`Interface Theme`, `Page Sidebar`, `Language`, `Stabilizer`, `Brush Type`, `Line Pattern`), inset grouped cards, visual layout preview cards, tactile button press scale (`0.92x`), smooth popover spring entrance, and animated iOS toggle switches.
  - **Optical 6-Layer Elevation Shadows:** Replaced flat hard popup shadows with smooth diffused 6-layer optical elevation shadows (Levels 1–3) strictly preserving the 2-Phase GPU Frame invariant.

### Fixed
- **CRITICAL (`d2d_renderer.cpp`, `shape.rs`):** Fixed rounded/pillow corners on rectangles, squares, and sharp shapes by adding angle-aware corner-preserving tangent breaks (`cos(theta) < 0.35`) in `compute_bezier_segment` AND upgrading `recognize_shape` to competitive Circle-vs-Rectangle scoring with 5→4 RDP collinear vertex merging (verified by unit test & live GPU screenshot).
- **CRITICAL (`toolbar.cpp`):** Fixed 20px vertical hit-test offset bug when clicking Pen Config color swatches permanently by unifying all Popover & Settings rendering and hit-testing into a single-source `popover_hits_` layout list.
- **Ink Quality (`d2d_renderer.cpp`):** Upgraded the **Graphite Pencil Engine** from raw 128×128 white noise to a 2-octave smooth tileable paper-tooth texture (`256×256`), layered soft graphite under-pass, and stylus tilt-aware elliptical shading.

## [0.4.0] - 2026-11-29

### Added
- **Non-Destructive Blackboard Mode (`B`) & Dual-Theme Editable PNG Export:**
  - Instant dark-board rendering (`#16181D` paper, `#0E1014` canvas, adaptive Apple dark chrome & Windows DWM immersive dark titlebar) with **chroma-preserving smart color inversion** (`Color::blackboard_mapped`: achromatic black/dark gray ↔ crisp chalk white `#ECEFF4`; chromatic blues/reds/greens preserve hue and gently lift dark luma).
  - Underlying vector strokes remain untouched so exporting Clean White PNG (`Ctrl+S`) is always print-ready, while `Export Blackboard PNG` renders dark visuals while still embedding the editable `swNK` vector document.
- **Hold-to-Shape thuần Rust + Tactile Apple-Blue Pulse Feedback:**
  - Pausing the pen briefly (`220–700 ms`, configurable in Settings) at the end of a freehand stroke automatically snaps lines, circles, ellipses, rectangles, and triangles right under the nib with an expanding Apple-blue pulse ring and live drag-to-adjust before pen-up.
- **Lossless Clipboard Image Paste (`Ctrl+V`) & Interactive `PictureLayer`:**
  - Native Win32 clipboard reader prefers lossless `PNG` format and falls back to `CF_DIBV5`/`CF_DIB` (32-bit BGRA & 24-bit BGR, top-down & bottom-up), paired with `normalize_clipboard_rgba` to repair Windows 32-bit all-zero alpha automatically.
  - GPU `ID2D1Bitmap1` image layer renders cleanly behind ink with Apple-style corner resize/move/delete adorners (`Delete`/`Backspace` supported, 100% undoable via `Ctrl+Z`, persisted in editable PNG `swNK` snapshots).
- **Dynamic Quick Pen Slots (1–10 Max, 5 Clean Defaults) & Line Patterns:**
  - Starts with 5 clean quick pen slots inside an Apple pill dock; users can add slots up to 10 (`+` button) or remove down to 1 inside Pen Config, and switch each slot between `Solid`, `Dashed`, and `Dotted` (`StrokePattern`) rendered smoothly on GPU.
- **Cornell Notes Paper Template (`PaperTemplate::Cornell`):**
  - Added Cornell study layout (header band, red vertical cue divider, ruled notes area, and summary footer) rendered consistently on GPU canvas, Sidebar thumbnails, and PNG export.
- **Apple-Grade UI, 4-Tab Settings Modal & Atomic `settings.json` (`schema_version = 2`):**
  - Redesigned top bar, flyouts, sidebar, and centered 4-Tab Settings Modal (`Appearance`, `Pens & Ink`, `Shortcuts`, `Canvas`) with Apple macOS/iPadOS surface tokens, `Segoe UI Variable Text`, iOS toggle switches, live conflict-free single-key shortcut rebinding, Focus Mode (`Tab`), and Borderless Fullscreen (`F` / `F11`).
  - Atomic tmp+rename persistence to `%APPDATA%\SwiftNoteS\settings.json`.

### Performance & UX
- **Fluid Design Physics:** Added 120–240Hz smooth mouse wheel interpolation, gentle Apple-style spring rubber-band recovery at the top boundary (while keeping seamless bottom infinite-flow auto-append page), and smooth kinetic momentum wheel scrolling in the Sidebar.

## [0.3.0] - 2026-11-29

### Added
- **Swift Note S (SNS) Hybrid Rust + C++20 Architecture (`crates/swiftnote-ffi`, `native/`):**
  - Built zero-allocation C-ABI static library (`swiftnote-ffi`) bridging `swiftnote-core` & `swiftnote-render` to a cross-platform C++20 GPU frontend (`IGpuRenderer`, `SwiftNoteApp`, `scripts/build-win.ps1`).
  - **Windows-First Hardware GPU Engine (`native/src/platform/win32/d2d_renderer.cpp`):** Direct3D 11 + Direct2D 1.3 (`ID2D1Ink`, `ID2D1InkStyle`) + DirectWrite + DXGI Flip-Model Waitable SwapChain with `DXGI_PRESENT_ALLOW_TEARING` low-latency presentation.
  - **Native 240Hz+ Hardware Stylus Input (`win32_main.cpp`):** `WM_POINTER` + `GetPointerPenInfoHistory` raw sub-pixel `HIMETRIC` coordinates, 1024-level pressure, tilt X/Y, hardware eraser tip & barrel button, hardware palm rejection, 2-finger pinch-to-zoom, and `MICROSOFT_TABLETPENSERVICE_PROPERTY` zero-delay stylus flags.
  - **Adaptive GPU Page Preview Sidebar (`native/src/app/sidebar.cpp`):** Auto-shows smoothly when zooming out leaves enough space (with hysteresis) and toggles manually via Toolbar / `Ctrl+B`; virtualized dirty-tracked GPU thumbnails (`160×208` `ID2D1Bitmap1`), smooth jump-to-page, drag-and-drop page reordering (`sn_doc_move_page`), quick duplicate/delete actions, and `+ Add Page`.
  - **Seamless Infinite-Flow Auto-Append Page:** Automatically appends a fresh blank page when scrolling or coasting with kinetic inertia past the bottom of the last page (with single-gesture and empty-trailing-page anti-spam guardrails) so writing flow never stalls.
  - **Scrble Ink-style Minimalist Toolbar & Tools:** 9 quick color/size dots, 5 GPU brush types (Pen, Pencil with procedural graphite grain, Calligraphy elliptical nib, uniform-layer Round & Square Highlighters), Freehand/Line/Ink-to-Shape, Segment/Whole-Stroke Eraser with Back-to-Pen, Interactive Ruler with angle readout & stroke snapping, Lasso Selection (drag/duplicate/delete), fading Laser Pointer, Editable PNG (`swNK`) Save/Open, and Right-Click Draw / Left-Click Erase mouse ergonomics.

### Fixed
- **CRITICAL (`d2d_renderer.cpp`):** Eliminated disappearing UI/toolbar glitches by enforcing a strict **2-Phase GPU Frame Pipeline** (offscreen GPU thumbnail synthesis strictly before `begin_frame()`, zero render-target switches during active clip stacks).
- **CRITICAL (`d2d_renderer.cpp` & `swiftnote-ffi`):** Eliminated Wet-to-Dry stroke shift (`0.00px`) and dry-ink bitmap blur by caching per-stroke GPU-resident `ID2D1Ink` vector primitives rendered directly in the exact same transform & DPI space as wet ink with R-Tree viewport culling.
- **UX (`app.cpp`):** Locked horizontal page centering whenever the page fits inside the available canvas area (accounting dynamically for Sidebar animation width) and enabled smooth kinetic drag-to-scroll on the background margins with Pen or mouse.

### Performance
- Converted wet-ink point processing and `ID2D1Ink` geometry updates to **O(1) incremental appends** per 240Hz packet (`SetSegmentAtEnd` + `AddSegments`), set default stabilizer to `Off` (with live `raw_tail` glue when enabled), and bypassed VSync wait during active inking via `Present1(0, tearing)`.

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

[Unreleased]: https://github.com/nguyennguyenplus-source/swiftnotes/compare/v0.8.5...HEAD
[0.8.5]: https://github.com/nguyennguyenplus-source/swiftnotes/compare/v0.8.0...v0.8.5
[0.8.0]: https://github.com/nguyennguyenplus-source/swiftnotes/compare/v0.7.0...v0.8.0
[0.7.0]: https://github.com/nguyennguyenplus-source/swiftnotes/compare/v0.2.5...v0.7.0
[0.2.5]: https://github.com/nguyennguyenplus-source/swiftnotes/compare/v0.2.4...v0.2.5
[0.2.4]: https://github.com/nguyennguyenplus-source/swiftnotes/compare/v0.2.3...v0.2.4
[0.2.3]: https://github.com/nguyennguyenplus-source/swiftnotes/compare/v0.2.2...v0.2.3
[0.2.2]: https://github.com/nguyennguyenplus-source/swiftnotes/compare/v0.2.1...v0.2.2
[0.2.1]: https://github.com/nguyennguyenplus-source/swiftnotes/compare/v0.2.0...v0.2.1
[0.2.0]: https://github.com/nguyennguyenplus-source/swiftnotes/compare/v0.1.3...v0.2.0
[0.1.3]: https://github.com/nguyennguyenplus-source/swiftnotes/compare/v0.1.2...v0.1.3
[0.1.2]: https://github.com/nguyennguyenplus-source/swiftnotes/compare/v0.1.1...v0.1.2
[0.1.1]: https://github.com/nguyennguyenplus-source/swiftnotes/compare/v0.1.0...v0.1.1
[0.1.0]: https://github.com/nguyennguyenplus-source/swiftnotes/releases/tag/v0.1.0
