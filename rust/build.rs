// SPDX-License-Identifier: GPL-3.0-or-later
fn main() {
    println!("cargo:rerun-if-changed=src/bridge.rs");
    cxx_build::bridge("src/bridge.rs").std("c++20").flag_if_supported("-Wno-maybe-uninitialized").compile("kachel-bridge");
}
