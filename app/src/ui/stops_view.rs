//! The organ's stops, couplers and tremulants as switches, by division: a plain, readable way
//! to register that doesn't depend on the organ's panels.

use rune::{col, el, row, text, Cx, El, ScrollSpec};
use serde_json::{json, Value};

use crate::app::State;
use crate::ui::style;

pub fn view(s: &State, cx: &mut Cx<State>) -> El {
    let k = style::kit(cx.system_dark());
    let divisions = s
        .stops
        .as_ref()
        .and_then(|v| v.get("divisions"))
        .and_then(Value::as_array)
        .cloned()
        .unwrap_or_default();
    let mut columns = row().w_full().gap(16.0).items_start().flex_wrap();
    for (di, d) in divisions.iter().enumerate() {
        let name = d["name"].as_str().unwrap_or("").to_owned();
        let mut chips = col().gap(4.0);
        for e in d["elements"].as_array().into_iter().flatten() {
            let id = e["id"].as_u64().unwrap_or(0);
            let on = e["on"].as_bool().unwrap_or(false);
            let kind = e["kind"].as_str().unwrap_or("stop");
            let accent = match kind {
                "coupler" => k.c.info.icon,
                "tremulant" => k.c.warning.icon,
                _ => k.c.text_accent,
            };
            let chip = row()
                .key(format!("stop-{id}"))
                .w_full()
                .h(32.0)
                .px(12.0)
                .gap(10.0)
                .center_y()
                .radius(7.0)
                .fill(if on {
                    accent.alpha(0.18)
                } else {
                    k.c.surface_base
                })
                .border(
                    1.0,
                    if on {
                        accent.alpha(0.6)
                    } else {
                        k.c.border_weak
                    },
                )
                .hover_fill(if on { accent.alpha(0.26) } else { k.c.hover })
                .role("switch")
                .checked(on)
                .focusable(true)
                .on_press(move |s: &mut State| {
                    s.post(json!({"cmd": "setStop", "id": id, "on": !on}));
                    // the engine answers in order, so this reads the stop as just set
                    s.refresh_stops();
                })
                .child(el().size(8.0, 8.0).radius(4.0).fill(if on {
                    accent
                } else {
                    k.c.border_base
                }))
                .child(
                    text(e["name"].as_str().unwrap_or("").to_owned())
                        .font(if on { k.ty.ui_medium } else { k.ty.ui })
                        .color(k.c.text_base)
                        .truncate(),
                );
            chips = chips.child(chip);
        }
        columns = columns.child(
            col()
                .key(format!("division-{di}"))
                .w(220.0)
                .gap(8.0)
                .child(text(name.clone()).font(k.ty.text_small_medium).color(k.c.text_muted).pl(2.0))
                .child(chips),
        );
    }
    let body = if divisions.is_empty() {
        col()
            .w_full()
            .pt(60.0)
            .items_center()
            .child(style::dim_text(
                k,
                if s.es.organ.is_some() {
                    "This organ has no stops to list."
                } else {
                    "No organ is loaded."
                },
            ))
    } else {
        col()
            .w_full()
            .px(28.0)
            .py(24.0)
            .gap(18.0)
            .child(style::page_title(k, "Stops"))
            .child(columns)
    };
    el().key("stops")
        .w_full()
        .h_full()
        .fill(k.c.bg_base)
        .scroll(ScrollSpec::default())
        .child(body)
}
