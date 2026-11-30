# Swift Note S (`swiftnote-ink` / SNS) — Project Guidelines (AGENTS.md)

> Curated project rules synthesized from `affaan-m/ecc` (Rust rules & reviewer checklist), `multica-ai/andrej-karpathy-skills`, and `obra/superpowers` for building **Swift Note S (SNS)** — a high-performance, ultra-low-latency handwriting and note-taking application in **Hybrid Rust + C++20 (Windows-first GPU Direct2D 1.3, Linux-ready)**.

---

## 1. Project Context & Architecture Boundaries

- **App Name:** Swift Note S (`SNS` / binary `SwiftNoteS.exe` on Windows)
- **Repository:** `https://github.com/nguyennguyenplus-source/swiftnotes`
- **License:** `PolyForm-Noncommercial-1.0.0` (preserve `LICENSE`, `THIRD_PARTY_NOTICES.md`, and `native/assets/fonts/OFL.txt` untouched).
- **North Star Principle:** Ultra-smooth, simple & effective, lightweight, minimal RAM & idle CPU footprint (`0%` idle CPU, bounded LRU GPU/PDF caches, background zero-jank `.swnote` Auto-Save).
- **Unified Native Document Format:** `.swnote` (ZIP container shared between SNS & SNX, embedding original PDFs verbatim via `Store` + per-page compressed `.snpage` vector shards + content-addressed assets + unknown-field round-trip preservation).
- **Target OS:** **Windows-first** (Win32 Per-Monitor DPI v2, `WM_POINTER` 240Hz+ raw `HIMETRIC` stylus input, Direct3D 11 + Direct2D 1.3 `ID2D1Ink` + DirectWrite + DXGI Flip-Model Waitable/Tearing SwapChain), designed cleanly for **Linux** (cross-platform C++20 `IGpuRenderer` & `SwiftNoteApp` controller ready for Skia/Vulkan + Wayland/X11; legacy `swiftnote-gtk` preserved).
- **Tech Stack:**
  - **Rust Core (`crates/swiftnote-core`, `crates/swiftnote-ffi`, `crates/swiftnote-render`):** OS-independent document model, multi-page sheets, `rstar` R-Tree spatial index, cusp-preserving stabilizer, segment/stroke eraser, lasso selection, Ink-to-Shape, undo/redo, editable PNG (`swNK`) persistence, exposed via zero-alloc C-ABI `staticlib` (`swiftnote-ffi`).
  - **C++20 GPU Frontend (`native/`):** Cross-platform editor controller (`src/app/`) + platform GPU/input backends (`src/platform/win32/`, future `src/platform/linux/`).
- **Quality Bar:** Ink smoothness, visual sharpness, input-to-photon latency, and architectural efficiency MUST be **equal to or better than Scrble Ink (SI) v6.8.6.0** — never patch symptoms with hacky workarounds.
- **2-Phase GPU Frame Invariant (MANDATORY):** Never call `EndDraw()` or switch D2D render targets inside `begin_frame() .. end_frame()`. All offscreen thumbnail/cache updates MUST run in Phase 1 strictly before `begin_frame()`. Wet Ink and Dry Ink MUST share the exact same Bezier math, DPI, and transform space (`0.00px` wet-to-dry shift, vector-sharp at 25%–800% zoom).
- **C++20 Build Bar:** `native/` MUST compile cleanly with MSVC `/W4` (zero warnings) via `scripts/build-win.ps1 -Test` and link `target/release/swiftnote_ffi.lib`.

### 1.1 Language Division & Ecosystem Guardrails (MANDATORY)

- **Rust Core & Render (`swiftnote-core`, `swiftnote-render`):** Own 100% of document models, geometry/spatial algorithms, new interactive session state machines, atomic persistence (`.swnote`, `.xopp`, PNG `swNK`), and PDF export (lossless overlay + TrueType `CIDFontType2` / `ToUnicode` Unicode fonts). Write new business/session logic in `swiftnote-core` so it is directly unit/property-testable in pure Rust.
- **Rust FFI (`swiftnote-ffi`) — Thin, Modular C-ABI Adapter:**
  - Keep `swiftnote-ffi` split by domain (`types`, `autosave`, `guard`, `engine`, `settings_doc`, `inking`, `selection`, `objects`, `persistence`) and avoid adding new business logic directly in FFI; prefer compact command/struct APIs over proliferating single-field setters.
  - Pure modules (`types.rs`, `autosave.rs`) MUST remain zero-`unsafe`; do NOT re-introduce crate-wide `#![allow(unsafe_code)]`.
  - Every `extern "C"` entrypoint MUST stay wrapped in `ffi_guard` (`catch_unwind`). **NEVER set `panic = "abort"` in `[profile.release]`** (unwinding is required to prevent UB across the FFI boundary).
  - Any `#[repr(C)]` struct or C-ABI signature change MUST update `native/include/swiftnote_ffi.h`, `SnAbiLayout`, and bump `SN_ABI_VERSION`, verified by `SwiftNoteS_Tests.exe`.
- **C++20 Native Frontend (`native/`):** Focus strictly on C++20's strengths — 240Hz+ stylus input (`WM_POINTER`), Direct3D 11 / Direct2D 1.3 `ID2D1Ink` (Windows) and future Skia/Vulkan (Linux Milestone 2), OS bridges (`C++/WinRT Windows.Data.Pdf`, `IFileOpenDialog`/`IFileSaveDialog`, rotating diagnostics log & lazy `dbghelp.dll` minidump), and minimal custom UI chrome (`src/app/`).
  - Never use `<filesystem>` for UTF-8 Windows paths inside `src/app/` (use UTF-16 Win32 `PlatformHost` helpers).
  - Keep `app.manifest` (`PerMonitorV2`, `longPathAware`, `UTF-8`) and `app.rc` (`VS_VERSION_INFO`) synced with `CMakeLists.txt` (`PROJECT_VERSION`).
- **Lean Ecosystem & Footprint Guardrail:**
  - Keep `swiftnote-render` feature-gated (`tile-cache` / `rayon` disabled for `swiftnote-ffi`, enabled only for `swiftnote-gtk`) so `SwiftNoteS.exe` carries zero dead CPU-tile/threadpool weight.
  - Prefer zero-dependency pure-Rust crates (`zlib-rs`, `ttf-parser`) and lazy on-disk assets (`fonts/`) to keep the Windows portable bundle ultra-lean (~1.5–2 MB ZIP, zero external runtime DLLs, `0%` idle CPU).
  - Before release, verify `.\scripts\package-win.ps1` passes (version sync check between `Cargo.toml` & `native/CMakeLists.txt`, full build, `SwiftNoteS_Tests.exe`, portable ZIP + `.sha256`).

---

## 2. Engineering Discipline (Karpathy Guidelines)

1. **Think Before Coding:** Surface assumptions, tradeoffs, and ambiguities before implementing. If a simpler design exists, propose it.
2. **Simplicity First:** Write the minimum clean code that solves the problem. No speculative abstractions, unused config knobs, or premature frameworks.
3. **Surgical Changes:** Touch only what the current task requires. Do not reformat or refactor unrelated working code. Clean up orphans introduced by your own changes.
4. **Goal-Driven Execution:** Turn every task into verifiable criteria (failing test → minimal fix → passing test / benchmark).

---

## 3. Rust Coding & Performance Standards (ECC Rust)

- **Formatting & Linting:** Always pass `cargo fmt --all --check` and `cargo clippy --all-targets -- -D warnings`.
- **Error Handling:**
  - Never use `.unwrap()` or `.expect()` in production paths (enforced via workspace Clippy `unwrap_used = "deny"`, `expect_used = "deny"`; allowed only inside `#[cfg(test)]` or benchmarks).
  - Use `thiserror` for typed errors in core/library crates; use `anyhow` with `.with_context(...)` at the application boundary.
  - Never silently discard `#[must_use]` results with `let _ = ...` unless explicitly justified.
- **Ownership & Hot-Path Performance (Critical for Stylus Inking):**
  - Borrow (`&T`, `&str`, `&[T]`) by default; never `.clone()` blindly to satisfy the borrow checker.
  - Avoid heap allocations (`String`, `Vec` growth, `to_owned()`) inside stylus input and per-frame render hot paths — pre-allocate buffers (`Vec::with_capacity`) and reuse scratch buffers.
  - Use spatial indexing (`rstar` R-Tree) for stroke hit-testing, segment erasing, and lasso selection rather than linear scans over all strokes.
- **Type Safety & State Machines:**
  - Model tool modes, layer types, and input states as Rust `enum`s so illegal states are unrepresentable.
  - Use exhaustive `match` on business-critical enums (avoid `_ =>` catch-alls that hide new variants).
  - Use newtypes for distinct coordinate spaces (`ScreenPoint`, `CanvasPoint`, `PagePoint`) so coordinate spaces are never mixed up.
- **Concurrency:**
  - Keep stylus input handling and UI thread non-blocking; offload tile rasterization, PNG/PDF export, and auto-save to background workers via bounded channels (`sync_channel` / bounded async channels).
  - Never block the GTK main loop with heavy I/O, compression, or PDF rendering.
- **Unsafe Code:**
  - Minimize `unsafe`; prefer safe bindings (`gtk4-rs`, `tiny-skia`, `wgpu`, etc.).
  - Every `unsafe` block MUST have a `// SAFETY:` comment proving all required invariants.

---

## 4. Debugging, Testing & Verification (Superpowers + ECC Rust)

- **Root Cause First (`systematic-debugging`):** Never guess-and-patch symptoms (especially for GTK4/Wayland/GPU issues). Reproduce, trace data flow to the root cause, and write a minimal failing test first.
- **TDD (`test-driven-development` + `rust-testing`):**
  - Core logic (stroke smoothing, pressure curve, segment eraser splitting, spacer shifting, PNG chunk serialization/deserialization, Ink-to-Shape) must have unit tests (`#[cfg(test)]`) and property/roundtrip tests (`proptest`) where applicable.
  - Add `criterion` benchmarks for stroke tessellation, spatial hit-testing, and tile rendering to catch performance regressions.
- **Evidence Before Completion (`verification-before-completion`):**
  - Never claim a build, fix, or feature is complete without running fresh verification commands (`cargo fmt --all --check`, `cargo clippy --all-targets -- -D warnings`, `cargo test`, and relevant benchmarks) and reading their actual output.

---

## 5. Git Workflow, Semantic Versioning & Release Management (MANDATORY)

Every commit, version bump, and push to `https://github.com/nguyennguyenplus-source/swiftnotes` MUST follow these rules without exception:

1. **Conventional Commits:**
   - Format: `<type>(<optional-scope>): <concise imperative summary>`
   - Allowed types: `feat`, `fix`, `perf`, `refactor`, `test`, `docs`, `chore`, `build`, `ci`.
   - Scopes: `core`, `ffi`, `render`, `native`, `win32`, `gtk`, `workspace`, `release`, `scripts`, `docs`.
   - Keep commits atomic and logical — never dump unrelated changes into one vague commit like `"update"` or `"wip"`.
2. **Semantic Versioning (`MAJOR.MINOR.PATCH` synchronized across `[workspace.package].version` in `Cargo.toml` AND `project(SwiftNoteS VERSION X.Y.Z)` in `native/CMakeLists.txt`):**
   - Pre-1.0 development (`0.MINOR.PATCH`):
     - Bump **`MINOR`** (`0.2.5` → `0.3.0` → `0.4.0` → ...) when completing a major feature phase or architectural/file-format milestone.
     - Bump **`PATCH`** (`0.3.0` → `0.3.1`) for bug fixes, latency/performance improvements, or focused UX polish.
   - Bump to **`1.0.0`** when full Scrble Ink parity & Windows + Linux production readiness are reached.
   - Every Rust crate inherits `version.workspace = true` AND `native/CMakeLists.txt` MUST match `Cargo.toml` identically on every release.
3. **Changelog & Spec Discipline (`CHANGELOG.md` + Architecture Spec):**
   - Follow [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) (`[Unreleased]` at top, plus dated `[X.Y.Z] - YYYY-MM-DD` sections with `Added`, `Changed`, `Fixed`, `Performance`, `Removed`).
   - Update `CHANGELOG.md` and keep architecture specs synchronized whenever shipping a feature, fix, or version bump — never let code ship without changelog & version traceability.
4. **Tagging & Pushing Discipline:**
   - Every version bump MUST have an **annotated Git tag** matching the exact workspace version: `git tag -a vX.Y.Z -m "Release vX.Y.Z: <summary>"`.
   - Before every push to `origin`:
     1. Run fresh verification (`cargo fmt --all --check`, `cargo clippy`, `cargo test`).
     2. Confirm `git status` contains zero temporary/build/secret files (`target/`, `*.log`, scratch artifacts).
     3. Whenever `swiftnote-gtk` is modified from a non-Linux host, push to `main` FIRST and verify the GitHub Actions Ubuntu 24.04 CI workflow reaches `conclusion == "success"` before tagging (`vX.Y.Z`) or asking the user to pull & run.
     4. Push branch AND tags cleanly (`git push origin main --follow-tags`).
   - **Never force-push (`--force`) to `main`** and never rewrite published tags.

---

## 6. Installed Workspace Skills (`.agents/skills/`)

Activate on demand when relevant:
- `rust-patterns` — Idiomatic Rust ownership, traits, concurrency, error handling.
- `rust-testing` — Unit, integration, `rstest`, `proptest`, `mockall`, `criterion` benchmarks, `cargo-llvm-cov`.
- `karpathy-guidelines` — Anti-overengineering & surgical-change checklist.
- `brainstorming` — Design exploration before building complex subsystems.
- `writing-plans` — Breaking features into bite-sized, verifiable tasks.
- `test-driven-development` — Strict RED-GREEN-REFACTOR discipline.
- `systematic-debugging` — 4-phase root-cause investigation & defense-in-depth.
- `verification-before-completion` — Mandatory fresh verification gate before completion claims.
