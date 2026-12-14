//! The program settings, as a tab: sections down the side, a search across all of them, and
//! changes that apply at once.

use std::collections::HashMap;

use rune::{col, el, row, text, text_input, Cx, El, ScrollSpec, TextEdit, Tx};
use rune_kit::{
    Button, ButtonVariant, Callout, CalloutVariant, ControlSize, IconButton, IconButtonVariant,
    Kit, Select, SelectOption, SelectState, Switch,
};
use serde_json::{json, Map, Value};

use crate::app::State;
use crate::engine::Engine;
use crate::icons;
use crate::ui::style;
use crate::workspace::Tab;

pub const SECTIONS: &[(&str, &str, &rune::Icon)] = &[
    ("general", "General", &icons::SETTINGS),
    ("audio", "Audio", &icons::SPEAKER),
    ("midi", "MIDI", &icons::KEYBOARD),
    ("engine", "Sound engine", &icons::GAUGE),
    ("loading", "Sample loading", &icons::PACKAGE),
    ("reverb", "Reverb", &icons::AUDIO_FILE),
    ("metronome", "Metronome", &icons::MUSIC),
    ("paths", "Folders", &icons::FOLDER_OPEN),
];

#[derive(Default)]
pub struct SettingsUi {
    pub section: String,
    pub values: Map<String, Value>,
    pub audio: Value,
    pub cpus: u32,
    pub loaded: bool,
    /// The audio devices found the last time they were looked for
    pub devices: Option<Vec<Value>>,
    pub midi: Option<Value>,
    pub need_reload: bool,
    pub pickers: HashMap<String, SelectState>,
    pub filter: TextEdit,
    /// The MIDI device whose details show
    pub expanded: Option<String>,
    pub new_group: TextEdit,
}

impl SettingsUi {
    pub fn ensure_loaded(&mut self, engine: Option<&Engine>) {
        if self.section.is_empty() {
            self.section = "general".into();
        }
        if let Some(e) = engine {
            if !self.loaded {
                self.reload(e);
            }
        }
    }

    pub fn reload(&mut self, engine: &Engine) {
        let answer = engine.call(json!({"cmd": "settings"}));
        if let Some(values) = answer.get("values").and_then(Value::as_object) {
            self.values = values.clone();
            self.audio = answer["audio"].clone();
            self.cpus = answer["cpus"].as_u64().unwrap_or(4) as u32;
            self.loaded = true;
        }
    }

    fn get(&self, key: &str) -> &Value {
        self.values.get(key).unwrap_or(&Value::Null)
    }
}

/// Opens the settings at a section ("audio", "midi", ...).
pub fn open(s: &mut State, section: &str, tx: &mut Tx) {
    s.settings.section = section.into();
    s.settings.loaded = false;
    s.open_tab(Tab::Settings, tx);
    if section == "midi" {
        refresh_midi(s);
    }
    if section == "audio" && s.settings.devices.is_none() {
        refresh_devices(s);
    }
}

fn refresh_midi(s: &mut State) {
    s.settings.midi = Some(s.call(json!({"cmd": "midiDevices"})));
}

/// Looks for audio devices (the audio pauses a moment while it does).
fn refresh_devices(s: &mut State) {
    let answer = s.call(json!({"cmd": "audioDevices", "wait": true}));
    s.settings.devices = answer.get("devices").and_then(Value::as_array).cloned();
}

/// Changes one setting.
fn set(s: &mut State, key: &str, value: Value) {
    s.settings.values.insert(key.into(), value.clone());
    let answer = s.act(json!({"cmd": "setSettings", "values": {key: value}}));
    if answer["needReload"].as_bool().unwrap_or(false) {
        s.settings.need_reload = true;
    }
    s.refresh_state();
}

type Row = (String, El);

fn row_of(k: &Kit, label: &str, description: &str, control: El) -> Row {
    (
        format!("{label} {description}"),
        style::setting(k, label, description, control),
    )
}

fn toggle(s: &State, k: &Kit, key: &'static str, label: &str, description: &str) -> Row {
    let on = s.settings.get(key).as_bool().unwrap_or(false);
    let control = Switch::new(on)
        .label(label.to_owned())
        .hide_label()
        .on_toggle(move |s: &mut State| set(s, key, json!(!on)))
        .build(k);
    row_of(k, label, description, control)
}

fn choice(
    s: &State,
    k: &Kit,
    layer: &mut Vec<El>,
    key: &'static str,
    label: &str,
    description: &str,
    options: &[(Value, String)],
) -> Row {
    let current = s.settings.get(key).clone();
    let opts: Vec<SelectOption> = options
        .iter()
        .map(|(v, l)| SelectOption::new(v.to_string(), l.clone()))
        .collect();
    let values: Vec<Value> = options.iter().map(|(v, _)| v.clone()).collect();
    let picker = format!("setting-{key}");
    let state = s.settings.pickers.get(&picker).cloned().unwrap_or_default();
    let control = Select::options(picker.clone(), &opts)
        .current(Some(&current.to_string()))
        .open_state(&state, move |s: &mut State| {
            s.settings.pickers.entry(picker.clone()).or_default()
        })
        .width(220.0)
        .max_height(360.0)
        .on_choose(move |s: &mut State, id: &str, _tx: &mut Tx| {
            if let Some(v) = values.iter().find(|v| v.to_string() == id) {
                set(s, key, v.clone());
            }
        })
        .build(k, layer);
    row_of(k, label, description, control)
}

fn number(
    s: &State,
    k: &Kit,
    key: &'static str,
    label: &str,
    description: &str,
    min: i64,
    max: i64,
    step: i64,
    unit: &str,
) -> Row {
    let v = s.settings.get(key).as_f64().unwrap_or(0.0).round() as i64;
    let button = |glyph: &'static rune::Icon, to: i64| {
        IconButton::new(glyph)
            .control_size(ControlSize::Small)
            .variant(IconButtonVariant::Outline)
            .disabled(to == v)
            .on_press(move |s: &mut State| set(s, key, json!(to)))
            .build(k)
    };
    let shown = if unit.is_empty() {
        v.to_string()
    } else {
        format!("{v} {unit}")
    };
    let control = row()
        .gap(6.0)
        .center_y()
        .child(button(&icons::MINUS, (v - step).max(min)))
        .child(
            text(shown)
                .font(k.ty.ui_medium)
                .color(k.c.text_base)
                .min_w(76.0)
                .align(rune::Align::Center),
        )
        .child(button(&icons::PLUS, (v + step).min(max)));
    row_of(k, label, description, control)
}

fn path(
    s: &State,
    k: &Kit,
    key: &'static str,
    label: &str,
    description: &str,
    folder: bool,
    filters: &'static [&'static str],
) -> Row {
    let current = s.settings.get(key).as_str().unwrap_or("").to_owned();
    let shown = if current.is_empty() {
        "None".to_owned()
    } else {
        current.clone()
    };
    let title = label.to_owned();
    let choose = Button::new(if folder { "Change…" } else { "Choose…" })
        .control_size(ControlSize::Small)
        .variant(ButtonVariant::Outline)
        .on_press(move |_: &mut State, tx: &mut Tx| {
            let start = std::path::PathBuf::from(&current);
            let dir = if folder {
                Some(start.clone())
            } else {
                start.parent().map(|p| p.to_path_buf())
            };
            let mut options = rune::FileDialogOptions {
                title: title.clone(),
                directory: dir,
                ..Default::default()
            };
            if !filters.is_empty() {
                options = options.filter("Files", filters);
            }
            let answer = move |s: &mut State, result: rune::FileDialogResult, _tx: &mut Tx| {
                if let Ok(Some(p)) = result {
                    set(s, key, json!(p.to_string_lossy()));
                }
            };
            if folder {
                tx.open_folder(options, answer)
            } else {
                tx.open_file(options, answer)
            }
        })
        .build(k);
    let control = row()
        .gap(10.0)
        .center_y()
        .shrink()
        .min_w(0.0)
        .child(
            text(shown)
                .font(k.ty.text_small)
                .color(k.c.text_muted)
                .truncate_middle()
                .max_w(300.0),
        )
        .child(choose);
    row_of(k, label, description, control)
}

fn opts(list: &[(i64, &str)]) -> Vec<(Value, String)> {
    list.iter()
        .map(|(v, l)| (json!(v), l.to_string()))
        .collect()
}

fn general(s: &State, k: &Kit, layer: &mut Vec<El>) -> Vec<(String, Vec<Row>)> {
    let load = [
        ("last", "The last organ played"),
        ("first", "The first organ in the library"),
        ("none", "No organ"),
    ]
    .iter()
    .map(|(v, l)| (json!(v), l.to_string()))
    .collect::<Vec<_>>();
    let presets: Vec<(Value, String)> = (0..=10)
        .map(|i| {
            (
                json!(i),
                if i == 0 {
                    "Standard".into()
                } else {
                    format!("Preset {i}")
                },
            )
        })
        .collect();
    vec![
        (
            "Start-up".into(),
            vec![
                choice(
                    s,
                    k,
                    layer,
                    "loadLastFile",
                    "Organ at start-up",
                    "Which organ GrandOrgue loads when it opens",
                    &load,
                ),
                toggle(
                    s,
                    k,
                    "midiCheckOnStart",
                    "Check for MIDI input at start-up",
                    "Open these settings when no MIDI keyboard is enabled",
                ),
            ],
        ),
        (
            "Organs".into(),
            vec![
                number(
                    s,
                    k,
                    "volume",
                    "Volume of a newly loaded organ",
                    "Each organ then keeps its own volume",
                    -60,
                    20,
                    1,
                    "dB",
                ),
                number(
                    s,
                    k,
                    "transpose",
                    "Transpose",
                    "Semitones every organ sounds above or below its pitch",
                    -11,
                    11,
                    1,
                    "",
                ),
                choice(
                    s,
                    k,
                    layer,
                    "preset",
                    "Settings preset",
                    "Keep several independent sets of combinations and voicing per organ",
                    &presets,
                ),
            ],
        ),
    ]
}

fn audio(s: &State, k: &Kit, layer: &mut Vec<El>) -> Vec<(String, Vec<Row>)> {
    let audio = &s.settings.audio;
    let device = audio["devices"].get(0).cloned().unwrap_or(Value::Null);
    let current = device["name"].as_str().unwrap_or("").to_owned();
    let devices = s.settings.devices.clone().unwrap_or_default();
    let mut options = vec![SelectOption::new("", "System default")];
    for d in &devices {
        let name = d["name"].as_str().unwrap_or("");
        let detail = format!("{} channels", d["channels"].as_u64().unwrap_or(0));
        options.push(SelectOption::new(name.to_owned(), name.to_owned()).detail(detail));
    }
    let known = current.is_empty()
        || devices.iter().any(|d| {
            d["name"].as_str() == Some(&current) || d["logicalName"].as_str() == Some(&current)
        });
    if !known {
        options.push(SelectOption::new(
            current.clone(),
            format!("{current} (not found)"),
        ));
    }
    let shown = devices
        .iter()
        .find(|d| d["logicalName"].as_str() == Some(&current))
        .and_then(|d| d["name"].as_str())
        .unwrap_or(&current)
        .to_owned();
    let picker = s
        .settings
        .pickers
        .get("audio-device")
        .cloned()
        .unwrap_or_default();
    let device_select = Select::options("audio-device", &options)
        .current(Some(&shown))
        .open_state(&picker, |s: &mut State| {
            s.settings.pickers.entry("audio-device".into()).or_default()
        })
        .width(300.0)
        .max_height(400.0)
        .on_choose(move |s: &mut State, id: &str, _tx: &mut Tx| {
            let info = s
                .settings
                .devices
                .as_ref()
                .and_then(|d| d.iter().find(|d| d["name"].as_str() == Some(id)).cloned())
                .unwrap_or(Value::Null);
            let answer = s.act(json!({"cmd": "setOutputDevice", "device": id, "info": info}));
            if answer.get("devices").is_some() {
                s.settings.audio = answer;
            }
            s.refresh_state();
        })
        .build(k, layer);
    let refresh = IconButton::new(&icons::REFRESH)
        .control_size(ControlSize::Small)
        .variant(IconButtonVariant::GhostMuted)
        .help("Look for audio devices again (the audio pauses a moment)")
        .on_press(|s: &mut State| refresh_devices(s))
        .build(k);
    let device_row = row_of(
        k,
        "Output device",
        "Where the organ plays",
        row()
            .gap(6.0)
            .center_y()
            .child(device_select)
            .child(refresh),
    );

    let rate = s.settings.get("sampleRate").as_u64().unwrap_or(48000);
    let rates = opts(&[
        (44100, "44.1 kHz"),
        (48000, "48 kHz"),
        (88200, "88.2 kHz"),
        (96000, "96 kHz"),
        (192000, "192 kHz"),
    ]);
    let buffers: Vec<(Value, String)> = [32u64, 64, 128, 256, 512, 1024, 2048]
        .iter()
        .map(|n| {
            (
                json!(n),
                format!("{n} samples · {:.1} ms", *n as f64 * 1000.0 / rate as f64),
            )
        })
        .collect();
    let latency = device["latency"].as_u64().unwrap_or(50);
    let latency_row = {
        let step = |glyph: &'static rune::Icon, to: u64| {
            IconButton::new(glyph)
                .control_size(ControlSize::Small)
                .variant(IconButtonVariant::Outline)
                .on_press(move |s: &mut State| {
                    let device = s.settings.audio["devices"]
                        .get(0)
                        .and_then(|d| d["name"].as_str())
                        .unwrap_or("")
                        .to_owned();
                    let answer = s.act(
                        json!({"cmd": "setOutputDevice", "device": device, "latency": to, "info": {
                            "logicalName": device,
                            "regex": s.settings.audio["devices"][0]["regex"],
                            "port": s.settings.audio["devices"][0]["port"],
                            "api": s.settings.audio["devices"][0]["api"],
                        }}),
                    );
                    if answer.get("devices").is_some() {
                        s.settings.audio = answer;
                    }
                })
                .build(k)
        };
        row_of(
            k,
            "Requested latency",
            "How much the audio system may buffer; the buffer size above usually decides",
            row()
                .gap(6.0)
                .center_y()
                .child(step(&icons::MINUS, latency.saturating_sub(5)))
                .child(
                    text(format!("{latency} ms"))
                        .font(k.ty.ui_medium)
                        .color(k.c.text_base)
                        .min_w(60.0)
                        .align(rune::Align::Center),
                )
                .child(step(&icons::PLUS, (latency + 5).min(999))),
        )
    };
    let mut sections = vec![(
        "Output".to_owned(),
        vec![
            device_row,
            choice(
                s,
                k,
                layer,
                "sampleRate",
                "Sample rate",
                "Match your audio system (PipeWire and JACK usually run at 48 kHz)",
                &rates,
            ),
            choice(
                s,
                k,
                layer,
                "samplesPerBuffer",
                "Buffer size",
                "Smaller buffers respond faster but need a faster computer. With JACK (native) it must equal the JACK server's buffer size (PipeWire's quantum)",
                &buffers,
            ),
            latency_row,
        ],
    )];

    // the audio APIs each backend offers
    let mut apis = Vec::new();
    for port in audio["ports"].as_array().into_iter().flatten() {
        let port_name = port["port"].as_str().unwrap_or("").to_owned();
        // a backend without APIs of its own (GrandOrgue's native JACK client, PortAudio)
        if port["apis"].as_array().is_none_or(|a| a.is_empty()) {
            let on = port["enabled"].as_bool().unwrap_or(true);
            let p = port_name.clone();
            let control = Switch::new(on)
                .label(port_name.clone())
                .hide_label()
                .on_toggle(move |s: &mut State| {
                    let mut ports = s.settings.audio["ports"].clone();
                    for port in ports.as_array_mut().into_iter().flatten() {
                        if port["port"] == json!(p) {
                            port["enabled"] = json!(!on);
                        }
                    }
                    let answer = s.act(json!({"cmd": "setAudio", "ports": ports}));
                    if answer.get("devices").is_some() {
                        s.settings.audio = answer;
                    }
                    s.settings.devices = None;
                    refresh_devices(s);
                })
                .build(k);
            let (label, description) = match port_name.as_str() {
                "Jack" => ("JACK (native)", "GrandOrgue's own JACK client, for jackd or PipeWire"),
                _ => (port_name.as_str(), "Its devices for every audio system it supports"),
            };
            apis.push(row_of(k, label, description, control));
        }
        for api in port["apis"].as_array().into_iter().flatten() {
            let api_name = api["api"].as_str().unwrap_or("").to_owned();
            let on = api["enabled"].as_bool().unwrap_or(true)
                && port["enabled"].as_bool().unwrap_or(true);
            let (p, a) = (port_name.clone(), api_name.clone());
            let control = Switch::new(on)
                .label(format!("{port_name}: {api_name}"))
                .hide_label()
                .on_toggle(move |s: &mut State| {
                    let mut ports = s.settings.audio["ports"].clone();
                    for port in ports.as_array_mut().into_iter().flatten() {
                        if port["port"] == json!(p) {
                            port["enabled"] = json!(true);
                            for api in port["apis"].as_array_mut().into_iter().flatten() {
                                if api["api"] == json!(a) {
                                    api["enabled"] = json!(!on);
                                }
                            }
                        }
                    }
                    let answer = s.act(json!({"cmd": "setAudio", "ports": ports}));
                    if answer.get("devices").is_some() {
                        s.settings.audio = answer;
                    }
                    s.settings.devices = None;
                    refresh_devices(s);
                })
                .build(k);
            apis.push(row_of(
                k,
                &format!("{api_name}"),
                &format!("Through {port_name}"),
                control,
            ));
        }
    }
    if !apis.is_empty() {
        sections.push(("Audio systems".to_owned(), apis));
    }
    sections.push(("Channel routing".to_owned(), routing(s, k)));
    sections
}

/// Which audio group plays on which output channel, left and right.
fn routing(s: &State, k: &Kit) -> Vec<Row> {
    let audio = &s.settings.audio;
    let groups: Vec<String> = audio["groups"]
        .as_array()
        .into_iter()
        .flatten()
        .filter_map(|g| g.as_str().map(String::from))
        .collect();
    let device = audio["devices"].get(0).cloned().unwrap_or(Value::Null);
    let channels = device["channels"].as_array().cloned().unwrap_or_default();
    let mut rows = Vec::new();

    let channel_count = channels.len();
    let set_channels = move |s: &mut State, n: usize| {
        let mut devices = s.settings.audio["devices"].clone();
        if let Some(chs) = devices
            .get_mut(0)
            .and_then(|d| d["channels"].as_array_mut())
        {
            chs.resize(n, json!([]));
        }
        let answer = s.act(json!({"cmd": "setAudio", "devices": devices}));
        if answer.get("devices").is_some() {
            s.settings.audio = answer;
        }
    };
    let count = row()
        .gap(6.0)
        .center_y()
        .child(
            IconButton::new(&icons::MINUS)
                .control_size(ControlSize::Small)
                .variant(IconButtonVariant::Outline)
                .disabled(channel_count <= 1)
                .on_press(move |s: &mut State| {
                    set_channels(s, channel_count.saturating_sub(1).max(1))
                })
                .build(k),
        )
        .child(
            text(channel_count.to_string())
                .font(k.ty.ui_medium)
                .color(k.c.text_base)
                .min_w(30.0)
                .align(rune::Align::Center),
        )
        .child(
            IconButton::new(&icons::PLUS)
                .control_size(ControlSize::Small)
                .variant(IconButtonVariant::Outline)
                .disabled(channel_count >= 32)
                .on_press(move |s: &mut State| set_channels(s, channel_count + 1))
                .build(k),
        );
    rows.push(row_of(
        k,
        "Output channels",
        "How many channels of the device the organ uses",
        count,
    ));

    for (ci, channel) in channels.iter().enumerate() {
        let mut cells = row().gap(6.0).flex_wrap().justify_end();
        for g in &groups {
            for (side, left) in [("L", true), ("R", false)] {
                let gain = channel
                    .as_array()
                    .into_iter()
                    .flatten()
                    .find(|o| o["group"].as_str() == Some(g))
                    .and_then(|o| o[if left { "left" } else { "right" }].as_f64())
                    .unwrap_or(-121.0);
                let on = gain >= -120.0;
                let group = g.clone();
                let label = if groups.len() > 1 {
                    format!("{g} {side}")
                } else {
                    side.to_owned()
                };
                cells = cells.child(
                    Button::new(label)
                        .control_size(ControlSize::Small)
                        .variant(if on {
                            ButtonVariant::Submit
                        } else {
                            ButtonVariant::Outline
                        })
                        .pressed(on)
                        .help(format!(
                            "Send the {} side of {group} to channel {}",
                            if left { "left" } else { "right" },
                            ci + 1
                        ))
                        .on_press(move |s: &mut State| {
                            let mut devices = s.settings.audio["devices"].clone();
                            if let Some(ch) = devices
                                .get_mut(0)
                                .and_then(|d| d["channels"].get_mut(ci))
                                .and_then(|c| c.as_array_mut())
                            {
                                match ch.iter_mut().find(|o| o["group"].as_str() == Some(&group)) {
                                    Some(o) => {
                                        o[if left { "left" } else { "right" }] =
                                            json!(if on { -121.0 } else { 0.0 })
                                    }
                                    None => ch.push(json!({
                                        "group": group,
                                        "left": if left { 0.0 } else { -121.0 },
                                        "right": if left { -121.0 } else { 0.0 },
                                    })),
                                }
                            }
                            let answer = s.act(json!({"cmd": "setAudio", "devices": devices}));
                            if answer.get("devices").is_some() {
                                s.settings.audio = answer;
                            }
                        })
                        .build(k),
                );
            }
        }
        rows.push(row_of(
            k,
            &format!("Channel {}", ci + 1),
            "Which audio groups play here",
            cells,
        ));
    }

    // the audio groups an organ's pipes can be assigned to
    let mut list = row().gap(6.0).flex_wrap().justify_end();
    for g in &groups {
        let name = g.clone();
        let mut chip = row()
            .gap(4.0)
            .pl(10.0)
            .pr(4.0)
            .h(26.0)
            .center_y()
            .radius(13.0)
            .fill(k.c.surface_base)
            .border(1.0, k.c.border_weak)
            .child(text(g.clone()).font(k.ty.text_small).color(k.c.text_base));
        if groups.len() > 1 {
            chip = chip.child(
                IconButton::new(&icons::CLOSE)
                    .control_size(ControlSize::Mini)
                    .variant(IconButtonVariant::GhostMuted)
                    .help(format!("Remove {name}"))
                    .on_press(move |s: &mut State| {
                        let groups: Vec<Value> = s.settings.audio["groups"]
                            .as_array()
                            .into_iter()
                            .flatten()
                            .filter(|x| x.as_str() != Some(&name))
                            .cloned()
                            .collect();
                        let answer = s.act(json!({"cmd": "setAudio", "groups": groups}));
                        if answer.get("devices").is_some() {
                            s.settings.audio = answer;
                        }
                    })
                    .build(k),
            );
        }
        list = list.child(chip);
    }
    let add = row()
        .gap(6.0)
        .center_y()
        .child(
            row()
                .w(150.0)
                .h(28.0)
                .px(8.0)
                .center_y()
                .radius(6.0)
                .fill(k.c.surface_base)
                .border(1.0, k.c.border_weak)
                .child(
                    text_input(&s.settings.new_group, k.ty.text_small)
                        .key("new-audio-group")
                        .label("New audio group name")
                        .single_line()
                        .grow(1.0)
                        .placeholder("New group", k.c.text_faint)
                        .on_edit(|s: &mut State| &mut s.settings.new_group),
                ),
        )
        .child(
            Button::new("Add")
                .control_size(ControlSize::Small)
                .variant(ButtonVariant::Outline)
                .on_press(|s: &mut State| {
                    let name = s.settings.new_group.text.trim().to_owned();
                    if name.is_empty() {
                        return;
                    }
                    let mut groups: Vec<Value> = s.settings.audio["groups"]
                        .as_array()
                        .cloned()
                        .unwrap_or_default();
                    if !groups.iter().any(|g| g.as_str() == Some(&name)) {
                        groups.push(json!(name));
                        let answer = s.act(json!({"cmd": "setAudio", "groups": groups}));
                        if answer.get("devices").is_some() {
                            s.settings.audio = answer;
                        }
                    }
                    s.settings.new_group = TextEdit::new("");
                })
                .build(k),
        );
    rows.push(row_of(
        k,
        "Audio groups",
        "Organs can send ranks to separate groups, such as front and rear speakers",
        col().gap(8.0).items_end().child(list).child(add),
    ));
    rows
}

fn midi(s: &State, k: &Kit, layer: &mut Vec<El>) -> Vec<(String, Vec<Row>)> {
    let Some(m) = &s.settings.midi else {
        return vec![(
            "Devices".into(),
            vec![(String::new(), style::note(k, "Looking for MIDI devices…"))],
        )];
    };
    let outputs: Vec<String> = m["outputs"]
        .as_array()
        .into_iter()
        .flatten()
        .filter_map(|d| d["logical"].as_str().map(String::from))
        .collect();
    let device_rows = |list: &Value, input: bool, layer: &mut Vec<El>| -> Vec<Row> {
        let mut rows = Vec::new();
        for d in list.as_array().into_iter().flatten() {
            let physical = d["physical"].as_str().unwrap_or("").to_owned();
            let logical = d["logical"].as_str().unwrap_or("").to_owned();
            let connected = d["connected"].as_bool().unwrap_or(false);
            let enabled = d["enabled"].as_bool().unwrap_or(false);
            let active = d["active"].as_bool().unwrap_or(false);
            let name = if logical.is_empty() {
                physical.clone()
            } else {
                logical.clone()
            };
            let (port, api) = (
                d["port"].as_str().unwrap_or("").to_owned(),
                d["api"].as_str().unwrap_or("").to_owned(),
            );
            let (p2, l2, port2, api2) =
                (physical.clone(), logical.clone(), port.clone(), api.clone());
            let switch = Switch::new(enabled)
                .label(name.clone())
                .hide_label()
                .on_toggle(move |s: &mut State| {
                    s.act(json!({"cmd": "setMidiDevice", "input": input, "physical": p2, "logical": l2, "port": port2, "api": api2, "enabled": !enabled}));
                    refresh_midi(s);
                    s.refresh_state();
                })
                .build(k);
            let status = if !connected {
                style::badge(k, "Not connected", k.c.text_faint)
            } else if active {
                style::badge(k, "Active", k.c.success.icon)
            } else {
                el()
            };
            let id = format!("{}:{physical}", if input { "in" } else { "out" });
            let expanded = s.settings.expanded.as_deref() == Some(id.as_str());
            let details = IconButton::new(if expanded {
                &icons::CHEVRON_DOWN
            } else {
                &icons::CHEVRON_RIGHT
            })
            .control_size(ControlSize::Small)
            .variant(IconButtonVariant::GhostMuted)
            .help("Details")
            .on_press(move |s: &mut State| {
                s.settings.expanded = if expanded { None } else { Some(id.clone()) }
            })
            .build(k);
            let description = if logical != physical && !physical.is_empty() {
                physical.clone()
            } else {
                api.clone()
            };
            rows.push(row_of(
                k,
                &name,
                &description,
                row()
                    .gap(8.0)
                    .center_y()
                    .child(status)
                    .child(switch)
                    .child(details),
            ));
            if expanded {
                let base = json!({"input": input, "physical": physical, "logical": logical, "port": port, "api": api});
                if input {
                    let shift = d["shift"].as_i64().unwrap_or(0);
                    let b2 = base.clone();
                    let step = |glyph: &'static rune::Icon, to: i64, base: Value| {
                        IconButton::new(glyph)
                            .control_size(ControlSize::Small)
                            .variant(IconButtonVariant::Outline)
                            .on_press(move |s: &mut State| {
                                let mut r = base.clone();
                                r["cmd"] = json!("setMidiDevice");
                                r["shift"] = json!(to);
                                s.act(r);
                                refresh_midi(s);
                            })
                            .build(k)
                    };
                    rows.push(row_of(
                        k,
                        "    Channel shift",
                        "Add to the channel of everything this device sends",
                        row()
                            .gap(6.0)
                            .center_y()
                            .child(step(&icons::MINUS, (shift - 1).max(0), base.clone()))
                            .child(
                                text(shift.to_string())
                                    .font(k.ty.ui_medium)
                                    .color(k.c.text_base)
                                    .min_w(30.0)
                                    .align(rune::Align::Center),
                            )
                            .child(step(&icons::PLUS, (shift + 1).min(15), base.clone())),
                    ));
                    let current = d["outputDevice"].as_str().unwrap_or("").to_owned();
                    let mut options = vec![SelectOption::new("", "None")];
                    options.extend(
                        outputs
                            .iter()
                            .map(|o| SelectOption::new(o.clone(), o.clone())),
                    );
                    let picker = format!("midi-out-for-{physical}");
                    let state = s.settings.pickers.get(&picker).cloned().unwrap_or_default();
                    let select = Select::options(picker.clone(), &options)
                        .current(Some(&current))
                        .open_state(&state, move |s: &mut State| {
                            s.settings.pickers.entry(picker.clone()).or_default()
                        })
                        .width(240.0)
                        .on_choose(move |s: &mut State, id: &str, _tx: &mut Tx| {
                            let mut r = b2.clone();
                            r["cmd"] = json!("setMidiDevice");
                            r["outputDevice"] = json!(id);
                            s.act(r);
                            refresh_midi(s);
                        })
                        .build(k, layer);
                    rows.push(row_of(
                        k,
                        "    Paired output",
                        "Where replies to this device go (for lit pistons and displays)",
                        select,
                    ));
                }
                if d["configured"].as_bool().unwrap_or(false) {
                    let forget_logical = logical.clone();
                    rows.push(row_of(
                        k,
                        "    Forget this device",
                        "Removes its saved settings",
                        Button::new("Forget")
                            .control_size(ControlSize::Small)
                            .variant(ButtonVariant::Outline)
                            .on_press(move |s: &mut State| {
                                s.act(json!({"cmd": "forgetMidiDevice", "input": input, "logical": forget_logical}));
                                refresh_midi(s);
                            })
                            .build(k),
                    ));
                }
            }
        }
        if rows.is_empty() {
            rows.push((String::new(), style::note(k, "None found.")));
        }
        rows
    };
    let inputs = device_rows(&m["inputs"], true, layer);
    let outputs_rows = device_rows(&m["outputs"], false, layer);
    let refresh = Button::new("Look again")
        .control_size(ControlSize::Small)
        .variant(ButtonVariant::Outline)
        .leading(style::glyph(&icons::REFRESH, 13.0, k.c.icon_base))
        .on_press(|s: &mut State| refresh_midi(s))
        .build(k);
    let mut recorder_options = vec![(json!(""), "None".to_owned())];
    recorder_options.extend(outputs.iter().map(|o| (json!(o), o.clone())));
    let mappings = [
        ("pedalFirst", "Pedal first (Viscount)"),
        ("pedalLast", "Pedal last"),
        ("inputNumber", "The organ's MIDI input numbers"),
    ]
    .iter()
    .map(|(v, l)| (json!(v), l.to_string()))
    .collect::<Vec<_>>();
    let mut apis = Vec::new();
    for port in m["ports"].as_array().into_iter().flatten() {
        let port_name = port["port"].as_str().unwrap_or("").to_owned();
        for api in port["apis"].as_array().into_iter().flatten() {
            let api_name = api["api"].as_str().unwrap_or("").to_owned();
            let on = api["enabled"].as_bool().unwrap_or(true);
            let (p, a) = (port_name.clone(), api_name.clone());
            let control = Switch::new(on)
                .label(api_name.clone())
                .hide_label()
                .on_toggle(move |s: &mut State| {
                    let mut ports = s
                        .settings
                        .midi
                        .as_ref()
                        .map(|m| m["ports"].clone())
                        .unwrap_or(json!([]));
                    for port in ports.as_array_mut().into_iter().flatten() {
                        if port["port"] == json!(p) {
                            for api in port["apis"].as_array_mut().into_iter().flatten() {
                                if api["api"] == json!(a) {
                                    api["enabled"] = json!(!on);
                                }
                            }
                        }
                    }
                    s.act(json!({"cmd": "setMidiPorts", "ports": ports}));
                    refresh_midi(s);
                })
                .build(k);
            apis.push(row_of(k, &api_name, "MIDI system", control));
        }
    }
    let monitor = {
        let on = s.es.midi.monitor;
        Switch::new(on)
            .label("MIDI monitor")
            .hide_label()
            .on_toggle(move |s: &mut State| {
                s.es.midi.monitor = !on;
                s.post(json!({"cmd": "midiMonitor", "value": !on}));
            })
            .build(k)
    };
    vec![
        ("Input devices".into(), {
            let mut r = inputs;
            r.push(row_of(
                k,
                "New devices",
                "Enable MIDI devices as they are plugged in",
                Switch::new(s.settings.get("midiAutoAdd").as_bool().unwrap_or(true))
                    .label("Auto-enable")
                    .hide_label()
                    .on_toggle(|s: &mut State| {
                        let on = s.settings.get("midiAutoAdd").as_bool().unwrap_or(true);
                        set(s, "midiAutoAdd", json!(!on));
                    })
                    .build(k),
            ));
            r.push(row_of(
                k,
                "",
                "",
                row().w_full().justify_end().child(refresh),
            ));
            r
        }),
        ("Output devices".into(), outputs_rows),
        (
            "Monitoring and recording".into(),
            vec![
                row_of(
                    k,
                    "MIDI monitor",
                    "Write every incoming MIDI event to the log",
                    monitor,
                ),
                choice(
                    s,
                    k,
                    layer,
                    "midiRecorderOutput",
                    "MIDI recorder output",
                    "Send what the MIDI recorder records to this device",
                    &recorder_options,
                ),
            ],
        ),
        (
            "MIDI file player".into(),
            vec![
                toggle(
                    s,
                    k,
                    "askMidiChannelMapping",
                    "Ask how to map channels",
                    "Each time a MIDI file is loaded",
                ),
                choice(
                    s,
                    k,
                    layer,
                    "midiMappingWithInputNumber",
                    "Mapping for organs with input numbers",
                    "",
                    &mappings,
                ),
                choice(
                    s,
                    k,
                    layer,
                    "midiMappingWithoutInputNumber",
                    "Mapping for other organs",
                    "",
                    &mappings[..2],
                ),
            ],
        ),
        ("MIDI systems".into(), apis),
    ]
}

fn engine(s: &State, k: &Kit, layer: &mut Vec<El>) -> Vec<(String, Vec<Row>)> {
    let cpus = s.settings.cpus.max(1) as i64;
    let interpolation = opts(&[
        (0, "Linear"),
        (1, "Polyphase (recommended)"),
        (2, "Band-limited sinc (best, slower)"),
    ]);
    let wave = opts(&[
        (1, "8-bit"),
        (2, "16-bit"),
        (3, "24-bit"),
        (4, "32-bit float"),
    ]);
    vec![
        (
            "Performance".into(),
            vec![
                number(
                    s,
                    k,
                    "polyphonyLimit",
                    "Polyphony limit",
                    "The most pipes that may sound at once",
                    32,
                    100_000,
                    256,
                    "",
                ),
                toggle(
                    s,
                    k,
                    "managePolyphony",
                    "Manage polyphony",
                    "Fade out the quietest pipes as the limit nears",
                ),
                number(
                    s,
                    k,
                    "concurrency",
                    "Audio threads",
                    &format!("Threads that mix the sound ({cpus} processors)"),
                    1,
                    256,
                    1,
                    "",
                ),
                number(
                    s,
                    k,
                    "releaseConcurrency",
                    "Release threads",
                    "Threads that handle pipe releases",
                    1,
                    256,
                    1,
                    "",
                ),
                choice(
                    s,
                    k,
                    layer,
                    "interpolation",
                    "Interpolation",
                    "How samples are pitched",
                    &interpolation,
                ),
            ],
        ),
        (
            "Realism".into(),
            vec![
                toggle(
                    s,
                    k,
                    "scaleRelease",
                    "Scale releases",
                    "Shorter releases for shorter notes",
                ),
                toggle(
                    s,
                    k,
                    "randomizeSpeaking",
                    "Randomize pipe speech",
                    "Slight random detune, as real pipes have",
                ),
                toggle(
                    s,
                    k,
                    "newBasMelBehaviour",
                    "New bass/melody couplers",
                    "The current behaviour of bass and melody couplers (needs a reload)",
                ),
            ],
        ),
        (
            "Audio recorder".into(),
            vec![
                choice(
                    s,
                    k,
                    layer,
                    "waveFormat",
                    "Recording format",
                    "Sample format of recorded WAV files",
                    &wave,
                ),
                toggle(
                    s,
                    k,
                    "recordDownmix",
                    "Record in stereo",
                    "Mix every channel down to two",
                ),
            ],
        ),
    ]
}

fn loading(s: &State, k: &Kit, layer: &mut Vec<El>) -> Vec<(String, Vec<Row>)> {
    let bits: Vec<(Value, String)> = [8, 12, 16, 20, 24]
        .iter()
        .map(|b| (json!(b), format!("{b} bits")))
        .collect();
    vec![
        (
            "Samples".into(),
            vec![
                choice(
                    s,
                    k,
                    layer,
                    "bitsPerSample",
                    "Sample size",
                    "Fewer bits use less memory",
                    &bits,
                ),
                choice(
                    s,
                    k,
                    layer,
                    "loadChannels",
                    "Channels",
                    "Stereo samples can load as mono to halve memory",
                    &opts(&[(0, "Don't load"), (1, "Mono"), (2, "Stereo")]),
                ),
                toggle(
                    s,
                    k,
                    "losslessCompression",
                    "Compress in memory",
                    "Lossless; uses less memory and a little more processor",
                ),
                choice(
                    s,
                    k,
                    layer,
                    "loopLoad",
                    "Loops",
                    "",
                    &opts(&[
                        (0, "First loop only"),
                        (1, "Longest loop only"),
                        (2, "All loops"),
                    ]),
                ),
                choice(
                    s,
                    k,
                    layer,
                    "attackLoad",
                    "Attacks",
                    "",
                    &opts(&[(0, "Single attack"), (1, "All attacks")]),
                ),
                choice(
                    s,
                    k,
                    layer,
                    "releaseLoad",
                    "Releases",
                    "",
                    &opts(&[(0, "Single release"), (1, "All releases")]),
                ),
                number(
                    s,
                    k,
                    "memoryLimit",
                    "Memory limit",
                    "0 for no limit",
                    0,
                    1_048_576,
                    1024,
                    "MB",
                ),
                number(
                    s,
                    k,
                    "loadConcurrency",
                    "Loading threads",
                    "0 loads on one thread",
                    0,
                    256,
                    1,
                    "",
                ),
            ],
        ),
        (
            "Cache".into(),
            vec![
                toggle(
                    s,
                    k,
                    "manageCache",
                    "Manage the cache",
                    "Create the sample cache automatically and remove stale ones",
                ),
                toggle(
                    s,
                    k,
                    "compressCache",
                    "Compress the cache",
                    "Smaller cache files, slower to load",
                ),
            ],
        ),
        (
            "Organ definitions".into(),
            vec![
                toggle(
                    s,
                    k,
                    "odfCheck",
                    "Strict checking",
                    "Report every questionable entry in organ files",
                ),
                toggle(
                    s,
                    k,
                    "odfHw1Check",
                    "Check Hauptwerk 1 compatibility",
                    "Warn about entries Hauptwerk 1 can't read",
                ),
            ],
        ),
    ]
}

fn reverb(s: &State, k: &Kit, _layer: &mut Vec<El>) -> Vec<(String, Vec<Row>)> {
    let mut rows = vec![toggle(
        s,
        k,
        "reverbEnabled",
        "Convolution reverb",
        "Add the acoustics of a room recorded as an impulse response",
    )];
    if s.settings.get("reverbEnabled").as_bool().unwrap_or(false) {
        rows.extend([
            path(
                s,
                k,
                "reverbFile",
                "Impulse response",
                "A WAV recording of the room",
                false,
                &["wav"],
            ),
            toggle(
                s,
                k,
                "reverbDirect",
                "Keep the direct sound",
                "Mix the dry organ with the reverb",
            ),
            number(
                s,
                k,
                "reverbChannel",
                "Channel",
                "Which channel of the impulse response",
                1,
                4,
                1,
                "",
            ),
            number(s, k, "reverbDelay", "Delay", "", 0, 10000, 10, "ms"),
            number(
                s,
                k,
                "reverbStartOffset",
                "Start",
                "Samples to skip at the start of the impulse response",
                0,
                158_760_000,
                100,
                "",
            ),
            number(
                s,
                k,
                "reverbLength",
                "Length",
                "Samples of the impulse response to use (0 for all)",
                0,
                158_760_000,
                1000,
                "",
            ),
        ]);
        let gain = s.settings.get("reverbGain").as_f64().unwrap_or(1.0);
        let step = |glyph: &'static rune::Icon, to: f64| {
            IconButton::new(glyph)
                .control_size(ControlSize::Small)
                .variant(IconButtonVariant::Outline)
                .on_press(move |s: &mut State| {
                    set(s, "reverbGain", json!((to * 20.0).round() / 20.0))
                })
                .build(k)
        };
        rows.push(row_of(
            k,
            "Gain",
            "",
            row()
                .gap(6.0)
                .center_y()
                .child(step(&icons::MINUS, (gain - 0.05).max(0.05)))
                .child(
                    text(format!("{gain:.2}"))
                        .font(k.ty.ui_medium)
                        .color(k.c.text_base)
                        .min_w(50.0)
                        .align(rune::Align::Center),
                )
                .child(step(&icons::PLUS, (gain + 0.05).min(50.0))),
        ));
    }
    vec![("Reverb".into(), rows)]
}

fn metronome(s: &State, k: &Kit, layer: &mut Vec<El>) -> Vec<(String, Vec<Row>)> {
    let mut rows = vec![
        number(
            s,
            k,
            "metronomeBpm",
            "Tempo",
            "Beats per minute",
            1,
            500,
            1,
            "BPM",
        ),
        number(
            s,
            k,
            "metronomeMeasure",
            "Beats per bar",
            "0 for no accent",
            0,
            32,
            1,
            "",
        ),
        choice(
            s,
            k,
            layer,
            "metronomeSound",
            "Sound",
            "",
            &opts(&[(0, "Bell"), (1, "Click"), (2, "Your own samples")]),
        ),
    ];
    if s.settings.get("metronomeSound").as_u64() == Some(2) {
        rows.push(path(
            s,
            k,
            "metronomeFirstBeat",
            "First beat",
            "",
            false,
            &["wav", "wv"],
        ));
        rows.push(path(
            s,
            k,
            "metronomeBeat",
            "Other beats",
            "",
            false,
            &["wav", "wv"],
        ));
    }
    vec![("Metronome".into(), rows)]
}

fn paths(s: &State, k: &Kit, _layer: &mut Vec<El>) -> Vec<(String, Vec<Row>)> {
    vec![(
        "Folders".into(),
        vec![
            path(
                s,
                k,
                "organPath",
                "Organs",
                "Where Open looks first",
                true,
                &[],
            ),
            path(
                s,
                k,
                "organPackagePath",
                "Organ packages",
                "Packages here are added to the library at start-up",
                true,
                &[],
            ),
            path(s, k, "organCachePath", "Sample cache", "", true, &[]),
            path(
                s,
                k,
                "organSettingsPath",
                "Organ settings",
                "Each organ's combinations and voicing",
                true,
                &[],
            ),
            path(
                s,
                k,
                "combinationsPath",
                "Combinations",
                "Exported combinations",
                true,
                &[],
            ),
            path(s, k, "exportImportPath", "Exported settings", "", true, &[]),
            path(s, k, "audioRecorderPath", "Audio recordings", "", true, &[]),
            path(s, k, "midiRecorderPath", "MIDI recordings", "", true, &[]),
            path(
                s,
                k,
                "midiPlayerPath",
                "MIDI files",
                "Where Load MIDI file looks first",
                true,
                &[],
            ),
        ],
    )]
}

fn section_rows(s: &State, k: &Kit, layer: &mut Vec<El>, section: &str) -> Vec<(String, Vec<Row>)> {
    match section {
        "audio" => audio(s, k, layer),
        "midi" => midi(s, k, layer),
        "engine" => engine(s, k, layer),
        "loading" => loading(s, k, layer),
        "reverb" => reverb(s, k, layer),
        "metronome" => metronome(s, k, layer),
        "paths" => paths(s, k, layer),
        _ => general(s, k, layer),
    }
}

fn nav(s: &State, k: &Kit) -> El {
    let mut c = col()
        .w(210.0)
        .h_full()
        .gap(2.0)
        .px(8.0)
        .py(16.0)
        .fill(k.c.bg_deep)
        .border_sides([0.0, 1.0, 0.0, 0.0], k.c.border_weak)
        .child(
            row()
                .w_full()
                .h(32.0)
                .px(10.0)
                .gap(8.0)
                .mb(10.0)
                .center_y()
                .radius(8.0)
                .fill(k.c.surface_base)
                .border(1.0, k.c.border_weak)
                .child(style::glyph(&icons::SEARCH, 14.0, k.c.icon_muted))
                .child(
                    text_input(&s.settings.filter, k.ty.ui)
                        .key("settings-filter")
                        .label("Search settings")
                        .single_line()
                        .grow(1.0)
                        .placeholder("Search settings", k.c.text_faint)
                        .on_edit(|s: &mut State| &mut s.settings.filter),
                ),
        );
    let searching = !s.settings.filter.text.trim().is_empty();
    for (id, label, glyph) in SECTIONS {
        let active = !searching && s.settings.section == *id;
        let id = *id;
        c = c.child(
            row()
                .key(format!("settings-nav-{id}"))
                .w_full()
                .h(32.0)
                .px(10.0)
                .gap(10.0)
                .center_y()
                .radius(7.0)
                .fill(if active {
                    k.c.surface_hover
                } else {
                    rune::Color::TRANSPARENT
                })
                .hover_fill(k.c.hover)
                .role("tab")
                .focusable(true)
                .on_press(move |s: &mut State, tx: &mut Tx| {
                    s.settings.filter = TextEdit::new("");
                    open(s, id, tx);
                })
                .child(style::glyph(
                    glyph,
                    15.0,
                    if active {
                        k.c.icon_accent
                    } else {
                        k.c.icon_muted
                    },
                ))
                .child(
                    text(label.to_string())
                        .font(if active { k.ty.ui_medium } else { k.ty.ui })
                        .color(if active {
                            k.c.text_base
                        } else {
                            k.c.text_muted
                        }),
                ),
        );
    }
    c
}

pub fn view(s: &State, cx: &mut Cx<State>) -> El {
    let k = style::kit(cx.system_dark());
    let mut layer = Vec::new();
    let query = s.settings.filter.text.trim().to_lowercase();
    let mut body = col().w_full().max_w(820.0).px(32.0).py(28.0).gap(24.0);

    if !s.settings.loaded {
        body = body.child(style::dim_text(k, "Loading settings…"));
    } else if query.is_empty() {
        let title = SECTIONS
            .iter()
            .find(|(id, _, _)| *id == s.settings.section)
            .map_or("Settings", |(_, t, _)| *t);
        body = body.child(style::heading(k, title));
        if s.settings.need_reload && s.es.organ.is_some() {
            body = body.child(
                Callout::new()
                    .description("Reload the organ for some changes to take effect.")
                    .variant(CalloutVariant::Info)
                    .action(
                        Button::new("Reload now")
                            .control_size(ControlSize::Small)
                            .variant(ButtonVariant::Outline)
                            .on_press(|s: &mut State, tx: &mut Tx| {
                                s.settings.need_reload = false;
                                s.request(crate::app::Then::Reload, tx);
                            })
                            .build(k),
                    )
                    .build(k),
            );
        }
        // why the settings opened at start-up (the audio page shows the audio's current error instead)
        if let Some(reason) = s.es.startup_reasons.first() {
            if reason.page == s.settings.section && reason.page != "audio" {
                body = body.child(
                    Callout::new()
                        .description(reason.message.clone())
                        .variant(CalloutVariant::Warning)
                        .build(k),
                );
            }
        }
        if s.settings.section == "audio" && !s.es.sound.error.is_empty() {
            body = body.child(
                Callout::new()
                    .description(format!("Audio output failed: {}", s.es.sound.error))
                    .variant(CalloutVariant::Danger)
                    .build(k),
            );
        }
        for (title, rows) in section_rows(s, k, &mut layer, &s.settings.section) {
            body = body.child(style::card(
                k,
                &title,
                rows.into_iter().map(|(_, e)| e).collect(),
            ));
        }
    } else {
        body = body.child(style::heading(k, "Search results"));
        let mut any = false;
        for (id, label, _) in SECTIONS {
            if *id == "audio" && s.settings.devices.is_none() {
                // searching shouldn't pause the audio to look for devices
            }
            for (title, rows) in section_rows(s, k, &mut layer, id) {
                let matching: Vec<El> = rows
                    .into_iter()
                    .filter(|(words, _)| words.to_lowercase().contains(&query))
                    .map(|(_, e)| e)
                    .collect();
                if !matching.is_empty() {
                    any = true;
                    body = body.child(style::card(k, &format!("{label} · {title}"), matching));
                }
            }
        }
        if !any {
            body = body.child(style::dim_text(k, "No settings match."));
        }
    }

    let content = el()
        .key("settings-content")
        .grow(1.0)
        .h_full()
        .min_w(0.0)
        .scroll(ScrollSpec::default())
        .child(row().w_full().justify_center().child(body));
    rune_kit::root(
        row()
            .key("settings")
            .w_full()
            .h_full()
            .fill(k.c.bg_base)
            .child(nav(s, k))
            .child(content),
        layer,
    )
}
