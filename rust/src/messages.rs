// SPDX-License-Identifier: GPL-3.0-or-later
//! The messages of the Stream Deck plugin protocol. See docs/protocol.md.

use serde_json::{Value, json};

use crate::color;
use crate::deckapp;
use crate::json::Object;
use crate::manifest::Manifest;
use crate::model::{self, Device, Event, Style};
use crate::system;

/// Plugins switch features on and off by the version of Elgato's app they think they talk to.
const EMULATED_VERSION: &str = "7.1.0.0";

/// What plugins are told about the desktop.
#[derive(Clone, Debug, Default)]
pub struct Desktop {
    pub language: String,
    /// "#rrggbb"
    pub accent: String,
}

/// The language to ask plugins for, one of those they can be translated to. @p wanted are
/// languages like "de_AT", the best first.
pub fn language(wanted: &[String]) -> &'static str {
    for language in wanted {
        if language.starts_with("zh_Hant") || language == "zh_TW" {
            return "zh_TW";
        }
        match language.split('_').next().unwrap_or_default() {
            "zh" => return "zh_CN",
            short => {
                if let Some(known) = ["de", "en", "es", "fr", "ja", "ko"].into_iter().find(|known| *known == short) {
                    return known;
                }
            }
        }
    }
    "en"
}

fn device_info(device: &Device) -> Value {
    json!({"name": device.name, "size": {"columns": device.columns, "rows": device.rows}, "type": device.kind})
}

/// The -info argument of plugins and settings pages.
pub fn info(manifest: &Manifest, devices: &[Device], desktop: &Desktop) -> Value {
    let devices: Vec<Value> = devices
        .iter()
        .map(|device| {
            let mut info = device_info(device);
            if let Some(info) = info.as_object_mut() {
                info.insert("id".to_owned(), json!(device.id));
            }
            info
        })
        .collect();
    json!({
        "application": {
            "font": "sans-serif",
            "language": desktop.language,
            "platform": system::CURRENT.name(),
            "platformVersion": system::version(),
            "version": EMULATED_VERSION,
        },
        "colors": {
            "buttonMouseOverBackgroundColor": "#464646FF",
            "buttonPressedBackgroundColor": "#303030FF",
            "buttonPressedBorderColor": "#646464FF",
            "buttonPressedTextColor": "#969696FF",
            "highlightColor": format!("{}FF", desktop.accent.to_uppercase()),
        },
        "deckApps": {"version": deckapp::VERSION, "minor": deckapp::MINOR},
        "devicePixelRatio": 2,
        "devices": devices,
        "plugin": {"uuid": manifest.uuid, "version": manifest.version},
    })
}

pub fn device_did_connect(device: &Device) -> Value {
    json!({"event": "deviceDidConnect", "device": device.id, "deviceInfo": device_info(device)})
}

pub fn application(launched: bool, name: &str) -> Value {
    json!({"event": if launched { "applicationDidLaunch" } else { "applicationDidTerminate" }, "payload": {"application": name}})
}

pub fn device_did_disconnect(id: &str) -> Value {
    json!({"event": "deviceDidDisconnect", "device": id})
}

/// An event about a key that carries nothing but its identity.
pub fn plain_event(name: &str, event: &Event) -> Value {
    json!({"event": name, "action": event.action, "context": event.context, "device": event.device})
}

/// The same with @p payload, if there is any.
pub fn forward(name: &str, event: &Event, payload: Option<&Value>) -> Value {
    let mut message = plain_event(name, event);
    if let (Some(message), Some(payload)) = (message.as_object_mut(), payload) {
        message.insert("payload".to_owned(), payload.clone());
    }
    message
}

fn key_payload(event: &Event, multi_state: bool) -> Object {
    let object = |text: &str| crate::json::parse_object(text.as_bytes());
    let payload = json!({
        "controller": if event.is_dial { "Encoder" } else { "Keypad" },
        "isInMultiAction": event.in_multi,
        "resources": object(&event.resources),
        "settings": object(&event.settings),
    });
    let mut payload = match payload {
        Value::Object(payload) => payload,
        _ => Object::new(),
    };
    if !event.in_multi {
        payload.insert("coordinates".to_owned(), json!({"column": event.column, "row": event.row}));
    }
    if multi_state {
        payload.insert("state".to_owned(), json!(event.state));
    }
    payload
}

/// Pressing a dial has a name of its own.
fn event_name<'a>(name: &'a str, event: &Event) -> &'a str {
    match name {
        "keyDown" if event.is_dial => "dialDown",
        "keyUp" if event.is_dial => "dialUp",
        _ => name,
    }
}

/// @p event is on a dial that was turned.
pub fn dial_rotate(event: &Event, multi_state: bool, ticks: i32, pressed: bool) -> Value {
    let mut payload = key_payload(event, multi_state);
    payload.insert("ticks".to_owned(), ticks.into());
    payload.insert("pressed".to_owned(), pressed.into());
    forward("dialRotate", event, Some(&Value::Object(payload)))
}

/// The strip above the dial of @p event was touched.
pub fn touch_tap(event: &Event, multi_state: bool, hold: bool, x: i32, y: i32) -> Value {
    let mut payload = key_payload(event, multi_state);
    payload.insert("hold".to_owned(), hold.into());
    payload.insert("tapPos".to_owned(), json!([x, y]));
    forward("touchTap", event, Some(&Value::Object(payload)))
}

/// An event about a key. @p multi_state: whether the action has more than one state. A request
/// of the plugin gets its @p id back.
pub fn key_event(name: &str, event: &Event, multi_state: bool, id: &str) -> Value {
    let mut payload = key_payload(event, multi_state);
    if event.in_multi && matches!(name, "keyDown" | "keyUp") {
        payload.insert("userDesiredState".to_owned(), json!(event.state));
    }
    let mut message = forward(event_name(name, event), event, Some(&Value::Object(payload)));
    with_id(&mut message, id);
    message
}

/// The user opened a deck app, which has room for so many keys at once.
pub fn deck_app_did_open(event: &Event, multi_state: bool, columns: i32, rows: i32, right: bool) -> Value {
    let mut payload = key_payload(event, multi_state);
    payload.insert("version".to_owned(), deckapp::VERSION.into());
    payload.insert("size".to_owned(), json!({"columns": columns, "rows": rows}));
    payload.insert("navigation".to_owned(), if right { "right" } else { "left" }.into());
    forward("deckAppDidOpen", event, Some(&Value::Object(payload)))
}

pub fn with_id(message: &mut Value, id: &str) {
    if let (Some(message), false) = (message.as_object_mut(), id.is_empty()) {
        message.insert("id".to_owned(), json!(id));
    }
}

fn font_style(style: &Style) -> &'static str {
    match (style.bold, style.italic) {
        (true, true) => "Bold Italic",
        (true, false) => "Bold",
        (false, true) => "Italic",
        (false, false) => "Regular",
    }
}

pub fn title_parameters_did_change(event: &Event, multi_state: bool) -> Value {
    let mut payload = key_payload(event, multi_state);
    payload.insert("title".to_owned(), json!(event.title));
    payload.insert(
        "titleParameters".to_owned(),
        json!({
            "fontFamily": event.style.family,
            "fontSize": event.style.size,
            "fontStyle": font_style(&event.style),
            "fontUnderline": event.style.underline,
            "showTitle": event.style.visible,
            "titleAlignment": model::alignment_name(event.style.alignment),
            "titleColor": color::name(event.style.color),
        }),
    );
    forward("titleParametersDidChange", event, Some(&Value::Object(payload)))
}

pub fn did_receive_global_settings(settings: &Object) -> Value {
    json!({"event": "didReceiveGlobalSettings", "payload": {"settings": settings}})
}

/// Reads streamdeck://plugins/message/<plugin>/<url>. Returns the plugin and what follows.
pub fn parse_deep_link(url: &str) -> Option<(&str, &str)> {
    const PREFIX: &str = "streamdeck://plugins/message/";
    let (start, rest) = url.split_at_checked(PREFIX.len())?;
    if !start.eq_ignore_ascii_case(PREFIX) {
        return None;
    }
    let (plugin, rest) = rest.split_at_checked(rest.find(['/', '?', '#']).unwrap_or(rest.len()))?;
    (!plugin.is_empty()).then(|| (plugin, rest.strip_prefix('/').unwrap_or(rest)))
}
