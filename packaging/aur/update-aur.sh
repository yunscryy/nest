#!/usr/bin/env bash
set -euo pipefail

# Refreshes sha256sums and .SRCINFO in packaging/aur/ from the published GitHub release tag.
# Usage: ./update-aur.sh <github-owner> [version]

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

if [[ $# -ge 1 && -n "$1" ]]; then
    OWNER="$1"
    sed -i "s|^url=.*|url=\"https://github.com/${OWNER}/nest\"|" PKGBUILD
fi

if [[ $# -ge 2 && -n "$2" ]]; then
    sed -i "s|^pkgver=.*|pkgver=${2}|" PKGBUILD
fi

URL="$(grep '^url=' PKGBUILD | head -n1 | cut -d'"' -f2)"
PKGVER="$(grep '^pkgver=' PKGBUILD | head -n1 | cut -d'=' -f2)"
TAR_URL="${URL}/archive/refs/tags/v${PKGVER}.tar.gz"

echo "==> Fetching ${TAR_URL}..."
TMP_TAR="$(mktemp)"
trap 'rm -f "$TMP_TAR"' EXIT
curl -fsSL "$TAR_URL" -o "$TMP_TAR"
SUM="$(sha256sum "$TMP_TAR" | awk '{print $1}')"

sed -i "s|^sha256sums=.*|sha256sums=('${SUM}')|" PKGBUILD
makepkg --printsrcinfo > .SRCINFO

echo "==> Updated PKGBUILD (sha256=${SUM}) and .SRCINFO for v${PKGVER}."
