// SPDX-License-Identifier: GPL-3.0-or-later
//! A Stream Deck reached through /dev/hidraw*. All I/O after opening happens on one thread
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

use crate::deck::{self, Input, Model};
pub use crate::ffi::{DeckEvent, DeckEventKind};
use crate::files;
use crate::model::{self, FIRST_DIAL};
use crate::wake::Wake;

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

#[derive(Default)]
struct Pending {
    /// Only the newest image per key, dial or info bar is kept.
    images: BTreeMap<i32, Vec<u8>>,
    /// Covers all keys, so it goes before their images. Black if empty.
    screen: Option<Vec<u8>>,
    brightness: Option<i32>,
}

struct Shared {
    model: &'static Model,
    file: File,
    /// Something is pending, or it is time to stop.
    work: Wake,
    stop: AtomicBool,
    pending: Mutex<Pending>,
    /// What is on the strip, for decks that always need all of it.
    strip: Mutex<Vec<u8>>,
    /// There are events for the owner.
    news: Wake,
}

impl Shared {
    fn new(model: &'static Model, file: File) -> io::Result<Self> {
        Ok(Self { model, file, work: Wake::new()?, stop: AtomicBool::new(false), pending: Mutex::default(), strip: Mutex::default(), news: Wake::new()? })
    }

    /// Does an ioctl of linux/hidraw.h, whose number includes the size of the report.
    fn feature(&self, number: u32, report: &mut [u8]) -> io::Result<usize> {
        let request = match report.len() {
            17 => libc::_IOWR::<[u8; 17]>(u32::from(b'H'), number),
            32 => libc::_IOWR::<[u8; 32]>(u32::from(b'H'), number),
            _ => return Err(io::ErrorKind::InvalidInput.into()),
        };
        // SAFETY: the kernel reads and writes at most as many bytes as the request says.
        let result = unsafe { libc::ioctl(self.file.as_raw_fd(), request, report.as_mut_ptr()) };
        usize::try_from(result).map_err(|_| io::Error::last_os_error())
    }

    fn send_feature(&self, report: Option<Vec<u8>>) -> io::Result<()> {
        report.map_or(Ok(()), |mut report| self.feature(0x06, &mut report).map(|_| ())) // HIDIOCSFEATURE
    }

    fn read_feature(&self, (id, size): (u8, usize)) -> Vec<u8> {
        let mut report = vec![0; size];
        if let Some(first) = report.first_mut() {
            *first = id;
        }
        let length = self.feature(0x07, &mut report).unwrap_or(0); // HIDIOCGFEATURE
        report.truncate(length);
        report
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
        brightness.map_or(Ok(()), |percent| self.send_feature(self.model.brightness_report(percent)))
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
            Some(rgb) if rgb.is_empty() => {
                let (reports, feature) = self.model.clear_reports();
                self.write_reports(&reports)?;
                self.send_feature(feature)?;
            }
            Some(rgb) => self.write_reports(&self.model.screen_reports(&rgb))?,
            None => {}
        }
        match image {
            Some((slot, rgb)) if model::is_dial(slot) && self.model.has_whole_strip() => self.send_strip(slot, &rgb),
            Some((slot, rgb)) => self.write_reports(&self.model.picture_reports(slot, &rgb)),
            None => Ok(()),
        }
    }

    /// Puts the picture of a dial into the strip, and sends that once no other dial waits.
    fn send_strip(&self, slot: i32, rgb: &[u8]) -> io::Result<()> {
        let mut strip = self.strip.lock().unwrap_or_else(PoisonError::into_inner);
        let line = self.model.strip_width() * 3;
        strip.resize(line * deck::DIAL_HEIGHT, 0);
        let start = usize::try_from(slot - FIRST_DIAL).unwrap_or(0) * deck::DIAL_WIDTH * 3;
        for (to, from) in strip.chunks_exact_mut(line.max(1)).zip(rgb.as_chunks::<{ deck::DIAL_WIDTH * 3 }>().0) {
            if let Some(to) = to.get_mut(start..start + from.len()) {
                to.copy_from_slice(from);
            }
        }
        if self.pending.lock().unwrap_or_else(PoisonError::into_inner).images.range(FIRST_DIAL..deck::INFO_BAR).next().is_some() {
            return Ok(());
        }
        self.write_reports(&self.model.whole_strip_reports(&strip))
    }

    /// Tells what is new in a report. @p keys and @p dials are what was held before.
    fn read_input(&self, report: &[u8], keys: &mut Vec<bool>, dials: &mut Vec<bool>) -> Vec<DeckEvent> {
        let event = DeckEvent { kind: DeckEventKind::None, key: 0, pressed: false, value: 0, x: 0, y: 0 };
        let changed = |before: &mut Vec<bool>, now: Vec<bool>, first: i32| -> Vec<DeckEvent> {
            before.resize(now.len(), false);
            let pairs = before.iter().zip(&now).enumerate().filter(|(_, (before, now))| before != now);
            let events = pairs.map(|(index, (_, pressed))| DeckEvent { kind: DeckEventKind::Key, key: first + index as i32, pressed: *pressed, ..event }).collect();
            *before = now;
            events
        };
        match self.model.parse_input(report) {
            Some(Input::Keys(now)) => {
                let (count, mut events) = (self.model.key_count(), changed(keys, now, 0));
                events.retain(|event| event.key < count || event.pressed);
                // The point on the left goes back, the other one forward.
                events.iter_mut().filter(|event| event.key >= count).for_each(|event| {
                    *event = DeckEvent { kind: DeckEventKind::Swiped, value: if event.key == count { -1 } else { 1 }, ..*event };
                });
                events
            }
            Some(Input::Dials(now)) => changed(dials, now, FIRST_DIAL),
            Some(Input::Turned(ticks)) => {
                let turned = ticks.iter().enumerate().filter(|(_, ticks)| **ticks != 0);
                turned.map(|(dial, ticks)| DeckEvent { kind: DeckEventKind::Turned, key: FIRST_DIAL + dial as i32, value: i32::from(*ticks), ..event }).collect()
            }
            Some(Input::Touched { hold, x, y }) if x < self.model.strip_width() => {
                let key = FIRST_DIAL + (x / deck::DIAL_WIDTH) as i32;
                vec![DeckEvent { kind: DeckEventKind::Touched, key, pressed: hold, x: (x % deck::DIAL_WIDTH) as i32, y: y as i32, ..event }]
            }
            Some(Input::Swiped(value)) => vec![DeckEvent { kind: DeckEventKind::Swiped, value, ..event }],
            Some(Input::Touched { .. }) | None => Vec::new(),
        }
    }

    fn write_reports(&self, reports: &[Vec<u8>]) -> io::Result<()> {
        reports.iter().try_for_each(|report| self.write_report(report))
    }

    /// Returns once the owner wants it to, or with an error if the device is gone.
    fn run(&self, events: &Sender<DeckEvent>) -> io::Result<()> {
        let (mut keys, mut dials) = (Vec::new(), Vec::new());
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
                for event in self.read_input(buffer.get(..length).unwrap_or_default(), &mut keys, &mut dials) {
                    let _ = events.send(event);
                    self.news.set();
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
    /// Leave a picture on the deck at the end instead of its logo. Empty for the logo.
    exit_image: Vec<Vec<u8>>,
}

pub fn open(node: &str) -> Result<Box<Deck>, String> {
    let (model, product) = identify(node).ok_or_else(|| format!("{node} is no known deck"))?;
    let failed = |error: io::Error| format!("Cannot open {node}: {error}");
    let file = OpenOptions::new().read(true).write(true).custom_flags(OFlags::NONBLOCK.bits() as i32).open(node).map_err(failed)?;
    // Keeps a second instance of this app from drawing on the same deck.
    flock(&file, FlockOperation::NonBlockingLockExclusive).map_err(|_| format!("{node} is already in use"))?;
    let shared = Shared::new(model, file).map_err(failed)?;
    let [serial, firmware] = model.about_reports(product).map(|report| shared.read_feature(report));
    let serial = model.parse_serial(&serial);
    if serial.is_empty() {
        return Err(format!("{node} did not report a serial number"));
    }
    let firmware = model.parse_firmware(&firmware);
    Deck::start(shared, serial, firmware).map(Box::new).map_err(failed)
}

impl Deck {
    fn start(shared: Shared, serial: String, firmware: String) -> io::Result<Self> {
        let shared = Arc::new(shared);
        let (sender, events) = mpsc::channel();
        let worker = Arc::clone(&shared);
        let thread = std::thread::Builder::new().name("deck".to_owned()).spawn(move || {
            if worker.run(&sender).is_err() {
                let _ = sender.send(DeckEvent { kind: DeckEventKind::Gone, key: 0, pressed: false, value: 0, x: 0, y: 0 });
                worker.news.set();
            }
        })?;
        Ok(Self { shared, events, thread: Some(thread), serial, firmware, exit_image: Vec::new() })
    }

    pub fn model(&self) -> &'static Model {
        self.shared.model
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
        self.events.try_recv().inspect(|_| self.shared.news.set()).unwrap_or(DeckEvent { kind: DeckEventKind::None, key: 0, pressed: false, value: 0, x: 0, y: 0 })
    }

    /// For a key, a dial or the info bar. What the deck does not have is left out.
    pub fn set_key_image(&self, key: i32, rgb: &[u8]) {
        let model = self.model();
        if (0..model.key_count()).contains(&key) || (0..model.dials).contains(&(key - FIRST_DIAL)) || key == deck::INFO_BAR {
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
        self.exit_image = self.model().screen_reports(rgb); // now, because leaving should be quick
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
        if self.exit_image.is_empty() || self.shared.write_reports(&self.exit_image).is_err() {
            let _ = self.shared.send_feature(self.model().show_logo_report());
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

    const KEY_BYTES: usize = 96 * 96 * 3;

    fn xl() -> &'static Model {
        deck::by_id("xl").unwrap()
    }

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
        let mut deck = Deck::start(Shared::new(xl(), ours.into()).unwrap(), "S".into(), "F".into()).unwrap();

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
        let shared = Shared::new(xl(), ours.into()).unwrap();
        // Before the thread runs, so that everything is waiting at once.
        let waiting = |change: &dyn Fn(&mut Pending)| change(&mut shared.pending.lock().unwrap());
        waiting(&|pending| {
            pending.images.insert(4, vec![9; KEY_BYTES]);
            pending.screen = Some(vec![50; 1024 * 600 * 3]);
        });
        shared.work.set();
        let mut deck = Deck::start(shared, "S".into(), "F".into()).unwrap();
        assert_eq!(picture(&mut other).0, 8);
        assert_eq!(picture(&mut other).0, 7);

        let screen = vec![70; 1024 * 600 * 3];
        deck.set_exit_image(&screen);
        drop(deck);
        let expected: Vec<u8> = xl().screen_reports(&screen).iter().flat_map(|report| report[8..].to_vec()).collect();
        let (command, key, jpeg) = picture(&mut other);
        assert_eq!((command, key), (8, 0));
        assert!(expected.starts_with(&jpeg) && !jpeg.is_empty());
    }

    #[test]
    fn the_screen_replaces_waiting_keys() {
        let (ours, _theirs) = socketpair(AddressFamily::UNIX, SocketType::SEQPACKET, SocketFlags::CLOEXEC, None).unwrap();
        let shared = Arc::new(Shared::new(xl(), ours.into()).unwrap());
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
    fn dials_and_points() {
        let (ours, theirs) = socketpair(AddressFamily::UNIX, SocketType::SEQPACKET, SocketFlags::CLOEXEC, None).unwrap();
        let mut other = File::from(theirs);
        let mut deck = Deck::start(Shared::new(deck::by_id("plus-xl").unwrap(), ours.into()).unwrap(), "S".into(), "F".into()).unwrap();
        for report in [[1, 3, 7, 0, 0, 0, 1, 0, 0, 0, 0, 0], [1, 3, 7, 0, 1, 0, 0xfd, 0, 0, 0, 0, 0], [1, 2, 14, 0, 1, 0, 0xc2, 1, 9, 0, 0, 0]] {
            other.write_all(&report).unwrap();
        }
        let mut told = || {
            let event = next(&mut deck);
            (event.key, event.pressed, event.value, event.x, event.y)
        };
        assert_eq!([told(), told(), told()], [(1001, true, 0, 0, 0), (1001, false, -3, 0, 0), (1002, false, 0, 50, 9)]);
        // This one always gets the whole strip.
        deck.set_key_image(1005, &[250; 200 * 100 * 3]);
        let mut buffer = [0; 2048];
        assert_eq!(other.read(&mut buffer).unwrap(), 1024);
        assert_eq!(buffer[..10], [2, 12, 0, 0, 0, 0, 100, 0, 0xb0, 4]);

        let (ours, _theirs) = socketpair(AddressFamily::UNIX, SocketType::SEQPACKET, SocketFlags::CLOEXEC, None).unwrap();
        let neo = Shared::new(deck::by_id("neo").unwrap(), ours.into()).unwrap();
        let (mut keys, mut dials) = (Vec::new(), Vec::new());
        let mut told = |states: [u8; 10]| -> Vec<(i32, i32)> {
            let events = neo.read_input(&[&[1, 0, 10, 0], states.as_slice()].concat(), &mut keys, &mut dials);
            events.iter().map(|event| (event.key, event.value)).collect()
        };
        assert_eq!(told([1, 0, 0, 0, 0, 0, 0, 0, 0, 1]), [(0, 0), (9, 1)]);
        assert_eq!(told([0, 0, 0, 0, 0, 0, 0, 0, 1, 0]), [(0, 0), (8, -1)]); // letting go of a point does nothing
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
