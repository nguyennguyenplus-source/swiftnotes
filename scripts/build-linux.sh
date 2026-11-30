#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/native/build-linux"
RUN_TESTS=0

for arg in "$@"; do
    case "$arg" in
        --test) RUN_TESTS=1 ;;
        *)
            echo "Unknown option: $arg" >&2
            echo "Usage: $0 [--test]" >&2
            exit 1
            ;;
    esac
done

echo "[1/3] Building Rust core FFI staticlib (release)..."
cargo build --release -p swiftnote-ffi --manifest-path "${ROOT_DIR}/Cargo.toml"

echo "[2/3] Configuring & compiling SwiftNoteS + SwiftNoteS_Tests (Linux C++20 + GTK4 + Cairo)..."
GEN_ARGS=()
if command -v ninja >/dev/null 2>&1; then
    GEN_ARGS=(-G Ninja)
fi
cmake -S "${ROOT_DIR}/native" -B "${BUILD_DIR}" "${GEN_ARGS[@]}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DRUST_LIB_DIR="${ROOT_DIR}/target/release"
cmake --build "${BUILD_DIR}" --parallel

echo "[3/3] Built successfully: ${BUILD_DIR}/SwiftNoteS"

if [[ "${RUN_TESTS}" -eq 1 ]]; then
    echo "[Test] Running ${BUILD_DIR}/SwiftNoteS_Tests..."
    "${BUILD_DIR}/SwiftNoteS_Tests"
fi
