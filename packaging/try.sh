#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# try.sh <package>: installs it on a system that has nothing else and starts it for a moment.
# Changes the system and needs root, so it is meant for containers.
set -e
case "$1" in
*.deb)
    export DEBIAN_FRONTEND=noninteractive
    apt-get -q update
    apt-get -q -y install "$1" dbus
    ;;
*.rpm)
    if command -v dnf > /dev/null; then
        dnf -q -y install "$1" dbus-daemon
    else
        zypper -q -n --gpg-auto-import-keys refresh
        zypper -q -n --no-gpg-checks install --allow-unsigned-rpm "$1" dbus-1-daemon
    fi
    ;;
*.pkg.tar.*)
    pacman -Syu --noconfirm --needed dbus
    pacman -U --noconfirm "$1"
    ;;
esac
export QT_QPA_PLATFORM=offscreen QT_FORCE_STDERR_LOGGING=1 LANG=C.UTF-8 XDG_RUNTIME_DIR=/tmp/runtime
mkdir -p -m 700 "$XDG_RUNTIME_DIR"
kachel --version
result=0
timeout 20 dbus-run-session -- kachel --virtual-deck > /tmp/kachel.log 2>&1 || result=$?
cat /tmp/kachel.log
# 124: it was still running when the time was up. Without its window it runs on, too.
if [ $result != 124 ] || grep -qE "failed to load component|is not installed" /tmp/kachel.log; then
    echo "It does not run ($result)." >&2
    exit 1
fi
echo "It runs."
