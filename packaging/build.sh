#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds the package for the Debian, Ubuntu, Fedora or openSUSE this runs on:
#     packaging/build.sh [folder for the build]
set -e
source=$(cd "$(dirname "$0")/.." && pwd)
build=${1:-$source/build-package}
# Keeps the folders of whoever builds this out of the program.
export CXXFLAGS="$CXXFLAGS -ffile-prefix-map=$source=/kachel"
export RUSTFLAGS="$RUSTFLAGS --remap-path-prefix=$source=/kachel --remap-path-prefix=${CARGO_HOME:-$HOME/.cargo}=/cargo"
cmake -S "$source" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
    -DKACHEL_SPIKES=OFF -DBUILD_TESTING=OFF -DKACHEL_PACKAGES=ON -Wno-dev
cmake --build "$build"
(cd "$build" && cpack)
