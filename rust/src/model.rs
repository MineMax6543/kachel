// SPDX-License-Identifier: GPL-3.0-or-later
//! Profiles, their pages, and the actions on the keys. The file format is described in
//! docs/profile-format.md.

use std::collections::{BTreeMap, HashMap};

use serde_json::{Value, json};

use crate::color;
pub use crate::ffi::{Action, Alignment, Appearance, Device, Event, ProfileOptions, State, Style};
use crate::json::{Lenient, Object};

/// Actions that the controller itself needs to know about.
pub const FOLDER: &str = "kachel.folder";
pub const BACK: &str = "kachel.folder.back";
/// Setting of a folder key: the ID of the page it opens.
pub const FOLDER_PAGE: &str = "page";
/// Shows the profile whose ID is in the setting below.
pub const SWITCH_PROFILE: &str = "kachel.profile.switch";
pub const TARGET_PROFILE: &str = "profile";

pub const NEXT_PAGE: &str = "kachel.page.next";
pub const PREVIOUS_PAGE: &str = "kachel.page.previous";

// Actions made of other ones, their steps
/// Does its steps one after the other.
pub const MULTI: &str = "kachel.multi";
/// Has two lists of steps and alternates between them.
pub const MULTI_SWITCH: &str = "kachel.multi.switch";
/// Does one of its steps.
pub const RANDOM: &str = "kachel.multi.random";
/// Tells apart how the key is pressed.
pub const KEY_LOGIC: &str = "kachel.keylogic";
/// Only a step: waits for as many milliseconds as its setting says.
pub const DELAY: &str = "kachel.multi.delay";
pub const DELAY_TIME: &str = "duration";
/// Of a dial: a list of steps each for turning it left, right, pressing it and touching the strip.
pub const DIAL: &str = "kachel.dial";

const FORMAT_VERSION: i32 = 1;

/// Dials take the places from here on, far behind the last key of any deck.
pub const FIRST_DIAL: i32 = 1000;

/// Stands for the small screen of the Neo wherever keys and dials have a number.
pub const INFO_BAR: i32 = 2000;

pub fn is_dial(slot: i32) -> bool {
    (FIRST_DIAL..INFO_BAR).contains(&slot)
}

/// The size of a deck.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Grid {
    pub columns: i32,
    pub rows: i32,
    pub dials: i32,
}

impl Grid {
    pub fn key(self, column: i32, row: i32) -> Option<i32> {
        ((0..self.columns).contains(&column) && (0..self.rows).contains(&row)).then_some(row * self.columns + column)
    }

    pub fn dial(self, index: i32) -> Option<i32> {
        (0..self.dials).contains(&index).then_some(FIRST_DIAL + index)
    }

    pub fn is_key(self, slot: i32) -> bool {
        (0..self.columns * self.rows).contains(&slot)
    }

    /// Whether there is a key or dial of this number.
    pub fn has(self, slot: i32) -> bool {
        self.is_key(slot) || self.dial(slot - FIRST_DIAL).is_some()
    }

    /// Whether there is room for apps that fill the deck: not on Mini, Neo, + and Pedal.
    pub fn fits_deck_apps(self) -> bool {
        self.columns >= 5 && self.rows >= 3
    }

    /// All keys, then all dials.
    pub fn slots(self) -> impl Iterator<Item = i32> {
        (0..self.columns * self.rows).chain(FIRST_DIAL..FIRST_DIAL + self.dials)
    }
}

/// How many lists of steps an action has.
pub fn lanes(action: &str) -> i32 {
    match action {
        MULTI | RANDOM => 1,
        MULTI_SWITCH => 2,
        KEY_LOGIC => 3,
        DIAL => 4,
        _ => 0,
    }
}

/// Whether the action can be a step. Folders belong to a key, and steps have none of their own.
pub fn can_be_step(action: &str) -> bool {
    lanes(action) == 0 && action != FOLDER && action != BACK
}

/// A new random ID, safe to use as a file name.
pub fn create_id() -> String {
    uuid::Uuid::new_v4().to_string()
}

impl Default for Style {
    fn default() -> Self {
        Self { visible: true, alignment: Alignment::Bottom, color: 0xffff_ffff, family: String::new(), size: 12, bold: false, italic: false, underline: false }
    }
}

impl Default for State {
    fn default() -> Self {
        Self {
            image: String::new(),
            name: String::new(),
            title: String::new(),
            show_title: true,
            title_alignment: String::new(),
            title_color: String::new(),
            font_family: String::new(),
            font_size: 0,
            font_style: String::new(),
            font_underline: false,
        }
    }
}

pub fn alignment(name: &str) -> Alignment {
    match name {
        "top" => Alignment::Top,
        "middle" => Alignment::Middle,
        _ => Alignment::Bottom,
    }
}

pub fn alignment_name(alignment: Alignment) -> &'static str {
    match alignment {
        Alignment::Top => "top",
        Alignment::Middle => "middle",
        _ => "bottom",
    }
}

fn mentions(text: &str, word: &str) -> bool {
    text.to_ascii_lowercase().contains(word)
}

impl Style {
    pub fn from_state(state: &State) -> Self {
        let mut style = Self {
            visible: state.show_title,
            alignment: alignment(&state.title_alignment),
            color: color::parse(&state.title_color).unwrap_or(0xffff_ffff),
            family: state.font_family.clone(),
            underline: state.font_underline,
            ..Self::default()
        };
        style.set_font(state.font_size, &state.font_style);
        style
    }

    /// Sizes below 1 mean the default. @p names are those of font styles, like "Bold Italic".
    pub fn set_font(&mut self, size: i32, names: &str) {
        if size > 0 {
            self.size = size.clamp(6, 36);
        }
        self.bold = mentions(names, "bold");
        self.italic = mentions(names, "italic");
    }

    fn from_json(json: &Object) -> Self {
        Self {
            visible: json.flag("visible").unwrap_or(true),
            alignment: alignment(json.text("alignment").unwrap_or_default()),
            color: json.text("color").and_then(color::parse).unwrap_or(0xffff_ffff),
            family: json.string("family"),
            size: json.int("size").unwrap_or(12).clamp(6, 36),
            bold: json.flag("bold").unwrap_or(false),
            italic: json.flag("italic").unwrap_or(false),
            underline: json.flag("underline").unwrap_or(false),
        }
    }

    pub fn to_json(&self) -> Value {
        json!({
            "visible": self.visible,
            "alignment": alignment_name(self.alignment),
            "color": color::name(self.color),
            "family": self.family,
            "size": self.size,
            "bold": self.bold,
            "italic": self.italic,
            "underline": self.underline,
        })
    }
}

/// An action placed on a key.
#[derive(Clone, Debug, PartialEq)]
pub struct Instance {
    /// Identifies this instance towards plugins; unique and never reused.
    pub context: String,
    pub action: String,
    pub settings: Object,
    pub resources: Object,
    pub state: i32,
    /// One entry per state, never empty.
    pub appearance: Vec<Appearance>,
    /// The actions that this one is made of. They have no steps themselves.
    pub steps: Vec<Instance>,
    /// Of a step: the list it is in.
    pub lane: i32,
}

impl Instance {
    /// Without a definition, it is a key whose action is not installed.
    pub fn new(uuid: &str, definition: Option<&Action>) -> Self {
        let mut appearance: Vec<Appearance> = definition
            .map(|action| action.states.iter().map(|state| Appearance { style: Style::from_state(state), ..Appearance::default() }).collect())
            .unwrap_or_default();
        if appearance.is_empty() {
            appearance.push(Appearance::default());
        }
        Self {
            context: create_id(),
            action: definition.map_or(uuid, |action| &action.uuid).to_owned(),
            settings: Object::new(),
            resources: Object::new(),
            state: 0,
            appearance,
            steps: Vec::new(),
            lane: 0,
        }
    }

    pub fn from_json(json: &Object) -> Option<Self> {
        let mut appearance: Vec<Appearance> = json
            .list("states")
            .iter()
            .map(|state| Appearance {
                title: state.string("title"),
                image: state.string("image"),
                style: state.object("style").map(Style::from_json).unwrap_or_default(),
            })
            .collect();
        if appearance.is_empty() {
            appearance.push(Appearance::default());
        }
        let instance = Self {
            context: json.string("context"),
            action: json.string("action"),
            settings: json.object("settings").cloned().unwrap_or_default(),
            resources: json.object("resources").cloned().unwrap_or_default(),
            state: json.int("state").unwrap_or(0).clamp(0, appearance.len() as i32 - 1),
            appearance,
            steps: Vec::new(),
            lane: json.int("lane").unwrap_or(0),
        };
        let last = lanes(&instance.action) - 1;
        let steps = json.list("steps").iter().filter_map(|step| Self::from_json(step.as_object()?)).filter(|step| can_be_step(&step.action));
        let instance = Self { steps: steps.filter(|step| (0..=last).contains(&step.lane)).collect(), ..instance };
        (!instance.context.is_empty() && !instance.action.is_empty()).then_some(instance)
    }

    fn to_json(&self) -> Value {
        let states: Vec<Value> = self.appearance.iter().map(|state| json!({"title": state.title, "image": state.image, "style": state.style.to_json()})).collect();
        let mut json = json!({"context": self.context, "action": self.action, "settings": self.settings, "state": self.state, "states": states});
        if let (Some(object), false) = (json.as_object_mut(), self.resources.is_empty()) {
            object.insert("resources".to_owned(), Value::Object(self.resources.clone()));
        }
        if let (Some(object), true) = (json.as_object_mut(), lanes(&self.action) > 0) {
            object.insert("steps".to_owned(), self.steps.iter().map(Self::to_json).collect());
        }
        if let (Some(object), true) = (json.as_object_mut(), self.lane > 0) {
            object.insert("lane".to_owned(), self.lane.into());
        }
        json
    }

    pub fn is_folder(&self) -> bool {
        self.action == FOLDER
    }

    /// Itself and its steps.
    pub fn family(&self) -> impl Iterator<Item = &Self> {
        std::iter::once(self).chain(&self.steps)
    }

    /// Calls @p change for itself and its steps.
    pub fn change_all(&mut self, change: &mut impl FnMut(&mut Self)) {
        change(self);
        self.steps.iter_mut().for_each(change);
    }

    /// Turns this into a copy that shares no ID with the original.
    pub fn renew(&mut self) {
        self.change_all(&mut |instance| instance.context = create_id());
    }

    /// Replaces the ID in a setting if it is among the old ones in @p ids.
    pub fn replace_id(&mut self, setting: &str, ids: &HashMap<String, String>) {
        if let Some(Value::String(id)) = self.settings.get_mut(setting)
            && let Some(new) = ids.get(id)
        {
            new.clone_into(id);
        }
    }

    /// The look for the state it is in.
    pub fn current(&self) -> Appearance {
        let index = (self.state.max(0) as usize).min(self.appearance.len().saturating_sub(1));
        self.appearance.get(index).cloned().unwrap_or_default()
    }
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Page {
    pub id: String,
    /// The page a folder was created on; empty for normal pages.
    pub parent: String,
    /// Dials are in here as well, see `FIRST_DIAL`.
    pub keys: BTreeMap<i32, Instance>,
}

impl Page {
    pub fn new(parent: &str) -> Self {
        Self { id: create_id(), parent: parent.to_owned(), keys: BTreeMap::new() }
    }

    pub fn is_folder(&self) -> bool {
        !self.parent.is_empty()
    }
}

impl Default for ProfileOptions {
    fn default() -> Self {
        Self { carousel: true, resume: false, page_keys: true, last_page_key: false, brightness: -1 }
    }
}

impl ProfileOptions {
    /// What is missing keeps its default: older files have none of these.
    fn from_json(json: &Object) -> Self {
        let default = Self::default();
        Self {
            carousel: json.flag("carousel").unwrap_or(default.carousel),
            resume: json.flag("resume").unwrap_or(default.resume),
            page_keys: json.flag("pageKeys").unwrap_or(default.page_keys),
            last_page_key: json.flag("lastPageKey").unwrap_or(default.last_page_key),
            // Never dark, or the deck would look broken.
            brightness: json.int("brightness").filter(|percent| *percent >= 0).map_or(default.brightness, |percent| percent.clamp(5, 100)),
        }
    }

    fn to_json(self) -> Value {
        let mut json = json!({"carousel": self.carousel, "resume": self.resume, "pageKeys": self.page_keys, "lastPageKey": self.last_page_key});
        if let (Some(object), true) = (json.as_object_mut(), self.brightness >= 0) {
            object.insert("brightness".to_owned(), self.brightness.into());
        }
        json
    }
}

/// A named set of pages and folders. Always has at least one normal page.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Profile {
    pub id: String,
    pub name: String,
    pub pages: Vec<Page>,
    /// IDs of the apps that bring this profile up.
    pub apps: Vec<String>,
    pub options: ProfileOptions,
    /// File with a picture behind all keys, or empty.
    pub background: String,
}

impl Profile {
    pub fn new(name: &str) -> Self {
        Self { id: create_id(), name: name.to_owned(), pages: vec![Page::new("")], ..Self::default() }
    }

    pub fn from_json(json: &Object) -> Option<Self> {
        let text = |value: &Value| match value {
            Value::String(text) => text.clone(),
            Value::Number(number) => number.to_string(),
            Value::Bool(flag) => flag.to_string(),
            _ => String::new(),
        };
        let mut profile = Self {
            id: json.string("id"),
            name: json.string("name"),
            pages: Vec::new(),
            apps: match json.get("apps") {
                Some(Value::Array(apps)) => apps.iter().map(text).collect(),
                Some(Value::String(app)) => vec![app.clone()],
                _ => Vec::new(),
            },
            options: json.object("options").map(ProfileOptions::from_json).unwrap_or_default(),
            background: json.string("background"),
        };
        if profile.id.is_empty() || json.int("version") != Some(FORMAT_VERSION) {
            return None;
        }
        for page in json.list("pages") {
            let mut read = Page { id: page.string("id"), parent: page.string("parent"), keys: BTreeMap::new() };
            if read.id.is_empty() {
                continue;
            }
            for (list, first) in [("keys", 0), ("dials", FIRST_DIAL)] {
                for (key, value) in page.object(list).into_iter().flatten() {
                    let number = key.parse::<i32>().ok().filter(|number| *number < FIRST_DIAL && (first == 0 || *number >= 0));
                    if let (Some(number), Some(instance)) = (number, value.as_object().and_then(Instance::from_json)) {
                        read.keys.insert(first + number, instance);
                    }
                }
            }
            profile.pages.push(read);
        }
        profile.ensure_page();
        Some(profile)
    }

    pub fn to_json(&self) -> Object {
        let pages: Vec<Value> = self
            .pages
            .iter()
            .map(|page| {
                let list = |dials: bool| -> Object {
                    let first = if dials { FIRST_DIAL } else { 0 };
                    page.keys.iter().filter(|(slot, _)| is_dial(**slot) == dials).map(|(slot, instance)| ((slot - first).to_string(), instance.to_json())).collect()
                };
                let mut json = json!({"id": page.id, "parent": page.parent, "keys": list(false)});
                let dials = list(true);
                if let (Some(json), false) = (json.as_object_mut(), dials.is_empty()) {
                    json.insert("dials".to_owned(), Value::Object(dials));
                }
                json
            })
            .collect();
        match json!({"version": FORMAT_VERSION, "id": self.id, "name": self.name, "pages": pages, "apps": self.apps, "options": self.options.to_json()}) {
            Value::Object(mut object) => {
                if !self.background.is_empty() {
                    object.insert("background".to_owned(), self.background.clone().into());
                }
                object
            }
            _ => Object::new(),
        }
    }

    pub fn page(&self, id: &str) -> Option<&Page> {
        self.pages.iter().find(|page| page.id == id)
    }

    pub fn page_mut(&mut self, id: &str) -> Option<&mut Page> {
        self.pages.iter_mut().find(|page| page.id == id)
    }

    /// The normal pages in display order.
    pub fn page_order(&self) -> Vec<String> {
        self.pages.iter().filter(|page| !page.is_folder()).map(|page| page.id.clone()).collect()
    }

    pub fn first_page(&self) -> String {
        self.pages.iter().find(|page| !page.is_folder()).map(|page| page.id.clone()).unwrap_or_default()
    }

    /// Turns this into a copy that shares no ID with the original. What it is about stays the same.
    pub fn renew(&mut self) {
        self.id = create_id();
        let pages: HashMap<String, String> = self.pages.iter().map(|page| (page.id.clone(), create_id())).collect();
        for page in &mut self.pages {
            for id in [&mut page.id, &mut page.parent] {
                if let Some(new) = pages.get(id) {
                    new.clone_into(id);
                }
            }
            for instance in page.keys.values_mut() {
                instance.renew();
                if instance.is_folder() {
                    instance.replace_id(FOLDER_PAGE, &pages);
                }
            }
        }
    }

    /// Calls @p change for everything on the keys, including steps.
    pub fn change_instances(&mut self, mut change: impl FnMut(&mut Instance)) {
        for instance in self.pages.iter_mut().flat_map(|page| page.keys.values_mut()) {
            instance.change_all(&mut change);
        }
    }

    pub fn key_count(&self) -> usize {
        self.pages.iter().map(|page| page.keys.len()).sum()
    }

    pub fn contexts(&self) -> impl Iterator<Item = &String> {
        self.pages.iter().flat_map(|page| page.keys.values()).flat_map(Instance::family).map(|instance| &instance.context)
    }

    /// Removes a page and every folder below it.
    pub fn remove_page(&mut self, id: &str) {
        let mut pending = vec![id.to_owned()];
        while let Some(current) = pending.pop() {
            pending.extend(self.pages.iter().filter(|page| page.parent == current).map(|page| page.id.clone()));
            self.pages.retain(|page| page.id != current);
        }
        self.ensure_page();
    }

    pub fn ensure_page(&mut self) {
        if self.pages.iter().all(Page::is_folder) {
            self.pages.insert(0, Page::new(""));
        }
    }
}

/// UUIDs are compared without case: some plugins are inconsistent about it.
pub fn find_action<'a>(actions: &'a [Action], uuid: &str) -> Option<&'a Action> {
    actions.iter().find(|action| action.uuid.eq_ignore_ascii_case(uuid))
}
