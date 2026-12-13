//! What one organ object (a manual, stop, piston, swell...) receives, sends and which computer key
//! works it, as a dialog. Changes apply with Apply or OK; Listen fills an event from what is
//! played.

use std::collections::HashMap;

use rune::{col, el, row, text, Cx, El, Tx};
use rune_kit::{
    Button, ButtonVariant, Callout, CalloutVariant, ControlSize, Dialog as KitDialog, IconButton,
    IconButtonVariant, Kit, NumberField, NumberFieldState, SegmentedControl, Select, SelectOption,
    SelectState, Switch,
};
use serde_json::{json, Value};

use crate::app::State;
use crate::icons;
use crate::ui::style;

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum Page {
    Receive,
    Send,
    Division,
    Shortcut,
}

impl Page {
    fn key(self) -> &'static str {
        match self {
            Page::Receive => "receiver",
            Page::Send => "sender",
            Page::Division => "divisionSender",
            Page::Shortcut => "shortcut",
        }
    }

    fn label(self) -> &'static str {
        match self {
            Page::Receive => "Receive",
            Page::Send => "Send",
            Page::Division => "Send division",
            Page::Shortcut => "Computer key",
        }
    }
}

pub struct MidiDialog {
    pub id: i64,
    /// The object as the engine described it (types, limits, devices)
    pub info: Value,
    pub pages: Vec<Page>,
    pub page: Page,
    /// The events being edited, per page
    pub events: HashMap<Page, Vec<Value>>,
    /// Which event of each page shows
    pub current: HashMap<Page, usize>,
    pub shortcut: (u64, u64),
    pub keys: Vec<(String, u64)>,
    /// What to do now, while listening
    pub instruction: Option<String>,
    pub changed: bool,
    pub fields: HashMap<String, NumberFieldState>,
    pub pickers: HashMap<String, SelectState>,
}

impl MidiDialog {
    fn new(id: i64, info: Value, keys: Vec<(String, u64)>) -> MidiDialog {
        let mut pages = Vec::new();
        let mut events = HashMap::new();
        for page in [Page::Receive, Page::Send, Page::Division] {
            if let Some(part) = info.get(page.key()) {
                pages.push(page);
                events.insert(page, part["events"].as_array().cloned().unwrap_or_default());
            }
        }
        let shortcut = info.get("shortcut").map(|s| {
            (
                s["key"].as_u64().unwrap_or(0),
                s["minus"].as_u64().unwrap_or(0),
            )
        });
        if shortcut.is_some() {
            pages.push(Page::Shortcut);
        }
        let page = pages.first().copied().unwrap_or(Page::Receive);
        MidiDialog {
            id,
            info,
            pages,
            page,
            events,
            current: HashMap::new(),
            shortcut: shortcut.unwrap_or((0, 0)),
            keys,
            instruction: None,
            changed: false,
            fields: HashMap::new(),
            pickers: HashMap::new(),
        }
    }

    /// What the engine's MIDI learner reports: an instruction, or the events it heard.
    pub fn on_learn_event(&mut self, ev: &Value) {
        if ev["id"].as_i64() != Some(self.id) {
            return;
        }
        if let Some(instruction) = ev.get("instruction").and_then(Value::as_str) {
            self.instruction = if instruction.is_empty() {
                None
            } else {
                Some(instruction.to_owned())
            };
        }
        if let Some(events) = ev.get("events").and_then(Value::as_array) {
            self.instruction = None;
            let current = self.index(Page::Receive);
            self.events.insert(Page::Receive, events.clone());
            self.current
                .insert(Page::Receive, current.min(events.len().saturating_sub(1)));
            self.changed = true;
            self.fields.clear();
        }
    }

    fn index(&self, page: Page) -> usize {
        let n = self.events.get(&page).map_or(0, Vec::len);
        self.current
            .get(&page)
            .copied()
            .unwrap_or(0)
            .min(n.saturating_sub(1))
    }

    fn event(&self, page: Page) -> Option<&Value> {
        self.events.get(&page)?.get(self.index(page))
    }

    fn event_mut(&mut self, page: Page) -> Option<&mut Value> {
        let i = self.index(page);
        self.events.get_mut(&page)?.get_mut(i)
    }

    fn request(&self) -> Value {
        let mut r = json!({"cmd": "setMidiObject", "id": self.id});
        for page in [Page::Receive, Page::Send, Page::Division] {
            if let Some(events) = self.events.get(&page) {
                r[page.key()] = json!({"events": events});
            }
        }
        if self.pages.contains(&Page::Shortcut) {
            r["shortcut"] = json!({"key": self.shortcut.0, "minus": self.shortcut.1});
        }
        r
    }
}

impl State {
    /// Opens the MIDI settings of an organ object.
    pub fn open_midi_dialog(&mut self, id: i64, _tx: &mut Tx) {
        let info = self.act(json!({"cmd": "midiObject", "id": id}));
        if info.get("error").is_some() {
            return;
        }
        let keys = self.call(json!({"cmd": "shortcutKeys"}))["keys"]
            .as_array()
            .into_iter()
            .flatten()
            .map(|k| {
                (
                    k["name"].as_str().unwrap_or("").to_owned(),
                    k["value"].as_u64().unwrap_or(0),
                )
            })
            .collect();
        self.stop_listening();
        self.midi_dialog = Some(MidiDialog::new(id, info, keys));
    }

    fn stop_listening(&mut self) {
        if self
            .midi_dialog
            .as_ref()
            .is_some_and(|d| d.instruction.is_some())
        {
            self.post(json!({"cmd": "midiLearnStop"}));
        }
        if let Some(d) = &mut self.midi_dialog {
            d.instruction = None;
        }
    }

    fn apply_midi_dialog(&mut self) {
        let Some(d) = &self.midi_dialog else { return };
        let request = d.request();
        let answer = self.act(request);
        if answer.get("error").is_none() {
            if let Some(d) = &mut self.midi_dialog {
                d.changed = false;
            }
            if self.midi_objects.is_some() {
                self.refresh_midi_objects();
            }
            self.refresh_state();
        }
    }

    fn close_midi_dialog(&mut self) {
        self.stop_listening();
        self.midi_dialog = None;
    }
}

/// A whole-number field for one value of the shown event.
#[allow(clippy::too_many_arguments)]
fn number(
    d: &MidiDialog,
    k: &Kit,
    page: Page,
    field: &'static str,
    label: &str,
    min: i64,
    max: i64,
    width: f32,
) -> El {
    let value = d.event(page).and_then(|e| e[field].as_i64()).unwrap_or(min);
    let key = format!("{}-{}-{field}", page.key(), d.index(page));
    let state = d
        .fields
        .get(&key)
        .cloned()
        .unwrap_or_else(|| NumberFieldState::new(Some(value as f64)));
    let lens_key = key.clone();
    let control = NumberField::new(&state)
        .integer()
        .range(min as f64..=max as f64)
        .allow_empty(false)
        .stepper(true)
        .width(Some(width))
        .label(label.to_owned())
        .controlled_value(Some(value as f64))
        .on_edit(move |s: &mut State| {
            let d = s.midi_dialog.as_mut().expect("the MIDI dialog is open");
            d.fields
                .entry(lens_key.clone())
                .or_insert_with(|| NumberFieldState::new(None))
        })
        .on_change(move |s: &mut State, v: Option<f64>| {
            if let (Some(d), Some(v)) = (&mut s.midi_dialog, v) {
                if let Some(e) = d.event_mut(page) {
                    e[field] = json!(v.round() as i64);
                    d.changed = true;
                }
            }
        })
        .build(k);
    field_row(k, label, control)
}

fn field_row(k: &Kit, label: &str, control: El) -> El {
    row()
        .w_full()
        .min_h(40.0)
        .gap(16.0)
        .center_y()
        .child(
            text(label.to_owned())
                .font(k.ty.ui)
                .color(k.c.text_muted)
                .w(170.0),
        )
        .child(control)
}

/// A select over (value, label) pairs, writing the value into the shown event's `field`.
fn choice(
    d: &MidiDialog,
    k: &Kit,
    layer: &mut Vec<El>,
    page: Page,
    field: &'static str,
    label: &str,
    options: Vec<(i64, String)>,
) -> El {
    let value = d.event(page).and_then(|e| e[field].as_i64()).unwrap_or(0);
    let opts: Vec<SelectOption> = options
        .iter()
        .map(|(v, l)| SelectOption::new(v.to_string(), l.clone()))
        .collect();
    let key = format!("midi-{}-{field}", page.key());
    let state = d.pickers.get(&key).cloned().unwrap_or_default();
    let lens_key = key.clone();
    let select = Select::options(key, &opts)
        .current(Some(&value.to_string()))
        .open_state(&state, move |s: &mut State| {
            let d = s.midi_dialog.as_mut().expect("the MIDI dialog is open");
            d.pickers.entry(lens_key.clone()).or_default()
        })
        .width(300.0)
        .max_height(360.0)
        .on_choose(move |s: &mut State, id: &str, _tx: &mut Tx| {
            if let (Some(d), Ok(v)) = (&mut s.midi_dialog, id.parse::<i64>()) {
                if let Some(e) = d.event_mut(page) {
                    e[field] = json!(v);
                    d.changed = true;
                    d.fields.clear();
                }
            }
        })
        .build(k, layer);
    field_row(k, label, select)
}

fn channels(any: bool) -> Vec<(i64, String)> {
    let mut list = Vec::new();
    if any {
        list.push((-1, "Any channel".to_owned()));
    }
    list.extend((1..=16).map(|c| (c, format!("Channel {c}"))));
    list
}

fn event_editor(d: &MidiDialog, k: &Kit, layer: &mut Vec<El>, page: Page) -> El {
    let part = &d.info[page.key()];
    let receive = page == Page::Receive;
    let Some(event) = d.event(page) else {
        return col()
            .w_full()
            .py(24.0)
            .gap(6.0)
            .items_center()
            .child(
                text("Nothing set")
                    .font(k.ty.body_medium)
                    .color(k.c.text_base),
            )
            .child(style::dim_text(
                k,
                if receive {
                    "Add an event, or press Listen and play the key, stop or pedal."
                } else {
                    "Add an event to send."
                },
            ));
    };
    let ty = event["type"].as_i64().unwrap_or(0);
    let info = &part["typeInfo"][ty.to_string()];
    let has = |f: &str| info[f].as_bool().unwrap_or(false);
    let max = |f: &str, default: i64| info[f].as_i64().unwrap_or(default);
    let label = |f: &str, default: &str| info[f].as_str().unwrap_or(default).to_owned();

    let devices: Vec<(i64, String)> = part["devices"]
        .as_array()
        .into_iter()
        .flatten()
        .map(|dv| {
            let name = dv["name"].as_str().unwrap_or("").to_owned();
            let missing = dv["missing"].as_bool().unwrap_or(false);
            (
                dv["id"].as_i64().unwrap_or(0),
                if missing {
                    format!("{name} (not connected)")
                } else {
                    name
                },
            )
        })
        .collect();
    let types: Vec<(i64, String)> = part["types"]
        .as_array()
        .into_iter()
        .flatten()
        .map(|t| {
            (
                t["value"].as_i64().unwrap_or(0),
                t["label"].as_str().unwrap_or("").to_owned(),
            )
        })
        .collect();

    let mut c = col().w_full().gap(4.0);
    c = c.child(choice(d, k, layer, page, "deviceId", "Device", devices));
    c = c.child(choice(d, k, layer, page, "type", "Event", types));
    if ty != 0 {
        if has("channel") {
            c = c.child(choice(
                d,
                k,
                layer,
                page,
                "channel",
                "Channel",
                channels(receive),
            ));
        }
        if has("key") {
            let min = if receive {
                info["keyMin"].as_i64().unwrap_or(0)
            } else {
                info["keyMin"].as_i64().unwrap_or(0)
            };
            c = c.child(number(
                d,
                k,
                page,
                "key",
                &label("keyLabel", "Data"),
                min,
                max("keyMax", 127),
                140.0,
            ));
        }
        if receive && has("lowKey") {
            c = c.child(number(d, k, page, "lowKey", "Lowest key", 0, 127, 140.0));
        }
        if receive && has("highKey") {
            c = c.child(number(d, k, page, "highKey", "Highest key", 0, 127, 140.0));
        }
        if has("low") {
            c = c.child(number(
                d,
                k,
                page,
                "lowValue",
                &label("lowLabel", "Lower limit"),
                0,
                max("lowMax", 127),
                140.0,
            ));
        }
        if has("high") {
            c = c.child(number(
                d,
                k,
                page,
                "highValue",
                &label("highLabel", "Upper limit"),
                0,
                max("highMax", 127),
                140.0,
            ));
        }
        if receive && has("debounce") {
            c = c.child(number(
                d,
                k,
                page,
                "debounce",
                "Debounce (ms)",
                0,
                3000,
                140.0,
            ));
        }
        if !receive && has("start") {
            c = c.child(number(
                d,
                k,
                page,
                "start",
                "Start",
                0,
                max("startMax", 127),
                140.0,
            ));
        }
        if !receive && has("length") {
            c = c.child(number(
                d,
                k,
                page,
                "length",
                "Length",
                0,
                max("lengthMax", 127),
                140.0,
            ));
        }
        if !receive && has("noteOff") {
            let on = event["noteOff"].as_bool().unwrap_or(true);
            let switch = Switch::new(on)
                .label("Send note off")
                .hide_label()
                .on_toggle(move |s: &mut State| {
                    if let Some(d) = &mut s.midi_dialog {
                        if let Some(e) = d.event_mut(page) {
                            e["noteOff"] = json!(!on);
                            d.changed = true;
                        }
                    }
                })
                .build(k);
            c = c.child(field_row(k, "Send note off", switch));
        }
    }
    c
}

/// The event list header: which event shows, and adding or removing one.
fn event_nav(d: &MidiDialog, k: &Kit, page: Page) -> El {
    let n = d.events.get(&page).map_or(0, Vec::len);
    let i = d.index(page);
    let step = |glyph: &'static rune::Icon, help: &str, to: usize, disabled: bool| {
        IconButton::new(glyph)
            .control_size(ControlSize::Small)
            .variant(IconButtonVariant::GhostMuted)
            .help(help.to_owned())
            .disabled(disabled)
            .on_press(move |s: &mut State| {
                if let Some(d) = &mut s.midi_dialog {
                    d.current.insert(page, to);
                    d.fields.clear();
                }
            })
            .build(k)
    };
    let add = Button::new("Add event")
        .control_size(ControlSize::Small)
        .variant(ButtonVariant::Outline)
        .leading(style::glyph(&icons::PLUS, 13.0, k.c.icon_base))
        .on_press(move |s: &mut State| {
            if let Some(d) = &mut s.midi_dialog {
                let list = d.events.entry(page).or_default();
                let template = list.last().cloned().unwrap_or_else(|| {
                    if page == Page::Receive {
                        json!({"deviceId": 0, "type": 0, "channel": -1, "key": 0, "lowKey": 0, "highKey": 127, "lowValue": 0, "highValue": 127, "debounce": 0})
                    } else {
                        json!({"deviceId": 0, "type": 0, "channel": 1, "key": 1, "lowValue": 0, "highValue": 127, "start": 0, "length": 0, "noteOff": true})
                    }
                });
                list.push(template);
                let last = list.len() - 1;
                d.current.insert(page, last);
                d.changed = true;
                d.fields.clear();
            }
        })
        .build(k);
    let remove = IconButton::new(&icons::TRASH)
        .control_size(ControlSize::Small)
        .variant(IconButtonVariant::GhostMuted)
        .help("Remove this event")
        .disabled(n == 0)
        .on_press(move |s: &mut State| {
            if let Some(d) = &mut s.midi_dialog {
                let i = d.index(page);
                if let Some(list) = d.events.get_mut(&page) {
                    if i < list.len() {
                        list.remove(i);
                        d.changed = true;
                        d.fields.clear();
                    }
                }
            }
        })
        .build(k);
    row()
        .w_full()
        .gap(6.0)
        .center_y()
        .child(step(
            &icons::CHEVRON_LEFT,
            "Previous event",
            i.saturating_sub(1),
            i == 0,
        ))
        .child(
            text(if n == 0 {
                "No events".to_owned()
            } else {
                format!("Event {} of {n}", i + 1)
            })
            .font(k.ty.ui_medium)
            .color(k.c.text_base)
            .min_w(96.0)
            .align(rune::Align::Center),
        )
        .child(step(&icons::CHEVRON_RIGHT, "Next event", i + 1, i + 1 >= n))
        .child(el().grow(1.0))
        .child(remove)
        .child(add)
}

fn listen_bar(d: &MidiDialog, k: &Kit) -> El {
    let index = d.index(Page::Receive);
    let listening = d.instruction.is_some();
    let start = |advanced: bool| {
        move |s: &mut State| {
            let Some(d) = &mut s.midi_dialog else { return };
            if d.events.get(&Page::Receive).is_none_or(|l| l.is_empty()) {
                d.events.insert(
                    Page::Receive,
                    vec![json!({"deviceId": 0, "type": 0, "channel": -1})],
                );
            }
            let request = json!({
                "cmd": "midiLearn",
                "id": d.id,
                "events": d.events[&Page::Receive],
                "index": index,
                "advanced": advanced,
            });
            d.instruction = Some("Listening…".into());
            s.act(request);
        }
    };
    if listening {
        Callout::new()
            .description(d.instruction.clone().unwrap_or_default())
            .variant(CalloutVariant::Info)
            .action(
                Button::new("Stop")
                    .control_size(ControlSize::Small)
                    .variant(ButtonVariant::Outline)
                    .on_press(|s: &mut State| s.stop_listening())
                    .build(k),
            )
            .build(k)
    } else {
        row()
            .w_full()
            .gap(8.0)
            .center_y()
            .child(
                Button::new("Listen")
                    .control_size(ControlSize::Small)
                    .variant(ButtonVariant::Submit)
                    .leading(style::glyph(&icons::MIDI, 13.0, k.c.submit_fg))
                    .help("Fill this event from the next MIDI event played")
                    .on_press(start(false))
                    .build(k),
            )
            .child(
                Button::new("Detect range…")
                    .control_size(ControlSize::Small)
                    .variant(ButtonVariant::Outline)
                    .help("Play the lowest and highest keys (or the closed and open swell, or on then off) to detect a whole range")
                    .on_press(start(true))
                    .build(k),
            )
    }
}

fn shortcut_page(d: &MidiDialog, k: &Kit, layer: &mut Vec<El>) -> El {
    let mut options = vec![SelectOption::new("0", "None")];
    options.extend(
        d.keys
            .iter()
            .map(|(name, v)| SelectOption::new(v.to_string(), name.clone())),
    );
    let has_minus = d.info["shortcut"]["hasMinus"].as_bool().unwrap_or(false);
    let picker = |key: &'static str, value: u64, minus: bool, layer: &mut Vec<El>| {
        let state = d.pickers.get(key).cloned().unwrap_or_default();
        Select::options(key, &options)
            .current(Some(&value.to_string()))
            .open_state(&state, move |s: &mut State| {
                s.midi_dialog
                    .as_mut()
                    .expect("the MIDI dialog is open")
                    .pickers
                    .entry(key.into())
                    .or_default()
            })
            .width(220.0)
            .max_height(360.0)
            .on_choose(move |s: &mut State, id: &str, _tx: &mut Tx| {
                if let Some(d) = &mut s.midi_dialog {
                    let v = id.parse().unwrap_or(0);
                    if minus {
                        d.shortcut.1 = v;
                    } else {
                        d.shortcut.0 = v;
                    }
                    d.changed = true;
                }
            })
            .build(k, layer)
    };
    let mut c = col()
        .w_full()
        .gap(4.0)
        .child(style::dim_text(
            k,
            "A key of the computer keyboard that works this control while its panel has focus.",
        ))
        .child(field_row(
            k,
            if has_minus { "Open more" } else { "Key" },
            picker("shortcut-key", d.shortcut.0, false, layer),
        ));
    if has_minus {
        c = c.child(field_row(
            k,
            "Close more",
            picker("shortcut-minus", d.shortcut.1, true, layer),
        ));
    }
    c
}

pub fn view(s: &State, cx: &mut Cx<State>, layer: &mut Vec<El>) {
    let Some(d) = &s.midi_dialog else { return };
    let k = style::kit(cx.system_dark());
    let title = format!("MIDI: {}", d.info["name"].as_str().unwrap_or(""));
    let subtitle = [
        d.info["type"].as_str().unwrap_or(""),
        d.info["path"].as_str().unwrap_or(""),
    ]
    .iter()
    .filter(|x| !x.is_empty())
    .copied()
    .collect::<Vec<_>>()
    .join(" · ");

    let labels: Vec<&str> = d.pages.iter().map(|p| p.label()).collect();
    let selected = d.pages.iter().position(|p| *p == d.page);
    let pages = d.pages.clone();
    let tabs = SegmentedControl::new(&labels, selected)
        .as_tabs()
        .fit()
        .on_pick(move |s: &mut State, i: usize, _tx: &mut Tx| {
            s.stop_listening();
            if let (Some(d), Some(p)) = (&mut s.midi_dialog, pages.get(i)) {
                d.page = *p;
                d.fields.clear();
            }
        })
        .build(k);

    let page = d.page;
    let body = match page {
        Page::Shortcut => shortcut_page(d, k, layer),
        _ => {
            let mut c = col().w_full().gap(12.0).child(event_nav(d, k, page));
            if page == Page::Receive {
                c = c.child(listen_bar(d, k));
            }
            c.child(el().h(1.0).w_full().fill(k.c.border_weak))
                .child(event_editor(d, k, layer, page))
        }
    };

    let footer = row()
        .w_full()
        .gap(8.0)
        .center_y()
        .child(
            Button::new("Reset to default")
                .variant(ButtonVariant::Ghost)
                .help("Use the MIDI settings this kind of object starts with")
                .on_press(|s: &mut State, tx: &mut Tx| {
                    let Some(id) = s.midi_dialog.as_ref().map(|d| d.id) else {
                        return;
                    };
                    s.act(json!({"cmd": "midiToInitial", "id": id}));
                    s.open_midi_dialog(id, tx);
                })
                .build(k),
        )
        .child(el().grow(1.0))
        .child(
            Button::new("Cancel")
                .variant(ButtonVariant::Ghost)
                .on_press(|s: &mut State| s.close_midi_dialog())
                .build(k),
        )
        .child(
            Button::new("Apply")
                .variant(ButtonVariant::Outline)
                .disabled(!d.changed)
                .on_press(|s: &mut State| s.apply_midi_dialog())
                .build(k),
        )
        .child(
            Button::new("OK")
                .variant(ButtonVariant::Submit)
                .on_press(|s: &mut State| {
                    if s.midi_dialog.as_ref().is_some_and(|d| d.changed) {
                        s.apply_midi_dialog();
                    }
                    s.close_midi_dialog();
                })
                .build(k),
        );

    KitDialog::new("midi-dialog", title)
        .open(true)
        .modal(true)
            .body_padded(true)
        .width(620.0)
        .fit()
        .description(subtitle)
        .child(col().w_full().gap(16.0).child(tabs).child(body))
        .footer(footer)
        .on_close(|s: &mut State| s.close_midi_dialog())
        .build(k, layer);
}
