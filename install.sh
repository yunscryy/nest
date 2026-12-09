#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PREFIX="${HOME}/.local"
BUILD_DIR="${SCRIPT_DIR}/build"
BUILD_TYPE="Release"
RUN_TESTS=1
INSTALL_DEPS=1
ASSUME_YES=0
ACTION="install"

usage() {
    cat <<'EOF'
nest v1.0.0 installer

Usage:
  ./install.sh [options]

Options:
  --prefix DIR     Install prefix (default: ~/.local)
  --system         Install system-wide into /usr/local (may prompt for sudo)
  --build-dir DIR  CMake build directory (default: ./build)
  --skip-tests     Skip ctest verification after build
  --no-deps        Do not automatically install missing system dependencies
  -y, --yes        Skip confirmation prompt when installing dependencies
  --uninstall      Remove installed nest files from PREFIX
  -h, --help       Show this help message
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --prefix)
            [[ $# -ge 2 ]] || { echo "Error: --prefix requires a directory argument" >&2; exit 2; }
            PREFIX="$2"
            shift 2
            ;;
        --system)
            PREFIX="/usr/local"
            shift
            ;;
        --build-dir)
            [[ $# -ge 2 ]] || { echo "Error: --build-dir requires a directory argument" >&2; exit 2; }
            BUILD_DIR="$2"
            shift 2
            ;;
        --skip-tests)
            RUN_TESTS=0
            shift
            ;;
        --no-deps)
            INSTALL_DEPS=0
            shift
            ;;
        -y|--yes)
            ASSUME_YES=1
            shift
            ;;
        --uninstall)
            ACTION="uninstall"
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

run_install_cmd() {
    if [[ -w "$(dirname -- "$PREFIX")" && (! -e "$PREFIX" || -w "$PREFIX") ]]; then
        "$@"
    elif [[ $EUID -eq 0 ]]; then
        "$@"
    else
        echo "==> Elevated permissions required to write to ${PREFIX}; invoking sudo..."
        sudo "$@"
    fi
}

run_root_cmd() {
    if [[ $EUID -eq 0 ]]; then
        "$@"
    elif command -v sudo >/dev/null 2>&1; then
        sudo "$@"
    elif command -v doas >/dev/null 2>&1; then
        doas "$@"
    else
        echo "Error: root privileges required to install packages (install sudo or run as root)." >&2
        return 1
    fi
}

refresh_desktop_caches() {
    local appdir="${PREFIX}/share/applications"
    local icondir="${PREFIX}/share/icons/hicolor"
    if command -v update-desktop-database >/dev/null 2>&1 && [[ -d "$appdir" ]]; then
        update-desktop-database "$appdir" >/dev/null 2>&1 || true
    fi
    if command -v gtk-update-icon-cache >/dev/null 2>&1 && [[ -d "$icondir" ]]; then
        gtk-update-icon-cache -f -t "$icondir" >/dev/null 2>&1 || true
    fi
}

stop_running_gui() {
    if ! command -v pgrep >/dev/null 2>&1; then
        return 0
    fi
    # Stop interactive GUI nest instances without disturbing background D-Bus/portal daemons.
    local pids=()
    while IFS= read -r pid; do
        [[ -n "$pid" ]] || continue
        local cmd
        cmd="$(tr '\0' ' ' < "/proc/${pid}/cmdline" 2>/dev/null || true)"
        if [[ "$cmd" == *"--portal"* || "$cmd" == *"--filemanager1"* ]]; then
            continue
        fi
        pids+=("$pid")
    done < <(pgrep -x nest 2>/dev/null || true)

    if [[ ${#pids[@]} -gt 0 ]]; then
        echo "==> Stopping running nest GUI instance(s): ${pids[*]}"
        kill "${pids[@]}" 2>/dev/null || true
        for _ in 1 2 3 4 5; do
            sleep 0.2
            local alive=0
            for pid in "${pids[@]}"; do
                if kill -0 "$pid" 2>/dev/null; then
                    alive=1
                    break
                fi
            done
            [[ $alive -eq 0 ]] && break
        done
    fi
}

missing_required_deps() {
    local -a missing=()
    for cmd in cmake ninja g++ pkg-config; do
        command -v "$cmd" >/dev/null 2>&1 || missing+=("$cmd")
    done
    if ! command -v pkg-config >/dev/null 2>&1 || \
       ! pkg-config --exists Qt6Core Qt6Gui Qt6Qml Qt6Quick Qt6QuickControls2 Qt6Multimedia Qt6Svg 2>/dev/null; then
        missing+=("Qt6(Core/Gui/Qml/Quick/QuickControls2/Multimedia/Svg)")
    fi
    if [[ ${#missing[@]} -gt 0 ]]; then
        printf '%s\n' "${missing[*]}"
        return 1
    fi
    return 0
}

missing_optional_deps() {
    local -a opt=()
    if command -v pkg-config >/dev/null 2>&1; then
        pkg-config --exists taglib 2>/dev/null || opt+=("taglib")
        pkg-config --exists libarchive 2>/dev/null || opt+=("libarchive")
    fi
    command -v ffmpegthumbnailer >/dev/null 2>&1 || opt+=("ffmpegthumbnailer")
    command -v pdftoppm >/dev/null 2>&1 || opt+=("poppler")
    if [[ ${#opt[@]} -gt 0 ]]; then
        printf '%s\n' "${opt[*]}"
        return 1
    fi
    return 0
}

install_system_dependencies() {
    echo "==> Detecting package manager to install missing dependencies..."
    if command -v pacman >/dev/null 2>&1; then
        local -a flags=(--needed)
        [[ $ASSUME_YES -eq 1 ]] && flags+=(--noconfirm)
        run_root_cmd pacman -S "${flags[@]}" \
            cmake ninja gcc pkgconf \
            qt6-base qt6-declarative qt6-shadertools qt6-svg \
            qt6-multimedia qt6-multimedia-ffmpeg qt6-wayland \
            taglib libarchive md4c ffmpegthumbnailer ffmpeg poppler
    elif command -v dnf >/dev/null 2>&1; then
        local -a flags=()
        [[ $ASSUME_YES -eq 1 ]] && flags+=(-y)
        run_root_cmd dnf install "${flags[@]}" \
            cmake ninja-build gcc-c++ pkgconf-pkg-config \
            qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtshadertools-devel \
            qt6-qtsvg-devel qt6-qtmultimedia-devel qt6-qtwayland \
            taglib-devel libarchive-devel md4c-devel \
            ffmpegthumbnailer poppler-utils
    elif command -v apt-get >/dev/null 2>&1; then
        local -a flags=()
        [[ $ASSUME_YES -eq 1 ]] && flags+=(-y)
        run_root_cmd apt-get update
        run_root_cmd apt-get install "${flags[@]}" \
            cmake ninja-build g++ pkg-config \
            qt6-base-dev qt6-declarative-dev qt6-shadertools-dev \
            qt6-svg-dev qt6-multimedia-dev qt6-wayland \
            qml6-module-qtquick qml6-module-qtquick-controls \
            qml6-module-qtquick-layouts qml6-module-qtquick-shapes \
            qml6-module-qtquick-effects qml6-module-qtmultimedia \
            libtag-dev libarchive-dev libmd4c-dev libxcb1-dev \
            ffmpegthumbnailer ffmpeg poppler-utils
    elif command -v zypper >/dev/null 2>&1; then
        local -a flags=()
        [[ $ASSUME_YES -eq 1 ]] && flags+=(-y)
        run_root_cmd zypper install "${flags[@]}" \
            cmake ninja gcc-c++ pkgconf-pkg-config \
            qt6-base-devel qt6-declarative-devel qt6-shadertools-devel \
            qt6-svg-devel qt6-multimedia-devel qt6-wayland \
            taglib-devel libarchive-devel md4c-devel \
            ffmpegthumbnailer poppler-tools
    elif command -v xbps-install >/dev/null 2>&1; then
        local -a flags=(-Sy)
        [[ $ASSUME_YES -eq 1 ]] || flags=(-S)
        run_root_cmd xbps-install "${flags[@]}" \
            cmake ninja gcc pkg-config \
            qt6-base-devel qt6-declarative-devel qt6-shadertools-devel \
            qt6-svg-devel qt6-multimedia-devel qt6-wayland \
            taglib-devel libarchive-devel md4c-devel \
            ffmpegthumbnailer poppler-utils
    else
        echo "Unsupported distribution: could not find pacman, dnf, apt-get, zypper, or xbps-install." >&2
        return 1
    fi
}

print_manual_dep_hint() {
    cat >&2 <<'EOF'

Install dependencies manually for your distribution:
  Arch / CachyOS:
    sudo pacman -S --needed cmake ninja gcc pkgconf qt6-base qt6-declarative qt6-shadertools qt6-svg qt6-multimedia qt6-multimedia-ffmpeg qt6-wayland taglib libarchive md4c ffmpegthumbnailer ffmpeg poppler
  Fedora:
    sudo dnf install cmake ninja-build gcc-c++ pkgconf-pkg-config qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtshadertools-devel qt6-qtsvg-devel qt6-qtmultimedia-devel qt6-qtwayland taglib-devel libarchive-devel md4c-devel ffmpegthumbnailer poppler-utils
  Ubuntu / Debian:
    sudo apt install cmake ninja-build g++ pkg-config qt6-base-dev qt6-declarative-dev qt6-shadertools-dev qt6-svg-dev qt6-multimedia-dev qt6-wayland qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts qml6-module-qtquick-shapes qml6-module-qtquick-effects qml6-module-qtmultimedia libtag-dev libarchive-dev libmd4c-dev libxcb1-dev ffmpegthumbnailer ffmpeg poppler-utils
  openSUSE:
    sudo zypper install cmake ninja gcc-c++ pkgconf-pkg-config qt6-base-devel qt6-declarative-devel qt6-shadertools-devel qt6-svg-devel qt6-multimedia-devel qt6-wayland taglib-devel libarchive-devel md4c-devel ffmpegthumbnailer poppler-tools
EOF
}

check_dependencies() {
    local req_missing="" opt_missing=""
    req_missing="$(missing_required_deps || true)"
    opt_missing="$(missing_optional_deps || true)"

    if [[ -n "$req_missing" || -n "$opt_missing" ]]; then
        echo "==> Missing dependencies detected:"
        [[ -n "$req_missing" ]] && echo "    Required: ${req_missing}"
        [[ -n "$opt_missing" ]] && echo "    Runtime/Optional: ${opt_missing}"

        if [[ $INSTALL_DEPS -eq 1 ]]; then
            local proceed=1
            if [[ $ASSUME_YES -eq 0 && -t 0 ]]; then
                read -r -p "==> Install missing dependencies using your system package manager? [Y/n] " reply
                case "${reply:-Y}" in
                    [Nn]*) proceed=0 ;;
                esac
            fi
            if [[ $proceed -eq 1 ]]; then
                install_system_dependencies || true
                req_missing="$(missing_required_deps || true)"
            fi
        fi
    fi

    if [[ -n "$req_missing" ]]; then
        echo "Missing required build/runtime dependencies: ${req_missing}" >&2
        print_manual_dep_hint
        exit 1
    fi
}

if [[ "$ACTION" == "uninstall" ]]; then
    echo "==> Uninstalling nest from ${PREFIX}..."
    if [[ -f "${BUILD_DIR}/install_manifest.txt" ]]; then
        while IFS= read -r file; do
            [[ -n "$file" ]] || continue
            if [[ -e "$file" || -L "$file" ]]; then
                run_install_cmd rm -f "$file"
            fi
        done < "${BUILD_DIR}/install_manifest.txt"
    else
        for rel in \
            "bin/nest" \
            "share/applications/dev.nest.FileManager.desktop" \
            "share/icons/hicolor/scalable/apps/dev.nest.FileManager.svg" \
            "share/nest/fonts/MaterialSymbolsRounded.ttf" \
            "share/nest/fonts/MaterialSymbolsRoundedFilled.ttf" \
            "share/xdg-desktop-portal/portals/nest.portal" \
            "share/dbus-1/services/org.freedesktop.impl.portal.desktop.nest.service" \
            "share/dbus-1/services/org.freedesktop.FileManager1.service"; do
            if [[ -e "${PREFIX}/${rel}" || -L "${PREFIX}/${rel}" ]]; then
                run_install_cmd rm -f "${PREFIX}/${rel}"
            fi
        done
        for reldir in "share/icons/Nest" "share/nest" "share/licenses/nest"; do
            if [[ -d "${PREFIX}/${reldir}" ]]; then
                run_install_cmd rm -rf "${PREFIX}/${reldir}"
            fi
        done
    fi
    refresh_desktop_caches
    echo "==> Uninstall complete."
    exit 0
fi

check_dependencies

JOBS="$(nproc 2>/dev/null || echo 4)"
echo "==> Configuring nest (${BUILD_TYPE}) into ${BUILD_DIR}..."
cmake -S "$SCRIPT_DIR" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE="$BUILD_TYPE"

echo "==> Building nest (-j${JOBS})..."
cmake --build "$BUILD_DIR" -j"$JOBS"

if [[ $RUN_TESTS -eq 1 && -x "${BUILD_DIR}/nest_tests" ]]; then
    echo "==> Running unit tests..."
    QT_QPA_PLATFORM=offscreen ctest --test-dir "$BUILD_DIR" --output-on-failure
fi

stop_running_gui

echo "==> Installing nest to ${PREFIX}..."
run_install_cmd cmake --install "$BUILD_DIR" --prefix "$PREFIX"

desktop_file="${PREFIX%/}/share/applications/dev.nest.FileManager.desktop"
if [[ -f "$desktop_file" ]]; then
    run_install_cmd sed -i "s|^Exec=nest |Exec=${PREFIX%/}/bin/nest |" "$desktop_file"
fi

refresh_desktop_caches

echo ""
echo "nest v1.0.0 installed successfully to ${PREFIX}/bin/nest"
if [[ ":${PATH}:" != *":${PREFIX}/bin:"* ]]; then
    echo "Note: add ${PREFIX}/bin to your PATH to launch 'nest' directly from any shell."
fi
