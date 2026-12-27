// SPDX-License-Identifier: GPL-3.0-or-later
//! Reads zip files that come from strangers.

use std::fs::File;
use std::io::{self, BufReader, Read};

use crate::{files, system};

const MAX_ENTRIES: usize = 100_000;
const MAX_DEPTH: usize = 64;

const TYPE_MASK: u32 = 0o170_000;
const REGULAR: u32 = 0o100_000;

#[derive(Debug)]
pub enum Problem {
    /// Not a zip file, or damaged.
    Unreadable(String),
    /// Tries to write outside of its folder, or is absurdly large.
    Unsafe(String),
    /// The visitor gave up.
    Stopped(String),
}

impl Problem {
    pub fn detail(self) -> String {
        match self {
            Self::Unreadable(detail) | Self::Unsafe(detail) | Self::Stopped(detail) => detail,
        }
    }
}

impl<E: std::error::Error> From<E> for Problem {
    fn from(error: E) -> Self {
        Self::Unreadable(error.to_string())
    }
}

pub struct Entry {
    /// Never empty, and none of the names is special.
    pub path: Vec<String>,
    pub executable: bool,
}

/// Stops when all files together get larger than allowed.
struct Limited<'a, R> {
    inner: R,
    left: &'a mut u64,
    exceeded: &'a mut bool,
}

impl<R: Read> Read for Limited<'_, R> {
    fn read(&mut self, buffer: &mut [u8]) -> io::Result<usize> {
        let count = self.inner.read(buffer)?;
        match self.left.checked_sub(count as u64) {
            Some(left) => *self.left = left,
            None => {
                *self.exceeded = true;
                return Err(io::Error::other("Too large"));
            }
        }
        Ok(count)
    }
}

/// Calls @p visit for every file. Fails if more than @p max_size bytes are read.
pub fn read(file: &str, max_size: u64, mut visit: impl FnMut(&Entry, &mut dyn Read) -> Result<(), Problem>) -> Result<(), Problem> {
    let mut zip = zip::ZipArchive::new(BufReader::new(File::open(file)?))?;
    if zip.len() > MAX_ENTRIES {
        return Err(Problem::Unsafe("Too many files".to_owned()));
    }
    let mut left = max_size;
    for index in 0..zip.len() {
        let mut content = zip.by_index(index)?;
        // Many programs write UTF-8 without saying so.
        let name = match std::str::from_utf8(content.name_raw()) {
            Ok(name) => name.to_owned(),
            Err(_) => content.name()?.into_owned(),
        };
        let name = name.replace('\\', "/"); // some programs for Windows write it this way
        let path: Vec<String> = name.split('/').filter(|part| !part.is_empty()).map(str::to_owned).collect();
        let special = path.iter().any(|part| part == "." || part == ".." || part.contains('\0') || !system::CURRENT.allows(part));
        if name.starts_with('/') || special || path.is_empty() || path.len() > MAX_DEPTH {
            return Err(Problem::Unsafe(format!("Unsafe file name: {name}")));
        }
        if name.ends_with('/') {
            continue;
        }
        let mode = content.unix_mode().unwrap_or(REGULAR);
        if !matches!(mode & TYPE_MASK, 0 | REGULAR) {
            return Err(Problem::Unsafe(format!("Contains a link or device: {name}")));
        }
        let mut exceeded = false;
        let mut limited = Limited { inner: &mut content, left: &mut left, exceeded: &mut exceeded };
        let result = visit(&Entry { path, executable: mode & 0o111 != 0 }, &mut limited);
        if exceeded {
            return Err(Problem::Unsafe("Too large".to_owned()));
        }
        result?;
    }
    Ok(())
}

/// The part of the file name after its last dot.
pub fn suffix(name: &str) -> &str {
    name.rsplit('/').next().and_then(|name| name.rsplit_once('.')).map_or("", |(_, suffix)| suffix)
}

/// Reads up to @p size bytes.
pub fn read_up_to(content: &mut dyn Read, size: u64) -> io::Result<Vec<u8>> {
    let mut data = Vec::new();
    content.take(size).read_to_end(&mut data)?;
    Ok(data)
}

pub fn is_plugin_folder(name: &str) -> bool {
    files::has_suffix(name, &[".sdPlugin"])
}
