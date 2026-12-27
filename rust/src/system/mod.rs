// SPDX-License-Identifier: GPL-3.0-or-later
//! What is different on Linux, Windows and macOS.

/// A signal from one thread to another that waits for file descriptors, or to the main loop of Qt.
#[cfg(target_os = "linux")]
#[path = "wake_linux.rs"]
pub mod wake;
#[cfg(not(target_os = "linux"))]
#[path = "wake_socket.rs"]
pub mod wake;

/// The connection to one deck.
#[cfg(target_os = "linux")]
#[path = "line_hidraw.rs"]
pub mod line;
#[cfg(not(target_os = "linux"))]
#[path = "line_hidapi.rs"]
pub mod line;

/// Ends the programs of plugins, and makes sure that they do not outlive the app.
#[cfg(target_os = "linux")]
#[path = "child_linux.rs"]
pub mod child;
#[cfg(target_os = "macos")]
#[path = "child_macos.rs"]
pub mod child;
#[cfg(windows)]
#[path = "child_windows.rs"]
pub mod child;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum System {
    Linux,
    Windows,
    Mac,
}

pub const CURRENT: System = if cfg!(windows) {
    System::Windows
} else if cfg!(target_os = "macos") {
    System::Mac
} else {
    System::Linux
};

impl System {
    /// As plugins know it. Elgato's app only runs on two of them.
    pub fn name(self) -> &'static str {
        match self {
            Self::Linux => "linux",
            Self::Windows => "windows",
            Self::Mac => "mac",
        }
    }

    /// Whether a file with this @p beginning is a program or library for this system.
    pub fn runs(self, beginning: &[u8]) -> bool {
        match self {
            Self::Linux => beginning.starts_with(b"\x7fELF"),
            Self::Windows => beginning.starts_with(b"MZ"),
            // For one processor, or for several in one file.
            Self::Mac => [[0xcf, 0xfa, 0xed, 0xfe], [0xca, 0xfe, 0xba, 0xbe]].iter().any(|magic| beginning.starts_with(magic)),
        }
    }

    /// Whether a file can have this name. Windows reads more into some than others do.
    pub fn allows(self, name: &str) -> bool {
        if self != Self::Windows {
            return true;
        }
        let stem = name.split('.').next().unwrap_or_default().trim_end().to_ascii_uppercase();
        let device = matches!(stem.as_str(), "CON" | "PRN" | "AUX" | "NUL")
            || stem.strip_prefix("COM").or_else(|| stem.strip_prefix("LPT")).is_some_and(|number| number.len() == 1 && number.bytes().all(|c| c.is_ascii_digit()));
        !device && !name.ends_with(['.', ' ']) && !name.contains(['<', '>', ':', '"', '|', '?', '*', '\\']) && !name.chars().any(char::is_control)
    }
}

/// The version of the system, for plugins.
pub fn version() -> String {
    #[cfg(target_os = "linux")]
    return rustix::system::uname().release().to_string_lossy().into_owned();
    #[cfg(not(target_os = "linux"))]
    return sysinfo::System::os_version().unwrap_or_default();
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn names_on_windows() {
        for name in ["a.js", "with space.txt", ".hidden", "console.js", "COM10", "ä.png"] {
            assert!(System::Windows.allows(name), "{name}");
        }
        for name in ["C:", "a:b", "nul", "NUL.txt", "com1.js", "a.", "a ", "a?", "a\\b", "a\nb"] {
            assert!(!System::Windows.allows(name), "{name}");
            assert!(System::Linux.allows(name));
        }
    }
}
