// SPDX-License-Identifier: GPL-3.0-or-later
//! The log of one plugin: its own output and what the app has to say about it. Limited in size.

use std::fs::{self, File, OpenOptions};
use std::io::{self, Write};
use std::path::{Path, PathBuf};

use crate::files;

/// One older file is kept, so a plugin uses at most twice this much.
const MAX_SIZE: usize = 1024 * 1024;

pub struct Log {
    path: PathBuf,
    file: Option<File>,
    size: usize,
}

impl Log {
    pub fn new(path: PathBuf) -> Self {
        Self { path, file: None, size: 0 }
    }

    pub fn path(&self) -> &Path {
        &self.path
    }

    pub fn older(&self) -> PathBuf {
        let mut older = self.path.clone().into_os_string();
        older.push(".old");
        older.into()
    }

    fn open(&mut self, extra: usize) -> io::Result<()> {
        if let Some(folder) = self.path.parent() {
            fs::create_dir_all(folder)?;
        }
        let size = fs::metadata(&self.path).map_or(0, |data| data.len() as usize);
        if size + extra > MAX_SIZE {
            fs::copy(&self.path, self.older())?;
            File::options().write(true).open(&self.path)?.set_len(0)?;
        }
        let file = OpenOptions::new().append(true).create(true).open(&self.path)?;
        files::set_mode(&file, 0o600)?;
        self.size = file.metadata()?.len() as usize;
        self.file = Some(file);
        Ok(())
    }

    pub fn write(&mut self, output: &[u8]) {
        let output = output.get(output.len().saturating_sub(MAX_SIZE)..).unwrap_or_default();
        if self.size + output.len() > MAX_SIZE {
            self.file = None;
        }
        if self.file.is_none() && self.open(output.len()).is_err() {
            return; // a plugin without a log still works
        }
        if self.file.as_mut().is_some_and(|file| file.write_all(output).is_ok()) {
            self.size += output.len();
        }
    }

    /// Adds a line with the time in front.
    pub fn note(&mut self, text: &str) {
        self.write(format!("[{}] {text}\n", chrono::Local::now().format("%Y-%m-%dT%H:%M:%S")).as_bytes());
    }
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used)]
    use super::*;

    #[test]
    fn stays_small() {
        let dir = tempfile::tempdir().unwrap();
        let mut log = Log::new(dir.path().join("logs/a.log"));
        for index in 0..30 {
            log.write(&vec![b'a' + index as u8; MAX_SIZE / 8]);
        }
        log.write(&vec![b'!'; MAX_SIZE * 2]);
        log.note("end");
        let text = fs::read(log.path()).unwrap();
        assert!(text.len() <= MAX_SIZE && text.ends_with(b"] end\n"));
        assert!(fs::metadata(log.older()).unwrap().len() as usize <= MAX_SIZE);
        #[cfg(unix)]
        assert_eq!(std::os::unix::fs::PermissionsExt::mode(&fs::metadata(log.path()).unwrap().permissions()) & 0o777, 0o600);
    }
}
