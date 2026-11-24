# Swift Note (`swiftnote-ink`) — Project Guidelines (AGENTS.md)

> Curated project rules synthesized from `affaan-m/ecc` (Rust rules & reviewer checklist), `multica-ai/andrej-karpathy-skills`, and `obra/superpowers` for building **Swift Note (SwiftNote)** — a Linux-native, low-latency handwriting and note-taking application in **Rust + GTK4**.

---

## 1. Project Context & Architecture Boundaries

- **App Name:** Swift Note (`SwiftNote`)
- **Repository:** `https://github.com/nguyennguyenplus-source/swiftnote-ink`
- **License:** `GPL-3.0-or-later` (preserve `LICENSE` untouched).
- **Target OS:** Linux (Zorin OS 18.1 Core / Ubuntu 24.04 LTS / GNOME, supporting both Wayland `zwp_tablet_v2` and X11 XInput2).
- **Tech Stack:** Rust + GTK4 (`gtk4-rs`, Libadwaita) + Tiled 2D rendering (`tiny-skia` + background worker pool, extensible to `wgpu`/`vello`).
- **Quality Bar:** Feature parity and ink latency/rendering performance must be **equal to or better than Scrble Ink v6.8.6.0**.
- **Crate Separation:** Keep the document/ink/geometry/storage engine (`swiftnote-core`) and 2D renderer (`swiftnote-render`) strictly OS-independent, and isolate GTK4 / Linux portal / Wayland-X11 integration in `swiftnote-gtk`. This keeps core logic fast to unit-test and benchmark headlessly (`cargo test`, `cargo bench`).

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

Every commit, version bump, and push to `https://github.com/nguyennguyenplus-source/swiftnote-ink` MUST follow these rules without exception:

1. **Conventional Commits:**
   - Format: `<type>(<optional-scope>): <concise imperative summary>`
   - Allowed types: `feat`, `fix`, `perf`, `refactor`, `test`, `docs`, `chore`, `build`, `ci`.
   - Scopes: `core`, `render`, `gtk`, `workspace`, `release`, `scripts`, `docs`.
   - Keep commits atomic and logical — never dump unrelated changes into one vague commit like `"update"` or `"wip"`.
2. **Semantic Versioning (`MAJOR.MINOR.PATCH` in `[workspace.package].version`):**
   - Pre-1.0 development (`0.MINOR.PATCH`):
     - Bump **`MINOR`** (`0.1.0` → `0.2.0` → `0.3.0` → ...) when completing a major feature phase or breaking core/file-format change.
     - Bump **`PATCH`** (`0.1.0` → `0.1.1`) for bug fixes, performance improvements, or small UI polish.
   - Bump to **`1.0.0`** when full Scrble Ink feature parity & stable open file format are reached.
   - All workspace crates inherit `version.workspace = true` so versions stay strictly synchronized.
3. **Changelog Discipline (`CHANGELOG.md`):**
   - Follow [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) (`[Unreleased]` at top, plus dated `[X.Y.Z] - YYYY-MM-DD` sections with `Added`, `Changed`, `Fixed`, `Performance`, `Removed`).
   - Update `CHANGELOG.md` whenever shipping a feature, fix, or version bump — never let code ship without changelog traceability.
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
