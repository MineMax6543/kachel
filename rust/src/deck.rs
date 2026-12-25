// SPDX-License-Identifier: GPL-3.0-or-later
//! Packet layouts of the 32-key Stream Deck family (XL). Pure functions, no I/O.
//! See docs/protocol.md; all integers are little-endian.

pub const COLUMNS: i32 = 8;
pub const ROWS: i32 = 4;
pub const KEY_COUNT: usize = (COLUMNS * ROWS) as usize;
pub const KEY_PIXELS: usize = 96;

/// The one screen behind all keys.
pub const SCREEN_WIDTH: usize = 1024;
pub const SCREEN_HEIGHT: usize = 600;

pub const INPUT_REPORT_SIZE: usize = 512;
pub const FEATURE_REPORT_SIZE: usize = 32;
const OUTPUT_REPORT_SIZE: usize = 1024;
const IMAGE_HEADER_SIZE: usize = 8;
const IMAGE_CHUNK_SIZE: usize = OUTPUT_REPORT_SIZE - IMAGE_HEADER_SIZE;

const JPEG_QUALITY: u8 = 92;

pub type FeatureReport = [u8; FEATURE_REPORT_SIZE];

/// Rotates by 180° as the hardware expects, and encodes as JPEG. @p rgb has the red, green and blue
/// of every pixel, from the top left on. Returns nothing if the picture has the wrong size.
fn encode(rgb: &[u8], width: usize, height: usize) -> Vec<u8> {
    let mut jpeg = Vec::new();
    if rgb.len() == width * height * 3 {
        let rotated: Vec<u8> = rgb.rchunks_exact(3).flatten().copied().collect();
        let mut encoder = jpeg_encoder::Encoder::new(&mut jpeg, JPEG_QUALITY);
        encoder.set_sampling_factor(jpeg_encoder::SamplingFactor::F_2_2);
        if let Err(error) = encoder.encode(&rotated, width as u16, height as u16, jpeg_encoder::ColorType::Rgb) {
            crate::warn(&format!("Cannot encode a picture: {error}"));
            jpeg.clear();
        }
    }
    jpeg
}

pub fn encode_key_image(rgb: &[u8]) -> Vec<u8> {
    encode(rgb, KEY_PIXELS, KEY_PIXELS)
}

/// The same for a picture behind all keys.
pub fn encode_screen_image(rgb: &[u8]) -> Vec<u8> {
    encode(rgb, SCREEN_WIDTH, SCREEN_HEIGHT)
}

/// Splits an encoded JPEG into zero-padded output reports.
fn image_reports(command: u8, key: u8, jpeg: &[u8]) -> Vec<Vec<u8>> {
    let count = jpeg.len().div_ceil(IMAGE_CHUNK_SIZE);
    if count > usize::from(u16::MAX) {
        return Vec::new();
    }
    jpeg.chunks(IMAGE_CHUNK_SIZE)
        .enumerate()
        .map(|(index, chunk)| {
            let last = u8::from(index + 1 == count);
            let [size, index] = [chunk.len(), index].map(|value| (value as u16).to_le_bytes());
            let mut report = Vec::with_capacity(OUTPUT_REPORT_SIZE);
            report.extend([0x02, command, key, last]);
            report.extend(size);
            report.extend(index);
            report.extend(chunk);
            report.resize(OUTPUT_REPORT_SIZE, 0);
            report
        })
        .collect()
}

pub fn key_image_reports(key: usize, jpeg: &[u8]) -> Vec<Vec<u8>> {
    if key < KEY_COUNT { image_reports(0x07, key as u8, jpeg) } else { Vec::new() }
}

pub fn screen_image_reports(jpeg: &[u8]) -> Vec<Vec<u8>> {
    image_reports(0x08, 0, jpeg)
}

fn feature_report(start: [u8; 5]) -> FeatureReport {
    let mut report = [0; FEATURE_REPORT_SIZE];
    for (to, from) in report.iter_mut().zip(start) {
        *to = from;
    }
    report
}

pub fn brightness_report(percent: i32) -> FeatureReport {
    feature_report([0x03, 0x08, percent.clamp(0, 100) as u8, 0, 0])
}

pub fn show_logo_report() -> FeatureReport {
    feature_report([0x03, 0x02, 0, 0, 0])
}

/// Fills the whole screen with black.
pub fn clear_report() -> FeatureReport {
    feature_report([0x03, 0x05, 0, 0, 0])
}

/// Returns the state of every key, or nothing if this is not a key report.
pub fn parse_key_report(report: &[u8]) -> Option<Vec<bool>> {
    let [0x01, 0x00, low, high, keys @ ..] = report else {
        return None;
    };
    let count = usize::from(u16::from_le_bytes([*low, *high]));
    (count == KEY_COUNT).then(|| keys.get(..count))?.map(|keys| keys.iter().map(|key| *key != 0).collect())
}

/// Text that ends at the first NUL.
fn latin1(bytes: &[u8]) -> String {
    bytes.iter().take_while(|byte| **byte != 0).map(|byte| char::from(*byte)).collect()
}

pub fn parse_serial(report: &[u8]) -> String {
    match report {
        [0x06, length, text @ ..] => latin1(text.get(..usize::from(*length)).unwrap_or(text)),
        _ => String::new(),
    }
}

pub fn parse_firmware(report: &[u8]) -> String {
    report.get(6..14).map(latin1).unwrap_or_default()
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used, clippy::indexing_slicing)]
    use super::*;

    #[test]
    fn splits_a_screen_image() {
        let jpeg: Vec<u8> = (0..2500).map(|index| (index % 251) as u8).collect();
        let reports = screen_image_reports(&jpeg);
        assert_eq!(reports.len(), 3);
        assert!(reports.iter().all(|report| report.len() == 1024));
        assert_eq!(reports[0][..8], [2, 8, 0, 0, 0xf8, 3, 0, 0]);
        assert_eq!(reports[1][..8], [2, 8, 0, 0, 0xf8, 3, 1, 0]);
        assert_eq!(reports[2][..8], [2, 8, 0, 1, 0xd4, 1, 2, 0]); // 468 bytes are left
        let data: Vec<u8> = reports.iter().flat_map(|report| report[8..].to_vec()).take(2500).collect();
        assert_eq!(data, jpeg);
        assert!(screen_image_reports(&[]).is_empty());
    }

    #[test]
    fn encodes_a_screen_image() {
        let jpeg = encode_screen_image(&vec![90; SCREEN_WIDTH * SCREEN_HEIGHT * 3]);
        // The frame header says how large it is.
        let header = jpeg.windows(2).position(|bytes| bytes == [0xff, 0xc0]).unwrap();
        assert_eq!(jpeg[header + 5..header + 9], [2, 0x58, 4, 0]);
        assert!(encode_screen_image(&[0; 96 * 96 * 3]).is_empty());
        assert_eq!(clear_report()[..6], [3, 5, 0, 0, 0, 0]);
    }
}
