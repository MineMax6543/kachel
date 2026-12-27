// SPDX-License-Identifier: GPL-3.0-or-later
//! Paths and files.

use std::fs::{self, File};
use std::io::{self, Write};
use std::path::{Path, PathBuf};

/// Sets the rights to a file. Windows takes them from the folder.
pub fn set_mode(file: &File, mode: u32) -> io::Result<()> {
    #[cfg(unix)]
    file.set_permissions(std::os::unix::fs::PermissionsExt::from_mode(mode))?;
    #[cfg(windows)]
    let _ = (file, mode);
    Ok(())
}

/// Lets the owner run @p file as a program.
pub fn make_executable(file: &File) -> io::Result<()> {
    #[cfg(unix)]
    set_mode(file, std::os::unix::fs::PermissionsExt::mode(&file.metadata()?.permissions()) | 0o100)?;
    #[cfg(windows)]
    let _ = file;
    Ok(())
}

/// Replaces @p path in one step, so that a crash leaves either the old or the new content.
/// @p mode counts for new files; existing ones keep theirs.
pub fn write_atomically(path: &Path, data: &[u8], mode: u32) -> io::Result<()> {
    let target = fs::canonicalize(path).unwrap_or_else(|_| path.to_owned()); // keeps symbolic links
    let folder = target.parent().unwrap_or(Path::new("."));
    let mut builder = tempfile::Builder::new();
    builder.prefix(".kachel-");
    // Not set_mode() later: only for new files, the user's umask takes away what others may do.
    #[cfg(unix)]
    builder.permissions(std::os::unix::fs::PermissionsExt::from_mode(mode));
    #[cfg(windows)]
    let _ = mode;
    let mut file = builder.tempfile_in(folder)?;
    #[cfg(unix)]
    if let Ok(existing) = fs::metadata(&target) {
        file.as_file().set_permissions(existing.permissions())?;
    }
    file.write_all(data)?;
    file.as_file().sync_all()?;
    file.persist(target)?;
    Ok(())
}

/// Resolves "." and ".." without looking at the disk. The result starts with ".." exactly if
/// @p path leads out of its folder. On Windows, it has no backslashes any more.
pub fn clean(path: &str) -> String {
    if cfg!(windows) {
        let path = path.replace('\\', "/");
        // Nothing is above a drive.
        return match path.split_at_checked(2) {
            Some((drive, rest)) if drive.ends_with(':') && rest.starts_with('/') => format!("{drive}{}", resolve(rest)),
            _ => resolve(&path),
        };
    }
    resolve(path)
}

fn resolve(path: &str) -> String {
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

#[cfg(unix)]
fn is_program(file: &Path) -> bool {
    use std::os::unix::fs::PermissionsExt;
    fs::metadata(file).is_ok_and(|data| data.is_file() && data.permissions().mode() & 0o111 != 0)
}

#[cfg(windows)]
fn is_program(file: &Path) -> bool {
    file.is_file()
}

/// The program that the shell would run for @p name, which is without the ending on Windows.
pub fn find_program(name: &str) -> Option<PathBuf> {
    let folders = std::env::var_os("PATH")?;
    let name = format!("{name}{}", std::env::consts::EXE_SUFFIX);
    // Apps that are not started from a terminal do not hear about these on macOS.
    let more: &[&str] = if cfg!(target_os = "macos") { &["/opt/homebrew/bin", "/usr/local/bin"] } else { &[] };
    std::env::split_paths(&folders).chain(more.iter().map(PathBuf::from)).map(|folder| folder.join(&name)).find(|file| is_program(file))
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

    #[cfg(windows)]
    #[test]
    fn cleans_windows_paths() {
        for (path, expected) in [("C:\\a\\..\\b", "C:/b"), ("C:/../../a", "C:/a"), ("a\\..\\..\\b", "../b"), ("bin\\a.exe", "bin/a.exe")] {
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
    fn replaces_files() {
        let dir = tempfile::tempdir().unwrap();
        let path = dir.path().join("file");
        for text in ["one", "two"] {
            write_atomically(&path, text.as_bytes(), 0o600).unwrap();
            assert_eq!(fs::read_to_string(&path).unwrap(), text);
        }
        assert_eq!(fs::read_dir(dir.path()).unwrap().count(), 1);
    }

    #[cfg(unix)]
    #[test]
    fn replaces_files_and_keeps_their_mode() {
        use std::os::unix::fs::PermissionsExt;
        let dir = tempfile::tempdir().unwrap();
        let path = dir.path().join("secret");
        write_atomically(&path, b"one", 0o600).unwrap();
        assert_eq!(fs::metadata(&path).unwrap().permissions().mode() & 0o777, 0o600);
        // Like any other file, so that not everybody can change it.
        let mode = |name: &str| fs::metadata(dir.path().join(name)).unwrap().permissions().mode();
        write_atomically(&dir.path().join("shared"), b"", 0o666).unwrap();
        File::create(dir.path().join("usual")).unwrap();
        assert_eq!(mode("shared"), mode("usual"));
        let link = dir.path().join("link");
        std::os::unix::fs::symlink(&path, &link).unwrap();
        write_atomically(&link, b"two", 0o666).unwrap();
        assert_eq!(fs::read(&path).unwrap(), b"two");
        assert_eq!(fs::metadata(&path).unwrap().permissions().mode() & 0o777, 0o600);
        assert!(fs::symlink_metadata(&link).unwrap().is_symlink());
        assert_eq!(fs::read_dir(dir.path()).unwrap().count(), 4);
    }
}
