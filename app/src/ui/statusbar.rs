//! The status bar: audio state, MIDI activity, loading progress and log warnings.

use rune::{el, row, text, Color, Cx, El, Tx};

use crate::app::State;
use crate::icons;
use crate::ui::style;
use crate::workspace::Tab;

pub fn view(s: &State, cx: &mut Cx<State>) -> El {
    let k = style::kit(cx.system_dark());
    let sound = &s.es.sound;
    let (audio_colour, audio_text) = if sound.open {
        let ms = sound.samples_per_buffer as f32 * 1000.0 / sound.sample_rate.max(1) as f32;
        (
            Color::srgb(0x3FB950),
            format!(
                "{:.1} kHz · {} samples · {:.1} ms",
                sound.sample_rate as f32 / 1000.0,
                sound.samples_per_buffer,
                ms
            ),
        )
    } else if s.engine.is_none() {
        (k.c.text_faint, "Starting audio…".to_owned())
    } else {
        (Color::srgb(0xE5534B), "No audio output".to_owned())
    };
    let audio = row()
        .key("status-audio")
        .gap(6.0)
        .center_y()
        .px(8.0)
        .h_full()
        .hover_fill(k.c.hover)
        .on_press(|s: &mut State, tx: &mut Tx| crate::settings::open(s, "audio", tx))
        .help("Audio settings")
        .child(el().size(7.0, 7.0).radius(3.5).fill(audio_colour))
        .child(style::dim_text(k, audio_text));
    let midi = row()
        .key("status-midi")
        .gap(6.0)
        .center_y()
        .px(8.0)
        .h_full()
        .hover_fill(k.c.hover)
        .on_press(|s: &mut State, tx: &mut Tx| crate::settings::open(s, "midi", tx))
        .help(if s.es.midi.has_active_input {
            "MIDI input (lights on activity)"
        } else {
            "No MIDI input device is enabled"
        })
        .child(style::led(
            if s.es.midi.has_active_input {
                Color::srgb(0x4C9AFF)
            } else {
                Color::srgb(0x888888)
            },
            7.0,
            &s.meters.midi,
        ))
        .child(style::dim_text(
            k,
            if s.es.midi.has_active_input {
                "MIDI"
            } else {
                "No MIDI input"
            },
        ));

    // the voices sounding against the polyphony limit (the limit is a sound engine setting)
    let polyphony = row()
        .key("status-polyphony")
        .gap(6.0)
        .center_y()
        .px(8.0)
        .h_full()
        .hover_fill(k.c.hover)
        .on_press(|s: &mut State, tx: &mut Tx| crate::settings::open(s, "engine", tx))
        .help("Voices in use against the polyphony limit")
        .child(style::dim_text(
            k,
            format!("Polyphony {}", s.es.polyphony_limit),
        ))
        .child(
            el().w(48.0)
                .h(4.0)
                .radius(2.0)
                .fill(k.c.surface_weak)
                .child(
                    el().absolute(0.0, 0.0)
                        .h(4.0)
                        .w(48.0)
                        .radius(2.0)
                        .fill(k.c.text_accent)
                        .origin(0.0, 0.5)
                        .live_w_frac(&s.meters.polyphony),
                ),
        );

    let progress = s.progress.as_ref().map(|p| {
        let bar = el()
            .w(140.0)
            .h(4.0)
            .radius(2.0)
            .fill(k.c.surface_weak)
            .child(
                el().absolute(0.0, 0.0)
                    .h(4.0)
                    .w(140.0 * p.fraction())
                    .radius(2.0)
                    .fill(k.c.text_accent),
            );
        row()
            .gap(8.0)
            .center_y()
            .px(8.0)
            .child(style::dim_text(k, p.title.clone()))
            .child(bar)
    });

    let warnings = (s.log_unseen > 0).then(|| {
        row()
            .key("status-log")
            .gap(6.0)
            .center_y()
            .px(8.0)
            .h_full()
            .hover_fill(k.c.hover)
            .on_press(|s: &mut State, tx: &mut Tx| s.open_tab(Tab::Log, tx))
            .child(style::glyph(&icons::WARNING, 13.0, k.c.warning.icon))
            .child(style::dim_text(
                k,
                format!("{} new in the log", s.log_unseen),
            ))
    });
    let organ = s.es.organ.as_ref().map(|o| {
        let mut parts = Vec::new();
        if !o.pitch.is_empty() {
            parts.push(format!("Pitch {}", o.pitch));
        }
        if o.modified {
            parts.push("Unsaved changes".into());
        }
        style::dim_text(k, parts.join(" · ")).px(8.0)
    });

    row()
        .key("statusbar")
        .w_full()
        .h(26.0)
        .center_y()
        .fill(k.c.bg_deep)
        .border_sides([1.0, 0.0, 0.0, 0.0], k.c.border_weak)
        .child(audio)
        .child(midi)
        .child(polyphony)
        .children(progress)
        .child(el().grow(1.0))
        .children(organ)
        .children(warnings)
        .child(
            text(format!("GrandOrgue {}", env!("CARGO_PKG_VERSION")))
                .font(k.ty.text_xsmall)
                .color(k.c.text_faint)
                .px(10.0),
        )
}
