// SPDX-License-Identifier: GPL-3.0-or-later
//! The core of Kachel: decks, profiles and plugins, without anything that needs a desktop.
//!
//! The app around it is written in C++ with Qt. It calls into this library, never the other way
//! round; `bridge` describes everything the two sides exchange.

#![allow(clippy::result_large_err)] // errors are rare here, and passed on only once or twice

mod apps;
mod archive;
mod bridge;
mod bundle;
mod color;
mod controller;
mod deck;
mod deckapp;
mod device;
mod elgato;
mod elgato_export;
mod files;
mod host;
mod iconpack;
mod installer;
mod json;
mod keys;
mod log;
mod manifest;
mod messages;
mod model;
mod process;
mod server;
mod store;
#[cfg(feature = "svg")]
mod svg;
mod system;

use std::io::Write;

use bridge::ffi;

/// Reports something that went wrong, but does not keep the app from working.
fn warn(text: &str) {
    // Unlike eprintln, this does not panic when the terminal is gone.
    let _ = writeln!(std::io::stderr(), "kachel: {text}");
}
