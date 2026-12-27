// SPDX-License-Identifier: GPL-3.0-or-later
//! Everything that C++ can see of this library.
//!
//! JSON travels as text. Lists of effects say what C++ has to do after a call, in this order.

#![allow(clippy::ptr_arg)] // C++ has vectors, not slices of them

use std::io;
use std::path::Path;

use crate::archive::{self, Problem};
use crate::controller::Controller;
use crate::device::Deck;
use crate::host::Host;
use crate::iconpack::{self, IconPack};
use crate::json;
use crate::manifest;
use crate::messages::{self, Desktop};
use crate::model::{Grid, Instance, Page, Profile};
use crate::server::{Happening, Inbox, Server};
use crate::store::Store;
use crate::{bundle, controller, deck, device, elgato, files, installer, process, server};

#[cxx::bridge(namespace = "core")]
pub mod ffi {
    // Actions and keys

    #[derive(Clone, Debug, PartialEq)]
    struct State {
        image: String,
        name: String,
        title: String,
        show_title: bool,
        title_alignment: String,
        title_color: String,
        font_family: String,
        font_size: i32,
        font_style: String,
        font_underline: bool,
    }

    #[derive(Clone, Debug, Default, PartialEq)]
    struct Action {
        /// Who provides it.
        backend: String,
        uuid: String,
        name: String,
        icon: String,
        tooltip: String,
        property_inspector: String,
        states: Vec<State>,
        supports_keys: bool,
        supports_dials: bool,
        /// What the strip shows above a dial: the name of a layout, or a file of the plugin.
        dial_layout: String,
        /// Shown on the strip as a symbol and as background.
        dial_icon: String,
        dial_background: String,
        /// What it does when the dial is turned or pressed, and the strip touched or held.
        dial_hints: Vec<String>,
        user_title_enabled: bool,
        automatic_states: bool,
        visible: bool,
        /// Whether it can be a step of a multi-action.
        in_multi_actions: bool,
        in_key_logic: bool,
        /// Whether it is a deck app, which needs a deck that is large enough.
        opens_view: bool,
        /// Whether it hears about a press at once, because it matters how long that takes. Others
        /// do what they do when the key is released.
        acts_on_press: bool,
    }

    #[derive(Debug)]
    enum Alignment {
        Top,
        Middle,
        Bottom,
    }

    #[derive(Clone, Debug, PartialEq)]
    struct Style {
        visible: bool,
        alignment: Alignment,
        /// 0xAARRGGBB
        color: u32,
        family: String,
        size: i32,
        bold: bool,
        italic: bool,
        underline: bool,
    }

    /// What the user chose for one state of a key.
    #[derive(Clone, Debug, Default, PartialEq)]
    struct Appearance {
        title: String,
        image: String,
        style: Style,
    }

    /// A step of an action.
    #[derive(Clone, Debug, Default)]
    struct StepData {
        lane: i32,
        context: String,
        action: String,
        settings: String,
        resources: String,
        state: i32,
        appearance: Vec<Appearance>,
    }

    #[derive(Clone, Debug, Default)]
    struct KeyData {
        key: i32,
        context: String,
        action: String,
        settings: String,
        resources: String,
        state: i32,
        appearance: Vec<Appearance>,
        steps: Vec<StepData>,
    }

    #[derive(Clone, Debug, Default)]
    struct PageData {
        id: String,
        parent: String,
        keys: Vec<KeyData>,
    }

    /// How a profile behaves while the deck shows it.
    #[derive(Clone, Copy, Debug, PartialEq)]
    struct ProfileOptions {
        /// Turning pages goes on at the other end.
        carousel: bool,
        /// Comes back with the page that was shown last instead of the first one.
        resume: bool,
        /// New pages come with keys to turn the page.
        page_keys: bool,
        /// The last page has a key for the next page, too, which leads to the first in a carousel.
        last_page_key: bool,
        /// Percent, or below 0 for the brightness of the deck.
        brightness: i32,
    }

    #[derive(Clone, Debug, Default)]
    struct ProfileData {
        id: String,
        name: String,
        pages: Vec<PageData>,
        apps: Vec<String>,
        options: ProfileOptions,
        /// File with a picture behind all keys, or empty.
        background: String,
    }

    /// A key as its action gets to see it. Not valid if there is no such key.
    #[derive(Clone, Debug, Default)]
    struct Event {
        valid: bool,
        context: String,
        action: String,
        device: String,
        /// It is on a dial, which is number `column`.
        is_dial: bool,
        column: i32,
        row: i32,
        state: i32,
        settings: String,
        resources: String,
        title: String,
        style: Style,
        /// It is a step of a multi-action. The state is the one that the user wants then.
        in_multi: bool,
    }

    #[derive(Clone, Debug, Default)]
    struct Device {
        id: String,
        name: String,
        columns: i32,
        rows: i32,
        dials: i32,
        /// The number that Elgato gave to this type, and its name in profiles.
        kind: i32,
        part: String,
    }

    // Decks

    #[derive(Clone, Debug, Default, PartialEq)]
    struct Screensaver {
        /// How long nobody has to use the deck and the computer. 0 turns this off.
        minutes: i32,
        when_locked: bool,
        /// The keys go dark without one.
        picture: String,
    }

    /// What a model of the Stream Deck is like. Sizes are 0 for what it does not have.
    #[derive(Clone, Debug, Default)]
    struct DeckModel {
        id: String,
        name: String,
        /// The number that plugins know the type by.
        kind: i32,
        /// Elgato's name of it in profiles.
        part: String,
        columns: i32,
        rows: i32,
        dials: i32,
        key_pixels: i32,
        /// The one screen behind all keys, or their pictures side by side.
        screen_width: i32,
        screen_height: i32,
        info_width: i32,
        info_height: i32,
    }

    enum DeckEventKind {
        None,
        /// A key or dial was pressed or let go.
        Key,
        /// Dial `key` was turned by `value` ticks.
        Turned,
        /// The strip was touched at `x` and `y` of the part of dial `key`, and held if `pressed`.
        Touched,
        /// Somebody wants to turn the page by `value`.
        Swiped,
        /// Unplugged. Nothing follows.
        Gone,
    }

    struct DeckEvent {
        kind: DeckEventKind,
        key: i32,
        pressed: bool,
        value: i32,
        x: i32,
        y: i32,
    }

    #[derive(Debug)]
    enum EffectKind {
        None,
        /// Draw key `value` on the deck and in the editor.
        Draw,
        /// The same, if the key with `context` is still shown.
        DrawIfShown,
        /// Something else about key `value` changed.
        KeyChanged,
        /// Tell the action of `context` that it is visible, unless `take_appearance` says no.
        Appear,
        // Tell the action in `event` about it.
        Disappear,
        KeyDown,
        KeyUp,
        /// The dial was turned by `value` ticks. `x` is 1 if it was pressed at the same time.
        DialTurned,
        /// The strip was touched at `x` and `y`, and held if `value` is 1.
        DialTouched,
        TitleEdited,
        SettingsEdited,
        /// Let the action in `event` ask for state `value`.
        ChangeState,
        /// Drop the pictures sent for `context`.
        ForgetImages,
        /// Call `end_feedback` for `context` after a moment.
        EndFeedbackLater,
        /// Call `proceed` with `context` after `value` milliseconds.
        ProceedLater,
        /// Cover the keys with the picture in `context`, or with black.
        ShowScreensaver,
        /// Remove that picture. Every key is drawn after this.
        HideScreensaver,
        SleepChanged,
        /// Leave the picture in `context` on the deck at the end, or its logo.
        SetExitPicture,
        /// The screensaver or the exit picture changed.
        OptionsChanged,
        /// Set the brightness of the deck to `value`.
        DeckBrightness,
        /// Call `save` soon.
        Save,
        PageChanged,
        StructureChanged,
        BrightnessChanged,
        /// There is something else to undo or redo.
        HistoryChanged,
        /// Tell the action in `event`, which has a view, that key `value` of it was pressed.
        ViewKeyDown,
        /// Tell the action in `event` that the pressed key of its view was let go.
        ViewKeyUp,
        /// Tell the action in `event` that its view is gone.
        ViewClosed,
        /// A view opened or closed.
        ViewChanged,
    }

    #[derive(Debug, Default)]
    struct Effect {
        kind: EffectKind,
        value: i32,
        context: String,
        event: Event,
        x: i32,
        y: i32,
    }

    #[derive(Debug)]
    enum Overlay {
        None,
        Ok,
        Alert,
    }

    /// What there is to see on a key.
    #[derive(Debug, Default)]
    struct Look {
        occupied: bool,
        installed: bool,
        context: String,
        action: String,
        state: i32,
        title: String,
        style: Style,
        /// Chosen by the user.
        image: String,
        /// Of the action, for when there is no other.
        default_image: String,
        overlay: Overlay,
        pressed: bool,
    }

    /// Where a picture from an action belongs.
    struct ImageTarget {
        states: Vec<i32>,
        /// -1 if the key is not shown.
        key: i32,
    }

    // Plugins

    #[derive(Debug)]
    enum PluginKind {
        Node,
        Html,
        Native,
    }

    #[derive(Debug)]
    enum ManifestError {
        None,
        Missing,
        Encrypted,
        Invalid,
        WindowsOnly,
    }

    /// A profile that comes with a plugin.
    #[derive(Clone, Debug)]
    struct BundledProfile {
        name: String,
        /// The type of deck it is meant for.
        device: i32,
        /// Relative to the plugin.
        file: String,
    }

    #[derive(Clone, Debug, Default)]
    struct Manifest {
        uuid: String,
        name: String,
        version: String,
        author: String,
        description: String,
        icon: String,
        category: String,
        category_icon: String,
        kind: PluginKind,
        /// Relative to the plugin and inside it.
        code_path: String,
        node_version: String,
        actions: Vec<Action>,
        profiles: Vec<BundledProfile>,
        /// Programs it wants to know about when they start and quit.
        apps: Vec<String>,
    }

    struct ManifestResult {
        manifest: Manifest,
        error: ManifestError,
        detail: String,
    }

    #[derive(Debug)]
    enum PackageError {
        None,
        Unreadable,
        Encrypted,
        WindowsOnly,
        Unsafe,
        WrongSuffix,
    }

    #[derive(Debug, Default)]
    struct Package {
        file: String,
        folder: String,
        manifest: Manifest,
        error: PackageError,
        detail: String,
        foreign_parts: bool,
    }

    #[derive(Debug)]
    enum PluginStatus {
        Stopped,
        Starting,
        Running,
        Waiting,
        Failed,
    }

    enum StartProblem {
        None,
        NoNode,
        KeepsCrashing,
        Other,
    }

    struct HostPaths {
        plugins: String,
        settings: String,
        logs: String,
        web_host: String,
    }

    /// Empty if there is none.
    #[derive(Default)]
    struct SettingsPage {
        file: String,
        script: String,
        plugin: String,
    }

    enum HostEffectKind {
        None,
        StatusChanged,
        /// The plugin wants to hear about all its visible keys.
        KeysWanted,
        // Requests for the key with `context`. `value` is the state, or -1 for all states.
        Title,
        Image,
        State,
        /// `value` is 1 for OK and 0 for a warning.
        Feedback,
        /// What a dial does, with a line for each way to use it.
        DialHints,
        /// The strip above a dial is laid out as `text` says.
        StripLayout,
        // With JSON in `text`.
        StripValues,
        Settings,
        Resources,
        /// Show profile `text` on the deck with the ID in `context`, and there page `value`.
        SwitchProfile,
        /// Not checked yet.
        OpenUrl,
        /// Show page `text` of the deck app with this context, filled with `app_keys`. `value` is 1
        /// if the user went back to it.
        ShowApp,
        CloseApp,
    }

    /// A key of a deck app.
    #[derive(Clone, Debug, Default, PartialEq)]
    struct AppKey {
        id: String,
        image: String,
        title: String,
        name: String,
        /// The plugin wants to know how long it is held.
        hold: bool,
        /// Something else happens if it is held for a while.
        long_press: bool,
    }

    /// Options beside a key of a deck app.
    struct AppPopout {
        /// Counts from 0; -1 if none is open.
        anchor: i32,
        options: Vec<AppKey>,
    }

    #[derive(Default)]
    struct HostEffect {
        kind: HostEffectKind,
        plugin: String,
        context: String,
        text: String,
        value: i32,
    }

    /// A plugin as profiles for Elgato's app mention it.
    #[derive(Clone, Debug)]
    struct IconPackInfo {
        id: String,
        name: String,
        author: String,
        version: String,
        icons: i32,
    }

    struct IconPackResult {
        /// Empty if it did not work.
        id: String,
        encrypted: bool,
        detail: String,
    }

    struct PluginInfo {
        uuid: String,
        name: String,
        version: String,
    }

    struct Picture {
        reference: String,
        file: String,
    }

    enum ServerEventKind {
        None,
        Registered,
        Received,
        Closed,
    }

    struct ServerEvent {
        /// Whether there was anything at all.
        taken: bool,
        kind: ServerEventKind,
        id: String,
        message: String,
    }

    // Profiles made by Elgato's app

    struct Count {
        name: String,
        keys: i32,
    }

    #[derive(Default)]
    struct ImportData {
        ok: bool,
        /// If not ok: whether the file is unsafe and not just damaged.
        is_unsafe: bool,
        /// If not ok: whether it was made by a newer version of this app.
        is_newer: bool,
        profiles: Vec<ProfileData>,
        keys: i32,
        outside: i32,
        foreign_paths: i32,
        unsupported: Vec<Count>,
        plugins: Vec<Count>,
        detail: String,
    }

    struct DeletedProfile {
        id: String,
        name: String,
        /// Seconds since 1970
        time: i64,
    }

    struct Translation {
        /// Empty if there is no counterpart.
        action: String,
        settings: String,
    }

    extern "Rust" {
        // Profiles
        fn create_id() -> String;
        /// Red, green, blue and opacity (premultiplied) of a picture made to fit, or nothing if it is broken.
        fn render_svg(svg: &[u8], width: u32, height: u32) -> Vec<u8>;

        type Store;
        fn new_store(root: &str) -> Box<Store>;
        fn store_load_all(store: &Store, device: &str) -> Vec<ProfileData>;
        fn import_image(self: &Store, data: &[u8], suffix: &str) -> String;

        // Icon packs
        type IconPack;
        fn open_icon_pack(file: &str) -> Result<Box<IconPack>>;
        #[cxx_name = "info"]
        fn icon_pack_info(self: &IconPack) -> IconPackInfo;
        fn icon_name(self: &IconPack, icon: usize) -> String;
        /// Numbers of the icons that have all words of the text.
        fn search(self: &IconPack, text: &str) -> Vec<usize>;
        fn data(self: &mut IconPack, icon: usize) -> Vec<u8>;
        fn install_icon_pack(file: &str, folder: &str) -> IconPackResult;
        fn remove_icon_pack(folder: &str, id: &str) -> bool;

        fn import_profiles(file: &str, columns: i32, rows: i32, dials: i32, actions: &Vec<Action>, store_root: &str) -> ImportData;
        fn translate_action(uuid: &str, settings: &str) -> Translation;
        #[cxx_name = "elgato_folder_name"]
        fn folder_name(page: &str) -> String;

        // The state of one deck
        type Controller;
        fn new_controller(device: &Device, store_root: &str, profiles: &Vec<ProfileData>, actions: Vec<Action>, default_name: &str) -> Box<Controller>;
        fn take_effects(self: &mut Controller) -> Vec<Effect>;
        fn revision(self: &Controller) -> u64;
        fn controller_profiles(controller: &Controller) -> Vec<ProfileData>;
        fn profile_id(self: &Controller) -> String;
        fn page_id(self: &Controller) -> String;
        fn brightness(self: &Controller) -> i32;
        fn find(self: &Controller, context: &str) -> Event;
        fn visible(self: &Controller) -> Vec<Event>;
        fn look(self: &Controller, key: i32) -> Look;
        fn open_view(self: &mut Controller, context: &str, count: i32) -> bool;
        fn view_start(self: &Controller) -> i32;
        fn scroll_view_to(self: &mut Controller, start: i32);
        fn navigation_right(self: &Controller) -> bool;
        fn set_navigation_right(self: &mut Controller, right: bool);
        fn close_view(self: &mut Controller);
        fn view_owner(self: &Controller) -> String;
        fn view_key(self: &Controller, key: i32) -> i32;
        fn view_pressed(self: &Controller, key: i32) -> bool;
        fn set_view_popout(self: &mut Controller, anchor: i32, count: i32) -> bool;
        fn has_view_popout(self: &Controller) -> bool;
        fn view_dimmed(self: &Controller, key: i32) -> bool;
        fn is_shown(self: &Controller, context: &str) -> bool;
        fn folder_size(self: &Controller, key: i32) -> i32;
        fn create_profile(self: &mut Controller, name: &str) -> String;
        fn controller_add_profile(controller: &mut Controller, profile: &ProfileData) -> bool;
        fn rename_profile(self: &mut Controller, id: &str, name: &str);
        fn set_profile_options(self: &mut Controller, id: &str, options: ProfileOptions);
        fn set_background(self: &mut Controller, id: &str, picture: &str);
        fn remove_profile(self: &mut Controller, id: &str) -> bool;
        fn switch_profile(self: &mut Controller, id: &str) -> bool;
        fn controller_import(controller: &mut Controller, profiles: &Vec<ProfileData>) -> Vec<String>;
        fn duplicate_profile(self: &mut Controller, id: &str, name: &str) -> String;
        fn move_profile(self: &mut Controller, id: &str, position: i32);
        fn deleted_profiles(self: &Controller) -> Vec<DeletedProfile>;
        fn restore_profile(self: &mut Controller, id: &str) -> String;
        fn forget_deleted(self: &mut Controller, id: &str);
        fn controller_export(controller: &Controller, ids: &Vec<String>, file: &str) -> Result<()>;
        /// The actions that Elgato's app does not have, with the number of keys.
        fn controller_export_to_elgato(controller: &Controller, id: &str, file: &str, plugins: &Vec<PluginInfo>, pictures: &Vec<Picture>) -> Result<Vec<Count>>;
        fn add_app(self: &mut Controller, id: &str, app: &str);
        fn remove_app(self: &mut Controller, id: &str, app: &str);
        fn follow_app(self: &mut Controller, ids: &Vec<String>);
        fn go_to_page(self: &mut Controller, id: &str);
        fn add_page(self: &mut Controller);
        fn remove_page(self: &mut Controller, id: &str);
        fn open_folder(self: &mut Controller, page: &str);
        fn leave_folder(self: &mut Controller);
        fn turn_page(self: &mut Controller, offset: i32);
        fn close(self: &mut Controller);
        fn default_profile(self: &Controller) -> String;
        fn set_default_profile(self: &mut Controller, id: &str);
        fn add_step(self: &mut Controller, parent: &str, lane: i32, action: &str) -> String;
        fn move_step(self: &mut Controller, context: &str, lane: i32, position: i32);
        fn remove_step(self: &mut Controller, context: &str);
        fn set_step_state(self: &mut Controller, context: &str, state: i32);
        fn proceed(self: &mut Controller, id: &str);
        fn can_undo(self: &Controller) -> bool;
        fn can_redo(self: &Controller) -> bool;
        fn undo(self: &mut Controller);
        fn redo(self: &mut Controller);
        fn assign(self: &mut Controller, key: i32, action: &str) -> bool;
        fn controller_paste(controller: &mut Controller, key: i32, source: &KeyData) -> bool;
        #[cxx_name = "move_key"]
        fn swap(self: &mut Controller, from: i32, to: i32);
        fn clear(self: &mut Controller, key: i32);
        fn set_appearance(self: &mut Controller, key: i32, state: i32, appearance: Appearance);
        fn controller_set_settings(controller: &mut Controller, context: &str, settings: &str);
        fn take_appearance(self: &mut Controller, context: &str) -> Event;
        fn press(self: &mut Controller, key: i32);
        fn release(self: &mut Controller, key: i32);
        fn turn(self: &mut Controller, dial: i32, ticks: i32);
        fn touch(self: &mut Controller, dial: i32, hold: bool, x: i32, y: i32);
        fn swipe(self: &mut Controller, offset: i32);
        fn can_assign(self: &Controller, slot: i32, action: &str) -> bool;
        fn fits_deck_apps(self: &Controller) -> bool;
        fn set_brightness(self: &mut Controller, percent: i32);
        fn refresh(self: &mut Controller);
        fn screensaver(self: &Controller) -> Screensaver;
        fn set_screensaver(self: &mut Controller, screensaver: Screensaver);
        fn exit_picture(self: &Controller) -> String;
        fn set_exit_picture(self: &mut Controller, picture: &str);
        fn is_asleep(self: &Controller) -> bool;
        fn set_idle(self: &mut Controller, idle: bool);
        fn set_locked(self: &mut Controller, locked: bool);
        fn save(self: &mut Controller);
        fn set_actions(self: &mut Controller, actions: Vec<Action>);
        fn remove_backend(self: &mut Controller, backend: &str);
        fn title_requested(self: &mut Controller, context: &str, title: &str, state: i32);
        fn image_requested(self: &mut Controller, context: &str, state: i32) -> ImageTarget;
        fn state_requested(self: &mut Controller, context: &str, state: i32);
        fn controller_settings_requested(controller: &mut Controller, context: &str, settings: &str);
        fn controller_resources_requested(controller: &mut Controller, context: &str, resources: &str);
        fn feedback_requested(self: &mut Controller, context: &str, ok: bool);
        fn end_feedback(self: &mut Controller, context: &str);

        // The device
        fn find_nodes() -> Vec<String>;
        fn user_of(node: &str) -> String;

        type Deck;
        fn open(node: &str) -> Result<Box<Deck>>;
        fn serial(self: &Deck) -> String;
        fn firmware(self: &Deck) -> String;
        fn descriptor(self: &Deck) -> i64;
        fn next_event(self: &mut Deck) -> DeckEvent;
        fn deck_model(deck: &Deck) -> DeckModel;
        /// A model by its short name, or one without a name if there is none.
        fn model_of(id: &str) -> DeckModel;
        fn model_ids() -> Vec<String>;
        /// Also for dials and the info bar, by their number.
        fn set_key_image(self: &Deck, key: i32, rgb: &[u8]);
        fn set_screen_image(self: &Deck, rgb: &[u8]);
        fn set_exit_image(self: &mut Deck, rgb: &[u8]);
        fn set_brightness(self: &Deck, percent: i32);

        // Plugins
        fn parse_manifest(text: &[u8], fallback_uuid: &str) -> ManifestResult;
        fn load_manifest(folder: &str) -> ManifestResult;
        fn translate_manifest(manifest: &mut Manifest, text: &[u8]);
        #[cxx_name = "inspect_package"]
        fn inspect(file: &str) -> Package;
        fn install_package(file: &str, uuid: &str, plugins: &str) -> Result<String>;
        fn node_version() -> String;

        fn language(wanted: &Vec<String>) -> String;
        fn key_message(name: &str, event: &Event, multi_state: bool) -> String;
        fn title_message(event: &Event, multi_state: bool) -> String;
        /// The plugin and the rest of the address, or nothing.
        fn parse_deep_link(url: &str) -> Vec<String>;

        type Host;
        fn new_host(paths: HostPaths) -> Result<Box<Host>>;
        fn take_effects(self: &mut Host) -> Vec<HostEffect>;
        fn descriptor(self: &Host) -> i64;
        fn host_set_desktop(host: &mut Host, language: &str, accent: &str);
        fn set_restart_delays(self: &mut Host, milliseconds: Vec<u64>);
        fn folders(self: &Host) -> Vec<String>;
        fn add(self: &mut Host, folder: &str) -> String;
        fn manifest(self: &Host, uuid: &str) -> Manifest;
        fn log_path(self: &Host, uuid: &str) -> String;
        fn note(self: &mut Host, uuid: &str, text: &str);
        fn status(self: &Host, uuid: &str) -> PluginStatus;
        fn problem(self: &Host, uuid: &str) -> StartProblem;
        fn problem_detail(self: &Host, uuid: &str) -> String;
        fn close_pages(self: &mut Host, uuid: &str);
        fn unload(self: &mut Host, uuid: &str);
        fn uninstall(self: &mut Host, uuid: &str);
        fn launch(self: &mut Host, uuid: &str);
        fn restart(self: &mut Host, uuid: &str);
        fn request_stop(self: &mut Host, uuid: &str);
        fn device_connected(self: &mut Host, device: Device);
        fn device_disconnected(self: &mut Host, id: &str);
        fn woke_up(self: &Host);
        fn key_event(self: &Host, uuid: &str, name: &str, event: &Event);
        fn title_event(self: &Host, uuid: &str, event: &Event);
        fn dial_turned(self: &Host, uuid: &str, event: &Event, ticks: i32, pressed: bool);
        fn dial_touched(self: &Host, uuid: &str, event: &Event, hold: bool, x: i32, y: i32);
        /// The layout in a file of the plugin as JSON, or nothing.
        fn layout(self: &Host, uuid: &str, file: &str) -> String;
        fn open_deep_link(self: &Host, url: &str) -> bool;
        /// Tells the plugin that the user opened the deck app on this key, with room for so many
        /// keys. Returns false if the plugin is not running.
        fn open_app(self: &mut Host, uuid: &str, event: &Event, columns: i32, rows: i32, right: bool) -> bool;
        fn app_keys(self: &Host, context: &str) -> Vec<AppKey>;
        fn app_key_down(self: &mut Host, context: &str, key: &str, held: bool);
        fn app_key_up(self: &mut Host, context: &str);
        fn app_key_long_pressed(self: &mut Host, context: &str, key: &str);
        fn app_popout(self: &Host, context: &str) -> AppPopout;
        /// The popout is not shown any more, or could not be.
        fn app_popout_closed(self: &mut Host, context: &str);
        /// Returns false if the app has nothing to go back to.
        fn app_back(self: &mut Host, context: &str) -> bool;
        fn app_closed(self: &mut Host, context: &str);
        fn open_page(self: &mut Host, event: &Event) -> SettingsPage;
        fn close_page(self: &mut Host, event: &Event);
        fn next(self: &mut Host) -> bool;
        fn context(self: &Host) -> String;
        fn handle(self: &mut Host, event: &Event);

        /// The server without a host, for its test.
        type Endpoint;
        fn new_endpoint() -> Result<Box<Endpoint>>;
        fn descriptor(self: &Endpoint) -> i64;
        fn port(self: &Endpoint) -> u16;
        fn expect(self: &mut Endpoint, id: &str, register_event: &str);
        fn forget(self: &mut Endpoint, id: &str);
        fn is_registered(self: &Endpoint, id: &str) -> bool;
        fn send(self: &Endpoint, id: &str, message: &str);
        fn next(self: &mut Endpoint) -> ServerEvent;
    }
}

macro_rules! first_by_default {
    ($($name:ident :: $first:ident),*) => {
        $(impl Default for ffi::$name {
            fn default() -> Self {
                Self::$first
            }
        })*
    };
}
first_by_default!(EffectKind::None, Overlay::None, HostEffectKind::None, PluginKind::Node, PackageError::Unreadable);

// Conversions

fn step_data(step: &Instance) -> ffi::StepData {
    ffi::StepData {
        lane: step.lane,
        context: step.context.clone(),
        action: step.action.clone(),
        settings: json::write(&step.settings),
        resources: json::write(&step.resources),
        state: step.state,
        appearance: step.appearance.clone(),
    }
}

fn step(data: &ffi::StepData) -> Instance {
    Instance {
        context: data.context.clone(),
        action: data.action.clone(),
        settings: json::parse_object(data.settings.as_bytes()),
        resources: json::parse_object(data.resources.as_bytes()),
        state: data.state,
        appearance: data.appearance.clone(),
        steps: Vec::new(),
        lane: data.lane,
    }
}

fn key_data(key: i32, instance: &Instance) -> ffi::KeyData {
    ffi::KeyData {
        key,
        context: instance.context.clone(),
        action: instance.action.clone(),
        settings: json::write(&instance.settings),
        resources: json::write(&instance.resources),
        state: instance.state,
        appearance: instance.appearance.clone(),
        steps: instance.steps.iter().map(step_data).collect(),
    }
}

fn instance(data: &ffi::KeyData) -> Instance {
    Instance {
        context: data.context.clone(),
        action: data.action.clone(),
        settings: json::parse_object(data.settings.as_bytes()),
        resources: json::parse_object(data.resources.as_bytes()),
        state: data.state,
        appearance: data.appearance.clone(),
        steps: data.steps.iter().map(step).collect(),
        lane: 0,
    }
}

fn page_data(page: &Page) -> ffi::PageData {
    ffi::PageData { id: page.id.clone(), parent: page.parent.clone(), keys: page.keys.iter().map(|(key, instance)| key_data(*key, instance)).collect() }
}

fn profile_data(profile: &Profile) -> ffi::ProfileData {
    ffi::ProfileData {
        id: profile.id.clone(),
        name: profile.name.clone(),
        pages: profile.pages.iter().map(page_data).collect(),
        apps: profile.apps.clone(),
        options: profile.options,
        background: profile.background.clone(),
    }
}

fn profile(data: &ffi::ProfileData) -> Profile {
    let pages =
        data.pages.iter().map(|page| Page { id: page.id.clone(), parent: page.parent.clone(), keys: page.keys.iter().map(|key| (key.key, instance(key))).collect() });
    Profile { id: data.id.clone(), name: data.name.clone(), pages: pages.collect(), apps: data.apps.clone(), options: data.options, background: data.background.clone() }
}

// Profiles

/// Linux has librsvg for this.
fn render_svg(svg: &[u8], width: u32, height: u32) -> Vec<u8> {
    #[cfg(feature = "svg")]
    return crate::svg::render(svg, width, height).unwrap_or_default();
    #[cfg(not(feature = "svg"))]
    {
        let _ = (svg, width, height);
        Vec::new()
    }
}

fn create_id() -> String {
    crate::model::create_id()
}

fn open_icon_pack(file: &str) -> Result<Box<IconPack>, String> {
    IconPack::open(Path::new(file)).map(Box::new).map_err(archive::Problem::detail)
}

impl IconPack {
    fn icon_pack_info(&self) -> ffi::IconPackInfo {
        ffi::IconPackInfo { id: self.id.clone(), name: self.name.clone(), author: self.author.clone(), version: self.version.clone(), icons: self.icons.len() as i32 }
    }

    fn icon_name(&self, icon: usize) -> String {
        self.icons.get(icon).map(|icon| icon.name.clone()).unwrap_or_default()
    }
}

fn install_icon_pack(file: &str, folder: &str) -> ffi::IconPackResult {
    match iconpack::install(Path::new(file), Path::new(folder)) {
        Ok(id) => ffi::IconPackResult { id, encrypted: false, detail: String::new() },
        Err(problem) => ffi::IconPackResult { id: String::new(), encrypted: matches!(problem, archive::Problem::Stopped(_)), detail: problem.detail() },
    }
}

fn remove_icon_pack(folder: &str, id: &str) -> bool {
    iconpack::remove(Path::new(folder), id)
}

fn new_store(root: &str) -> Box<Store> {
    Box::new(Store::new(root))
}

fn store_load_all(store: &Store, device: &str) -> Vec<ffi::ProfileData> {
    store.load_all(device).iter().map(profile_data).collect()
}

fn import_profiles(file: &str, columns: i32, rows: i32, dials: i32, actions: &Vec<ffi::Action>, store_root: &str) -> ffi::ImportData {
    let counts = |list: std::collections::BTreeMap<String, i32>| list.into_iter().map(|(name, keys)| ffi::Count { name, keys }).collect();
    let read = if files::has_suffix(file, &[bundle::SUFFIX]) { bundle::read } else { elgato::read };
    match read(file, Grid { columns, rows, dials }, actions, &Store::new(store_root)) {
        Ok(import) => ffi::ImportData {
            ok: true,
            is_unsafe: false,
            is_newer: false,
            profiles: import.profiles.iter().map(profile_data).collect(),
            keys: import.keys,
            outside: import.outside,
            foreign_paths: import.foreign_paths,
            unsupported: counts(import.unsupported),
            plugins: counts(import.plugins),
            detail: import.detail,
        },
        Err(problem) => ffi::ImportData {
            is_unsafe: matches!(problem, Problem::Unsafe(_)),
            is_newer: matches!(problem, Problem::Stopped(_)),
            detail: problem.detail(),
            ..ffi::ImportData::default()
        },
    }
}

fn translate_action(uuid: &str, settings: &str) -> ffi::Translation {
    let (action, settings) = elgato::translate(uuid, &json::parse_object(settings.as_bytes())).unwrap_or_default();
    ffi::Translation { action: action.to_owned(), settings: json::write(&settings) }
}

fn folder_name(page: &str) -> String {
    elgato::folder_name(page)
}

// The state of one deck

fn new_controller(device: &ffi::Device, store_root: &str, profiles: &Vec<ffi::ProfileData>, actions: Vec<ffi::Action>, default_name: &str) -> Box<Controller> {
    let deck = controller::Deck { id: device.id.clone(), part: device.part.clone(), grid: Grid { columns: device.columns, rows: device.rows, dials: device.dials } };
    Box::new(Controller::new(deck, Store::new(store_root), profiles.iter().map(profile).collect(), actions, default_name))
}

fn controller_profiles(controller: &Controller) -> Vec<ffi::ProfileData> {
    controller.profiles().iter().map(profile_data).collect()
}

fn controller_add_profile(controller: &mut Controller, data: &ffi::ProfileData) -> bool {
    controller.add_profile(profile(data))
}

fn controller_import(controller: &mut Controller, profiles: &Vec<ffi::ProfileData>) -> Vec<String> {
    controller.import_profiles(profiles.iter().map(profile).collect())
}

fn controller_export(controller: &Controller, ids: &Vec<String>, file: &str) -> io::Result<()> {
    controller.export_profiles(ids, file)
}

fn controller_export_to_elgato(
    controller: &Controller,
    id: &str,
    file: &str,
    plugins: &Vec<ffi::PluginInfo>,
    pictures: &Vec<ffi::Picture>,
) -> io::Result<Vec<ffi::Count>> {
    let pictures = pictures.iter().map(|picture| (picture.reference.clone(), picture.file.clone())).collect();
    let lost = controller.export_to_elgato(id, file, plugins, &pictures)?;
    Ok(lost.into_iter().map(|(name, keys)| ffi::Count { name, keys }).collect())
}

fn controller_paste(controller: &mut Controller, key: i32, source: &ffi::KeyData) -> bool {
    controller.paste(key, instance(source))
}

fn controller_set_settings(controller: &mut Controller, context: &str, settings: &str) {
    controller.set_settings(context, json::parse_object(settings.as_bytes()));
}

fn controller_settings_requested(controller: &mut Controller, context: &str, settings: &str) {
    controller.settings_requested(context, json::parse_object(settings.as_bytes()));
}

fn controller_resources_requested(controller: &mut Controller, context: &str, resources: &str) {
    controller.resources_requested(context, json::parse_object(resources.as_bytes()));
}

// The device

fn describe_model(model: &deck::Model) -> ffi::DeckModel {
    let ((screen_width, screen_height), (info_width, info_height)) = (model.screen, model.info_bar);
    ffi::DeckModel {
        id: model.id.to_owned(),
        name: model.name.to_owned(),
        kind: model.kind,
        part: model.part.to_owned(),
        columns: model.columns,
        rows: model.rows,
        dials: model.dials,
        key_pixels: model.key_pixels as i32,
        screen_width: screen_width as i32,
        screen_height: screen_height as i32,
        info_width: info_width as i32,
        info_height: info_height as i32,
    }
}

fn deck_model(deck: &Deck) -> ffi::DeckModel {
    describe_model(deck.model())
}

fn model_of(id: &str) -> ffi::DeckModel {
    deck::by_id(id).map(describe_model).unwrap_or_default()
}

fn model_ids() -> Vec<String> {
    deck::models().iter().map(|model| model.id.to_owned()).collect()
}

fn find_nodes() -> Vec<String> {
    device::find_nodes()
}

fn user_of(node: &str) -> String {
    device::user_of(node)
}

fn open(node: &str) -> Result<Box<Deck>, String> {
    device::open(node)
}

// Plugins

fn manifest_result(result: Result<ffi::Manifest, manifest::Problem>) -> ffi::ManifestResult {
    match result {
        Ok(manifest) => ffi::ManifestResult { manifest, error: ffi::ManifestError::None, detail: String::new() },
        Err(problem) => ffi::ManifestResult { manifest: problem.manifest, error: problem.error, detail: problem.detail },
    }
}

fn parse_manifest(text: &[u8], fallback_uuid: &str) -> ffi::ManifestResult {
    manifest_result(manifest::parse(text, fallback_uuid))
}

fn load_manifest(folder: &str) -> ffi::ManifestResult {
    manifest_result(manifest::load(Path::new(folder)))
}

fn translate_manifest(manifest: &mut ffi::Manifest, text: &[u8]) {
    manifest::translate(manifest, text);
}

fn inspect(file: &str) -> ffi::Package {
    installer::inspect(file)
}

fn install_package(file: &str, uuid: &str, plugins: &str) -> Result<String, String> {
    installer::install(file, uuid, Path::new(plugins)).map(|folder| crate::files::text(&folder))
}

fn node_version() -> String {
    process::node_version()
}

fn language(wanted: &Vec<String>) -> String {
    messages::language(wanted).to_owned()
}

fn key_message(name: &str, event: &ffi::Event, multi_state: bool) -> String {
    messages::key_event(name, event, multi_state, "").to_string()
}

fn title_message(event: &ffi::Event, multi_state: bool) -> String {
    messages::title_parameters_did_change(event, multi_state).to_string()
}

fn parse_deep_link(url: &str) -> Vec<String> {
    messages::parse_deep_link(url).map(|(plugin, rest)| vec![plugin.to_owned(), rest.to_owned()]).unwrap_or_default()
}

fn new_host(paths: ffi::HostPaths) -> io::Result<Box<Host>> {
    Host::new(paths).map(Box::new)
}

fn host_set_desktop(host: &mut Host, language: &str, accent: &str) {
    host.set_desktop(Desktop { language: language.to_owned(), accent: accent.to_owned() });
}

pub struct Endpoint {
    server: Server,
    inbox: Inbox,
    _runtime: tokio::runtime::Runtime,
}

fn new_endpoint() -> io::Result<Box<Endpoint>> {
    let runtime = server::runtime()?;
    let (reporter, inbox) = Inbox::new()?;
    Ok(Box::new(Endpoint { server: Server::new(&runtime, reporter)?, inbox, _runtime: runtime }))
}

impl Endpoint {
    fn descriptor(&self) -> i64 {
        self.inbox.descriptor()
    }
    fn port(&self) -> u16 {
        self.server.port()
    }
    fn expect(&mut self, id: &str, register_event: &str) {
        self.server.expect(id, register_event);
    }
    fn forget(&mut self, id: &str) {
        self.server.forget(id);
    }
    fn is_registered(&self, id: &str) -> bool {
        self.server.is_registered(id)
    }
    fn send(&self, id: &str, message: &str) {
        self.server.send(id, &json::parse(message.as_bytes()).unwrap_or_default());
    }
    fn next(&mut self) -> ffi::ServerEvent {
        use ffi::ServerEventKind as Kind;
        let event = |kind, id, message| ffi::ServerEvent { taken: true, kind, id, message };
        let Some(news) = self.inbox.take() else {
            return ffi::ServerEvent { taken: false, ..event(Kind::None, String::new(), String::new()) };
        };
        match self.server.handle(news) {
            Some(Happening::Registered(id)) => event(Kind::Registered, id, String::new()),
            Some(Happening::Received(id, message)) => event(Kind::Received, id, json::write(&message)),
            Some(Happening::Closed(id)) => event(Kind::Closed, id, String::new()),
            None => event(Kind::None, String::new(), String::new()),
        }
    }
}
