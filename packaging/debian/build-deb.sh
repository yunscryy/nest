#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd -- "${SCRIPT_DIR}/../.." && pwd)"
STAGE_DIR="$(mktemp -d)"

cleanup() {
    rm -rf "$STAGE_DIR"
}
trap cleanup EXIT

mkdir -p "${STAGE_DIR}/src/debian"
tar -C "$ROOT_DIR" \
    --exclude="./build" \
    --exclude="./build-*" \
    --exclude="./.git" \
    --exclude="*.AppImage" \
    --exclude="*.deb" \
    -cf - . | tar -C "${STAGE_DIR}/src" -xf -

cp "${SCRIPT_DIR}/control" "${STAGE_DIR}/src/debian/control"
cp "${SCRIPT_DIR}/rules" "${STAGE_DIR}/src/debian/rules"
cp "${SCRIPT_DIR}/changelog" "${STAGE_DIR}/src/debian/changelog"
cp "${SCRIPT_DIR}/copyright" "${STAGE_DIR}/src/debian/copyright"
chmod +x "${STAGE_DIR}/src/debian/rules"

echo "==> Building Debian package (.deb)..."
(
    cd "${STAGE_DIR}/src"
    dpkg-buildpackage -us -uc -b
)

mkdir -p "${ROOT_DIR}/dist"
cp "${STAGE_DIR}"/*.deb "${ROOT_DIR}/dist/"
echo "==> .deb package(s) written to ${ROOT_DIR}/dist/"
