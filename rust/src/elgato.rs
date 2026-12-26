// SPDX-License-Identifier: GPL-3.0-or-later
//! Translates *.streamDeckProfile files into our own profiles.
//!
//! Elgato does not document this format. It was worked out from files made by the versions 4 to 7
//! of its app; see docs/profile-format.md.

use std::collections::{BTreeMap, HashMap};

use serde_json::{Value, json};

use crate::archive::{self, Problem};
use crate::color;
use crate::json::{self, Lenient, Object};
use crate::keys;
use crate::model::{self, Action, Appearance, Grid, Instance, Page, Profile, Style, find_action};
use crate::store::Store;

const MAX_TOTAL_SIZE: u64 = 512 * 1024 * 1024;
const BUILT_IN: &str = "com.elgato.streamdeck.";
/// The value of Qt::Key_unknown.
const NO_KEY: i32 = 0x1ff_ffff;
const MAX_STATES: usize = 16;

/// Contents by path, everything in lower case.
type Files = BTreeMap<String, Vec<u8>>;

#[derive(Default)]
pub struct Import {
    pub profiles: Vec<Profile>,
    /// Number of keys taken over.
    pub keys: i32,
    /// Keys left out because the deck is too small.
    pub outside: i32,
    /// Keys that open something by its path on Windows or macOS.
    pub foreign_paths: i32,
    /// Names of actions built into Elgato's app that nothing here provides, with the number of keys.
    pub unsupported: BTreeMap<String, i32>,
    /// The same for plugins that are not installed.
    pub plugins: BTreeMap<String, i32>,
    /// Technical detail for the log.
    pub detail: String,
}

fn parse(data: Option<&Vec<u8>>) -> Object {
    let data = data.map(Vec::as_slice).unwrap_or_default();
    json::parse_object(data.strip_prefix(b"\xef\xbb\xbf").unwrap_or(data))
}

pub fn normal_id(id: &str) -> String {
    let inner = id.strip_prefix('{').and_then(|id| id.strip_suffix('}')).unwrap_or(id);
    match uuid::Uuid::try_parse(inner) {
        Ok(uuid) if inner.len() == 36 && !uuid.is_nil() => uuid.to_string(),
        _ => String::new(),
    }
}

fn shortcut(hotkeys: &[Value]) -> String {
    // There can be several, but the app only ever fills the first.
    for hotkey in hotkeys {
        let key = hotkey.int("QTKeyCode").unwrap_or(0);
        if key <= 0 || key == NO_KEY {
            continue;
        }
        let mut modifiers = 0;
        for (name, modifier) in [("KeyShift", keys::SHIFT), ("KeyCtrl", keys::CONTROL), ("KeyOption", keys::ALT), ("KeyCmd", keys::META)] {
            if hotkey.flag(name) == Some(true) {
                modifiers |= modifier;
            }
        }
        if key < 0x80 && matches!(hotkey.int("VKeyCode"), Some(0x60..=0x6f)) {
            modifiers |= keys::KEYPAD;
        }
        return keys::combination(modifiers, key as u32);
    }
    String::new()
}

fn appearance_of(state: &Value) -> Appearance {
    let first = |names: [&str; 2]| names.iter().find_map(|name| state.text(name)).unwrap_or_default().to_owned();
    let mut style = Style {
        alignment: model::alignment(state.text("TitleAlignment").unwrap_or_default()),
        color: state.text("TitleColor").and_then(color::parse).unwrap_or(0xffff_ffff),
        // Version 1 wrote everything as text and under other names.
        visible: state.flag("ShowTitle").unwrap_or(true) && state.text("TitleShow") != Some("hide"),
        underline: state.flag("FontUnderline").unwrap_or(false) || state.text("FUnderline") == Some("on"),
        family: first(["FontFamily", "FFamily"]),
        ..Style::default()
    };
    let size = state.int("FontSize").or_else(|| state.text("FSize")?.trim().parse().ok()).unwrap_or(0);
    let names = first(["FontStyle", "FStyle"]);
    style.set_font(size, &names);
    style.italic |= names.to_ascii_lowercase().contains("oblique");
    Appearance { title: state.string("Title"), image: String::new(), style }
}

/// Whether @p path only makes sense on Windows or macOS.
fn is_foreign_path(path: &str) -> bool {
    let drive = matches!(path.as_bytes(), [letter, b':', ..] if letter.is_ascii_alphabetic());
    drive || ["\\\\", "/Applications/", "/System/", "/Users/"].iter().any(|start| path.starts_with(start))
}

/// Translates one profile, which is a folder with a manifest and more folders for its pages.
struct Reader<'a> {
    result: &'a mut Import,
    files: &'a Files,
    grid: Grid,
    actions: &'a [Action],
    store: &'a Store,
    profile: Profile,
    /// Folders of pages by their name.
    pages: HashMap<String, String>,
    /// IDs of the translated pages by folder.
    known: HashMap<String, String>,
}

impl Reader<'_> {
    fn read(mut self, folder: &str) -> bool {
        let manifest = parse(self.files.get(&format!("{folder}/manifest.json")));
        let pages = manifest.object("Pages");
        if pages.is_none() && manifest.object("Actions").is_none() {
            return false;
        }
        let id = normal_id(folder.rsplit('/').next().and_then(|name| name.strip_suffix(".sdprofile")).unwrap_or_default());
        self.profile.id = if id.is_empty() { model::create_id() } else { id };
        self.profile.name = manifest.string("Name").trim().to_owned();
        let background = manifest.object("Backgrounds").and_then(|pictures| pictures.text("Keypad")).unwrap_or_default();
        self.profile.background = self.image(background, folder, "");
        for file in self.files.keys() {
            let Some(page) = file.strip_prefix(folder).and_then(|rest| rest.strip_prefix('/')?.strip_suffix("/manifest.json")) else {
                continue;
            };
            let mut parts = page.rsplit('/');
            if let (Some(name), Some("profiles")) = (parts.next(), parts.next()) {
                self.pages.insert(name.strip_suffix(".sdprofile").unwrap_or(name).to_owned(), format!("{folder}/{page}"));
            }
        }

        if let Some(pages) = pages {
            for page in pages.list("Pages") {
                self.add_page(page.as_str().unwrap_or_default(), "");
            }
            if self.profile.pages.is_empty() {
                self.add_page(pages.text("Default").unwrap_or_default(), "");
            }
        } else {
            self.translate_page(folder, &manifest, "");
        }
        self.profile.ensure_page();
        self.result.profiles.push(self.profile);
        true
    }

    /// Returns the ID of the new page, or nothing if there is none with this ID.
    fn add_page(&mut self, elgato_id: &str, parent: &str) -> Option<String> {
        let id = normal_id(elgato_id);
        let folder = self.pages.get(&id).or_else(|| self.pages.get(&folder_name(&id).to_lowercase()))?.clone();
        if let Some(known) = self.known.get(&folder) {
            return Some(known.clone());
        }
        let manifest = parse(self.files.get(&format!("{folder}/manifest.json")));
        Some(self.translate_page(&folder, &manifest, parent))
    }

    fn translate_page(&mut self, folder: &str, manifest: &Object, parent: &str) -> String {
        let page = Page::new(parent);
        let id = page.id.clone();
        self.known.insert(folder.to_owned(), id.clone());
        // Other pages follow below, so this one can only be found again by its ID.
        self.profile.pages.push(page);
        let (mut keys, mut dials) = (manifest.object("Actions"), None);
        for controller in manifest.list("Controllers") {
            match controller.text("Type") {
                Some("Keypad") => keys = controller.object("Actions"),
                Some("Encoder") => dials = controller.object("Actions"),
                _ => {}
            }
        }
        let keys = keys.into_iter().flatten().map(|(position, action)| (position, action, false));
        let dials = dials.into_iter().flatten().map(|(position, action)| (position, action, true));
        let mut next = String::new();
        for (position, action, is_dial) in keys.chain(dials) {
            let mut parts = position.split(',').map(|part| part.trim().parse::<i32>().unwrap_or(0));
            let (column, row) = (parts.next().unwrap_or(0), parts.next().unwrap_or(0));
            let Some(slot) = (if is_dial { self.grid.dial(column) } else { self.grid.key(column, row) }) else {
                self.result.outside += 1;
                continue;
            };
            let instance = self.translate_key(action, folder, position, &id);
            if let Some(definition) = find_action(self.actions, &instance.action).filter(|action| is_dial && !action.supports_dials) {
                *self.result.unsupported.entry(definition.name.clone()).or_default() += 1; // turning it does nothing
            }
            self.insert(&id, slot, instance);
            self.result.keys += 1;
            if action.text("UUID") == Some("com.elgato.streamdeck.page.next") {
                next = action.member("Settings").map(|settings| settings.string("ProfileUUID")).unwrap_or_default();
            }
        }
        // Without a way back, the folder would be a trap.
        let has_back = self.profile.page(&id).is_some_and(|page| page.keys.values().any(|key| key.action == model::BACK));
        if !parent.is_empty() && !has_back {
            let back = self.create(model::BACK);
            self.insert(&id, 0, back);
        }
        if !next.is_empty() {
            self.add_page(&next, parent); // version 1 has no list of pages
        }
        id
    }

    fn insert(&mut self, page: &str, key: i32, instance: Instance) {
        if let Some(page) = self.profile.page_mut(page) {
            page.keys.insert(key, instance);
        }
    }

    fn create(&self, action: &str) -> Instance {
        Instance::new(action, find_action(self.actions, action))
    }

    /// The steps of a multi-action, by the list they are in.
    fn translate_steps(&mut self, action: &Value, parent: &Instance, folder: &str, position: &str, page: &str) -> Vec<Instance> {
        let settings = action.object("Settings").cloned().unwrap_or_default();
        raw_steps(action, &settings)
            .into_iter()
            .filter(|(lane, step)| *lane < model::lanes(&parent.action) && fits(step))
            .map(|(lane, step)| {
                let instance = self.translate_key(&step, folder, position, page);
                Instance { lane, state: wanted_state(&step, &instance), ..instance }
            })
            .collect()
    }

    fn translate_key(&mut self, action: &Value, folder: &str, position: &str, page: &str) -> Instance {
        let uuid = action.text("UUID").unwrap_or_default();
        let settings = action.object("Settings").cloned().unwrap_or_default();
        let mut instance = match translate(uuid, &settings) {
            Some((ours, translated)) => Instance { settings: translated, ..self.create(ours) },
            None => Instance { settings: settings.clone(), ..self.create(uuid) },
        };
        instance.resources = action.object("Resources").cloned().unwrap_or_default();
        self.result.foreign_paths += i32::from(is_foreign_path(instance.settings.text("path").unwrap_or_default()));
        if uuid == "com.elgato.streamdeck.profile.openchild" {
            let child = self.add_page(settings.text("ProfileUUID").unwrap_or_default(), page).unwrap_or_else(|| {
                let mut empty = Page::new(page);
                empty.keys.insert(0, self.create(model::BACK));
                let id = empty.id.clone();
                self.profile.pages.push(empty);
                id
            });
            instance.settings = Object::from_iter([(model::FOLDER_PAGE.to_owned(), Value::String(child))]);
        }
        let known = find_action(self.actions, &instance.action).is_some();
        if !known {
            let built_in = uuid.starts_with(BUILT_IN);
            let plugin = if built_in { String::new() } else { action.member("Plugin").map(|plugin| plugin.string("Name")).unwrap_or_default() };
            let name = if plugin.is_empty() { action.string("Name") } else { plugin };
            let name = if name.is_empty() { uuid.to_owned() } else { name.split_whitespace().collect::<Vec<_>>().join(" ") };
            let list = if built_in { &mut self.result.unsupported } else { &mut self.result.plugins };
            *list.entry(name).or_default() += 1;
        } else if model::lanes(&instance.action) > 0 {
            instance.steps = self.translate_steps(action, &instance, folder, position, page);
        }

        for (index, state) in action.list("States").iter().take(MAX_STATES).enumerate() {
            if index >= instance.appearance.len() {
                // Several states of an action of ours that has only one, such as of a folder.
                if known {
                    break;
                }
                instance.appearance.push(Appearance::default());
            }
            let image = self.image(state.text("Image").unwrap_or_default(), folder, position);
            if let Some(look) = instance.appearance.get_mut(index) {
                if state.member("TitleAlignment").is_some() {
                    *look = appearance_of(state);
                } else {
                    look.title = state.string("Title");
                }
                look.image = image;
            }
        }
        instance.state = action.int("State").unwrap_or(0).clamp(0, instance.appearance.len() as i32 - 1);
        instance
    }

    fn image(&self, name: &str, folder: &str, position: &str) -> String {
        if name.is_empty() {
            return String::new();
        }
        let file = name.to_lowercase();
        // The second is where version 1 puts them.
        let data = self.files.get(&format!("{folder}/{file}")).or_else(|| self.files.get(&format!("{folder}/{position}/customimages/{file}")));
        data.filter(|data| !data.is_empty()).map(|data| self.store.import_image(data, archive::suffix(name))).unwrap_or_default()
    }
}

/// The name of the folder that holds the page with this ID in format version 2: the 128 bits of
/// the ID and two zeros, five at a time, in base 32 with W for V and V for U.
pub fn folder_name(page: &str) -> String {
    let id = uuid::Uuid::try_parse(&normal_id(page)).unwrap_or_default().as_u128();
    let digits = (0..26).map(|index| {
        let value = if index < 25 { id >> (123 - 5 * index) } else { id << 2 } & 31;
        match value as u8 {
            digit @ 0..10 => char::from(b'0' + digit),
            30 => 'V',
            31 => 'W',
            letter => char::from(b'A' + letter - 10),
        }
    });
    digits.chain(['Z']).collect()
}

/// The action and settings that do the same as one built into Elgato's app.
pub fn translate(uuid: &str, settings: &Object) -> Option<(&'static str, Object)> {
    fn with(action: &'static str, settings: Value) -> (&'static str, Object) {
        let mut settings = match settings {
            Value::Object(settings) => settings,
            _ => Object::new(),
        };
        settings.retain(|_, value| !value.is_null());
        (action, settings)
    }
    let media = |action, command| with(action, json!({"command": command}));
    let brightness = |mode, value| with("kachel.brightness", json!({"mode": mode, "value": value}));
    let choice = || settings.int("actionIdx").unwrap_or(0);
    let page = settings.int("PageIndex").filter(|page| *page > 0); // counted from 1

    Some(match uuid.strip_prefix(BUILT_IN)? {
        "system.hotkey" => with("kachel.hotkey", json!({"keys": shortcut(settings.list("Hotkeys"))})),
        "system.text" => with("kachel.text", json!({"text": settings.get("pastedText"), "enter": settings.flag("isSendingEnter").unwrap_or(false)})),
        "system.website" => with("kachel.website", json!({"url": settings.get("path")})),
        "system.open" => {
            let path = settings.text("path").unwrap_or_default();
            let bare = path.strip_prefix('"').and_then(|path| path.strip_suffix('"')).unwrap_or(path);
            with("kachel.open", json!({"path": bare}))
        }
        "system.multimedia" => match choice() {
            0 => media("kachel.media", "previous"),
            1 => media("kachel.media", "playpause"),
            2 => media("kachel.media", "next"),
            3 => media("kachel.media", "stop"),
            4 => media("kachel.volume", "mute"),
            5 => media("kachel.volume", "up"),
            6 => media("kachel.volume", "down"),
            _ => return None, // there are more, but nobody knows which
        },
        "system.keybrightness" => match choice() {
            0 => brightness("increase", 10),
            1 => brightness("decrease", 10),
            2 => brightness("set", 100),
            3 => brightness("set", 75),
            4 => brightness("set", 50),
            5 => brightness("set", 25),
            6 => brightness("set", 5),
            _ => return None,
        },
        "page.next" => with("kachel.page.next", json!({})),
        "page.previous" => with("kachel.page.previous", json!({})),
        "page.goto" => with("kachel.page.goto", json!({"page": page.unwrap_or(1)})),
        "system.sleep" => with("kachel.sleep", json!({})),
        // How it plays (actionType) is only known by number, and all samples have the same one.
        "soundboard.playaudio" => with("kachel.sound", json!({"path": settings.get("path"), "volume": settings.int("volume").unwrap_or(100).clamp(0, 100)})),
        "soundboard.stopaudioplay" => with("kachel.sound.stop", json!({})),
        // Imported profiles keep their ID, so this works once the other profile is there as well.
        "profile.rotate" => with("kachel.profile.switch", json!({"profile": normal_id(settings.text("ProfileUUID").unwrap_or_default()), "page": page})),
        "profile.openchild" => with(model::FOLDER, json!({})),
        "system.hotkeyswitch" => {
            let one = |index| settings.list("Hotkeys").get(index).map(|hotkey| shortcut(std::slice::from_ref(hotkey))).unwrap_or_default();
            with("kachel.hotkey.switch", json!({"keys": one(0), "keys2": one(1)}))
        }
        "system.timer" => with("kachel.timer", json!({"seconds": settings.int("duration").unwrap_or(300).clamp(1, 24 * 60 * 60)})),
        "multiactions.routine" => with(model::MULTI, json!({})),
        "multiactions.routine2" => with(model::MULTI_SWITCH, json!({})),
        "multiactions.random" => with(model::RANDOM, json!({})),
        "multiactions.delay" => with(model::DELAY, json!({"duration": settings.int("delay").unwrap_or(1000).clamp(0, 60 * 60 * 1000)})),
        "profile.backtoparent" => with(model::BACK, json!({})),
        _ => return None,
    })
}

/// The steps of a multi-action as they are in the file, by the list they are in.
fn raw_steps(action: &Value, settings: &Object) -> Vec<(i32, Value)> {
    let mut steps = Vec::new();
    // Older apps had them in the settings, and we did as long as there were no multi-actions here.
    for (lane, name) in [(0, "Routine"), (1, "RoutineAlt")] {
        steps.extend(settings.list(name).iter().map(|step| (lane, step.clone())));
    }
    let lists = if action.list("Actions").is_empty() { settings.list("Actions") } else { action.list("Actions") };
    for (lane, list) in (0..).zip(lists) {
        steps.extend(list.list("Actions").iter().map(|step| (lane, step.clone())));
    }
    steps
}

/// Whether we can have this as a step.
fn fits(step: &Value) -> bool {
    let uuid = step.text("UUID").unwrap_or_default();
    !uuid.is_empty() && translate(uuid, &Object::new()).is_none_or(|(action, _)| model::can_be_step(action))
}

/// The state that a step brings about. The user's choice is in the first one.
fn wanted_state(step: &Value, instance: &Instance) -> i32 {
    let chosen = step.int("OverrideState").filter(|state| *state >= 0).or_else(|| step.int("State")).unwrap_or(0);
    chosen.clamp(0, instance.appearance.len() as i32 - 1)
}

/// Makes a key work that was imported before its action existed here. Returns whether it did.
pub fn upgrade(key: &mut Instance, actions: &[Action]) -> bool {
    let convert = |uuid: &str, settings: &Object| {
        let (action, settings) = translate(uuid, settings)?;
        let definition = find_action(actions, action)?;
        Some(Instance { settings, ..Instance::new(action, Some(definition)) })
    };
    let Some(new) = Some(&key.action).filter(|action| action.starts_with(BUILT_IN)).and_then(|action| convert(action, &key.settings)) else {
        return false;
    };
    if key.action == format!("{BUILT_IN}profile.openchild") {
        return false; // its page was never read
    }
    let steps = raw_steps(&Value::Null, &key.settings).into_iter().filter(|(lane, step)| *lane < model::lanes(&new.action) && fits(step));
    let steps = steps.map(|(lane, step)| {
        let settings = step.object("Settings").cloned().unwrap_or_default();
        let uuid = step.text("UUID").unwrap_or_default();
        let instance = convert(uuid, &settings).unwrap_or_else(|| Instance { settings, ..Instance::new(uuid, find_action(actions, uuid)) });
        Instance { lane, state: wanted_state(&step, &instance), ..instance }
    });
    key.steps = steps.collect();
    key.settings = new.settings;
    key.action = new.action;
    let states = new.appearance.len();
    key.appearance.truncate(states);
    key.appearance.extend(new.appearance.into_iter().skip(key.appearance.len()));
    key.state = key.state.clamp(0, states as i32 - 1);
    true
}

/// Reads @p file for a deck of this size. Pictures are put into @p store. Keys without a
/// counterpart among @p actions keep their look and settings, but do nothing.
pub fn read(file: &str, grid: Grid, actions: &[Action], store: &Store) -> Result<Import, Problem> {
    let mut files = Files::new();
    archive::read(file, MAX_TOTAL_SIZE, |entry, content| {
        files.insert(entry.path.join("/").to_lowercase(), archive::read_up_to(content, u64::MAX)?);
        Ok(())
    })?;
    let mut result = Import::default();
    // The pages of version 1 have the same ending, but lie inside of a profile.
    for folder in files
        .keys()
        .filter(|file| file.matches(".sdprofile/").count() == 1)
        .filter_map(|file| file.strip_suffix("/manifest.json"))
        .filter(|folder| folder.ends_with(".sdprofile"))
    {
        let reader = Reader { result: &mut result, files: &files, grid, actions, store, profile: Profile::default(), pages: HashMap::new(), known: HashMap::new() };
        if !reader.read(folder) {
            result.detail = format!("Not understood: {folder}");
        }
    }
    if result.profiles.is_empty() {
        return Err(Problem::Unreadable(result.detail));
    }
    Ok(result)
}
