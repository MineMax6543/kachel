#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# start.sh <name> <program>: starts the app with a simulated deck and tells how that went.
mkdir -p result
echo "Starting $2"
export QT_FORCE_STDERR_LOGGING=1
"$2" --virtual-deck > "result/$1.txt" 2>&1 &
sleep 30
if [ "$RUNNER_OS" = Windows ]; then
  powershell -NoProfile -File src/packaging/craft/screenshot.ps1 "$(cygpath -w "$PWD/result/$1.png")"
else
  screencapture -x "result/$1.png"
fi
result=0
kill -0 $! || { echo "::error title=$1::It has ended."; result=1; }
# Without its window it goes on running in the tray.
if grep -q "failed to load component" "result/$1.txt"; then echo "::error title=$1::Its window does not load."; result=1; fi
[ $result = 0 ] && echo "::notice title=$1::It runs."
python src/.github/report.py notice "Output of $1" "result/$1.txt" 60
kill $!
sleep 2
exit $result
