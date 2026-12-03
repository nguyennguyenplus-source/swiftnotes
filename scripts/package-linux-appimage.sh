#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/native/build-linux"
OUT_DIR="${ROOT_DIR}/dist"

VER="$(grep -m1 '^version = ' "${ROOT_DIR}/Cargo.toml" | sed 's/version = "\(.*\)"/\1/')"
if [[ ! -x "${BUILD_DIR}/SwiftNoteS" ]]; then
    echo "Missing built binary at ${BUILD_DIR}/SwiftNoteS. Run ./scripts/build-linux.sh first." >&2
    exit 1
fi

APPDIR="${OUT_DIR}/SwiftNoteS.AppDir"
rm -rf "${APPDIR}"
mkdir -p \
    "${APPDIR}/usr/bin" \
    "${APPDIR}/usr/share/swiftnote/fonts" \
    "${APPDIR}/usr/share/applications" \
    "${APPDIR}/usr/share/icons/hicolor/scalable/apps"

install -m 0755 "${BUILD_DIR}/SwiftNoteS" "${APPDIR}/usr/bin/SwiftNoteS"
cp -a "${ROOT_DIR}/native/assets/fonts/." "${APPDIR}/usr/share/swiftnote/fonts/"
install -m 0644 "${ROOT_DIR}/LICENSE" "${APPDIR}/LICENSE"
install -m 0644 "${ROOT_DIR}/THIRD_PARTY_NOTICES.md" "${APPDIR}/THIRD_PARTY_NOTICES.md"
install -m 0644 "${ROOT_DIR}/scripts/linux/com.swiftnote.SwiftNoteS.desktop" \
    "${APPDIR}/com.swiftnote.SwiftNoteS.desktop"
install -m 0644 "${ROOT_DIR}/scripts/linux/com.swiftnote.SwiftNoteS.desktop" \
    "${APPDIR}/usr/share/applications/com.swiftnote.SwiftNoteS.desktop"
install -m 0644 "${ROOT_DIR}/docs/images/logo.svg" \
    "${APPDIR}/com.swiftnote.SwiftNoteS.svg"
install -m 0644 "${ROOT_DIR}/docs/images/logo.svg" \
    "${APPDIR}/usr/share/icons/hicolor/scalable/apps/com.swiftnote.SwiftNoteS.svg"

cat > "${APPDIR}/AppRun" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
HERE="$(dirname "$(readlink -f "$0")")"
exec "${HERE}/usr/bin/SwiftNoteS" "$@"
EOF
chmod 0755 "${APPDIR}/AppRun"

OUT_APPIMAGE="${OUT_DIR}/SwiftNoteS-v${VER}-x86_64.AppImage"
rm -f "${OUT_APPIMAGE}" "${OUT_APPIMAGE}.sha256"

if command -v appimagetool >/dev/null 2>&1; then
    ARCH=x86_64 appimagetool --no-appstream "${APPDIR}" "${OUT_APPIMAGE}"
    (cd "${OUT_DIR}" && sha256sum "$(basename "${OUT_APPIMAGE}")" > "$(basename "${OUT_APPIMAGE}").sha256")
    echo "[OK] Packaged AppImage: ${OUT_APPIMAGE}"
    cat "${OUT_APPIMAGE}.sha256"
else
    echo "[WARN] appimagetool not found in PATH; verified AppDir staged at ${APPDIR}"
fi
