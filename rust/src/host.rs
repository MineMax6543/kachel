// SPDX-License-Identifier: GPL-3.0-or-later
//! Runs the installed plugins and carries messages between them, their settings pages and the
//! decks. A plugin or page can only read and change keys that show one of the plugin's actions.
//!
//! As with the controller, nothing in here calls out: requests for the decks are left as effects
//! for the owner. It takes what happened in the background one by one, with `next` and `handle`.

use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::fs;
use std::io;
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

use serde_json::{Value, json};
use tokio::runtime::Runtime;
use tokio::task::JoinHandle;

use crate::apps;
use crate::deckapp::{self, Session};
use crate::ffi::{AppKey, AppPopout, HostEffect, HostEffectKind, HostPaths, PluginStatus, SettingsPage, StartProblem};
use crate::files;
use crate::json::{self, Lenient, Object};
use crate::log::Log;
use crate::manifest::{self, Manifest};
use crate::messages::{self, Desktop};
use crate::model::{Device, Event, create_id};
use crate::process::{self, Launch, Process, StartError};
use crate::server::{Happening, Inbox, News, Reporter, Server};

const PAGE_REGISTER_EVENT: &str = "registerPropertyInspector";
/// Plugins may address the key only, or only its copy in the editor; both look the same here.
const SOFTWARE_ONLY: i32 = 2;

const REGISTRATION_TIMEOUT: Duration = Duration::from_secs(30);
/// A plugin that ran this long starts over with short delays.
const STABLE_AFTER: Duration = Duration::from_secs(60);
const RESTART_DELAYS: [u64; 5] = [1_000, 3_000, 10_000, 30_000, 60_000];

/// What a plugin waits for.
#[derive(Clone, Copy, PartialEq)]
enum Timer {
    Registration,
    Restart,
}

struct Plugin {
    manifest: Manifest,
    folder: String,
    log: Log,
    process: Option<Process>,
    /// The ID this run of the program registers with; empty while it is not running.
    connection: String,
    status: PluginStatus,
    problem: StartProblem,
    detail: String,
    failures: usize,
    registered: Option<Instant>,
    /// With the number of the one that counts; others have been cancelled.
    timer: Option<(Timer, u64)>,
}

pub struct Host {
    paths: HostPaths,
    inbox: Inbox,
    reporter: Reporter,
    server: Server,
    desktop: Desktop,
    devices: Vec<Device>,
    plugins: Vec<Plugin>,
    /// The plugins of open settings pages by context.
    pages: BTreeMap<String, String>,
    /// The deck apps that are open, by context.
    sessions: HashMap<String, Session>,
    global_settings: HashMap<String, Object>,
    /// Looks for the apps that plugins ask about, if there are any.
    watch: Option<JoinHandle<()>>,
    /// Those that are running.
    apps: BTreeSet<String>,
    restart_delays: Vec<u64>,
    timers: u64,
    pending: Option<News>,
    happening: Option<Happening>,
    effects: Vec<HostEffect>,
    runtime: Option<Runtime>,
}

impl Drop for Host {
    fn drop(&mut self) {
        self.plugins.clear();
        if let Some(runtime) = self.runtime.take() {
            runtime.shutdown_background();
        }
    }
}

/// Sends a message, or drops it if the plugin is not connected. Not queued: a key press must not
/// take effect minutes later, when the plugin is back.
fn send(server: &Server, plugin: &Plugin, message: &Value) {
    if plugin.status == PluginStatus::Running {
        server.send(&plugin.connection, message);
    }
}

impl Plugin {
    fn note(&mut self, text: &str) {
        self.log.note(text);
    }
}

impl Host {
    pub fn new(paths: HostPaths) -> io::Result<Self> {
        let runtime = crate::server::runtime()?;
        let (reporter, inbox) = Inbox::new()?;
        let server = Server::new(&runtime, reporter.clone()).unwrap_or_else(|error| {
            crate::warn(&format!("Plugins cannot connect: {error}"));
            Server::closed()
        });
        Ok(Self {
            paths,
            inbox,
            reporter,
            server,
            desktop: Desktop::default(),
            devices: Vec::new(),
            plugins: Vec::new(),
            pages: BTreeMap::new(),
            sessions: HashMap::new(),
            global_settings: HashMap::new(),
            watch: None,
            apps: BTreeSet::new(),
            restart_delays: RESTART_DELAYS.to_vec(),
            timers: 0,
            pending: None,
            happening: None,
            effects: Vec::new(),
            runtime: Some(runtime),
        })
    }

    pub fn descriptor(&self) -> i32 {
        self.inbox.descriptor()
    }

    pub fn take_effects(&mut self) -> Vec<HostEffect> {
        std::mem::take(&mut self.effects)
    }

    pub fn set_desktop(&mut self, desktop: Desktop) {
        self.desktop = desktop;
    }

    pub fn set_restart_delays(&mut self, milliseconds: Vec<u64>) {
        self.restart_delays = milliseconds;
    }

    fn index(&self, uuid: &str) -> Option<usize> {
        self.plugins.iter().position(|plugin| plugin.manifest.uuid.eq_ignore_ascii_case(uuid))
    }

    fn plugin(&self, uuid: &str) -> Option<&Plugin> {
        self.plugins.get(self.index(uuid)?)
    }

    fn plugin_mut(&mut self, uuid: &str) -> Option<&mut Plugin> {
        let index = self.index(uuid)?;
        self.plugins.get_mut(index)
    }

    fn by_connection(&self, id: &str) -> Option<String> {
        self.plugins.iter().find(|plugin| !id.is_empty() && plugin.connection == id).map(|plugin| plugin.manifest.uuid.clone())
    }

    // Installed plugins

    /// The folders that may contain a plugin.
    pub fn folders(&self) -> Vec<String> {
        let mut folders: Vec<PathBuf> = fs::read_dir(&self.paths.plugins)
            .into_iter()
            .flatten()
            .flatten()
            .map(|entry| entry.path())
            .filter(|path| {
                path.is_dir()
                    && path.file_name().is_some_and(|name| crate::archive::is_plugin_folder(&name.to_string_lossy()) && !name.to_string_lossy().starts_with('.'))
            })
            .collect();
        folders.sort();
        folders.iter().map(|folder| files::text(folder)).collect()
    }

    /// Adds the plugin in @p folder without starting it. Returns its UUID, or an empty string.
    pub fn add(&mut self, folder: &str) -> String {
        let mut manifest = match manifest::load(Path::new(folder)) {
            Ok(manifest) => manifest,
            Err(problem) => {
                crate::warn(&format!("Skipping {folder} - {}", problem.detail));
                return String::new();
            }
        };
        if self.index(&manifest.uuid).is_some() {
            crate::warn(&format!("Skipping {folder} - another folder has the same plugin"));
            return String::new();
        }
        if let Ok(translation) = fs::read(Path::new(folder).join(format!("{}.json", self.desktop.language))) {
            manifest::translate(&mut manifest, &translation);
        }
        let uuid = manifest.uuid.clone();
        let mistake = fs::read(Path::new(folder).join(deckapp::FILE)).ok().and_then(|text| deckapp::problem(&manifest.actions, &text));
        self.plugins.push(Plugin {
            log: Log::new(Path::new(&self.paths.logs).join(format!("{uuid}.log"))),
            manifest,
            folder: folder.to_owned(),
            process: None,
            connection: String::new(),
            status: PluginStatus::Stopped,
            problem: StartProblem::None,
            detail: String::new(),
            failures: 0,
            registered: None,
            timer: None,
        });
        if let Some(mistake) = mistake {
            self.note(&uuid, &format!("{}: {mistake}.", deckapp::FILE));
        }
        self.watch_apps();
        uuid
    }

    /// Starts over with the apps that the present plugins ask about.
    fn watch_apps(&mut self) {
        if let Some(watch) = self.watch.take() {
            watch.abort();
        }
        let wanted: BTreeSet<String> = self.plugins.iter().flat_map(|plugin| &plugin.manifest.apps).cloned().collect();
        if let Some(runtime) = self.runtime.as_ref().filter(|_| !wanted.is_empty()) {
            self.watch = Some(runtime.spawn(apps::watch(wanted, self.reporter.clone())));
        }
    }

    fn handle_apps(&mut self, running: BTreeSet<String>) {
        for plugin in &self.plugins {
            for app in plugin.manifest.apps.iter().filter(|app| running.contains(*app) != self.apps.contains(*app)) {
                send(&self.server, plugin, &messages::application(running.contains(app), app));
            }
        }
        self.apps = running;
    }

    pub fn manifest(&self, uuid: &str) -> Manifest {
        self.plugin(uuid).map(|plugin| plugin.manifest.clone()).unwrap_or_default()
    }

    pub fn log_path(&self, uuid: &str) -> String {
        self.plugin(uuid).map(|plugin| files::text(plugin.log.path())).unwrap_or_default()
    }

    pub fn status(&self, uuid: &str) -> PluginStatus {
        self.plugin(uuid).map_or(PluginStatus::Stopped, |plugin| plugin.status)
    }

    /// Why the plugin is not running.
    pub fn problem(&self, uuid: &str) -> StartProblem {
        self.plugin(uuid).map_or(StartProblem::None, |plugin| plugin.problem)
    }

    /// The technical side of it.
    pub fn problem_detail(&self, uuid: &str) -> String {
        self.plugin(uuid).map(|plugin| plugin.detail.clone()).unwrap_or_default()
    }

    /// Closes the settings pages of the plugin, whose program goes on.
    pub fn close_pages(&mut self, uuid: &str) {
        let contexts: Vec<String> = self.pages.iter().filter(|(_, plugin)| *plugin == uuid).map(|(context, _)| context.clone()).collect();
        for context in contexts {
            self.server.forget(&context);
            self.pages.remove(&context);
        }
    }

    /// Ends the program, waits for that, and forgets the plugin.
    pub fn unload(&mut self, uuid: &str) {
        self.close_pages(uuid);
        if let Some(index) = self.index(uuid) {
            let plugin = self.plugins.remove(index);
            self.sessions.retain(|_, session| session.plugin != plugin.manifest.uuid);
            self.server.forget(&plugin.connection);
            self.watch_apps();
        }
    }

    /// Unloads the plugin and deletes everything that belongs to it.
    pub fn uninstall(&mut self, uuid: &str) {
        let Some(plugin) = self.plugin(uuid) else {
            return;
        };
        let (folder, log, older) = (plugin.folder.clone(), plugin.log.path().to_owned(), plugin.log.older());
        self.unload(uuid);
        if let Err(error) = fs::remove_dir_all(&folder) {
            crate::warn(&format!("Cannot delete {folder}: {error}"));
        }
        self.global_settings.remove(uuid);
        for file in [self.settings_file(uuid), log, older] {
            let _ = fs::remove_file(file); // not every plugin has them
        }
    }

    // Running plugins

    fn set_status(&mut self, uuid: &str, status: PluginStatus) {
        let changed = self.plugin_mut(uuid).is_some_and(|plugin| std::mem::replace(&mut plugin.status, status) != status);
        if changed {
            if status != PluginStatus::Running {
                let open: Vec<String> = self.sessions.iter().filter(|(_, session)| session.plugin == uuid).map(|(context, _)| context.clone()).collect();
                for context in open {
                    self.sessions.remove(&context); // the next run of the program knows nothing about it
                    self.key_effect(HostEffectKind::CloseApp, uuid, &context, String::new(), 0);
                }
            }
            self.effect(HostEffectKind::StatusChanged, uuid, "");
        }
    }

    fn start_timer(&mut self, uuid: &str, timer: Timer, time: Duration) {
        self.timers += 1;
        let number = self.timers;
        if let Some(plugin) = self.plugin_mut(uuid) {
            plugin.timer = Some((timer, number));
        }
        let (reporter, uuid) = (self.reporter.clone(), uuid.to_owned());
        if let Some(runtime) = &self.runtime {
            runtime.spawn(async move {
                tokio::time::sleep(time).await;
                reporter.report(News::Timer(uuid, number)).await;
            });
        }
    }

    pub fn launch(&mut self, uuid: &str) {
        let Some(index) = self.index(uuid) else {
            return;
        };
        let Some(plugin) = self.plugins.get_mut(index).filter(|plugin| plugin.connection.is_empty()) else {
            return;
        };
        // Every run gets a new ID, so nothing meant for the previous one can reach it.
        plugin.connection = create_id();
        plugin.timer = None;
        plugin.problem = StartProblem::None;
        plugin.detail.clear();
        plugin.process = None;
        self.server.expect(&plugin.connection, process::REGISTER_EVENT);
        let version = plugin.manifest.version.clone();
        plugin.note(&format!("Starting version {version}"));
        let launch = Launch {
            folder: &plugin.folder,
            manifest: &plugin.manifest,
            port: self.server.port(),
            id: &plugin.connection,
            info: messages::info(&plugin.manifest, &self.devices, &self.desktop).to_string(),
            web_host: &self.paths.web_host,
        };
        match Process::start(&launch, self.reporter.clone()) {
            Ok(process) => {
                plugin.process = Some(process);
                self.start_timer(uuid, Timer::Registration, REGISTRATION_TIMEOUT);
                self.set_status(uuid, PluginStatus::Starting);
            }
            Err(StartError::NoNode) => self.fail(uuid, StartProblem::NoNode, "Node.js is not installed."),
            Err(StartError::Other(detail)) => self.fail(uuid, StartProblem::Other, &detail),
        }
    }

    fn fail(&mut self, uuid: &str, problem: StartProblem, detail: &str) {
        let Some(index) = self.index(uuid) else {
            return;
        };
        if let Some(plugin) = self.plugins.get_mut(index) {
            plugin.note(detail);
            self.server.forget(&plugin.connection);
            plugin.connection.clear();
            plugin.timer = None;
            plugin.problem = problem;
            detail.clone_into(&mut plugin.detail);
        }
        self.set_status(uuid, PluginStatus::Failed);
    }

    /// Starts over, also after giving up. Waits until the current program has ended.
    pub fn restart(&mut self, uuid: &str) {
        self.request_stop(uuid);
        if let Some(plugin) = self.plugin_mut(uuid) {
            plugin.process = None;
            plugin.failures = 0;
        }
        self.launch(uuid);
    }

    /// Ends the program without waiting for it.
    pub fn request_stop(&mut self, uuid: &str) {
        let Some(index) = self.index(uuid) else {
            return;
        };
        if let Some(plugin) = self.plugins.get_mut(index) {
            plugin.timer = None;
            plugin.registered = None;
            if let Some(process) = &mut plugin.process {
                process.request_stop();
            }
            self.server.forget(&plugin.connection);
            plugin.connection.clear();
        }
        self.set_status(uuid, PluginStatus::Stopped);
    }

    fn handle_registered(&mut self, uuid: &str) {
        if let Some(plugin) = self.plugin_mut(uuid) {
            plugin.timer = None;
            plugin.registered = Some(Instant::now());
        }
        self.set_status(uuid, PluginStatus::Running);
        // Decks first: plugins look up the deck of a key as soon as the key appears.
        if let Some(plugin) = self.plugin(uuid) {
            for device in &self.devices {
                send(&self.server, plugin, &messages::device_did_connect(device));
            }
            for app in plugin.manifest.apps.iter().filter(|app| self.apps.contains(*app)) {
                send(&self.server, plugin, &messages::application(true, app));
            }
        }
        self.effect(HostEffectKind::KeysWanted, uuid, "");
    }

    fn handle_finished(&mut self, uuid: &str, crashed: bool) {
        let Some(index) = self.index(uuid) else {
            return;
        };
        let Some(plugin) = self.plugins.get_mut(index) else {
            return;
        };
        self.server.forget(&plugin.connection);
        plugin.connection.clear();
        plugin.timer = None;
        if plugin.registered.take().is_some_and(|since| since.elapsed() > STABLE_AFTER) {
            plugin.failures = 0;
        }
        plugin.note(if crashed { "The plugin crashed." } else { "The plugin ended." });
        let Some(delay) = self.restart_delays.get(plugin.failures).copied() else {
            self.fail(uuid, StartProblem::KeepsCrashing, "The plugin keeps crashing.");
            return;
        };
        plugin.failures += 1;
        self.start_timer(uuid, Timer::Restart, Duration::from_millis(delay));
        self.set_status(uuid, PluginStatus::Waiting);
    }

    fn handle_timer(&mut self, uuid: &str, number: u64) {
        let Some(plugin) = self.plugin_mut(uuid) else {
            return;
        };
        let Some((timer, _)) = plugin.timer.take_if(|(_, current)| *current == number) else {
            return;
        };
        match timer {
            Timer::Restart => self.launch(uuid),
            Timer::Registration => {
                plugin.note("The plugin did not connect in time.");
                if let Some(process) = &mut plugin.process {
                    process.request_stop();
                }
            }
        }
    }

    // Decks and keys

    fn broadcast(&self, message: &Value) {
        for plugin in &self.plugins {
            send(&self.server, plugin, message);
        }
    }

    pub fn device_connected(&mut self, device: Device) {
        self.broadcast(&messages::device_did_connect(&device));
        self.devices.push(device);
    }

    pub fn device_disconnected(&mut self, id: &str) {
        self.devices.retain(|device| device.id != id);
        self.broadcast(&messages::device_did_disconnect(id));
    }

    pub fn woke_up(&self) {
        self.broadcast(&json!({"event": "systemDidWakeUp"}));
    }

    /// Tells the plugin what happened to one of its keys.
    pub fn key_event(&self, uuid: &str, name: &str, event: &Event) {
        if let Some(plugin) = self.plugin(uuid) {
            send(&self.server, plugin, &messages::key_event(name, event, plugin.manifest.is_multi_state(&event.action), ""));
        }
    }

    pub fn layout(&self, uuid: &str, file: &str) -> String {
        let file = files::clean(file);
        let path = self.plugin(uuid).filter(|_| !manifest::leads_out(&file)).map(|plugin| Path::new(&plugin.folder).join(file));
        path.and_then(|path| fs::read_to_string(path).ok()).unwrap_or_default()
    }

    pub fn dial_turned(&self, uuid: &str, event: &Event, ticks: i32, pressed: bool) {
        if let Some(plugin) = self.plugin(uuid) {
            send(&self.server, plugin, &messages::dial_rotate(event, plugin.manifest.is_multi_state(&event.action), ticks, pressed));
        }
    }

    pub fn dial_touched(&self, uuid: &str, event: &Event, hold: bool, x: i32, y: i32) {
        if let Some(plugin) = self.plugin(uuid) {
            send(&self.server, plugin, &messages::touch_tap(event, plugin.manifest.is_multi_state(&event.action), hold, x, y));
        }
    }

    pub fn title_event(&self, uuid: &str, event: &Event) {
        if let Some(plugin) = self.plugin(uuid) {
            send(&self.server, plugin, &messages::title_parameters_did_change(event, plugin.manifest.is_multi_state(&event.action)));
        }
    }

    /// Passes a streamdeck:// address to the plugin it names. Returns false if there is none.
    pub fn open_deep_link(&self, url: &str) -> bool {
        let Some((plugin, url)) = messages::parse_deep_link(url).and_then(|(plugin, url)| Some((self.plugin(plugin)?, url))) else {
            return false;
        };
        send(&self.server, plugin, &json!({"event": "didReceiveDeepLink", "payload": {"url": url}}));
        true
    }

    // Deck apps

    pub fn open_app(&mut self, uuid: &str, event: &Event, columns: i32, rows: i32, right: bool) -> bool {
        let Some(plugin) = self.plugin(uuid).filter(|plugin| plugin.status == PluginStatus::Running) else {
            return false;
        };
        send(&self.server, plugin, &messages::deck_app_did_open(event, plugin.manifest.is_multi_state(&event.action), columns, rows, right));
        let session = Session::new(&plugin.manifest.uuid, event);
        self.sessions.insert(event.context.clone(), session);
        true
    }

    pub fn app_keys(&self, context: &str) -> Vec<AppKey> {
        self.sessions.get(context).map(|session| session.keys.clone()).unwrap_or_default()
    }

    fn tell_app(&self, session: &Session, name: &str, payload: Option<&Value>) {
        if let Some(plugin) = self.plugin(&session.plugin) {
            send(&self.server, plugin, &messages::forward(name, &session.owner, payload));
        }
    }

    pub fn app_key_down(&mut self, context: &str, key: &str, held: bool) {
        if let Some(name) = self.sessions.get_mut(context).map(|session| session.press(key, held))
            && let Some(session) = self.sessions.get(context)
        {
            self.tell_app(session, name, Some(&json!({"key": key})));
        }
    }

    pub fn app_key_up(&mut self, context: &str) {
        if let Some(key) = self.sessions.get_mut(context).and_then(Session::release)
            && let Some(session) = self.sessions.get(context)
        {
            self.tell_app(session, "deckAppKeyUp", Some(&json!({"key": key})));
        }
    }

    pub fn app_key_long_pressed(&mut self, context: &str, key: &str) {
        if let Some(session) = self.sessions.get_mut(context) {
            session.long_press();
        }
        if let Some(session) = self.sessions.get(context) {
            self.tell_app(session, "deckAppKeyLongPress", Some(&json!({"key": key})));
        }
    }

    pub fn app_popout(&self, context: &str) -> AppPopout {
        self.sessions.get(context).map_or(AppPopout { anchor: -1, options: Vec::new() }, Session::popout)
    }

    pub fn app_popout_closed(&mut self, context: &str) {
        if self.sessions.get_mut(context).is_some_and(Session::close_popout) {
            self.tell_popout_closed(context);
        }
    }

    fn tell_popout_closed(&mut self, context: &str) {
        if let Some(key) = self.sessions.get_mut(context).and_then(|session| session.closed.take())
            && let Some(session) = self.sessions.get(context)
        {
            self.tell_app(session, "deckAppPopoutDidClose", Some(&json!({"key": key})));
        }
    }

    pub fn app_back(&mut self, context: &str) -> bool {
        if !self.sessions.get_mut(context).is_some_and(Session::back) {
            return false;
        }
        if let Some(session) = self.sessions.get(context) {
            self.tell_app(session, "deckAppDidGoBack", Some(&json!({"page": session.page})));
        }
        true
    }

    pub fn app_closed(&mut self, context: &str) {
        if let Some(session) = self.sessions.remove(context) {
            self.tell_app(&session, "deckAppDidClose", None);
        }
    }

    /// Only the user opens a deck app: what comes for one that is not open any more is dropped.
    fn handle_app(&mut self, request: &Request, context: &str) {
        let Some(session) = self.sessions.get_mut(context).filter(|session| session.plugin == request.uuid) else {
            return;
        };
        let result = match request.name.as_str() {
            "setDeckApp" => session.set(&request.payload).map(Some),
            "updateDeckAppKeys" => session.update(&request.payload).map(|changed| changed.then_some(false)),
            "openDeckAppPopout" => session.open_popout(&request.payload).map(|()| Some(false)),
            "closeDeckAppPopout" => Ok(session.close_popout().then_some(false)),
            _ => {
                self.key_effect(HostEffectKind::CloseApp, &request.uuid, context, String::new(), 0);
                return;
            }
        };
        let page = session.page.clone();
        self.tell_popout_closed(context);
        match result {
            Ok(Some(returns)) => self.key_effect(HostEffectKind::ShowApp, &request.uuid, context, page, i32::from(returns)),
            Ok(None) => {}
            Err(problem) => self.note(&request.uuid, &format!("Ignored {}: {problem}.", request.name)),
        }
    }

    // Settings pages

    /// @p event describes the key whose settings are to be shown.
    pub fn open_page(&mut self, event: &Event) -> SettingsPage {
        let found = self.plugins.iter().find_map(|plugin| Some((plugin, plugin.manifest.action(&event.action).filter(|action| !action.property_inspector.is_empty())?)));
        let Some((plugin, action)) = found.filter(|_| event.valid) else {
            return SettingsPage::default();
        };
        let uuid = plugin.manifest.uuid.clone();
        let info = messages::info(&plugin.manifest, &self.devices, &self.desktop).to_string();
        let action_info = messages::key_event("didReceiveSettings", event, plugin.manifest.is_multi_state(&event.action), "").to_string();
        let arguments = json!([self.server.port().to_string(), event.context, PAGE_REGISTER_EVENT, info, action_info]);
        let page = SettingsPage {
            file: files::clean(&format!("{}/{}", plugin.folder, action.property_inspector)),
            script: format!("connectElgatoStreamDeckSocket(...{arguments})"),
            plugin: uuid.clone(),
        };
        self.close_page(event);
        self.pages.insert(event.context.clone(), uuid);
        // The page registers with the action's context, so both sides name the same thing.
        self.server.expect(&event.context, PAGE_REGISTER_EVENT);
        page
    }

    /// @p event needs no more than a context if the key is gone.
    pub fn close_page(&mut self, event: &Event) {
        let Some(uuid) = self.pages.remove(&event.context) else {
            return;
        };
        let appeared = self.server.is_registered(&event.context);
        self.server.forget(&event.context);
        if let Some(plugin) = self.owner(&uuid, event).filter(|_| appeared) {
            send(&self.server, plugin, &messages::plain_event("propertyInspectorDidDisappear", event));
        }
    }

    /// The plugin, if the key belongs to it.
    fn owner(&self, uuid: &str, event: &Event) -> Option<&Plugin> {
        self.plugin(uuid).filter(|plugin| event.valid && plugin.manifest.action(&event.action).is_some())
    }

    // What happens in the background

    /// Takes the next thing that happened. Returns false if there is none. `context` then names
    /// the key it is about, which `handle` needs to know more about.
    pub fn next(&mut self) -> bool {
        self.happening = None;
        self.pending = self.inbox.take();
        if let Some(news) = self.pending.take_if(|news| !matches!(news, News::Output(..) | News::Finished(..) | News::Timer(..) | News::Apps(..))) {
            self.happening = self.server.handle(news);
            return true;
        }
        self.pending.is_some()
    }

    pub fn context(&self) -> String {
        match &self.happening {
            // Pages put different things into "context", but can only mean their own key.
            Some(Happening::Registered(id) | Happening::Received(id, _)) if self.pages.contains_key(id) => id.clone(),
            Some(Happening::Received(_, message)) => message.string("context"),
            _ => String::new(),
        }
    }

    /// Works through it. @p event describes the key that `context` named, if there is one.
    pub fn handle(&mut self, event: &Event) {
        match self.pending.take() {
            Some(News::Output(id, text)) => {
                if let Some(plugin) = self.by_connection(&id).and_then(|uuid| self.plugin_mut(&uuid)) {
                    plugin.log.write(&text);
                }
            }
            Some(News::Finished(id, crashed)) => {
                if let Some(uuid) = self.by_connection(&id) {
                    self.handle_finished(&uuid, crashed);
                }
            }
            Some(News::Apps(running)) => self.handle_apps(running),
            Some(News::Timer(uuid, number)) => self.handle_timer(&uuid, number),
            _ => {}
        }
        match self.happening.take() {
            Some(Happening::Registered(id)) => {
                if let Some(uuid) = self.pages.get(&id) {
                    if let Some(plugin) = self.owner(uuid, event) {
                        send(&self.server, plugin, &messages::plain_event("propertyInspectorDidAppear", event));
                    }
                } else if let Some(uuid) = self.by_connection(&id) {
                    self.handle_registered(&uuid);
                }
            }
            Some(Happening::Closed(id)) => {
                // Without its connection the plugin is useless, whether or not it notices.
                if let Some(process) = self.by_connection(&id).and_then(|uuid| self.plugin_mut(&uuid)?.process.as_mut()) {
                    process.request_stop();
                }
            }
            Some(Happening::Received(id, message)) => self.handle_message(&id, &message, event),
            None => {}
        }
    }

    fn effect(&mut self, kind: HostEffectKind, plugin: &str, text: &str) {
        self.effects.push(HostEffect { kind, plugin: plugin.to_owned(), text: text.to_owned(), ..HostEffect::default() });
    }

    /// Asks for a change of the key with this context.
    fn key_effect(&mut self, kind: HostEffectKind, plugin: &str, context: &str, text: String, value: i32) {
        self.effects.push(HostEffect { kind, plugin: plugin.to_owned(), context: context.to_owned(), text, value });
    }

    fn handle_message(&mut self, sender: &str, message: &Object, event: &Event) {
        let page = self.pages.get(sender).cloned();
        let from_page = page.is_some();
        let Some(uuid) = page.or_else(|| self.by_connection(sender)) else {
            return;
        };
        let request =
            Request { uuid, from_page, name: message.string("event"), payload: message.object("payload").cloned().unwrap_or_default(), id: message.string("id") };
        if self.handle_shared(&request, event) {
            return;
        }
        if !from_page {
            self.handle_plugin(&request, message, event);
        } else if let ("sendToPlugin", Some(plugin)) = (request.name.as_str(), self.owner(&request.uuid, event)) {
            send(&self.server, plugin, &messages::forward("sendToPlugin", event, message.get("payload")));
        }
    }

    /// Requests that plugins and pages have in common. Returns false if it is none of them.
    fn handle_shared(&mut self, request: &Request, event: &Event) -> bool {
        let Request { uuid, from_page, payload, id, .. } = request;
        let from_page = *from_page;
        let is_owner = self.owner(uuid, event).is_some();
        match request.name.as_str() {
            // Whoever did not make a change is told about it.
            "setSettings" if is_owner => {
                let settings = json::write(payload);
                self.key_effect(HostEffectKind::Settings, uuid, &event.context, settings.clone(), 0);
                self.send_key(uuid, !from_page, "didReceiveSettings", &Event { settings, ..event.clone() }, "");
            }
            "setResources" if is_owner => {
                let resources = json::write(payload);
                self.key_effect(HostEffectKind::Resources, uuid, &event.context, resources.clone(), 0);
                self.send_key(uuid, !from_page, "didReceiveResources", &Event { resources, ..event.clone() }, "");
            }
            "getSettings" if is_owner => self.send_key(uuid, from_page, "didReceiveSettings", event, id),
            "getResources" if is_owner => self.send_key(uuid, from_page, "didReceiveResources", event, id),
            "setSettings" | "setResources" | "getSettings" | "getResources" => {}
            "setGlobalSettings" => {
                self.set_global_settings(uuid, payload);
                let changed = messages::did_receive_global_settings(payload);
                if let Some(plugin) = self.plugin(uuid).filter(|_| from_page) {
                    send(&self.server, plugin, &changed);
                }
                for (context, _) in self.pages.iter().filter(|(context, plugin)| *plugin == uuid && !(from_page && **context == event.context)) {
                    self.server.send(context, &changed);
                }
            }
            "getGlobalSettings" => {
                let mut answer = messages::did_receive_global_settings(self.global_settings(uuid));
                messages::with_id(&mut answer, id);
                if from_page {
                    self.server.send(&event.context, &answer);
                } else if let Some(plugin) = self.plugin(uuid) {
                    send(&self.server, plugin, &answer);
                }
            }
            "openUrl" => self.effect(HostEffectKind::OpenUrl, uuid, payload.text("url").unwrap_or_default()),
            "logMessage" => self.note(uuid, payload.text("message").unwrap_or_default()),
            _ => return false,
        }
        true
    }

    fn handle_plugin(&mut self, request: &Request, message: &Object, event: &Event) {
        let Request { uuid, payload, .. } = request;
        if request.name == "switchToProfile" {
            self.effects.push(HostEffect {
                kind: HostEffectKind::SwitchProfile,
                plugin: uuid.clone(),
                context: message.string("device"),
                text: payload.string("profile"),
                value: payload.get("page").filter(|page| page.is_number()).map_or(-1, |page| json::int(page).unwrap_or(0)),
            });
            return;
        }
        if matches!(request.name.as_str(), "setDeckApp" | "updateDeckAppKeys" | "closeDeckApp" | "openDeckAppPopout" | "closeDeckAppPopout") {
            self.handle_app(request, &event.context);
            return;
        }
        if self.owner(uuid, event).is_none() {
            return; // the key was removed in the meantime
        }
        // Without a state in the message, the request is meant for all states.
        let state = payload.int("state").unwrap_or(-1);
        let for_key = payload.int("target") != Some(SOFTWARE_ONLY);
        let context = &event.context;
        match request.name.as_str() {
            "setTitle" if for_key => self.key_effect(HostEffectKind::Title, uuid, context, payload.string("title"), state),
            "setImage" if for_key => self.key_effect(HostEffectKind::Image, uuid, context, payload.string("image"), state),
            "setState" => self.key_effect(HostEffectKind::State, uuid, context, String::new(), state),
            "showOk" => self.key_effect(HostEffectKind::Feedback, uuid, context, String::new(), 1),
            "showAlert" => self.key_effect(HostEffectKind::Feedback, uuid, context, String::new(), 0),
            "setFeedback" if event.is_dial => self.key_effect(HostEffectKind::StripValues, uuid, context, json::write(payload), 0),
            "setFeedbackLayout" if event.is_dial => self.key_effect(HostEffectKind::StripLayout, uuid, context, payload.string("layout"), 0),
            "setTriggerDescription" if event.is_dial => {
                self.key_effect(HostEffectKind::DialHints, uuid, context, manifest::dial_hints(payload).join("\n"), 0);
            }
            "sendToPropertyInspector" => self.server.send(context, &messages::forward("sendToPropertyInspector", event, message.get("payload"))),
            _ => {} // meant for other kinds of decks, or newer than this
        }
    }

    /// Describes a key to the plugin or to its settings page.
    fn send_key(&self, uuid: &str, to_page: bool, name: &str, event: &Event, id: &str) {
        let Some(plugin) = self.plugin(uuid) else {
            return;
        };
        let message = messages::key_event(name, event, plugin.manifest.is_multi_state(&event.action), id);
        if !to_page {
            send(&self.server, plugin, &message);
        } else if self.pages.get(&event.context).is_some_and(|owner| owner == uuid) {
            self.server.send(&event.context, &message);
        }
    }

    /// Writes into the log of the plugin.
    pub fn note(&mut self, uuid: &str, text: &str) {
        if let Some(plugin) = self.plugin_mut(uuid) {
            plugin.note(text);
        }
    }

    // Settings that plugins share between their keys

    fn settings_file(&self, uuid: &str) -> PathBuf {
        Path::new(&self.paths.settings).join(format!("{uuid}.json"))
    }

    fn global_settings(&mut self, uuid: &str) -> &Object {
        let file = self.settings_file(uuid);
        self.global_settings.entry(uuid.to_owned()).or_insert_with(|| json::parse_object(&fs::read(file).unwrap_or_default()))
    }

    fn set_global_settings(&mut self, uuid: &str, settings: &Object) {
        if self.global_settings(uuid) == settings {
            return;
        }
        self.global_settings.insert(uuid.to_owned(), settings.clone());
        // Plugins keep passwords and access tokens here.
        let saved = fs::create_dir_all(&self.paths.settings).and_then(|()| files::write_atomically(&self.settings_file(uuid), &json::write_pretty(settings), 0o600));
        if let Err(error) = saved {
            self.note(uuid, &format!("The settings of the plugin cannot be saved: {error}"));
        }
    }
}

struct Request {
    uuid: String,
    from_page: bool,
    name: String,
    payload: Object,
    /// Returned with the answer.
    id: String,
}
