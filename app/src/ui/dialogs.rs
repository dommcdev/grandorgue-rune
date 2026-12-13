//! Modal dialogs, the loading overlay and the notices along the bottom.

use rune::{col, el, row, text, Color, Cx, El, Tx};
use rune_kit::{Button, ButtonVariant, Dialog as KitDialog, Kit};
use serde_json::{json, Value};

use crate::app::{Dialog, State};
use crate::icons;
use crate::ui::style;

fn buttons(items: Vec<El>) -> El {
    let mut r = row().w_full().gap(8.0).justify_end();
    for b in items {
        r = r.child(b);
    }
    r
}

fn button(
    k: &Kit,
    label: &str,
    variant: ButtonVariant,
    f: impl Fn(&mut State, &mut Tx) + 'static,
) -> El {
    Button::new(label.to_owned())
        .variant(variant)
        .on_press(f)
        .build(k)
}

fn property_rows(k: &Kit, p: &Value) -> El {
    let mut c = col().w_full().gap(10.0);
    let mut field = |label: &str, value: String| {
        let skip = ["", "fictional", "unknown", "none", "n/a"];
        if !skip.contains(&value.trim().to_lowercase().as_str()) {
            c = std::mem::replace(&mut c, col()).child(
                row()
                    .w_full()
                    .gap(12.0)
                    .items_start()
                    .child(
                        text(label.to_owned())
                            .font(k.ty.ui)
                            .color(k.c.text_muted)
                            .w(150.0),
                    )
                    .child(
                        text(value)
                            .font(k.ty.ui)
                            .color(k.c.text_base)
                            .grow(1.0)
                            .shrink()
                            .min_w(0.0)
                            .selectable(true),
                    ),
            );
        }
    };
    let s = |key: &str| p.get(key).and_then(Value::as_str).unwrap_or("").to_string();
    let mb = |key: &str| p.get(key).and_then(Value::as_f64).unwrap_or(0.0) / 1_048_576.0;
    field("Church", s("name"));
    field("Address", s("address"));
    field("Builder", s("builder"));
    field("Built", s("buildDate"));
    field("Recording", s("recording"));
    field("Comments", s("comments"));
    field("Organ file", s("pathInfo"));
    field("Settings file", s("settingsFile"));
    let limit = mb("memoryLimit");
    field(
        "Sample memory",
        if limit > 0.0 {
            format!("{:.0} MB of {:.0} MB", mb("memoryAllocated"), limit)
        } else {
            format!("{:.0} MB", mb("memoryAllocated"))
        },
    );
    field("Cache mapped", format!("{:.0} MB", mb("memoryMapped")));
    c
}

pub fn view(s: &State, cx: &mut Cx<State>, layer: &mut Vec<El>) {
    let k = style::kit(cx.system_dark());
    let Some(dialog) = &s.dialog else { return };
    let close = |s: &mut State| s.dialog = None;
    let built = match dialog.clone() {
        Dialog::Message { style: st, title, text: body } => KitDialog::new("message", title)
            .open(true)
            .modal(true)
            .body_padded(true)
            .width(460.0)
            .fit()
            .child(
                row()
                    .gap(12.0)
                    .items_start()
                    .child(style::glyph(if st == "error" { &icons::ERROR } else { &icons::INFO }, 22.0, if st == "error" { k.c.danger.icon } else { k.c.info.icon }))
                    .child(text(body).font(k.ty.ui).color(k.c.text_base).wrap().grow(1.0).shrink().min_w(0.0).selectable(true)),
            )
            .footer(buttons(vec![button(k, "OK", ButtonVariant::Submit, |s, _| s.dialog = None)]))
            .on_close(close),
        Dialog::Question { id, title, text: body } => KitDialog::new("question", title)
            .open(true)
            .modal(true)
            .body_padded(true)
            .width(460.0)
            .fit()
            .close_button(false)
            .child(text(body).font(k.ty.ui).color(k.c.text_base).wrap())
            .footer(buttons(vec![
                button(k, "No", ButtonVariant::Outline, move |s, _| s.answer_question(id, false)),
                button(k, "Yes", ButtonVariant::Submit, move |s, _| s.answer_question(id, true)),
            ])),
        Dialog::Unsaved(then) => {
            let (a, b) = (then.clone(), then.clone());
            KitDialog::new("unsaved", "Save the organ's changes?")
                .open(true)
                .modal(true)
            .body_padded(true)
                .width(460.0)
                .fit()
                .child(text("The combinations, MIDI settings or voicing of this organ have changed since it was last saved.").font(k.ty.ui).color(k.c.text_base).wrap())
                .footer(buttons(vec![
                    button(k, "Cancel", ButtonVariant::Ghost, |s, _| s.dialog = None),
                    button(k, "Don't save", ButtonVariant::Outline, move |s, tx| s.proceed(a.clone(), false, tx)),
                    button(k, "Save", ButtonVariant::Submit, move |s, tx| s.proceed(b.clone(), true, tx)),
                ]))
                .on_close(close)
        }
        Dialog::Confirm { title, text: body, confirm, then } => KitDialog::new("confirm", title)
            .open(true)
            .modal(true)
            .body_padded(true)
            .width(460.0)
            .fit()
            .child(text(body).font(k.ty.ui).color(k.c.text_base).wrap())
            .footer(buttons(vec![
                button(k, "Cancel", ButtonVariant::Ghost, |s, _| s.dialog = None),
                button(k, &confirm, ButtonVariant::Danger, move |s, _| s.confirmed(then.clone())),
            ]))
            .on_close(close),
        Dialog::Properties(p) => KitDialog::new("properties", p["name"].as_str().unwrap_or("Organ").to_owned())
            .open(true)
            .modal(true)
            .body_padded(true)
            .width(620.0)
            .fit()
            .child(property_rows(k, &p))
            .footer(buttons(vec![button(k, "Close", ButtonVariant::Submit, |s, _| s.dialog = None)]))
            .on_close(close),
        Dialog::MidiFile { path } => {
            let mapping = |label: &str, variant: ButtonVariant, value: &'static str| {
                let path = path.clone();
                button(k, label, variant, move |s, _| {
                    s.dialog = None;
                    s.post(json!({"cmd": "loadMidiFile", "path": path, "mapping": value}));
                })
            };
            KitDialog::new("midi-file", "Play a MIDI file")
                .open(true)
                .modal(true)
            .body_padded(true)
                .width(520.0)
                .fit()
                .description("Which MIDI channels play which manuals? (The Recorder / Player panel starts and stops it.)")
                .child(style::dim_text(k, path.clone()))
                .footer(buttons(vec![
                    button(k, "Cancel", ButtonVariant::Ghost, |s, _| s.dialog = None),
                    mapping("Organ's own numbers", ButtonVariant::Outline, "inputNumber"),
                    mapping("Pedal first", ButtonVariant::Outline, "pedalFirst"),
                    mapping("Pedal last", ButtonVariant::Submit, "pedalLast"),
                ]))
                .on_close(close)
        }
        Dialog::About => KitDialog::new("about", "GrandOrgue")
            .open(true)
            .modal(true)
            .body_padded(true)
            .width(460.0)
            .fit()
            .child(
                col()
                    .gap(10.0)
                    .items_center()
                    .child(style::glyph(&icons::ORGAN, 48.0, k.c.icon_accent))
                    .child(text(format!("Version {}", env!("CARGO_PKG_VERSION"))).font(k.ty.body_medium).color(k.c.text_base))
                    .child(style::dim_text(k, "A virtual pipe organ: the GrandOrgue sound engine with an interface drawn by Rune.").align(rune::Align::Center))
                    .child(style::dim_text(k, "Free software under the GNU GPL, version 3 or later. GrandOrgue contributors; Hauptwerk import after OdfEdit.").align(rune::Align::Center)),
            )
            .footer(buttons(vec![button(k, "Close", ButtonVariant::Submit, |s, _| s.dialog = None)]))
            .on_close(close),
    };
    built.build(k, layer);
}

/// A card over the workspace while an organ loads, with its progress and a way out.
pub fn progress(s: &State, cx: &mut Cx<State>) -> Option<El> {
    let k = style::kit(cx.system_dark());
    let p = s.progress.as_ref()?;
    let bar = el()
        .w_full()
        .h(6.0)
        .radius(3.0)
        .fill(k.c.surface_weak)
        .child(
            el().absolute(0.0, 0.0)
                .h(6.0)
                .w_frac(p.fraction())
                .radius(3.0)
                .fill(k.c.text_accent),
        );
    let card = col()
        .w(440.0)
        .gap(12.0)
        .padding(24.0)
        .radius(14.0)
        .fill(k.c.surface_raised)
        .border(1.0, k.c.border_weak)
        .shadow(12.0, 40.0, Color::BLACK.alpha(0.35))
        .child(
            text(p.title.clone())
                .font(k.ty.body_medium)
                .color(k.c.text_base),
        )
        .child(bar)
        .child(
            row()
                .w_full()
                .gap(12.0)
                .center_y()
                .child(
                    style::dim_text(k, p.message.clone())
                        .truncate_middle()
                        .grow(1.0),
                )
                .child(style::dim_text(
                    k,
                    if p.max > 0.0 {
                        format!("{:.0}%", p.fraction() * 100.0)
                    } else {
                        String::new()
                    },
                )),
        )
        .child(
            row().w_full().justify_end().child(
                Button::new("Cancel")
                    .variant(ButtonVariant::Outline)
                    .on_press(|s: &mut State| {
                        if let Some(e) = &s.engine {
                            e.cancel();
                        }
                    })
                    .build(k),
            ),
        );
    Some(
        col()
            .key("progress-overlay")
            .absolute(0.0, 0.0)
            .w_full()
            .h_full()
            .center()
            .fill(k.c.scrim.alpha(0.35))
            .child(card),
    )
}

/// Short messages along the bottom of the window.
pub fn notices(s: &State, cx: &mut Cx<State>) -> Option<El> {
    if s.notices.is_empty() {
        return None;
    }
    let k = style::kit(cx.system_dark());
    let mut c = col().gap(8.0).items_end();
    for n in &s.notices {
        let (glyph, colour) = match n.style.as_str() {
            "error" => (&icons::ERROR, k.c.danger.icon),
            "warning" => (&icons::WARNING, k.c.warning.icon),
            _ => (&icons::INFO, k.c.info.icon),
        };
        let id = n.id;
        c = c.child(
            row()
                .key(format!("notice-{id}"))
                .max_w(520.0)
                .gap(10.0)
                .px(14.0)
                .py(10.0)
                .center_y()
                .radius(10.0)
                .fill(k.c.surface_raised)
                .border(1.0, k.c.border_weak)
                .shadow(6.0, 24.0, Color::BLACK.alpha(0.3))
                .child(style::glyph(glyph, 16.0, colour))
                .child(
                    text(n.text.clone())
                        .font(k.ty.ui)
                        .color(k.c.text_base)
                        .shrink()
                        .min_w(0.0),
                ),
        );
    }
    // over the whole window, letting the pointer through to what is under it
    Some(
        col()
            .key("notices")
            .absolute(0.0, 0.0)
            .w_full()
            .h_full()
            .pr(16.0)
            .pb(40.0)
            .items_end()
            .justify_end()
            .inert()
            .child(c),
    )
}
