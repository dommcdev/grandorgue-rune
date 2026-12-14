//! MIDI: which keyboards play, and which manual each plays.

use rune::{row, text, El};
use rune_kit::{Button, ButtonVariant, Kit, Switch};
use serde_json::{json, Value};

use super::rows::{self, row_of, row_sub};
use super::{refresh_manuals, refresh_midi, Group, Page, Row};
use crate::app::State;
use crate::names;
use crate::ui::style;

const KEYBOARD_WORDS: &str =
    "keyboard keyboards midi device controller input usb connect detect test";

/// A manual of the loaded organ and what plays it.
#[derive(Clone, Debug)]
pub struct Manual {
    pub id: i64,
    pub name: String,
    /// "Keystation 61 MK3, channel 1", or "Not set"
    pub summary: String,
    pub is_set: bool,
}

/// What plays a manual, in a few words.
fn summary(object: &Value) -> (String, bool) {
    let receiver = &object["receiver"];
    let devices = receiver["devices"].as_array().cloned().unwrap_or_default();
    let events: Vec<&Value> = receiver["events"]
        .as_array()
        .into_iter()
        .flatten()
        .filter(|e| e["type"].as_i64().unwrap_or(0) != 0)
        .collect();
    let Some(first) = events.first() else {
        return ("Not set".into(), false);
    };
    let id = first["deviceId"].as_i64().unwrap_or(0);
    let device = if id == 0 {
        "Any keyboard".to_owned()
    } else {
        devices
            .iter()
            .find(|d| d["id"].as_i64() == Some(id))
            .and_then(|d| d["name"].as_str())
            .map(names::short_name)
            .unwrap_or_else(|| "A keyboard".into())
    };
    let channel = match first["channel"].as_i64().unwrap_or(-1) {
        -1 => "any channel".to_owned(),
        c => format!("channel {c}"),
    };
    let more = match events.len() {
        1 => String::new(),
        n => format!(" and {} more", n - 1),
    };
    (format!("{device}, {channel}{more}"), true)
}

/// The loaded organ's manuals (without GrandOrgue's own coupling manuals).
pub fn read_manuals(s: &mut State) -> Option<Vec<Manual>> {
    s.es.organ.as_ref()?;
    let objects = s.call(json!({"cmd": "midiObjects"}));
    let mut manuals = Vec::new();
    for o in objects["objects"].as_array().into_iter().flatten() {
        let name = o["name"].as_str().unwrap_or("");
        if o["type"].as_str() != Some("Manual") || name.starts_with("Coupling manual") {
            continue;
        }
        let id = o["id"].as_i64().unwrap_or(-1);
        let (summary, is_set) = summary(&s.call(json!({"cmd": "midiObject", "id": id})));
        manuals.push(Manual {
            id,
            name: name.to_owned(),
            summary,
            is_set,
        });
    }
    Some(manuals)
}

/// Waits for a key on the keyboard that should play a manual.
pub fn start_learning(s: &mut State, id: i64) {
    stop_learning(s);
    s.settings.learning = Some(id);
    s.act(json!({
        "cmd": "midiLearn",
        "id": id,
        "events": [{"deviceId": 0, "type": 0, "channel": -1}],
        "index": 0,
        "advanced": false,
    }));
}

pub fn stop_learning(s: &mut State) {
    if s.settings.learning.take().is_some() {
        s.post(json!({"cmd": "midiLearnStop"}));
    }
}

/// The engine heard the key: the manual now plays from that keyboard.
pub fn on_learn_event(s: &mut State, ev: &Value) {
    let id = ev["id"].as_i64();
    if id.is_none() || id != s.settings.learning {
        return;
    }
    let Some(events) = ev.get("events") else {
        return;
    };
    let id = id.unwrap_or(-1);
    s.settings.learning = None;
    s.act(json!({"cmd": "setMidiObject", "id": id, "receiver": {"events": events}}));
    refresh_manuals(s);
    if let Some(m) = s
        .settings
        .manuals
        .as_ref()
        .and_then(|ms| ms.iter().find(|m| m.id == id))
    {
        let text = format!("{} plays from {}", m.name, m.summary);
        s.notify("info", text);
    }
}

/// The input ports of one device, however many systems reach it.
struct Keyboard {
    keys: Vec<String>,
    name: String,
    variants: Vec<Value>,
}

impl Keyboard {
    fn enabled(&self) -> usize {
        self.variants
            .iter()
            .filter(|v| v["enabled"].as_bool().unwrap_or(false))
            .count()
    }

    fn connected(&self) -> bool {
        self.variants.iter().any(|v| v["connected"].as_bool().unwrap_or(false))
    }

    fn is_virtual(&self) -> bool {
        self.variants.iter().any(|v| names::is_virtual(logical(v)) || names::is_virtual(physical(v)))
    }

    fn is_main(&self) -> bool {
        self.variants.iter().all(|v| names::is_main_port(logical(v)))
    }

    /// Shown among the keyboards (not under Advanced).
    fn is_keyboard(&self) -> bool {
        self.connected() && !self.is_virtual() && self.is_main()
    }

    fn is_lit(&self, s: &State) -> bool {
        self.variants.iter().any(|v| s.settings.is_lit(logical(v), s.now))
    }

    /// The port to use: ALSA's own when there is one (PipeWire's JACK bridge adds a hop).
    fn preferred(&self) -> Option<&Value> {
        self.variants
            .iter()
            .filter(|v| v["connected"].as_bool().unwrap_or(false))
            .min_by_key(|v| if v["api"].as_str() == Some("alsa") { 0 } else { 1 })
    }
}

fn logical(v: &Value) -> &str {
    v["logical"]
        .as_str()
        .filter(|l| !l.is_empty())
        .or_else(|| v["physical"].as_str())
        .unwrap_or("")
}

fn physical(v: &Value) -> &str {
    v["physical"].as_str().unwrap_or("")
}

/// The input ports, grouped into devices: two ports known by a common name are one device.
fn keyboards(s: &State) -> Vec<Keyboard> {
    let mut out: Vec<Keyboard> = Vec::new();
    let inputs = s.settings.midi.as_ref().map(|m| m["inputs"].clone()).unwrap_or(Value::Null);
    for v in inputs.as_array().into_iter().flatten() {
        let keys = names::keys(logical(v), physical(v));
        let name = names::display(logical(v), physical(v));
        match out.iter_mut().find(|kb| kb.keys.iter().any(|k| keys.contains(k))) {
            Some(kb) => {
                kb.keys.extend(keys);
                if name.len() > kb.name.len() {
                    kb.name = name;
                }
                kb.variants.push(v.clone());
            }
            None => out.push(Keyboard {
                keys,
                name,
                variants: vec![v.clone()],
            }),
        }
    }
    out.sort_by(|a, b| a.name.cmp(&b.name));
    out
}

fn set_device(s: &mut State, v: &Value, input: bool, enabled: bool) {
    s.act(json!({
        "cmd": "setMidiDevice",
        "input": input,
        "physical": v["physical"],
        "logical": v["logical"],
        "port": v["port"],
        "api": v["api"],
        "enabled": enabled,
    }));
}

/// Turns a keyboard on through one port only (two would play every note twice), or off.
fn set_keyboard(s: &mut State, key: &str, on: bool) {
    let Some(kb) = keyboards(s).into_iter().find(|kb| kb.keys.iter().any(|k| k == key)) else {
        return;
    };
    let keep = if on { kb.preferred().cloned() } else { None };
    for v in &kb.variants {
        let enable = keep
            .as_ref()
            .is_some_and(|k| k["physical"] == v["physical"]);
        if enable != v["enabled"].as_bool().unwrap_or(false) {
            set_device(s, v, true, enable);
        }
    }
    refresh_midi(s);
    s.refresh_state();
}

fn light(k: &Kit, on: bool) -> El {
    style::dot(
        if on {
            k.c.text_accent
        } else {
            k.c.surface_hover
        },
        10.0,
    )
}

fn keyboards_group(s: &State, k: &Kit) -> Group {
    let shown: Vec<Keyboard> = keyboards(s)
        .into_iter()
        .filter(Keyboard::is_keyboard)
        .collect();
    let mut rows = Vec::new();
    for kb in &shown {
        let on = kb.enabled() > 0;
        let key = kb.keys.first().cloned().unwrap_or_default();
        let switch = Switch::new(on)
            .label(kb.name.clone())
            .hide_label()
            .on_toggle(move |s: &mut State| set_keyboard(s, &key, !on))
            .build(k);
        let lit = kb.is_lit(s);
        let label = row()
            .gap(12.0)
            .center_y()
            .grow(1.0)
            .min_w(0.0)
            .child(light(k, lit))
            .child(
                text(kb.name.clone())
                    .font(k.ty.body)
                    .color(k.c.text_base)
                    .truncate(),
            );
        let mut line = row()
            .w_full()
            .min_h(48.0)
            .px(16.0)
            .py(8.0)
            .gap(16.0)
            .center_y()
            .child(label);
        if kb.enabled() > 1 {
            let key = kb.keys.first().cloned().unwrap_or_default();
            line = line.child(
                row()
                    .gap(4.0)
                    .center_y()
                    .child(text("On twice").font(k.ty.ui).color(k.c.warning.icon))
                    .child(
                        Button::new("Fix")
                            .variant(ButtonVariant::Ghost)
                            .help("This keyboard is on through two MIDI systems, so every note arrives twice")
                            .on_press(move |s: &mut State| set_keyboard(s, &key, true))
                            .build(k),
                    ),
            );
        }
        rows.push(Row {
            words: format!("{} {KEYBOARD_WORDS}", kb.name),
            el: line.child(switch),
        });
    }
    if shown.is_empty() {
        rows.push(row_of(
            k,
            "No keyboard found",
            Button::new("Look again")
                .variant(ButtonVariant::Outline)
                .on_press(|s: &mut State| refresh_midi(s))
                .build(k),
            KEYBOARD_WORDS,
        ));
    }
    let hint = if shown.is_empty() {
        "Connect a MIDI keyboard; it appears here."
    } else if s.es.sound.open {
        "Press a key: its light should flash."
    } else {
        "Keyboards light up once the sound is working."
    };
    Group::new("Keyboards", rows).hint(style::hint(k, hint))
}

fn manuals_group(s: &State, k: &Kit) -> Option<Group> {
    let manuals = s.settings.manuals.as_ref()?;
    if manuals.is_empty() {
        return None;
    }
    let mut rows = Vec::new();
    for m in manuals {
        let id = m.id;
        let control = if s.settings.learning == Some(id) {
            row()
                .gap(8.0)
                .center_y()
                .child(
                    text("Press a key…")
                        .font(k.ty.ui_medium)
                        .color(k.c.text_accent),
                )
                .child(
                    Button::new("Cancel")
                        .variant(ButtonVariant::Ghost)
                        .on_press(|s: &mut State| stop_learning(s))
                        .build(k),
                )
        } else {
            Button::new("Choose keyboard")
                .variant(if m.is_set {
                    ButtonVariant::Ghost
                } else {
                    ButtonVariant::Outline
                })
                .disabled(!s.es.sound.open)
                .on_press(move |s: &mut State| start_learning(s, id))
                .build(k)
                .key(format!("choose-{id}"))
        };
        rows.push(row_sub(
            k,
            &m.name,
            &m.summary,
            control,
            "manual assign keyboard listen learn channel play",
        ));
    }
    Some(Group::new("Manuals", rows).hint(style::hint(
        k,
        "Press Choose keyboard, then any key on the keyboard that should play that manual.",
    )))
}

fn device_row(s: &State, k: &Kit, v: &Value, input: bool) -> Row {
    let name = logical(v).to_owned();
    let on = v["enabled"].as_bool().unwrap_or(false);
    let connected = v["connected"].as_bool().unwrap_or(false);
    let device = v.clone();
    let switch = Switch::new(on)
        .label(name.clone())
        .hide_label()
        .on_toggle(move |s: &mut State| {
            set_device(s, &device, input, !on);
            refresh_midi(s);
            s.refresh_state();
        })
        .build(k);
    let _ = s;
    if connected {
        row_of(k, &name, switch, "midi port")
    } else {
        row_sub(k, &name, "Not connected", switch, "midi port disconnected")
    }
}

fn advanced(s: &State, k: &Kit, layer: &mut Vec<El>) -> Vec<Group> {
    let mut out = Vec::new();
    let others: Vec<Value> = keyboards(s)
        .into_iter()
        // what isn't a keyboard, and each port of keyboards reached two ways
        .filter(|kb| !kb.is_keyboard() || kb.variants.len() > 1)
        .flat_map(|kb| kb.variants)
        .collect();
    if !others.is_empty() {
        out.push(Group::new(
            "All MIDI inputs",
            others.iter().map(|v| device_row(s, k, v, true)).collect(),
        ));
    }
    let outputs: Vec<Value> = s
        .settings
        .midi
        .as_ref()
        .and_then(|m| m["outputs"].as_array().cloned())
        .unwrap_or_default();
    if !outputs.is_empty() {
        out.push(Group::new(
            "MIDI outputs",
            outputs.iter().map(|v| device_row(s, k, v, false)).collect(),
        ));
    }

    let mut recorder = vec![(json!(""), "None".to_owned())];
    recorder.extend(
        outputs
            .iter()
            .map(|v| (json!(logical(v)), logical(v).to_owned())),
    );
    let mappings: Vec<(Value, String)> = [
        ("pedalFirst", "Pedal first"),
        ("pedalLast", "Pedal last"),
        ("inputNumber", "The organ's MIDI input numbers"),
    ]
    .iter()
    .map(|(v, l)| (json!(v), l.to_string()))
    .collect();
    out.push(Group::new(
        "Recording and playback",
        vec![
            row_of(
                k,
                "Send recordings to",
                rows::choice(s, k, layer, "midiRecorderOutput", &recorder, 240.0),
                "midi recorder output",
            ),
            row_of(
                k,
                "Ask how to map MIDI files",
                rows::toggle(s, k, "askMidiChannelMapping", "Ask how to map MIDI files"),
                "midi file player channel mapping",
            ),
            row_of(
                k,
                "MIDI file channels",
                rows::choice(
                    s,
                    k,
                    layer,
                    "midiMappingWithoutInputNumber",
                    &mappings[..2],
                    240.0,
                ),
                "midi file player channel mapping",
            ),
        ],
    ));

    let monitor = s.es.midi.monitor;
    out.push(Group::new(
        "Options",
        vec![
            row_of(
                k,
                "Turn on new keyboards",
                rows::toggle(s, k, "midiAutoAdd", "Turn on new keyboards"),
                "auto enable plug detect",
            ),
            row_of(
                k,
                "Show these settings when no keyboard is on",
                rows::toggle(
                    s,
                    k,
                    "midiCheckOnStart",
                    "Show these settings when no keyboard is on",
                ),
                "start-up check",
            ),
            row_of(
                k,
                "Log incoming MIDI",
                Switch::new(monitor)
                    .label("Log incoming MIDI")
                    .hide_label()
                    .on_toggle(move |s: &mut State| {
                        s.es.midi.monitor = !monitor;
                        s.post(json!({"cmd": "midiMonitor", "value": !monitor}));
                    })
                    .build(k),
                "monitor debug events",
            ),
        ],
    ));
    out
}

pub fn page(s: &State, k: &Kit, layer: &mut Vec<El>) -> Page {
    let mut groups = vec![keyboards_group(s, k)];
    groups.extend(manuals_group(s, k));
    Page {
        notices: Vec::new(),
        groups,
        advanced: advanced(s, k, layer),
    }
}

/// The keyboard part of the first-run setup.
pub fn essentials(s: &State, k: &Kit) -> Vec<Group> {
    let mut groups = vec![keyboards_group(s, k)];
    groups.extend(manuals_group(s, k));
    groups
}
