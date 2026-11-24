#!/usr/bin/env bash
# Setup & verification script for Swift Note on Zorin OS 18.1 Core (Ubuntu 24.04 LTS / GTK 4.14 + Libadwaita 1.5)
set -euo pipefail

echo "=== 1. Installing GTK4, Libadwaita, and C build dependencies ==="
sudo apt-get update
sudo apt-get install -y \
  build-essential \
  pkg-config \
  libgtk-4-dev \
  libadwaita-1-dev \
  curl \
  git

echo "=== 2. Checking GTK4 & Libadwaita versions ==="
pkg-config --modversion gtk4 libadwaita-1

echo "=== 3. Installing Rust toolchain (if missing) ==="
if ! command -v cargo >/dev/null 2>&1; then
  curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh -s -- -y --component clippy,rustfmt
  # shellcheck disable=SC1091
  source "$HOME/.cargo/env"
fi

rustc --version
cargo --version

echo "=== 4. Running full workspace verification (fmt, clippy, tests) ==="
cargo fmt --all --check
cargo clippy --workspace --all-targets -- -D warnings
cargo test --workspace

echo "=== 5. Building release binary (swiftnote) ==="
cargo build --release -p swiftnote-gtk --bin swiftnote
echo "Done! Launch with: cargo run --release -p swiftnote-gtk --bin swiftnote"
