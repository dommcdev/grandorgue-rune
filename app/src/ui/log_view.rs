//! Log messages from the engine, newest first, and the MIDI monitor.

use rune::{col, el, row, text, Cx, El, ScrollSpec};
use rune_kit::{Button, ButtonVariant, ControlSize, Switch};
use serde_json::json;

use crate::app::State;
use crate::icons;
use crate::ui::style;

fn clock(ms: i64) -> String {
    if ms <= 0 {
        return String::new();
    }
    let secs = (ms / 1000) % 86400;
    format!(
        "{:02}:{:02}:{:02}",
        secs / 3600,
        (secs / 60) % 60,
        secs % 60
    )
}

pub fn view(s: &State, cx: &mut Cx<State>) -> El {
    let k = style::kit(cx.system_dark());
    let monitor = Switch::new(s.es.midi.monitor)
        .label("Log incoming MIDI")
        .on_toggle(|s: &mut State| {
            let on = !s.es.midi.monitor;
            s.es.midi.monitor = on;
            s.post(json!({"cmd": "midiMonitor", "value": on}));
        })
        .build(k);
    let copy = Button::new("Copy all")
        .control_size(ControlSize::Small)
        .variant(ButtonVariant::Outline)
        .on_press(|s: &mut State, tx: &mut rune::Tx| {
            let all: Vec<String> = s
                .log
                .iter()
                .map(|e| format!("{} {}: {}", clock(e.time), e.level, e.message))
                .collect();
            tx.copy(all.join("\n"));
        })
        .build(k);
    let clear = Button::new("Clear")
        .control_size(ControlSize::Small)
        .variant(ButtonVariant::Ghost)
        .on_press(|s: &mut State| {
            s.log.clear();
            s.log_unseen = 0;
        })
        .build(k);
    let mut list = col().w_full().gap(0.0);
    for (i, e) in s.log.iter().enumerate().rev().take(800) {
        let (glyph, colour) = match e.level.as_str() {
            "error" => (&icons::ERROR, k.c.danger.icon),
            "warning" => (&icons::WARNING, k.c.warning.icon),
            "midi" => (&icons::MIDI, k.c.info.icon),
            _ => (&icons::INFO, k.c.icon_muted),
        };
        list = list.child(
            row()
                .key(format!("log-{i}"))
                .w_full()
                .px(16.0)
                .py(6.0)
                .gap(10.0)
                .items_start()
                .border_sides([0.0, 0.0, 1.0, 0.0], k.c.border_weak)
                .child(style::glyph(glyph, 14.0, colour).mt(2.0))
                .child(
                    text(clock(e.time))
                        .font(k.ty.mono)
                        .color(k.c.text_faint)
                        .min_w(64.0),
                )
                .child(
                    text(e.message.clone())
                        .font(if e.level == "midi" {
                            k.ty.mono
                        } else {
                            k.ty.ui
                        })
                        .color(k.c.text_base)
                        .wrap()
                        .grow(1.0)
                        .shrink()
                        .min_w(0.0)
                        .selectable(true),
                ),
        );
    }
    if s.log.is_empty() {
        list = list.child(
            col()
                .w_full()
                .pt(40.0)
                .items_center()
                .child(style::dim_text(k, "Nothing logged yet.")),
        );
    }
    let header = row()
        .w_full()
        .px(16.0)
        .h(48.0)
        .gap(12.0)
        .center_y()
        .border_sides([0.0, 0.0, 1.0, 0.0], k.c.border_weak)
        .child(text("Log").font(k.ty.body_medium).color(k.c.text_base))
        .child(el().grow(1.0))
        .child(monitor)
        .child(copy)
        .child(clear);
    col()
        .key("log")
        .w_full()
        .h_full()
        .min_h(0.0)
        .fill(k.c.bg_base)
        .child(header)
        .child(
            el().key("log-scroll")
                .w_full()
                .grow(1.0)
                .min_h(0.0)
                .scroll(ScrollSpec::default())
                .child(list),
        )
}
