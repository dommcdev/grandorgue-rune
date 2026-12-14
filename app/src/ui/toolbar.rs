//! The bar across the top. On the left, the organ; in the middle, what an organist adjusts while
//! playing (volume with its meters, transpose, temperament, combination memory); on the right,
//! whether sound and keyboards work, each opening its settings, then panic and the settings.
//! Groups are told apart by space alone; labels are words only where an icon wouldn't do.

use rune::{col, el, row, text, Color, Cx, El, Tx};
use rune_kit::{
    Button, ButtonVariant, ControlSize, IconButton, IconButtonVariant, Kit, Menu, MenuEntry,
    MenuItem, Select, SelectOption, Slider,
};
use serde_json::json;

use crate::app::{Confirmed, Dialog, LoadTarget, State, Then};
use crate::icons;
use crate::names;
use crate::ui::style;
use crate::workspace::Tab;

/// A small `− value +` stepper.
fn stepper(
    k: &Kit,
    key: &str,
    value: String,
    help: &str,
    minus: fn(&mut State, &mut Tx),
    plus: fn(&mut State, &mut Tx),
) -> El {
    let step = |glyph: &'static rune::Icon, label: &str, f: fn(&mut State, &mut Tx)| {
        IconButton::new(glyph)
            .control_size(ControlSize::Small)
            .variant(IconButtonVariant::GhostMuted)
            .help(label.to_owned())
            .on_press(f)
            .build(k)
    };
    row()
        .key(key.to_owned())
        .gap(0.0)
        .center_y()
        .child(step(&icons::MINUS, "Down", minus))
        .child(
            text(value)
                .font(k.ty.ui_medium)
                .color(k.c.text_base)
                .min_w(30.0)
                .align(rune::Align::Center)
                .help(help.to_owned()),
        )
        .child(step(&icons::PLUS, "Up", plus))
}

/// A short muted word naming the control beside it.
fn caption(k: &Kit, s: &str) -> El {
    text(s.to_owned()).font(k.ty.ui).color(k.c.text_muted)
}

fn close_menus(s: &mut State) {
    s.menu_open = None;
    s.submenu = None;
}

/// A menu item that closes the menu and does something.
fn item(
    label: &str,
    glyph: &'static rune::Icon,
    f: impl Fn(&mut State, &mut Tx) + 'static,
) -> MenuItem {
    MenuItem::new(label.to_owned())
        .icon(glyph)
        .on_select_tx(move |s: &mut State, tx: &mut Tx| {
            close_menus(s);
            f(s, tx);
        })
}

fn entry(i: MenuItem) -> MenuEntry {
    MenuEntry::Item(Box::new(i))
}

/// An item opening a submenu of `entries`.
fn submenu(
    s: &State,
    key: &'static str,
    label: &str,
    glyph: &'static rune::Icon,
    entries: Vec<MenuEntry>,
) -> MenuItem {
    MenuItem::new(label.to_owned())
        .icon(glyph)
        .submenu(entries, s.submenu == Some(key))
        .on_submenu(move |s: &mut State, open: bool| {
            s.submenu = if open { Some(key) } else { None };
        })
}

fn app_menu(s: &State, k: &Kit, layer: &mut Vec<El>) -> El {
    let organ = s.es.organ.as_ref();
    let trigger = IconButton::new(&icons::MENU)
        .variant(IconButtonVariant::GhostMuted)
        .help("Menu")
        .on_press(|s: &mut State| {
            s.menu_open = if s.menu_open == Some("app") {
                None
            } else {
                Some("app")
            };
            s.submenu = None;
        })
        .build(k)
        .key("app-menu");
    let mut menu = Menu::new("app-menu-list")
        .trigger(trigger)
        .open(s.menu_open == Some("app"))
        .min_width(240.0)
        .on_close(close_menus)
        .item(item("Open organ…", &icons::FOLDER_OPEN, open_organ_file).shortcut("Ctrl+O"))
        .item(
            item("Organ library", &icons::LIBRARY, |s, tx| {
                s.open_tab(Tab::Library, tx)
            })
            .shortcut("Ctrl+L"),
        )
        .item(item(
            "Install organ package…",
            &icons::PACKAGE,
            install_package,
        ))
        .separator();
    if let Some(organ) = organ {
        let mut cache = vec![];
        if organ.cacheable {
            cache.push(entry(item("Update", &icons::REFRESH, |s, _| {
                s.post(json!({"cmd": "updateCache"}))
            })));
        }
        if organ.cache_present {
            cache.push(entry(item("Delete…", &icons::TRASH, |s, _| {
                s.dialog = Some(Dialog::Confirm {
                    title: "Delete the sample cache?".into(),
                    text: "The organ will load more slowly until the cache is made again.".into(),
                    confirm: "Delete".into(),
                    then: Confirmed::DeleteCache,
                });
            })));
        }
        menu = menu
            .item(item("Save organ settings", &icons::SAVE, |s, _| {
                s.act(json!({"cmd": "saveOrgan"}));
                s.refresh_state();
            }).shortcut("Ctrl+S"))
            .item(item("Reload organ", &icons::REFRESH, |s, tx| s.request(Then::Reload, tx)))
            .item(item("Close organ", &icons::CLOSE, |s, tx| s.request(Then::Close, tx)))
            .separator()
            .item(submenu(
                s,
                "combinations",
                "Combinations",
                &icons::STOPS,
                vec![
                    entry(item("Import…", &icons::FILE_PLUS, import_combinations)),
                    entry(item("Export…", &icons::SAVE, |s, tx| export_file(s, tx, "exportCombinations", "Export combinations", "yaml"))),
                ],
            ))
            .item(submenu(
                s,
                "organ-settings",
                "Organ settings",
                &icons::SLIDERS,
                vec![
                    entry(item("Import…", &icons::FILE_PLUS, import_settings)),
                    entry(item("Export…", &icons::SAVE, |s, tx| export_file(s, tx, "exportSettings", "Export organ settings", "cmb"))),
                    MenuEntry::Separator,
                    entry(item("Reset to defaults…", &icons::TRASH, |s, _| {
                        s.dialog = Some(Dialog::Confirm {
                            title: "Reset this organ to its defaults?".into(),
                            text: "Its combinations, MIDI settings and voicing are forgotten, and it reloads.".into(),
                            confirm: "Reset".into(),
                            then: Confirmed::ResetOrgan,
                        });
                    }).danger(true)),
                ],
            ));
        if !cache.is_empty() {
            menu = menu.item(submenu(s, "cache", "Sample cache", &icons::PACKAGE, cache));
        }
        menu = menu
            .item(item("Play a MIDI file…", &icons::MUSIC, load_midi_file))
            .item(item("About this organ", &icons::INFO, |s, _| {
                let p = s.call(json!({"cmd": "properties"}));
                s.dialog = Some(Dialog::Properties(p));
            }))
            .separator();
    }
    menu.item(
        item("Settings", &icons::SETTINGS, |s, tx| {
            crate::settings::open(s, "audio", tx)
        })
        .shortcut("Ctrl+,"),
    )
    .item(item("Set up GrandOrgue…", &icons::SLIDERS, |s, _| {
        crate::setup::open(s)
    }))
    .item(item("Log", &icons::LOG, |s, tx| s.open_tab(Tab::Log, tx)))
    .item(item("About GrandOrgue", &icons::INFO, |s, _| {
        s.dialog = Some(Dialog::About)
    }))
    .separator()
    .item(item("Quit", &icons::CLOSE, |s, tx| s.request(Then::Quit, tx)).shortcut("Ctrl+Q"))
    .build(k, layer)
}

/// The organ's name, opening a menu of recent organs.
fn organ_switcher(s: &State, k: &Kit, layer: &mut Vec<El>) -> El {
    let name =
        s.es.organ
            .as_ref()
            .map(|o| o.name.clone())
            .unwrap_or_else(|| "No organ".into());
    let modified = s.es.organ.as_ref().is_some_and(|o| o.modified);
    let trigger = Button::new(name)
        .variant(ButtonVariant::Ghost)
        .trailing(
            row()
                .gap(4.0)
                .center_y()
                .children(modified.then(|| {
                    style::glyph(&icons::DOT, 10.0, k.c.text_accent).help("Changes not saved yet")
                }))
                .child(style::glyph(&icons::CHEVRON_DOWN, 14.0, k.c.icon_muted)),
        )
        .help("Choose an organ")
        .on_press(|s: &mut State| {
            s.menu_open = if s.menu_open == Some("organs") {
                None
            } else {
                Some("organs")
            };
            if s.menu_open.is_some() {
                s.refresh_organs();
            }
        })
        .build(k)
        .key("organ-switcher")
        .max_w(260.0);
    let mut organs: Vec<_> = s.organs.iter().filter(|o| o.usable).collect();
    organs.sort_by(|a, b| b.last_use.cmp(&a.last_use));
    let current = s.es.organ.as_ref().map(|o| o.name.clone());
    let mut menu = Menu::new("organ-menu")
        .trigger(trigger)
        .open(s.menu_open == Some("organs"))
        .min_width(280.0)
        .on_close(|s: &mut State| s.menu_open = None)
        .group_label("Recent");
    for o in organs.into_iter().take(8) {
        let index = o.index;
        menu = menu.item(
            MenuItem::new(o.title.clone())
                .checked(current.as_deref() == Some(o.name.as_str()))
                .on_select_tx(move |s: &mut State, tx: &mut Tx| {
                    s.menu_open = None;
                    s.request(Then::Load(LoadTarget::Index(index)), tx);
                }),
        );
    }
    menu.separator()
        .item(
            MenuItem::new("Organ library")
                .icon(&icons::LIBRARY)
                .on_select_tx(|s: &mut State, tx: &mut Tx| {
                    s.menu_open = None;
                    s.open_tab(Tab::Library, tx);
                }),
        )
        .item(
            MenuItem::new("Open organ…")
                .icon(&icons::FOLDER_OPEN)
                .on_select_tx(|s: &mut State, tx: &mut Tx| {
                    s.menu_open = None;
                    open_organ_file(s, tx);
                }),
        )
        .build(k, layer)
}

fn volume(s: &State, k: &Kit) -> El {
    let volume = s.es.organ.as_ref().map_or(-15, |o| o.volume);
    let slider = Slider::new("volume", volume as f32)
        .range(-60.0..=20.0)
        .step(1.0)
        .label("Volume")
        .hide_label()
        .width(110.0)
        .value_text(format!("{volume} dB"))
        .disabled(s.es.organ.is_none())
        .on_change(|s: &mut State, v: f32, _done: bool| {
            let v = v.round() as i32;
            if let Some(o) = &mut s.es.organ {
                if o.volume != v {
                    o.volume = v;
                    s.post(json!({"cmd": "setVolume", "value": v}));
                }
            }
        })
        .build(k);
    let channels = (s.es.sound.channels as usize).clamp(1, crate::app::METER_CHANNELS);
    let mut meters = col().gap(3.0).justify_center();
    for ch in 0..channels {
        meters = meters.child(style::meter(
            k,
            format!("meter-{ch}"),
            64.0,
            if channels > 2 { 3.0 } else { 4.0 },
            &s.meters.levels[ch],
            &s.meters.peaks[ch],
            &s.meters.clips[ch],
        ));
    }
    row()
        .gap(8.0)
        .center_y()
        .child(style::glyph(&icons::VOLUME, 16.0, k.c.icon_muted).help("Volume"))
        .child(slider)
        .child(
            text(format!("{volume:+} dB"))
                .font(k.ty.ui)
                .color(k.c.text_muted)
                .min_w(48.0),
        )
        .child(meters.help("Output level; a red light means it is too loud and distorts"))
}

fn transpose(s: &State, k: &Kit) -> El {
    let t = s.es.transpose;
    let value = if t == 0 {
        "0".to_owned()
    } else {
        format!("{t:+}")
    };
    row()
        .gap(4.0)
        .center_y()
        .child(caption(k, "Transpose"))
        .child(stepper(
            k,
            "transpose",
            value,
            "Semitones up or down",
            |s, _| {
                let v = (s.es.transpose - 1).max(-11);
                s.es.transpose = v;
                s.post(json!({"cmd": "setTranspose", "value": v}));
            },
            |s, _| {
                let v = (s.es.transpose + 1).min(11);
                s.es.transpose = v;
                s.post(json!({"cmd": "setTranspose", "value": v}));
            },
        ))
}

fn temperament(s: &State, k: &Kit, layer: &mut Vec<El>) -> El {
    let current =
        s.es.organ
            .as_ref()
            .map(|o| o.temperament.clone())
            .unwrap_or_default();
    let options: Vec<SelectOption> = s
        .temperaments
        .iter()
        .map(|t| SelectOption::new(t.name.clone(), t.title.clone()).detail(t.group.clone()))
        .collect();
    Select::options("temperament", &options)
        .current(Some(&current))
        .open_state(&s.temperament_picker, |s: &mut State| {
            &mut s.temperament_picker
        })
        .width(176.0)
        .max_height(420.0)
        .help("Temperament")
        .disabled(s.es.organ.is_none())
        .on_choose(|s: &mut State, id: &str, _tx: &mut Tx| {
            if let Some(o) = &mut s.es.organ {
                o.temperament = id.to_owned();
            }
            s.post(json!({"cmd": "setTemperament", "name": id}));
        })
        .build(k, layer)
}

fn memory(s: &State, k: &Kit) -> El {
    let (pos, active) =
        s.es.organ
            .as_ref()
            .map_or((0, false), |o| (o.setter_position, o.setter_active));
    let set = Button::new("Set")
        .variant(if active {
            ButtonVariant::Submit
        } else {
            ButtonVariant::Ghost
        })
        .pressed(active)
        .help("Store the stops in the next piston pressed (or hold Shift)")
        .disabled(s.es.organ.is_none())
        .on_press(|s: &mut State| s.post(json!({"cmd": "toggleSetter"})))
        .build(k);
    row()
        .gap(4.0)
        .center_y()
        .child(caption(k, "Memory"))
        .child(stepper(
            k,
            "memory",
            format!("{:03}", pos),
            "Combination memory level",
            |s, _| {
                if let Some(o) = &mut s.es.organ {
                    o.setter_position = (o.setter_position - 1).max(0);
                    let v = o.setter_position;
                    s.post(json!({"cmd": "setSetterPosition", "value": v}));
                }
            },
            |s, _| {
                if let Some(o) = &mut s.es.organ {
                    o.setter_position += 1;
                    let v = o.setter_position;
                    s.post(json!({"cmd": "setSetterPosition", "value": v}));
                }
            },
        ))
        .child(set)
}

/// A pressable status: a light and a few words, opening the matching settings.
fn status(k: &Kit, key: &str, light: El, label: El, help: String, section: &'static str) -> El {
    row()
        .key(key.to_owned())
        .h(30.0)
        .px(10.0)
        .gap(8.0)
        .center_y()
        .radius(8.0)
        .hover_fill(k.c.hover)
        .press_fill(k.c.pressed)
        .role("button")
        .focusable(true)
        .help(help)
        .on_press(move |s: &mut State, tx: &mut Tx| crate::settings::open(s, section, tx))
        .child(light)
        .child(label)
}

/// Whether the organ is heard: the output and how quickly it answers.
fn audio_status(s: &State, k: &Kit) -> El {
    let sound = &s.es.sound;
    let (color, words, faint) = if s.engine.is_none() {
        (k.c.text_faint, "Starting…".to_owned(), true)
    } else if sound.open {
        (
            Color::srgb(style::OK),
            format!(
                "{}  {}",
                names::audio_short(&sound.device),
                crate::settings::latency_text(s)
            ),
            false,
        )
    } else {
        (Color::srgb(style::BAD), "No sound".to_owned(), false)
    };
    let help = if sound.open {
        format!(
            "{}: {} samples at {} kHz. Click for audio settings.",
            if sound.device.is_empty() {
                "System default"
            } else {
                &sound.device
            },
            sound.samples_per_buffer,
            sound.sample_rate as f32 / 1000.0
        )
    } else {
        "Click to see why, in the audio settings".to_owned()
    };
    status(
        k,
        "status-audio",
        style::dot(color, 8.0),
        text(words)
            .font(k.ty.ui)
            .color(if faint { k.c.text_faint } else { k.c.text_base }),
        help,
        "audio",
    )
}

/// Whether a keyboard plays: its name, and a light at each key.
fn midi_status(s: &State, k: &Kit) -> El {
    let keyboards = crate::names::distinct_devices(&s.es.midi.active_inputs);
    let (words, color) = match keyboards.len() {
        0 => ("No keyboard".to_owned(), k.c.text_muted),
        1 => (keyboards[0].clone(), k.c.text_base),
        n => (format!("{} keyboards", n), k.c.text_base),
    };
    let help = if keyboards.is_empty() {
        "No MIDI keyboard is on. Click for MIDI settings.".to_owned()
    } else {
        format!("{}. Click for MIDI settings.", keyboards.join(", "))
    };
    status(
        k,
        "status-midi",
        style::led(Color::srgb(0x4C9AFF), 8.0, &s.meters.midi),
        text(words)
            .font(k.ty.ui)
            .color(color)
            .truncate()
            .max_w(160.0),
        help,
        "midi",
    )
}

pub fn view(s: &State, cx: &mut Cx<State>, layer: &mut Vec<El>) -> El {
    let k = style::kit(cx.system_dark());
    let sidebar = IconButton::new(&icons::SIDEBAR)
        .variant(IconButtonVariant::GhostMuted)
        .help("Sidebar (Ctrl+B)")
        .pressed(s.sidebar)
        .on_press(|s: &mut State| s.sidebar = !s.sidebar)
        .build(k);
    let panic = IconButton::new(&icons::PANIC)
        .variant(IconButtonVariant::GhostMuted)
        .help("Panic: stop every sound (Esc)")
        .on_press(|s: &mut State| s.post(json!({"cmd": "panic"})))
        .build(k);
    let settings = IconButton::new(&icons::SETTINGS)
        .variant(IconButtonVariant::GhostMuted)
        .help("Settings (Ctrl+,)")
        .on_press(|s: &mut State, tx: &mut Tx| crate::settings::open(s, "audio", tx))
        .build(k);

    let left = row()
        .gap(2.0)
        .center_y()
        .pl(8.0)
        .child(sidebar)
        .child(app_menu(s, k, layer))
        .child(organ_switcher(s, k, layer));

    // what fits: the volume always, then the rest as the window widens
    let width = cx.layout_size("toolbar").map_or(1400.0, |z| z[0]);
    let mut controls = row().gap(24.0).center_y().child(volume(s, k));
    if width >= 1040.0 {
        controls = controls.child(transpose(s, k));
    }
    if width >= 1220.0 {
        controls = controls.child(temperament(s, k, layer));
    }
    if width >= 1480.0 {
        controls = controls.child(memory(s, k));
    }
    let right = row()
        .gap(2.0)
        .center_y()
        .pr(8.0)
        .child(audio_status(s, k))
        .child(midi_status(s, k))
        .child(el().w(8.0))
        .child(panic)
        .child(settings);
    row()
        .key("toolbar")
        .w_full()
        .h(52.0)
        .center_y()
        .fill(k.c.bg_deep)
        .child(left)
        .child(el().grow(1.0).min_w(16.0))
        .child(
            el().key("toolbar-controls")
                .shrink()
                .min_w(0.0)
                .clip_x()
                .child(controls),
        )
        .child(el().grow(1.0).min_w(16.0))
        .child(right)
}
pub fn open_organ_file(s: &mut State, tx: &mut Tx) {
    let dir = s.call(json!({"cmd": "combinationsDir"}))["organs"]
        .as_str()
        .map(std::path::PathBuf::from);
    let options = rune::FileDialogOptions {
        title: "Open organ".into(),
        directory: dir,
        ..Default::default()
    }
    .filter("Organs", &["organ", "orgue", "Organ_Hauptwerk_xml", "xml"])
    .filter("GrandOrgue organs", &["organ"])
    .filter("Organ packages", &["orgue"])
    .filter("Hauptwerk organs", &["Organ_Hauptwerk_xml", "xml"]);
    tx.open_file(options, |s: &mut State, result, tx| {
        if let Ok(Some(path)) = result {
            s.request(
                Then::Load(LoadTarget::Path(path.to_string_lossy().into_owned())),
                tx,
            );
        }
    });
}

pub fn install_package(s: &mut State, tx: &mut Tx) {
    let dir = s.call(json!({"cmd": "combinationsDir"}))["organs"]
        .as_str()
        .map(std::path::PathBuf::from);
    let options = rune::FileDialogOptions {
        title: "Install organ package".into(),
        directory: dir,
        ..Default::default()
    }
    .filter("Organ packages", &["orgue"]);
    tx.open_file(options, |s: &mut State, result, _| {
        if let Ok(Some(path)) = result {
            let answer = s.act(json!({"cmd": "installPackage", "path": path.to_string_lossy()}));
            if answer.get("ok").is_some() {
                s.notify("info", "The organ package is installed.");
                s.refresh_organs();
            }
        }
    });
}

fn load_midi_file(s: &mut State, tx: &mut Tx) {
    let dir = s.call(json!({"cmd": "combinationsDir"}))["midiPlayer"]
        .as_str()
        .map(std::path::PathBuf::from);
    let options = rune::FileDialogOptions {
        title: "Load MIDI file".into(),
        directory: dir,
        ..Default::default()
    }
    .filter("MIDI files", &["mid", "midi"]);
    tx.open_file(options, |s: &mut State, result, _| {
        if let Ok(Some(path)) = result {
            s.dialog = Some(Dialog::MidiFile {
                path: path.to_string_lossy().into_owned(),
            });
        }
    });
}

fn import_combinations(s: &mut State, tx: &mut Tx) {
    let dir = s.call(json!({"cmd": "combinationsDir"}))["combinations"]
        .as_str()
        .map(std::path::PathBuf::from);
    let options = rune::FileDialogOptions {
        title: "Import combinations".into(),
        directory: dir,
        ..Default::default()
    }
    .filter("Combinations", &["yaml", "cmb"]);
    tx.open_file(options, |s: &mut State, result, _| {
        if let Ok(Some(path)) = result {
            s.post(json!({"cmd": "importCombinations", "path": path.to_string_lossy()}));
        }
    });
}

fn import_settings(s: &mut State, tx: &mut Tx) {
    let dir = s.call(json!({"cmd": "combinationsDir"}))["settings"]
        .as_str()
        .map(std::path::PathBuf::from);
    let options = rune::FileDialogOptions {
        title: "Import organ settings".into(),
        directory: dir,
        ..Default::default()
    }
    .filter("Organ settings", &["cmb"]);
    tx.open_file(options, |s: &mut State, result, _| {
        if let Ok(Some(path)) = result {
            s.post(json!({"cmd": "importSettings", "path": path.to_string_lossy()}));
        }
    });
}

fn export_file(s: &mut State, tx: &mut Tx, cmd: &'static str, title: &str, ext: &'static str) {
    let dirs = s.call(json!({"cmd": "combinationsDir"}));
    let dir = dirs[if ext == "yaml" {
        "combinations"
    } else {
        "settings"
    }]
    .as_str()
    .map(std::path::PathBuf::from);
    let name = s.es.organ.as_ref().map(|o| format!("{}.{ext}", o.name));
    let options = rune::FileDialogOptions {
        title: title.into(),
        directory: dir,
        file_name: name,
        ..Default::default()
    }
    .filter(
        if ext == "yaml" {
            "Combinations"
        } else {
            "Organ settings"
        },
        &[ext],
    );
    tx.save_file(options, move |s: &mut State, result, _| {
        if let Ok(Some(path)) = result {
            let answer = s.act(json!({"cmd": cmd, "path": path.to_string_lossy()}));
            if let Some(p) = answer.get("path").and_then(|p| p.as_str()) {
                s.notify("info", format!("Saved {p}"));
            }
        }
    });
}
