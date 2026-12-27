// SPDX-License-Identifier: GPL-3.0-or-later
//! What the models of the Stream Deck are like, and how to talk to each. Pure functions, no I/O.
//! See docs/protocol.md; all integers are little-endian.

use crate::model::FIRST_DIAL;
pub use crate::model::INFO_BAR;

pub const INPUT_REPORT_SIZE: usize = 512;
const OUTPUT_REPORT_SIZE: usize = 1024;
const JPEG_QUALITY: u8 = 92;

/// The part of the strip that belongs to one dial.
pub const DIAL_WIDTH: usize = 200;
pub const DIAL_HEIGHT: usize = 100;

/// How a picture has to be turned before it is sent.
#[derive(Clone, Copy, Debug, PartialEq)]
enum Turn {
    None,
    Half,
    /// A quarter against the clock.
    Left,
    /// Rows become columns.
    Transposed,
}

#[derive(Clone, Copy, Debug, PartialEq)]
enum Protocol {
    Modern,
    /// Of the first Stream Deck, which counts the keys from the right.
    Original,
    Mini,
}

#[derive(Debug)]
pub struct Model {
    /// USB product IDs. The first one stands for all of them.
    products: &'static [u16],
    /// For the command line, and for the ID of a virtual deck.
    pub id: &'static str,
    pub name: &'static str,
    /// The number that plugins know the type by.
    pub kind: i32,
    /// Elgato's name of it in profiles.
    pub part: &'static str,
    pub columns: i32,
    pub rows: i32,
    /// 0 if there is nothing to see on the keys.
    pub key_pixels: usize,
    /// The one screen behind all keys, or their pictures side by side if they are apart.
    pub screen: (usize, usize),
    pub dials: i32,
    pub info_bar: (usize, usize),
    /// Places without a picture that turn the page. They follow the keys in reports.
    points: usize,
    turn: Turn,
    protocol: Protocol,
}

const MODELS: &[Model] = &[
    Model {
        products: &[0x006c, 0x008f, 0x00ba],
        id: "xl",
        name: "Stream Deck XL",
        kind: 2,
        part: "20GAT9901",
        columns: 8,
        rows: 4,
        key_pixels: 96,
        screen: (1024, 600),
        dials: 0,
        info_bar: (0, 0),
        points: 0,
        turn: Turn::Half,
        protocol: Protocol::Modern,
    },
    Model {
        products: &[0x0080, 0x006d, 0x00a5, 0x00b9],
        id: "mk2",
        name: "Stream Deck MK.2",
        kind: 0,
        part: "20GBA9901",
        columns: 5,
        rows: 3,
        key_pixels: 72,
        screen: (480, 272),
        dials: 0,
        info_bar: (0, 0),
        points: 0,
        turn: Turn::Half,
        protocol: Protocol::Modern,
    },
    Model {
        products: &[0x0060],
        id: "original",
        name: "Stream Deck",
        kind: 0,
        part: "20GAA9901",
        columns: 5,
        rows: 3,
        key_pixels: 72,
        screen: (360, 216),
        dials: 0,
        info_bar: (0, 0),
        points: 0,
        turn: Turn::Half,
        protocol: Protocol::Original,
    },
    Model {
        products: &[0x0063, 0x0090, 0x00b3, 0x00b8],
        id: "mini",
        name: "Stream Deck Mini",
        kind: 1,
        part: "20GAI9901",
        columns: 3,
        rows: 2,
        key_pixels: 80,
        screen: (240, 160),
        dials: 0,
        info_bar: (0, 0),
        points: 0,
        turn: Turn::Transposed,
        protocol: Protocol::Mini,
    },
    Model {
        products: &[0x0084],
        id: "plus",
        name: "Stream Deck +",
        kind: 7,
        part: "20GBD9901",
        columns: 4,
        rows: 2,
        key_pixels: 120,
        screen: (800, 480),
        dials: 4,
        info_bar: (0, 0),
        points: 0,
        turn: Turn::None,
        protocol: Protocol::Modern,
    },
    Model {
        products: &[0x00c6],
        id: "plus-xl",
        name: "Stream Deck + XL",
        kind: 13,
        part: "",
        columns: 9,
        rows: 4,
        key_pixels: 112,
        screen: (1280, 800),
        dials: 6,
        info_bar: (0, 0),
        points: 0,
        turn: Turn::Left,
        protocol: Protocol::Modern,
    },
    Model {
        products: &[0x009a],
        id: "neo",
        name: "Stream Deck Neo",
        kind: 9,
        part: "20GBJ9901",
        columns: 4,
        rows: 2,
        key_pixels: 96,
        screen: (480, 320),
        dials: 0,
        info_bar: (248, 58),
        points: 2,
        turn: Turn::Half,
        protocol: Protocol::Modern,
    },
    Model {
        products: &[0x0086],
        id: "pedal",
        name: "Stream Deck Pedal",
        kind: 5,
        part: "20GBF9901",
        columns: 3,
        rows: 1,
        key_pixels: 0,
        screen: (0, 0),
        dials: 0,
        info_bar: (0, 0),
        points: 0,
        turn: Turn::None,
        protocol: Protocol::Modern,
    },
];

pub fn models() -> &'static [Model] {
    MODELS
}

pub fn by_id(id: &str) -> Option<&'static Model> {
    MODELS.iter().find(|model| model.id == id)
}

/// The USB vendor ID of Elgato.
pub const VENDOR: u16 = 0x0fd9;

pub fn by_product(product: u16) -> Option<&'static Model> {
    MODELS.iter().find(|model| model.products.contains(&product))
}

/// The model and product ID in what the Linux kernel says about a device, if it is a deck of ours.
#[cfg(any(test, target_os = "linux"))]
pub fn identify(uevent: &str) -> Option<(&'static Model, u16)> {
    let id = uevent.lines().find_map(|line| line.strip_prefix("HID_ID="))?;
    let mut parts = id.split(':').skip(1).map(|part| u32::from_str_radix(part, 16).ok());
    let (vendor, product) = (parts.next()??, parts.next()??);
    let product = u16::try_from(product).ok().filter(|_| vendor == u32::from(VENDOR))?;
    by_product(product).map(|model| (model, product))
}

/// What a deck reports.
#[derive(Debug, PartialEq)]
pub enum Input {
    /// The state of every key, and of the points after them.
    Keys(Vec<bool>),
    Dials(Vec<bool>),
    /// Ticks of every dial, clockwise if above 0.
    Turned(Vec<i8>),
    /// Somebody touched the strip.
    Touched {
        hold: bool,
        x: usize,
        y: usize,
    },
    /// Somebody swiped over it to the left (1, the next page) or right (-1).
    Swiped(i32),
}

/// Turns @p rgb, which has the red, green and blue of every pixel from the top left on.
fn turned(rgb: &[u8], (width, height): (usize, usize), turn: Turn) -> (Vec<u8>, (usize, usize)) {
    let from = |x: usize, y: usize| rgb.get((y * width + x) * 3..).and_then(|pixel| pixel.first_chunk::<3>()).copied().unwrap_or_default();
    match turn {
        Turn::None => (rgb.to_vec(), (width, height)),
        Turn::Half => (rgb.rchunks_exact(3).flatten().copied().collect(), (width, height)),
        Turn::Left => ((0..width).flat_map(|y| (0..height).flat_map(move |x| from(width - 1 - y, x))).collect(), (height, width)),
        Turn::Transposed => ((0..width).flat_map(|y| (0..height).flat_map(move |x| from(y, x))).collect(), (height, width)),
    }
}

fn jpeg(rgb: &[u8], (width, height): (usize, usize)) -> Vec<u8> {
    let mut jpeg = Vec::new();
    let mut encoder = jpeg_encoder::Encoder::new(&mut jpeg, JPEG_QUALITY);
    encoder.set_sampling_factor(jpeg_encoder::SamplingFactor::F_2_2);
    if let Err(error) = encoder.encode(rgb, width as u16, height as u16, jpeg_encoder::ColorType::Rgb) {
        crate::warn(&format!("Cannot encode a picture: {error}"));
        jpeg.clear();
    }
    jpeg
}

/// A BMP file with 24 bits per pixel. The width must be a multiple of 4.
fn bmp(rgb: &[u8], (width, height): (usize, usize)) -> Vec<u8> {
    const HEADER: u32 = 54;
    let size = rgb.len() as u32;
    let mut file = Vec::with_capacity(HEADER as usize + rgb.len());
    file.extend(b"BM");
    for number in [HEADER + size, 0, HEADER, 40, width as u32, height as u32, 1 | 24 << 16, 0, size, 3780, 3780, 0, 0] {
        file.extend(number.to_le_bytes());
    }
    for line in rgb.rchunks_exact(width.max(1) * 3) {
        file.extend(line.as_chunks::<3>().0.iter().flat_map(|[red, green, blue]| [*blue, *green, *red]));
    }
    file
}

/// Splits data into zero-padded reports of @p size bytes with a header for each, which gets the
/// number of the part, its length and whether it is the last one.
fn split<const N: usize>(data: &[u8], size: usize, chunk: usize, header: impl Fn(u16, u16, bool) -> [u8; N]) -> Vec<Vec<u8>> {
    let count = data.len().div_ceil(chunk);
    if count > usize::from(u16::MAX) {
        return Vec::new();
    }
    data.chunks(chunk)
        .enumerate()
        .map(|(index, part)| {
            let mut report = Vec::with_capacity(size);
            report.extend(header(index as u16, part.len() as u16, index + 1 == count));
            report.extend(part);
            report.resize(size, 0);
            report
        })
        .collect()
}

fn image_reports(command: u8, key: u8, jpeg: &[u8]) -> Vec<Vec<u8>> {
    split(jpeg, OUTPUT_REPORT_SIZE, OUTPUT_REPORT_SIZE - 8, |index, length, last| {
        let ([size, more], [low, high]) = (length.to_le_bytes(), index.to_le_bytes());
        [0x02, command, key, u8::from(last), size, more, low, high]
    })
}

/// A picture for a part of the strip.
fn strip_reports(jpeg: &[u8], x: usize, (width, height): (usize, usize)) -> Vec<Vec<u8>> {
    split(jpeg, OUTPUT_REPORT_SIZE, OUTPUT_REPORT_SIZE - 16, |index, length, last| {
        let [[x, x2], [width, width2], [height, height2]] = [x, width, height].map(|value| (value as u16).to_le_bytes());
        let ([size, more], [low, high]) = (length.to_le_bytes(), index.to_le_bytes());
        [0x02, 0x0c, x, x2, 0, 0, width, width2, height, height2, u8::from(last), low, high, size, more, 0]
    })
}

fn padded(start: &[u8], size: usize) -> Vec<u8> {
    let mut report = start.to_vec();
    report.resize(size, 0);
    report
}

impl Model {
    pub fn key_count(&self) -> i32 {
        self.columns * self.rows
    }

    /// Whether every picture for the strip has to cover all of it.
    pub fn has_whole_strip(&self) -> bool {
        self.dials > 0 && self.turn != Turn::None
    }

    pub fn strip_width(&self) -> usize {
        self.dials.max(0) as usize * DIAL_WIDTH
    }

    /// Number that the deck itself gives to a key. It works in both directions.
    fn physical(&self, key: usize) -> usize {
        let columns = self.columns.max(1) as usize;
        if self.protocol == Protocol::Original { key / columns * columns + columns - 1 - key % columns } else { key }
    }

    fn encode(&self, rgb: &[u8], size: (usize, usize)) -> Vec<u8> {
        if rgb.is_empty() || rgb.len() != size.0 * size.1 * 3 {
            return Vec::new();
        }
        let (rgb, size) = turned(rgb, size, self.turn);
        if self.protocol == Protocol::Modern { jpeg(&rgb, size) } else { bmp(&rgb, size) }
    }

    fn key_reports(&self, key: i32, rgb: &[u8]) -> Vec<Vec<u8>> {
        let Some(key) = usize::try_from(key).ok().filter(|_| key < self.key_count()).map(|key| self.physical(key) as u8) else {
            return Vec::new();
        };
        let picture = self.encode(rgb, (self.key_pixels, self.key_pixels));
        let header = |index: u16, last: bool| [0x02, 0x01, index as u8, 0, u8::from(last), key + 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0];
        match self.protocol {
            Protocol::Modern => image_reports(0x07, key, &picture),
            Protocol::Original => split(&picture, 8191, picture.len().div_ceil(2).max(1), |index, _, last| header(index + 1, last)),
            Protocol::Mini => split(&picture, OUTPUT_REPORT_SIZE, OUTPUT_REPORT_SIZE - 16, |index, _, last| header(index, last)),
        }
    }

    /// Shows a picture on a key, above a dial (@p slot is its number) or on the info bar.
    pub fn picture_reports(&self, slot: i32, rgb: &[u8]) -> Vec<Vec<u8>> {
        match slot {
            INFO_BAR => image_reports(0x0b, 0, &self.encode(rgb, self.info_bar)),
            FIRST_DIAL.. if slot - FIRST_DIAL < self.dials && !self.has_whole_strip() => {
                let size = (DIAL_WIDTH, DIAL_HEIGHT);
                strip_reports(&self.encode(rgb, size), (slot - FIRST_DIAL) as usize * DIAL_WIDTH, size)
            }
            _ => self.key_reports(slot, rgb),
        }
    }

    /// The same for all dials at once, on a deck that takes nothing less.
    pub fn whole_strip_reports(&self, rgb: &[u8]) -> Vec<Vec<u8>> {
        let size = (self.strip_width(), DIAL_HEIGHT);
        strip_reports(&self.encode(rgb, size), 0, (size.1, size.0)) // measured as it is built in
    }

    /// Covers everything with a picture.
    pub fn screen_reports(&self, rgb: &[u8]) -> Vec<Vec<u8>> {
        if self.protocol == Protocol::Modern {
            return image_reports(0x08, 0, &self.encode(rgb, self.screen));
        }
        let ((width, height), pixels, columns) = (self.screen, self.key_pixels, self.columns.max(1) as usize);
        if rgb.len() != width * height * 3 {
            return Vec::new();
        }
        let part = |key: usize| -> Vec<u8> {
            let lines = rgb.chunks_exact(width * 3).skip(key / columns * pixels).take(pixels);
            lines.flat_map(|line| line.iter().skip(key % columns * pixels * 3).take(pixels * 3)).copied().collect()
        };
        (0..self.key_count()).flat_map(|key| self.key_reports(key, &part(key as usize))).collect()
    }

    /// Reports that make everything black, and the feature report that does the same if there is one.
    pub fn clear_reports(&self) -> (Vec<Vec<u8>>, Option<Vec<u8>>) {
        match self.protocol {
            _ if self.key_pixels == 0 => (Vec::new(), None),
            Protocol::Modern => (Vec::new(), Some(padded(&[0x03, 0x05], 32))),
            _ => (self.screen_reports(&vec![0; self.screen.0 * self.screen.1 * 3]), None),
        }
    }

    pub fn brightness_report(&self, percent: i32) -> Option<Vec<u8>> {
        let percent = percent.clamp(0, 100) as u8;
        match self.protocol {
            _ if self.key_pixels == 0 => None,
            Protocol::Modern => Some(padded(&[0x03, 0x08, percent], 32)),
            _ => Some(padded(&[0x05, 0x55, 0xaa, 0xd1, 0x01, percent], 17)),
        }
    }

    pub fn show_logo_report(&self) -> Option<Vec<u8>> {
        match self.protocol {
            _ if self.key_pixels == 0 => None,
            Protocol::Modern => Some(padded(&[0x03, 0x02], 32)),
            _ => Some(padded(&[0x0b, 0x63], 17)),
        }
    }

    /// Number and size of the reports with the serial number and the version of the firmware.
    pub fn about_reports(&self, product: u16) -> [(u8, usize); 2] {
        match (self.protocol, product) {
            (Protocol::Modern, _) => [(0x06, 32), (0x05, 32)],
            (_, 0x0060 | 0x0063) => [(0x03, 17), (0x04, 17)],
            (_, 0x00b8) => [(0x03, 32), (0xa1, 17)],
            _ => [(0x03, 32), (0x04, 17)],
        }
    }

    pub fn parse_serial(&self, report: &[u8]) -> String {
        match (self.protocol, report) {
            (Protocol::Modern, [0x06, length, text @ ..]) => latin1(text.get(..usize::from(*length)).unwrap_or(text)),
            (Protocol::Original | Protocol::Mini, [0x03, _, _, _, _, text @ ..]) => latin1(text),
            _ => String::new(),
        }
    }

    pub fn parse_firmware(&self, report: &[u8]) -> String {
        report.get(if self.protocol == Protocol::Modern { 6..14 } else { 5..13 }).map(latin1).unwrap_or_default()
    }

    /// Returns nothing for reports that are not known, too short or for another model.
    pub fn parse_input(&self, report: &[u8]) -> Option<Input> {
        let keys = self.key_count() as usize;
        if self.protocol != Protocol::Modern {
            let [0x01, states @ ..] = report else {
                return None;
            };
            return (0..keys).map(|key| states.get(self.physical(key)).map(|state| *state != 0)).collect::<Option<_>>().map(Input::Keys);
        }
        let [0x01, command, low, high, data @ ..] = report else {
            return None;
        };
        let dials = self.dials.max(0) as usize;
        let number = |at: usize| data.get(at..).and_then(|bytes| bytes.first_chunk()).map(|bytes| usize::from(u16::from_le_bytes(*bytes)));
        match command {
            0x00 => {
                let wanted = keys + self.points;
                let count = usize::from(u16::from_le_bytes([*low, *high]));
                (count == wanted).then(|| data.get(..wanted))?.map(|states| Input::Keys(states.iter().map(|state| *state != 0).collect()))
            }
            0x03 if dials > 0 => {
                let (kind, states) = data.split_first()?;
                let states = states.get(..dials)?;
                match kind {
                    0 => Some(Input::Dials(states.iter().map(|state| *state != 0).collect())),
                    1 => Some(Input::Turned(states.iter().map(|ticks| ticks.cast_signed()).collect())),
                    _ => None,
                }
            }
            0x02 if dials > 0 => match data.first()? {
                kind @ (1 | 2) => Some(Input::Touched { hold: *kind == 2, x: number(2)?, y: number(4)? }),
                3 => Some(Input::Swiped(if number(6)? < number(2)? { 1 } else { -1 })),
                _ => None,
            },
            _ => None,
        }
    }
}

/// Text that ends at the first NUL.
fn latin1(bytes: &[u8]) -> String {
    bytes.iter().take_while(|byte| **byte != 0).map(|byte| char::from(*byte)).collect()
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used, clippy::indexing_slicing)]
    use super::*;
    use sha2::{Digest, Sha256};

    fn model(id: &str) -> &'static Model {
        by_id(id).unwrap()
    }

    fn picture(width: usize, height: usize) -> Vec<u8> {
        let pixel = |x: usize, y: usize| [(x * 255 / width) as u8, (y * 255 / height) as u8, if x < width / 3 { 200 } else { 20 }];
        (0..height).flat_map(|y| (0..width).flat_map(move |x| pixel(x, y))).collect()
    }

    fn hash(reports: Vec<Vec<u8>>) -> String {
        Sha256::digest(reports.concat()).iter().map(|byte| format!("{byte:02x}")).collect()
    }

    /// The hashes come from the version that only knew this model and was tried on a real one.
    #[test]
    fn the_xl_gets_what_it_always_got() {
        let xl = model("xl");
        assert_eq!(hash(xl.picture_reports(5, &picture(96, 96))), "de59cf1402e02b4e8f73107de3028f19b3a9920c171ce8a62f4f66e13b4bc1ad");
        assert_eq!(hash(xl.screen_reports(&picture(1024, 600))), "f5493c336c0a7e71883382a8d28172d91693224524167dd88c98939610076dd3");
        let features = vec![xl.brightness_report(50).unwrap(), xl.show_logo_report().unwrap(), xl.clear_reports().1.unwrap()];
        assert_eq!(hash(features), "7f0494dbfae8687149c4d024666445ea743d19969fa858ea823d8102b3f4cf4a");
        assert_eq!(xl.brightness_report(900).unwrap()[..3], [3, 8, 100]);
        assert_eq!(xl.brightness_report(-1).unwrap()[..3], [3, 8, 0]);
        assert_eq!(xl.about_reports(0x6c), [(6, 32), (5, 32)]);
        assert!(xl.picture_reports(32, &picture(96, 96)).is_empty());
        assert!(xl.picture_reports(-1, &picture(96, 96)).is_empty());
        assert!(xl.picture_reports(FIRST_DIAL, &picture(200, 100)).is_empty());
        assert!(xl.picture_reports(0, &[]).is_empty());
        assert!(xl.screen_reports(&picture(96, 96)).is_empty());
    }

    #[test]
    fn splits_a_picture() {
        let data: Vec<u8> = (0..2500).map(|index| (index % 251) as u8).collect();
        let reports = image_reports(7, 5, &data);
        assert_eq!(reports.len(), 3);
        assert!(reports.iter().all(|report| report.len() == 1024));
        assert_eq!(reports[0][..8], [2, 7, 5, 0, 0xf8, 3, 0, 0]);
        assert_eq!(reports[1][..8], [2, 7, 5, 0, 0xf8, 3, 1, 0]);
        assert_eq!(reports[2][..8], [2, 7, 5, 1, 0xd4, 1, 2, 0]); // 468 bytes are left
        assert_eq!(reports.iter().flat_map(|report| report[8..].to_vec()).take(2500).collect::<Vec<_>>(), data);
        assert!(reports[2][8 + 468..].iter().all(|byte| *byte == 0));
        let exact = image_reports(7, 0, &[1; 1016]);
        assert_eq!((exact.len(), exact[0][3]), (1, 1));

        let strip = strip_reports(&[1; 1500], 400, (200, 100));
        assert_eq!(strip[0][..16], [2, 12, 0x90, 1, 0, 0, 200, 0, 100, 0, 0, 0, 0, 0xf0, 3, 0]);
        assert_eq!(strip[1][..16], [2, 12, 0x90, 1, 0, 0, 200, 0, 100, 0, 1, 1, 0, 0xec, 1, 0]);
    }

    #[test]
    fn reads_keys_of_the_xl() {
        let mut report = vec![0; 512];
        report[..4].copy_from_slice(&[1, 0, 32, 0]);
        report[4 + 31] = 1;
        let Some(Input::Keys(keys)) = model("xl").parse_input(&report) else { panic!() };
        assert_eq!((keys.len(), keys.iter().position(|key| *key)), (32, Some(31)));
        assert_eq!(keys.iter().filter(|key| **key).count(), 1);
        for bad in [&report[..10], &[1, 2], &[], &[1, 3, 5, 0, 1, 1, 0, 0, 0, 0, 0]] {
            assert_eq!(model("xl").parse_input(bad), None);
        }
        let mut serial = [0; 32];
        serial[..14].copy_from_slice(b"\x06\x0cAB12C3D45678");
        assert_eq!(model("xl").parse_serial(&serial), "AB12C3D45678");
        assert_eq!(model("xl").parse_serial(&[]), "");
    }

    #[test]
    fn turns_pictures() {
        // a b c
        // d e f
        let rgb: Vec<u8> = b"abcdef".iter().flat_map(|letter| [*letter; 3]).collect();
        let turn = |turn| {
            let (rgb, size) = turned(&rgb, (3, 2), turn);
            (rgb.iter().step_by(3).map(|byte| char::from(*byte)).collect::<String>(), size)
        };
        assert_eq!(turn(Turn::None), ("abcdef".into(), (3, 2)));
        assert_eq!(turn(Turn::Half), ("fedcba".into(), (3, 2)));
        assert_eq!(turn(Turn::Left), ("cfbead".into(), (2, 3)));
        assert_eq!(turn(Turn::Transposed), ("adbecf".into(), (2, 3)));
    }

    #[test]
    fn talks_to_the_old_ones() {
        let mini = model("mini");
        let reports = mini.picture_reports(5, &picture(80, 80));
        assert_eq!(reports.len(), (80 * 80 * 3 + 54_usize).div_ceil(1008));
        assert!(reports.iter().all(|report| report.len() == 1024));
        assert_eq!(reports[0][..8], [2, 1, 0, 0, 0, 6, 0, 0]);
        assert_eq!(reports[0][16..18], *b"BM");
        assert_eq!(reports.last().unwrap()[..8], [2, 1, 19, 0, 1, 6, 0, 0]);
        assert_eq!(mini.brightness_report(70).unwrap(), padded(&[5, 0x55, 0xaa, 0xd1, 1, 70], 17));
        assert_eq!(mini.show_logo_report().unwrap(), padded(&[0x0b, 0x63], 17));
        assert_eq!(mini.parse_input(&[1, 0, 1, 0, 0, 0, 0, 0]), Some(Input::Keys(vec![false, true, false, false, false, false])));
        assert_eq!(mini.parse_serial(b"\x03\0\0\0\0BL01\0\0"), "BL01");
        // Without a screen behind the keys, each gets its part.
        assert_eq!(mini.clear_reports().0.len(), 6 * 20);

        let original = model("original");
        let reports = original.picture_reports(0, &picture(72, 72)); // counted from the right
        assert_eq!(reports.iter().map(Vec::len).collect::<Vec<_>>(), [8191, 8191]);
        assert_eq!(reports[0][..6], [2, 1, 1, 0, 0, 5]);
        assert_eq!(reports[1][..6], [2, 1, 2, 0, 1, 5]);
        let mut report = [0; 17];
        report[..2].copy_from_slice(&[1, 1]);
        let Some(Input::Keys(keys)) = original.parse_input(&report) else { panic!() };
        assert_eq!(keys.iter().position(|key| *key), Some(4));
        // The part of the last key of a picture is its bottom right corner.
        let (screen, last) = (picture(360, 216), original.key_reports(14, &vec![0; 72 * 72 * 3]).len());
        let reports = original.screen_reports(&screen);
        let corner: Vec<u8> = (144..216).flat_map(|y| screen[(y * 360 + 288) * 3..(y * 360 + 360) * 3].to_vec()).collect();
        assert_eq!(reports[reports.len() - last..], original.key_reports(14, &corner));
    }

    #[test]
    fn writes_bmp_files() {
        let rgb: Vec<u8> = (0..4 * 2 * 3).collect();
        let file = bmp(&rgb, (4, 2));
        assert_eq!(file.len(), 54 + 24);
        assert_eq!(file[..6], [b'B', b'M', 78, 0, 0, 0]);
        assert_eq!((file[10], file[14], file[18], file[22], file[26], file[28]), (54, 40, 4, 2, 1, 24));
        assert_eq!(file[54..57], [14, 13, 12]); // the lower line comes first, and blue
    }

    #[test]
    fn dials_and_strips() {
        let plus = model("plus");
        let report = |start: &[u8]| padded(start, 512);
        assert_eq!(plus.parse_input(&report(&[1, 3, 5, 0, 0, 0, 1, 0, 0])), Some(Input::Dials(vec![false, true, false, false])));
        assert_eq!(plus.parse_input(&report(&[1, 3, 5, 0, 1, 0, 0, 0xfe, 3])), Some(Input::Turned(vec![0, 0, -2, 3])));
        assert_eq!(plus.parse_input(&report(&[1, 2, 14, 0, 1, 0, 0x2c, 1, 50, 0])), Some(Input::Touched { hold: false, x: 300, y: 50 }));
        assert_eq!(plus.parse_input(&report(&[1, 2, 14, 0, 2, 0, 10, 0, 50, 0])), Some(Input::Touched { hold: true, x: 10, y: 50 }));
        assert_eq!(plus.parse_input(&report(&[1, 2, 14, 0, 3, 0, 0x2c, 1, 50, 0, 20, 0, 50, 0])), Some(Input::Swiped(1)));
        assert_eq!(plus.parse_input(&report(&[1, 2, 14, 0, 3, 0, 20, 0, 50, 0, 0x2c, 1, 50, 0])), Some(Input::Swiped(-1)));
        let reports = plus.picture_reports(FIRST_DIAL + 3, &picture(200, 100));
        assert_eq!(reports[0][..10], [2, 12, 0x58, 2, 0, 0, 200, 0, 100, 0]);
        assert!(plus.picture_reports(FIRST_DIAL + 4, &picture(200, 100)).is_empty());

        let large = model("plus-xl");
        assert!(large.has_whole_strip());
        assert_eq!(large.whole_strip_reports(&picture(1200, 100))[0][..10], [2, 12, 0, 0, 0, 0, 100, 0, 0xb0, 4]);

        let neo = model("neo");
        assert_eq!(neo.picture_reports(INFO_BAR, &picture(248, 58))[0][..3], [2, 11, 0]);
        let Some(Input::Keys(keys)) = neo.parse_input(&report(&[1, 0, 10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1])) else { panic!() };
        assert_eq!((keys.len(), keys[9]), (10, true));
    }

    #[test]
    fn a_pedal_has_nothing_to_show() {
        let pedal = model("pedal");
        assert!(pedal.picture_reports(0, &[]).is_empty() && pedal.screen_reports(&[]).is_empty());
        assert_eq!((pedal.clear_reports(), pedal.brightness_report(5), pedal.show_logo_report()), ((Vec::new(), None), None, None));
        assert_eq!(pedal.parse_input(&[1, 0, 3, 0, 0, 1, 0]), Some(Input::Keys(vec![false, true, false])));
    }

    #[test]
    fn knows_the_models() {
        let find = |text: &str| identify(text).map(|(model, product)| (model.id, product));
        assert_eq!(find("DRIVER=hid-generic\nHID_ID=0003:00000FD9:0000006C\nHID_NAME=x"), Some(("xl", 0x6c)));
        assert_eq!(find("HID_ID=0003:00000FD9:000000B9"), Some(("mk2", 0xb9)));
        assert_eq!(find("HID_ID=0003:00000FD9:00000001"), None);
        assert_eq!(find("HID_ID=0003:0000046D:0000006C"), None);
        assert_eq!(find(""), None);
        let rules = std::fs::read_to_string(concat!(env!("CARGO_MANIFEST_DIR"), "/../data/70-kachel.rules")).unwrap();
        for model in models() {
            // Or the lines of a QImage would be longer than their pixels.
            assert!([model.key_pixels, model.screen.0, model.info_bar.0].iter().all(|width| width % 4 == 0));
            for product in model.products {
                assert!(rules.contains(&format!("{product:04x}")), "{product:04x} needs a rule");
            }
        }
    }
}
