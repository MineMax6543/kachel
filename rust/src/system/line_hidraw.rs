// SPDX-License-Identifier: GPL-3.0-or-later
//! Reaches a deck through /dev/hidraw*.

use std::fs::{self, File, OpenOptions};
use std::io::{self, Read, Write};
use std::os::fd::AsRawFd;
use std::os::unix::fs::OpenOptionsExt;

use rustix::event::{PollFd, PollFlags, poll};
use rustix::fs::{FlockOperation, OFlags, flock};

use super::wake::Wake;
use crate::deck::{self, Model};
use crate::files;

fn identify(node: &str) -> Option<(&'static Model, u16)> {
    let name = node.rsplit('/').next()?;
    deck::identify(&fs::read_to_string(format!("/sys/class/hidraw/{name}/device/uevent")).ok()?)
}

/// Device nodes of all supported decks that are plugged in.
pub fn find_nodes() -> Vec<String> {
    let mut nodes: Vec<String> = fs::read_dir("/sys/class/hidraw")
        .into_iter()
        .flatten()
        .flatten()
        .map(|entry| format!("/dev/{}", entry.file_name().to_string_lossy()))
        .filter(|node| identify(node).is_some())
        .collect();
    nodes.sort();
    nodes
}

pub struct Line(File);

/// Returns the model and product ID as well.
pub fn open(node: &str) -> Result<(Line, &'static Model, u16), String> {
    let (model, product) = identify(node).ok_or_else(|| format!("{node} is no known deck"))?;
    let failed = |error: io::Error| format!("Cannot open {node}: {error}");
    let file = OpenOptions::new().read(true).write(true).custom_flags(OFlags::NONBLOCK.bits() as i32).open(node).map_err(failed)?;
    // Keeps a second instance of this app from drawing on the same deck.
    flock(&file, FlockOperation::NonBlockingLockExclusive).map_err(|_| format!("{node} is already in use"))?;
    Ok((Line(file), model, product))
}

#[cfg(test)]
impl From<std::os::fd::OwnedFd> for Line {
    fn from(file: std::os::fd::OwnedFd) -> Self {
        Self(file.into())
    }
}

impl Line {
    /// Does an ioctl of linux/hidraw.h, whose number includes the size of the report.
    fn feature(&self, number: u32, report: &mut [u8]) -> io::Result<usize> {
        let request = match report.len() {
            17 => libc::_IOWR::<[u8; 17]>(u32::from(b'H'), number),
            32 => libc::_IOWR::<[u8; 32]>(u32::from(b'H'), number),
            _ => return Err(io::ErrorKind::InvalidInput.into()),
        };
        // SAFETY: the kernel reads and writes at most as many bytes as the request says.
        let result = unsafe { libc::ioctl(self.0.as_raw_fd(), request, report.as_mut_ptr()) };
        usize::try_from(result).map_err(|_| io::Error::last_os_error())
    }

    pub fn send_feature(&self, report: &mut [u8]) -> io::Result<()> {
        self.feature(0x06, report).map(|_| ()) // HIDIOCSFEATURE
    }

    /// The first byte of @p report says which one. Returns the length.
    pub fn read_feature(&self, report: &mut [u8]) -> io::Result<usize> {
        self.feature(0x07, report) // HIDIOCGFEATURE
    }

    pub fn write(&self, report: &[u8]) -> io::Result<()> {
        loop {
            match (&self.0).write(report) {
                Ok(written) if written == report.len() => return Ok(()),
                Ok(_) => return Err(io::ErrorKind::WriteZero.into()),
                Err(error) if error.kind() == io::ErrorKind::Interrupted => {}
                Err(error) => return Err(error),
            }
        }
    }

    /// Waits for a report or for @p work. Returns the length of the report, which can be 0, and
    /// whether there is work. Fails if the device is gone.
    pub fn wait(&self, work: &Wake, report: &mut [u8]) -> io::Result<(usize, bool)> {
        let mut waiting = [PollFd::new(&self.0, PollFlags::IN), PollFd::new(work, PollFlags::IN)];
        match poll(&mut waiting, None) {
            Err(rustix::io::Errno::INTR) => return Ok((0, false)),
            result => result?,
        };
        let [device, work] = waiting.map(|waiting| waiting.revents());
        if device.intersects(PollFlags::ERR | PollFlags::HUP | PollFlags::NVAL) {
            return Err(io::ErrorKind::NotConnected.into());
        }
        let mut length = 0;
        if device.contains(PollFlags::IN) {
            length = match (&self.0).read(report) {
                Err(error) if matches!(error.kind(), io::ErrorKind::WouldBlock | io::ErrorKind::Interrupted) => 0,
                result => result?,
            };
        }
        Ok((length, work.contains(PollFlags::IN)))
    }
}

/// Name of another program of this user that has @p node open, or an empty string.
pub fn user_of(node: &str) -> String {
    let own = std::process::id().to_string();
    for process in fs::read_dir("/proc").into_iter().flatten().flatten() {
        let name = process.file_name().to_string_lossy().into_owned();
        if name == own || !name.bytes().all(|c| c.is_ascii_digit()) {
            continue;
        }
        let descriptors = fs::read_dir(process.path().join("fd"));
        if descriptors.into_iter().flatten().flatten().any(|entry| fs::read_link(entry.path()).is_ok_and(|target| files::text(&target) == node)) {
            return fs::read_to_string(process.path().join("comm")).map_or(name, |text| text.trim().to_owned());
        }
    }
    String::new()
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used)]
    use super::*;

    #[test]
    fn finds_who_uses_a_file() {
        let file = tempfile::NamedTempFile::new().unwrap();
        let path = files::text(file.path());
        assert_eq!(user_of(&path), ""); // this process does not count
        let mut child = std::process::Command::new("sleep").arg("9").stdin(File::open(&path).unwrap()).spawn().unwrap();
        assert_eq!(user_of(&path), "sleep");
        child.kill().unwrap();
        child.wait().unwrap();
    }
}
