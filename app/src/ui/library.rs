//! The organ library: every organ GrandOrgue knows, to load, reorder or forget, and the ways to
//! add more. It is also the start page.

use rune::{col, el, row, text, text_input, Cx, El, ScrollSpec, Tx};
use rune_kit::{Button, ButtonVariant, ControlSize, IconButton, IconButtonVariant, Kit};
use serde_json::json;

use crate::app::{Confirmed, Dialog, LoadTarget, State, Then};
use crate::icons;
use crate::model::OrganEntry;
use crate::ui::{style, toolbar};

fn ago(seconds: i64) -> String {
    let now = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map_or(0, |d| d.as_secs() as i64);
    let d = (now - seconds).max(0);
    match d {
        _ if seconds <= 0 => "never".into(),
        0..120 => "just now".into(),
        120..7200 => format!("{} minutes ago", d / 60),
        7200..172800 => format!("{} hours ago", d / 3600),
        _ => format!("{} days ago", d / 86400),
    }
}

fn organ_row(s: &State, k: &Kit, o: &OrganEntry, first: bool, last: bool) -> El {
    let index = o.index;
    let loaded =
        s.es.organ
            .as_ref()
            .is_some_and(|l| l.name == o.name && (l.path == o.odf || o.archive.is_empty()));
    let mut details = vec![];
    if !o.builder.is_empty() {
        details.push(o.builder.clone());
    }
    if !o.recording.is_empty() {
        details.push(o.recording.clone());
    }
    let mut words = col().gap(3.0).grow(1.0).shrink().min_w(0.0).child(
        row()
            .gap(8.0)
            .center_y()
            .child(
                text(o.title.clone())
                    .font(k.ty.body_medium)
                    .color(if o.usable {
                        k.c.text_base
                    } else {
                        k.c.text_faint
                    })
                    .truncate(),
            )
            .children(loaded.then(|| style::badge(k, "Playing", k.c.success.icon)))
            .children((!o.usable).then(|| style::badge(k, "Missing", k.c.danger.icon)))
            .children(o.midi.then(|| style::badge(k, "MIDI", k.c.info.icon))),
    );
    if !details.is_empty() {
        words = words.child(style::dim_text(k, details.join(" · ")).truncate());
    }
    let path = if o.archive.is_empty() {
        o.path.clone()
    } else {
        format!("{} → {}", o.archive, o.odf)
    };
    words = words.child(
        text(path)
            .font(k.ty.text_xsmall)
            .color(k.c.text_faint)
            .truncate_middle(),
    );

    let load = Button::new(if loaded { "Reload" } else { "Load" })
        .control_size(ControlSize::Small)
        .variant(if loaded {
            ButtonVariant::Outline
        } else {
            ButtonVariant::Submit
        })
        .disabled(!o.usable)
        .on_press(move |s: &mut State, tx: &mut Tx| {
            s.request(Then::Load(LoadTarget::Index(index)), tx)
        })
        .build(k);
    let small = |glyph: &'static rune::Icon, help: &str, disabled: bool| {
        IconButton::new(glyph)
            .control_size(ControlSize::Small)
            .variant(IconButtonVariant::GhostMuted)
            .help(help.to_owned())
            .disabled(disabled)
    };
    let actions = row()
        .gap(2.0)
        .center_y()
        .child(load)
        .child(
            small(&icons::ARROW_UP, "Move up", first)
                .on_press(move |s: &mut State| {
                    s.act(
                        json!({"cmd": "moveOrgan", "from": index, "to": index.saturating_sub(1)}),
                    );
                    s.refresh_organs();
                })
                .build(k),
        )
        .child(
            small(&icons::ARROW_DOWN, "Move down", last)
                .on_press(move |s: &mut State| {
                    s.act(json!({"cmd": "moveOrgan", "from": index, "to": index + 1}));
                    s.refresh_organs();
                })
                .build(k),
        )
        .child(
            small(&icons::TRASH, "Remove from the library", loaded)
                .on_press(move |s: &mut State| {
                    s.dialog = Some(Dialog::Confirm {
                        title: "Remove this organ from the library?".into(),
                        text: "Its files stay where they are; you can open it again at any time."
                            .into(),
                        confirm: "Remove".into(),
                        then: Confirmed::RemoveOrgan(index),
                    })
                })
                .build(k),
        );
    let used = style::dim_text(k, ago(o.last_use)).min_w(96.0);
    row()
        .key(format!("organ-{index}"))
        .w_full()
        .px(16.0)
        .py(12.0)
        .gap(16.0)
        .center_y()
        .child(style::glyph(
            &icons::ORGAN,
            22.0,
            if o.usable {
                k.c.icon_accent
            } else {
                k.c.icon_faint
            },
        ))
        .child(words)
        .child(used)
        .child(actions)
}

pub fn view(s: &State, cx: &mut Cx<State>) -> El {
    let k = style::kit(cx.system_dark());
    let filter = s.library_filter.text.to_lowercase();
    let organs: Vec<&OrganEntry> = s
        .organs
        .iter()
        .filter(|o| {
            filter.is_empty()
                || format!("{} {} {}", o.title, o.builder, o.path)
                    .to_lowercase()
                    .contains(&filter)
        })
        .collect();
    let n = s.organs.len();

    let search = row()
        .w(280.0)
        .h(32.0)
        .px(10.0)
        .gap(8.0)
        .center_y()
        .radius(8.0)
        .fill(k.c.surface_base)
        .border(1.0, k.c.border_weak)
        .child(style::glyph(&icons::SEARCH, 14.0, k.c.icon_muted))
        .child(
            text_input(&s.library_filter, k.ty.ui)
                .key("library-filter")
                .label("Search organs")
                .single_line()
                .grow(1.0)
                .placeholder("Search organs", k.c.text_faint)
                .on_edit(|s: &mut State| &mut s.library_filter),
        );
    let buttons = row()
        .gap(8.0)
        .child(
            Button::new("Open organ file…")
                .variant(ButtonVariant::Submit)
                .leading(style::glyph(&icons::FOLDER_OPEN, 15.0, k.c.submit_fg))
                .on_press(|s: &mut State, tx: &mut Tx| toolbar::open_organ_file(s, tx))
                .build(k),
        )
        .child(
            Button::new("Install package…")
                .variant(ButtonVariant::Outline)
                .leading(style::glyph(&icons::PACKAGE, 15.0, k.c.icon_base))
                .on_press(|s: &mut State, tx: &mut Tx| toolbar::install_package(s, tx))
                .build(k),
        );

    let mut list = col()
        .w_full()
        .radius(10.0)
        .fill(k.c.surface_raised_base)
        .border(1.0, k.c.border_weak);
    if organs.is_empty() {
        list = list.child(
            col()
                .w_full()
                .py(48.0)
                .gap(8.0)
                .items_center()
                .child(style::glyph(&icons::ORGAN, 40.0, k.c.icon_faint))
                .child(text(if n == 0 { "No organs yet" } else { "No organs match" }).font(k.ty.body_medium).color(k.c.text_base))
                .child(style::dim_text(
                    k,
                    "Open a GrandOrgue organ (.organ), an organ package (.orgue) or an unencrypted Hauptwerk organ (.Organ_Hauptwerk_xml), or drop one onto the window.",
                ).max_w(440.0).align(rune::Align::Center)),
        );
    }
    let count = organs.len();
    for (i, o) in organs.into_iter().enumerate() {
        list = list.child(organ_row(s, k, o, o.index == 0, o.index + 1 >= n));
        if i + 1 < count {
            list = list.child(
                el().w_full()
                    .pl(16.0)
                    .child(el().h(1.0).w_full().fill(k.c.border_weak)),
            );
        }
    }

    let header = row()
        .w_full()
        .gap(16.0)
        .center_y()
        .child(
            col()
                .grow(1.0)
                .gap(4.0)
                .child(style::heading(k, "Organ library"))
                .child(style::dim_text(k, "Organs you have opened. The order is the one used to load the first organ at start-up.")),
        )
        .child(buttons);
    let body = col()
        .w_full()
        .max_w(1000.0)
        .px(32.0)
        .py(28.0)
        .gap(20.0)
        .child(header)
        .child(
            row()
                .w_full()
                .child(search)
                .child(el().grow(1.0))
                .child(style::dim_text(k, format!("{n} organs"))),
        )
        .child(list);
    el().key("library")
        .w_full()
        .h_full()
        .fill(k.c.bg_base)
        .scroll(ScrollSpec::default())
        .child(row().w_full().justify_center().child(body))
}
