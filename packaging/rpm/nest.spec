Name:           nest
Version:        1.0.0
Release:        1%{?dist}
Summary:        Fast, Material 3 Expressive file manager for Linux

License:        GPL-3.0-or-later
URL:            https://github.com/yunscryy/nest
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.24
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  pkgconf-pkg-config
%if 0%{?suse_version}
BuildRequires:  qt6-base-devel
BuildRequires:  qt6-declarative-devel
BuildRequires:  qt6-shadertools-devel
BuildRequires:  qt6-svg-devel
BuildRequires:  qt6-multimedia-devel
BuildRequires:  taglib-devel
BuildRequires:  libarchive-devel
BuildRequires:  md4c-devel
Requires:       qt6-wayland
%else
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
BuildRequires:  qt6-qtshadertools-devel
BuildRequires:  qt6-qtsvg-devel
BuildRequires:  qt6-qtmultimedia-devel
BuildRequires:  taglib-devel
BuildRequires:  libarchive-devel
BuildRequires:  md4c-devel
Requires:       qt6-qtwayland
%endif

Requires:       hicolor-icon-theme
Recommends:     ffmpegthumbnailer
Recommends:     poppler-utils

%description
nest is a standalone C++20 and Qt 6 / QML file manager with Material Design 3
Expressive styling, built-in media and text viewers, archive browsing,
plugin support, and FreeDesktop FileManager1 / XDG Desktop Portal integration.

%prep
%autosetup

%build
%cmake -G Ninja -DCMAKE_BUILD_TYPE=Release
%cmake_build

%install
%cmake_install

%files
%license LICENSE
%{_bindir}/nest
%{_datadir}/applications/dev.nest.FileManager.desktop
%{_datadir}/icons/hicolor/scalable/apps/dev.nest.FileManager.svg
%{_datadir}/icons/Nest/
%{_datadir}/nest/fonts/
%{_datadir}/xdg-desktop-portal/portals/nest.portal
%{_datadir}/dbus-1/services/org.freedesktop.impl.portal.desktop.nest.service
%{_datadir}/dbus-1/services/org.freedesktop.FileManager1.service
%{_datadir}/licenses/nest/

%changelog
* Mon Dec 07 2026 yunscryy <yunscryy@users.noreply.github.com> - 1.0.0-1
- Release 1.0.0.
