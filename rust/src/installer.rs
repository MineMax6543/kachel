// SPDX-License-Identifier: GPL-3.0-or-later
//! Looks into *.kachelPlugin and *.streamDeckPlugin files and unpacks them.

use std::collections::HashMap;
use std::fs::{self, File, Permissions};
use std::io;
use std::os::unix::fs::PermissionsExt;
use std::path::{Path, PathBuf};

use crate::archive::{self, Problem};
use crate::deckapp;
use crate::ffi::ManifestError;
pub use crate::ffi::{Package, PackageError};
use crate::files;
use crate::manifest;

/// Plugins with deck apps must have this name, because Elgato's app would take the other one.
const OWN_SUFFIX: &str = ".kachelPlugin";
const MAX_TOTAL_SIZE: u64 = 2 * 1024 * 1024 * 1024;
const MAX_MANIFEST_SIZE: u64 = 16 * 1024 * 1024;

pub fn folder_name(uuid: &str) -> String {
    format!("{uuid}.sdPlugin")
}

/// Looks into @p file without writing anything.
pub fn inspect(file: &str) -> Package {
    let mut package = Package { file: file.to_owned(), ..Package::default() };
    let mut folders: Vec<String> = Vec::new();
    let mut beginnings: HashMap<String, Vec<u8>> = HashMap::new(); // of every file, by its path inside the plugin
    let mut text = Vec::new();
    let (mut foreign, mut native) = (false, false);
    let result = archive::read(file, MAX_TOTAL_SIZE, |entry, content| {
        let Some((folder, path)) = entry.path.split_first().filter(|(folder, path)| !path.is_empty() && archive::is_plugin_folder(folder)) else {
            return Ok(());
        };
        if !folders.contains(folder) {
            folders.push(folder.clone());
        }
        let path = path.join("/");
        let beginning = archive::read_up_to(content, 8)?;
        if path == "manifest.json" {
            text.clone_from(&beginning);
            text.extend(archive::read_up_to(content, MAX_MANIFEST_SIZE)?);
        }
        if files::has_suffix(&path, &[".exe", ".dll", ".dylib", ".node"]) {
            *if beginning.starts_with(b"\x7fELF") { &mut native } else { &mut foreign } = true;
        } else if files::has_suffix(&path, &[".so"]) {
            native = true;
        }
        beginnings.insert(path, beginning);
        Ok(())
    });
    if let Err(problem) = result {
        package.error = if matches!(problem, Problem::Unsafe(_)) { PackageError::Unsafe } else { PackageError::Unreadable };
        package.detail = problem.detail();
        return package;
    }
    let [folder] = folders.as_slice() else {
        package.detail = "There must be exactly one folder ending in .sdPlugin".to_owned();
        return package;
    };
    package.folder.clone_from(folder);
    package.foreign_parts = foreign && !native;

    match manifest::parse(&text, files::strip_suffix(folder, ".sdPlugin").unwrap_or(folder)) {
        Ok(manifest) => package.manifest = manifest,
        Err(problem) => {
            package.error = match problem.error {
                ManifestError::Encrypted => PackageError::Encrypted,
                ManifestError::WindowsOnly => PackageError::WindowsOnly,
                _ => PackageError::Unreadable,
            };
            package.manifest = problem.manifest;
            package.detail = problem.detail;
            return package;
        }
    }
    match beginnings.get(&package.manifest.code_path) {
        Some(code) if code.starts_with(b"ELGATO") => {
            package.error = PackageError::Encrypted;
            package.detail = "The program is encrypted".to_owned();
        }
        Some(code) if !code.is_empty() => {
            if beginnings.contains_key(deckapp::FILE) && !files::has_suffix(file, &[OWN_SUFFIX]) {
                package.error = PackageError::WrongSuffix;
                package.detail = format!("It has a {}, so the name of the file must end in {OWN_SUFFIX}", deckapp::FILE);
            } else {
                package.error = PackageError::None;
            }
        }
        _ => package.detail = format!("The program is missing: {}", package.manifest.code_path),
    }
    package
}

/// Unpacks @p file below @p plugins and replaces an older version. The old version stays in
/// place until the new one is complete. Returns the folder.
pub fn install(file: &str, uuid: &str, plugins: &Path) -> Result<PathBuf, String> {
    // Checked again, because the file may have changed since the user was asked.
    let current = inspect(file);
    if current.error != PackageError::None || current.manifest.uuid != uuid {
        return Err(format!("The file has changed: {}", current.detail));
    }
    fs::create_dir_all(plugins).map_err(|error| format!("The plugin folder cannot be created: {error}"))?;
    // Next to the target, so that moving it into place is a single step.
    let staging = tempfile::Builder::new().prefix(".installing-").tempdir_in(plugins).map_err(|error| error.to_string())?;
    let (fresh, old) = (staging.path().join("new"), staging.path().join("old"));
    archive::read(file, MAX_TOTAL_SIZE, |entry, content| {
        let Some((folder, path)) = entry.path.split_first().filter(|(folder, path)| !path.is_empty() && **folder == current.folder) else {
            return Ok(());
        };
        debug_assert!(!folder.is_empty());
        let target = path.iter().fold(fresh.clone(), |target, part| target.join(part));
        let write = || -> io::Result<File> {
            fs::create_dir_all(target.parent().unwrap_or(&fresh))?;
            File::create_new(&target)
        };
        let mut out = write().map_err(|error| Problem::Stopped(format!("Cannot write {}: {error}", target.display())))?;
        io::copy(content, &mut out)?;
        if entry.executable {
            let mode = out.metadata()?.permissions().mode();
            out.set_permissions(Permissions::from_mode(mode | 0o100))?;
        }
        Ok(())
    })
    .map_err(|problem| format!("Unpacking failed: {}", problem.detail()))?;

    let target = plugins.join(folder_name(uuid));
    let replaces = fs::symlink_metadata(&target).is_ok();
    if replaces {
        fs::rename(&target, &old).map_err(|error| format!("The old version cannot be moved away: {error}"))?;
    }
    if let Err(error) = fs::rename(&fresh, &target) {
        if replaces {
            let _ = fs::rename(&old, &target); // nothing better is left to try
        }
        return Err(format!("The new version cannot be moved into place: {error}"));
    }
    Ok(target)
}
