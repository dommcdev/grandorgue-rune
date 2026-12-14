//! The first-run setup, four steps: the organs folder, audio, which keyboard plays which
//! manual, and a check that everything works. It shows the same choices as the Audio and MIDI
//! settings, and can be run again from the menu.

use rune::{col, row, text, Cx, El, Tx};
use rune_kit::{Button, ButtonVariant, Dialog as KitDialog, Kit};

use crate::app::State;
use crate::settings::{self, essentials};
use crate::ui::style;
use crate::workspace::Tab;

const STEPS: [&str; 4] = [
    "Choose your organs folder",
    "Choose where the sound goes",
    "Connect your keyboard",
    "Ready to play",
];

pub struct Setup {
    pub step: usize,
    error: Option<String>,
}

/// Opens the setup at its first step.
pub fn open(s: &mut State) {
    s.setup = Some(Setup {
        step: 0,
        error: None,
    });
    shown(s);
}

/// Fetches what a step shows.
fn shown(s: &mut State) {
    if let Some(e) = s.engine.clone() {
        s.settings.reload(&e);
    }
    match s.setup.as_ref().map(|x| x.step) {
        Some(1) => {
            if s.settings.devices.is_none() {
                settings::refresh_devices(s);
            }
            settings::refresh_jack(s);
        }
        Some(2) => {
            settings::refresh_midi(s);
            settings::refresh_manuals(s);
        }
        _ => {}
    }
}

fn go(s: &mut State, step: usize) {
    settings::stop_learning(s);
    if let Some(setup) = &mut s.setup {
        setup.error = None;
        setup.step = step;
    }
    shown(s);
}

fn close(s: &mut State) {
    settings::stop_learning(s);
    s.setup = None;
}

/// A line of the final check: a light and what it says.
fn check(k: &Kit, ok: bool, label: &str, detail: String) -> El {
    row()
        .w_full()
        .min_h(48.0)
        .px(16.0)
        .gap(12.0)
        .center_y()
        .child(style::dot(
            rune::Color::srgb(if ok { style::OK } else { style::BAD }),
            10.0,
        ))
        .child(
            text(label.to_owned())
                .font(k.ty.body)
                .color(k.c.text_base)
                .w(110.0),
        )
        .child(
            text(detail)
                .font(k.ty.body)
                .color(k.c.text_muted)
                .grow(1.0)
                .shrink()
                .min_w(0.0)
                .truncate(),
        )
}

fn ready(s: &State, k: &Kit) -> El {
    let sound = &s.es.sound;
    let audio = if sound.open {
        format!(
            "{}, {}",
            crate::names::audio_short(&sound.device),
            settings::latency_text(s)
        )
    } else {
        "Not working yet: go back a step".into()
    };
    let keyboards: Vec<String> = sound_inputs(s);
    let keyboard = if keyboards.is_empty() {
        "None on: connect one, or turn it on a step back".to_owned()
    } else {
        keyboards.join(", ")
    };
    let organ =
        s.es.organ
            .as_ref()
            .map(|o| o.name.clone())
            .unwrap_or_else(|| "None yet: open one from the organ library".into());
    col()
        .w_full()
        .gap(16.0)
        .child(style::rows_box(
            k,
            vec![
                check(k, sound.open, "Sound", audio),
                check(k, !keyboards.is_empty(), "Keyboard", keyboard),
                check(k, s.es.organ.is_some(), "Organ", organ),
            ],
        ))
        .child(style::hint(
            k,
            "You can change all of this later in Settings, and run this setup again from the menu.",
        ))
}

/// The keyboards that are on, by the names people know.
fn sound_inputs(s: &State) -> Vec<String> {
    let names = crate::names::distinct_devices(&s.es.midi.active_inputs);
    names
}

pub fn view(s: &State, cx: &mut Cx<State>, layer: &mut Vec<El>) {
    let Some(setup) = &s.setup else { return };
    let k = style::kit(cx.system_dark());
    let step = setup.step.min(STEPS.len() - 1);

    let body = match step {
        0 => col()
            .w_full()
            .gap(16.0)
            .child(style::rows_box(k, vec![essentials::organs_folder(s, k).el]))
            .children(setup.error.as_ref().map(|e| text(e.clone()).font(k.ty.ui).color(k.c.danger.icon).wrap()))
            .child(style::hint(k, "GrandOrgue looks here when you open an organ and adds .orgue packages in this folder to your library.")),
        1 => {
            let (notices, groups) = essentials::audio(s, k, layer);
            let mut c = col().w_full().gap(16.0);
            for n in notices {
                c = c.child(n);
            }
            c.child(settings::groups_view(k, groups))
        }
        2 => settings::groups_view(k, essentials::midi(s, k)),
        _ => ready(s, k),
    };

    let mut footer = row().w_full().gap(8.0).center_y().child(
        Button::new("Skip setup")
            .variant(ButtonVariant::Ghost)
            .on_press(|s: &mut State| close(s))
            .build(k),
    );
    footer = footer.child(rune::el().grow(1.0));
    if step > 0 {
        footer = footer.child(
            Button::new("Back")
                .variant(ButtonVariant::Ghost)
                .on_press(move |s: &mut State| go(s, step - 1))
                .build(k),
        );
    }
    footer = footer.child(if step + 1 < STEPS.len() {
        Button::new("Next")
            .variant(ButtonVariant::Submit)
            .on_press(move |s: &mut State| {
                if step == 0 {
                    let folder = s.settings.get("organPath").as_str().unwrap_or_default();
                    if let Err(err) = std::fs::create_dir_all(folder) {
                        if let Some(setup) = &mut s.setup {
                            setup.error = Some(format!("Choose another folder: {err}"));
                        }
                        return;
                    }
                }
                go(s, step + 1);
            })
            .build(k)
            .key("setup-next")
    } else if s.es.organ.is_none() {
        Button::new("Open the organ library")
            .variant(ButtonVariant::Submit)
            .on_press(|s: &mut State, tx: &mut Tx| {
                close(s);
                s.open_tab(Tab::Library, tx);
            })
            .build(k)
    } else {
        Button::new("Start playing")
            .variant(ButtonVariant::Submit)
            .on_press(|s: &mut State| close(s))
            .build(k)
    });

    KitDialog::new("setup", STEPS[step])
        .open(true)
        .modal(true)
        .body_padded(true)
        .body_scrollable(true)
        .width(640.0)
        .height(if step == 0 { 280.0 } else { 620.0 })
        .description(format!("Setup, step {} of {}", step + 1, STEPS.len()))
        .child(body)
        .footer(footer)
        .on_close(|s: &mut State| close(s))
        .build(k, layer);
}
