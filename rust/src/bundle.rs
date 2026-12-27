// SPDX-License-Identifier: GPL-3.0-or-later
//! Our own file format for one or more profiles with their pictures. Unlike Elgato's, it holds
//! everything that this app knows about a profile. See docs/profile-format.md.

use std::collections::{BTreeMap, HashSet};
use std::fs;
use std::io::{self, Cursor, Write};
use std::path::Path;

use serde_json::json;
use zip::write::SimpleFileOptions;

use crate::archive::{self, Problem};
use crate::elgato::{Import, normal_id};
use crate::files;
use crate::json::{self, Lenient, Object};
use crate::model::{self, Action, Grid, Page, Profile, find_action};
use crate::store::Store;

pub const SUFFIX: &str = ".kachelProfile";
const FORMAT_VERSION: i32 = 1;
const MANIFEST: &str = "kachel.json";
/// How a file refers to a picture that it contains.
const IMAGES: &str = "images/";
const MAX_TOTAL_SIZE: u64 = 512 * 1024 * 1024;

pub fn write(file: &str, profiles: &[&Profile], grid: Grid, actions: &[Action], store: &Store) -> io::Result<()> {
    let mut zip = zip::ZipWriter::new(Cursor::new(Vec::new()));
    let options = SimpleFileOptions::default();
    let mut names = Object::new(); // to tell which plugins are missing on the other side
    let mut images = BTreeMap::new();
    for (index, profile) in profiles.iter().enumerate() {
        let mut profile = (*profile).clone();
        profile.change_instances(|instance| {
            if let Some(action) = find_action(actions, &instance.action) {
                names.insert(instance.action.clone(), action.name.clone().into());
            }
            for look in &mut instance.appearance {
                if let Some(name) = store.image_name(&look.image).filter(|_| Path::new(&look.image).is_file()) {
                    let inside = format!("{IMAGES}{name}");
                    images.insert(inside.clone(), look.image.clone());
                    look.image = inside;
                }
            }
        });
        if let Some(name) = store.image_name(&profile.background).filter(|_| Path::new(&profile.background).is_file()) {
            let inside = format!("{IMAGES}{name}");
            images.insert(inside.clone(), profile.background.clone());
            profile.background = inside;
        }
        zip.start_file(format!("profiles/{index}.json"), options)?;
        zip.write_all(&json::write_pretty(&profile.to_json()))?;
    }
    for (inside, path) in images {
        zip.start_file(inside, options)?;
        zip.write_all(&fs::read(path)?)?;
    }
    let manifest = json!({"format": FORMAT_VERSION, "columns": grid.columns, "rows": grid.rows, "actions": names});
    zip.start_file(MANIFEST, options)?;
    zip.write_all(&json::write_pretty(manifest.as_object().unwrap_or(&Object::new())))?;
    // Keys can contain passwords, so nobody else gets to read it.
    files::write_atomically(Path::new(file), &zip.finish()?.into_inner(), 0o600)
}

/// Reads what the function above wrote, for a deck of this size. The file may come from a
/// stranger, so nothing in it can refer to files on this computer or choose their names.
pub fn read(file: &str, grid: Grid, actions: &[Action], store: &Store) -> Result<Import, Problem> {
    let mut contents = BTreeMap::new();
    archive::read(file, MAX_TOTAL_SIZE, |entry, content| {
        contents.insert(entry.path.join("/"), archive::read_up_to(content, u64::MAX)?);
        Ok(())
    })?;
    let manifest = json::parse_object(contents.get(MANIFEST).map(Vec::as_slice).unwrap_or_default());
    match manifest.int("format") {
        Some(1..=FORMAT_VERSION) => {}
        Some(newer @ FORMAT_VERSION..) => return Err(Problem::Stopped(format!("Format version {newer}"))),
        _ => return Err(Problem::Unreadable("Not a file of this app".to_owned())),
    }
    let source_columns = manifest.int("columns").filter(|count| *count > 0).unwrap_or(grid.columns);
    let names = manifest.object("actions").cloned().unwrap_or_default();

    let mut result = Import::default();
    let mut contexts = HashSet::new();
    while let Some(data) = contents.get(&format!("profiles/{}.json", result.profiles.len())) {
        let Some(mut profile) = Profile::from_json(&json::parse_object(data)) else {
            return Err(Problem::Unreadable(format!("Profile {} is damaged", result.profiles.len())));
        };
        profile.id = Some(normal_id(&profile.id)).filter(|id| !id.is_empty()).unwrap_or_else(model::create_id); // becomes a file name
        let picture = |reference: &str| {
            let name = reference.strip_prefix(IMAGES)?;
            contents.get(reference).map(|data| store.import_image(data, picture_suffix(name)))
        };
        profile.background = picture(&profile.background).unwrap_or_default();
        let all_keys = profile.key_count();
        let mut lost_folders = Vec::new();
        for page in &mut profile.pages {
            for (key, mut instance) in std::mem::take(&mut page.keys) {
                let slot =
                    if model::is_dial(key) { grid.dial(key - model::FIRST_DIAL) } else { grid.key(key.rem_euclid(source_columns), key.div_euclid(source_columns)) };
                let Some(slot) = slot else {
                    if instance.is_folder() {
                        lost_folders.push(instance.settings.string(model::FOLDER_PAGE));
                    }
                    continue;
                };
                instance.change_all(&mut |instance| {
                    if normal_id(&instance.context).is_empty() || !contexts.insert(instance.context.clone()) {
                        instance.context = model::create_id();
                    }
                    for look in &mut instance.appearance {
                        if !look.image.starts_with("icon:") && !look.image.starts_with("data:") {
                            look.image = picture(&look.image).unwrap_or_default();
                        }
                    }
                });
                page.keys.insert(slot, instance);
            }
        }
        for folder in lost_folders {
            if profile.page(&folder).is_some_and(Page::is_folder) {
                profile.remove_page(&folder);
            }
        }
        let kept_keys = profile.key_count();
        result.keys += kept_keys as i32;
        result.outside += (all_keys - kept_keys) as i32;
        profile.change_instances(|instance| {
            if find_action(actions, &instance.action).is_none() {
                let name = Some(names.string(&instance.action)).filter(|name| !name.is_empty()).unwrap_or_else(|| instance.action.clone());
                *result.plugins.entry(name).or_default() += 1;
            }
        });
        result.profiles.push(profile);
    }
    if result.profiles.is_empty() {
        return Err(Problem::Unreadable("No profiles".to_owned()));
    }
    Ok(result)
}

/// The end of a file name, if it looks like one of a picture.
fn picture_suffix(name: &str) -> &str {
    let suffix = archive::suffix(name);
    if suffix.len() <= 5 && suffix.bytes().all(|c| c.is_ascii_alphanumeric()) { suffix } else { "png" }
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used, clippy::indexing_slicing)]
    use super::*;
    use crate::controller::{Controller, Deck};
    use crate::model::{Instance, ProfileOptions};
    use serde_json::Value;

    const GRID: Grid = Grid { columns: 8, rows: 4, dials: 0 };

    fn controller(root: &Path) -> Controller {
        let store = Store::new(&files::text(root));
        let profiles = store.load_all("D");
        let action = |uuid: &str| Action { uuid: uuid.into(), name: format!("Name of {uuid}"), ..Action::default() };
        let actions = [model::FOLDER, model::BACK, model::SWITCH_PROFILE, "plugin.a"].map(action).to_vec();
        Controller::new(Deck { id: "D".into(), part: String::new(), grid: GRID }, store, profiles, actions, "Default")
    }

    fn key(action: &str, setting: &str, value: &str) -> Instance {
        let mut instance = Instance::new(action, None);
        instance.settings.insert(setting.into(), Value::String(value.into()));
        instance
    }

    /// Two profiles that point to each other. The first has a folder in a folder and a picture.
    fn sample(store: &Store) -> Vec<Profile> {
        let (mut one, mut two) = (Profile::new("One"), Profile::new("Two"));
        let first = one.pages[0].id.clone();
        let mut outer = Page::new(&first);
        let mut inner = Page::new(&outer.id);
        one.pages[0].keys.insert(31, key(model::FOLDER, model::FOLDER_PAGE, &outer.id));
        outer.keys.insert(1, key(model::FOLDER, model::FOLDER_PAGE, &inner.id));
        let mut picture = key("plugin.a", "x", "y");
        picture.appearance[0].image = store.import_image(b"a picture", "png");
        let mut multi = Instance::new(model::MULTI_SWITCH, None);
        multi.steps = vec![Instance { lane: 1, ..picture.clone() }];
        multi.renew();
        inner.keys.insert(3, multi);
        inner.keys.insert(2, picture);
        one.pages.extend([outer, inner]);
        one.pages[0].keys.insert(3, key(model::SWITCH_PROFILE, model::TARGET_PROFILE, &two.id));
        two.pages[0].keys.insert(4, key(model::SWITCH_PROFILE, model::TARGET_PROFILE, &one.id));
        one.apps = vec!["app".into()];
        one.options = ProfileOptions { carousel: false, resume: true, page_keys: false, last_page_key: true, brightness: 30 };
        one.background = store.import_image(b"a landscape", "jpg");
        vec![one, two]
    }

    /// Follows the folders of the first profile and returns its innermost key.
    fn innermost(profile: &Profile) -> &Instance {
        let outer = profile.page(&profile.pages[0].keys[&31].settings.string(model::FOLDER_PAGE)).unwrap();
        assert_eq!(outer.parent, profile.pages[0].id);
        let inner = profile.page(&outer.keys[&1].settings.string(model::FOLDER_PAGE)).unwrap();
        assert_eq!(inner.parent, outer.id);
        &inner.keys[&2]
    }

    fn unique_contexts(controller: &Controller) -> bool {
        let mut seen = HashSet::new();
        controller.profiles().iter().flat_map(Profile::contexts).all(|context| seen.insert(context))
    }

    #[test]
    fn goes_out_and_comes_back() {
        let (here, there) = (tempfile::tempdir().unwrap(), tempfile::tempdir().unwrap());
        let file = files::text(&here.path().join("a.kachelProfile"));
        let mut from = controller(here.path());
        let original = sample(&Store::new(&files::text(here.path())));
        let ids = from.import_profiles(original.clone());
        assert_eq!(ids, [original[0].id.clone(), original[1].id.clone()]);
        from.export_profiles(&ids, &file).unwrap();
        #[cfg(unix)]
        assert_eq!(std::os::unix::fs::PermissionsExt::mode(&fs::metadata(&file).unwrap().permissions()) & 0o777, 0o600);

        let store = Store::new(&files::text(there.path()));
        let none = read(&file, GRID, &[], &store).unwrap();
        assert_eq!((none.keys, none.outside), (6, 0));
        assert_eq!(none.plugins["Name of plugin.a"], 2);
        let mut to = controller(there.path());
        let read_again = || read(&file, GRID, &[], &store).unwrap().profiles;
        assert_eq!(to.import_profiles(read_again()), ids);
        let mut expected = original[0].clone();
        expected.change_instances(|instance| {
            instance.appearance[0].image = instance.appearance[0].image.replace(&files::text(here.path()), &files::text(there.path()));
        });
        expected.background = expected.background.replace(&files::text(here.path()), &files::text(there.path()));
        assert_eq!(to.profiles()[1], expected);
        assert_eq!(fs::read(&expected.background).unwrap(), b"a landscape");
        assert_eq!(fs::read(&innermost(&to.profiles()[1]).appearance[0].image).unwrap(), b"a picture");

        // Once more: everything is a copy, and the copies point to each other.
        let copies = to.import_profiles(read_again());
        assert_eq!(to.profiles().len(), 5);
        assert!(unique_contexts(&to) && !copies.contains(&ids[0]));
        let (one, two) = (&to.profiles()[3], &to.profiles()[4]);
        innermost(one);
        assert_eq!(one.pages[0].keys[&3].settings.string(model::TARGET_PROFILE), two.id);
        assert_eq!(two.pages[0].keys[&4].settings.string(model::TARGET_PROFILE), one.id);
        assert!(one.apps.is_empty()); // the first import has it

        // And a smaller deck
        let small = read(&file, Grid { columns: 5, rows: 3, dials: 0 }, &[], &store).unwrap();
        assert_eq!((small.keys, small.outside), (2, 4));
        assert_eq!(small.profiles[0].pages.len(), 1);
    }

    #[test]
    fn keeps_and_restores() {
        let dir = tempfile::tempdir().unwrap();
        let mut deck = controller(dir.path());
        let default = deck.profile_id();
        let ids = deck.import_profiles(sample(&Store::new(&files::text(dir.path()))));
        let copy = deck.duplicate_profile(&ids[0], "Copy");
        let order = |deck: &Controller| deck.profiles().iter().map(|profile| profile.name.clone()).collect::<Vec<_>>();
        assert_eq!(order(&deck), ["Default", "One", "Copy", "Two"]);
        assert!(unique_contexts(&deck));
        innermost(&deck.profiles()[2]);
        deck.move_profile(&default, 99);
        deck.move_profile(&copy, -5);
        assert_eq!(order(&deck), ["Copy", "One", "Two", "Default"]);
        deck.save();
        let mut deck = controller(dir.path());
        assert_eq!(order(&deck), ["Copy", "One", "Two", "Default"]);

        // Deleted while shown, and brought back to the same place by the next start of the app
        let one = deck.profiles()[1].clone();
        assert!(deck.switch_profile(&one.id) && deck.remove_profile(&one.id));
        deck.save();
        let mut deck = controller(dir.path());
        assert_eq!(order(&deck), ["Copy", "Two", "Default"]);
        assert_eq!(deck.deleted_profiles()[0].name, "One");
        assert_eq!(deck.restore_profile("../../x"), "");
        assert_eq!(deck.restore_profile(&one.id), one.id);
        assert_eq!(deck.profiles()[1], one);
        assert!(deck.deleted_profiles().is_empty());
        assert_eq!(order(&controller(dir.path())), ["Copy", "One", "Two", "Default"]);

        // Only so many are kept.
        for number in 0..23 {
            let id = deck.create_profile(&number.to_string());
            assert!(deck.remove_profile(&id));
        }
        let deleted = deck.deleted_profiles();
        assert_eq!((deleted.len(), deleted[0].name.as_str()), (20, "22"));
        deck.forget_deleted("");
        assert!(deck.deleted_profiles().is_empty());
    }

    #[test]
    fn distrusts_files() {
        let dir = tempfile::tempdir().unwrap();
        let store = Store::new(&files::text(dir.path()));
        let file = files::text(&dir.path().join("a.kachelProfile"));
        let pack = |parts: &[(&str, &str)]| {
            let mut zip = zip::ZipWriter::new(fs::File::create(&file).unwrap());
            for (name, data) in parts {
                zip.start_file(*name, SimpleFileOptions::default()).unwrap();
                zip.write_all(data.as_bytes()).unwrap();
            }
            zip.finish().unwrap();
        };
        let look = r#""states":[{"image":"/etc/passwd"},{"image":"images/missing.png"},{"image":"icon:a"}]"#;
        let key = format!(r#"{{"action":"a","context":"same",{look}}}"#);
        let profile = format!(r#"{{"version":1,"id":"../../evil","name":"E","pages":[{{"id":"p","keys":{{"0":{key},"1":{key},"-1":{key}}}}}]}}"#);
        pack(&[(MANIFEST, r#"{"format":1,"columns":0}"#), ("profiles/0.json", &profile)]);
        let import = read(&file, GRID, &[], &store).unwrap();
        let read_profile = &import.profiles[0];
        assert!(!normal_id(&read_profile.id).is_empty());
        assert_eq!((import.keys, import.outside), (2, 1));
        assert_ne!(read_profile.pages[0].keys[&0].context, read_profile.pages[0].keys[&1].context);
        let images: Vec<_> = read_profile.pages[0].keys[&0].appearance.iter().map(|look| look.image.as_str()).collect();
        assert_eq!(images, ["", "", "icon:a"]);

        pack(&[(MANIFEST, r#"{"format":2}"#), ("profiles/0.json", &profile)]);
        assert!(matches!(read(&file, GRID, &[], &store), Err(Problem::Stopped(_))));
        pack(&[("profiles/0.json", &profile)]);
        assert!(matches!(read(&file, GRID, &[], &store), Err(Problem::Unreadable(_))));
        pack(&[(MANIFEST, r#"{"format":1}"#), ("profiles/0.json", "{}")]);
        assert!(matches!(read(&file, GRID, &[], &store), Err(Problem::Unreadable(_))));
        fs::write(&file, "nonsense").unwrap();
        assert!(matches!(read(&file, GRID, &[], &store), Err(Problem::Unreadable(_))));
    }
}
