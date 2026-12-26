// SPDX-License-Identifier: GPL-3.0-or-later
//! Views: keys that an action fills by itself, in place of a page. One column at the edge is only
//! for finding the way: back at the top, scrolling at the bottom. The page below goes on, but is
//! neither seen nor pressed.

use super::Controller;
use crate::ffi::{EffectKind, Event};
use crate::model::{self, Page, Profile};

// What a key of a view is. Those of the action count from 1.
const BACK: i32 = 0;
const NOTHING: i32 = -1;
const UP: i32 = -2;
const DOWN: i32 = -3;
/// The same if there is nothing more in this direction.
const UP_END: i32 = -4;
const DOWN_END: i32 = -5;
/// Pressing this closes the popout.
const DISMISS: i32 = -6;
/// The options of a popout count from the one after this.
const OPTION: i32 = 1000;
/// An open popout takes up to this many columns beside its key.
const POPOUT_COLUMNS: i32 = 2;

pub struct View {
    /// The key it belongs to.
    pub owner: Event,
    /// How many keys the action has filled, also those that are not shown.
    count: i32,
    /// How many of them are above the ones shown.
    start: i32,
    pressed: Option<i32>,
    popout: Option<Popout>,
}

/// Options beside a key of the view. All others are dark until it is closed.
struct Popout {
    /// The key of the action that it belongs to, counted from 1.
    anchor: i32,
    count: i32,
}

impl Controller {
    /// Opens the view of the key with this context, or changes how many keys it has. Only a key
    /// that can be seen may open one. The caller has the pictures and draws what changes.
    pub fn open_view(&mut self, context: &str, count: i32) -> bool {
        if let Some(view) = self.view.as_mut().filter(|view| view.owner.context == context) {
            view.count = count;
            self.scroll_view_to(self.view_start());
            return true;
        }
        if !self.is_shown(context) {
            return false;
        }
        self.close_view();
        self.view = Some(View { owner: self.find(context), count, start: 0, pressed: None, popout: None });
        self.draw_all();
        self.effect(EffectKind::ViewChanged);
        true
    }

    pub fn close_view(&mut self) {
        if let Some(view) = self.view.take() {
            self.effect_event(EffectKind::ViewClosed, view.owner);
            self.draw_all();
            self.effect(EffectKind::ViewChanged);
        }
    }

    /// Context of the key whose view is open, or an empty string.
    pub fn view_owner(&self) -> String {
        self.view.as_ref().map(|view| view.owner.context.clone()).unwrap_or_default()
    }

    /// How many keys of the action are shown at once.
    fn view_size(&self) -> i32 {
        ((self.deck.grid.columns - 1) * self.deck.grid.rows).max(1)
    }

    pub fn view_start(&self) -> i32 {
        self.view.as_ref().map_or(0, |view| view.start)
    }

    /// Shows the part of the view with this key of the action, or the last part.
    pub fn scroll_view_to(&mut self, start: i32) {
        let size = self.view_size();
        if let Some(view) = &mut self.view {
            view.start = start.clamp(0, (view.count - 1).max(0)) / size * size;
        }
    }

    /// Opens a popout with @p count options at a key of the action, counted from 0, or closes it if
    /// there is no such key. Returns whether one is open. The caller draws what changes.
    pub fn set_view_popout(&mut self, anchor: i32, count: i32) -> bool {
        let size = self.view_size();
        let Some(view) = &mut self.view else {
            return false;
        };
        let shown = view.start..view.count.min(view.start + size);
        view.popout = (count > 0 && shown.contains(&anchor)).then_some(Popout { anchor: anchor + 1, count });
        view.popout.is_some()
    }

    pub fn has_view_popout(&self) -> bool {
        self.view.as_ref().is_some_and(|view| view.popout.is_some())
    }

    /// Whether an open popout makes this key dark.
    pub fn view_dimmed(&self, key: i32) -> bool {
        let number = self.view_key(key);
        let popout = self.view.as_ref().and_then(|view| view.popout.as_ref());
        popout.is_some_and(|popout| (1..=OPTION).contains(&number) && number != popout.anchor)
    }

    /// The option of the popout at this place of the content area, counted from 0. The block is on
    /// the side with more room, and as close to the height of its key as possible.
    fn popout_option(&self, view: &View, column: i32, row: i32) -> Option<i32> {
        let popout = view.popout.as_ref()?;
        let (columns, rows) = (self.deck.grid.columns - 1, self.deck.grid.rows);
        let at = popout.anchor - 1 - view.start;
        let (left, right) = (at % columns, columns - 1 - at % columns);
        let on_right = if left == right { !self.settings.navigation_right } else { right > left };
        let first = if on_right { at % columns + 1 } else { at % columns - POPOUT_COLUMNS };
        let count = popout.count.min(POPOUT_COLUMNS * rows);
        let needed = (count + POPOUT_COLUMNS - 1) / POPOUT_COLUMNS;
        let top = (at / columns - (needed - 1) / 2).clamp(0, rows - needed);
        let option = (row - top) * POPOUT_COLUMNS + column - first;
        ((0..POPOUT_COLUMNS).contains(&(column - first)) && row >= top && option < count).then_some(option)
    }

    fn is_navigation(&self, key: i32) -> bool {
        key % self.deck.grid.columns == self.back_key()
    }

    /// What is on @p key of the deck, as in the constants above.
    pub fn view_key(&self, key: i32) -> i32 {
        let Some(view) = self.view.as_ref().filter(|_| self.deck.grid.is_key(key)) else {
            return NOTHING;
        };
        let (columns, rows, size) = (self.deck.grid.columns, self.deck.grid.rows, self.view_size());
        let (column, row) = (key % columns, key / columns);
        let right = self.settings.navigation_right;
        if column == if right { columns - 1 } else { 0 } {
            return match rows - row {
                _ if row == 0 => BACK,
                _ if view.count <= size => NOTHING,
                // Scrolling waits until the popout is closed.
                1 if view.start + size < view.count && view.popout.is_none() => DOWN,
                1 => DOWN_END,
                2 if view.start > 0 && view.popout.is_none() => UP,
                2 => UP_END,
                _ => NOTHING,
            };
        }
        let column = column - i32::from(!right);
        if let Some(option) = self.popout_option(view, column, row) {
            return OPTION + 1 + option;
        }
        let number = view.start + row * (columns - 1) + column;
        if number < view.count { number + 1 } else { NOTHING }
    }

    pub fn view_pressed(&self, key: i32) -> bool {
        self.view.as_ref().is_some_and(|view| view.pressed == Some(key))
    }

    pub(super) fn press_view(&mut self, key: i32) {
        let mut number = self.view_key(key);
        if self.has_view_popout() && number <= OPTION && (number == BACK || !self.is_navigation(key)) {
            number = DISMISS;
        }
        let Some(view) = self.view.as_mut().filter(|_| number >= BACK || matches!(number, UP | DOWN | DISMISS)) else {
            return;
        };
        // One at a time: whatever was pressed before is over.
        let before = view.pressed.replace(key);
        let event = view.owner.clone();
        for key in before.into_iter().chain([key]) {
            self.effect_value(EffectKind::Draw, key);
        }
        self.effects.push(crate::ffi::Effect { kind: EffectKind::ViewKeyDown, value: number, event, ..Default::default() });
    }

    pub(super) fn release_view(&mut self, key: i32) {
        if self.view_pressed(key) {
            if let Some(view) = &mut self.view {
                view.pressed = None;
                let owner = view.owner.clone();
                self.effect_event(EffectKind::ViewKeyUp, owner);
            }
            self.effect_value(EffectKind::Draw, key);
        }
    }
    pub fn navigation_right(&self) -> bool {
        self.settings.navigation_right
    }

    /// Chooses the side for the keys to go back and to scroll, and moves those in folders there.
    pub fn set_navigation_right(&mut self, right: bool) {
        if right == self.settings.navigation_right {
            return;
        }
        self.settings.navigation_right = right;
        self.save_options();
        let (from, to) = if right { (0, self.deck.grid.columns - 1) } else { (self.deck.grid.columns - 1, 0) };
        let view = self.view.take(); // stays open
        self.hide_page();
        let mut moved = Vec::new();
        let mut changed = Vec::new();
        for profile in &mut self.profiles {
            let pages = move_back_keys(profile, from, to);
            if !pages.is_empty() {
                changed.push(profile.id.clone());
                moved.extend(pages);
            }
        }
        self.history.move_keys(&moved, from, to);
        for profile in changed {
            self.mark(&profile);
        }
        self.show_page(self.page.clone());
        self.view = view;
        self.draw_all();
        self.effect(EffectKind::ViewChanged);
        self.effect(EffectKind::StructureChanged);
    }

    /// The key that leads out of folders.
    pub(super) fn back_key(&self) -> i32 {
        if self.settings.navigation_right { self.deck.grid.columns - 1 } else { 0 }
    }
}

/// Exchanges two keys of a page.
pub(super) fn exchange(page: &mut Page, from: i32, to: i32) {
    let keys = (page.keys.remove(&from), page.keys.remove(&to));
    page.keys.extend(keys.0.map(|key| (to, key)));
    page.keys.extend(keys.1.map(|key| (from, key)));
}

/// Moves the keys that lead out of folders, if they are where they were put. Returns the pages.
pub(super) fn move_back_keys(profile: &mut Profile, from: i32, to: i32) -> Vec<String> {
    let mut moved = Vec::new();
    for page in profile.pages.iter_mut().filter(|page| from != to && !page.parent.is_empty()) {
        let is_back = |key: i32| page.keys.get(&key).is_some_and(|instance| instance.action == model::BACK);
        if is_back(from) && !is_back(to) {
            exchange(page, from, to);
            moved.push(page.id.clone());
        }
    }
    moved
}
