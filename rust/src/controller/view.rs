// SPDX-License-Identifier: GPL-3.0-or-later
//! Views: keys that an action fills by itself, in place of a page. The first one always leads
//! back. The page below goes on, but is neither seen nor pressed.

use super::Controller;
use crate::ffi::{EffectKind, Event};

/// Number of the key that leads back. Those of the action follow it.
const BACK: i32 = 0;

pub struct View {
    /// The key it belongs to.
    pub owner: Event,
    /// How many keys the action has filled.
    count: i32,
    pressed: Option<i32>,
}

impl Controller {
    /// Opens the view of the key with this context, or changes how many keys it has. Only a key
    /// that can be seen may open one. The caller has the pictures and draws what changes.
    pub fn open_view(&mut self, context: &str, count: i32) -> bool {
        if let Some(view) = self.view.as_mut().filter(|view| view.owner.context == context) {
            view.count = count;
            return true;
        }
        if !self.is_shown(context) {
            return false;
        }
        self.close_view();
        self.view = Some(View { owner: self.find(context), count, pressed: None });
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

    /// What is on @p key of the deck: 0 leads back, others count from 1, and -1 is nothing.
    pub fn view_key(&self, key: i32) -> i32 {
        self.view.as_ref().filter(|view| self.deck.grid.is_key(key) && key <= view.count).map_or(-1, |_| key)
    }

    pub fn view_pressed(&self, key: i32) -> bool {
        self.view.as_ref().is_some_and(|view| view.pressed == Some(key))
    }

    pub(super) fn press_view(&mut self, key: i32) {
        let number = self.view_key(key);
        let Some(view) = self.view.as_mut().filter(|_| number >= BACK) else {
            return;
        };
        view.pressed = Some(key);
        let event = view.owner.clone();
        self.effect_value(EffectKind::Draw, key);
        self.effects.push(crate::ffi::Effect { kind: EffectKind::ViewKeyDown, value: number, event, ..Default::default() });
    }

    pub(super) fn release_view(&mut self, key: i32) {
        if self.view_pressed(key) {
            if let Some(view) = &mut self.view {
                view.pressed = None;
            }
            self.effect_value(EffectKind::Draw, key);
        }
    }
}
