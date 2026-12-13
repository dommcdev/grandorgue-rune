//! The bar across the top: the organ, what an organist adjusts while playing (volume with its
//! meters, transpose, release, temperament, polyphony, combination memory), panic, and the way
//! to the MIDI and audio settings.

use rune::{col, el, row, text, Cx, El, TextStyle, Tx};
use rune_kit::{
    Button, ButtonVariant, ControlSize, IconButton, IconButtonVariant, Kit, Menu, MenuItem, Select,
    SelectOption, Slider,
};
use serde_json::json;

use crate::app::{Confirmed, Dialog, LoadTarget, State, Then};
use crate::icons;
use crate::ui::style;
use crate::workspace::Tab;

const RELEASE_TAILS: [u32; 16] = [
    0, 50, 100, 150, 200, 300, 400, 500, 750, 1000, 1250, 1500, 2000, 2500, 3000, 3000,
];

fn label(k: &Kit, s: &str) -> El {
    text(s.to_owned())
        .font(TextStyle {
            tracking: 0.4,
            ..k.ty.text_xsmall_medium
        })
        .color(k.c.text_faint)
}

/// A labelled control group of the bar.
fn group(k: &Kit, title: &str, body: El) -> El {
    col()
        .gap(2.0)
        .px(10.0)
        .justify_center()
        .child(label(k, title))
        .child(body)
}

fn divider(k: &Kit) -> El {
    el().w(1.0).h(30.0).fill(k.c.border_weak)
}

/// A small `− value +` stepper.
fn stepper(
    k: &Kit,
    key: &str,
    value: String,
    minus: fn(&mut State, &mut Tx),
    plus: fn(&mut State, &mut Tx),
) -> El {
    let step = |glyph: &'static rune::Icon, help: &str, f: fn(&mut State, &mut Tx)| {
        IconButton::new(glyph)
            .control_size(ControlSize::Small)
            .variant(IconButtonVariant::GhostMuted)
            .help(help.to_owned())
            .on_press(f)
            .build(k)
    };
    row()
        .key(key.to_owned())
        .gap(2.0)
        .center_y()
        .child(step(&icons::MINUS, "Down", minus))
        .child(
            text(value)
                .font(k.ty.ui_medium)
                .color(k.c.text_base)
                .min_w(34.0)
                .align(rune::Align::Center),
        )
        .child(step(&icons::PLUS, "Up", plus))
}

fn app_menu(s: &State, k: &Kit, layer: &mut Vec<El>) -> El {
    let has_organ = s.es.organ.is_some();
    let organ = s.es.organ.as_ref();
    let trigger = IconButton::new(&icons::MENU)
        .variant(IconButtonVariant::GhostMuted)
        .help("Menu")
        .on_press(|s: &mut State| {
            s.menu_open = if s.menu_open == Some("app") {
                None
            } else {
                Some("app")
            }
        })
        .build(k)
        .key("app-menu");
    let item =
        |label: &str, glyph: &'static rune::Icon| MenuItem::new(label.to_owned()).icon(glyph);
    let mut menu = Menu::new("app-menu-list")
        .trigger(trigger)
        .open(s.menu_open == Some("app"))
        .min_width(260.0)
        .on_close(|s: &mut State| s.menu_open = None)
        .item(
            item("Open organ…", &icons::FOLDER_OPEN)
                .shortcut("Ctrl+O")
                .on_select_tx(|s: &mut State, tx: &mut Tx| {
                    s.menu_open = None;
                    open_organ_file(s, tx);
                }),
        )
        .item(
            item("Organ library", &icons::LIBRARY)
                .shortcut("Ctrl+L")
                .on_select_tx(|s: &mut State, tx: &mut Tx| {
                    s.menu_open = None;
                    s.open_tab(Tab::Library, tx);
                }),
        )
        .item(
            item("Install organ package…", &icons::PACKAGE).on_select_tx(
                |s: &mut State, tx: &mut Tx| {
                    s.menu_open = None;
                    install_package(s, tx);
                },
            ),
        )
        .separator();
    if has_organ {
        let modified = organ.is_some_and(|o| o.modified);
        menu = menu
            .item(
                item("Save organ settings", &icons::SAVE)
                    .shortcut("Ctrl+S")
                    .on_select(|s: &mut State| {
                        s.menu_open = None;
                        s.act(json!({"cmd": "saveOrgan"}));
                    }),
            )
            .item(item("Reload organ", &icons::REFRESH).on_select_tx(
                |s: &mut State, tx: &mut Tx| {
                    s.menu_open = None;
                    s.request(Then::Reload, tx);
                },
            ))
            .item(
                item("Close organ", &icons::CLOSE).on_select_tx(|s: &mut State, tx: &mut Tx| {
                    s.menu_open = None;
                    s.request(Then::Close, tx);
                }),
            )
            .separator()
            .item(
                item("Stops", &icons::STOPS).on_select_tx(|s: &mut State, tx: &mut Tx| {
                    s.menu_open = None;
                    s.open_tab(Tab::Stops, tx);
                }),
            )
            .item(
                item("MIDI objects", &icons::MIDI).on_select_tx(|s: &mut State, tx: &mut Tx| {
                    s.menu_open = None;
                    s.open_tab(Tab::MidiObjects, tx);
                }),
            )
            .item(
                item("Organ properties", &icons::INFO).on_select(|s: &mut State| {
                    s.menu_open = None;
                    let p = s.call(json!({"cmd": "properties"}));
                    s.dialog = Some(Dialog::Properties(p));
                }),
            )
            .separator()
            .item(item("Load MIDI file…", &icons::MUSIC).on_select_tx(
                |s: &mut State, tx: &mut Tx| {
                    s.menu_open = None;
                    load_midi_file(s, tx);
                },
            ))
            .item(
                item("Import combinations…", &icons::FILE_PLUS).on_select_tx(
                    |s: &mut State, tx: &mut Tx| {
                        s.menu_open = None;
                        import_combinations(s, tx);
                    },
                ),
            )
            .item(item("Export combinations…", &icons::SAVE).on_select_tx(
                |s: &mut State, tx: &mut Tx| {
                    s.menu_open = None;
                    export_file(s, tx, "exportCombinations", "Export combinations", "yaml");
                },
            ))
            .item(
                item("Import organ settings…", &icons::FILE_PLUS).on_select_tx(
                    |s: &mut State, tx: &mut Tx| {
                        s.menu_open = None;
                        import_settings(s, tx);
                    },
                ),
            )
            .item(item("Export organ settings…", &icons::SAVE).on_select_tx(
                |s: &mut State, tx: &mut Tx| {
                    s.menu_open = None;
                    export_file(s, tx, "exportSettings", "Export organ settings", "cmb");
                },
            ))
            .separator();
        if organ.is_some_and(|o| o.cacheable) {
            menu = menu.item(item("Update sample cache", &icons::REFRESH).on_select(
                |s: &mut State| {
                    s.menu_open = None;
                    s.post(json!({"cmd": "updateCache"}));
                },
            ));
        }
        if organ.is_some_and(|o| o.cache_present) {
            menu = menu.item(item("Delete sample cache", &icons::TRASH).on_select(
                |s: &mut State| {
                    s.menu_open = None;
                    s.dialog = Some(Dialog::Confirm {
                        title: "Delete the sample cache?".into(),
                        text: "The organ will load more slowly until the cache is created again."
                            .into(),
                        confirm: "Delete".into(),
                        then: Confirmed::DeleteCache,
                    });
                },
            ));
        }
        menu = menu
            .item(item("Reset organ to defaults", &icons::TRASH).danger(true).on_select(move |s: &mut State| {
                s.menu_open = None;
                s.dialog = Some(Dialog::Confirm {
                    title: "Reset this organ to its defaults?".into(),
                    text: "Its combinations, MIDI settings and voicing are forgotten and the organ reloads.".into(),
                    confirm: "Reset".into(),
                    then: Confirmed::ResetOrgan,
                });
            }))
            .separator();
        let _ = modified;
    }
    menu.item(
        item("Settings", &icons::SETTINGS)
            .shortcut("Ctrl+,")
            .on_select_tx(|s: &mut State, tx: &mut Tx| {
                s.menu_open = None;
                crate::settings::open(s, "general", tx);
            }),
    )
    .item(
        item("Log", &icons::LOG).on_select_tx(|s: &mut State, tx: &mut Tx| {
            s.menu_open = None;
            s.open_tab(Tab::Log, tx);
        }),
    )
    .item(
        item("About GrandOrgue", &icons::INFO).on_select(|s: &mut State| {
            s.menu_open = None;
            s.dialog = Some(Dialog::About);
        }),
    )
    .separator()
    .item(item("Quit", &icons::CLOSE).shortcut("Ctrl+Q").on_select_tx(
        |s: &mut State, tx: &mut Tx| {
            s.menu_open = None;
            s.request(Then::Quit, tx);
        },
    ))
    .build(k, layer)
}

/// The organ's name, opening a menu of recent organs.
fn organ_switcher(s: &State, k: &Kit, layer: &mut Vec<El>) -> El {
    let name =
        s.es.organ
            .as_ref()
            .map(|o| o.name.clone())
            .unwrap_or_else(|| "No organ loaded".into());
    let modified = s.es.organ.as_ref().is_some_and(|o| o.modified);
    let trigger = Button::new(name)
        .variant(ButtonVariant::Ghost)
        .leading(style::glyph(&icons::ORGAN, 16.0, k.c.icon_accent))
        .trailing(
            row()
                .gap(4.0)
                .center_y()
                .children(modified.then(|| style::glyph(&icons::DOT, 12.0, k.c.text_accent)))
                .child(style::glyph(&icons::CHEVRON_DOWN, 14.0, k.c.icon_muted)),
        )
        .help(if modified {
            "Organ (changes not saved yet)"
        } else {
            "Organ"
        })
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
        .min_width(300.0)
        .on_close(|s: &mut State| s.menu_open = None)
        .group_label("Recent organs");
    for o in organs.into_iter().take(10) {
        let index = o.index;
        let mut item =
            MenuItem::new(o.title.clone()).checked(current.as_deref() == Some(o.name.as_str()));
        if !o.builder.is_empty() {
            item = item.description(o.builder.clone());
        }
        menu = menu.item(item.on_select_tx(move |s: &mut State, tx: &mut Tx| {
            s.menu_open = None;
            s.request(Then::Load(LoadTarget::Index(index)), tx);
        }));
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
            MenuItem::new("Open organ file…")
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
        .width(120.0)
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
            88.0,
            if channels > 2 { 3.0 } else { 5.0 },
            &s.meters.levels[ch],
            &s.meters.peaks[ch],
            &s.meters.clips[ch],
        ));
    }
    let value = text(format!("{volume:+} dB"))
        .font(k.ty.ui_medium)
        .color(k.c.text_base)
        .min_w(52.0);
    group(
        k,
        "VOLUME",
        row()
            .gap(10.0)
            .center_y()
            .child(slider)
            .child(value)
            .child(meters.help("Output level per channel; red lights mean clipping")),
    )
}

fn transpose(s: &State, k: &Kit) -> El {
    let t = s.es.transpose;
    let value = if t == 0 {
        "0".to_owned()
    } else {
        format!("{t:+}")
    };
    group(
        k,
        "TRANSPOSE",
        stepper(
            k,
            "transpose",
            value,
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
        ),
    )
}

fn release(s: &State, k: &Kit, layer: &mut Vec<El>) -> El {
    let current = s.es.organ.as_ref().map_or(0, |o| o.release_tail);
    let options: Vec<SelectOption> = RELEASE_TAILS[..15]
        .iter()
        .map(|ms| {
            SelectOption::new(
                ms.to_string(),
                if *ms == 0 {
                    "Full".to_owned()
                } else {
                    format!("{ms} ms")
                },
            )
        })
        .collect();
    let select = Select::options("release", &options)
        .current(Some(&current.to_string()))
        .open_state(&s.release_picker, |s: &mut State| &mut s.release_picker)
        .width(96.0)
        .disabled(s.es.organ.is_none())
        .on_choose(|s: &mut State, id: &str, _tx: &mut Tx| {
            let ms: u32 = id.parse().unwrap_or(0);
            if let Some(o) = &mut s.es.organ {
                o.release_tail = ms;
            }
            s.post(json!({"cmd": "setReleaseTail", "value": ms}));
        })
        .build(k, layer);
    group(k, "RELEASE", select)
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
    let select = Select::options("temperament", &options)
        .current(Some(&current))
        .open_state(&s.temperament_picker, |s: &mut State| {
            &mut s.temperament_picker
        })
        .width(180.0)
        .max_height(420.0)
        .disabled(s.es.organ.is_none())
        .on_choose(|s: &mut State, id: &str, _tx: &mut Tx| {
            if let Some(o) = &mut s.es.organ {
                o.temperament = id.to_owned();
            }
            s.post(json!({"cmd": "setTemperament", "name": id}));
        })
        .build(k, layer);
    group(k, "TEMPERAMENT", select)
}

fn memory(s: &State, k: &Kit) -> El {
    let (pos, active) =
        s.es.organ
            .as_ref()
            .map_or((0, false), |o| (o.setter_position, o.setter_active));
    let set = Button::new("Set")
        .control_size(ControlSize::Small)
        .variant(if active {
            ButtonVariant::Submit
        } else {
            ButtonVariant::Outline
        })
        .pressed(active)
        .help("Store the registration in the next piston pressed (also: hold Shift)")
        .disabled(s.es.organ.is_none())
        .on_press(|s: &mut State| s.post(json!({"cmd": "toggleSetter"})))
        .build(k);
    let body = row()
        .gap(6.0)
        .center_y()
        .child(stepper(
            k,
            "memory",
            format!("{:03}", pos),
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
        .child(set);
    group(k, "MEMORY", body)
}

pub fn view(s: &State, cx: &mut Cx<State>, layer: &mut Vec<El>) -> El {
    let k = style::kit(cx.system_dark());
    let sidebar = IconButton::new(&icons::SIDEBAR)
        .variant(IconButtonVariant::GhostMuted)
        .help("Show or hide the sidebar (Ctrl+B)")
        .pressed(s.sidebar)
        .on_press(|s: &mut State| s.sidebar = !s.sidebar)
        .build(k);
    let panic = IconButton::new(&icons::PANIC)
        .variant(IconButtonVariant::GhostDanger)
        .help("Panic: silence everything and restart the audio (Esc)")
        .on_press(|s: &mut State| s.post(json!({"cmd": "panic"})))
        .build(k);
    let shortcut = |label: &str, glyph: &'static rune::Icon, section: &'static str, help: &str| {
        Button::new(label.to_owned())
            .control_size(ControlSize::Small)
            .variant(ButtonVariant::Outline)
            .leading(style::glyph(glyph, 14.0, k.c.icon_base))
            .help(help.to_owned())
            .on_press(move |s: &mut State, tx: &mut Tx| crate::settings::open(s, section, tx))
            .build(k)
    };
    let settings = IconButton::new(&icons::SETTINGS)
        .variant(IconButtonVariant::GhostMuted)
        .help("Settings")
        .on_press(|s: &mut State, tx: &mut Tx| crate::settings::open(s, "general", tx))
        .build(k);

    let left = row()
        .gap(2.0)
        .center_y()
        .pl(8.0)
        .child(sidebar)
        .child(app_menu(s, k, layer))
        .child(organ_switcher(s, k, layer));
    // what fits: the volume and transpose always, then the rest as the window widens
    let width = cx.layout_size("toolbar").map_or(1400.0, |z| z[0]);
    let mut controls = row()
        .gap(0.0)
        .center_y()
        .child(volume(s, k))
        .child(divider(k))
        .child(transpose(s, k));
    if width >= 1100.0 {
        controls = controls.child(divider(k)).child(release(s, k, layer));
    }
    if width >= 1000.0 {
        controls = controls.child(divider(k)).child(temperament(s, k, layer));
    }
    if width >= 1300.0 {
        controls = controls.child(divider(k)).child(memory(s, k));
    }
    let right = row()
        .gap(6.0)
        .center_y()
        .pr(10.0)
        .child(panic)
        .child(shortcut(
            "MIDI",
            &icons::KEYBOARD,
            "midi",
            "MIDI devices and settings",
        ))
        .child(shortcut(
            "Audio",
            &icons::SPEAKER,
            "audio",
            "Audio output and engine settings",
        ))
        .child(settings);
    row()
        .key("toolbar")
        .w_full()
        .h(56.0)
        .center_y()
        .fill(k.c.bg_deep)
        .border_sides([0.0, 0.0, 1.0, 0.0], k.c.border_weak)
        .child(left)
        .child(el().grow(1.0).min_w(8.0))
        .child(
            el().key("toolbar-controls")
                .shrink()
                .min_w(0.0)
                .clip_x()
                .child(controls),
        )
        .child(el().grow(1.0).min_w(8.0))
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
