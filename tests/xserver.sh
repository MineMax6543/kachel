#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# xserver.sh <command>: runs it on an X server without a screen, with a window manager. Never on that of the user.
command -v Xvfb > /dev/null && command -v openbox > /dev/null || { echo "Xvfb or openbox is missing"; exit 77; }
folder=$(mktemp -d)
trap 'kill $manager $server 2> /dev/null; rm -r "$folder"' EXIT
mkfifo "$folder/display"
Xvfb -displayfd 3 -screen 0 1280x800x24 -nolisten tcp 3> "$folder/display" 2> /dev/null &
server=$!
read -r number < "$folder/display" || exit 1
unset WAYLAND_DISPLAY WAYLAND_SOCKET
export DISPLAY=":$number" XDG_SESSION_TYPE=x11 QT_QPA_PLATFORM=xcb
openbox > /dev/null 2>&1 &
manager=$!
"$@"
