// SPDX-License-Identifier: GPL-3.0-or-later
//! Undoing what the user did in the editor.
//!
//! Only what a change made different is kept, so undoing it leaves alone what actions have saved
//! on other keys, and in other parts of the same key, since then.

use std::collections::HashMap;
use std::time::{Duration, Instant};

use super::Controller;
use crate::ffi::EffectKind;
use crate::model::{Instance, Page, Profile, ProfileOptions};

const MAX_CHANGES: usize = 100;
/// Changes of the same kind that follow this quickly count as one, such as typing a title.
const TOGETHER: Duration = Duration::from_secs(2);

/// Something before and after a change.
type Pair<T> = (T, T);
/// A page and the number of a key on it.
type Place = (String, i32);

#[derive(Default)]
struct Change {
    /// What it changed, if the next change may be joined to it.
    kind: String,
    profile: String,
    /// The page that was shown.
    shown: Pair<String>,
    name: Option<Pair<String>>,
    options: Option<Pair<ProfileOptions>>,
    /// The order of the pages, if some came or went.
    order: Option<Pair<Vec<String>>>,
    pages: Vec<Pair<Option<Page>>>,
    /// Keys of the other pages by page and number.
    keys: Vec<(Place, Pair<Option<Instance>>)>,
}

#[derive(Default)]
pub struct History {
    undo: Vec<Change>,
    redo: Vec<Change>,
    last: Option<Instant>,
}

fn differing<T: PartialEq + Clone>(before: &T, after: &T) -> Option<Pair<T>> {
    (before != after).then(|| (before.clone(), after.clone()))
}

impl Change {
    fn between(before: &Profile, after: &Profile) -> Self {
        let order = |profile: &Profile| profile.pages.iter().map(|page| page.id.clone()).collect::<Vec<_>>();
        let mut change = Self {
            profile: after.id.clone(),
            name: differing(&before.name, &after.name),
            options: differing(&before.options, &after.options),
            order: differing(&order(before), &order(after)),
            ..Self::default()
        };
        change.pages.extend(before.pages.iter().filter(|page| after.page(&page.id).is_none()).map(|page| (Some(page.clone()), None)));
        for page in &after.pages {
            let Some(old) = before.page(&page.id) else {
                change.pages.push((None, Some(page.clone())));
                continue;
            };
            let numbers = old.keys.keys().chain(page.keys.keys().filter(|key| !old.keys.contains_key(key)));
            for number in numbers {
                let pair = (old.keys.get(number).cloned(), page.keys.get(number).cloned());
                if pair.0 != pair.1 {
                    change.keys.push(((page.id.clone(), *number), pair));
                }
            }
        }
        change
    }

    fn changes_keys(&self) -> bool {
        !self.keys.is_empty() || !self.pages.is_empty() || self.order.is_some()
    }

    fn is_empty(&self) -> bool {
        self.name.is_none() && self.options.is_none() && !self.changes_keys()
    }

    /// Joins a later change of the same kind to this one.
    fn extend(&mut self, later: Self) {
        self.shown.1 = later.shown.1;
        self.name = join(self.name.take(), later.name);
        self.options = join(self.options.take(), later.options);
        for (place, pair) in later.keys {
            match self.keys.iter_mut().find(|(known, _)| *known == place) {
                Some((_, known)) => known.1 = pair.1,
                None => self.keys.push((place, pair)),
            }
        }
        self.keys.retain(|(_, pair)| pair.0 != pair.1);
        self.name.take_if(|pair| pair.0 == pair.1);
        self.options.take_if(|pair| pair.0 == pair.1);
    }

    /// What is about to vanish has to come back the way it is now.
    fn keep(&mut self, live: &[Instance], pages: &[Page]) {
        let staying: Vec<String> = self.keys.iter().filter_map(|(_, pair)| Some(pair.1.as_ref()?.context.clone())).collect();
        for old in self.keys.iter_mut().filter_map(|(_, pair)| pair.0.as_mut()).filter(|old| !staying.contains(&old.context)) {
            if let Some(now) = live.iter().find(|instance| instance.context == old.context) {
                old.clone_from(now);
            }
        }
        for old in self.pages.iter_mut().filter_map(|pair| pair.0.as_mut()) {
            if let Some(now) = pages.iter().find(|page| page.id == old.id) {
                old.clone_from(now);
            }
        }
    }

    /// Exchanges before and after.
    fn reverse(&mut self) {
        fn swap<T>(pair: &mut Pair<T>) {
            std::mem::swap(&mut pair.0, &mut pair.1);
        }
        swap(&mut self.shown);
        self.name.iter_mut().for_each(swap);
        self.options.iter_mut().for_each(swap);
        self.order.iter_mut().for_each(swap);
        self.pages.iter_mut().for_each(swap);
        self.keys.iter_mut().for_each(|(_, pair)| swap(pair));
    }
}

fn join<T>(earlier: Option<Pair<T>>, later: Option<Pair<T>>) -> Option<Pair<T>> {
    match (earlier, later) {
        (Some(earlier), Some(later)) => Some((earlier.0, later.1)),
        (earlier, later) => earlier.or(later),
    }
}

/// Brings @p instance from @p old to @p new, as far as these two differ.
fn carry_over(instance: &mut Instance, old: &Instance, new: &Instance) {
    macro_rules! carry {
        ($($field:ident),*) => {
            $(if old.$field != new.$field {
                instance.$field.clone_from(&new.$field);
            })*
        };
    }
    carry!(action, settings, resources, state, appearance, lane);
    let live = std::mem::take(&mut instance.steps);
    instance.steps = if old.steps == new.steps { live } else { new.steps.iter().map(|step| renewed(step, &old.steps, &live)).collect() };
}

/// @p new with what has changed among @p live since @p old.
fn renewed(new: &Instance, old: &[Instance], live: &[Instance]) -> Instance {
    let find = |list: &[Instance]| list.iter().find(|instance| instance.context == new.context).cloned();
    match (find(old), find(live)) {
        (Some(old), Some(mut live)) => {
            carry_over(&mut live, &old, new);
            live
        }
        _ => new.clone(),
    }
}

impl Controller {
    /// Makes a change that can be undone. Those of the same @p kind are joined, unless it is empty.
    pub(super) fn edit<R>(&mut self, profile: &str, kind: &str, change: impl FnOnce(&mut Self) -> R) -> R {
        let find = |controller: &Self| controller.profiles.iter().find(|content| content.id == profile).cloned();
        let (before, shown) = (find(self), self.page.clone());
        let result = change(self);
        if let (Some(before), Some(after)) = (before, find(self)) {
            let made = Change { kind: kind.to_owned(), shown: (shown, self.page.clone()), ..Change::between(&before, &after) };
            if !made.is_empty() {
                self.remember(made);
            }
        }
        result
    }

    pub(super) fn edit_current<R>(&mut self, kind: &str, change: impl FnOnce(&mut Self) -> R) -> R {
        self.edit(&self.profile_id(), kind, change)
    }

    fn remember(&mut self, change: Change) {
        let history = &mut self.history;
        let soon = history.last.is_some_and(|last| last.elapsed() < TOGETHER) && history.redo.is_empty();
        let same = |last: &&mut Change| soon && !change.kind.is_empty() && last.kind == change.kind && last.profile == change.profile;
        match history.undo.last_mut().filter(same) {
            Some(last) => {
                last.extend(change);
                if last.is_empty() {
                    history.undo.pop(); // such as a letter that was typed and deleted
                }
            }
            None => history.undo.push(change),
        }
        if history.undo.len() > MAX_CHANGES {
            history.undo.remove(0);
        }
        history.redo.clear();
        history.last = Some(Instant::now());
        self.effect(EffectKind::HistoryChanged);
    }

    /// Drops the changes of a profile that is no longer there.
    pub(super) fn forget_history(&mut self, profile: &str) {
        self.history.undo.retain(|change| change.profile != profile);
        self.history.redo.retain(|change| change.profile != profile);
        self.effect(EffectKind::HistoryChanged);
    }

    pub fn can_undo(&self) -> bool {
        !self.history.undo.is_empty()
    }

    pub fn can_redo(&self) -> bool {
        !self.history.redo.is_empty()
    }

    pub fn undo(&mut self) {
        if let Some(mut change) = self.history.undo.pop() {
            change.reverse();
            self.make(&mut change);
            change.reverse();
            self.history.redo.push(change);
            self.finish_history();
        }
    }

    pub fn redo(&mut self) {
        if let Some(mut change) = self.history.redo.pop() {
            self.make(&mut change);
            self.history.undo.push(change);
            self.finish_history();
        }
    }

    fn finish_history(&mut self) {
        self.history.last = None; // what follows is a change of its own
        self.effect(EffectKind::HistoryChanged);
    }

    /// Makes a change again, and shows the page where it happened.
    fn make(&mut self, change: &mut Change) {
        if self.index(&change.profile).is_none() {
            return;
        }
        if let Some((_, options)) = &change.options {
            self.change_options(&change.profile, *options);
        }
        if let Some((_, name)) = &change.name {
            self.change_name(&change.profile, name);
        }
        if !change.changes_keys() {
            return;
        }
        self.stop_all();
        self.show_profile(&change.profile);
        // Everything that is on a page now, by context. Keys may have moved.
        let live: Vec<Instance> = self.current().pages.iter().flat_map(|page| page.keys.values()).cloned().collect();
        change.keep(&live, &self.current().pages);
        let change = &*change;
        let old: Vec<Instance> = change
            .keys
            .iter()
            .filter_map(|(_, pair)| pair.0.clone())
            .chain(change.pages.iter().filter_map(|pair| pair.0.as_ref()).flat_map(|page| page.keys.values().cloned()))
            .collect();
        let whole = !change.pages.is_empty() || change.order.is_some() || change.shown.1 != self.page || change.keys.iter().any(|((page, _), _)| *page != self.page);
        let numbers: Vec<i32> = change.keys.iter().map(|((_, key), _)| *key).collect();
        if whole {
            self.hide_page();
        } else {
            numbers.iter().for_each(|key| self.disappear(*key));
        }
        if let Some(profile) = self.current_mut() {
            profile.pages.retain(|page| !change.pages.iter().any(|pair| pair.0.as_ref().is_some_and(|gone| gone.id == page.id)));
            profile.pages.extend(change.pages.iter().filter_map(|pair| pair.1.clone()));
            for ((page, key), (_, new)) in &change.keys {
                let Some(page) = profile.page_mut(page) else {
                    continue;
                };
                match new {
                    Some(new) => page.keys.insert(*key, renewed(new, &old, &live)),
                    None => page.keys.remove(key),
                };
            }
            if let Some((_, order)) = &change.order {
                profile.pages.sort_by_key(|page| order.iter().position(|id| *id == page.id).unwrap_or(usize::MAX));
            }
            profile.ensure_page();
        }
        self.mark_current();
        for context in old.iter().flat_map(Instance::family).map(|instance| &instance.context) {
            if self.locate(context).is_none() {
                self.forget(context);
                self.overlays.remove(context);
            }
        }
        if whole {
            let shown = Some(&change.shown.1).filter(|page| self.current().page(page).is_some()).cloned();
            let target = shown.unwrap_or_else(|| self.current().first_page());
            self.show_page(target);
            self.effect(EffectKind::StructureChanged);
            return;
        }
        let settings: HashMap<&String, &Instance> = old.iter().flat_map(Instance::family).map(|instance| (&instance.context, instance)).collect();
        for key in numbers {
            self.appear(key);
            self.update(key);
            let family: Vec<_> = self.instance(key).into_iter().flat_map(Instance::family).map(|member| (member.context.clone(), member.settings.clone())).collect();
            for (context, now) in family {
                if settings.get(&context).is_some_and(|old| old.settings != now) {
                    self.tell_member(EffectKind::SettingsEdited, &context); // for an open settings page
                }
            }
            self.effect_value(EffectKind::KeyChanged, key);
        }
    }
}
