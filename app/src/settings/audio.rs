//! Audio: where the organ plays and how quickly it answers.

use rune::{col, el, row, text, text_input, El, TextEdit, Tx};
use rune_kit::{
    Button, ButtonVariant, Callout, ControlSize, IconButton, IconButtonVariant, Kit,
    SegmentedControl, Select, SelectOption, Switch,
};
use serde_json::{json, Value};

use super::rows::{self, row_help, row_of, row_sub};
use super::{refresh_devices, refresh_jack, Group, Page, Row};
use crate::app::State;
use crate::icons;
use crate::names;
use crate::ui::style;

/// GrandOrgue's own JACK client.
pub const JACK_DEVICE: &str = "Jack: Native Output";

/// The latency choices: (name, samples per buffer, desired latency in ms).
const PRESETS: [(&str, u64, u64); 3] =
    [("Fast", 256, 10), ("Balanced", 512, 25), ("Safe", 1024, 50)];

const OUTPUT_WORDS: &str =
    "output device sound card speakers headphones interface jack pipewire alsa default";
const LATENCY_WORDS: &str =
    "latency lag delay buffer response speed crackling crackles dropouts glitches";

fn is_jack(name: &str) -> bool {
    name.eq_ignore_ascii_case(JACK_DEVICE)
}

fn device_info(s: &State, name: &str) -> Value {
    s.settings
        .devices
        .iter()
        .flatten()
        .find(|d| d["name"].as_str() == Some(name) || d["logicalName"].as_str() == Some(name))
        .cloned()
        .unwrap_or(Value::Null)
}

fn reload_values(s: &mut State) {
    if let Some(e) = s.engine.clone() {
        s.settings.reload(&e);
    }
}

/// Points the output at a device (a `setOutputDevice` request), then rereads what changed.
fn apply_output(s: &mut State, request: Value) {
    let answer = s.act(request);
    if answer.get("devices").is_some() {
        s.settings.audio = answer;
    }
    reload_values(s);
    s.refresh_state();
}

/// Plays through JACK at the server's own rate and buffer size, which JACK requires.
pub fn use_jack(s: &mut State) {
    refresh_jack(s);
    let jack = s.settings.jack.clone().unwrap_or(Value::Null);
    let mut request = json!({"cmd": "setOutputDevice", "device": JACK_DEVICE, "info": device_info(s, JACK_DEVICE)});
    if let Some(rate) = jack["sampleRate"].as_u64().filter(|v| *v > 0) {
        request["sampleRate"] = json!(rate);
    }
    if let Some(n) = jack["samplesPerBuffer"].as_u64().filter(|v| *v > 0) {
        request["samplesPerBuffer"] = json!(n);
    }
    s.settings.other_device = false;
    apply_output(s, request);
}

fn use_default(s: &mut State) {
    s.settings.other_device = false;
    apply_output(s, json!({"cmd": "setOutputDevice", "device": ""}));
}

/// Applies a latency choice to the current device.
fn use_preset(s: &mut State, samples: u64, latency: u64) {
    let device = s.es.sound.device.clone();
    let info = device_info(s, &device);
    apply_output(
        s,
        json!({"cmd": "setOutputDevice", "device": device, "info": info, "latency": latency, "samplesPerBuffer": samples}),
    );
}

fn ms(samples: u32, rate: u32) -> f32 {
    samples as f32 * 1000.0 / rate.max(1) as f32
}

fn ms_text(v: f32) -> String {
    if v < 10.0 {
        format!("{v:.1} ms")
    } else {
        format!("{v:.0} ms")
    }
}

/// The latency the device reports, or what the buffer alone takes.
pub fn latency_text(s: &State) -> String {
    let sound = &s.es.sound;
    if sound.latency_ms > 0 {
        format!("{} ms", sound.latency_ms)
    } else {
        ms_text(ms(sound.samples_per_buffer, sound.sample_rate))
    }
}

fn jack_value(s: &State, key: &str) -> u32 {
    s.settings
        .jack
        .as_ref()
        .and_then(|j| j[key].as_u64())
        .unwrap_or(0) as u32
}

fn jack_available(s: &State) -> bool {
    s.settings
        .jack
        .as_ref()
        .is_some_and(|j| j["available"].as_bool().unwrap_or(false))
}

fn pipewire(s: &State) -> bool {
    s.settings
        .jack
        .as_ref()
        .is_some_and(|j| j["pipeWire"].as_bool().unwrap_or(false))
}

fn button(k: &Kit, label: &str, f: impl Fn(&mut State) + 'static) -> El {
    let key = format!("fix-{}", label.to_lowercase().replace(' ', "-").replace('\'', ""));
    Button::new(label.to_owned())
        .variant(ButtonVariant::Outline)
        .on_press(f)
        .build(k)
        .key(key)
}

/// What stops the sound, and the way to fix it.
fn notices(s: &State, k: &Kit) -> Vec<El> {
    let sound = &s.es.sound;
    let mut out = Vec::new();
    if s.engine.is_none() {
        return out;
    }
    let (jack_samples, jack_rate) = (
        jack_value(s, "samplesPerBuffer"),
        jack_value(s, "sampleRate"),
    );
    if !sound.open && !sound.error.is_empty() {
        let error = sound.error.to_lowercase();
        let callout = if is_jack(&sound.device)
            && error.contains("wants a different")
            && jack_samples > 0
        {
            Callout::warning()
                .title("JACK needs other settings")
                .description(if jack_rate != sound.sample_rate {
                    format!(
                        "JACK plays {jack_samples} samples at a time at {} kHz; GrandOrgue is set to {} samples at {} kHz.",
                        jack_rate as f32 / 1000.0,
                        sound.samples_per_buffer,
                        sound.sample_rate as f32 / 1000.0
                    )
                } else {
                    format!(
                        "JACK plays {jack_samples} samples at a time; GrandOrgue is set to {}.",
                        sound.samples_per_buffer
                    )
                })
                .action(button(k, "Use JACK's settings", use_jack))
        } else if error.contains("not found") {
            Callout::danger()
                .title("The output device isn't connected")
                .description(names::audio_short(&sound.device))
                .action(button(k, "Use the system default", use_default))
        } else {
            Callout::danger()
                .title("No sound")
                .description(sound.error.lines().next().unwrap_or("").to_owned())
                .action(button(k, "Try again", refresh_devices))
        };
        out.push(callout.build(k));
    } else if sound.open
        && is_jack(&sound.device)
        && jack_samples > 0
        && jack_samples != sound.samples_per_buffer
    {
        out.push(
            Callout::info()
                .title(format!("JACK now plays {jack_samples} samples at a time"))
                .description(format!(
                    "GrandOrgue still works in blocks of {}, so it answers no faster.",
                    sound.samples_per_buffer
                ))
                .action(button(k, "Match JACK", use_jack))
                .build(k),
        );
    }
    out
}

fn radio_mark(k: &Kit, on: bool) -> El {
    let ring = el()
        .size(18.0, 18.0)
        .radius(9.0)
        .border(1.5, if on { k.c.text_accent } else { k.c.border_base })
        .center();
    if on {
        ring.child(el().size(8.0, 8.0).radius(4.0).fill(k.c.text_accent))
    } else {
        ring
    }
}

/// One choice of a list, as a whole row to press.
fn option(
    k: &Kit,
    key: &str,
    on: bool,
    title: &str,
    sub: &str,
    badge: Option<&str>,
    press: impl Fn(&mut State, &mut Tx) + 'static,
) -> El {
    let title_row = row()
        .gap(8.0)
        .center_y()
        .child(text(title.to_owned()).font(k.ty.body).color(k.c.text_base))
        .children(badge.map(|b| style::badge(k, b, k.c.text_accent)));
    row()
        .key(key.to_owned())
        .w_full()
        .min_h(56.0)
        .px(16.0)
        .py(10.0)
        .gap(14.0)
        .center_y()
        .hover_fill(k.c.hover)
        .role("radio")
        .checked(on)
        .focusable(true)
        .label(title.to_owned())
        .on_press(press)
        .child(radio_mark(k, on))
        .child(
            col()
                .gap(2.0)
                .grow(1.0)
                .shrink()
                .min_w(0.0)
                .child(title_row)
                .child(
                    text(sub.to_owned())
                        .font(k.ty.text_small)
                        .color(k.c.text_muted)
                        .wrap(),
                ),
        )
}

fn output(s: &State, k: &Kit, layer: &mut Vec<El>) -> Group {
    let current = s.es.sound.device.clone();
    let jack_ok = jack_available(s);
    let on_jack = is_jack(&current);
    let on_default = current.is_empty() && !s.settings.other_device;
    let on_other = !on_jack && !on_default;
    let mut rows = Vec::new();

    if jack_ok || on_jack {
        let sub = if pipewire(s) {
            "Plays straight into PipeWire, for the shortest delay"
        } else {
            "Plays straight into the JACK server, for the shortest delay"
        };
        rows.push(Row {
            words: format!("JACK native {sub} {OUTPUT_WORDS}"),
            el: option(
                k,
                "out-jack",
                on_jack,
                "JACK",
                sub,
                Some("Recommended"),
                |s, _| use_jack(s),
            ),
        });
    }
    rows.push(Row {
        words: format!("System default shared {OUTPUT_WORDS}"),
        el: option(
            k,
            "out-default",
            on_default,
            "System default",
            "Shared with other programs; slower to answer",
            None,
            |s, _| use_default(s),
        ),
    });
    let mut other = option(
        k,
        "out-other",
        on_other,
        "Another device",
        "A particular sound card or interface",
        None,
        |s, _| s.settings.other_device = true,
    );
    if on_other {
        let devices: Vec<&Value> = s
            .settings
            .devices
            .iter()
            .flatten()
            .filter(|d| !is_jack(d["name"].as_str().unwrap_or("")))
            .collect();
        let mut options: Vec<SelectOption> = devices
            .iter()
            .map(|d| {
                let name = d["name"].as_str().unwrap_or("");
                let (system, device) = name.rsplit_once(": ").unwrap_or(("", name));
                SelectOption::new(name.to_owned(), device.to_owned())
                    .detail(system.replace(": ", ", "))
            })
            .collect();
        if !current.is_empty()
            && !devices.iter().any(|d| {
                d["name"].as_str() == Some(&current) || d["logicalName"].as_str() == Some(&current)
            })
        {
            options.push(SelectOption::new(
                current.clone(),
                format!("{current} (not connected)"),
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
        let select = Select::options("audio-device", &options)
            .current(Some(&shown))
            .open_state(&picker, |s: &mut State| {
                s.settings.pickers.entry("audio-device".into()).or_default()
            })
            .width(360.0)
            .max_height(420.0)
            .on_choose(|s: &mut State, id: &str, _tx: &mut Tx| {
                let info = device_info(s, id);
                apply_output(
                    s,
                    json!({"cmd": "setOutputDevice", "device": id, "info": info}),
                );
            })
            .build(k, layer);
        let refresh = IconButton::new(&icons::REFRESH)
            .control_size(ControlSize::Small)
            .variant(IconButtonVariant::GhostMuted)
            .help("Look for devices again")
            .on_press(|s: &mut State| refresh_devices(s))
            .build(k);
        other = col().w_full().child(other).child(
            row()
                .w_full()
                .pl(48.0)
                .pr(16.0)
                .pb(12.0)
                .gap(6.0)
                .center_y()
                .child(select)
                .child(refresh),
        );
    }
    rows.push(Row {
        words: format!("Another device sound card interface {OUTPUT_WORDS}"),
        el: other,
    });
    Group::new("Output", rows)
}

fn latency(s: &State, k: &Kit) -> Group {
    let sound = &s.es.sound;
    if is_jack(&sound.device) {
        let samples = match jack_value(s, "samplesPerBuffer") {
            0 => sound.samples_per_buffer,
            n => n,
        };
        let rate = match jack_value(s, "sampleRate") {
            0 => sound.sample_rate,
            n => n,
        };
        let by = if pipewire(s) { "PipeWire" } else { "JACK" };
        let value = text(ms_text(ms(samples, rate)))
            .font(k.ty.body_medium)
            .color(k.c.text_base);
        let mut rows = vec![row_sub(
            k,
            "Delay",
            &format!(
                "Set by {by}: {samples} samples at {} kHz",
                rate as f32 / 1000.0
            ),
            value,
            LATENCY_WORDS,
        )];
        if pipewire(s) && samples > 256 {
            rows.push(faster_with_pipewire(s, k));
        }
        return Group::new("Latency", rows);
    }
    let current = sound.samples_per_buffer as u64;
    let labels: Vec<&str> = PRESETS.iter().map(|p| p.0).collect();
    let selected = PRESETS.iter().position(|p| p.1 == current);
    let segmented = SegmentedControl::new(&labels, selected)
        .fit()
        .label("Latency")
        .on_pick(|s: &mut State, i: usize, _tx: &mut Tx| {
            let (_, samples, latency) = PRESETS[i];
            use_preset(s, samples, latency);
        })
        .build(k);
    let sub = match selected {
        Some(_) => format!("{} now", latency_text(s)),
        None => format!(
            "{} now, with {current} samples set under Advanced",
            latency_text(s)
        ),
    };
    Group::new(
        "Latency",
        vec![row_sub(k, "Speed", &sub, segmented, LATENCY_WORDS)],
    )
    .hint(style::hint(
        k,
        "Fast answers soonest. If you hear crackles, choose Balanced or Safe.",
    ))
}

/// How to have PipeWire run faster, for those who want it.
fn faster_with_pipewire(s: &State, k: &Kit) -> Row {
    const COMMAND: &str = "pw-metadata -n settings 0 clock.force-quantum 256";
    let open = s.settings.open.contains("faster");
    let code = row()
        .w_full()
        .gap(8.0)
        .center_y()
        .px(12.0)
        .py(8.0)
        .radius(8.0)
        .fill(k.c.bg_base)
        .child(
            text(COMMAND)
                .font(k.ty.mono)
                .color(k.c.text_base)
                .grow(1.0)
                .selectable(true),
        )
        .child(
            Button::new("Copy")
                .variant(ButtonVariant::Ghost)
                .on_press(|_: &mut State, tx: &mut Tx| tx.copy(COMMAND.to_owned()))
                .build(k),
        );
    let body = col()
        .w_full()
        .gap(10.0)
        .pt(6.0)
        .child(style::dim_text(
            k,
            "PipeWire plays every program in the same blocks. To use 256 samples (about 5 ms) until the computer restarts, run this in a terminal, then press Match JACK.",
        ))
        .child(code)
        .child(row().child(button(k, "Match JACK", use_jack)));
    let header = style::disclosure(k, "faster", "Make it faster", open).on_press(|s: &mut State| {
        if !s.settings.open.remove("faster") {
            s.settings.open.insert("faster".into());
        }
    });
    let mut el = col().w_full().px(10.0).py(6.0).child(row().child(header));
    if open {
        el = el.child(body.px(6.0).pb(8.0));
    }
    Row {
        words: format!("Make it faster quantum pipewire {LATENCY_WORDS}"),
        el,
    }
}

fn advanced(s: &State, k: &Kit, layer: &mut Vec<El>) -> Vec<Group> {
    let rate = s.settings.get("sampleRate").as_u64().unwrap_or(48000);
    let rates = rows::opts(&[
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
                format!(
                    "{n} samples ({})",
                    ms_text(*n as f32 * 1000.0 / rate as f32)
                ),
            )
        })
        .collect();
    let device = s.settings.audio["devices"]
        .get(0)
        .cloned()
        .unwrap_or(Value::Null);
    let desired = device["latency"].as_u64().unwrap_or(50) as i64;
    let desired_control = rows::stepper(k, desired, format!("{desired} ms"), 0, 999, 5, |s, to| {
        let device = s.es.sound.device.clone();
        let info = device_info(s, &device);
        apply_output(
            s,
            json!({"cmd": "setOutputDevice", "device": device, "info": info, "latency": to}),
        );
    });
    let format = Group::new(
        "Format",
        vec![
            row_of(k, "Sample rate", rows::choice(s, k, layer, "sampleRate", &rates, 160.0), "frequency khz"),
            row_of(k, "Samples per buffer", rows::choice(s, k, layer, "samplesPerBuffer", &buffers, 200.0), LATENCY_WORDS),
            row_help(
                k,
                "Desired latency",
                "How much the sound card may buffer beyond one block. Lower is faster but may crackle.",
                desired_control,
                LATENCY_WORDS,
            ),
        ],
    );
    vec![format, systems(s, k), channels(s, k)]
}

/// The audio systems each sound library offers, to hide what isn't wanted.
fn systems(s: &State, k: &Kit) -> Group {
    let mut rows = Vec::new();
    for port in s.settings.audio["ports"].as_array().into_iter().flatten() {
        let port_name = port["port"].as_str().unwrap_or("").to_owned();
        let port_on = port["enabled"].as_bool().unwrap_or(true);
        let apis: Vec<Value> = port["apis"].as_array().cloned().unwrap_or_default();
        let entries: Vec<(String, bool, Option<String>)> = if apis.is_empty() {
            vec![(port_name.clone(), port_on, None)]
        } else {
            apis.iter()
                .map(|a| {
                    let api = a["api"].as_str().unwrap_or("").to_owned();
                    (
                        api.clone(),
                        port_on && a["enabled"].as_bool().unwrap_or(true),
                        Some(api),
                    )
                })
                .collect()
        };
        for (label, on, api) in entries {
            let p = port_name.clone();
            let shown = match (&api, port_name.as_str()) {
                (None, "Jack") => "JACK (GrandOrgue's own)".to_owned(),
                (None, _) => port_name.clone(),
                (Some(a), _) => format!("{a} through {port_name}"),
            };
            let control = Switch::new(on)
                .label(shown.clone())
                .hide_label()
                .on_toggle(move |s: &mut State| {
                    let mut ports = s.settings.audio["ports"].clone();
                    for port in ports.as_array_mut().into_iter().flatten() {
                        if port["port"] == json!(p) {
                            match &api {
                                None => port["enabled"] = json!(!on),
                                Some(a) => {
                                    port["enabled"] = json!(true);
                                    for entry in port["apis"].as_array_mut().into_iter().flatten() {
                                        if entry["api"] == json!(a) {
                                            entry["enabled"] = json!(!on);
                                        }
                                    }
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
            rows.push(row_of(
                k,
                &shown,
                control,
                &format!("{label} audio system api portaudio rtaudio"),
            ));
        }
    }
    Group::new("Audio systems", rows)
}

fn set_devices(s: &mut State, devices: Value) {
    let answer = s.act(json!({"cmd": "setAudio", "devices": devices}));
    if answer.get("devices").is_some() {
        s.settings.audio = answer;
    }
}

fn set_groups(s: &mut State, groups: Vec<Value>) {
    let answer = s.act(json!({"cmd": "setAudio", "groups": groups}));
    if answer.get("devices").is_some() {
        s.settings.audio = answer;
    }
}

/// Which audio group plays on which output channel, for setups beyond stereo.
fn channels(s: &State, k: &Kit) -> Group {
    let audio = &s.settings.audio;
    let groups: Vec<String> = audio["groups"]
        .as_array()
        .into_iter()
        .flatten()
        .filter_map(|g| g.as_str().map(String::from))
        .collect();
    let device = audio["devices"].get(0).cloned().unwrap_or(Value::Null);
    let channels = device["channels"].as_array().cloned().unwrap_or_default();
    let n = channels.len() as i64;
    let mut rows = vec![row_of(
        k,
        "Output channels",
        rows::stepper(k, n, n.to_string(), 1, 32, 1, |s, to| {
            let mut devices = s.settings.audio["devices"].clone();
            if let Some(chs) = devices
                .get_mut(0)
                .and_then(|d| d["channels"].as_array_mut())
            {
                chs.resize(to as usize, json!([]));
            }
            set_devices(s, devices);
        }),
        "speakers surround",
    )];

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
                        .variant(if on {
                            ButtonVariant::Submit
                        } else {
                            ButtonVariant::Ghost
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
                            set_devices(s, devices);
                        })
                        .build(k),
                );
            }
        }
        rows.push(row_of(
            k,
            &format!("Channel {}", ci + 1),
            cells,
            "routing speakers",
        ));
    }

    // the audio groups an organ's ranks can be sent to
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
                        set_groups(s, groups);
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
                .variant(ButtonVariant::Ghost)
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
                        set_groups(s, groups);
                    }
                    s.settings.new_group = TextEdit::new("");
                })
                .build(k),
        );
    rows.push(row_help(
        k,
        "Audio groups",
        "Organs can send ranks to separate groups, such as front and rear speakers.",
        col().gap(8.0).items_end().child(list).child(add),
        "speakers routing",
    ));
    Group::new("Channels", rows)
}

pub fn page(s: &State, k: &Kit, layer: &mut Vec<El>) -> Page {
    Page {
        notices: notices(s, k),
        groups: vec![output(s, k, layer), latency(s, k)],
        advanced: advanced(s, k, layer),
    }
}

/// The audio part of the first-run setup: the same output and latency choices.
pub fn essentials(s: &State, k: &Kit, layer: &mut Vec<El>) -> (Vec<El>, Vec<Group>) {
    (notices(s, k), vec![output(s, k, layer), latency(s, k)])
}
