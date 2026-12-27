// SPDX-License-Identifier: GPL-3.0-or-later
//! What a plugin says about itself in manifest.json, reduced to what this host uses.

use std::fs;
use std::path::Path;

use serde_json::Value;

pub use crate::ffi::{BundledProfile, Manifest, ManifestError, PluginKind};
use crate::deckapp;
use crate::files;
use crate::json::{self, Lenient, Object};
use crate::model::{Action, State, find_action};
use crate::system::{self, System};

/// Why a manifest cannot be used, with a technical detail for the log.
#[derive(Debug)]
pub struct Problem {
    pub error: ManifestError,
    pub detail: String,
    /// What could be read nevertheless.
    pub manifest: Manifest,
}

fn problem(error: ManifestError, detail: impl Into<String>) -> Problem {
    Problem { error, detail: detail.into(), manifest: Manifest::default() }
}

fn parse_state(json: &Value) -> State {
    State {
        image: json.string("Image"),
        name: json.string("Name"),
        title: json.string("Title"),
        show_title: json.flag("ShowTitle").unwrap_or(true),
        title_alignment: json.string("TitleAlignment"),
        title_color: json.string("TitleColor"),
        font_family: json.string("FontFamily"),
        // Appears both as a number and as a string in the wild.
        font_size: json.int("FontSize").or_else(|| json.text("FontSize")?.trim().parse().ok()).unwrap_or(0),
        font_style: json.string("FontStyle"),
        font_underline: json.flag("FontUnderline").unwrap_or(false),
    }
}

/// What a dial does, in the order of `dial_hints`.
pub fn dial_hints(description: &Object) -> Vec<String> {
    // Manifests write them with a capital letter, messages without.
    let names = [("Rotate", "rotate"), ("Push", "push"), ("Touch", "touch"), ("LongTouch", "longTouch")];
    names.map(|(first, second)| description.text(first).or_else(|| description.text(second)).unwrap_or_default().to_owned()).into()
}

fn parse_action(json: &Value, default_inspector: &str) -> Action {
    let controllers = json.member("Controllers").and_then(Value::as_array);
    let supports = |wanted: &str| controllers.is_some_and(|all| all.iter().any(|controller| controller == wanted));
    let encoder = json.object("Encoder").cloned().unwrap_or_default();
    Action {
        backend: String::new(),
        uuid: json.string("UUID"),
        name: json.string("Name"),
        icon: json.string("Icon"),
        tooltip: json.string("Tooltip"),
        property_inspector: json.text("PropertyInspectorPath").unwrap_or(default_inspector).to_owned(),
        states: json.list("States").iter().map(parse_state).collect(),
        supports_keys: controllers.is_none() || supports("Keypad"),
        supports_dials: supports("Encoder"),
        dial_layout: encoder.string("layout"),
        dial_icon: encoder.string("Icon"),
        dial_background: encoder.string("background"),
        dial_hints: encoder.object("TriggerDescription").map(dial_hints).unwrap_or_default(),
        user_title_enabled: json.flag("UserTitleEnabled").unwrap_or(true),
        automatic_states: !json.flag("DisableAutomaticStates").unwrap_or(false),
        visible: json.flag("VisibleInActionsList").unwrap_or(true),
        in_multi_actions: json.flag("SupportedInMultiActions").unwrap_or(true),
        in_key_logic: json.flag("SupportedInKeyLogicActions").unwrap_or(true),
        opens_view: false, // see deckapp::mark
        acts_on_press: true, // plugins measure how long a key is held
    }
}

/// Whether @p path, already cleaned, lies outside of the folder it is relative to.
pub fn leads_out(path: &str) -> bool {
    path.starts_with('/') || path.starts_with("..") || (cfg!(windows) && path.contains(':')) // of a drive
}

fn with_code_path(mut manifest: Manifest, path: &str) -> Result<Manifest, Problem> {
    manifest.code_path = files::clean(path);
    if leads_out(&manifest.code_path) {
        return Err(problem(ManifestError::Invalid, "CodePath points outside of the plugin"));
    }
    Ok(manifest)
}

fn linux_code_path(json: &Object) -> String {
    // Not part of Elgato's SDK; OpenDeck introduced both keys for Linux builds.
    let triple = format!("{}-unknown-linux-gnu", std::env::consts::ARCH);
    let by_triple = json.object("CodePaths").map(|paths| paths.string(&triple)).unwrap_or_default();
    if by_triple.is_empty() { json.string("CodePathLin") } else { by_triple }
}

/// The UUID becomes a file name.
fn is_valid_uuid(uuid: &str) -> bool {
    uuid.len() <= 128 && !uuid.starts_with('.') && uuid.bytes().all(|c| c.is_ascii_alphanumeric() || matches!(c, b'_' | b'-' | b'.'))
}

pub fn parse(text: &[u8], fallback_uuid: &str) -> Result<Manifest, Problem> {
    parse_for(system::CURRENT, text, fallback_uuid)
}

fn parse_for(system: System, text: &[u8], fallback_uuid: &str) -> Result<Manifest, Problem> {
    if text.starts_with(b"ELGATO") {
        return Err(problem(ManifestError::Encrypted, "The manifest is encrypted"));
    }
    let text = text.strip_prefix(b"\xef\xbb\xbf").unwrap_or(text);
    let root = match json::parse(text) {
        Ok(Value::Object(root)) => root,
        Ok(_) => return Err(problem(ManifestError::Invalid, "The manifest is not an object")),
        Err(detail) => return Err(problem(ManifestError::Invalid, detail)),
    };

    let name = root.string("Name");
    let inspector = root.string("PropertyInspectorPath");
    let mut manifest = Manifest {
        uuid: root.text("UUID").unwrap_or(fallback_uuid).to_owned(),
        version: root.string("Version"),
        author: root.string("Author"),
        description: root.string("Description"),
        icon: root.string("Icon"),
        category: root.text("Category").unwrap_or(&name).to_owned(),
        category_icon: root.string("CategoryIcon"),
        node_version: root.object("Nodejs").map(|node| node.string("Version")).unwrap_or_default(),
        kind: PluginKind::Node,
        code_path: String::new(),
        actions: root.list("Actions").iter().map(|action| parse_action(action, &inspector)).filter(|action| !action.uuid.is_empty()).collect(),
        profiles: root
            .list("Profiles")
            .iter()
            .map(|profile| BundledProfile {
                name: profile.string("Name"),
                device: profile.int("DeviceType").unwrap_or(0),
                file: files::clean(&format!("{}.streamDeckProfile", profile.string("Name"))),
            })
            .filter(|profile| !leads_out(&profile.file))
            .collect(),
        apps: apps(&root),
        name,
    };
    if manifest.uuid.is_empty() || manifest.name.is_empty() || manifest.actions.is_empty() {
        return Err(problem(ManifestError::Invalid, "UUID, Name or Actions is missing"));
    }
    if !is_valid_uuid(&manifest.uuid) {
        return Err(problem(ManifestError::Invalid, "The UUID contains characters that are not allowed"));
    }

    let own = match system {
        System::Linux => "CodePathLin",
        System::Windows => "CodePathWin",
        System::Mac => "CodePathMac",
    };
    let script = |path: &str| files::has_suffix(path, &[".js", ".mjs", ".cjs", ".html", ".htm"]);
    let path = match system {
        System::Linux => linux_code_path(&root),
        _ => {
            let path = [own, "CodePath"].into_iter().map(|key| root.string(key)).find(|path| !path.is_empty()).unwrap_or_default();
            let foreign = script(&path) || files::has_suffix(&path, &[".exe"]) != (system == System::Windows);
            if foreign { String::new() } else { path }
        }
    };
    if !path.is_empty() {
        manifest.kind = PluginKind::Native;
        return with_code_path(manifest, &path);
    }
    // The per-system paths may still point at a script that runs anywhere.
    for key in [own, "CodePath", "CodePathWin", "CodePathMac"] {
        let path = root.string(key);
        if files::has_suffix(&path, &[".js", ".mjs", ".cjs"]) {
            manifest.kind = PluginKind::Node;
        } else if files::has_suffix(&path, &[".html", ".htm"]) {
            manifest.kind = PluginKind::Html;
        } else {
            continue;
        }
        return with_code_path(manifest, &path);
    }
    Err(Problem { error: ManifestError::WindowsOnly, detail: "No script or program for this system in CodePath".to_owned(), manifest })
}

/// The programs whose start and end the plugin wants to know. Elgato lists them by system; the
/// names for Windows are often those here as well.
fn apps(json: &Object) -> Vec<String> {
    let mut apps: Vec<String> = Vec::new();
    let lists = json.object("ApplicationsToMonitor").into_iter().flat_map(Object::values).filter_map(Value::as_array);
    for app in lists.flatten().filter_map(Value::as_str).filter(|app| !app.trim().is_empty()) {
        if !apps.iter().any(|known| known == app) {
            apps.push(app.to_owned());
        }
    }
    apps
}

/// @p folder is the *.sdPlugin folder.
pub fn load(folder: &Path) -> Result<Manifest, Problem> {
    let text = fs::read(folder.join("manifest.json")).map_err(|error| problem(ManifestError::Missing, error.to_string()))?;
    let name = folder.file_name().map(|name| name.to_string_lossy().into_owned()).unwrap_or_default();
    let mut manifest = parse(&text, files::strip_suffix(&name, ".sdPlugin").unwrap_or(&name))?;
    if let Ok(apps) = fs::read(folder.join(deckapp::FILE)) {
        deckapp::mark(&mut manifest.actions, &json::parse_object(&apps));
    }
    Ok(manifest)
}

/// Replaces names and tooltips with those of a translation file, such as de.json.
pub fn translate(manifest: &mut Manifest, text: &[u8]) {
    fn replace(target: &mut String, from: &dyn Lenient, key: &str) {
        if let Some(translated) = from.member(key).and_then(Value::as_str).filter(|text| !text.is_empty()) {
            translated.clone_into(target);
        }
    }
    let root = json::parse_object(text);
    let own_category = manifest.category != manifest.name;
    replace(&mut manifest.name, &root, "Name");
    replace(&mut manifest.description, &root, "Description");
    if own_category || root.contains_key("Category") {
        replace(&mut manifest.category, &root, "Category");
    } else {
        manifest.category.clone_from(&manifest.name);
    }
    for action in &mut manifest.actions {
        let Some(texts) = root.object(&action.uuid) else {
            continue;
        };
        replace(&mut action.name, texts, "Name");
        replace(&mut action.tooltip, texts, "Tooltip");
        for (state, texts) in action.states.iter_mut().zip(texts.list("States")) {
            replace(&mut state.name, texts, "Name");
            replace(&mut state.title, texts, "Title");
        }
    }
}

impl Manifest {
    pub fn action(&self, uuid: &str) -> Option<&Action> {
        find_action(&self.actions, uuid)
    }

    pub fn is_multi_state(&self, action: &str) -> bool {
        self.action(action).is_some_and(|action| action.states.len() > 1)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn takes_the_program_for_the_system() {
        let code = |system, paths: &str| {
            let text = format!(r#"{{"UUID":"a","Name":"A","Actions":[{{"UUID":"a.b","Name":"B"}}],{paths}}}"#);
            parse_for(system, text.as_bytes(), "").map(|manifest| manifest.code_path).ok()
        };
        let own = r#""CodePath":"p.exe","CodePathMac":"p","CodePathLin":"bin/p""#;
        let found = [System::Linux, System::Windows, System::Mac].map(|system| code(system, own));
        assert_eq!(found, [Some("bin/p".into()), Some("p.exe".into()), Some("p".into())]);
        for system in [System::Linux, System::Windows, System::Mac] {
            assert_eq!(code(system, r#""CodePath":"a.js""#), Some("a.js".into()));
            assert_eq!(code(system, r#""CodePathMac":"a.html""#), Some("a.html".into()));
        }
        assert_eq!(code(System::Mac, r#""CodePath":"p.exe""#), None);
        assert_eq!(code(System::Windows, r#""CodePathMac":"p""#), None);
        assert_eq!(code(System::Windows, r#""CodePathWin":"../p.exe""#), None);
        assert_eq!(code(System::Windows, r#""CodePath":"a.js","CodePathWin":"p.exe""#), Some("p.exe".into()));
    }
}
