// SPDX-License-Identifier: GPL-3.0-or-later
//! A Stream Deck XL reached through /dev/hidraw*. All I/O after opening happens on one thread
//! owned by the device.

use std::collections::BTreeMap;
use std::fs::{self, File, OpenOptions};
use std::io::{self, Read, Write};
use std::os::fd::AsRawFd;
use std::os::unix::fs::OpenOptionsExt;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::{self, Receiver, Sender};
use std::sync::{Arc, Mutex, PoisonError};
use std::thread::JoinHandle;

use rustix::event::{PollFd, PollFlags, poll};
use rustix::fs::{FlockOperation, OFlags, flock};

use crate::deck::{self, FeatureReport};
pub use crate::ffi::{DeckEvent, DeckEventKind};
use crate::files;
use crate::wake::Wake;

/// Vendor and product ID as the kernel writes them.
const MODALIAS: &str = ":00000FD9:0000006C";

/// Device nodes of all supported decks that are plugged in.
pub fn find_nodes() -> Vec<String> {
    let mut nodes: Vec<String> = fs::read_dir("/sys/class/hidraw")
        .into_iter()
        .flatten()
        .flatten()
        .filter(|entry| fs::read_to_string(entry.path().join("device/uevent")).is_ok_and(|text| text.contains(MODALIAS)))
        .map(|entry| format!("/dev/{}", entry.file_name().to_string_lossy()))
        .collect();
    nodes.sort();
    nodes
}

#[derive(Default)]
struct Pending {
    /// Only the newest image per key is kept.
    images: BTreeMap<usize, Vec<u8>>,
    /// Covers all keys, so it goes before their images. Black if empty.
    screen: Option<Vec<u8>>,
    brightness: Option<i32>,
}

struct Shared {
    file: File,
    /// Something is pending, or it is time to stop.
    work: Wake,
    stop: AtomicBool,
    pending: Mutex<Pending>,
    /// There are events for the owner.
    news: Wake,
}

impl Shared {
    fn new(file: File) -> io::Result<Self> {
        Ok(Self { file, work: Wake::new()?, stop: AtomicBool::new(false), pending: Mutex::default(), news: Wake::new()? })
    }

    fn send_feature(&self, mut report: FeatureReport) -> io::Result<()> {
        let request = libc::_IOWR::<FeatureReport>(u32::from(b'H'), 0x06); // HIDIOCSFEATURE of linux/hidraw.h
        // SAFETY: the kernel reads and writes exactly as many bytes as the request says.
        match unsafe { libc::ioctl(self.file.as_raw_fd(), request, report.as_mut_ptr()) } {
            0.. => Ok(()),
            _ => Err(io::Error::last_os_error()),
        }
    }

    fn read_feature(&self, id: u8) -> Vec<u8> {
        let mut report = [0; deck::FEATURE_REPORT_SIZE];
        if let Some(first) = report.first_mut() {
            *first = id;
        }
        let request = libc::_IOWR::<FeatureReport>(u32::from(b'H'), 0x07); // HIDIOCGFEATURE
        // SAFETY: the kernel reads and writes at most as many bytes as the request says.
        let length = unsafe { libc::ioctl(self.file.as_raw_fd(), request, report.as_mut_ptr()) };
        report.get(..usize::try_from(length).unwrap_or(0)).unwrap_or_default().to_vec()
    }

    fn write_report(&self, report: &[u8]) -> io::Result<()> {
        loop {
            match (&self.file).write(report) {
                Ok(written) if written == report.len() => return Ok(()),
                Ok(_) => return Err(io::ErrorKind::WriteZero.into()),
                Err(error) if error.kind() == io::ErrorKind::Interrupted => {}
                Err(error) => return Err(error),
            }
        }
    }

    fn send_brightness(&self) -> io::Result<()> {
        let brightness = self.pending.lock().unwrap_or_else(PoisonError::into_inner).brightness.take();
        brightness.map_or(Ok(()), |percent| self.send_feature(deck::brightness_report(percent)))
    }

    fn send_pending(&self) -> io::Result<()> {
        self.send_brightness()?;
        let (screen, image) = {
            let mut pending = self.pending.lock().unwrap_or_else(PoisonError::into_inner);
            let next = (pending.screen.take(), pending.images.pop_first());
            // One image per round, so key presses are still read during a flood of updates.
            if !pending.images.is_empty() {
                self.work.set();
            }
            next
        };
        match screen {
            Some(rgb) if rgb.is_empty() => self.send_feature(deck::clear_report())?,
            Some(rgb) => self.write_reports(&deck::screen_image_reports(&deck::encode_screen_image(&rgb)))?,
            None => {}
        }
        if let Some((key, rgb)) = image {
            self.write_reports(&deck::key_image_reports(key, &deck::encode_key_image(&rgb)))?;
        }
        Ok(())
    }

    fn write_reports(&self, reports: &[Vec<u8>]) -> io::Result<()> {
        reports.iter().try_for_each(|report| self.write_report(report))
    }

    /// Returns once the owner wants it to, or with an error if the device is gone.
    fn run(&self, events: &Sender<DeckEvent>) -> io::Result<()> {
        let mut keys = vec![false; deck::KEY_COUNT];
        let mut buffer = [0; deck::INPUT_REPORT_SIZE];
        while !self.stop.load(Ordering::Acquire) {
            let mut waiting = [PollFd::new(&self.file, PollFlags::IN), PollFd::new(&self.work, PollFlags::IN)];
            match poll(&mut waiting, None) {
                Err(rustix::io::Errno::INTR) => continue,
                result => result?,
            };
            let [device, work] = waiting.map(|waiting| waiting.revents());
            if device.intersects(PollFlags::ERR | PollFlags::HUP | PollFlags::NVAL) {
                return Err(io::ErrorKind::NotConnected.into());
            }
            if device.contains(PollFlags::IN) {
                let length = match (&self.file).read(&mut buffer) {
                    Err(error) if matches!(error.kind(), io::ErrorKind::WouldBlock | io::ErrorKind::Interrupted) => 0,
                    result => result?,
                };
                if let Some(now) = deck::parse_key_report(buffer.get(..length).unwrap_or_default()) {
                    for (key, (_, pressed)) in keys.iter().zip(&now).enumerate().filter(|(_, (before, now))| before != now) {
                        let _ = events.send(DeckEvent { kind: DeckEventKind::Key, key: key as i32, pressed: *pressed });
                        self.news.set();
                    }
                    keys = now;
                }
            }
            if work.contains(PollFlags::IN) {
                self.work.clear();
                if !self.stop.load(Ordering::Acquire) {
                    self.send_pending()?;
                }
            }
        }
        Ok(())
    }
}

pub struct Deck {
    shared: Arc<Shared>,
    events: Receiver<DeckEvent>,
    thread: Option<JoinHandle<()>>,
    serial: String,
    firmware: String,
    /// Left on the deck at the end instead of its logo, as JPEG. Empty for the logo.
    exit_image: Vec<u8>,
}

pub fn open(node: &str) -> Result<Box<Deck>, String> {
    let failed = |error: io::Error| format!("Cannot open {node}: {error}");
    let file = OpenOptions::new().read(true).write(true).custom_flags(OFlags::NONBLOCK.bits() as i32).open(node).map_err(failed)?;
    // Keeps a second instance of this app from drawing on the same deck.
    flock(&file, FlockOperation::NonBlockingLockExclusive).map_err(|_| format!("{node} is already in use"))?;
    let shared = Shared::new(file).map_err(failed)?;
    let serial = deck::parse_serial(&shared.read_feature(0x06));
    if serial.is_empty() {
        return Err(format!("{node} did not report a serial number"));
    }
    let firmware = deck::parse_firmware(&shared.read_feature(0x05));
    Deck::start(shared, serial, firmware).map(Box::new).map_err(failed)
}

impl Deck {
    fn start(shared: Shared, serial: String, firmware: String) -> io::Result<Self> {
        let shared = Arc::new(shared);
        let (sender, events) = mpsc::channel();
        let worker = Arc::clone(&shared);
        let thread = std::thread::Builder::new().name("deck".to_owned()).spawn(move || {
            if worker.run(&sender).is_err() {
                let _ = sender.send(DeckEvent { kind: DeckEventKind::Gone, key: 0, pressed: false });
                worker.news.set();
            }
        })?;
        Ok(Self { shared, events, thread: Some(thread), serial, firmware, exit_image: Vec::new() })
    }

    pub fn serial(&self) -> String {
        self.serial.clone()
    }

    pub fn firmware(&self) -> String {
        self.firmware.clone()
    }

    /// Readable while there are events.
    pub fn descriptor(&self) -> i32 {
        self.shared.news.raw()
    }

    pub fn next_event(&mut self) -> DeckEvent {
        self.shared.news.clear();
        self.events.try_recv().inspect(|_| self.shared.news.set()).unwrap_or(DeckEvent { kind: DeckEventKind::None, key: 0, pressed: false })
    }

    pub fn set_key_image(&self, key: i32, rgb: &[u8]) {
        if let Some(key) = usize::try_from(key).ok().filter(|key| *key < deck::KEY_COUNT) {
            self.pending(|pending| {
                pending.images.insert(key, rgb.to_vec());
            });
        }
    }

    /// Covers everything with a picture, or with black if there is none. Drops what waits to be
    /// drawn on keys, because it would show on top.
    pub fn set_screen_image(&self, rgb: &[u8]) {
        self.pending(|pending| {
            pending.images.clear();
            pending.screen = Some(rgb.to_vec());
        });
    }

    /// The picture to leave on the deck at the end. Without one, the deck shows its logo.
    pub fn set_exit_image(&mut self, rgb: &[u8]) {
        self.exit_image = deck::encode_screen_image(rgb); // now, because leaving should be quick
    }

    pub fn set_brightness(&self, percent: i32) {
        self.pending(|pending| pending.brightness = Some(percent));
    }

    fn pending(&self, change: impl FnOnce(&mut Pending)) {
        change(&mut self.shared.pending.lock().unwrap_or_else(PoisonError::into_inner));
        self.shared.work.set();
    }
}

impl Drop for Deck {
    fn drop(&mut self) {
        self.shared.stop.store(true, Ordering::Release);
        self.shared.work.set();
        if let Some(thread) = self.thread.take() {
            let _ = thread.join();
        }
        // Leaves something nice instead of stale keys. All of this fails if the deck was unplugged.
        let _ = self.shared.send_brightness(); // or the end of a dark screensaver would be lost
        if self.exit_image.is_empty() || self.shared.write_reports(&deck::screen_image_reports(&self.exit_image)).is_err() {
            let _ = self.shared.send_feature(deck::show_logo_report());
        }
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
    #![allow(clippy::unwrap_used, clippy::indexing_slicing)]
    use super::*;
    use rustix::net::{AddressFamily, SocketFlags, SocketType, socketpair};
    use std::time::{Duration, Instant};

    const KEY_BYTES: usize = deck::KEY_PIXELS * deck::KEY_PIXELS * 3;

    fn next(deck: &mut Deck) -> DeckEvent {
        let start = Instant::now();
        loop {
            let event = deck.next_event();
            if event.kind != DeckEventKind::None || start.elapsed() > Duration::from_secs(5) {
                return event;
            }
            std::thread::sleep(Duration::from_millis(2));
        }
    }

    /// A pair of sockets stands in for the device: both keep reports apart.
    #[test]
    fn talks_to_a_deck() {
        let (ours, theirs) = socketpair(AddressFamily::UNIX, SocketType::SEQPACKET, SocketFlags::CLOEXEC, None).unwrap();
        let mut other = File::from(theirs);
        let mut deck = Deck::start(Shared::new(ours.into()).unwrap(), "S".into(), "F".into()).unwrap();

        let mut report = vec![0; deck::INPUT_REPORT_SIZE];
        report[..4].copy_from_slice(&[1, 0, 32, 0]);
        report[4 + 7] = 1;
        other.write_all(&report).unwrap();
        other.write_all(&report).unwrap(); // the same again is no news
        report[4 + 7] = 0;
        report[4 + 31] = 1;
        other.write_all(&report).unwrap();
        for expected in [(7, true), (7, false), (31, true)] {
            let event = next(&mut deck);
            assert!(event.kind == DeckEventKind::Key);
            assert_eq!((event.key, event.pressed), expected);
        }

        deck.set_key_image(99, &[0; 96 * 96 * 3]); // no such key
        deck.set_key_image(3, &[200; 96 * 96 * 3]);
        let (mut jpeg, mut buffer) = (Vec::new(), [0; 2048]);
        loop {
            let length = other.read(&mut buffer).unwrap();
            assert_eq!((length, &buffer[..3]), (1024, [2, 7, 3].as_slice()));
            let size = usize::from(u16::from_le_bytes([buffer[4], buffer[5]]));
            jpeg.extend_from_slice(&buffer[8..8 + size]);
            if buffer[3] == 1 {
                break;
            }
        }
        assert!(jpeg.starts_with(&[0xff, 0xd8]) && jpeg.ends_with(&[0xff, 0xd9]));

        drop(other);
        assert!(next(&mut deck).kind == DeckEventKind::Gone);
        drop(deck);
    }

    /// Reads one picture. Returns its command and key as well.
    fn picture(other: &mut File) -> (u8, u8, Vec<u8>) {
        let (mut jpeg, mut buffer) = (Vec::new(), [0; 2048]);
        loop {
            assert_eq!(other.read(&mut buffer).unwrap(), 1024);
            let size = usize::from(u16::from_le_bytes([buffer[4], buffer[5]]));
            jpeg.extend_from_slice(&buffer[8..8 + size]);
            if buffer[3] == 1 {
                return (buffer[1], buffer[2], jpeg);
            }
        }
    }

    #[test]
    fn covers_the_keys_and_leaves_a_picture() {
        let (ours, theirs) = socketpair(AddressFamily::UNIX, SocketType::SEQPACKET, SocketFlags::CLOEXEC, None).unwrap();
        let mut other = File::from(theirs);
        let shared = Shared::new(ours.into()).unwrap();
        // Before the thread runs, so that everything is waiting at once.
        let waiting = |change: &dyn Fn(&mut Pending)| change(&mut shared.pending.lock().unwrap());
        waiting(&|pending| {
            pending.images.insert(4, vec![9; KEY_BYTES]);
            pending.screen = Some(vec![50; deck::SCREEN_WIDTH * deck::SCREEN_HEIGHT * 3]);
        });
        shared.work.set();
        let mut deck = Deck::start(shared, "S".into(), "F".into()).unwrap();
        assert_eq!(picture(&mut other).0, 8);
        assert_eq!(picture(&mut other).0, 7);

        let screen = vec![70; deck::SCREEN_WIDTH * deck::SCREEN_HEIGHT * 3];
        deck.set_exit_image(&screen);
        drop(deck);
        assert_eq!(picture(&mut other), (8, 0, deck::encode_screen_image(&screen)));
    }

    #[test]
    fn the_screen_replaces_waiting_keys() {
        let (ours, _theirs) = socketpair(AddressFamily::UNIX, SocketType::SEQPACKET, SocketFlags::CLOEXEC, None).unwrap();
        let shared = Arc::new(Shared::new(ours.into()).unwrap());
        let (_, events) = mpsc::channel();
        let deck = Deck { shared, events, thread: None, serial: String::new(), firmware: String::new(), exit_image: Vec::new() };
        deck.set_key_image(1, &[0; KEY_BYTES]);
        deck.set_screen_image(&[]);
        deck.set_key_image(2, &[0; KEY_BYTES]);
        let pending = deck.shared.pending.lock().unwrap();
        assert_eq!(pending.screen, Some(Vec::new()));
        assert_eq!(pending.images.keys().copied().collect::<Vec<_>>(), [2]);
    }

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
