// SPDX-License-Identifier: GPL-3.0-or-later
//! Draws SVG pictures, which may come from strangers.

use std::sync::{Arc, OnceLock};

use resvg::tiny_skia::{Pixmap, Transform};
use resvg::usvg::{ImageHrefResolver, Options, Tree, fontdb};

fn fonts() -> Arc<fontdb::Database> {
    static FONTS: OnceLock<Arc<fontdb::Database>> = OnceLock::new();
    let load = || {
        let mut fonts = fontdb::Database::new();
        fonts.load_system_fonts();
        Arc::new(fonts)
    };
    Arc::clone(FONTS.get_or_init(load))
}

/// Red, green, blue and opacity of every pixel. The picture keeps its shape and is in the middle.
pub fn render(svg: &[u8], width: u32, height: u32) -> Option<Vec<u8>> {
    let options = Options {
        fontdb: fonts(),
        // Pictures inside of the file are fine, others on this computer are nobody's business.
        image_href_resolver: ImageHrefResolver { resolve_string: Box::new(|_, _| None), ..ImageHrefResolver::default() },
        ..Options::default()
    };
    let tree = Tree::from_data(svg, &options).ok()?;
    let (size, mut pixels) = (tree.size(), Pixmap::new(width, height)?);
    let scale = (width as f32 / size.width()).min(height as f32 / size.height());
    let place = |room: u32, length: f32| (room as f32 - length * scale) / 2.0;
    let transform = Transform::from_scale(scale, scale).post_translate(place(width, size.width()), place(height, size.height()));
    resvg::render(&tree, transform, &mut pixels.as_mut());
    Some(pixels.take())
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used, clippy::indexing_slicing)]
    use super::*;

    #[test]
    fn draws_in_the_middle() {
        let svg = br##"<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 10 5"><rect width="10" height="5" fill="#ff0000"/></svg>"##;
        let pixels = render(svg, 20, 20).unwrap();
        let at = |x: usize, y: usize| &pixels[(y * 20 + x) * 4..][..4];
        assert_eq!((at(10, 1), at(10, 10), at(10, 18)), (&[0; 4][..], &[255, 0, 0, 255][..], &[0; 4][..]));
        assert!(render(b"<svg", 20, 20).is_none());
        assert!(render(svg, 0, 20).is_none());
    }

    #[test]
    fn opens_no_other_files() {
        let dir = tempfile::tempdir().unwrap();
        let other = dir.path().join("other.svg");
        std::fs::write(&other, r##"<svg xmlns="http://www.w3.org/2000/svg" width="9" height="9"><rect width="9" height="9"/></svg>"##).unwrap();
        let svg = format!(r##"<svg xmlns="http://www.w3.org/2000/svg" width="9" height="9"><image width="9" height="9" href="{}"/></svg>"##, other.display());
        assert!(render(svg.as_bytes(), 9, 9).unwrap().iter().all(|byte| *byte == 0));
    }
}
