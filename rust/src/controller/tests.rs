// SPDX-License-Identifier: GPL-3.0-or-later
#![allow(clippy::unwrap_used, clippy::indexing_slicing)]
use std::path::Path;

use super::*;
use crate::files;
use crate::model::State;
use serde_json::{Value, json};

fn action(uuid: &str, states: usize) -> Action {
    Action {
        uuid: uuid.into(),
        backend: "b".into(),
        states: vec![State::default(); states],
        automatic_states: states == 2 && uuid != model::MULTI_SWITCH,
        in_multi_actions: uuid != "alone",
        in_key_logic: true,
        supports_keys: !uuid.starts_with("dial") && uuid != model::DIAL,
        supports_dials: uuid.starts_with("dial") || uuid == model::DIAL,
        ..Action::default()
    }
}

fn controller(root: &Path) -> Controller {
    let mut actions: Vec<Action> =
        [model::FOLDER, model::BACK, model::NEXT_PAGE, model::PREVIOUS_PAGE, model::MULTI, model::RANDOM, model::KEY_LOGIC, model::DELAY, "a", "b", "c", "alone"]
            .map(|uuid| action(uuid, 1))
            .into();
    actions.extend(["dial", model::DIAL].map(|uuid| action(uuid, 1)));
    actions.extend([model::MULTI_SWITCH, "two"].map(|uuid| action(uuid, 2)));
    let store = Store::new(&files::text(root));
    let profiles = store.load_all("D");
    let mut deck = Controller::new(Deck { id: "D".into(), part: String::new(), grid: Grid { columns: 8, rows: 4, dials: 2 } }, store, profiles, actions, "Default");
    log(&mut deck);
    deck
}

/// Carries out the effects and says what the actions got to know, with waits as numbers.
fn log(deck: &mut Controller) -> (Vec<String>, Vec<(String, i32)>) {
    let (mut told, mut waits) = (Vec::new(), Vec::new());
    loop {
        let effects = deck.take_effects();
        if effects.is_empty() {
            return (told, waits);
        }
        for effect in effects {
            let name = match effect.kind {
                EffectKind::Appear => {
                    let event = deck.take_appearance(&effect.context);
                    if event.valid {
                        told.push(format!("+{}", event.action));
                    }
                    continue;
                }
                EffectKind::ChangeState => {
                    deck.state_requested(&effect.event.context, effect.value);
                    continue;
                }
                EffectKind::ProceedLater => {
                    waits.push((effect.context, effect.value));
                    continue;
                }
                EffectKind::Disappear => "-",
                EffectKind::KeyDown => "v",
                EffectKind::KeyUp => "^",
                EffectKind::DialTurned => {
                    told.push(format!("{}{}{:+}", effect.event.action, if effect.x == 1 { "v" } else { "" }, effect.value));
                    continue;
                }
                EffectKind::DialTouched => {
                    told.push(format!("{}@{},{},{}", effect.event.action, effect.x, effect.y, effect.value));
                    continue;
                }
                EffectKind::SettingsEdited => "s",
                _ => continue,
            };
            told.push(format!("{name}{}", effect.event.action));
        }
    }
}

fn told(deck: &mut Controller) -> String {
    log(deck).0.join(" ")
}

/// Lets time pass until nothing is left to do. Returns what happened and how long it took.
fn finish(deck: &mut Controller) -> (String, i32) {
    let (mut all, mut time) = (Vec::new(), 0);
    let (first, mut waits) = log(deck);
    all.extend(first);
    while !waits.is_empty() {
        let (timer, milliseconds) = waits.remove(0);
        time += milliseconds;
        deck.proceed(&timer);
        let (more, new) = log(deck);
        all.extend(more);
        waits.extend(new);
    }
    (all.join(" "), time)
}

fn context(deck: &Controller, key: i32) -> String {
    deck.instance(key).unwrap().context.clone()
}

fn with_steps(deck: &mut Controller, key: i32, parent: &str, steps: &[(i32, &str)]) -> Vec<String> {
    assert!(deck.assign(key, parent));
    let parent = context(deck, key);
    let contexts = steps.iter().map(|(lane, action)| deck.add_step(&parent, *lane, action)).collect();
    log(deck);
    contexts
}

#[test]
fn multi_action() {
    let dir = tempfile::tempdir().unwrap();
    let mut deck = controller(dir.path());
    let steps = with_steps(&mut deck, 0, model::MULTI, &[(0, "a"), (0, model::DELAY), (0, "two"), (0, "alone"), (1, "a"), (0, model::MULTI), (0, model::FOLDER)]);
    assert!(steps[3..].iter().all(String::is_empty));
    deck.set_settings(&steps[1], json!({"duration": 300}).as_object().unwrap().clone());
    deck.set_step_state(&steps[2], 1);
    log(&mut deck);
    let event = deck.find(&steps[2]);
    assert!(event.in_multi && event.state == 1 && !deck.find(&context(&deck, 0)).in_multi);

    deck.press(0);
    deck.release(0);
    deck.press(0); // too early
    deck.release(0);
    let multi = model::MULTI;
    assert_eq!(finish(&mut deck), (format!("v{multi} va ^{multi} v{multi} ^{multi} ^a vtwo ^two"), 450));
    assert_eq!(deck.find(&steps[2]).state, 1); // the choice of the user
    deck.state_requested(&steps[2], 0);
    assert_eq!(deck.find(&steps[2]).state, 1);

    // Goes on when the page changes, and the steps only vanish after that.
    deck.press(0);
    deck.release(0);
    deck.add_page();
    let (all, _) = finish(&mut deck);
    assert!(all.contains(&format!("-{multi} ")) && all.ends_with("^a vtwo ^two -a -kachel.multi.delay -two"), "{all}");

    // Deleting the key stops it and releases what is down.
    deck.turn_page(-1);
    log(&mut deck);
    deck.press(0);
    deck.release(0);
    deck.clear(0);
    let (all, _) = finish(&mut deck);
    assert!(all.contains("^a -kachel.multi -a -kachel.multi.delay -two") && !all.contains("vtwo"), "{all}");
    assert!(!deck.is_busy(&event.context));
}

#[test]
fn switch_and_random() {
    let dir = tempfile::tempdir().unwrap();
    let mut deck = controller(dir.path());
    with_steps(&mut deck, 0, model::MULTI_SWITCH, &[(0, "a"), (1, "b")]);
    let press = |deck: &mut Controller, key| {
        deck.press(key);
        deck.release(key);
        finish(deck).0
    };
    assert!(press(&mut deck, 0).ends_with("^a"));
    assert_eq!(deck.instance(0).unwrap().state, 1);
    assert!(press(&mut deck, 0).ends_with("^b"));
    assert_eq!(deck.instance(0).unwrap().state, 0);
    with_steps(&mut deck, 1, model::RANDOM, &[(0, "a"), (0, "b"), (0, "c")]);
    let results: HashSet<String> = (0..200).map(|_| press(&mut deck, 1)).collect();
    assert_eq!(results.len(), 3);
    with_steps(&mut deck, 2, model::RANDOM, &[]);
    assert!(!press(&mut deck, 2).contains(" va"));
}

#[test]
fn key_logic() {
    let dir = tempfile::tempdir().unwrap();
    let mut deck = controller(dir.path());
    let steps = with_steps(&mut deck, 0, model::KEY_LOGIC, &[(0, "two"), (1, "b"), (2, "alone")]);
    assert!(!deck.find(&steps[0]).in_multi);
    assert_eq!(deck.look(0).context, steps[0]);
    let first = |deck: &mut Controller| {
        deck.press(0);
        log(deck).1.remove(0)
    };

    // One press, which has to wait for a second one
    let hold = first(&mut deck);
    assert_eq!(hold.1, 500);
    deck.release(0);
    deck.proceed(&hold.0); // came to nothing
    assert_eq!(finish(&mut deck).0, format!("^{} vtwo ^two", model::KEY_LOGIC));
    assert_eq!(deck.find(&steps[0]).state, 1);
    // Two
    first(&mut deck);
    deck.release(0);
    log(&mut deck);
    deck.press(0);
    deck.release(0);
    assert!(finish(&mut deck).0.contains("vb"));
    // A long one, which happens while the key is down
    let hold = first(&mut deck);
    deck.proceed(&hold.0);
    assert_eq!(finish(&mut deck).0, "valone ^alone");
    deck.release(0);
    assert_eq!(finish(&mut deck).0, format!("^{}", model::KEY_LOGIC));
    assert!(!deck.is_busy(&context(&deck, 0)));

    // Without the others, there is nothing to wait for.
    with_steps(&mut deck, 1, model::KEY_LOGIC, &[(0, "a")]);
    deck.press(1);
    assert!(!told(&mut deck).contains("va"));
    deck.release(1);
    assert_eq!(told(&mut deck), format!("va ^{}", model::KEY_LOGIC));
}

#[test]
fn edits_steps() {
    let dir = tempfile::tempdir().unwrap();
    let mut deck = controller(dir.path());
    let steps = with_steps(&mut deck, 0, model::KEY_LOGIC, &[(0, "a"), (0, "b"), (1, "c")]);
    let order = |deck: &Controller, key: i32| deck.instance(key).unwrap().steps.iter().map(|step| format!("{}{}", step.action, step.lane)).collect::<Vec<_>>().join(" ");
    deck.move_step(&steps[0], 0, 1);
    assert_eq!(order(&deck, 0), "b0 c1 a0");
    deck.move_step(&steps[0], 1, 0);
    assert_eq!(order(&deck, 0), "b0 a1 c1");
    deck.move_step(&steps[0], 3, 0);
    deck.undo();
    deck.undo();
    assert_eq!(order(&deck, 0), "a0 b0 c1");
    deck.remove_step(&steps[1]);
    assert!(told(&mut deck).contains("-b"));
    deck.undo();
    assert!(told(&mut deck).contains("+b"));
    assert_eq!(order(&deck, 0), "a0 b0 c1");

    // Copies are independent, and everything survives a restart.
    let copy = deck.instance(0).unwrap().clone();
    assert!(deck.paste(9, copy));
    assert!(steps.iter().all(|step| deck.locate(step).unwrap().2 == 0) && order(&deck, 9) == "a0 b0 c1");
    deck.save();
    assert_eq!(controller(dir.path()).profiles(), deck.profiles());
    log(&mut deck);
    let everything = deck.visible().len();
    deck.remove_backend("b");
    assert_eq!((everything, deck.visible().len()), (8, 0));
}

#[test]
fn page_keys() {
    let dir = tempfile::tempdir().unwrap();
    let mut deck = controller(dir.path());
    let keys = |deck: &Controller, page: usize| {
        deck.current().pages[page].keys.iter().map(|(key, instance)| format!("{key}{}", &instance.action[11..])).collect::<Vec<_>>().join(" ")
    };
    deck.add_page();
    assert_eq!((keys(&deck, 0), keys(&deck, 1)), ("31.next".into(), "24.previous".into()));
    deck.assign(31, "kachel.page.previous"); // in the way
    deck.add_page();
    assert_eq!((keys(&deck, 1), keys(&deck, 2)), ("24.previous 31.previous".into(), "24.previous".into()));
    let id = deck.profile_id();
    deck.set_profile_options(&id, ProfileOptions { carousel: false, ..ProfileOptions::default() });
    deck.add_page();
    assert_eq!(keys(&deck, 3), "24.previous");
    deck.set_profile_options(&id, ProfileOptions { page_keys: false, ..ProfileOptions::default() });
    deck.add_page();
    assert_eq!((keys(&deck, 3), keys(&deck, 4)), ("24.previous".into(), String::new()));
    for _ in 0..2 {
        deck.undo();
    }
    assert_eq!(deck.current().pages.len(), 3);
}

#[test]
fn page_keys_at_the_ends() {
    let dir = tempfile::tempdir().unwrap();
    let mut deck = controller(dir.path());
    let id = deck.profile_id();
    let keys = |deck: &Controller| {
        let page = |page: &Page| page.keys.iter().map(|(key, instance)| format!("{key}{}", &instance.action[11..])).collect::<Vec<_>>().join(" ");
        deck.current().pages.iter().map(page).collect::<Vec<_>>().join(" | ")
    };
    let around = ProfileOptions { last_page_key: true, ..ProfileOptions::default() };
    deck.add_page();
    deck.set_profile_options(&id, around);
    assert_eq!(keys(&deck), "31.next | 24.previous 31.next");
    log(&mut deck);
    assert_eq!(deck.visible().len(), 2);
    deck.set_profile_options(&id, ProfileOptions::default());
    assert_eq!(keys(&deck), "31.next | 24.previous");
    deck.set_profile_options(&id, around);
    deck.add_page();
    assert_eq!(keys(&deck), "31.next | 24.previous 31.next | 24.previous 31.next");
    // Without a carousel, the last one would do nothing.
    deck.set_profile_options(&id, ProfileOptions { carousel: false, ..around });
    assert_eq!(keys(&deck), "31.next | 24.previous 31.next | 24.previous");
    let order = deck.current().page_order();
    deck.remove_page(&order[2]);
    assert_eq!(keys(&deck), "31.next | 24.previous");
    deck.undo();
    deck.remove_page(&order[0]);
    assert_eq!(keys(&deck), "31.next | 24.previous");
    // Keys that the user changed stay.
    deck.go_to_page(&order[1]);
    deck.set_appearance(31, 0, Appearance { title: "On".into(), ..Appearance::default() });
    deck.remove_page(&order[2]);
    assert_eq!(keys(&deck), "31.next");
}

#[test]
fn default_profile() {
    let dir = tempfile::tempdir().unwrap();
    let mut deck = controller(dir.path());
    let first = deck.profile_id();
    let game = deck.create_profile("Game");
    let other = deck.create_profile("Other");
    deck.add_app(&game, "game");
    deck.set_default_profile("nonsense");
    assert_eq!(deck.default_profile(), "");
    deck.set_default_profile(&first);
    deck.follow_app(&["editor".into()]);
    assert_eq!(deck.profile_id(), other); // chosen by hand
    deck.follow_app(&["game".into()]);
    deck.follow_app(&["editor".into()]);
    assert_eq!(deck.profile_id(), first);
    deck.switch_profile(&other);
    deck.save();
    let mut deck = controller(dir.path());
    assert_eq!(deck.profile_id(), first);
    assert!(deck.remove_profile(&first));
    assert_eq!(deck.default_profile(), "");
}

#[test]
fn undo() {
    let dir = tempfile::tempdir().unwrap();
    let mut deck = controller(dir.path());
    let settings = |value: i32| json!({"v": value}).as_object().unwrap().clone();
    deck.assign(0, "a");
    deck.assign(1, "b");
    let (a, b) = (context(&deck, 0), context(&deck, 1));
    for title in ["H", "He", "Hey"] {
        deck.set_appearance(0, 0, Appearance { title: title.into(), ..Appearance::default() });
    }
    deck.set_appearance(1, 0, Appearance { title: "x".into(), ..Appearance::default() });
    deck.set_appearance(1, 0, Appearance::default()); // nothing is left of these two
    // What actions save is not undone, not even on the same key or on one that moves back.
    deck.settings_requested(&a, settings(1));
    deck.swap(0, 5);
    deck.settings_requested(&a, settings(2));
    deck.settings_requested(&b, settings(3));
    deck.undo();
    assert_eq!((context(&deck, 0), deck.instance(0).unwrap().settings.clone()), (a.clone(), settings(2)));
    deck.undo();
    let instance = deck.instance(0).unwrap();
    assert_eq!((instance.appearance[0].title.as_str(), &instance.settings), ("", &settings(2)));
    deck.redo();
    assert_eq!(deck.instance(0).unwrap().appearance[0].title, "Hey");

    // Settings that the user changed are told to the action.
    deck.set_settings(&b, settings(4));
    log(&mut deck);
    deck.undo();
    assert_eq!(told(&mut deck), "-b +b sb");
    assert_eq!(deck.instance(1).unwrap().settings, settings(3));
    deck.redo();
    assert!(!deck.can_redo());

    // Folders come back with their content, and the page where it happened is shown.
    let page = deck.page_id();
    deck.assign(3, model::FOLDER);
    let folder = deck.instance(3).unwrap().settings.string(model::FOLDER_PAGE);
    deck.open_folder(&folder);
    deck.assign(7, "a");
    deck.leave_folder();
    let before = deck.profiles().to_vec();
    deck.clear(3);
    assert_eq!(deck.current().pages.len(), 1);
    deck.undo();
    assert_eq!(deck.profiles(), before);
    let id = deck.create_profile("Other");
    deck.undo();
    assert_eq!((deck.page_id(), deck.instance(7).is_none()), (folder, true));
    deck.undo();
    assert_eq!((deck.page_id(), deck.current().pages.len()), (page, 1));
    deck.redo();
    deck.redo();
    assert_eq!(deck.profiles()[0], before[0]);

    // Names and options are settings, which this leaves alone. What was undone can still be redone.
    deck.undo();
    let options = ProfileOptions { carousel: false, last_page_key: true, ..ProfileOptions::default() };
    deck.rename_profile(&id, "New");
    deck.set_profile_options(&id, options);
    deck.set_profile_options(&deck.profiles()[0].id.clone(), options);
    deck.redo();
    deck.undo();
    deck.redo();
    assert_eq!((deck.profiles()[1].name.as_str(), deck.profiles()[1].options, deck.profiles()[0].options), ("New", options, options));
    assert!(deck.remove_profile(&id));
    deck.undo();
    assert_eq!((deck.current().pages[1].keys.len(), deck.current().options), (1, options));
    assert!(deck.can_undo() && deck.can_redo());
    while deck.can_undo() {
        deck.undo();
    }
    assert!(deck.current().pages[0].keys.is_empty());
    while deck.can_redo() {
        deck.redo();
    }
    assert_eq!(deck.current().pages.len(), 1); // the last change was to clear the folder
    deck.undo();
    assert_eq!(deck.current().pages, before[0].pages);
}

#[test]
fn upgrades_old_imports() {
    let dir = tempfile::tempdir().unwrap();
    let store = Store::new(&files::text(dir.path()));
    let mut profile = Profile::new("Old");
    let step = |uuid: &str, settings: Value| json!({"UUID": uuid, "Settings": settings, "State": 0, "OverrideState": 1});
    let mut key = Instance::new("com.elgato.streamdeck.multiactions.routine2", None);
    key.appearance[0].title = "Mine".into();
    key.settings = json!({"Actions": [
        {"Actions": [step("two", json!({"x": 1})), step("com.elgato.streamdeck.multiactions.delay", json!({"delay": 1500}))]},
        {"Actions": [step("com.elgato.streamdeck.profile.openchild", json!({})), step("unknown", json!({}))]},
    ]})
    .as_object()
    .unwrap()
    .clone();
    profile.pages[0].keys.insert(4, key);
    assert!(store.save("D", &profile));
    let mut deck = controller(dir.path());
    let key = deck.instance(4).unwrap().clone();
    assert_eq!((key.action.as_str(), key.appearance.len(), key.appearance[0].title.as_str()), (model::MULTI_SWITCH, 2, "Mine"));
    let steps: Vec<_> = key.steps.iter().map(|step| (step.lane, step.action.as_str(), step.state)).collect();
    assert_eq!(steps, [(0, "two", 1), (0, model::DELAY, 0), (1, "unknown", 0)]);
    assert_eq!(key.steps[1].settings, json!({"duration": 1500}).as_object().unwrap().clone());
    deck.save();
    assert_eq!(controller(dir.path()).instance(4), Some(&key));
}

#[test]
fn navigation() {
    let dir = tempfile::tempdir().unwrap();
    let mut deck = controller(dir.path());
    deck.assign(3, "a");
    let owner = deck.instance(3).unwrap().context.clone();
    let row = |deck: &Controller, row: i32| (0..8).map(|column| deck.view_key(row * 8 + column)).collect::<Vec<_>>();
    // With room for all, there is nothing to scroll.
    assert!(deck.open_view(&owner, 28));
    assert_eq!((row(&deck, 0), row(&deck, 3)), (vec![0, 1, 2, 3, 4, 5, 6, 7], vec![-1, 22, 23, 24, 25, 26, 27, 28]));
    assert!(deck.open_view(&owner, 30));
    assert_eq!([0, 8, 16, 24].map(|key| deck.view_key(key)), [0, -1, -4, -3]);
    deck.scroll_view_to(28);
    assert_eq!((row(&deck, 0), [16, 24].map(|key| deck.view_key(key))), (vec![0, 29, 30, -1, -1, -1, -1, -1], [-2, -5]));
    deck.open_view(&owner, 20); // what was there is gone
    assert_eq!((deck.view_start(), deck.view_key(1)), (0, 1));
    deck.open_view(&owner, 30);
    deck.set_navigation_right(true);
    assert_eq!((row(&deck, 0), row(&deck, 3)), (vec![1, 2, 3, 4, 5, 6, 7, 0], vec![22, 23, 24, 25, 26, 27, 28, -3]));
    deck.close_view();

    // Folders have their way out on the same side.
    deck.assign(0, model::FOLDER);
    let folder = deck.instance(0).unwrap().settings.text(model::FOLDER_PAGE).unwrap().to_owned();
    let action = |deck: &Controller, key: i32| deck.current().page(&folder).unwrap().keys.get(&key).map(|key| key.action.clone()).unwrap_or_default();
    assert_eq!(action(&deck, 7), model::BACK);
    deck.go_to_page(&folder);
    deck.assign(0, "b");
    deck.assign(5, "c");
    deck.set_navigation_right(false);
    assert_eq!((action(&deck, 0).as_str(), action(&deck, 7).as_str(), action(&deck, 5).as_str()), (model::BACK, "b", "c"));
    deck.undo();
    deck.undo(); // the one that was at the other corner back then
    assert_eq!((action(&deck, 0).as_str(), action(&deck, 7).as_str(), action(&deck, 5).as_str()), (model::BACK, "", ""));
    deck.redo();
    assert_eq!(action(&deck, 7), "b");
    // Wherever the user put it, it stays.
    deck.swap(0, 12);
    deck.set_navigation_right(true);
    assert_eq!((action(&deck, 12).as_str(), action(&deck, 7).as_str()), (model::BACK, "b"));
    // Profiles from elsewhere have it at the left.
    let mut profile = Profile::new("Other");
    let mut page = Page::new(&profile.pages[0].id);
    let id = page.id.clone();
    page.keys.insert(0, Instance::new(model::BACK, None));
    profile.pages.push(page);
    let imported = deck.import_profiles(vec![profile]).remove(0);
    let imported = deck.profiles.iter().find(|profile| profile.id == imported).unwrap();
    assert_eq!(imported.page(&id).unwrap().keys.keys().collect::<Vec<_>>(), [&7]);
}

#[test]
fn popouts() {
    let dir = tempfile::tempdir().unwrap();
    let mut deck = controller(dir.path());
    deck.assign(3, "a");
    let owner = deck.instance(3).unwrap().context.clone();
    // The keys of the deck with the options in their order, and those that are dark.
    let options = |deck: &Controller| (1..=8).map_while(|option| (0..32).find(|key| deck.view_key(*key) == 1000 + option)).collect::<Vec<_>>();
    assert!(!deck.set_view_popout(0, 8));
    deck.open_view(&owner, 40);
    assert!(deck.set_view_popout(0, 8));
    assert_eq!(options(&deck), [2, 3, 10, 11, 18, 19, 26, 27]);
    assert_eq!([0, 1, 4, 9, 24].map(|key| deck.view_dimmed(key)), [false, false, true, true, false]);
    assert_eq!([16, 24].map(|key| deck.view_key(key)), [-4, -5]); // no scrolling meanwhile
    deck.set_view_popout(6, 3); // at the other edge
    assert_eq!(options(&deck), [5, 6, 13]);
    deck.set_view_popout(3 + 14, 4); // in the middle
    assert_eq!(options(&deck), [21, 22, 29, 30]);
    deck.set_view_popout(27, 2); // at the bottom
    assert_eq!(options(&deck), [29, 30]);
    assert!(!deck.set_view_popout(28, 2)); // is not shown
    assert!(!deck.has_view_popout() && !deck.view_dimmed(4));

    // What else is pressed closes it, but keys that do nothing still do nothing.
    deck.set_view_popout(0, 2);
    let pressed = |deck: &mut Controller, key: i32| {
        deck.press(key);
        deck.release(key);
        deck.take_effects().iter().filter(|effect| effect.kind == EffectKind::ViewKeyDown).map(|effect| effect.value).collect::<Vec<_>>()
    };
    log(&mut deck);
    assert_eq!([0, 1, 2, 3, 4, 8, 24].map(|key| pressed(&mut deck, key)), [vec![-6], vec![-6], vec![1001], vec![1002], vec![-6], vec![], vec![]]);
    deck.set_navigation_right(true);
    deck.set_view_popout(3, 2); // as much room on both sides
    assert_eq!(options(&deck), [1, 2]);
}

#[test]
fn keys_act_when_released() {
    let dir = tempfile::tempdir().unwrap();
    let mut deck = controller(dir.path());
    deck.actions.push(Action { acts_on_press: true, ..action("held", 1) });
    for (key, uuid) in [(0, "a"), (1, "held"), (2, "two")] {
        deck.assign(key, uuid);
    }
    log(&mut deck);
    let mut does = |change: &dyn Fn(&mut Controller)| {
        change(&mut deck);
        told(&mut deck)
    };
    assert_eq!(does(&|deck| deck.press(0)), "");
    assert_eq!(does(&|deck| deck.release(0)), "va ^a");
    assert_eq!(does(&|deck| deck.release(0)), "");
    assert_eq!(does(&|deck| deck.press(1)), "vheld");
    assert_eq!(does(&|deck| deck.release(1)), "^held");
    assert_eq!(does(&|deck| deck.press(2)), "");
    assert!(does(&|deck| deck.release(2)).starts_with("vtwo ^two"));

    // Not if there is something else under the finger by then.
    does(&|deck| deck.press(0));
    assert!(!does(&|deck| deck.add_page()).contains("va"));
    assert_eq!(does(&|deck| deck.release(0)), "");
    does(&|deck| deck.turn_page(-1));
    // Or if an app has opened meanwhile.
    does(&|deck| deck.press(0));
    does(&|deck| {
        let owner = context(deck, 2);
        assert!(deck.open_view(&owner, 1));
    });
    assert_eq!(does(&|deck| deck.release(0)), "");
    does(&|deck| deck.close_view());
    does(&|deck| deck.press(0));
    assert!(!does(&|deck| {
        deck.set_screensaver(Screensaver { when_locked: true, ..Screensaver::default() });
        deck.set_locked(true);
        deck.release(0);
    })
    .contains("va"));
}

#[test]
fn deck_apps_need_room() {
    for (columns, rows, fits) in [(8, 4, true), (9, 4, true), (5, 3, true), (4, 2, false), (3, 2, false), (3, 1, false)] {
        let dir = tempfile::tempdir().unwrap();
        let mut deck = controller(dir.path());
        deck.deck.grid = Grid { columns, rows, dials: 0 };
        deck.actions.push(Action { opens_view: true, ..action("app", 1) });
        assert_eq!((deck.can_assign(1, "app"), deck.can_assign(1, "a")), (fits, true));
        deck.assign(1, model::MULTI);
        let parent = deck.instance(1).unwrap().context.clone();
        assert_eq!(deck.add_step(&parent, 0, "app").is_empty(), !fits);
    }
}

#[test]
fn views() {
    let dir = tempfile::tempdir().unwrap();
    let mut deck = controller(dir.path());
    let kinds =
        |deck: &mut Controller, wanted: EffectKind| deck.take_effects().into_iter().filter(|effect| effect.kind == wanted).map(|effect| effect.value).collect::<Vec<_>>();
    deck.assign(3, "a");
    deck.assign(4, "b");
    let owner = deck.instance(3).unwrap().context.clone();
    assert!(!deck.open_view("nobody", 5));
    deck.press(3);
    assert!(deck.open_view(&owner, 5));
    assert_eq!((deck.view_key(0), deck.view_key(5), deck.view_key(6)), (0, 5, -1));
    deck.release(3);
    log(&mut deck);

    // Presses go to the view, and what happens on the page is not drawn.
    deck.press(4);
    assert!(deck.view_pressed(4));
    assert_eq!(kinds(&mut deck, EffectKind::ViewKeyDown), [4]);
    deck.release(4);
    assert!(!deck.view_pressed(4));
    assert_eq!(told(&mut deck), "");
    deck.press(20);
    let below = deck.instance(4).unwrap().context.clone();
    assert_eq!(deck.image_requested(&below, 0).key, -1);
    deck.title_requested(&below, "x", 0);
    assert_eq!(deck.take_effects().len(), 0);

    // The app in front changes the profile below. The user leaves the view.
    let first = deck.profile_id();
    let game = deck.create_profile("Game");
    assert_eq!(deck.view_owner(), "");
    deck.add_app(&game, "game");
    deck.switch_profile(&first);
    assert!(deck.open_view(&owner, 1));
    deck.follow_app(&["game".into()]);
    assert_eq!((deck.profile_id(), deck.view_owner()), (game, owner.clone()));
    assert!(deck.open_view(&owner, 2)); // still goes on
    deck.take_effects();
    let page = deck.page_id();
    deck.go_to_page(&page);
    assert_eq!(deck.view_owner(), "");
    assert_eq!(kinds(&mut deck, EffectKind::Draw).len(), 34); // with two dials

    // It goes with its key and with its action.
    deck.switch_profile(&first);
    deck.open_view(&owner, 1);
    deck.clear(3);
    assert_eq!(kinds(&mut deck, EffectKind::ViewClosed).len(), 1);
    deck.undo();
    deck.open_view(&owner, 1);
    deck.remove_backend("b");
    assert_eq!(deck.view_owner(), "");

    // A step can open one, too.
    let steps = with_steps(&mut deck, 6, model::MULTI, &[(0, "a")]);
    assert!(deck.open_view(&steps[0], 1));
    deck.clear(6);
    assert_eq!(kinds(&mut deck, EffectKind::ViewClosed).len(), 1);
}

#[test]
fn dials() {
    const FIRST: i32 = model::FIRST_DIAL;
    let dir = tempfile::tempdir().unwrap();
    let mut deck = controller(dir.path());
    // What is made for keys does not fit on dials, and the other way round.
    assert!(!deck.assign(FIRST, "a") && !deck.assign(0, "dial") && !deck.assign(FIRST + 2, "dial"));
    assert!(deck.assign(FIRST, "dial") && deck.assign(0, "a"));
    let source = deck.instance(0).unwrap().clone();
    assert!(!deck.paste(FIRST + 1, source));
    deck.swap(0, FIRST);
    assert_eq!((deck.instance(0).unwrap().action.as_str(), deck.instance(FIRST).unwrap().action.as_str()), ("a", "dial"));
    deck.swap(FIRST, FIRST + 1);
    let event = deck.find(&context(&deck, FIRST + 1));
    assert!(event.is_dial && (event.column, event.row) == (1, 0));
    log(&mut deck);

    deck.turn(FIRST + 1, -2);
    deck.press(FIRST + 1);
    deck.turn(FIRST + 1, 1);
    deck.release(FIRST + 1);
    deck.touch(FIRST + 1, true, 5, 6);
    deck.turn(FIRST, 1); // nothing there
    deck.turn(FIRST + 1, 0);
    assert_eq!(told(&mut deck), "dial-2 vdial dialv+1 ^dial dial@5,6,1");

    // A dark or locked deck is not controlled by dials either; the first turn wakes it.
    deck.set_idle(true);
    log(&mut deck);
    deck.turn(FIRST + 1, 1);
    assert_eq!((told(&mut deck).as_str(), deck.is_asleep()), ("", false));
    deck.set_screensaver(Screensaver { when_locked: true, ..Screensaver::default() });
    deck.set_locked(true);
    log(&mut deck);
    deck.turn(FIRST + 1, 1);
    deck.touch(FIRST + 1, false, 1, 1);
    deck.swipe(1);
    deck.press(FIRST + 1);
    assert_eq!((told(&mut deck).as_str(), deck.is_asleep()), ("", true));
    deck.set_locked(false);

    // They go on working while a view covers the keys.
    let owner = context(&deck, 0);
    assert!(deck.open_view(&owner, 3));
    log(&mut deck);
    deck.turn(FIRST + 1, 3);
    deck.press(FIRST + 1);
    deck.release(FIRST + 1);
    assert_eq!(told(&mut deck), "dial+3 vdial ^dial");
    deck.close_view();

    let steps = with_steps(&mut deck, FIRST, model::DIAL, &[(0, "a"), (1, "b"), (2, "c"), (3, "a"), (4, "a")]);
    assert!(steps[4].is_empty());
    let mut does = |act: fn(&mut Controller)| {
        act(&mut deck);
        finish(&mut deck).0.replace(model::DIAL, "D")
    };
    assert_eq!(does(|deck| deck.turn(FIRST, -4)), "D-4 va ^a");
    assert_eq!(does(|deck| deck.turn(FIRST, 1)), "D+1 vb ^b");
    assert_eq!(does(|deck| deck.touch(FIRST, false, 0, 0)), "D@0,0,0 va ^a");
    assert_eq!(does(|deck| deck.press(FIRST)), "vD vc ^c");
    deck.release(FIRST);

    let page = deck.page_id();
    deck.add_page();
    deck.swipe(-1);
    assert_eq!(deck.page_id(), page);

    // They have a list of their own in the file, so that older versions still read the keys.
    deck.save();
    let json = deck.current().to_json();
    let saved = &json["pages"][0];
    assert_eq!((saved["dials"].as_object().unwrap().len(), saved["dials"]["1"]["action"].as_str()), (2, Some("dial")));
    assert!(saved["keys"].as_object().unwrap().keys().all(|key| key.parse::<i32>().unwrap() < 32));
    assert!(json["pages"][1].get("dials").is_none());
    assert_eq!(controller(dir.path()).instance(FIRST + 1), deck.instance(FIRST + 1));
}
