# nest

A fast, native Linux file manager written in **C++20** and **Qt 6 / QML** with a **Material Design 3 Expressive** interface. Designed to run cleanly across any Wayland compositor or X11 desktop environment without pulling in heavy desktop-specific frameworks.

![nest file manager](docs/assets/explorer.png)

## Highlights

- **Material Design 3 Expressive**: Adaptive Dark and Light themes, live wallpaper palette extraction (including native Caelestia scheme support), frosted glass transparency, and organic SDF blob framing.
- **Built-in Viewers**: Integrated previews for images, videos, audio tracks (with a live radial visualizer and mini dock player), and text / Markdown files — available inside tabs or standalone windows.
- **Responsive File Engine**: Multi-threaded directory scanning, real-time `inotify` updates, tabs, Grid & List views, recursive search, FreeDesktop Trash, and conflict resolution dialogs.
- **Archive Handling**: Browse, create, and extract `.zip`, `.tar.zst`, `.7z`, `.rar`, and other `libarchive` formats directly in the explorer.
- **Custom MD3 Icon Theme**: Bundled `Nest` icon pack with automatic accent-tinted folders inside the app or optional system-wide installation.
- **Desktop Integration**: Full `xdg-desktop-portal` (`FileChooser`) and `org.freedesktop.FileManager1` D-Bus support.
- **Plugin System**: Extensible QML and native C++ plugin API (`apiVersion: 1`) — see the [Plugin Development Guide](plugins/PLUGIN_DEVELOPMENT.md).

![nest built-in viewers](docs/assets/viewers.png)

## Installation

`install.sh` automatically detects your package manager (`pacman`, `dnf`, `apt-get`, `zypper`, `xbps-install`), installs missing build and runtime dependencies, compiles `nest`, and installs it natively.

### Install (User, `~/.local` — Recommended)

```bash
git clone https://github.com/yunscryy/nest.git
cd nest
./install.sh
```

### Install System-Wide (`/usr/local`)

```bash
git clone https://github.com/yunscryy/nest.git
cd nest
./install.sh --system
```

### Updating

`install.sh` handles both initial installation and updating to a newer version (it rebuilds and replaces the installed files cleanly without removing your settings).

```bash
cd nest
git pull
./install.sh            # User install (~/.local)
# or:
./install.sh --system   # System-wide install (/usr/local)
```

### Uninstall (User Install)

```bash
cd nest
./install.sh --uninstall
```

### Uninstall (System-Wide Install)

```bash
cd nest
./install.sh --system --uninstall
```

### Manual CMake Build

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
sudo cmake --install build
```

---

## License & Third-Party Credits

`nest` is free software licensed under the **GNU General Public License v3.0 (GPL-3.0)** — see [LICENSE](LICENSE).

- **[Caelestia Shell](https://github.com/caelestia-dots/shell)** (`GPL-3.0`): Material 3 Expressive QML UI components (`qml/components/`), motion/token architecture (`src/theme/`), and SDF organic blob window styling & shaders (`src/blobs/`). All derived and modified components in `nest` are distributed under `GPL-3.0`.
- **[Google Material Symbols Rounded](https://fonts.google.com/icons)** (`Apache-2.0`): Bundled icon fonts in `data/fonts/`.
- **KittyTuneFlex** (based on [Google Sans Flex](https://fonts.google.com/specimen/Google+Sans+Flex), `SIL OFL-1.1`): Bundled variable UI typeface with Latin & Cyrillic support in `data/fonts/`.
- **M3Shapes** (`Apache-2.0`): Material 3 rounded polygon morphing ported to C++20 / Qt 6 in `src/ui/m3shapes/`.
- **System Libraries**: Qt 6 (`LGPL-3.0` / `GPL-3.0`), KF6WindowSystem (`LGPL-2.1+`), libarchive (`BSD-2-Clause`), TagLib (`LGPL-2.1` / `MPL-1.1`), md4c (`MIT`), `ffmpegthumbnailer` / FFmpeg (`GPL-2.0+` / `LGPL-2.1+`), and Poppler (`GPL-2.0+`).
