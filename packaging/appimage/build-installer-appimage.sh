#!/usr/bin/env bash
set -euo pipefail

# Builds Nest-1.0.0-Installer-<arch>.AppImage:
# An AppImage *installer* (not a sandboxed AppImage runtime bundle) that opens a
# terminal when launched from a GUI, installs missing native dependencies via
# ./install.sh, builds nest natively, and installs it onto the host system.

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd -- "${SCRIPT_DIR}/../.." && pwd)"
ARCH="$(uname -m)"
OUT_DIR="${ROOT_DIR}/dist"
OUT_FILE="${OUT_DIR}/Nest-1.0.0-Installer-${ARCH}.AppImage"

if ! command -v appimagetool >/dev/null 2>&1; then
    echo "Error: 'appimagetool' is not installed in PATH." >&2
    echo "Download it from https://github.com/AppImage/appimagetool/releases and retry." >&2
    exit 1
fi

WORK_DIR="$(mktemp -d)"
APPDIR="${WORK_DIR}/NestInstaller.AppDir"
cleanup() {
    rm -rf "$WORK_DIR"
}
trap cleanup EXIT

mkdir -p "${APPDIR}/payload" "${OUT_DIR}"

echo "==> Packing nest source payload..."
tar -C "$ROOT_DIR" \
    --exclude="./build" \
    --exclude="./build-*" \
    --exclude="./dist" \
    --exclude="./.git" \
    --exclude="*.AppImage" \
    -czf "${APPDIR}/payload/nest-src.tar.gz" .

cp "${ROOT_DIR}/data/icons/dev.nest.FileManager.svg" "${APPDIR}/nest-installer.svg"
if command -v rsvg-convert >/dev/null 2>&1; then
    rsvg-convert -w 256 -h 256 "${ROOT_DIR}/data/icons/dev.nest.FileManager.svg" -o "${APPDIR}/nest-installer.png"
    ln -sf nest-installer.png "${APPDIR}/.DirIcon"
elif command -v magick >/dev/null 2>&1; then
    magick -background none "${ROOT_DIR}/data/icons/dev.nest.FileManager.svg" -resize 256x256 "${APPDIR}/nest-installer.png"
    ln -sf nest-installer.png "${APPDIR}/.DirIcon"
else
    ln -sf nest-installer.svg "${APPDIR}/.DirIcon"
fi

cat > "${APPDIR}/nest-installer.desktop" <<'EOF'
[Desktop Entry]
Name=Install nest
GenericName=nest File Manager Installer
Comment=Install dependencies, build, and install nest natively
Exec=AppRun
Icon=nest-installer
Terminal=true
Type=Application
Categories=System;FileManager;
EOF

cat > "${APPDIR}/AppRun" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail

HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"

SKIP_TERM=0
for arg in "$@"; do
    case "$arg" in
        -h|--help|--uninstall)
            SKIP_TERM=1
            ;;
    esac
done

if [[ $SKIP_TERM -eq 0 ]] && [[ ! -t 0 || ! -t 1 ]] && [[ "${NEST_INSTALLER_IN_TERM:-0}" != "1" ]]; then
    export NEST_INSTALLER_IN_TERM=1
    for term in kitty alacritty foot wezterm konsole gnome-terminal xfce4-terminal mate-terminal lxterminal xterm; do
        if command -v "$term" >/dev/null 2>&1; then
            case "$term" in
                gnome-terminal)
                    exec "$term" -- bash -lc "\"${HERE}/AppRun\" \"\$@\"" _ "$@"
                    ;;
                xfce4-terminal)
                    exec "$term" -x "${HERE}/AppRun" "$@"
                    ;;
                *)
                    exec "$term" -e "${HERE}/AppRun" "$@"
                    ;;
            esac
        fi
    done
fi

TMP_SRC="$(mktemp -d)"
cleanup() {
    rm -rf "$TMP_SRC"
}
trap cleanup EXIT

echo "=================================================="
echo "  nest v1.0.0 Native Installer"
echo "=================================================="
echo ""
echo "==> Extracting nest sources..."
tar -xzf "${HERE}/payload/nest-src.tar.gz" -C "$TMP_SRC"

cd "$TMP_SRC"
chmod +x ./install.sh
./install.sh "$@"

if [[ "${NEST_INSTALLER_IN_TERM:-0}" == "1" ]]; then
    echo ""
    read -r -p "Press Enter to close this installer..." _
fi
EOF
chmod +x "${APPDIR}/AppRun"

echo "==> Building ${OUT_FILE}..."
APPIMAGE_EXTRACT_AND_RUN=1 ARCH="$ARCH" appimagetool --no-appstream "$APPDIR" "$OUT_FILE"
chmod +x "$OUT_FILE"
echo "==> AppImage installer built: ${OUT_FILE}"
