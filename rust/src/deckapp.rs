// SPDX-License-Identifier: GPL-3.0-or-later
//! Deck apps of plugins, as described in docs/deck-apps.md: what a plugin has put on the deck, and
//! what it still has to answer. Drawing and scrolling are up to the controller of the deck.

use std::collections::HashSet;

use serde_json::Value;

use crate::ffi::{AppKey, AppPopout};
use crate::json::{self, Lenient, Object};
use crate::model::{Action, Event};

/// The version of the standard that is spoken here.
pub const VERSION: i32 = 1;
/// Counts the additions to this version.
pub const MINOR: i32 = 1;
/// The file next to the manifest that names the deck apps of a plugin. It is not part of the
/// manifest, because Elgato's tools refuse manifests with anything they do not know.
pub const FILE: &str = "deck-apps.json";
/// Lists are to be browsed, not to be searched.
const MOST_KEYS: usize = 500;
const MOST_OPTIONS: usize = 8;

/// Marks the actions that @p file names as deck apps. Those of a newer version stay normal keys,
/// so that the plugin can do something else instead.
pub fn mark(actions: &mut [Action], file: &Object) {
    if file.int("version") != Some(VERSION) {
        return;
    }
    let names: Vec<&str> = file.list("actions").iter().filter_map(Value::as_str).collect();
    for action in actions.iter_mut().filter(|action| action.supports_keys && names.iter().any(|name| name.eq_ignore_ascii_case(&action.uuid))) {
        action.opens_view = true;
        action.acts_on_press = false;
        action.supports_dials = false;
        action.in_multi_actions = false;
        action.in_key_logic = false;
        action.automatic_states = false;
    }
}

/// What is wrong with this file, for whoever wrote it.
pub fn problem(actions: &[Action], text: &[u8]) -> Option<String> {
    let file = match json::parse(text) {
        Ok(Value::Object(file)) => file,
        Ok(_) => return Some("it is not an object".to_owned()),
        Err(detail) => return Some(detail),
    };
    if file.int("version") != Some(VERSION) {
        return Some(format!("“version” is not {VERSION}, so its actions are normal keys"));
    }
    if !file.get("actions").is_some_and(Value::is_array) {
        return Some("“actions” is not a list".to_owned());
    }
    let fits = |name: &Value| name.as_str().is_some_and(|name| actions.iter().any(|action| action.opens_view && action.uuid.eq_ignore_ascii_case(name)));
    file.list("actions").iter().find(|name| !fits(name)).map(|name| format!("the manifest has no action {name} for keys"))
}

/// A deck app that is open.
pub struct Session {
    /// The UUID of the plugin.
    pub plugin: String,
    /// The key it was opened with, which may be gone when the app closes.
    pub owner: Event,
    pub page: String,
    pub keys: Vec<AppKey>,
    /// The plugin shows another page when the user goes back.
    goes_back: bool,
    /// It was asked to, but has not done it yet.
    waiting: bool,
    held: Option<String>,
    /// The ID of a key, and the options beside it.
    popout: Option<(String, Vec<AppKey>)>,
    /// The key of a popout that the plugin has yet to be told is closed.
    pub closed: Option<String>,
}

impl Session {
    pub fn new(plugin: &str, owner: &Event) -> Self {
        Self { plugin: plugin.to_owned(), owner: owner.clone(), page: String::new(), keys: Vec::new(), goes_back: false, waiting: false, held: None, popout: None, closed: None }
    }

    /// Replaces everything. Returns whether this leads back to an earlier page.
    pub fn set(&mut self, payload: &Object) -> Result<bool, String> {
        let page = payload.string("page");
        // It stays open while its page is only refreshed.
        let options = self.popout.as_ref().filter(|_| page == self.page).map_or(&[][..], |(_, options)| options);
        let keys = read(payload, "keys", MOST_KEYS, options)?;
        if self.popout.as_ref().is_some_and(|(anchor, _)| page != self.page || !keys.iter().any(|key| key.id == *anchor)) {
            self.close_popout();
        }
        self.keys = keys;
        self.goes_back = payload.flag("back").unwrap_or(false);
        if page == self.page {
            return Ok(false); // a plugin that does not react keeps nobody from leaving
        }
        self.page = page;
        Ok(std::mem::take(&mut self.waiting))
    }

    /// Changes single keys, found by their ID. Returns whether there is anything new.
    pub fn update(&mut self, payload: &Object) -> Result<bool, String> {
        let list = payload.get("keys").and_then(Value::as_array).ok_or("“keys” is not a list")?;
        if list.iter().any(|change| change.text("id").is_none_or(str::is_empty)) {
            return Err("A key to change has no ID".to_owned());
        }
        let mut changed = false;
        for change in list.iter().filter_map(Value::as_object) {
            let options = self.popout.iter_mut().flat_map(|(_, options)| options);
            if let Some(key) = self.keys.iter_mut().chain(options).find(|key| change.text("id") == Some(&key.id)) {
                let before = key.clone();
                fill(key, change);
                changed |= *key != before;
            }
        }
        Ok(changed)
    }

    /// Opens a popout at a key of the page, in place of any other.
    pub fn open_popout(&mut self, payload: &Object) -> Result<(), String> {
        let anchor = payload.string("key");
        if anchor.is_empty() || !self.keys.iter().any(|key| key.id == anchor) {
            return Err(format!("There is no key with the ID “{anchor}”"));
        }
        let options = read(payload, "options", MOST_OPTIONS, &self.keys)?;
        if options.is_empty() {
            return Err("“options” is empty".to_owned());
        }
        if self.popout.as_ref().is_some_and(|(before, _)| *before != anchor) {
            self.close_popout();
        }
        self.popout = Some((anchor, options));
        Ok(())
    }

    /// Returns whether one was open.
    pub fn close_popout(&mut self) -> bool {
        let Some((anchor, _)) = self.popout.take() else {
            return false;
        };
        self.closed = Some(anchor);
        true
    }

    pub fn popout(&self) -> AppPopout {
        let found = self.popout.as_ref().and_then(|(anchor, options)| Some((self.keys.iter().position(|key| key.id == *anchor)?, options)));
        found.map_or(AppPopout { anchor: -1, options: Vec::new() }, |(at, options)| AppPopout { anchor: i32::try_from(at).unwrap_or(-1), options: options.clone() })
    }

    /// The user goes back. Returns false if that closes the app.
    pub fn back(&mut self) -> bool {
        self.goes_back && !std::mem::replace(&mut self.waiting, true)
    }

    /// The user uses a key. Returns the name of the event for it.
    pub fn press(&mut self, key: &str, held: bool) -> &'static str {
        self.waiting = false; // went on without going back
        self.held = held.then(|| key.to_owned());
        if held { "deckAppKeyDown" } else { "deckAppKeyTap" }
    }

    /// The user held a key long enough.
    pub fn long_press(&mut self) {
        self.waiting = false;
    }

    pub fn release(&mut self) -> Option<String> {
        self.held.take()
    }
}

/// Reads a list of keys. Their IDs must differ from each other and from those of @p others.
fn read(payload: &Object, name: &str, most: usize, others: &[AppKey]) -> Result<Vec<AppKey>, String> {
    let list = payload.get(name).and_then(Value::as_array).ok_or_else(|| format!("“{name}” is not a list"))?;
    if list.len() > most {
        return Err(format!("There are more than {most} {name}"));
    }
    let mut ids: HashSet<String> = others.iter().map(|key| key.id.clone()).collect();
    let mut keys = Vec::with_capacity(list.len());
    for value in list {
        let mut key = AppKey::default();
        if !value.is_null() {
            fill(&mut key, value.as_object().ok_or("A key is neither an object nor null")?);
        }
        if !key.id.is_empty() && !ids.insert(key.id.clone()) {
            return Err(format!("Two keys have the ID “{}”", key.id));
        }
        keys.push(key);
    }
    Ok(keys)
}

/// Takes over the fields that are present. Those of a wrong type count as missing.
fn fill(key: &mut AppKey, from: &Object) {
    for (name, target) in [("id", &mut key.id), ("image", &mut key.image), ("title", &mut key.title), ("name", &mut key.name)] {
        match from.get(name) {
            Some(Value::String(text)) => target.clone_from(text),
            Some(Value::Null) => target.clear(),
            _ => {}
        }
    }
    if let Some(hold) = from.flag("hold") {
        key.hold = hold;
    }
    if let Some(long_press) = from.flag("longPress") {
        key.long_press = long_press;
    }
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used)]
    use super::*;
    use crate::json::parse_object;

    fn session() -> Session {
        Session::new("com.example", &Event::default())
    }
    fn page(name: &str, back: bool) -> Object {
        parse_object(format!(r#"{{"page": "{name}", "back": {back}, "keys": [{{"id": "a"}}]}}"#).as_bytes())
    }

    #[test]
    fn marks_only_what_it_knows() {
        let marked = |file: &str| {
            let mut actions = ["a.one", "a.two"].map(|uuid| Action { uuid: uuid.to_owned(), supports_keys: true, acts_on_press: true, ..Action::default() });
            mark(&mut actions, &parse_object(file.as_bytes()));
            actions.map(|action| (action.opens_view, action.acts_on_press))
        };
        assert_eq!(marked(r#"{"version": 1, "actions": ["A.two", "a.three", 4]}"#), [(false, true), (true, false)]);
        for other in [r#"{"version": 2, "actions": ["a.two"]}"#, r#"{"actions": ["a.two"]}"#, r#"{"version": 1}"#, "nonsense", ""] {
            assert_eq!(marked(other), [(false, true); 2], "{other}");
        }
        let actions = [Action { uuid: "a.one".to_owned(), opens_view: true, ..Action::default() }];
        assert_eq!(problem(&actions, br#"{"version": 1, "actions": ["A.one"]}"#), None);
        for wrong in [&br#"{"version": 1, "actions": ["a.one", "a.typo"]}"#[..], br#"{"version": 2, "actions": ["a.one"]}"#, br#"{"version": 1}"#, b"[]", b"nonsense"] {
            assert!(problem(&actions, wrong).is_some());
        }
    }

    #[test]
    fn takes_all_or_nothing() {
        let mut session = session();
        let good = parse_object(br#"{"keys": [{"id": "a", "title": "A", "hold": true, "new": 1}, null, {"title": "only text"}, {}]}"#);
        assert_eq!(session.set(&good), Ok(false));
        assert_eq!(session.keys.iter().map(|key| (key.id.as_str(), key.title.as_str(), key.hold)).collect::<Vec<_>>(), [("a", "A", true), ("", "", false), ("", "only text", false), ("", "", false)]);
        let many = format!(r#"{{"page": "x", "keys": [{}]}}"#, vec!["null"; MOST_KEYS + 1].join(","));
        for bad in ["{}", r#"{"keys": {}}"#, r#"{"keys": ["a"]}"#, r#"{"keys": [{"id": "b"}, {"id": "b"}]}"#, &many] {
            assert!(session.set(&parse_object(bad.as_bytes())).is_err());
            assert_eq!((session.keys.len(), session.page.as_str()), (4, ""));
        }
    }

    #[test]
    fn updates_what_is_there() {
        let mut session = session();
        session.set(&parse_object(br#"{"keys": [{"id": "a", "title": "A", "image": "x", "name": "Letter"}]}"#)).unwrap();
        let mut update = |text: &str| session.update(&parse_object(text.as_bytes()));
        assert_eq!(update(r#"{"keys": [{"id": "a", "title": "A"}, {"id": "gone", "title": "B"}]}"#), Ok(false));
        assert_eq!(update(r#"{"keys": [{"id": "a", "title": 5, "name": [], "hold": "yes"}]}"#), Ok(false));
        assert_eq!(update(r#"{"keys": [{"id": "a", "title": "B", "image": null}]}"#), Ok(true));
        assert!(update(r#"{"keys": [{"title": "C"}]}"#).is_err());
        let key = session.keys.first().unwrap();
        assert_eq!((key.title.as_str(), key.image.as_str(), key.name.as_str()), ("B", "", "Letter"));
    }

    #[test]
    fn nobody_is_kept_from_leaving() {
        let mut session = session();
        assert!(!session.back());
        session.set(&page("one", true)).unwrap();
        assert!(session.back());
        assert_eq!(session.set(&page("one", true)), Ok(false)); // only a refresh
        assert!(!session.back());
        session.set(&page("two", true)).unwrap();
        assert!(session.back());
        assert_eq!(session.set(&page("one", true)), Ok(true));
        assert!(session.back());
        session.press("a", false);
        assert_eq!(session.set(&page("three", true)), Ok(false));
        assert!(session.back());
    }

    #[test]
    fn popouts() {
        let mut session = session();
        let list = |page: &str, ids: &[&str]| parse_object(serde_json::json!({"page": page, "keys": ids.iter().map(|id| serde_json::json!({"id": id})).collect::<Vec<_>>()}).to_string().as_bytes());
        let open = |key: &str, options: &str| parse_object(format!(r#"{{"key": "{key}", "options": {options}}}"#).as_bytes());
        session.set(&list("one", &["a", "b"])).unwrap();
        let nine = format!("[{}]", ["null"; 9].join(","));
        for (key, options) in [("c", r#"[{"id": "x"}]"#), ("", r#"[{"id": "x"}]"#), ("a", "[]"), ("a", "5"), ("a", r#"[{"id": "b"}]"#), ("a", r#"[{"id": "x"}, {"id": "x"}]"#), ("a", &nine)] {
            assert!(session.open_popout(&open(key, options)).is_err(), "{key} {options}");
            assert_eq!(session.popout().anchor, -1);
        }
        session.open_popout(&open("b", r#"[{"id": "x"}, null, {"id": "y", "hold": true}]"#)).unwrap();
        assert_eq!((session.popout().anchor, session.popout().options.len()), (1, 3));
        assert_eq!(session.update(&parse_object(br#"{"keys": [{"id": "x", "title": "X"}]}"#)), Ok(true));
        assert_eq!(session.popout().options.first().unwrap().title, "X");
        // The page may change below it, but it needs its key.
        session.set(&list("one", &["c", "a", "b"])).unwrap();
        assert_eq!((session.popout().anchor, session.closed.take()), (2, None));
        assert!(session.set(&list("one", &["b", "x"])).is_err());
        session.set(&list("one", &["a"])).unwrap();
        assert_eq!((session.popout().anchor, session.closed.take()), (-1, Some("b".to_owned())));
        // Only one at a time, and only on its page.
        session.open_popout(&open("a", r#"[{"id": "x"}]"#)).unwrap();
        session.open_popout(&open("a", r#"[{"id": "y"}]"#)).unwrap();
        assert_eq!(session.closed.take(), None);
        session.set(&list("two", &["a", "y"])).unwrap();
        assert_eq!(session.closed.take(), Some("a".to_owned()));
        assert!(!session.close_popout());
    }
}
