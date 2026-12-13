//! The sidebar: the organ's panels, grouped as the organ groups them, and the organ's tools.

use rune::{col, el, row, text, Cx, El, ScrollSpec, Tx};
use rune_kit::Kit;

use crate::app::State;
use crate::icons;
use crate::ui::style;
use crate::workspace::Tab;

/// The panels GrandOrgue builds itself, after the organ's own.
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

fn entry(
    s: &State,
    k: &Kit,
    tab: Tab,
    label: String,
    glyph: &'static rune::Icon,
    indent: f32,
) -> El {
    let open = s.ws.is_open(&tab);
    let shown = s.ws.visible_tabs().contains(&tab);
    let key = format!("side-{}", tab.key());
    let tab_for_press = tab.clone();
    row()
        .key(key)
        .h(30.0)
        .w_full()
        .pl(10.0 + indent)
        .pr(10.0)
        .gap(8.0)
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
        .on_press(move |s: &mut State, tx: &mut Tx| s.open_tab(tab_for_press.clone(), tx))
        .child(style::glyph(
            glyph,
            15.0,
            if open {
                k.c.icon_accent
            } else {
                k.c.icon_muted
            },
        ))
        .child(
            text(label)
                .font(if shown { k.ty.ui_medium } else { k.ty.ui })
                .color(if open { k.c.text_base } else { k.c.text_muted })
                .truncate()
                .grow(1.0),
        )
}

fn heading(k: &Kit, label: &str) -> El {
    row()
        .pl(12.0)
        .pt(14.0)
        .pb(4.0)
        .child(style::eyebrow(k, label))
}

pub fn view(s: &State, cx: &mut Cx<State>) -> El {
    let k = style::kit(cx.system_dark());
    let mut list = col().w_full().gap(1.0).px(6.0).pb(12.0);

    if let Some(organ) = &s.es.organ {
        let built_in = |name: &str| BUILT_IN.contains(&name) || name.starts_with("Coupler ");
        let mut console = Vec::new();
        let mut groups: Vec<(String, Vec<(usize, String)>)> = Vec::new();
        let mut controls = Vec::new();
        for (i, p) in organ.panels.iter().enumerate() {
            let name = if p.name.is_empty() {
                format!("Panel {}", i + 1)
            } else {
                p.name.clone()
            };
            if i > 0 && built_in(&p.name) {
                controls.push((i, name));
            } else if !p.group.is_empty() {
                match groups.iter_mut().find(|(g, _)| *g == p.group) {
                    Some((_, items)) => items.push((i, name)),
                    None => groups.push((p.group.clone(), vec![(i, name)])),
                }
            } else {
                console.push((i, name));
            }
        }
        list = list.child(heading(k, "Console"));
        for (i, name) in console {
            list = list.child(entry(s, k, Tab::Panel(i), name, &icons::CONSOLE, 0.0));
        }
        for (group, items) in groups {
            list = list.child(heading(k, &group));
            for (i, name) in items {
                list = list.child(entry(s, k, Tab::Panel(i), name, &icons::CONSOLE, 0.0));
            }
        }
        if !controls.is_empty() {
            list = list.child(heading(k, "Controls"));
            for (i, name) in controls {
                list = list.child(entry(s, k, Tab::Panel(i), name, &icons::SLIDERS, 0.0));
            }
        }
        list = list
            .child(heading(k, "Organ"))
            .child(entry(s, k, Tab::Stops, "Stops".into(), &icons::STOPS, 0.0))
            .child(entry(
                s,
                k,
                Tab::MidiObjects,
                "MIDI objects".into(),
                &icons::MIDI,
                0.0,
            ));
    } else {
        list = list.child(
            col()
                .px(12.0)
                .pt(16.0)
                .gap(6.0)
                .child(
                    text("No organ loaded")
                        .font(k.ty.ui_medium)
                        .color(k.c.text_base),
                )
                .child(style::dim_text(
                    k,
                    "Open one from the library to see its panels here.",
                )),
        );
    }
    list = list
        .child(heading(k, "Program"))
        .child(entry(
            s,
            k,
            Tab::Library,
            "Organ library".into(),
            &icons::LIBRARY,
            0.0,
        ))
        .child(entry(
            s,
            k,
            Tab::Settings,
            "Settings".into(),
            &icons::SETTINGS,
            0.0,
        ))
        .child({
            let unseen = s.log_unseen;
            let mut e = entry(s, k, Tab::Log, "Log".into(), &icons::LOG, 0.0);
            if unseen > 0 {
                e = e.child(style::badge(k, &unseen.to_string(), k.c.warning.icon));
            }
            e
        });

    col()
        .key("sidebar")
        .w(236.0)
        .h_full()
        .min_h(0.0)
        .fill(k.c.bg_deep)
        .border_sides([0.0, 1.0, 0.0, 0.0], k.c.border_weak)
        .child(
            el().key("sidebar-scroll")
                .w_full()
                .grow(1.0)
                .min_h(0.0)
                .scroll(ScrollSpec::default())
                .child(list),
        )
}
