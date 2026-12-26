// SPDX-License-Identifier: GPL-3.0-or-later
//! The state of one deck: its profiles, the page it shows, and what actions put on the keys.
//!
//! Nothing in here calls out. Every change leaves a list of effects, which the owner carries out
//! in order. Carrying one out may well lead to the next change, for example when an action turns
//! the page as soon as its key is pressed.

mod history;
mod steps;
#[cfg(test)]
mod tests;
mod view;

use std::collections::{BTreeMap, BTreeSet, HashMap, HashSet};

use crate::ffi::{Effect, EffectKind, ImageTarget, Look, Overlay, PluginInfo};
use crate::json::{self, Lenient, Object};
use crate::model::{self, Action, Appearance, Event, Grid, Instance, Page, Profile, ProfileOptions, Style, find_action};
use crate::store::{DeckSettings, DeletedProfile, Screensaver, Store};
use crate::{bundle, elgato, elgato_export};

/// The size of a deck and the name it saves its profiles under.
pub struct Deck {
    pub id: String,
    /// Elgato's name of the model.
    pub part: String,
    pub grid: Grid,
}

pub struct Controller {
    deck: Deck,
    store: Store,
    actions: Vec<Action>,
    settings: DeckSettings,
    profiles: Vec<Profile>,
    /// The last shown profile that is not linked to an app.
    home: String,
    /// The shown page.
    page: String,
    /// The page that was shown last, by profile.
    last_pages: HashMap<String, String>,
    /// Contexts whose action was told that they are visible.
    appeared: HashSet<String>,
    /// Key to context, as of the moment it went down.
    pressed: HashMap<i32, String>,
    /// Those of them whose action comes with the release.
    waiting: HashSet<i32>,
    /// Titles set by actions, by context and state. Has an empty one where there is only an image.
    titles: HashMap<String, BTreeMap<i32, String>>,
    overlays: HashMap<String, Overlay>,
    /// Covers the page with keys that an action fills.
    view: Option<view::View>,
    /// Nobody has used the deck or the computer for a while.
    idle: bool,
    /// The screen of the computer is locked.
    locked: bool,
    /// The screensaver covers the keys. Follows from the two above.
    asleep: bool,
    runs: steps::Runs,
    history: history::History,
    dirty: BTreeSet<String>,
    settings_dirty: bool,
    revision: u64,
    effects: Vec<Effect>,
}

/// Where something is: indexes of its profile and page, the number of its key, and its index
/// among the steps of that key if it is one.
type Location = (usize, usize, i32, Option<usize>);

impl Controller {
    /// @p profiles are those saved for the deck, in the order to show them. Without any, one
    /// named @p default_name is created.
    pub fn new(deck: Deck, store: Store, mut profiles: Vec<Profile>, actions: Vec<Action>, default_name: &str) -> Self {
        let mut settings = store.load_settings(&deck.id);
        let mut dirty = BTreeSet::new();
        if profiles.is_empty() {
            let first = Profile::new(default_name);
            dirty.insert(first.id.clone());
            profiles.push(first);
        }
        let place = |profile: &Profile| settings.order.iter().position(|id| *id == profile.id).unwrap_or(usize::MAX);
        profiles.sort_by_key(place); // keeps the others as they are
        let mut settings_dirty = false;
        if profiles.iter().any(|profile| profile.id == settings.default_profile) {
            settings.profile.clone_from(&settings.default_profile);
        }
        for profile in &mut profiles {
            // Imports from before there were multi-actions kept what they could not use yet.
            for key in profile.pages.iter_mut().flat_map(|page| page.keys.values_mut()) {
                if elgato::upgrade(key, &actions) {
                    dirty.insert(profile.id.clone());
                }
            }
        }
        if !profiles.iter().any(|profile| profile.id == settings.profile) {
            settings.profile = profiles.first().map(|profile| profile.id.clone()).unwrap_or_default();
            settings_dirty = true;
        }
        let mut controller = Self {
            deck,
            store,
            actions,
            settings,
            profiles,
            home: String::new(),
            page: String::new(),
            last_pages: HashMap::new(),
            appeared: HashSet::new(),
            pressed: HashMap::new(),
            waiting: HashSet::new(),
            titles: HashMap::new(),
            overlays: HashMap::new(),
            view: None,
            idle: false,
            locked: false,
            asleep: false,
            runs: steps::Runs::default(),
            history: history::History::default(),
            dirty,
            settings_dirty,
            revision: 0,
            effects: Vec::new(),
        };
        controller.add_missing_states();
        controller.effect_value(EffectKind::DeckBrightness, controller.brightness());
        controller.leave_exit_picture();
        controller.show_page(controller.current().first_page());
        if controller.settings_dirty || !controller.dirty.is_empty() {
            controller.effect(EffectKind::Save);
        }
        controller
    }

    pub fn take_effects(&mut self) -> Vec<Effect> {
        if self.view.as_ref().is_some_and(|view| self.locate(&view.owner.context).is_none()) {
            self.close_view(); // its key was deleted
        }
        std::mem::take(&mut self.effects)
    }

    /// Changes whenever a profile or the shown page does.
    pub fn revision(&self) -> u64 {
        self.revision
    }

    pub fn profiles(&self) -> &[Profile] {
        &self.profiles
    }

    pub fn profile_id(&self) -> String {
        self.settings.profile.clone()
    }

    pub fn page_id(&self) -> String {
        self.page.clone()
    }

    /// That of the shown profile if it has its own.
    pub fn brightness(&self) -> i32 {
        let own = self.current().options.brightness;
        if own >= 0 { own } else { self.settings.brightness }
    }

    // Effects

    fn effect(&mut self, kind: EffectKind) {
        self.effects.push(Effect { kind, ..Effect::default() });
    }

    fn effect_value(&mut self, kind: EffectKind, value: i32) {
        self.effects.push(Effect { kind, value, ..Effect::default() });
    }

    fn effect_context(&mut self, kind: EffectKind, context: &str, value: i32) {
        self.effects.push(Effect { kind, value, context: context.to_owned(), ..Effect::default() });
    }

    fn effect_event(&mut self, kind: EffectKind, event: Event) {
        self.effects.push(Effect { kind, event, ..Effect::default() });
    }

    /// Something about the key on the page has changed.
    fn update(&mut self, key: i32) {
        if self.view.is_none() || model::is_dial(key) {
            self.effect_value(EffectKind::Draw, key);
        }
    }

    /// The profile with this ID has to be saved.
    fn mark(&mut self, profile: &str) {
        self.revision += 1;
        self.dirty.insert(profile.to_owned());
        self.effect(EffectKind::Save);
    }

    fn mark_current(&mut self) {
        let id = self.profile_id();
        self.mark(&id);
    }

    // Finding things

    fn index(&self, id: &str) -> Option<usize> {
        self.profiles.iter().position(|profile| profile.id == id)
    }

    /// The active profile. There is always one.
    fn current(&self) -> &Profile {
        static NONE: Profile = Profile {
            id: String::new(),
            name: String::new(),
            pages: Vec::new(),
            apps: Vec::new(),
            options: ProfileOptions { carousel: true, resume: false, page_keys: true, last_page_key: false, brightness: -1 },
            background: String::new(),
        };
        self.profiles.iter().find(|profile| profile.id == self.settings.profile).unwrap_or(&NONE)
    }

    fn current_mut(&mut self) -> Option<&mut Profile> {
        self.profiles.iter_mut().find(|profile| profile.id == self.settings.profile)
    }

    fn shown(&self) -> Option<&Page> {
        self.current().page(&self.page)
    }

    fn shown_mut(&mut self) -> Option<&mut Page> {
        self.profiles.iter_mut().find(|profile| profile.id == self.settings.profile)?.page_mut(&self.page)
    }

    fn instance(&self, key: i32) -> Option<&Instance> {
        self.shown()?.keys.get(&key)
    }

    fn shown_keys(&self) -> Vec<i32> {
        self.shown().map(|page| page.keys.keys().copied().collect()).unwrap_or_default()
    }

    /// Whether an action can be on this key or dial. One that is not installed gets the benefit
    /// of the doubt.
    fn fits(&self, slot: i32, action: &str) -> bool {
        let supported = |action: &Action| if model::is_dial(slot) { action.supports_dials } else { action.supports_keys };
        self.deck.grid.has(slot) && self.definition(action).is_none_or(|action| supported(action) && self.has_room(action))
    }

    fn has_room(&self, action: &Action) -> bool {
        !action.opens_view || self.fits_deck_apps()
    }

    pub fn fits_deck_apps(&self) -> bool {
        self.deck.grid.fits_deck_apps()
    }

    pub fn can_assign(&self, slot: i32, action: &str) -> bool {
        self.definition(action).is_some() && self.fits(slot, action)
    }

    fn definition(&self, action: &str) -> Option<&Action> {
        find_action(&self.actions, action)
    }

    /// Actions may change keys on pages and profiles that are not shown.
    fn locate(&self, context: &str) -> Option<Location> {
        self.profiles.iter().enumerate().find_map(|(profile, content)| {
            content.pages.iter().enumerate().find_map(|(page, content)| {
                content.keys.iter().find_map(|(key, instance)| {
                    let index = instance.family().position(|member| member.context == context)?;
                    Some((profile, page, *key, index.checked_sub(1)))
                })
            })
        })
    }

    fn at(&self, (profile, page, key, step): Location) -> Option<(&Profile, &Page, &Instance)> {
        let profile = self.profiles.get(profile)?;
        let page = profile.pages.get(page)?;
        let instance = page.keys.get(&key)?;
        Some((profile, page, step.map_or(Some(instance), |step| instance.steps.get(step))?))
    }

    fn at_mut(&mut self, (profile, page, key, step): Location) -> Option<&mut Instance> {
        let instance = self.profiles.get_mut(profile)?.pages.get_mut(page)?.keys.get_mut(&key)?;
        match step {
            None => Some(instance),
            Some(step) => instance.steps.get_mut(step),
        }
    }

    /// The key that something with this context is on, or the step's key.
    fn parent(&self, context: &str) -> Option<&Instance> {
        let (profile, page, key, _) = self.locate(context)?;
        self.at((profile, page, key, None)).map(|(_, _, instance)| instance)
    }

    /// The number of the key with this context if it is on the shown page.
    fn shown_key(&self, context: &str) -> Option<i32> {
        let location = self.locate(context)?;
        self.at(location).filter(|(_, page, _)| page.id == self.page).map(|_| location.2)
    }

    /// Describes something on key @p key, which has @p parent.
    fn member_event(&self, key: i32, parent: &Instance, instance: &Instance) -> Event {
        // The steps of a key that tells presses apart act like keys of their own.
        Event { in_multi: instance.context != parent.context && parent.action != model::KEY_LOGIC, ..self.event(key, instance) }
    }

    fn event(&self, key: i32, instance: &Instance) -> Event {
        let look = instance.current();
        Event {
            valid: true,
            context: instance.context.clone(),
            action: instance.action.clone(),
            device: self.deck.id.clone(),
            is_dial: model::is_dial(key),
            column: if model::is_dial(key) { key - model::FIRST_DIAL } else { key % self.deck.grid.columns.max(1) },
            row: if model::is_dial(key) { 0 } else { key / self.deck.grid.columns.max(1) },
            state: instance.state,
            settings: json::write(&instance.settings),
            resources: json::write(&instance.resources),
            title: look.title,
            style: look.style,
            in_multi: false,
        }
    }

    /// Describes the key with this context, on whatever page or profile it is.
    pub fn find(&self, context: &str) -> Event {
        let found = self.locate(context).and_then(|location| Some((location.2, self.parent(context)?, self.at(location)?.2)));
        found.map(|(key, parent, instance)| self.member_event(key, parent, instance)).unwrap_or_default()
    }

    /// Describes the keys whose actions were told that they are visible.
    pub fn visible(&self) -> Vec<Event> {
        self.shown()
            .into_iter()
            .flat_map(|page| &page.keys)
            .flat_map(|(key, parent)| parent.family().map(move |instance| (*key, parent, instance)))
            .filter(|(_, _, instance)| self.appeared.contains(&instance.context))
            .map(|(key, parent, instance)| self.member_event(key, parent, instance))
            .collect()
    }

    // Profiles

    pub fn create_profile(&mut self, name: &str) -> String {
        let profile = Profile::new(name);
        let id = profile.id.clone();
        self.insert_profile(usize::MAX, profile);
        self.show_profile(&id);
        id
    }

    /// Adds a finished profile without showing it. Does nothing if there is one with its ID.
    pub fn add_profile(&mut self, profile: Profile) -> bool {
        if self.index(&profile.id).is_some() {
            return false;
        }
        self.insert_profile(usize::MAX, profile);
        true
    }

    fn insert_profile(&mut self, position: usize, profile: Profile) {
        let id = profile.id.clone();
        self.profiles.insert(position.min(self.profiles.len()), profile);
        self.add_missing_states();
        self.settings_dirty = true; // has the order
        self.mark(&id);
        self.effect(EffectKind::StructureChanged);
    }

    /// Adds finished profiles without showing them, and never touches the present ones. Those that
    /// are here already come in as copies. Returns the IDs that they have now.
    pub fn import_profiles(&mut self, profiles: Vec<Profile>) -> Vec<String> {
        self.insert_all(usize::MAX, profiles)
    }

    fn insert_all(&mut self, position: usize, mut profiles: Vec<Profile>) -> Vec<String> {
        let mut ids: HashSet<String> = self.profiles.iter().map(|profile| profile.id.clone()).collect();
        let mut contexts: HashSet<String> = self.profiles.iter().flat_map(Profile::contexts).cloned().collect();
        let mut apps: HashSet<String> = self.profiles.iter().flat_map(|profile| &profile.apps).cloned().collect();
        let mut renamed = HashMap::new();
        for profile in &mut profiles {
            if ids.contains(&profile.id) || profile.contexts().any(|context| contexts.contains(context)) {
                let old = profile.id.clone();
                profile.renew();
                renamed.insert(old, profile.id.clone());
            }
            ids.insert(profile.id.clone());
            contexts.extend(profile.contexts().cloned());
            profile.apps.retain(|app| apps.insert(app.clone())); // an app belongs to one profile
        }
        // Keys that switch to another profile of the same file mean its copy.
        for profile in &mut profiles {
            profile.change_instances(|instance| {
                if instance.action == model::SWITCH_PROFILE {
                    instance.replace_id(model::TARGET_PROFILE, &renamed);
                }
            });
        }
        if self.settings.navigation_right {
            let to = self.back_key();
            for profile in &mut profiles {
                view::move_back_keys(profile, 0, to);
            }
        }
        let added = profiles.iter().map(|profile| profile.id.clone()).collect();
        for (offset, profile) in profiles.into_iter().enumerate() {
            self.insert_profile(position.saturating_add(offset), profile);
        }
        added
    }

    /// Puts a copy below the original. Returns its ID, or nothing if there is no such profile.
    pub fn duplicate_profile(&mut self, id: &str, name: &str) -> String {
        let Some(index) = self.index(id) else {
            return String::new();
        };
        let copy = self.profiles.get(index).map(|profile| Profile { name: name.to_owned(), apps: Vec::new(), ..profile.clone() });
        self.insert_all(index + 1, copy.into_iter().collect()).pop().unwrap_or_default()
    }

    pub fn move_profile(&mut self, id: &str, position: i32) {
        let Some(index) = self.index(id) else {
            return;
        };
        let target = usize::try_from(position).unwrap_or(0).min(self.profiles.len() - 1);
        if target != index {
            let profile = self.profiles.remove(index);
            self.profiles.insert(target, profile);
            self.revision += 1;
            self.settings_dirty = true;
            self.effect(EffectKind::Save);
            self.effect(EffectKind::StructureChanged);
        }
    }

    pub fn deleted_profiles(&self) -> Vec<DeletedProfile> {
        self.store.deleted(&self.deck.id)
    }

    /// Brings a deleted profile back to its place. Returns its ID, or nothing if it is gone.
    pub fn restore_profile(&mut self, id: &str) -> String {
        let Some((profile, position)) = self.store.load_deleted(&self.deck.id, id) else {
            return String::new();
        };
        let restored = self.insert_all(position, vec![profile]).pop().unwrap_or_default();
        self.save();
        if !self.dirty.contains(&restored) {
            self.store.forget(&self.deck.id, id);
        }
        restored
    }

    /// Removes a deleted profile for good, or all of them if @p id is empty.
    pub fn forget_deleted(&mut self, id: &str) {
        self.store.forget(&self.deck.id, id);
        self.effect(EffectKind::StructureChanged);
    }

    /// Writes the profiles with these IDs and their pictures to a file.
    pub fn export_profiles(&self, ids: &[String], file: &str) -> std::io::Result<()> {
        let profiles: Vec<&Profile> = self.profiles.iter().filter(|profile| ids.contains(&profile.id)).collect();
        bundle::write(file, &profiles, self.deck.grid, &self.actions, &self.store)
    }

    /// Writes one of them for Elgato's app. Returns the actions that it does not have.
    pub fn export_to_elgato(&self, id: &str, file: &str, plugins: &[PluginInfo], pictures: &HashMap<String, String>) -> std::io::Result<elgato_export::Lost> {
        let profile = self.profiles.iter().find(|profile| profile.id == id).ok_or(std::io::ErrorKind::NotFound)?;
        let target = elgato_export::Target { model: &self.deck.part, grid: self.deck.grid, actions: &self.actions, plugins, pictures };
        elgato_export::write(file, profile, &target)
    }

    pub fn rename_profile(&mut self, id: &str, name: &str) {
        let name = name.trim();
        if let Some(profile) = self.profiles.iter_mut().find(|profile| profile.id == id && !name.is_empty()) {
            name.clone_into(&mut profile.name);
            self.mark(id);
            self.effect(EffectKind::StructureChanged);
        }
    }

    pub fn set_profile_options(&mut self, id: &str, options: ProfileOptions) {
        let before = self.brightness();
        let options = ProfileOptions { brightness: options.brightness.clamp(-1, 100), ..options };
        if let Some(profile) = self.profiles.iter_mut().find(|profile| profile.id == id && profile.options != options) {
            let around = |options: ProfileOptions| options.carousel && options.last_page_key;
            let changed = around(profile.options) != around(options);
            profile.options = options;
            self.mark(id);
            if changed {
                self.fit_page_keys_shown(id);
            }
            self.effect(EffectKind::StructureChanged);
            self.brightness_was(before);
        }
    }

    /// The picture behind all keys. Empty for none.
    pub fn set_background(&mut self, id: &str, picture: &str) {
        let shown = self.current().id == id;
        if let Some(profile) = self.profiles.iter_mut().find(|profile| profile.id == id && profile.background != picture) {
            picture.clone_into(&mut profile.background);
            self.mark(id);
            self.effect(EffectKind::StructureChanged);
            if shown {
                self.draw_all();
            }
        }
    }

    /// The profile can be restored. The last one cannot be removed.
    pub fn remove_profile(&mut self, id: &str) -> bool {
        let other = self.profiles.iter().find(|profile| profile.id != id).map(|profile| profile.id.clone());
        let (Some(index), Some(other)) = (self.index(id), other) else {
            return false;
        };
        if !self.profiles.get(index).is_some_and(|profile| self.store.trash(&self.deck.id, profile, index)) {
            return false;
        }
        self.stop_all();
        if id == self.settings.profile {
            self.show_profile(&other);
        }
        self.forget_history(id);
        self.profiles.retain(|profile| profile.id != id);
        self.dirty.remove(id);
        if self.settings.default_profile == id {
            self.settings.default_profile.clear();
        }
        self.revision += 1;
        self.settings_dirty = true;
        self.effect(EffectKind::Save);
        self.effect(EffectKind::StructureChanged);
        true
    }

    pub fn switch_profile(&mut self, id: &str) -> bool {
        let known = self.index(id).is_some();
        if known {
            self.show_profile(id);
        }
        known
    }

    fn show_profile(&mut self, id: &str) {
        if id == self.settings.profile {
            return;
        }
        self.hide_page();
        if self.current().apps.is_empty() {
            self.home = self.profile_id();
        }
        let before = self.brightness();
        self.last_pages.insert(self.profile_id(), self.page.clone());
        id.clone_into(&mut self.settings.profile);
        self.settings_dirty = true;
        self.effect(EffectKind::Save);
        self.brightness_was(before);
        let profile = self.current();
        let last = self.last_pages.get(id).filter(|page| profile.options.resume && profile.page(page).is_some());
        self.show_page(last.cloned().unwrap_or_else(|| profile.first_page()));
        self.effect(EffectKind::StructureChanged);
    }

    /// Empty if there is none.
    pub fn default_profile(&self) -> String {
        self.settings.default_profile.clone()
    }

    /// The deck starts with this profile, and shows it for apps without one of their own. Without
    /// one, the last profile that is not linked to an app takes this part.
    pub fn set_default_profile(&mut self, id: &str) {
        if id != self.settings.default_profile && (id.is_empty() || self.index(id).is_some()) {
            id.clone_into(&mut self.settings.default_profile);
            self.settings_dirty = true;
            self.effect(EffectKind::Save);
            self.effect(EffectKind::StructureChanged);
        }
    }

    /// The profile for apps without one of their own, if not every profile is linked. Whoever
    /// chose another one by hand stays there.
    fn home_profile(&self) -> Option<String> {
        let unlinked = |profile: &&Profile| profile.apps.is_empty();
        let default = self.profiles.iter().find(|profile| profile.id == self.settings.default_profile);
        let home = default.or_else(|| self.profiles.iter().find(|profile| profile.id == self.home).filter(unlinked));
        Some(self.current()).filter(unlinked).or(home).or_else(|| self.profiles.iter().find(unlinked)).map(|profile| profile.id.clone())
    }

    /// Links an app to a profile. An app belongs to one profile at most.
    pub fn add_app(&mut self, id: &str, app: &str) {
        if self.index(id).is_none() {
            return;
        }
        for profile in &mut self.profiles {
            let before = profile.apps.len();
            profile.apps.retain(|linked| linked != app);
            if profile.apps.len() != before {
                self.dirty.insert(profile.id.clone());
            }
        }
        if let Some(profile) = self.profiles.iter_mut().find(|profile| profile.id == id) {
            profile.apps.push(app.to_owned());
        }
        self.mark(id);
        self.effect(EffectKind::StructureChanged);
    }

    pub fn remove_app(&mut self, id: &str, app: &str) {
        let Some(profile) = self.profiles.iter_mut().find(|profile| profile.id == id && profile.apps.iter().any(|linked| linked == app)) else {
            return;
        };
        profile.apps.retain(|linked| linked != app);
        self.mark(id);
        self.effect(EffectKind::StructureChanged);
    }

    /// Shows the profile linked to the app in front, known under any of @p ids. For other apps,
    /// a linked profile gives way to the last one that is not linked to any app.
    pub fn follow_app(&mut self, ids: &[String]) {
        let ids: Vec<String> = ids.iter().map(|id| id.to_lowercase()).collect();
        let linked = self.profiles.iter().find(|profile| profile.apps.iter().any(|app| ids.contains(&app.to_lowercase()))).map(|profile| profile.id.clone());
        if let Some(id) = linked.or_else(|| self.home_profile()) {
            let view = self.view.take(); // stays, whatever is in front
            self.show_profile(&id);
            self.view = view;
        }
    }

    // Pages

    pub fn go_to_page(&mut self, id: &str) {
        self.close_view();
        if id != self.page && self.current().page(id).is_some() {
            self.hide_page();
            self.show_page(id.to_owned());
        }
    }

    pub fn add_page(&mut self) {
        self.edit_current("", Self::append_page);
    }

    /// The key that turns the page, for the lower corners of a page.
    fn page_key(&self, action: &str) -> Option<(i32, Instance)> {
        let column = if action == model::NEXT_PAGE { self.deck.grid.columns - 1 } else { 0 };
        let definition = self.definition(action)?;
        Some((column + (self.deck.grid.rows - 1) * self.deck.grid.columns, Instance::new(action, Some(definition))))
    }

    /// Fits the page keys at both ends of the profile to its pages and options: keys that lead
    /// nowhere go, unless the user changed their look, and the last page may need one.
    fn fit_page_keys(&mut self, id: &str) {
        let keys = (self.page_key(model::NEXT_PAGE), self.page_key(model::PREVIOUS_PAGE));
        let Some(profile) = self.profiles.iter_mut().find(|profile| profile.id == id && profile.options.page_keys) else {
            return;
        };
        let (options, order) = (profile.options, profile.page_order());
        let around = options.carousel && order.len() > 1;
        let ends = [(order.last(), keys.0, around && options.last_page_key), (order.first(), keys.1, around)];
        for (page, key, useful) in ends {
            let (Some(page), Some((key, fresh))) = (page.and_then(|page| profile.page_mut(page)), key) else {
                continue;
            };
            if !useful {
                if page.keys.get(&key).is_some_and(|old| old.action == fresh.action && old.appearance == fresh.appearance) {
                    page.keys.remove(&key);
                }
            } else if fresh.action == model::NEXT_PAGE && !page.keys.values().any(|old| old.action == fresh.action) {
                page.keys.entry(key).or_insert(fresh);
            }
        }
    }

    /// The same for a profile that the deck may be showing.
    fn fit_page_keys_shown(&mut self, id: &str) {
        let shown = id == self.settings.profile;
        if shown {
            self.hide_page();
        }
        self.fit_page_keys(id);
        if shown {
            self.show_page(self.page.clone());
        }
    }

    fn append_page(&mut self) {
        let options = self.current().options;
        let mut page = Page::new("");
        let id = page.id.clone();
        let next = self.page_key(model::NEXT_PAGE).filter(|_| options.page_keys);
        let previous = self.page_key(model::PREVIOUS_PAGE).filter(|_| options.page_keys);
        page.keys.extend(previous);
        page.keys.extend(next.clone().filter(|_| options.carousel && options.last_page_key).map(|(key, mut instance)| {
            instance.renew();
            (key, instance)
        }));
        let last = self.current().page_order().pop().unwrap_or_default();
        let has_next = |page: &Page| page.keys.values().any(|instance| instance.action == model::NEXT_PAGE);
        if let Some(profile) = self.current_mut() {
            if let (Some(page), Some((key, instance))) = (profile.page_mut(&last).filter(|page| !has_next(page)), next) {
                page.keys.entry(key).or_insert(instance);
            }
            profile.pages.push(page);
        }
        self.mark_current();
        self.go_to_page(&id);
        self.effect(EffectKind::StructureChanged);
    }

    /// The last normal page is emptied instead of removed.
    pub fn remove_page(&mut self, id: &str) {
        self.edit_current("", |controller| controller.drop_page(id));
    }

    fn drop_page(&mut self, id: &str) {
        let Some(parent) = self.current().page(id).map(|page| page.parent.clone()) else {
            return;
        };
        let index = self.current().page_order().iter().position(|page| page == id).unwrap_or(0);
        self.stop_all();
        self.hide_page();
        if let Some(profile) = self.current_mut() {
            profile.remove_page(id);
        }
        if parent.is_empty() {
            self.fit_page_keys(&self.profile_id());
        }
        self.mark_current();
        // The shown page may have been the removed one or a folder below it.
        let profile = self.current();
        let shown = if profile.page(&self.page).is_some() {
            self.page.clone()
        } else if profile.page(&parent).is_some() {
            parent
        } else {
            let mut order = profile.page_order();
            order.truncate(index + 1);
            order.pop().unwrap_or_default()
        };
        self.show_page(shown);
        self.effect(EffectKind::StructureChanged);
    }

    pub fn open_folder(&mut self, page: &str) {
        if self.current().page(page).is_some_and(Page::is_folder) {
            self.go_to_page(page);
        }
    }

    pub fn leave_folder(&mut self) {
        if let Some(parent) = self.shown().filter(|page| page.is_folder()).map(|page| page.parent.clone()) {
            let profile = self.current();
            let target = if profile.page(&parent).is_some() { parent } else { profile.first_page() };
            self.go_to_page(&target);
        }
    }

    /// Moves by @p offset normal pages. At the ends, a carousel goes round and others stay.
    pub fn turn_page(&mut self, offset: i32) {
        let order = self.current().page_order();
        if let Some(index) = order.iter().position(|page| *page == self.page) {
            let mut target = index as i64 + i64::from(offset);
            if self.current().options.carousel {
                target = target.rem_euclid(order.len() as i64);
            }
            if let Some(page) = usize::try_from(target).ok().and_then(|target| order.get(target)) {
                self.go_to_page(page);
            }
        }
    }

    fn show_page(&mut self, id: String) {
        self.close_view();
        self.page = id;
        self.revision += 1;
        for key in self.shown_keys() {
            self.appear(key);
        }
        for key in self.deck.grid.slots() {
            self.update(key);
        }
        self.effect(EffectKind::PageChanged);
    }

    /// The deck is about to go.
    pub fn close(&mut self) {
        if let Some(view) = self.view.take() {
            self.effect_event(EffectKind::ViewClosed, view.owner); // nothing is left to draw on
        }
        self.stop_all();
        self.hide_page();
    }

    fn hide_page(&mut self) {
        for key in self.shown_keys() {
            self.disappear(key);
        }
    }

    // Keys of the shown page

    pub fn assign(&mut self, key: i32, action: &str) -> bool {
        self.edit_current("", |controller| controller.place(key, action))
    }

    fn place(&mut self, key: i32, action: &str) -> bool {
        let Some(definition) = self.definition(action).filter(|_| self.fits(key, action)) else {
            return false;
        };
        let mut instance = Instance::new(action, Some(definition));
        self.remove(key);
        if action == model::FOLDER {
            let mut folder = Page::new(&self.page);
            if let Some(back) = self.definition(model::BACK) {
                folder.keys.insert(self.back_key(), Instance::new(model::BACK, Some(back)));
            }
            instance.settings.insert(model::FOLDER_PAGE.to_owned(), folder.id.clone().into());
            if let Some(profile) = self.current_mut() {
                profile.pages.push(folder);
            }
        }
        self.put(key, instance);
        true
    }

    /// Places a copy with a new identity. Folders cannot be copied.
    pub fn paste(&mut self, key: i32, mut source: Instance) -> bool {
        if !self.fits(key, &source.action) || source.is_folder() {
            return false;
        }
        source.renew();
        self.edit_current("", |controller| {
            controller.remove(key);
            controller.put(key, source);
        });
        true
    }

    fn put(&mut self, key: i32, instance: Instance) {
        if let Some(page) = self.shown_mut() {
            page.keys.insert(key, instance);
        }
        self.mark_current();
        self.appear(key);
        self.update(key);
    }

    /// Swaps the two keys.
    pub fn swap(&mut self, from: i32, to: i32) {
        self.edit_current("", |controller| controller.exchange(from, to));
    }

    fn exchange(&mut self, from: i32, to: i32) {
        let fits = |from: i32, to: i32| self.instance(from).is_none_or(|instance| self.fits(to, &instance.action));
        if from == to || !self.deck.grid.has(from) || !self.deck.grid.has(to) || self.instance(from).is_none() || !fits(from, to) || !fits(to, from) {
            return;
        }
        self.disappear(from);
        self.disappear(to);
        if let Some(page) = self.shown_mut() {
            let (moved, other) = (page.keys.remove(&from), page.keys.remove(&to));
            page.keys.extend(moved.map(|instance| (to, instance)));
            page.keys.extend(other.map(|instance| (from, instance)));
        }
        self.mark_current();
        for key in [from, to] {
            self.appear(key);
            self.update(key);
        }
    }

    pub fn clear(&mut self, key: i32) {
        self.edit_current("", |controller| controller.remove(key));
    }

    fn remove(&mut self, key: i32) {
        self.stop_run(key);
        self.disappear(key);
        let Some(removed) = self.shown_mut().and_then(|page| page.keys.remove(&key)) else {
            return;
        };
        if removed.is_folder() {
            self.stop_all();
            let folder = removed.settings.string(model::FOLDER_PAGE);
            // Only what lies below this page may go with the key.
            let below = self.current().page(&folder).is_some_and(|page| page.parent == self.page);
            if let Some(profile) = self.current_mut().filter(|_| below) {
                profile.remove_page(&folder);
            }
        }
        for member in removed.family() {
            self.forget(&member.context);
        }
        self.overlays.remove(&removed.context);
        self.mark_current();
        self.update(key);
    }

    /// Drops what the action drew.
    fn forget(&mut self, context: &str) {
        if self.titles.remove(context).is_some() {
            self.effect_context(EffectKind::ForgetImages, context, 0);
        }
    }

    /// Number of keys in use below the folder on @p key; 0 if it is no folder.
    pub fn folder_size(&self, key: i32) -> i32 {
        let Some(folder) = self.instance(key).filter(|instance| instance.is_folder()) else {
            return 0;
        };
        let mut size = 0;
        let mut pending = vec![folder.settings.string(model::FOLDER_PAGE)];
        let mut seen = HashSet::new(); // a damaged file may contain a circle
        while let Some(id) = pending.pop() {
            for page in &self.current().pages {
                if page.id == id {
                    size += page.keys.values().filter(|key| key.action != model::BACK).count();
                } else if page.parent == id && seen.insert(page.id.clone()) {
                    pending.push(page.id.clone());
                }
            }
        }
        size as i32
    }

    pub fn set_appearance(&mut self, key: i32, state: i32, appearance: Appearance) {
        let context = self.instance(key).map(|instance| instance.context.clone()).unwrap_or_default();
        self.edit_current(&format!("look {context} {state}"), |controller| controller.change_appearance(key, state, appearance));
    }

    fn change_appearance(&mut self, key: i32, state: i32, appearance: Appearance) {
        let Some(instance) = self.shown_mut().and_then(|page| page.keys.get_mut(&key)) else {
            return;
        };
        let is_current = state == instance.state;
        let Some(look) = usize::try_from(state).ok().and_then(|state| instance.appearance.get_mut(state)).filter(|look| **look != appearance) else {
            return;
        };
        let title_changed = look.title != appearance.title || look.style != appearance.style;
        *look = appearance;
        self.mark_current();
        self.update(key);
        if is_current && title_changed {
            self.tell(EffectKind::TitleEdited, key);
        }
    }

    /// The user changed the settings of a key or step on the shown page.
    pub fn set_settings(&mut self, context: &str, settings: Object) {
        self.edit_current(&format!("settings {context}"), |controller| {
            let Some(key) = controller.shown_key(context) else {
                return;
            };
            let changed = controller.change(context, |instance| {
                let different = instance.settings != settings;
                instance.settings = settings;
                different
            });
            if changed {
                controller.tell_member(EffectKind::SettingsEdited, context);
                controller.effect_value(EffectKind::KeyChanged, key);
            }
        });
    }

    /// Tells the action with this context about something, if it is installed.
    fn tell_member(&mut self, kind: EffectKind, context: &str) {
        let event = self.find(context);
        if event.valid && self.definition(&event.action).is_some() {
            self.effect_event(kind, event);
        }
    }

    /// Tells the action on @p key about something, if it is installed.
    fn tell(&mut self, kind: EffectKind, key: i32) {
        if let Some(instance) = self.instance(key).filter(|instance| self.definition(&instance.action).is_some()) {
            let event = self.event(key, instance);
            self.effect_event(kind, event);
        }
    }

    // What the deck and its owner report

    fn appear(&mut self, key: i32) {
        let contexts: Vec<String> = self.instance(key).into_iter().flat_map(Instance::family).map(|instance| instance.context.clone()).collect();
        for context in contexts {
            self.effect_context(EffectKind::Appear, &context, 0);
        }
    }

    /// Called when it is the turn of the effect. The page may be another one by now, and the key
    /// may have appeared already.
    pub fn take_appearance(&mut self, context: &str) -> Event {
        if self.appeared.contains(context) || self.shown_key(context).is_none() {
            return Event::default();
        }
        let event = self.find(context);
        if self.definition(&event.action).is_none() {
            return Event::default();
        }
        self.appeared.insert(context.to_owned());
        event
    }

    fn disappear(&mut self, key: i32) {
        let Some(instance) = self.instance(key) else {
            return;
        };
        // Steps that are still being done stay with their actions until the end.
        let busy = self.is_busy(&instance.context);
        let contexts: Vec<String> = instance.family().take(if busy { 1 } else { usize::MAX }).map(|instance| instance.context.clone()).collect();
        for context in contexts {
            if self.appeared.remove(&context) {
                self.tell_member(EffectKind::Disappear, &context);
            }
        }
    }

    /// Whether the deck was asleep. Then it only wakes up, because nobody can see what a key
    /// would do. A locked computer must not be controlled.
    fn was_asleep(&mut self) -> bool {
        let asleep = self.asleep;
        if asleep {
            self.set_idle(false);
        }
        asleep
    }

    /// Somebody turned a dial by so many @p ticks, clockwise if above 0.
    pub fn turn(&mut self, dial: i32, ticks: i32) {
        if ticks == 0 || self.was_asleep() {
            return;
        }
        let pressed = self.pressed.contains_key(&dial);
        self.tell_dial(EffectKind::DialTurned, dial, ticks, [i32::from(pressed), 0]);
        self.dial_steps(dial, Some(ticks));
    }

    /// Somebody touched the strip above a dial at @p x and @p y of its part.
    pub fn touch(&mut self, dial: i32, hold: bool, x: i32, y: i32) {
        if !self.was_asleep() {
            self.tell_dial(EffectKind::DialTouched, dial, i32::from(hold), [x, y]);
            self.dial_steps(dial, None);
        }
    }

    fn tell_dial(&mut self, kind: EffectKind, dial: i32, value: i32, [x, y]: [i32; 2]) {
        if let Some(instance) = self.instance(dial).filter(|instance| self.definition(&instance.action).is_some()) {
            let event = self.event(dial, instance);
            self.effects.push(Effect { kind, value, event, x, y, ..Effect::default() });
        }
    }

    /// Somebody swiped over the strip, or touched one of the points that turn the page.
    pub fn swipe(&mut self, offset: i32) {
        if !self.was_asleep() {
            self.turn_page(offset);
        }
    }

    pub fn press(&mut self, key: i32) {
        if self.was_asleep() {
            return;
        }
        if self.view.is_some() && !model::is_dial(key) {
            self.press_view(key);
            return;
        }
        let Some(context) = self.instance(key).map(|instance| instance.context.clone()) else {
            return;
        };
        self.pressed.insert(key, context);
        self.update(key);
        if model::is_dial(key) || self.instance(key).is_some_and(|instance| self.acts_on_press(&instance.action)) {
            self.act(key);
        } else {
            self.waiting.insert(key);
        }
    }

    /// Whether it matters how long a key with this action is held.
    fn acts_on_press(&self, action: &str) -> bool {
        action == model::KEY_LOGIC || self.definition(action).is_some_and(|definition| definition.acts_on_press)
    }

    fn act(&mut self, key: i32) {
        self.tell(EffectKind::KeyDown, key);
        self.press_steps(key);
    }

    /// The release belongs to the action that got the press, even if the page changed since. One
    /// that waited for it does nothing then, as the user sees something else now.
    pub fn release(&mut self, key: i32) {
        self.release_view(key);
        let waited = self.waiting.remove(&key);
        let Some(context) = self.pressed.remove(&key) else {
            return;
        };
        let Some(location) = self.locate(&context) else {
            return;
        };
        if waited {
            if self.asleep || self.view.is_some() || self.instance(key).is_none_or(|instance| instance.context != context) {
                self.effect_context(EffectKind::DrawIfShown, &context, key);
                return;
            }
            self.act(key);
        }
        self.release_steps(&context);
        let Some((_, _, instance)) = self.at(location) else {
            return;
        };
        if let Some(definition) = self.definition(&instance.action) {
            let event = self.event(location.2, instance);
            let next = (definition.automatic_states && definition.states.len() == 2 && !event.is_dial).then(|| i32::from(instance.state == 0));
            self.effect_event(EffectKind::KeyUp, event.clone());
            if let Some(state) = next {
                self.effects.push(Effect { kind: EffectKind::ChangeState, value: state, event, ..Effect::default() });
            }
        }
        self.effect_context(EffectKind::DrawIfShown, &context, key);
    }

    pub fn is_shown(&self, context: &str) -> bool {
        self.shown_key(context).is_some()
    }

    pub fn set_brightness(&mut self, percent: i32) {
        let (value, before) = (percent.clamp(0, 100), self.brightness());
        if value == before {
            return;
        }
        let options = self.current().options;
        if options.brightness >= 0 {
            let id = self.profile_id();
            self.set_profile_options(&id, ProfileOptions { brightness: value, ..options });
        } else {
            self.settings.brightness = value;
            self.settings_dirty = true;
            self.effect(EffectKind::Save);
            self.brightness_was(before);
        }
    }

    /// Applies the brightness if it is not what it was.
    fn brightness_was(&mut self, before: i32) {
        if self.brightness() != before {
            self.effect_value(EffectKind::DeckBrightness, self.shown_brightness());
            self.effect(EffectKind::BrightnessChanged);
        }
    }

    /// Sends everything again, for example after the computer slept.
    pub fn refresh(&mut self) {
        self.effect_value(EffectKind::DeckBrightness, self.shown_brightness());
        if self.asleep {
            let picture = self.settings.screensaver.picture.clone();
            self.effect_context(EffectKind::ShowScreensaver, &picture, 0);
            return;
        }
        self.draw_all();
    }

    fn draw_all(&mut self) {
        for key in self.deck.grid.slots() {
            self.effect_value(EffectKind::Draw, key);
        }
    }

    // Screensaver

    /// Without a picture, the screensaver switches the light off.
    fn shown_brightness(&self) -> i32 {
        if self.asleep && self.settings.screensaver.picture.is_empty() { 0 } else { self.brightness() }
    }

    pub fn screensaver(&self) -> Screensaver {
        self.settings.screensaver.clone()
    }

    pub fn set_screensaver(&mut self, screensaver: Screensaver) {
        if screensaver == self.settings.screensaver {
            return;
        }
        let picture_changed = screensaver.picture != self.settings.screensaver.picture;
        self.settings.screensaver = screensaver;
        self.save_options();
        self.update_sleep();
        if picture_changed && self.asleep {
            self.refresh();
        }
    }

    pub fn exit_picture(&self) -> String {
        self.settings.exit_picture.clone()
    }

    pub fn set_exit_picture(&mut self, picture: &str) {
        if picture != self.settings.exit_picture {
            picture.clone_into(&mut self.settings.exit_picture);
            self.save_options();
            self.leave_exit_picture();
        }
    }

    fn leave_exit_picture(&mut self) {
        let picture = self.exit_picture();
        self.effect_context(EffectKind::SetExitPicture, &picture, 0);
    }

    fn save_options(&mut self) {
        self.settings_dirty = true;
        self.effect(EffectKind::Save);
        self.effect(EffectKind::OptionsChanged);
    }

    pub fn is_asleep(&self) -> bool {
        self.asleep
    }

    pub fn set_idle(&mut self, idle: bool) {
        self.idle = idle;
        self.update_sleep();
    }

    pub fn set_locked(&mut self, locked: bool) {
        self.locked = locked;
        self.update_sleep();
    }

    fn update_sleep(&mut self) {
        let asleep = self.idle || (self.locked && self.settings.screensaver.when_locked);
        if asleep != self.asleep {
            self.asleep = asleep;
            if !asleep {
                self.effect(EffectKind::HideScreensaver);
            }
            self.refresh();
            self.effect(EffectKind::SleepChanged);
        }
    }

    pub fn save(&mut self) {
        let dirty = std::mem::take(&mut self.dirty);
        for profile in self.profiles.iter().filter(|profile| dirty.contains(&profile.id)) {
            if !self.store.save(&self.deck.id, profile) {
                self.dirty.insert(profile.id.clone()); // tried again with the next change
            }
        }
        if self.settings_dirty {
            // The next start begins without an app in front.
            let order = self.profiles.iter().map(|profile| profile.id.clone()).collect();
            let settings = DeckSettings { profile: self.home_profile().unwrap_or_else(|| self.profile_id()), order, ..self.settings.clone() };
            self.settings_dirty = !self.store.save_settings(&self.deck.id, &settings);
        }
    }

    // Actions and their backends

    /// The list of installed actions changed.
    pub fn set_actions(&mut self, actions: Vec<Action>) {
        self.actions = actions;
        self.add_missing_states();
        for key in self.shown_keys() {
            self.appear(key);
            self.update(key);
        }
    }

    /// The actions of @p backend are about to be removed.
    pub fn remove_backend(&mut self, backend: &str) {
        let belongs = |controller: &Self, action: &str| controller.definition(action).is_some_and(|action| action.backend == backend);
        if self.view.as_ref().is_some_and(|view| belongs(self, &view.owner.action)) {
            self.close_view();
        }
        for key in self.shown_keys() {
            let members: Vec<_> = self.instance(key).into_iter().flat_map(Instance::family).map(|member| (member.context.clone(), member.action.clone())).collect();
            for (context, action) in members {
                if belongs(self, &action) && self.appeared.remove(&context) {
                    self.tell_member(EffectKind::Disappear, &context);
                }
            }
        }
        // What a removed plugin drew must not stay on its keys.
        let stale: Vec<String> = self
            .titles
            .keys()
            .filter(|context| {
                let action = self.locate(context).and_then(|location| self.at(location)).map(|(_, _, instance)| &instance.action);
                action.is_none_or(|action| self.definition(action).is_none() || belongs(self, action))
            })
            .cloned()
            .collect();
        for context in stale {
            self.forget(&context);
        }
    }

    /// An update of a plugin can bring more states than its keys were created with.
    fn add_missing_states(&mut self) {
        for profile in &mut self.profiles {
            profile.change_instances(|instance| {
                let known = instance.appearance.len();
                for state in find_action(&self.actions, &instance.action).into_iter().flat_map(|action| &action.states).skip(known) {
                    instance.appearance.push(Appearance { style: Style::from_state(state), ..Appearance::default() });
                }
            });
        }
        self.revision += 1;
    }

    /// The states that a request for @p state means, where -1 stands for all of them.
    fn states(instance: &Instance, state: i32) -> impl Iterator<Item = i32> + use<> {
        (0..instance.appearance.len() as i32).filter(move |index| state < 0 || state == *index)
    }

    pub fn title_requested(&mut self, context: &str, title: &str, state: i32) {
        let Some((_, _, instance)) = self.locate(context).and_then(|location| self.at(location)) else {
            return;
        };
        let states = Self::states(instance, state);
        let titles = self.titles.entry(context.to_owned()).or_default();
        titles.extend(states.map(|state| (state, title.to_owned())));
        if let Some(key) = self.shown_key(context) {
            self.update(key);
        }
    }

    /// The caller keeps the picture, because it is the one who can decode it.
    pub fn image_requested(&mut self, context: &str, state: i32) -> ImageTarget {
        let Some((_, _, instance)) = self.locate(context).and_then(|location| self.at(location)) else {
            return ImageTarget { states: Vec::new(), key: -1 };
        };
        let states: Vec<i32> = Self::states(instance, state).collect();
        let titles = self.titles.entry(context.to_owned()).or_default();
        for state in &states {
            titles.entry(*state).or_default();
        }
        ImageTarget { states, key: self.shown_key(context).filter(|key| self.view.is_none() || model::is_dial(*key)).unwrap_or(-1) }
    }

    /// Changes the key with this context, if there is one.
    fn change(&mut self, context: &str, change: impl FnOnce(&mut Instance) -> bool) -> bool {
        let Some(location) = self.locate(context) else {
            return false;
        };
        let changed = self.at_mut(location).is_some_and(change);
        if let (true, Some(profile)) = (changed, self.profiles.get(location.0).map(|profile| profile.id.clone())) {
            self.mark(&profile);
        }
        changed
    }

    pub fn state_requested(&mut self, context: &str, state: i32) {
        if self.find(context).in_multi {
            return; // the user decides about the state of a step
        }
        self.change_state(context, state);
    }

    fn change_state(&mut self, context: &str, state: i32) {
        let changed = self.change(context, |instance| {
            let valid = (0..instance.appearance.len() as i32).contains(&state) && state != instance.state;
            if valid {
                instance.state = state;
            }
            valid
        });
        if let Some(key) = self.shown_key(context).filter(|_| changed) {
            self.update(key);
        }
    }

    pub fn settings_requested(&mut self, context: &str, settings: Object) {
        self.change(context, |instance| {
            instance.settings = settings;
            true
        });
        if let Some(key) = self.shown_key(context) {
            self.effect_value(EffectKind::KeyChanged, key);
        }
    }

    pub fn resources_requested(&mut self, context: &str, resources: Object) {
        self.change(context, |instance| {
            instance.resources = resources;
            true
        });
    }

    pub fn feedback_requested(&mut self, context: &str, ok: bool) {
        if let (Some(key), Some(parent)) = (self.shown_key(context), self.parent(context).map(|parent| parent.context.clone())) {
            self.overlays.insert(parent.clone(), if ok { Overlay::Ok } else { Overlay::Alert });
            self.update(key);
            self.effect_context(EffectKind::EndFeedbackLater, &parent, 0);
        }
    }

    pub fn end_feedback(&mut self, context: &str) {
        self.overlays.remove(context);
        if let Some(key) = self.shown_key(context) {
            self.update(key);
        }
    }

    /// What there is to see on @p key. The user's choice wins over what the action sends, which
    /// wins over the action's default.
    pub fn look(&self, key: i32) -> Look {
        let Some(instance) = self.instance(key) else {
            return Look::default();
        };
        let (key_instance, instance) = (instance, Self::face(instance));
        let chosen = key_instance.current();
        let states = self.definition(&instance.action).map(|action| action.states.as_slice());
        let default = states.and_then(|states| states.get((instance.state.max(0) as usize).min(states.len().saturating_sub(1))));
        let sent = self.titles.get(&instance.context).and_then(|titles| titles.get(&instance.state));
        let title = [Some(&chosen.title), sent, default.map(|state| &state.title)].into_iter().flatten().find(|title| !title.is_empty());
        Look {
            occupied: true,
            installed: states.is_some(),
            context: instance.context.clone(),
            action: instance.action.clone(),
            state: instance.state,
            title: title.cloned().unwrap_or_default(),
            style: chosen.style,
            image: chosen.image,
            default_image: default.map(|state| state.image.clone()).unwrap_or_default(),
            overlay: self.overlays.get(&key_instance.context).copied().unwrap_or(Overlay::None),
            pressed: self.pressed.get(&key) == Some(&key_instance.context),
        }
    }
}
