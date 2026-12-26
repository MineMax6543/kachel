// SPDX-License-Identifier: GPL-3.0-or-later
//! Writes a profile as a *.streamDeckProfile file, the way version 7 of Elgato's app does. The
//! format is not documented; see docs/profile-format.md for what is known and how.

use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::fs;
use std::io::{self, Cursor, Write};
use std::path::Path;

use serde_json::{Value, json};
use zip::write::SimpleFileOptions;

use crate::archive;
use crate::color;
use crate::elgato::{folder_name, normal_id};
use crate::ffi::PluginInfo;
use crate::files;
use crate::json::{Lenient, Object};
use crate::keys;
use crate::model::{self, Action, Appearance, Grid, Instance, Page, Profile, find_action};

const NOBODY: &str = "00000000-0000-0000-0000-000000000000";
/// The value of Qt::Key_unknown.
const NO_KEY: u32 = 0x1ff_ffff;

/// Names of actions that Elgato's app has no counterpart for, with the number of keys.
pub type Lost = BTreeMap<String, i32>;

/// What a profile is written for and with.
pub struct Target<'a> {
    /// Elgato's name of the model, such as 20GAT9901.
    pub model: &'a str,
    pub grid: Grid,
    pub actions: &'a [Action],
    pub plugins: &'a [PluginInfo],
    /// Files with what other references to pictures stand for, such as icons of the desktop.
    pub pictures: &'a HashMap<String, String>,
}

/// Code of a key on Windows.
fn virtual_key(key: u32, keypad: bool) -> Option<u32> {
    Some(match key {
        0x30..=0x39 if keypad => key - 0x30 + 0x60,
        0x2a..=0x2f if keypad => key - 0x2a + 0x6a,
        0x20 | 0x30..=0x39 | 0x41..=0x5a => key,
        0x3b | 0x3a => 186,
        0x3d | 0x2b => 187,
        0x2c | 0x3c => 188,
        0x2d | 0x5f => 189,
        0x2e | 0x3e => 190,
        0x2f | 0x3f => 191,
        0x60 | 0x7e => 192,
        0x5b | 0x7b => 219,
        0x5c | 0x7c => 220,
        0x5d | 0x7d => 221,
        0x27 | 0x22 => 222,
        0x0100_0000 => 27,
        0x0100_0001 => 9,
        0x0100_0003 => 8,
        0x0100_0004 | 0x0100_0005 => 13,
        0x0100_0006 => 45,
        0x0100_0007 => 46,
        0x0100_0008 => 19,
        0x0100_0009 => 44,
        0x0100_0010 => 36,
        0x0100_0011 => 35,
        0x0100_0012..=0x0100_0015 => key - 0x0100_0012 + 37,
        0x0100_0016 => 33,
        0x0100_0017 => 34,
        0x0100_0024 => 20,
        0x0100_0030..=0x0100_0047 => key - 0x0100_0030 + 112,
        0x0100_0055 => 93,
        0x0100_0070 => 174,
        0x0100_0071 => 173,
        0x0100_0072 => 175,
        0x0100_0081 => 178,
        0x0100_0082 => 177,
        0x0100_0083 => 176,
        0x0100_0086 => 179,
        _ => return None,
    })
}

fn hotkey(modifiers: u32, key: u32, code: i64, native: i64) -> Value {
    let [shift, control, option, command] = [keys::SHIFT, keys::CONTROL, keys::ALT, keys::META].map(|modifier| modifiers & modifier != 0);
    json!({
        "KeyCmd": command,
        "KeyCtrl": control,
        "KeyModifiers": i32::from(shift) | i32::from(control) << 1 | i32::from(option) << 2 | i32::from(command) << 3,
        "KeyOption": option,
        "KeyShift": shift,
        "NativeCode": native,
        "QTKeyCode": key,
        "VKeyCode": code,
    })
}

/// The list always has places for more keys. Returns nothing if a key does not exist there.
fn hotkeys(combinations: &[&str]) -> Option<Value> {
    let mut list = Vec::new();
    for combination in combinations {
        list.push(if combination.is_empty() {
            hotkey(0, NO_KEY, -1, 146)
        } else {
            let (modifiers, key) = keys::parse(combination)?;
            let code = i64::from(virtual_key(key, modifiers & keys::KEYPAD != 0)?);
            hotkey(modifiers, key, code, code)
        });
    }
    list.resize(4, hotkey(0, NO_KEY, -1, 146));
    Some(json!({"Coalesce": true, "Hotkeys": list}))
}

/// Name, ID of the action, name and ID of what Elgato calls its plugin, and settings.
type Counterpart = (&'static str, &'static str, &'static str, &'static str, Value);

/// The action of Elgato's app that does the same as one of ours. The opposite of `translate`.
fn counterpart(action: &str, settings: &Object) -> Option<Counterpart> {
    let int = |name, default| settings.int(name).unwrap_or(default);
    let text = |name| settings.text(name).unwrap_or_default();
    let multimedia = |index: i32| ("Multimedia", "system.multimedia", "Multimedia", "system.multimedia", json!({"actionIdx": index}));
    Some(match action {
        "kachel.hotkey" => ("Hotkey", "system.hotkey", "Activate a Key Command", "system.hotkey", hotkeys(&[text("keys")])?),
        "kachel.hotkey.switch" => ("Hotkey Switch", "system.hotkeyswitch", "Hotkey Switch", "system.hotkeyswitch", hotkeys(&[text("keys"), text("keys2")])?),
        "kachel.text" => {
            let enter = settings.flag("enter").unwrap_or(false);
            ("Text", "system.text", "Text", "system.text", json!({"isSendingEnter": enter, "pastedText": text("text")}))
        }
        "kachel.website" => ("Website", "system.website", "Website", "system.website", json!({"openInBrowser": true, "path": text("url")})),
        "kachel.open" => ("Open", "system.open", "Open", "system.open", json!({"path": text("path")})),
        "kachel.media" => multimedia(match text("command") {
            "previous" => 0,
            "next" => 2,
            "stop" => 3,
            _ => 1,
        }),
        "kachel.volume" if matches!(text("target"), "" | "output") => multimedia(match text("command") {
            "mute" => 4,
            "" | "up" => 5,
            "down" => 6,
            _ => return None,
        }),
        "kachel.brightness" => {
            let index = match (settings.text("mode").unwrap_or("set"), int("value", -1)) {
                ("increase", _) => 0,
                ("decrease", _) => 1,
                ("set", 100 | -1) => 2,
                ("set", 75) => 3,
                ("set", 50) => 4,
                ("set", 25) => 5,
                ("set", 5) => 6,
                _ => return None,
            };
            ("Brightness", "system.keybrightness", "Brightness", "system.keybrightness", json!({"actionIdx": index}))
        }
        model::NEXT_PAGE => ("Next Page", "page.next", "Pages", "page", json!({})),
        model::PREVIOUS_PAGE => ("Previous Page", "page.previous", "Pages", "page", json!({})),
        "kachel.page.goto" => ("Go to Page", "page.goto", "Pages", "page", json!({"PageIndex": int("page", 1).max(1)})),
        "kachel.sleep" => ("Sleep", "system.sleep", "Sleep", "system.sleep", json!({"DeviceUUID": ""})),
        "kachel.sound" => {
            let settings = json!({"actionType": 1, "fadeLen": 1, "fadeType": 0, "outputType": "", "path": text("path"), "volume": int("volume", 100)});
            ("Play Audio", "soundboard.playaudio", "Soundboard", "soundboard", settings)
        }
        "kachel.sound.stop" => ("Stop All Audio", "soundboard.stopaudioplay", "Soundboard", "soundboard", json!({})),
        model::SWITCH_PROFILE => {
            let settings = json!({"DeviceUUID": "", "PageIndex": int("page", 0).max(0), "ProfileUUID": normal_id(text(model::TARGET_PROFILE))});
            ("Switch Profile", "profile.rotate", "Switch Profile", "profile.rotate", settings)
        }
        model::FOLDER => ("Create Folder", "profile.openchild", "Create Folder", "profile.openchild", json!({"ProfileUUID": text(model::FOLDER_PAGE)})),
        model::BACK => ("Parent Folder", "profile.backtoparent", "Parent Folder", "profile.backtoparent", json!({})),
        "kachel.timer" => {
            let settings = json!({"actionIdx": 0, "duration": int("seconds", 300), "lastUserFile": ""});
            ("Timer", "system.timer", "Timer", "system.timer", settings)
        }
        model::MULTI | model::KEY_LOGIC => ("Multi Action", "multiactions.routine", "Multi Action", "multiactions", json!({})),
        model::MULTI_SWITCH => ("Multi Action Switch", "multiactions.routine2", "Multi Action", "multiactions", json!({})),
        model::RANDOM => ("Random Action", "multiactions.random", "Multi Action", "multiactions", json!({})),
        model::DELAY => ("Delay", "multiactions.delay", "Multi Action", "multiactions", json!({"delay": int(model::DELAY_TIME, 1000)})),
        _ => return None,
    })
}

struct Writer<'a> {
    target: &'a Target<'a>,
    zip: zip::ZipWriter<Cursor<Vec<u8>>>,
    lost: Lost,
    required: BTreeSet<String>,
    /// Pictures of the page being written: name inside by path outside.
    images: HashMap<String, String>,
}

impl Writer<'_> {
    fn file(&mut self, name: &str, content: &[u8]) -> io::Result<()> {
        self.zip.start_file(name, SimpleFileOptions::default())?;
        self.zip.write_all(content)
    }

    fn json(&mut self, name: &str, content: &Value) -> io::Result<()> {
        self.file(name, content.to_string().as_bytes())
    }

    fn image(&mut self, reference: &str) -> String {
        let file = self.target.pictures.get(reference).map_or(reference, String::as_str);
        if reference.is_empty() || !Path::new(file).is_file() {
            return String::new();
        }
        let name = || format!("Images/{}.{}", folder_name(&model::create_id()), archive::suffix(file));
        self.images.entry(file.to_owned()).or_insert_with(name).clone()
    }

    fn state(&mut self, look: &Appearance) -> Value {
        let style = &look.style;
        let mut state = json!({
            "FontFamily": style.family,
            "FontSize": style.size,
            "FontStyle": match (style.bold, style.italic) {
                (true, true) => "Bold Italic",
                (true, false) => "Bold",
                (false, true) => "Italic",
                (false, false) => "Regular",
            },
            "FontUnderline": style.underline,
            "OutlineThickness": 2,
            "ShowTitle": style.visible,
            "Title": look.title,
            "TitleAlignment": model::alignment_name(style.alignment),
            "TitleColor": color::name(style.color),
        });
        let image = self.image(&look.image);
        if let (Some(state), false) = (state.as_object_mut(), image.is_empty()) {
            state.insert("Image".to_owned(), image.into());
        }
        state
    }

    fn lose(&mut self, instance: &Instance) {
        let name = find_action(self.target.actions, &instance.action).map_or(&instance.action, |action| &action.name);
        *self.lost.entry(name.clone()).or_default() += 1;
    }

    /// Returns nothing if there is no such thing in Elgato's app.
    fn action(&mut self, instance: &Instance) -> Option<Value> {
        let definition = find_action(self.target.actions, &instance.action);
        let mut plugin = Value::Null;
        let (name, uuid, settings) = if instance.action.starts_with("kachel.") {
            let Some((name, uuid, plugin_name, plugin_id, settings)) = counterpart(&instance.action, &instance.settings) else {
                self.lose(instance);
                return None;
            };
            let [uuid, plugin_id] = [uuid, plugin_id].map(|id| format!("com.elgato.streamdeck.{id}"));
            plugin = json!({"Name": plugin_name, "UUID": plugin_id, "Version": "1.0"});
            self.required.insert(plugin_id);
            (name.to_owned(), uuid, settings)
        } else if definition.is_some_and(|action| action.opens_view) {
            self.lose(instance); // Elgato's app has no deck apps
            return None;
        } else {
            let own = definition.and_then(|action| action.backend.strip_prefix("plugin:"));
            if let Some(info) = own.and_then(|own| self.target.plugins.iter().find(|plugin| plugin.uuid == own)) {
                plugin = json!({"Name": info.name, "UUID": info.uuid, "Version": info.version});
                self.required.insert(info.uuid.clone());
            }
            (definition.map_or(&instance.action, |action| &action.name).clone(), instance.action.clone(), json!(instance.settings))
        };
        let states: Vec<Value> = instance.appearance.iter().map(|look| self.state(look)).collect();
        let mut json = json!({
            "ActionID": model::create_id(),
            "LinkedTitle": true,
            "Name": name,
            "Resources": if instance.resources.is_empty() { Value::Null } else { json!(instance.resources) },
            "Settings": settings,
            "State": instance.state,
            "States": states,
            "UUID": uuid,
        });
        let lanes = if instance.action == model::KEY_LOGIC { 1 } else { model::lanes(&instance.action) };
        if instance.steps.iter().any(|step| step.lane >= lanes) {
            self.lose(instance); // only what a normal press does is left
        }
        let mut lists = Vec::new();
        for lane in 0..lanes {
            let steps: Vec<Value> = instance.steps.iter().filter(|step| step.lane == lane).filter_map(|step| self.action(step)).collect();
            lists.push(json!({"Actions": steps}));
        }
        if let Some(json) = json.as_object_mut() {
            if !plugin.is_null() {
                json.insert("Plugin".to_owned(), plugin);
            }
            if lanes > 0 {
                json.insert("Actions".to_owned(), lists.into());
            }
        }
        Some(json)
    }

    fn page(&mut self, folder: &str, page: &Page) -> io::Result<()> {
        self.images.clear();
        let (mut keys, mut dials) = (Object::new(), Object::new());
        for (slot, instance) in &page.keys {
            // Nobody knows what Elgato's own actions look like on a dial.
            if model::is_dial(*slot) && instance.action.starts_with("kachel.") {
                self.lose(instance);
                continue;
            }
            if let Some(action) = self.action(instance) {
                if model::is_dial(*slot) {
                    dials.insert(format!("{},0", slot - model::FIRST_DIAL), action);
                } else {
                    let columns = self.target.grid.columns.max(1);
                    keys.insert(format!("{},{}", slot % columns, slot / columns), action);
                }
            }
        }
        let list = |actions: Object| if actions.is_empty() { Value::Null } else { actions.into() };
        let mut controllers = vec![json!({"Actions": list(keys), "Type": "Keypad"})];
        if self.target.grid.dials > 0 {
            controllers.push(json!({"Actions": list(dials), "Type": "Encoder"}));
        }
        let folder = format!("{folder}/Profiles/{}", normal_id(&page.id).to_uppercase());
        self.json(&format!("{folder}/manifest.json"), &json!({"Controllers": controllers, "Icon": "", "Name": ""}))?;
        self.pictures(&folder)
    }

    fn pictures(&mut self, folder: &str) -> io::Result<()> {
        for (path, name) in std::mem::take(&mut self.images) {
            self.file(&format!("{folder}/{name}"), &fs::read(path)?)?;
        }
        Ok(())
    }
}

pub fn write(file: &str, profile: &Profile, target: &Target) -> io::Result<Lost> {
    let mut profile = profile.clone();
    // IDs that someone typed into a file by hand are no names for folders there.
    let ids: HashMap<String, String> = profile.pages.iter().filter(|page| normal_id(&page.id).is_empty()).map(|page| (page.id.clone(), model::create_id())).collect();
    for page in &mut profile.pages {
        for id in [&mut page.id, &mut page.parent] {
            if let Some(new) = ids.get(id) {
                new.clone_into(id);
            }
        }
        page.keys.values_mut().for_each(|instance| instance.replace_id(model::FOLDER_PAGE, &ids));
    }
    let id = Some(normal_id(&profile.id)).filter(|id| !id.is_empty()).unwrap_or_else(model::create_id);
    let folder = format!("Profiles/{}.sdProfile", id.to_uppercase());
    let mut writer = Writer { target, zip: zip::ZipWriter::new(Cursor::new(Vec::new())), lost: Lost::new(), required: BTreeSet::new(), images: HashMap::new() };
    // An empty page that is not in the list. Elgato's app writes one as well.
    let default = Page::new("");
    let mut manifest = json!({
        "Device": {"Model": target.model, "UUID": model::create_id()},
        "Name": profile.name,
        "Pages": {"Current": NOBODY, "Default": default.id, "Pages": profile.page_order()},
        "Version": "3.0",
    });
    writer.zip.add_directory("Profiles/", SimpleFileOptions::default())?;
    writer.zip.add_directory(format!("{folder}/"), SimpleFileOptions::default())?;
    let background = writer.image(&profile.background);
    if let (Some(manifest), false) = (manifest.as_object_mut(), background.is_empty()) {
        manifest.insert("Backgrounds".to_owned(), json!({"Keypad": background}));
    }
    writer.json(&format!("{folder}/manifest.json"), &manifest)?;
    writer.pictures(&folder)?;
    for page in profile.pages.iter().chain([&default]) {
        writer.page(&folder, page)?;
    }
    let package = json!({
        "AppVersion": "7.6.0.23012",
        "DeviceModel": target.model,
        "DeviceSettings": null,
        "FormatVersion": 1,
        "OSType": "Windows",
        "OSVersion": "10.0.26200",
        "RequiredPlugins": writer.required,
    });
    writer.json("package.json", &package)?;
    // Keys can contain passwords, so nobody else gets to read it.
    files::write_atomically(Path::new(file), &writer.zip.finish()?.into_inner(), 0o600)?;
    Ok(writer.lost)
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used, clippy::indexing_slicing)]
    use super::*;
    use crate::elgato;
    use crate::store::Store;

    const GRID: Grid = Grid { columns: 8, rows: 4, dials: 2 };

    fn instance(action: &str, settings: Value) -> Instance {
        Instance { settings: settings.as_object().unwrap().clone(), ..Instance::new(action, None) }
    }

    fn action(uuid: &str, backend: &str) -> Action {
        Action { uuid: uuid.into(), name: format!("Name of {uuid}"), backend: backend.into(), states: vec![model::State::default()], ..Action::default() }
    }

    /// Everything that comes back must be what went out.
    #[test]
    fn what_goes_out_comes_back() {
        let folder = tempfile::tempdir().unwrap();
        let path = |name: &str| files::text(&folder.path().join(name));
        fs::write(path("picture.png"), "a picture").unwrap();
        fs::write(path("icon.png"), "an icon").unwrap();
        let actions: Vec<(&str, Value)> = vec![
            ("kachel.hotkey", json!({"keys": "Meta+Ctrl+Shift+F5"})),
            ("kachel.hotkey", json!({"keys": "Num+5"})),
            ("kachel.hotkey", json!({"keys": "Ctrl++"})),
            ("kachel.hotkey", json!({"keys": ""})),
            ("kachel.hotkey.switch", json!({"keys": "Alt+A", "keys2": "Esc"})),
            ("kachel.text", json!({"text": "Grüße", "enter": true})),
            ("kachel.website", json!({"url": "https://kde.org"})),
            ("kachel.open", json!({"path": "/usr/bin/ls"})),
            ("kachel.media", json!({"command": "next"})),
            ("kachel.volume", json!({"command": "down"})),
            ("kachel.brightness", json!({"mode": "decrease", "value": 10})),
            ("kachel.brightness", json!({"mode": "set", "value": 25})),
            (model::NEXT_PAGE, json!({})),
            ("kachel.page.goto", json!({"page": 3})),
            ("kachel.sleep", json!({})),
            ("kachel.sound", json!({"path": "/a.mp3", "volume": 40})),
            ("kachel.sound.stop", json!({})),
            (model::SWITCH_PROFILE, json!({"profile": "0f7c2670-56e3-4e2f-a648-473c571c8c46", "page": 2})),
            ("kachel.timer", json!({"seconds": 90})),
            ("com.example.do", json!({"a": [1, {"b": null}]})),
        ];
        let mut definitions: Vec<Action> = actions.iter().map(|(uuid, _)| action(uuid, "b")).collect();
        definitions.extend([model::FOLDER, model::BACK, model::MULTI, model::MULTI_SWITCH, model::KEY_LOGIC, model::DELAY].map(|uuid| action(uuid, "b")));
        for action in definitions.iter_mut().filter(|action| action.uuid == "com.example.do") {
            action.backend = "plugin:com.example".into();
            action.supports_dials = true;
        }

        let mut profile = Profile::new("Name");
        let first = profile.first_page();
        let mut child = Page::new(&first);
        child.keys.insert(0, instance(model::BACK, json!({})));
        let page = &mut profile.pages[0];
        for (key, (action, settings)) in (0..).zip(&actions) {
            page.keys.insert(key, instance(action, settings.clone()));
        }
        let look = &mut page.keys.get_mut(&0).unwrap().appearance[0];
        look.title = "Two\nlines".into();
        look.style = model::Style { size: 17, bold: true, italic: true, underline: true, color: 0xff12_3456, family: "Hack".into(), ..look.style.clone() };
        look.image = path("picture.png");
        page.keys.get_mut(&1).unwrap().appearance[0].image = "icon:folder".into();
        page.keys.insert(24, instance(model::FOLDER, json!({"page": child.id})));
        let steps = |lanes: &[i32]| lanes.iter().map(|lane| Instance { lane: *lane, ..instance(model::DELAY, json!({"duration": 70 + lane})) }).collect();
        page.keys.insert(25, Instance { steps: steps(&[0, 0]), ..instance(model::MULTI, json!({})) });
        page.keys.insert(26, Instance { steps: steps(&[0, 1]), ..instance(model::MULTI_SWITCH, json!({})) });
        page.keys.insert(model::FIRST_DIAL + 1, instance("com.example.do", json!({"dial": 1})));
        profile.pages.push(child);
        profile.pages.push(Page::new(""));
        profile.background = path("icon.png");

        let plugins = [PluginInfo { uuid: "com.example".into(), name: "Example".into(), version: "2.1".into() }];
        let pictures = HashMap::from([("icon:folder".to_owned(), path("icon.png"))]);
        let target = Target { model: "20GAT9901", grid: GRID, actions: &definitions, plugins: &plugins, pictures: &pictures };
        let file = path("a.streamDeckProfile");
        assert!(write(&file, &profile, &target).unwrap().is_empty());

        let store = Store::new(&path("store"));
        let back = elgato::read(&file, GRID, &definitions, &store).unwrap();
        assert!(back.outside == 0 && back.unsupported.is_empty() && back.plugins.is_empty());
        let read = &back.profiles[0];
        assert_eq!((&read.id, &read.name, read.pages.len(), read.page_order().len()), (&profile.id, &profile.name, 3, 2));
        let (before, after) = (profile.page(&first).unwrap(), read.page(&read.first_page()).unwrap());
        assert_eq!(before.keys.keys().collect::<Vec<_>>(), after.keys.keys().collect::<Vec<_>>());
        for (key, old) in &before.keys {
            let new = &after.keys[key];
            assert_eq!(
                (&old.action, old.appearance[0].title.as_str(), &old.appearance[0].style),
                (&new.action, new.appearance[0].title.as_str(), &new.appearance[0].style)
            );
            if !old.is_folder() {
                assert_eq!(old.settings, new.settings, "{}", old.action);
            }
            let brief = |instance: &Instance| instance.steps.iter().map(|step| (step.lane, step.action.clone(), step.settings.clone())).collect::<Vec<_>>();
            assert_eq!(brief(old), brief(new));
        }
        assert_eq!(fs::read(&read.background).unwrap(), b"an icon");
        assert_eq!(fs::read(&after.keys[&0].appearance[0].image).unwrap(), b"a picture");
        assert_eq!(fs::read(&after.keys[&1].appearance[0].image).unwrap(), b"an icon");
        let opened = after.keys[&24].settings.string(model::FOLDER_PAGE);
        assert_eq!(read.page(&opened).map(|page| (page.parent.clone(), page.keys[&0].action.clone())), Some((after.id.clone(), model::BACK.to_owned())));

        // The same files and names as in one made by Elgato's app.
        let mut zip = zip::ZipArchive::new(fs::File::open(&file).unwrap()).unwrap();
        let mut json = |name: &str| -> Value { serde_json::from_reader(zip.by_name(name).unwrap()).unwrap() };
        let package = json("package.json");
        assert_eq!(
            package.as_object().unwrap().keys().collect::<Vec<_>>(),
            ["AppVersion", "DeviceModel", "DeviceSettings", "FormatVersion", "OSType", "OSVersion", "RequiredPlugins"]
        );
        assert!(package["RequiredPlugins"].as_array().unwrap().contains(&json!("com.example")));
        let folder = format!("Profiles/{}.sdProfile", profile.id.to_uppercase());
        let manifest = json(&format!("{folder}/manifest.json"));
        assert_eq!(manifest["Pages"]["Pages"], json!(profile.page_order()));
        let page = json(&format!("{folder}/Profiles/{}/manifest.json", first.to_uppercase()));
        let key = &page["Controllers"][0]["Actions"]["0,0"];
        assert_eq!(
            key.as_object().unwrap().keys().collect::<Vec<_>>(),
            ["ActionID", "LinkedTitle", "Name", "Plugin", "Resources", "Settings", "State", "States", "UUID"]
        );
        assert_eq!(key["Plugin"], json!({"Name": "Activate a Key Command", "UUID": "com.elgato.streamdeck.system.hotkey", "Version": "1.0"}));
        let hotkey = json!({"KeyCmd": true, "KeyCtrl": true, "KeyModifiers": 11, "KeyOption": false, "KeyShift": true, "NativeCode": 116, "QTKeyCode": 0x0100_0034, "VKeyCode": 116});
        assert_eq!(key["Settings"]["Hotkeys"][0], hotkey);
        assert_eq!(key["Settings"]["Hotkeys"][3]["QTKeyCode"], 33_554_431);
        assert_eq!(page["Controllers"][1]["Actions"]["1,0"]["UUID"], "com.example.do");
    }

    #[test]
    fn says_what_is_lost() {
        let folder = tempfile::tempdir().unwrap();
        let mut profile = Profile::new("Name");
        let page = &mut profile.pages[0];
        let step = |lane| Instance { lane, ..instance("kachel.text", json!({"text": "x"})) };
        page.keys.insert(0, instance("kachel.nowplaying", json!({})));
        page.keys.insert(model::FIRST_DIAL, instance("kachel.volume", json!({})));
        page.keys.insert(1, instance("kachel.volume", json!({"command": "up", "target": "firefox"})));
        page.keys.insert(2, Instance { steps: vec![step(0), step(2)], ..instance(model::KEY_LOGIC, json!({})) });
        page.keys.insert(3, Instance { steps: vec![step(0)], ..instance(model::KEY_LOGIC, json!({})) });
        page.keys.insert(4, instance("kachel.hotkey", json!({"keys": "Bluetooth"})));
        page.keys.insert(5, instance("com.elgato.streamdeck.obs.scene", json!({"sceneId": 1})));
        page.keys.insert(6, instance("com.example.rooms", json!({})));
        let rooms = Action { uuid: "com.example.rooms".into(), name: "Rooms".into(), opens_view: true, ..Action::default() };
        let target = Target { model: "", grid: GRID, actions: &[rooms], plugins: &[], pictures: &HashMap::new() };
        let file = files::text(&folder.path().join("a"));
        let lost = write(&file, &profile, &target).unwrap();
        let expected =
            ["Rooms", "kachel.hotkey", "kachel.keylogic", "kachel.nowplaying", "kachel.volume"].map(|name| (name.to_owned(), if name == "kachel.volume" { 2 } else { 1 }));
        assert_eq!(lost, Lost::from(expected));
        let back = elgato::read(&file, GRID, &[], &Store::new(&files::text(folder.path()))).unwrap();
        let page = &back.profiles[0].pages[0];
        assert_eq!(
            page.keys.iter().map(|(key, key_action)| (*key, key_action.action.as_str())).collect::<Vec<_>>(),
            [(2, model::MULTI), (3, model::MULTI), (5, "com.elgato.streamdeck.obs.scene")]
        );
        assert_eq!(page.keys[&5].settings.int("sceneId"), Some(1));
    }
}
