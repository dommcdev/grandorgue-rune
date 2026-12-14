//! The organ library: every organ GrandOrgue knows, to load, reorder or forget, and the ways to
//! add more. It is also the start page.

use rune::{col, el, row, text, text_input, Cx, El, ScrollSpec, Tx};
use rune_kit::{Button, ButtonVariant, ControlSize, IconButton, IconButtonVariant, Kit};
use serde_json::json;

use crate::app::{Confirmed, Dialog, LoadTarget, State, Then};
use crate::icons;
use crate::model::OrganEntry;
use crate::ui::{style, toolbar};

/// The library shows a search once it is long enough to need one.
const SEARCH_FROM: usize = 7;

fn ago(seconds: i64) -> String {
    let now = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map_or(0, |d| d.as_secs() as i64);
    let d = (now - seconds).max(0);
    match d {
        _ if seconds <= 0 => String::new(),
        0..3600 => "Today".into(),
        3600..86_400 => "Today".into(),
        86_400..172_800 => "Yesterday".into(),
        172_800..2_592_000 => format!("{} days ago", d / 86_400),
        _ => format!("{} months ago", d / 2_592_000),
    }
}

/// Whether a library entry is the organ playing: of the entries for it, the one used last.
fn is_playing(s: &State, o: &OrganEntry) -> bool {
    let Some(l) = &s.es.organ else { return false };
    let matches = |e: &OrganEntry| e.usable && e.name == l.name && (l.path == e.odf || e.archive.is_empty());
    matches(o)
        && s.organs
            .iter()
            .filter(|e| matches(e))
            .all(|e| e.last_use <= o.last_use)
}

fn organ_row(s: &State, k: &Kit, o: &OrganEntry, first: bool, last: bool) -> El {
    let index = o.index;
    let loaded = is_playing(s, o);
    let where_from = if o.archive.is_empty() {
        o.path.clone()
    } else {
        format!("{} (in {})", o.odf, o.archive)
    };
    let title = row()
        .gap(8.0)
        .center_y()
        .child(
            text(if o.name.is_empty() { o.title.clone() } else { o.name.clone() })
                .font(k.ty.body_medium)
                .color(if o.usable {
                    k.c.text_base
                } else {
                    k.c.text_faint
                })
                .truncate(),
        )
        .children(loaded.then(|| style::badge(k, "Playing", k.c.text_accent)))
        .children((!o.usable).then(|| style::badge(k, "Missing", k.c.danger.icon)));
    let mut words = col()
        .gap(2.0)
        .grow(1.0)
        .shrink()
        .min_w(0.0)
        .help(where_from)
        .child(title);
    if !o.builder.is_empty() {
        words = words.child(
            text(o.builder.clone())
                .font(k.ty.text_small)
                .color(k.c.text_muted)
                .truncate(),
        );
    }

    let load = Button::new(if loaded { "Reload" } else { "Load" })
        .variant(if loaded {
            ButtonVariant::Ghost
        } else {
            ButtonVariant::Outline
        })
        .disabled(!o.usable)
        .on_press(move |s: &mut State, tx: &mut Tx| {
            let then = if loaded {
                Then::Reload
            } else {
                Then::Load(LoadTarget::Index(index))
            };
            s.request(then, tx)
        })
        .build(k);
    let small = |glyph: &'static rune::Icon, help: &str, disabled: bool| {
        IconButton::new(glyph)
            .control_size(ControlSize::Small)
            .variant(IconButtonVariant::GhostMuted)
            .help(help.to_owned())
            .disabled(disabled)
    };
    // the rarer actions appear while the pointer is on the row
    let more = row()
        .gap(0.0)
        .center_y()
        .group_opacity(0.0, 1.0)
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
                        text: "Its files stay where they are, so you can open it again.".into(),
                        confirm: "Remove".into(),
                        then: Confirmed::RemoveOrgan(index),
                    })
                })
                .build(k),
        );
    row()
        .key(format!("organ-{index}"))
        .w_full()
        .min_h(60.0)
        .px(16.0)
        .py(10.0)
        .gap(16.0)
        .center_y()
        .hover_group()
        .hover_fill(k.c.hover)
        .child(words)
        .child(
            text(ago(o.last_use))
                .font(k.ty.text_small)
                .color(k.c.text_faint)
                .min_w(84.0),
        )
        .child(more)
        .child(load)
}

pub fn view(s: &State, cx: &mut Cx<State>) -> El {
    let k = style::kit(cx.system_dark());
    let n = s.organs.len();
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

    let buttons = row()
        .gap(8.0)
        .child(
            Button::new("Install package…")
                .variant(ButtonVariant::Ghost)
                .on_press(|s: &mut State, tx: &mut Tx| toolbar::install_package(s, tx))
                .build(k),
        )
        .child(
            Button::new("Open organ…")
                .variant(ButtonVariant::Submit)
                .on_press(|s: &mut State, tx: &mut Tx| toolbar::open_organ_file(s, tx))
                .build(k),
        );
    let header = row()
        .w_full()
        .gap(16.0)
        .center_y()
        .child(style::page_title(k, "Organs"))
        .child(el().grow(1.0))
        .child(buttons);

    let mut body = col()
        .w_full()
        .max_w(880.0)
        .px(32.0)
        .pt(28.0)
        .pb(48.0)
        .gap(20.0)
        .child(header);
    if n >= SEARCH_FROM {
        body = body.child(
            row()
                .w(280.0)
                .h(32.0)
                .px(10.0)
                .gap(8.0)
                .center_y()
                .radius(8.0)
                .fill(k.c.surface_base)
                .child(style::glyph(&icons::SEARCH, 14.0, k.c.icon_muted))
                .child(
                    text_input(&s.library_filter, k.ty.ui)
                        .key("library-filter")
                        .label("Search organs")
                        .single_line()
                        .grow(1.0)
                        .placeholder("Search", k.c.text_faint)
                        .on_edit(|s: &mut State| &mut s.library_filter),
                ),
        );
    }
    if n == 0 {
        body = body.child(
            col()
                .w_full()
                .py(56.0)
                .gap(10.0)
                .items_center()
                .radius(10.0)
                .fill(k.c.surface_raised_base)
                .child(style::glyph(&icons::ORGAN, 36.0, k.c.icon_faint))
                .child(
                    text("No organs yet")
                        .font(k.ty.body_medium)
                        .color(k.c.text_base),
                )
                .child(style::dim_text(
                    k,
                    "Open an organ, or drop its file on this window.",
                )),
        );
    } else if organs.is_empty() {
        body = body.child(style::dim_text(k, "No organs match."));
    } else {
        let rows: Vec<El> = organs
            .iter()
            .map(|o| organ_row(s, k, o, o.index == 0, o.index + 1 >= n))
            .collect();
        body = body.child(style::rows_box(k, rows));
    }
    el().key("library")
        .w_full()
        .h_full()
        .fill(k.c.bg_base)
        .scroll(ScrollSpec::default())
        .child(col().w_full().items_center().child(body))
}
