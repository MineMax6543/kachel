// SPDX-License-Identifier: GPL-3.0-or-later
//! Paths and files.

use std::fs::{self, Permissions};
use std::io::{self, Write};
use std::os::unix::fs::PermissionsExt;
use std::path::{Path, PathBuf};

/// Replaces @p path in one step, so that a crash leaves either the old or the new content.
/// @p mode counts for new files; existing ones keep theirs.
pub fn write_atomically(path: &Path, data: &[u8], mode: u32) -> io::Result<()> {
    let target = fs::canonicalize(path).unwrap_or_else(|_| path.to_owned()); // keeps symbolic links
    let folder = target.parent().unwrap_or(Path::new("."));
    let mut file = tempfile::Builder::new().prefix(".kachel-").permissions(Permissions::from_mode(mode)).tempfile_in(folder)?;
    if let Ok(existing) = fs::metadata(&target) {
        file.as_file().set_permissions(existing.permissions())?;
    }
    file.write_all(data)?;
    file.as_file().sync_all()?;
    file.persist(target)?;
    Ok(())
}

/// Resolves "." and ".." without looking at the disk. The result starts with ".." exactly if
/// @p path leads out of its folder.
pub fn clean(path: &str) -> String {
    let absolute = path.starts_with('/');
    let mut parts: Vec<&str> = Vec::new();
    for part in path.split('/') {
        match part {
            "" | "." => {}
            ".." if parts.last().is_some_and(|last| *last != "..") => {
                parts.pop();
            }
            ".." if absolute => {}
            _ => parts.push(part),
        }
    }
    match (absolute, parts.is_empty()) {
        (true, _) => format!("/{}", parts.join("/")),
        (false, true) if !path.is_empty() => ".".to_owned(),
        _ => parts.join("/"),
    }
}

pub fn text(path: &Path) -> String {
    path.to_string_lossy().into_owned()
}

/// The program that the shell would run for @p name.
pub fn find_program(name: &str) -> Option<PathBuf> {
    let folders = std::env::var_os("PATH")?;
    std::env::split_paths(&folders)
        .map(|folder| folder.join(name))
        .find(|file| fs::metadata(file).is_ok_and(|data| data.is_file() && data.permissions().mode() & 0o111 != 0))
}

pub fn has_suffix(path: &str, suffixes: &[&str]) -> bool {
    suffixes.iter().any(|suffix| strip_suffix(path, suffix).is_some())
}

/// Removes @p suffix, whatever its case.
pub fn strip_suffix<'a>(path: &'a str, suffix: &str) -> Option<&'a str> {
    let (start, end) = path.split_at_checked(path.len().checked_sub(suffix.len())?)?;
    end.eq_ignore_ascii_case(suffix).then_some(start)
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used)]
    use super::*;

    #[test]
    fn cleans_paths() {
        for (path, expected) in [
            ("", ""),
            (".", "."),
            ("a/..", "."),
            ("./b/../c.html", "c.html"),
            ("../a", "../a"),
            ("a/../../b", "../b"),
            ("a//b/", "a/b"),
            ("/../a", "/a"),
            ("/", "/"),
            ("../../x", "../../x"),
        ] {
            assert_eq!(clean(path), expected, "{path}");
        }
    }

    #[test]
    fn suffixes_ignore_case() {
        assert_eq!(strip_suffix("a.sdPlugin", ".SDPLUGIN"), Some("a"));
        assert_eq!(strip_suffix("ä", "xx"), None);
        assert_eq!(strip_suffix("xä", "a"), None);
    }

    #[test]
    fn replaces_files_and_keeps_their_mode() {
        let dir = tempfile::tempdir().unwrap();
        let path = dir.path().join("secret");
        write_atomically(&path, b"one", 0o600).unwrap();
        assert_eq!(fs::metadata(&path).unwrap().permissions().mode() & 0o777, 0o600);
        let link = dir.path().join("link");
        std::os::unix::fs::symlink(&path, &link).unwrap();
        write_atomically(&link, b"two", 0o666).unwrap();
        assert_eq!(fs::read(&path).unwrap(), b"two");
        assert_eq!(fs::metadata(&path).unwrap().permissions().mode() & 0o777, 0o600);
        assert!(fs::symlink_metadata(&link).unwrap().is_symlink());
        assert_eq!(fs::read_dir(dir.path()).unwrap().count(), 2);
    }
}
