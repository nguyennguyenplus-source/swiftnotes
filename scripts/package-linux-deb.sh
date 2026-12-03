#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/native/build-linux"
OUT_DIR="${ROOT_DIR}/dist"

VER="$(grep -m1 '^version = ' "${ROOT_DIR}/Cargo.toml" | sed 's/version = "\(.*\)"/\1/')"
CMAKE_VER="$(grep -m1 'project(SwiftNoteS VERSION ' "${ROOT_DIR}/native/CMakeLists.txt" | sed 's/.*VERSION \([0-9.]*\).*/\1/')"

if [[ "${VER}" != "${CMAKE_VER}" ]]; then
    echo "Version mismatch: Cargo.toml (${VER}) != native/CMakeLists.txt (${CMAKE_VER})" >&2
    exit 1
fi

if [[ ! -x "${BUILD_DIR}/SwiftNoteS" ]]; then
    echo "Missing built binary at ${BUILD_DIR}/SwiftNoteS. Run ./scripts/build-linux.sh first." >&2
    exit 1
fi

PKG_ROOT="${OUT_DIR}/deb-stage/swiftnote_${VER}_amd64"
rm -rf "${PKG_ROOT}"
mkdir -p \
    "${PKG_ROOT}/DEBIAN" \
    "${PKG_ROOT}/usr/bin" \
    "${PKG_ROOT}/usr/share/swiftnote/fonts" \
    "${PKG_ROOT}/usr/share/doc/swiftnote" \
    "${PKG_ROOT}/usr/share/applications" \
    "${PKG_ROOT}/usr/share/mime/packages" \
    "${PKG_ROOT}/usr/share/icons/hicolor/scalable/apps"

install -m 0755 "${BUILD_DIR}/SwiftNoteS" "${PKG_ROOT}/usr/bin/SwiftNoteS"
cp -a "${ROOT_DIR}/native/assets/fonts/." "${PKG_ROOT}/usr/share/swiftnote/fonts/"
install -m 0644 "${ROOT_DIR}/LICENSE" "${PKG_ROOT}/usr/share/doc/swiftnote/copyright"
install -m 0644 "${ROOT_DIR}/THIRD_PARTY_NOTICES.md" "${PKG_ROOT}/usr/share/doc/swiftnote/THIRD_PARTY_NOTICES.md"
install -m 0644 "${ROOT_DIR}/scripts/linux/com.swiftnote.SwiftNoteS.desktop" \
    "${PKG_ROOT}/usr/share/applications/com.swiftnote.SwiftNoteS.desktop"
install -m 0644 "${ROOT_DIR}/scripts/linux/swiftnote-mime.xml" \
    "${PKG_ROOT}/usr/share/mime/packages/swiftnote.xml"
install -m 0644 "${ROOT_DIR}/docs/images/logo.svg" \
    "${PKG_ROOT}/usr/share/icons/hicolor/scalable/apps/com.swiftnote.SwiftNoteS.svg"

INSTALLED_KB="$(du -sk "${PKG_ROOT}/usr" | awk '{print $1}')"

cat > "${PKG_ROOT}/DEBIAN/control" <<EOF
Package: swiftnote
Version: ${VER}
Section: office
Priority: optional
Architecture: amd64
Installed-Size: ${INSTALLED_KB}
Depends: libgtk-4-1, libcairo2, libpango-1.0-0, libpangocairo-1.0-0, libfontconfig1, libpoppler-glib8
Maintainer: Swift note Contributors <https://github.com/nguyennguyenplus-source/swiftnotes>
Homepage: https://github.com/nguyennguyenplus-source/swiftnotes
Description: Ultra-low-latency native handwriting and PDF study app
 Swift note S is a native Rust + C++20 handwriting, STEM shapes, offline LaTeX,
 Audio Sync-to-Ink, and PDF annotation studio with open .swnote storage.
EOF

cat > "${PKG_ROOT}/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q /usr/share/applications || true
fi
if command -v update-mime-database >/dev/null 2>&1; then
    update-mime-database /usr/share/mime || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor || true
fi
exit 0
EOF
chmod 0755 "${PKG_ROOT}/DEBIAN/postinst"

cp "${PKG_ROOT}/DEBIAN/postinst" "${PKG_ROOT}/DEBIAN/postrm"
chmod 0755 "${PKG_ROOT}/DEBIAN/postrm"

mkdir -p "${OUT_DIR}"
DEB_PATH="${OUT_DIR}/swiftnote_${VER}_amd64.deb"
rm -f "${DEB_PATH}" "${DEB_PATH}.sha256"

dpkg-deb --root-owner-group --build "${PKG_ROOT}" "${DEB_PATH}"
(cd "${OUT_DIR}" && sha256sum "$(basename "${DEB_PATH}")" > "$(basename "${DEB_PATH}").sha256")

rm -rf "${OUT_DIR}/deb-stage"
echo "[OK] Packaged DEB: ${DEB_PATH}"
cat "${DEB_PATH}.sha256"
