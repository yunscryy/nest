# Packaging Guide for `nest`

## 1. Universal Native Script (`install.sh`)
Automatically detects your Linux package manager (`pacman`, `dnf`, `apt-get`, `zypper`, `xbps-install`), installs missing build and runtime dependencies, compiles `nest`, runs unit tests if present, and installs natively:

```bash
./install.sh            # User install (~/.local/bin/nest)
./install.sh --system   # System-wide install (/usr/local/bin/nest)
./install.sh --no-deps  # Skip automatic dependency installation
./install.sh --uninstall
```

## 2. Arch Linux / AUR (`packaging/aur/PKGBUILD`)
After tagging a GitHub release (and updating `url`, `source`, and `sha256sums` in `packaging/aur/PKGBUILD`):

```bash
cd packaging/aur
makepkg -si
```

## 3. Debian / Ubuntu (`.deb`)
Requires `dpkg-dev` and `debhelper` (`sudo apt install dpkg-dev debhelper`):

```bash
./packaging/debian/build-deb.sh
sudo apt install ./dist/nest_1.0.0-1_*.deb
```

## 4. Fedora / openSUSE (`.rpm`)
Use the RPM spec in `packaging/rpm/nest.spec`:

```bash
rpmbuild -ba packaging/rpm/nest.spec
```

## 5. AppImage Installer (`packaging/appimage/`)
Creates an executable **Installer AppImage** (`Nest-1.0.0-Installer-<arch>.AppImage`). Unlike sandboxed AppImages, running this file opens a terminal if needed, installs native system dependencies via `install.sh`, and installs `nest` directly on the host system (requires `appimagetool` in `PATH`):

```bash
./packaging/appimage/build-installer-appimage.sh
```
