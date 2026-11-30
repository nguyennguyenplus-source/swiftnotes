# Contributing to Swift Note S

Thank you for your interest in contributing to **Swift Note S**! This guide covers repository layout, local builds, coding standards, and how to submit pull requests.

## Architecture Overview

Swift Note S uses a hybrid **Rust + C++20** architecture:

```text
crates/
├── swiftnote-core/     # OS-independent document model, .swnote/.xopp I/O, rstar R-Tree, stabilizer, shapes, undo/redo
├── swiftnote-render/   # Pure-Rust PNG (swNK) & Vector PDF 1.4 / lossless lopdf overlay export, paper templates
├── swiftnote-ffi/      # Thin panic-guarded C-ABI staticlib bridge (swiftnote_ffi.lib)
└── swiftnote-gtk/      # Legacy Linux GTK4/Libadwaita frontend (Milestone 2 will add C++20 Skia/Vulkan)

native/
├── include/            # C-ABI header (swiftnote_ffi.h) & cross-platform C++20 headers
├── src/app/            # Platform-independent editor controller, toolbar, object editor, settings, sidebar
├── src/platform/win32/ # Win32 PerMonitorV2, WM_POINTER 240Hz+, Direct3D 11 + Direct2D 1.3 + DirectWrite + WinRT PDF
├── assets/             # Bundled fonts (Plus Jakarta Sans, Patrick Hand) & icons
└── tests/              # Native C++ ABI, PDF, UTF-8, controller & diagnostics test suite
```

## Prerequisites

### Windows 10 / 11 (Primary Target)
- **Rust** (stable toolchain with `rustfmt` and `clippy`) via [rustup](https://rustup.rs/)
- **Visual Studio 2022** (Desktop development with C++ workload, MSVC v143, Windows 10/11 SDK)
- **CMake 3.20+** and **Ninja** (bundled with Visual Studio 2022)

### Linux (Ubuntu 24.04 / Zorin OS 18+)
- **Rust** (stable toolchain)
- `build-essential`, `pkg-config`, `libgtk-4-dev`, `libadwaita-1-dev` (or run `./scripts/setup-zorin.sh`)

## Building & Testing

### Windows (PowerShell)

```powershell
# 1. Verify Rust formatting, Clippy lints, and unit/property tests
cargo fmt --all --check
cargo clippy --all-targets -- -D warnings
cargo test

# 2. Build Rust FFI staticlib + SwiftNoteS.exe (MSVC /W4) and run C++ tests
./scripts/build-win.ps1 -Test

# 3. Package portable ZIP + SHA-256 checksum into dist/
./scripts/package-win.ps1 -SkipBuild
```

### Linux (GTK4 Workspace)

```bash
cargo fmt --all --check
cargo clippy --workspace --all-targets -- -D warnings
cargo test --workspace
cargo run --release -p swiftnote-gtk --bin swiftnote
```

## Engineering Standards

- **Rust:** No `.unwrap()` or `.expect()` in production code (`clippy::unwrap_used` and `clippy::expect_used` are denied). Keep hot paths (stylus input, rendering) allocation-free.
- **FFI Boundary:** Keep `swiftnote-ffi` thin and panic-safe (`ffi_guard`). Never set `panic = "abort"`. Any `#[repr(C)]` struct change must update `native/include/swiftnote_ffi.h`, `SnAbiLayout`, and bump `SN_ABI_VERSION`.
- **C++20 / Direct2D:** Compile with zero warnings under MSVC `/W4`. Respect the **2-Phase GPU Frame Invariant** (never call `EndDraw()` or switch render targets inside `begin_frame() .. end_frame()`).
- **Commits:** Follow [Conventional Commits](https://www.conventionalcommits.org/) (`feat(core): ...`, `fix(win32): ...`, `docs: ...`).

## Licensing Note

Swift Note S is licensed under the **PolyForm Noncommercial License 1.0.0** ([LICENSE](LICENSE)). By submitting a pull request, you agree that your contributions will be licensed under the same terms.
