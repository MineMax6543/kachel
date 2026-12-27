// SPDX-License-Identifier: GPL-3.0-or-later
//! Reads and writes profiles as JSON files, one per profile. Files are replaced atomically. An
//! unreadable file is set aside, never overwritten.

use std::fs;
use std::path::{Path, PathBuf};
use std::time::{SystemTime, UNIX_EPOCH};

use serde_json::json;
use sha2::{Digest, Sha256};

pub use crate::ffi::{DeletedProfile, Screensaver};
use crate::files;
use crate::json::{self, Lenient, Object};
use crate::model::Profile;

const PROFILE_SUFFIX: &str = ".profile.json";
/// Where a deleted profile was in the list. Only in the files of deleted ones.
const POSITION: &str = "position";
const MAX_DELETED: usize = 20;

/// Settings of one physical deck.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct DeckSettings {
    pub brightness: i32,
    /// ID of the active profile.
    pub profile: String,
    /// IDs of the profiles as the user arranged them. Others come after these.
    pub order: Vec<String>,
    pub screensaver: Screensaver,
    /// ID of the profile to start with, and for apps without one of their own. May be empty.
    pub default_profile: String,
    /// Left on the deck while the app is not running. The deck shows its logo without one.
    pub exit_picture: String,
    /// Whether the keys to go back and to scroll are at the right edge instead of the left one.
    pub navigation_right: bool,
}

pub struct Store {
    root: PathBuf,
}

fn write(path: &Path, json: &Object) -> bool {
    files::write_atomically(path, &json::write_pretty(json), 0o666).inspect_err(|error| crate::warn(&format!("Cannot save {}: {error}", path.display()))).is_ok()
}

impl Store {
    pub fn new(root: &str) -> Self {
        Self { root: root.into() }
    }

    fn device_folder(&self, device: &str) -> PathBuf {
        // Serial numbers are plain letters and digits; don't let anything else become a path.
        let name: String = device.chars().filter(|c| c.is_alphanumeric() || matches!(c, '-' | '_')).collect();
        let folder = self.root.join("decks").join(name);
        if let Err(error) = fs::create_dir_all(&folder) {
            crate::warn(&format!("Cannot create {}: {error}", folder.display()));
        }
        folder
    }

    /// In no particular order.
    pub fn load_all(&self, device: &str) -> Vec<Profile> {
        let mut profiles = Vec::new();
        for entry in fs::read_dir(self.device_folder(device)).into_iter().flatten().flatten() {
            let path = entry.path();
            if !path.is_file() || !entry.file_name().to_string_lossy().ends_with(PROFILE_SUFFIX) {
                continue;
            }
            let data = match fs::read(&path) {
                Ok(data) => data,
                Err(error) => {
                    crate::warn(&format!("Cannot read {}: {error}", path.display()));
                    continue;
                }
            };
            if let Some(profile) = Profile::from_json(&json::parse_object(&data)) {
                profiles.push(profile);
            } else {
                let now = SystemTime::now().duration_since(UNIX_EPOCH).unwrap_or_default().as_secs();
                let mut aside = path.clone().into_os_string();
                aside.push(format!(".broken-{now}"));
                crate::warn(&format!("Unreadable profile kept as {}", aside.to_string_lossy()));
                if let Err(error) = fs::rename(&path, &aside) {
                    crate::warn(&format!("Cannot rename {}: {error}", path.display()));
                }
            }
        }
        profiles
    }

    pub fn save(&self, device: &str, profile: &Profile) -> bool {
        write(&self.profile_file(device, &profile.id), &profile.to_json())
    }

    /// Moves a profile to the deleted ones, of which only the latest are kept. Returns false and
    /// changes nothing if that fails.
    pub fn trash(&self, device: &str, profile: &Profile, position: usize) -> bool {
        let folder = self.deleted_folder(device);
        let mut json = profile.to_json();
        json.insert(POSITION.to_owned(), position.into());
        if let Err(error) = fs::create_dir_all(&folder) {
            crate::warn(&format!("Cannot create {}: {error}", folder.display()));
        }
        if !write(&folder.join(format!("{}{PROFILE_SUFFIX}", profile.id)), &json) {
            return false;
        }
        let _ = fs::remove_file(self.profile_file(device, &profile.id)); // may never have been saved
        for old in self.deleted(device).iter().skip(MAX_DELETED) {
            self.forget(device, &old.id);
        }
        true
    }

    fn deleted_folder(&self, device: &str) -> PathBuf {
        self.device_folder(device).join("deleted")
    }

    /// Path and time of every deleted profile, latest first.
    fn deleted_files(&self, device: &str) -> Vec<(PathBuf, SystemTime)> {
        let mut files: Vec<_> = fs::read_dir(self.deleted_folder(device))
            .into_iter()
            .flatten()
            .flatten()
            .filter(|entry| entry.file_name().to_string_lossy().ends_with(PROFILE_SUFFIX))
            .map(|entry| (entry.path(), entry.metadata().and_then(|data| data.modified()).unwrap_or(UNIX_EPOCH)))
            .collect();
        files.sort_by_key(|(_, time)| std::cmp::Reverse(*time));
        files
    }

    pub fn deleted(&self, device: &str) -> Vec<DeletedProfile> {
        let describe = |(path, time): (PathBuf, SystemTime)| {
            let profile = Profile::from_json(&json::parse_object(&fs::read(path).ok()?))?;
            Some(DeletedProfile { id: profile.id, name: profile.name, time: time.duration_since(UNIX_EPOCH).unwrap_or_default().as_secs() as i64 })
        };
        self.deleted_files(device).into_iter().filter_map(describe).collect()
    }

    /// A deleted profile and where it was in the list.
    pub fn load_deleted(&self, device: &str, id: &str) -> Option<(Profile, usize)> {
        self.deleted_files(device).iter().find_map(|(path, _)| {
            let json = json::parse_object(&fs::read(path).ok()?);
            let profile = Profile::from_json(&json).filter(|profile| profile.id == id)?;
            Some((profile, json.int(POSITION).and_then(|position| usize::try_from(position).ok()).unwrap_or(usize::MAX)))
        })
    }

    /// Removes a deleted profile for good, or all of them if @p id is empty.
    pub fn forget(&self, device: &str, id: &str) {
        for (path, _) in self.deleted_files(device) {
            if id.is_empty() || path.file_name().is_some_and(|name| name.to_string_lossy() == format!("{id}{PROFILE_SUFFIX}")) {
                let _ = fs::remove_file(path);
            }
        }
    }

    fn profile_file(&self, device: &str, id: &str) -> PathBuf {
        self.device_folder(device).join(format!("{id}{PROFILE_SUFFIX}"))
    }

    pub fn load_settings(&self, device: &str) -> DeckSettings {
        let json = json::parse_object(&fs::read(self.device_folder(device).join("deck.json")).unwrap_or_default());
        let screensaver = json.object("screensaver").cloned().unwrap_or_default();
        DeckSettings {
            brightness: json.int("brightness").unwrap_or(70).clamp(0, 100),
            profile: json.string("profile"),
            order: json.list("order").iter().filter_map(|id| id.as_str().map(str::to_owned)).collect(),
            screensaver: Screensaver {
                minutes: screensaver.int("minutes").unwrap_or(0).clamp(0, 24 * 60),
                when_locked: screensaver.flag("whenLocked").unwrap_or(false),
                picture: screensaver.string("picture"),
            },
            exit_picture: json.string("exitPicture"),
            navigation_right: json.string("navigation") == "right",
            default_profile: json.string("defaultProfile"),
        }
    }

    pub fn save_settings(&self, device: &str, settings: &DeckSettings) -> bool {
        let screensaver = &settings.screensaver;
        let json = json!({
            "brightness": settings.brightness,
            "profile": settings.profile,
            "order": settings.order,
            "screensaver": {"minutes": screensaver.minutes, "whenLocked": screensaver.when_locked, "picture": screensaver.picture},
            "exitPicture": settings.exit_picture,
            "navigation": if settings.navigation_right { "right" } else { "left" },
            "defaultProfile": settings.default_profile,
        });
        json.as_object().is_some_and(|json| write(&self.device_folder(device).join("deck.json"), json))
    }

    /// The name of a picture that was copied here, or nothing for any other file.
    pub fn image_name<'a>(&self, path: &'a str) -> Option<&'a str> {
        Path::new(path).parent().filter(|folder| *folder == self.root.join("images"))?;
        path.rsplit(std::path::is_separator).next().filter(|name| !name.is_empty() && *name != "..")
    }

    /// Copies a picture, so the key survives if the original is moved. @p suffix is the usual end
    /// of its file name. Returns the path of the copy, or an empty string.
    pub fn import_image(&self, data: &[u8], suffix: &str) -> String {
        let hash: String = Sha256::digest(data).iter().take(16).map(|byte| format!("{byte:02x}")).collect();
        let folder = self.root.join("images");
        let target = folder.join(format!("{hash}.{}", suffix.to_lowercase()));
        let stored = target.exists() || (fs::create_dir_all(&folder).is_ok() && files::write_atomically(&target, data, 0o666).is_ok());
        if stored { files::text(&target) } else { String::new() }
    }
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used)]
    use super::*;

    #[test]
    fn settings_from_before_the_screensaver() {
        let folder = tempfile::tempdir().unwrap();
        let store = Store::new(&files::text(folder.path()));
        fs::write(store.device_folder("A").join("deck.json"), r#"{"brightness": 40, "profile": "p"}"#).unwrap();
        let mut settings = store.load_settings("A");
        assert_eq!(settings, DeckSettings { brightness: 40, profile: "p".into(), ..DeckSettings::default() });
        settings.screensaver = Screensaver { minutes: 5, when_locked: true, picture: "/a.png".into() };
        settings.exit_picture = "/b.png".into();
        settings.navigation_right = true;
        settings.order = vec!["b".into(), "a".into()];
        assert!(store.save_settings("A", &settings));
        assert_eq!(store.load_settings("A"), settings);
    }
}
