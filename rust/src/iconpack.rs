// SPDX-License-Identifier: GPL-3.0-or-later
//! Reads *.streamDeckIconPack files. They stay as they are and are never unpacked, so nothing in
//! them can end up in a wrong place. See docs/icon-packs.md for the format.

use std::collections::HashMap;
use std::fs::{self, File};
use std::io::{self, BufReader};
use std::path::Path;

use serde_json::Value;

use crate::archive::{self, Problem};
use crate::files;
use crate::json::{self, Lenient};

pub const SUFFIX: &str = ".streamDeckIconPack";
const FOLDER: &str = ".sdIconPack";
const PICTURES: [&str; 6] = [".svg", ".png", ".jpg", ".jpeg", ".gif", ".webp"];
const MAX_ENTRIES: usize = 100_000;
const MAX_LIST_SIZE: u64 = 64 * 1024 * 1024;
const MAX_ICON_SIZE: u64 = 32 * 1024 * 1024;

pub struct Icon {
    pub name: String,
    /// What a search looks through, in lower case.
    pub words: String,
    entry: usize,
}

pub struct IconPack {
    /// Tells it from others, such as com.example.icons.
    pub id: String,
    pub name: String,
    pub author: String,
    pub version: String,
    pub icons: Vec<Icon>,
    zip: zip::ZipArchive<BufReader<File>>,
}

fn invalid(text: &str) -> Problem {
    Problem::Unreadable(text.to_owned())
}

impl IconPack {
    pub fn open(file: &Path) -> Result<Self, Problem> {
        let mut zip = zip::ZipArchive::new(BufReader::new(File::open(file)?))?;
        if zip.len() > MAX_ENTRIES {
            return Err(Problem::Unsafe("Too many files".to_owned()));
        }
        let mut folder = String::new();
        let mut entries = HashMap::new(); // by the name inside the folder, without regard to case
        for index in 0..zip.len() {
            let name = zip.by_index_raw(index)?.name()?.replace('\\', "/");
            let Some((top, inside)) = name.split_once('/').filter(|(top, _)| files::has_suffix(top, &[FOLDER])) else {
                continue;
            };
            if !folder.is_empty() && folder != top {
                return Err(invalid("There must be only one folder ending in .sdIconPack"));
            }
            top.clone_into(&mut folder);
            if !inside.is_empty() && !inside.ends_with('/') {
                entries.insert(inside.to_lowercase(), (index, inside.to_owned()));
            }
        }
        let id = files::strip_suffix(&folder, FOLDER).unwrap_or_default().to_owned();
        if id.is_empty() || id.starts_with('.') || id.contains('\0') || id.len() > 200 {
            return Err(invalid("There must be a folder ending in .sdIconPack"));
        }

        let mut read = |name: &str| match entries.get(name) {
            Some((index, _)) => content(&mut zip, *index, MAX_LIST_SIZE),
            None => Ok(Vec::new()),
        };
        let manifest = read("manifest.json")?;
        if manifest.starts_with(b"ELGATO") {
            return Err(Problem::Stopped("The pack is encrypted".to_owned()));
        }
        let manifest = json::parse_object(without_mark(&manifest));
        let list: Value = serde_json::from_slice(without_mark(&read("icons.json")?)).unwrap_or_default();

        let mut icons = Vec::new();
        for icon in list.as_array().into_iter().flatten() {
            let path = icon.string("path").replace('\\', "/").to_lowercase();
            let path = path.trim_start_matches("./").trim_start_matches('/');
            let Some((entry, file)) = entries.get(&format!("icons/{path}")).or_else(|| entries.get(path)) else {
                continue;
            };
            if files::has_suffix(file, &PICTURES) {
                let tags: Vec<&str> = icon.list("tags").iter().filter_map(Value::as_str).collect();
                icons.push(new_icon(&icon.string("name"), file, &tags, *entry));
            }
        }
        if icons.is_empty() {
            // Without a usable list, the names of the files have to do.
            icons = entries
                .values()
                .filter(|(_, file)| file.to_lowercase().starts_with("icons/") && files::has_suffix(file, &PICTURES))
                .map(|(entry, file)| new_icon("", file, &[], *entry))
                .collect();
            icons.sort_by(|a, b| a.words.cmp(&b.words));
        }
        if icons.is_empty() {
            return Err(invalid("There are no icons in it"));
        }
        let name = Some(manifest.string("Name").trim().to_owned()).filter(|name| !name.is_empty()).unwrap_or_else(|| id.clone());
        Ok(Self { name, author: manifest.string("Author"), version: manifest.string("Version"), id, icons, zip })
    }

    /// The picture file. Empty if it is damaged or absurdly large.
    pub fn data(&mut self, icon: usize) -> Vec<u8> {
        self.icons.get(icon).map(|icon| icon.entry).and_then(|entry| content(&mut self.zip, entry, MAX_ICON_SIZE).ok()).unwrap_or_default()
    }

    /// Numbers of the icons that have all words of @p text somewhere.
    pub fn search(&self, text: &str) -> Vec<usize> {
        let text = text.to_lowercase();
        let words: Vec<&str> = text.split_whitespace().collect();
        let matching = self.icons.iter().enumerate().filter(|(_, icon)| words.iter().all(|word| icon.words.contains(word)));
        // What is called like that comes before what only has something to do with it.
        let (mut first, rest): (Vec<_>, Vec<_>) =
            matching.map(|(index, icon)| (index, icon.name.to_lowercase())).partition(|(_, name)| words.iter().all(|word| name.contains(word)));
        first.extend(rest);
        first.into_iter().map(|(index, _)| index).collect()
    }
}

fn new_icon(name: &str, file: &str, tags: &[&str], entry: usize) -> Icon {
    let stem = file.rsplit('/').next().unwrap_or(file);
    let stem = stem.rsplit_once('.').map_or(stem, |(stem, _)| stem);
    let name = if name.trim().is_empty() { stem.replace(['-', '_'], " ") } else { name.trim().to_owned() };
    Icon { words: format!("{name} {stem} {}", tags.join(" ")).to_lowercase(), name, entry }
}

fn without_mark(text: &[u8]) -> &[u8] {
    text.strip_prefix(b"\xef\xbb\xbf").unwrap_or(text)
}

fn content(zip: &mut zip::ZipArchive<BufReader<File>>, index: usize, limit: u64) -> Result<Vec<u8>, Problem> {
    let mut entry = zip.by_index(index)?;
    let data = archive::read_up_to(&mut entry, limit + 1)?;
    if data.len() as u64 > limit { Err(Problem::Unsafe("Too large".to_owned())) } else { Ok(data) }
}

fn place(folder: &Path, id: &str) -> std::path::PathBuf {
    folder.join(format!("{id}{SUFFIX}"))
}

/// Puts a copy of @p file into @p folder, where it replaces an older version. Returns its ID.
pub fn install(file: &Path, folder: &Path) -> Result<String, Problem> {
    let id = IconPack::open(file)?.id;
    fs::create_dir_all(folder)?;
    let mut copy = tempfile::Builder::new().prefix(".installing-").tempfile_in(folder)?;
    io::copy(&mut File::open(file)?, &mut copy)?;
    // The file may have changed in the meantime.
    if IconPack::open(copy.path())?.id != id {
        return Err(invalid("The file has changed"));
    }
    copy.persist(place(folder, &id)).map_err(|error| error.error)?;
    Ok(id)
}

pub fn remove(folder: &Path, id: &str) -> bool {
    !id.contains('/') && fs::remove_file(place(folder, id)).is_ok()
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used, clippy::indexing_slicing)]
    use super::*;
    use std::io::Write;
    use zip::write::SimpleFileOptions;

    fn pack(folder: &Path, files: &[(&str, &str)]) -> std::path::PathBuf {
        let path = folder.join("test.streamDeckIconPack");
        let mut zip = zip::ZipWriter::new(File::create(&path).unwrap());
        for (name, content) in files {
            zip.start_file(*name, SimpleFileOptions::default()).unwrap();
            zip.write_all(content.as_bytes()).unwrap();
        }
        zip.finish().unwrap();
        path
    }

    #[test]
    fn reads_what_is_there() {
        let folder = tempfile::tempdir().unwrap();
        let list = r#"[{"path":"Bike.svg","name":"Bike","tags":["travel","sport"]},{"path":"sub\\car.png","name":" ","tags":null},
            {"path":"gone.svg","name":"Gone"},{"path":"../manifest.json","name":"Trick"},{"path":"../../../etc/passwd.svg","name":"Trick"},7]"#;
        let file = pack(
            folder.path(),
            &[
                ("org.a.sdIconPack/manifest.json", "\u{feff}{\"Name\":\"Mine\",\"Author\":\"Me\",\"Version\":\"1.0\",\"URL\":\"javascript:x\"}"),
                ("org.a.sdIconPack/icons.json", list),
                ("org.a.sdIconPack/icons/bike.svg", "<svg/>"),
                ("org.a.sdIconPack/icons/sub/car.png", "a car"),
                ("org.a.sdIconPack/icons/bike.png", "a preview"),
            ],
        );
        let mut pack = IconPack::open(&file).unwrap();
        assert_eq!((pack.id.as_str(), pack.author.as_str()), ("org.a", "Me"));
        assert_eq!(pack.icons.iter().map(|icon| icon.name.as_str()).collect::<Vec<_>>(), ["Bike", "car"]);
        assert_eq!((pack.data(1), pack.data(2)), (b"a car".to_vec(), Vec::new()));
        assert_eq!((pack.search("SPORT tra"), pack.search("nothing"), pack.search(" ")), (vec![0], vec![], vec![0, 1]));
    }

    #[test]
    fn manages_without_a_list() {
        let folder = tempfile::tempdir().unwrap();
        for list in ["", "{", "[]"] {
            let file = pack(
                folder.path(),
                &[("b.sdIconPack/icons.json", list), ("b.sdIconPack/icons/zoom-out.png", "z"), ("b.sdIconPack/icons/add.png", "a"), ("b.sdIconPack/icons/x.txt", "")],
            );
            let pack = IconPack::open(&file).unwrap();
            assert_eq!(pack.name, "b");
            assert_eq!(pack.icons.iter().map(|icon| icon.name.as_str()).collect::<Vec<_>>(), ["add", "zoom out"]);
        }
    }

    #[test]
    fn refuses_what_is_none() {
        let folder = tempfile::tempdir().unwrap();
        let icon = ("a.sdIconPack/icons/a.png", "a");
        for files in [
            &[("a/icons/a.png", "a")][..],
            &[icon, ("b.sdIconPack/icons/a.png", "a")],
            &[("a.sdIconPack/manifest.json", "{}")],
            &[(".sdIconPack/icons/a.png", "a")],
            &[("..sdIconPack/icons/a.png", "a")],
        ] {
            assert!(matches!(IconPack::open(&pack(folder.path(), files)), Err(Problem::Unreadable(_))), "{files:?}");
        }
        assert!(matches!(IconPack::open(&pack(folder.path(), &[icon, ("a.sdIconPack/manifest.json", "ELGATO...")])), Err(Problem::Stopped(_))));
        fs::write(folder.path().join("text"), "no zip").unwrap();
        assert!(IconPack::open(&folder.path().join("text")).is_err());
    }

    #[test]
    fn comes_and_goes() {
        let folder = tempfile::tempdir().unwrap();
        let packs = folder.path().join("packs");
        let version =
            |number: &str| pack(folder.path(), &[("a.b.sdIconPack/manifest.json", &format!("{{\"Version\":\"{number}\"}}")), ("a.b.sdIconPack/icons/a.png", "a")]);
        for number in ["1", "2"] {
            assert_eq!(install(&version(number), &packs).unwrap(), "a.b");
            let names: Vec<_> = fs::read_dir(&packs).unwrap().map(|entry| entry.unwrap().file_name()).collect();
            assert_eq!(names, ["a.b.streamDeckIconPack"]);
            assert_eq!(IconPack::open(&place(&packs, "a.b")).unwrap().version, number);
        }
        assert!(!remove(&packs, "../text") && remove(&packs, "a.b") && !remove(&packs, "a.b"));
    }

    /// The one that comes with the app.
    #[test]
    fn bundled() {
        let mut pack = IconPack::open(Path::new("../data/iconpacks/io.tabler.icons.streamDeckIconPack")).unwrap();
        assert!(pack.icons.len() > 5000);
        let found = pack.search("microphone off");
        let icon = String::from_utf8(pack.data(found[0])).unwrap();
        assert!(icon.starts_with("<svg") && !icon.contains("currentColor"));
    }
}
