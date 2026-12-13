//! The organ's MIDI-configurable objects, to find one and set what it responds to.

use rune::{col, el, row, text, text_input, Cx, El, ScrollSpec, Tx};
use rune_kit::{Button, ButtonVariant, ControlSize};
use serde_json::Value;

use crate::app::State;
use crate::icons;
use crate::ui::style;

pub fn view(s: &State, cx: &mut Cx<State>) -> El {
    let k = style::kit(cx.system_dark());
    let filter = s.midi_objects_filter.text.to_lowercase();
    let objects = s
        .midi_objects
        .as_ref()
        .and_then(|v| v.get("objects"))
        .and_then(Value::as_array)
        .cloned()
        .unwrap_or_default();
    let search = row()
        .w(300.0)
        .h(32.0)
        .px(10.0)
        .gap(8.0)
        .center_y()
        .radius(8.0)
        .fill(k.c.surface_base)
        .border(1.0, k.c.border_weak)
        .child(style::glyph(&icons::SEARCH, 14.0, k.c.icon_muted))
        .child(
            text_input(&s.midi_objects_filter, k.ty.ui)
                .key("midi-filter")
                .label("Search MIDI objects")
                .single_line()
                .grow(1.0)
                .placeholder("Search MIDI objects", k.c.text_faint)
                .on_edit(|s: &mut State| &mut s.midi_objects_filter),
        );
    let mut list = col()
        .w_full()
        .radius(10.0)
        .fill(k.c.surface_raised_base)
        .border(1.0, k.c.border_weak);
    let mut shown = 0;
    for o in objects.iter() {
        let name = o["name"].as_str().unwrap_or("");
        let kind = o["type"].as_str().unwrap_or("");
        let path = o["path"].as_str().unwrap_or("");
        if !filter.is_empty()
            && !format!("{name} {kind} {path}")
                .to_lowercase()
                .contains(&filter)
        {
            continue;
        }
        let id = o["id"].as_i64().unwrap_or(-1);
        let configured = o["configured"].as_bool().unwrap_or(false);
        if shown > 0 {
            list = list.child(
                el().w_full()
                    .pl(16.0)
                    .child(el().h(1.0).w_full().fill(k.c.border_weak)),
            );
        }
        shown += 1;
        list = list.child(
            row()
                .key(format!("midi-object-{id}"))
                .w_full()
                .px(16.0)
                .py(8.0)
                .gap(12.0)
                .center_y()
                .child(
                    col()
                        .grow(1.0)
                        .min_w(0.0)
                        .gap(2.0)
                        .child(
                            text(name.to_owned())
                                .font(k.ty.ui)
                                .color(k.c.text_base)
                                .truncate(),
                        )
                        .child(style::dim_text(
                            k,
                            if path.is_empty() {
                                kind.to_owned()
                            } else {
                                format!("{kind} · {path}")
                            },
                        )),
                )
                .children(configured.then(|| style::badge(k, "Configured", k.c.success.icon)))
                .child(
                    Button::new("Configure…")
                        .control_size(ControlSize::Small)
                        .variant(ButtonVariant::Outline)
                        .on_press(move |s: &mut State, tx: &mut Tx| s.open_midi_dialog(id, tx))
                        .build(k),
                ),
        );
    }
    let body = col()
        .w_full()
        .max_w(900.0)
        .px(28.0)
        .py(24.0)
        .gap(16.0)
        .child(style::heading(k, "MIDI objects"))
        .child(style::dim_text(k, "What each manual, stop, piston and swell responds to and sends. Tip: right-click a control on a panel to configure it directly."))
        .child(search)
        .child(if shown == 0 { style::dim_text(k, "Nothing to show.") } else { list });
    el().key("midi-objects")
        .w_full()
        .h_full()
        .fill(k.c.bg_base)
        .scroll(ScrollSpec::default())
        .child(row().w_full().justify_center().child(body))
}
