// SPDX-License-Identifier: GPL-3.0-or-later
//! Actions made of other ones: doing their steps in time, and telling apart how a key is pressed.
//!
//! The time is kept by the owner, who calls `proceed` when it is up. Every wait has an ID of its
//! own, so one that came to nothing does no harm.

use std::collections::{HashMap, VecDeque};

use super::Controller;
use crate::ffi::{Effect, EffectKind};
use crate::json::Lenient;
use crate::model::{self, Event, Instance};

/// How long a step is held down, and the pause after it, in milliseconds.
const PRESS: i32 = 50;
const PAUSE: i32 = 50;
/// A key held for longer than this is not just pressed.
const HOLD: i32 = 500;
/// How soon the second press has to follow.
const DOUBLE: i32 = 300;
const DEFAULT_DELAY: i32 = 1000;
const MAX_DELAY: i32 = 60 * 60 * 1000;

const PRESS_LANE: i32 = 0;
const DOUBLE_LANE: i32 = 1;
const HOLD_LANE: i32 = 2;

const LEFT_LANE: i32 = 0;
const RIGHT_LANE: i32 = 1;
const DIAL_PRESS_LANE: i32 = 2;
const TOUCH_LANE: i32 = 3;

struct Run {
    /// Contexts of the steps to come.
    next: VecDeque<String>,
    /// The step that is held down.
    down: Option<Event>,
    timer: String,
}

/// How far the press of a key with different kinds of presses has come.
#[derive(Clone, Copy, PartialEq)]
enum Phase {
    /// It is down, and may become a long press.
    Held,
    /// It was released, and may be pressed again.
    Released,
    /// It is down for the second time.
    Again,
    /// What it does is settled, but it is still down.
    Settled,
}

/// Everything under way, by the context of the key.
#[derive(Default)]
pub struct Runs {
    count: u64,
    runs: HashMap<String, Run>,
    presses: HashMap<String, (Phase, String)>,
}

fn lane(instance: &Instance, lane: i32) -> impl Iterator<Item = &Instance> {
    instance.steps.iter().filter(move |step| step.lane == lane)
}

impl Controller {
    /// Whose look the key has. One that tells presses apart looks like what a normal press does.
    pub(super) fn face(instance: &Instance) -> &Instance {
        if instance.action == model::KEY_LOGIC { lane(instance, PRESS_LANE).next().unwrap_or(instance) } else { instance }
    }

    /// Whether the steps of the key with this context are being done, or may be in a moment.
    pub(super) fn is_busy(&self, parent: &str) -> bool {
        self.runs.runs.contains_key(parent) || self.runs.presses.contains_key(parent)
    }

    fn wait(&mut self, milliseconds: i32) -> String {
        self.runs.count += 1;
        let timer = self.runs.count.to_string();
        self.effect_context(EffectKind::ProceedLater, &timer, milliseconds);
        timer
    }

    fn has_steps(&self, parent: &str, wanted: i32) -> bool {
        self.parent(parent).is_some_and(|parent| lane(parent, wanted).next().is_some())
    }

    pub(super) fn press_steps(&mut self, key: i32) {
        let Some(instance) = self.instance(key) else {
            return;
        };
        let (context, state) = (instance.context.clone(), instance.state);
        match instance.action.as_str() {
            model::MULTI => self.start_lane(&context, 0),
            model::MULTI_SWITCH if !self.runs.runs.contains_key(&context) => {
                self.start_lane(&context, state);
                self.change_state(&context, 1 - state);
            }
            model::RANDOM => {
                let steps: Vec<String> = instance.steps.iter().map(|step| step.context.clone()).collect();
                let chance = uuid::Uuid::new_v4().as_u128() % steps.len().max(1) as u128;
                self.start(&context, steps.into_iter().skip(chance as usize).take(1).collect());
            }
            model::KEY_LOGIC => self.press_logic(&context),
            model::DIAL => self.start_lane(&context, DIAL_PRESS_LANE),
            _ => {}
        }
    }

    /// Does the steps for turning a dial or touching the strip above it. While they are being
    /// done, turning further does nothing.
    pub(super) fn dial_steps(&mut self, dial: i32, ticks: Option<i32>) {
        if let Some(context) = self.instance(dial).filter(|instance| instance.action == model::DIAL).map(|instance| instance.context.clone()) {
            self.start_lane(&context, ticks.map_or(TOUCH_LANE, |ticks| if ticks < 0 { LEFT_LANE } else { RIGHT_LANE }));
        }
    }

    fn press_logic(&mut self, context: &str) {
        let second = self.runs.presses.get(context).is_some_and(|(phase, _)| *phase == Phase::Released);
        let next = if second {
            (Phase::Again, String::new())
        } else if self.has_steps(context, HOLD_LANE) {
            (Phase::Held, self.wait(HOLD))
        } else {
            (Phase::Held, String::new())
        };
        self.runs.presses.insert(context.to_owned(), next);
    }

    pub(super) fn release_steps(&mut self, context: &str) {
        match self.runs.presses.get(context) {
            Some((Phase::Held, _)) if self.has_steps(context, DOUBLE_LANE) => {
                let timer = self.wait(DOUBLE);
                self.runs.presses.insert(context.to_owned(), (Phase::Released, timer));
            }
            Some((phase @ (Phase::Held | Phase::Again | Phase::Settled), _)) => {
                let lane = match phase {
                    Phase::Held => Some(PRESS_LANE),
                    Phase::Again => Some(DOUBLE_LANE),
                    _ => None,
                };
                self.runs.presses.remove(context);
                if let Some(lane) = lane {
                    self.start_lane(context, lane);
                }
                self.settle(context);
            }
            _ => {}
        }
    }

    fn start_lane(&mut self, parent: &str, wanted: i32) {
        let steps = self.parent(parent).into_iter().flat_map(|parent| lane(parent, wanted)).map(|step| step.context.clone()).collect();
        self.start(parent, steps);
    }

    /// Does the steps, unless the key is still busy with the last press.
    fn start(&mut self, parent: &str, steps: VecDeque<String>) {
        if !self.runs.runs.contains_key(parent) {
            self.runs.runs.insert(parent.to_owned(), Run { next: steps, down: None, timer: String::new() });
            self.advance(parent);
        }
    }

    /// The wait with this ID is over.
    pub fn proceed(&mut self, timer: &str) {
        let run = self.runs.runs.iter().find(|(_, run)| run.timer == timer).map(|(parent, _)| parent.clone());
        if let Some(parent) = run {
            self.advance(&parent);
            return;
        }
        let press = self.runs.presses.iter().find(|(_, (_, wait))| wait == timer).map(|(parent, (phase, _))| (parent.clone(), *phase));
        match press {
            Some((parent, Phase::Held)) => {
                self.runs.presses.insert(parent.clone(), (Phase::Settled, String::new()));
                self.start_lane(&parent, HOLD_LANE);
            }
            Some((parent, _)) => {
                self.runs.presses.remove(&parent);
                self.start_lane(&parent, PRESS_LANE);
                self.settle(&parent);
            }
            None => {}
        }
    }

    /// Releases the step that is down, or presses the next one.
    fn advance(&mut self, parent: &str) {
        let Some(run) = self.runs.runs.get_mut(parent) else {
            return;
        };
        let mut pause = None;
        if let Some(event) = run.down.take() {
            let done = run.next.is_empty();
            self.release_step(event);
            pause = (!done).then_some(PAUSE);
        } else {
            while let Some(context) = self.runs.runs.get_mut(parent).and_then(|run| run.next.pop_front()) {
                let event = self.find(&context); // may have been deleted
                if event.action == model::DELAY {
                    let time = self.locate(&context).and_then(|location| self.at(location)).and_then(|(_, _, step)| step.settings.int(model::DELAY_TIME));
                    pause = Some(time.unwrap_or(DEFAULT_DELAY).clamp(0, MAX_DELAY));
                    break;
                }
                if event.valid && self.definition(&event.action).is_some() {
                    self.effect_event(EffectKind::KeyDown, event.clone());
                    if let Some(run) = self.runs.runs.get_mut(parent) {
                        run.down = Some(event);
                    }
                    pause = Some(PRESS);
                    break;
                }
            }
        }
        if let Some(pause) = pause {
            let timer = self.wait(pause);
            if let Some(run) = self.runs.runs.get_mut(parent) {
                run.timer = timer;
            }
        } else {
            self.runs.runs.remove(parent);
            self.settle(parent);
        }
    }

    fn release_step(&mut self, down: Event) {
        let now = self.find(&down.context);
        let event = if now.valid { now } else { down };
        let toggles = !event.in_multi && self.definition(&event.action).is_some_and(|definition| definition.automatic_states && definition.states.len() == 2);
        self.effect_event(EffectKind::KeyUp, event.clone());
        if toggles {
            self.effects.push(Effect { kind: EffectKind::ChangeState, value: i32::from(event.state == 0), event, ..Effect::default() });
        }
    }

    /// Lets go of the steps of a key that is no longer shown, once it has nothing more to do.
    fn settle(&mut self, parent: &str) {
        if self.is_busy(parent) || self.is_shown(parent) {
            return;
        }
        let steps: Vec<String> = self.parent(parent).into_iter().flat_map(|parent| &parent.steps).map(|step| step.context.clone()).collect();
        for step in steps {
            if self.appeared.remove(&step) {
                self.tell_member(EffectKind::Disappear, &step);
            }
        }
    }

    /// Does no more steps of the key with this context.
    fn stop(&mut self, parent: &str) {
        self.runs.presses.remove(parent);
        if let Some(event) = self.runs.runs.remove(parent).and_then(|run| run.down) {
            self.release_step(event);
        }
        self.settle(parent);
    }

    pub(super) fn stop_run(&mut self, key: i32) {
        if let Some(context) = self.instance(key).map(|instance| instance.context.clone()) {
            self.stop(&context);
        }
    }

    pub(super) fn stop_all(&mut self) {
        let parents: Vec<String> = self.runs.runs.keys().chain(self.runs.presses.keys()).cloned().collect();
        for parent in parents {
            self.stop(&parent);
        }
    }

    // Editing the steps of keys on the shown page

    /// Adds a step to the end of a list. Returns its context, or nothing if it does not fit there.
    pub fn add_step(&mut self, parent: &str, lane: i32, action: &str) -> String {
        let Some((key, own)) = self.shown_key(parent).and_then(|key| Some((key, self.instance(key).filter(|own| own.context == parent)?.action.clone()))) else {
            return String::new();
        };
        let fits = |definition: &&model::Action| {
            model::can_be_step(action) && (if matches!(own.as_str(), model::KEY_LOGIC | model::DIAL) { definition.in_key_logic } else { definition.in_multi_actions })
                && self.has_room(definition)
        };
        let Some(definition) = self.definition(action).filter(fits).filter(|_| (0..model::lanes(&own)).contains(&lane)) else {
            return String::new();
        };
        let step = Instance { lane, ..Instance::new(action, Some(definition)) };
        let context = step.context.clone();
        self.change_steps(key, |steps| steps.push(step));
        self.effect_context(EffectKind::Appear, &context, 0);
        context
    }

    /// Puts a step at a place in a list of the same key.
    pub fn move_step(&mut self, context: &str, lane: i32, position: i32) {
        let Some((key, parent)) = self.step(context) else {
            return;
        };
        if !(0..model::lanes(&parent)).contains(&lane) {
            return;
        }
        self.change_steps(key, |steps| {
            let Some(index) = steps.iter().position(|step| step.context == context) else {
                return;
            };
            let step = Instance { lane, ..steps.remove(index) };
            let mut places = steps.iter().enumerate().filter(|(_, step)| step.lane == lane).map(|(index, _)| index);
            let target = places.nth(usize::try_from(position).unwrap_or(0)).unwrap_or(steps.len());
            steps.insert(target, step);
        });
    }

    pub fn remove_step(&mut self, context: &str) {
        let Some((key, _)) = self.step(context) else {
            return;
        };
        self.stop_run(key);
        if self.appeared.remove(context) {
            self.tell_member(EffectKind::Disappear, context);
        }
        self.forget(context);
        self.change_steps(key, |steps| steps.retain(|step| step.context != context));
    }

    /// Chooses the state that a step brings about.
    pub fn set_step_state(&mut self, context: &str, state: i32) {
        if let Some((key, _)) = self.step(context) {
            self.edit_current("", |controller| controller.change_state(context, state));
            self.effect_value(EffectKind::KeyChanged, key);
        }
    }

    /// The key of a step on the shown page, and the action of that key.
    fn step(&self, context: &str) -> Option<(i32, String)> {
        let key = self.shown_key(context)?;
        self.instance(key).filter(|parent| parent.context != context).map(|parent| (key, parent.action.clone()))
    }

    fn change_steps(&mut self, key: i32, change: impl FnOnce(&mut Vec<Instance>)) {
        self.stop_run(key);
        self.edit_current("", |controller| {
            if let Some(instance) = controller.shown_mut().and_then(|page| page.keys.get_mut(&key)) {
                change(&mut instance.steps);
            }
            controller.mark_current();
        });
        self.update(key);
        self.effect_value(EffectKind::KeyChanged, key);
    }
}
