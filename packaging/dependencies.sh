#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Installs what build.sh and bundle.py need on the Debian, Ubuntu, Fedora or openSUSE this runs on.
# Run it as root.
set -e
. /etc/os-release
case "$ID" in
debian | ubuntu)
    export DEBIAN_FRONTEND=noninteractive
    apt-get -q update
    # Debian has a newer Rust beside the usual one, and some releases have the Wayland tools apart.
    has() { apt-cache policy "$1" | grep -q "Candidate: [0-9]"; }
    more=
    if has cargo-web; then more="cargo-web rustc-web"; else more="cargo rustc"; fi
    if has qt6-wayland-dev-tools; then more="$more qt6-wayland-dev-tools"; fi
    if [ "$ID" = debian ]; then # what bundle.py packs or uses
        more="$more patchelf xz-utils ksystemstats breeze-icon-theme kde-style-breeze qt6-svg-plugins qt6-image-formats-plugins qt6-wayland
            qml6-module-org-kde-desktop qml6-module-org-kde-iconthemes qml6-module-org-kde-kirigami
            qml6-module-org-kde-kirigamiaddons-formcard qml6-module-org-kde-kquickcontrols qml6-module-qtcore qml6-module-qtquick
            qml6-module-qtquick-controls qml6-module-qtquick-dialogs qml6-module-qtquick-layouts qml6-module-qtquick-window
            qml6-module-qtwebengine"
    fi
    # shellcheck disable=SC2086
    apt-get -q -y --no-install-recommends install build-essential ca-certificates cmake dpkg-dev extra-cmake-modules file ninja-build \
        pkg-config python3 kirigami-addons-dev libarchive-dev libkf6colorscheme-dev libkf6config-dev libkf6configwidgets-dev \
        libkf6coreaddons-dev libkf6crash-dev libkf6dbusaddons-dev libkf6i18n-dev libkf6iconthemes-dev libkf6kio-dev \
        libkf6pulseaudioqt-dev libkf6service-dev libkf6statusnotifieritem-dev libkf6windowsystem-dev libkirigami-dev \
        libksysguard-dev liblayershellqtinterface-dev librsvg2-dev libudev-dev libwayland-dev libxcb-screensaver0-dev \
        libxcb-xtest0-dev libxcb1-dev libxkbcommon-dev libxkbcommon-x11-dev qt6-base-private-dev qt6-declarative-dev \
        qt6-multimedia-dev qt6-wayland-dev qt6-webengine-dev qt6-websockets-dev wayland-protocols $more
    ;;
fedora | opensuse*)
    frameworks=
    for name in ColorScheme Config ConfigWidgets CoreAddons Crash DBusAddons I18n IconThemes KIO KirigamiAddons PulseAudioQt \
        Service StatusNotifierItem WindowSystem; do
        frameworks="$frameworks cmake(KF6$name)"
    done
    for name in DBus Multimedia Network Quick QuickControls2 Test WaylandClient WebEngineQuick WebSockets Widgets; do
        frameworks="$frameworks cmake(Qt6$name)"
    done
    for name in libarchive librsvg-2.0 libudev wayland-client wayland-protocols xcb-screensaver xcb-xtest xkbcommon xkbcommon-x11; do
        frameworks="$frameworks pkgconfig($name)"
    done
    # shellcheck disable=SC2086
    if [ "$ID" = fedora ]; then
        dnf -q -y --setopt=install_weak_deps=False install cargo cmake extra-cmake-modules file gcc-c++ kf6-kirigami ninja-build \
            python3 qt6-qtbase-private-devel rpm-build 'cmake(KSysGuard)' 'cmake(LayerShellQt)' $frameworks
    else
        zypper -q -n --gpg-auto-import-keys refresh
        zypper -q -n install --no-recommends cargo cmake file gcc-c++ kf6-extra-cmake-modules ninja python3 rpm-build \
            'cmake(KSysGuard)' 'cmake(LayerShellQt)' $frameworks
    fi
    ;;
*)
    echo "This is for Debian, Ubuntu, Fedora and openSUSE." >&2
    exit 1
    ;;
esac
