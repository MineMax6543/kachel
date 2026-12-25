#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs a test with a sound server of its own that has one made-up output and one app playing.
# It must never open real sound cards: the "policy" profile has no hardware support, and
# this stops before any change if a card shows up anyway.
set -u
for tool in pipewire pipewire-pulse wireplumber pactl pacat; do
    command -v $tool > /dev/null || { echo "$tool is not installed"; exit 77; }
done
dir=$(mktemp -d)
pids=()
cleanup() {
    kill "${pids[@]}" 2> /dev/null
    wait
    rm -rf "$dir"
}
trap cleanup EXIT
mkdir -m 700 "$dir"/{run,state,config}
export XDG_RUNTIME_DIR=$dir/run PIPEWIRE_RUNTIME_DIR=$dir/run PULSE_RUNTIME_PATH=$dir/run/pulse
export XDG_STATE_HOME=$dir/state XDG_CONFIG_HOME=$dir/config PULSE_SERVER=unix:$dir/run/pulse/native
unset PIPEWIRE_REMOTE PULSE_SINK PULSE_SOURCE

wait_for() {
    for _ in {1..100}; do
        "$@" > /dev/null 2>&1 && return
        sleep 0.05
    done
    echo "Timed out: $*"
    cat "$dir/log"
    exit 1
}
pipewire > "$dir/log" 2>&1 & pids+=($!)
wait_for test -S "$dir/run/pipewire-0"
wireplumber -p policy >> "$dir/log" 2>&1 & pids+=($!)
pipewire-pulse >> "$dir/log" 2>&1 & pids+=($!)
wait_for pactl info
pactl load-module module-null-sink sink_name=speakers > /dev/null
pactl load-module module-null-sink sink_name=microphone media.class=Audio/Source/Virtual > /dev/null
wait_for pactl get-sink-volume speakers
sleep 0.3 # for cards that should not be there
if [ -n "$(pactl list short cards)" ] || pactl list short sinks | grep -qv '	speakers	' || pactl list short sources | grep -q alsa; then
    echo "The sound server of the test has opened real sound cards, stopping"
    pactl list short cards
    exit 1
fi
pactl set-default-sink speakers
pactl set-default-source microphone
pacat --client-name=Music /dev/zero & pids+=($!)
KACHEL_SOUND_SERVER=$dir "$@"
