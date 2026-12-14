//! The sidebar: the organ's own panels first, GrandOrgue's built-in panels folded away below
//! them, then the few places that aren't panels.

use rune::{col, el, row, text, Cx, El, ScrollSpec, Tx};
use rune_kit::Kit;

use crate::app::State;
use crate::icons;
use crate::ui::style;
use crate::workspace::Tab;

/// The panels GrandOrgue adds to every organ.
const BUILT_IN: &[&str] = &[
    "Coupler manuals and volume",
    "Metronome",
    "Crescendo Pedal",
    "Divisionals",
    "Generals",
    "Combination Setter",
    "Master Controls",
    "Recorder / Player",
];

fn is_built_in(name: &str) -> bool {
    BUILT_IN.contains(&name) || name.starts_with("Coupler ")
}

fn entry(s: &State, k: &Kit, tab: Tab, label: String, glyph: &'static rune::Icon) -> El {
    let shown = s.ws.visible_tabs().contains(&tab);
    let key = format!("side-{}", tab.key());
    let press = tab.clone();
    row()
        .key(key)
        .h(30.0)
        .w_full()
        .px(10.0)
        .gap(10.0)
        .center_y()
        .radius(6.0)
        .fill(if shown {
            k.c.surface_hover
        } else {
            rune::Color::TRANSPARENT
        })
        .hover_fill(k.c.hover)
        .press_fill(k.c.pressed)
        .role("button")
        .focusable(true)
        .on_press(move |s: &mut State, tx: &mut Tx| s.open_tab(press.clone(), tx))
        .child(style::glyph(
            glyph,
            15.0,
            if shown {
                k.c.icon_accent
            } else {
                k.c.icon_muted
            },
        ))
        .child(
            text(label)
                .font(k.ty.ui)
                .color(if shown { k.c.text_base } else { k.c.text_muted })
                .truncate()
                .grow(1.0),
        )
}

/// A quiet title over a run of entries, only where the organ names its own groups.
fn group_title(k: &Kit, title: &str) -> El {
    row().px(10.0).pt(10.0).pb(2.0).child(
        text(title.to_owned())
            .font(k.ty.text_xsmall_medium)
            .color(k.c.text_faint),
    )
}

pub fn view(s: &State, cx: &mut Cx<State>) -> El {
    let k = style::kit(cx.system_dark());
    let mut list = col().w_full().gap(1.0).px(8.0).pt(10.0).pb(12.0);

    if let Some(organ) = &s.es.organ {
        let mut own: Vec<(usize, String)> = Vec::new();
        let mut grouped: Vec<(String, Vec<(usize, String)>)> = Vec::new();
        let mut built_in = Vec::new();
        for (i, p) in organ.panels.iter().enumerate() {
            let name = if p.name.is_empty() {
                format!("Panel {}", i + 1)
            } else {
                p.name.clone()
            };
            if i > 0 && is_built_in(&p.name) {
                built_in.push((i, name));
            } else if !p.group.is_empty() {
                match grouped.iter_mut().find(|(g, _)| *g == p.group) {
                    Some((_, items)) => items.push((i, name)),
                    None => grouped.push((p.group.clone(), vec![(i, name)])),
                }
            } else {
                own.push((i, name));
            }
        }
        for (i, name) in own {
            list = list.child(entry(s, k, Tab::Panel(i), name, &icons::CONSOLE));
        }
        for (group, items) in grouped {
            list = list.child(group_title(k, &group));
            for (i, name) in items {
                list = list.child(entry(s, k, Tab::Panel(i), name, &icons::CONSOLE));
            }
        }
        let built_in_count = built_in.len();
        if !built_in.is_empty() {
            let mut inner = col().w_full().gap(1.0).pt(2.0);
            for (i, name) in built_in {
                inner = inner.child(entry(s, k, Tab::Panel(i), name, &icons::SLIDERS));
            }
            let open = s.sidebar_more;
            let count = built_in_count;
            list = list.child(
                row()
                    .key("side-more")
                    .h(30.0)
                    .w_full()
                    .px(10.0)
                    .gap(10.0)
                    .center_y()
                    .radius(6.0)
                    .hover_fill(k.c.hover)
                    .press_fill(k.c.pressed)
                    .role("button")
                    .expanded(open)
                    .focusable(true)
                    .on_press(|s: &mut State| s.sidebar_more = !s.sidebar_more)
                    .child(style::glyph(
                        if open { &icons::CHEVRON_DOWN } else { &icons::CHEVRON_RIGHT_SMALL },
                        15.0,
                        k.c.icon_muted,
                    ))
                    .child(text("More panels").font(k.ty.ui).color(k.c.text_muted).grow(1.0))
                    .child(text(count.to_string()).font(k.ty.text_xsmall).color(k.c.text_faint)),
            );
            if open {
                list = list.child(inner.pl(4.0));
            }
        }
        list = list
            .child(el().h(14.0))
            .child(entry(s, k, Tab::Stops, "Stops".into(), &icons::STOPS))
            .child(entry(
                s,
                k,
                Tab::MidiObjects,
                "MIDI assignments".into(),
                &icons::MIDI,
            ));
    }
    let log = {
        let unseen = s.log_unseen;
        let mut e = entry(s, k, Tab::Log, "Log".into(), &icons::LOG);
        if unseen > 0 {
            e = e.child(style::badge(k, &unseen.to_string(), k.c.warning.icon));
        }
        e
    };
    list = list
        .child(entry(
            s,
            k,
            Tab::Library,
            "Organ library".into(),
            &icons::LIBRARY,
        ))
        .child(log);

    col()
        .key("sidebar")
        .w(236.0)
        .h_full()
        .min_h(0.0)
        .fill(k.c.bg_deep)
        .child(
            el().key("sidebar-scroll")
                .w_full()
                .grow(1.0)
                .min_h(0.0)
                .scroll(ScrollSpec::default())
                .child(list),
        )
}
