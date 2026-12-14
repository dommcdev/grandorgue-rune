//! The program settings, as a tab of four pages. Each page shows what people change, in a few
//! small groups; what they rarely need waits under Advanced at the foot of the page. A search
//! covers every page, Advanced included, and knows other words for things ("lag", "RAM").

mod audio;
mod general;
mod midi;
mod rows;
mod sound;

use std::collections::{HashMap, HashSet};

use rune::{col, el, row, text, text_input, Cx, El, Icon, ScrollSpec, TextEdit, Tx};
use rune_kit::{Kit, SegmentedControl, SelectState};
use serde_json::{json, Map, Value};

use crate::app::State;
use crate::engine::Engine;
use crate::icons;
use crate::ui::style;
use crate::workspace::Tab;

pub use audio::latency_text;
pub use midi::{on_learn_event, stop_learning, Manual};

/// Controls shared with first-run setup.
pub mod essentials {
    pub use super::audio::essentials as audio;
    pub use super::general::organs_folder;
    pub use super::midi::essentials as midi;
}

/// Key, title, compact label and icon, shared by navigation and search.
const PAGES: &[(&str, &str, &str, &Icon)] = &[
    ("audio", "Audio output", "Audio", &icons::VOLUME),
    ("midi", "MIDI keyboards", "MIDI", &icons::MIDI),
    ("sound", "Organ sound", "Sound", &icons::MUSIC),
    ("general", "General", "General", &icons::SETTINGS),
];

/// One setting as a page shows it, with the words a search finds it by.
pub struct Row {
    pub words: String,
    pub el: El,
}

/// Settings that belong together, on one background.
pub struct Group {
    pub title: String,
    pub rows: Vec<Row>,
    /// A line of guidance under the group
    pub hint: Option<El>,
}

impl Group {
    pub fn new(title: &str, rows: Vec<Row>) -> Group {
        Group {
            title: title.into(),
            rows,
            hint: None,
        }
    }

    pub fn hint(mut self, hint: El) -> Group {
        self.hint = Some(hint);
        self
    }
}

#[derive(Default)]
pub struct Page {
    /// Problems to fix, above everything
    pub notices: Vec<El>,
    pub groups: Vec<Group>,
    pub advanced: Vec<Group>,
}

#[derive(Default)]
pub struct SettingsUi {
    /// The page shown ("audio", "midi", "sound", "general")
    pub section: String,
    pub values: Map<String, Value>,
    pub audio: Value,
    pub cpus: u32,
    pub loaded: bool,
    /// The audio devices found the last time they were looked for
    pub devices: Option<Vec<Value>>,
    /// The running JACK server, if any: {available, pipeWire, sampleRate, samplesPerBuffer}
    pub jack: Option<Value>,
    pub midi: Option<Value>,
    /// The loaded organ's properties, for the memory it takes
    pub properties: Option<Value>,
    /// The loaded organ's manuals and what plays each
    pub manuals: Option<Vec<Manual>>,
    /// The manual waiting for a key to be pressed
    pub learning: Option<i64>,
    pub need_reload: bool,
    pub pickers: HashMap<String, SelectState>,
    pub filter: TextEdit,
    pub new_group: TextEdit,
    /// Pages whose Advanced part is open
    pub advanced_open: HashSet<String>,
    /// "Another device" is chosen in the output list
    pub other_device: bool,
    /// MIDI events counted per device the last time they were read
    pub midi_counts: HashMap<String, u32>,
    /// When each keyboard (by device key) last sent something
    pub midi_lit: HashMap<String, f64>,
    pub midi_polled: f64,
}

impl SettingsUi {
    pub fn ensure_loaded(&mut self, engine: Option<&Engine>) {
        if self.section.is_empty() {
            self.section = "audio".into();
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

    pub fn get(&self, key: &str) -> &Value {
        self.values.get(key).unwrap_or(&Value::Null)
    }

    /// Whether a keyboard's light is on.
    pub fn is_lit(&self, device_key: &str, now: f64) -> bool {
        self.midi_lit
            .get(device_key)
            .is_some_and(|t| now - t < 0.35)
    }
}

/// Opens the settings at a page ("audio", "midi", "sound", "general").
pub fn open(s: &mut State, section: &str, tx: &mut Tx) {
    s.settings.filter = TextEdit::new("");
    s.settings.section = section.into();
    s.settings.loaded = false;
    s.open_tab(Tab::Settings, tx);
    page_shown(s);
}

/// Fetches what a page shows that the settings themselves don't hold.
pub fn page_shown(s: &mut State) {
    match s.settings.section.as_str() {
        "audio" => {
            if s.settings.devices.is_none() {
                refresh_devices(s);
            }
            refresh_jack(s);
        }
        "midi" => {
            refresh_midi(s);
            refresh_manuals(s);
        }
        "sound" => {
            s.settings.properties = if s.es.organ.is_some() {
                Some(s.call(json!({"cmd": "properties"})))
            } else {
                None
            };
        }
        _ => {}
    }
}

pub fn refresh_midi(s: &mut State) {
    s.settings.midi = Some(s.call(json!({"cmd": "midiDevices"})));
}

pub fn refresh_jack(s: &mut State) {
    s.settings.jack = Some(s.call(json!({"cmd": "jackServer"})));
}

pub fn refresh_manuals(s: &mut State) {
    s.settings.manuals = midi::read_manuals(s);
}

/// Looks for audio devices (the audio pauses a moment while it does).
pub fn refresh_devices(s: &mut State) {
    let answer = s.call(json!({"cmd": "audioDevices", "wait": true}));
    s.settings.devices = answer.get("devices").and_then(Value::as_array).cloned();
    s.refresh_state();
}

/// Changes settings, reloading the values the engine settled on.
pub fn set_many(s: &mut State, values: Value) {
    if let Some(map) = values.as_object() {
        for (key, value) in map {
            s.settings.values.insert(key.clone(), value.clone());
        }
    }
    let answer = s.act(json!({"cmd": "setSettings", "values": values}));
    if answer["needReload"].as_bool().unwrap_or(false) {
        s.settings.need_reload = true;
    }
    s.refresh_state();
}

/// Changes one setting.
pub fn set(s: &mut State, key: &str, value: Value) {
    if key == "organPath" {
        set_many(s, json!({"organPath": value, "organPackagePath": value}));
        s.refresh_organs();
    } else {
        set_many(s, json!({ key: value }));
    }
}

/// Reads which keyboards sent MIDI since the last look, while the MIDI page or the setup shows
/// them. Returns whether a light changed.
pub fn poll_midi(s: &mut State, now: f64, tx: &mut Tx) -> bool {
    let showing = (s.ws.visible_tabs().contains(&Tab::Settings) && s.settings.section == "midi")
        || s.setup.as_ref().is_some_and(|setup| setup.step == 2);
    if !showing || s.engine.is_none() {
        return false;
    }
    let lit_before: HashSet<String> = s
        .settings
        .midi_lit
        .keys()
        .filter(|k| s.settings.is_lit(k, now))
        .cloned()
        .collect();
    if now - s.settings.midi_polled >= 0.12 {
        s.settings.midi_polled = now;
        let answer = s.call(json!({"cmd": "midiActivity"}));
        if let Some(devices) = answer["devices"].as_object() {
            for (name, count) in devices {
                let count = count.as_u64().unwrap_or(0) as u32;
                let seen = s.settings.midi_counts.insert(name.clone(), count);
                if seen.is_some_and(|c| c != count) {
                    s.settings.midi_lit.insert(name.clone(), now);
                }
            }
        }
    }
    tx.wake_after(std::time::Duration::from_millis(120));
    let lit_now: HashSet<String> = s
        .settings
        .midi_lit
        .keys()
        .filter(|k| s.settings.is_lit(k, now))
        .cloned()
        .collect();
    lit_before != lit_now
}

/// The page with the key, built.
pub fn page(s: &State, k: &Kit, layer: &mut Vec<El>, key: &str) -> Page {
    match key {
        "midi" => midi::page(s, k, layer),
        "sound" => sound::page(s, k, layer),
        "general" => general::page(s, k, layer),
        _ => audio::page(s, k, layer),
    }
}

/// The groups of a page, one after another.
pub fn groups_view(k: &Kit, groups: Vec<Group>) -> El {
    let mut c = col().w_full().gap(28.0);
    for g in groups {
        let mut block = col().w_full().gap(8.0).child(style::group(
            k,
            &g.title,
            g.rows.into_iter().map(|r| r.el).collect(),
        ));
        if let Some(hint) = g.hint {
            block = block.child(hint);
        }
        c = c.child(block);
    }
    c
}

fn search_field(s: &State, k: &Kit) -> El {
    row()
        .w(240.0)
        .h(32.0)
        .px(10.0)
        .gap(8.0)
        .center_y()
        .radius(8.0)
        .fill(k.c.surface_base)
        .child(style::glyph(&icons::SEARCH, 14.0, k.c.icon_muted))
        .child(
            text_input(&s.settings.filter, k.ty.ui)
                .key("settings-filter")
                .label("Search settings")
                .single_line()
                .grow(1.0)
                .placeholder("Search", k.c.text_faint)
                .on_edit(|s: &mut State| &mut s.settings.filter),
        )
}

fn choose_page(s: &mut State, key: &str) {
    s.settings.filter = TextEdit::new("");
    s.settings.section = key.into();
    page_shown(s);
}

fn navigation(s: &State, k: &Kit) -> El {
    let mut nav = col()
        .w(240.0)
        .gap(6.0)
        .pt(28.0)
        .child(style::page_title(k, "Settings"))
        .child(el().h(8.0))
        .child(search_field(s, k))
        .child(el().h(8.0));
    for &(key, title, _, icon) in PAGES {
        let active = s.settings.filter.text.trim().is_empty() && key == s.settings.section;
        nav = nav.child(
            row()
                .key(format!("settings-{key}"))
                .role("button")
                .label(title)
                .checked(active)
                .focusable(true)
                .on_press(move |s: &mut State| choose_page(s, key))
                .w_full()
                .h(38.0)
                .radius(8.0)
                .px(12.0)
                .gap(12.0)
                .center_y()
                .fill(if active {
                    k.c.surface_hover
                } else {
                    rune::Color::TRANSPARENT
                })
                .hover_fill(k.c.hover)
                .press_fill(k.c.pressed)
                .child(style::glyph(
                    icon,
                    16.0,
                    if active {
                        k.c.icon_accent
                    } else {
                        k.c.icon_muted
                    },
                ))
                .child(text(title).font(k.ty.ui_medium).color(k.c.text_base)),
        );
    }
    el().w(240.0)
        .h_full()
        .scroll(ScrollSpec::default())
        .child(nav)
}

fn tabs(s: &State, k: &Kit) -> El {
    let labels: Vec<&str> = PAGES.iter().map(|p| p.2).collect();
    let searching = !s.settings.filter.text.trim().is_empty();
    let selected = if searching {
        None
    } else {
        PAGES.iter().position(|p| p.0 == s.settings.section)
    };
    SegmentedControl::new(&labels, selected)
        .as_tabs()
        .fit()
        .label("Settings pages")
        .on_pick(|s: &mut State, i: usize, _tx: &mut Tx| {
            choose_page(s, PAGES[i].0);
        })
        .build(k)
}

/// Every row matching the search, page by page.
fn search_results(s: &State, k: &Kit, layer: &mut Vec<El>, query: &str) -> El {
    let words: Vec<String> = query
        .to_lowercase()
        .split_whitespace()
        .map(String::from)
        .collect();
    let mut groups = Vec::new();
    for &(key, title, _, _) in PAGES {
        let page = page(s, k, layer, key);
        for (g, advanced) in page
            .groups
            .into_iter()
            .map(|g| (g, false))
            .chain(page.advanced.into_iter().map(|g| (g, true)))
        {
            let rows: Vec<Row> = g
                .rows
                .into_iter()
                .filter(|r| {
                    let hay = r.words.to_lowercase();
                    words.iter().all(|w| hay.contains(w.as_str()))
                })
                .collect();
            if !rows.is_empty() {
                let place = if advanced {
                    format!("{title} › Advanced › {}", g.title)
                } else if g.title.is_empty() {
                    title.to_string()
                } else {
                    format!("{title} › {}", g.title)
                };
                groups.push(Group::new(&place, rows));
            }
        }
    }
    if groups.is_empty() {
        style::dim_text(k, format!("Nothing matches “{}”.", query.trim()))
    } else {
        groups_view(k, groups)
    }
}

pub fn view(s: &State, cx: &mut Cx<State>) -> El {
    let k = style::kit(cx.system_dark());
    let mut layer = Vec::new();
    let query = s.settings.filter.text.trim().to_owned();

    // A split or popped-out tab can be much narrower than the main window.
    let width = cx.layout_size("settings").map_or(1000.0, |size| size[0]);
    let wide = width >= 920.0;
    let title = if query.is_empty() {
        PAGES
            .iter()
            .find(|p| p.0 == s.settings.section)
            .map_or("Settings", |p| p.1)
    } else {
        "Search results"
    };
    let mut body = col()
        .w_full()
        .max_w(720.0)
        .px(if width < 640.0 { 16.0 } else { 32.0 })
        .pt(28.0)
        .pb(48.0)
        .gap(20.0);
    body = if wide {
        body.child(style::page_title(k, title))
    } else if width >= 640.0 {
        body.child(
            row()
                .w_full()
                .center_y()
                .child(tabs(s, k))
                .child(el().grow(1.0))
                .child(search_field(s, k)),
        )
    } else {
        body.child(search_field(s, k)).child(tabs(s, k))
    };

    if !s.settings.loaded {
        body = body.child(style::dim_text(k, "Loading…"));
    } else if !query.is_empty() {
        body = body.child(search_results(s, k, &mut layer, &query));
    } else {
        let section = s.settings.section.clone();
        let page = page(s, k, &mut layer, &section);
        for notice in page.notices {
            body = body.child(notice);
        }
        body = body.child(groups_view(k, page.groups));
        if !page.advanced.is_empty() {
            let open = s.settings.advanced_open.contains(&section);
            let toggle_key = section.clone();
            body = body.child(row().w_full().child(
                style::disclosure(k, "settings-advanced", "Advanced", open).on_press(
                    move |s: &mut State| {
                        if !s.settings.advanced_open.remove(&toggle_key) {
                            s.settings.advanced_open.insert(toggle_key.clone());
                        }
                    },
                ),
            ));
            if open {
                body = body.child(groups_view(k, page.advanced));
            }
        }
    }

    let section = if !wide || query.is_empty() {
        s.settings.section.as_str()
    } else {
        "search"
    };
    let content = row()
        .w_full()
        .max_w(if wide { 1000.0 } else { 720.0 })
        .h_full()
        .pl(if wide { 16.0 } else { 0.0 })
        .gap(8.0)
        .children(wide.then(|| navigation(s, k)))
        .child(
            el().key(format!("settings-content-{section}"))
                .grow(1.0)
                .min_w(0.0)
                .h_full()
                .scroll(ScrollSpec::default())
                .child(body),
        );
    rune_kit::root(
        col()
            .key("settings")
            .items_center()
            .w_full()
            .h_full()
            .fill(k.c.bg_base)
            .child(content),
        layer,
    )
}
