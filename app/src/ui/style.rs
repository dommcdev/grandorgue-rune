//! Shared look: the component kit and the small building blocks every view uses.

use std::sync::OnceLock;

use rune::{col, el, icon, row, text, Color, El, Icon, Live, TextStyle};
use rune_kit::{Kit, PaletteSeed};

/// The kit for the window's appearance: neutral greys with a warm brass accent.
pub fn kit(dark: bool) -> &'static Kit {
    static DARK: OnceLock<Kit> = OnceLock::new();
    static LIGHT: OnceLock<Kit> = OnceLock::new();
    let build = |dark: bool| {
        let base = Kit::neutral(dark);
        let seed = PaletteSeed {
            bg: base.c.bg_base,
            fg: base.c.text_base,
            accent: if dark {
                Color::srgb(0xD9A441)
            } else {
                Color::srgb(0xA8701A)
            },
        };
        let mut k = Kit::from_palette(seed);
        k.dark = dark;
        k
    };
    if dark {
        DARK.get_or_init(|| build(true))
    } else {
        LIGHT.get_or_init(|| build(false))
    }
}

pub fn glyph(i: &'static Icon, size: f32, color: Color) -> El {
    icon(i, size).color(color)
}

/// A titled group of settings rows in a rounded card.
pub fn card(k: &Kit, title: &str, rows: Vec<El>) -> El {
    let mut body = col()
        .w_full()
        .radius(10.0)
        .fill(k.c.surface_raised_base)
        .border(1.0, k.c.border_weak);
    let n = rows.len();
    for (i, r) in rows.into_iter().enumerate() {
        body = body.child(r);
        if i + 1 < n {
            body = body.child(
                el().w_full()
                    .pl(16.0)
                    .child(el().h(1.0).w_full().fill(k.c.border_weak)),
            );
        }
    }
    let mut c = col().w_full().gap(8.0);
    if !title.is_empty() {
        c = c.child(
            text(title.to_owned())
                .font(k.ty.small_medium)
                .color(k.c.text_muted)
                .pl(4.0),
        );
    }
    c.child(body)
}

/// A settings row: a label and description on the left, the control on the right.
pub fn setting(k: &Kit, label: &str, description: &str, control: El) -> El {
    let mut words = col()
        .gap(2.0)
        .grow(1.0)
        .shrink()
        .min_w(0.0)
        .child(text(label.to_owned()).font(k.ty.ui).color(k.c.text_base));
    if !description.is_empty() {
        words = words.child(
            text(description.to_owned())
                .font(k.ty.text_small)
                .color(k.c.text_muted)
                .wrap(),
        );
    }
    row()
        .w_full()
        .min_h(52.0)
        .px(16.0)
        .py(10.0)
        .gap(16.0)
        .center_y()
        .child(words)
        .child(control)
}

/// A row that only says something (no control).
pub fn note(k: &Kit, message: &str) -> El {
    row().w_full().px(16.0).py(12.0).child(
        text(message.to_owned())
            .font(k.ty.text_small)
            .color(k.c.text_muted)
            .wrap(),
    )
}

pub fn heading(k: &Kit, title: &str) -> El {
    text(title.to_owned())
        .font(TextStyle {
            size: 22.0,
            weight: 600.0,
            line_height: 28.0,
            ..k.ty.body
        })
        .color(k.c.text_base)
}

/// A horizontal level meter bound to live values: the level bar, a peak tick and a clip light.
pub fn meter(
    k: &Kit,
    key: String,
    width: f32,
    height: f32,
    level: &Live<f32>,
    peak: &Live<f32>,
    clip: &Live<f32>,
) -> El {
    let bar = |c: Color| el().absolute(0.0, 0.0).h(height).w(width).fill(c);
    // green to amber to red, revealed by the level
    let fill = el()
        .absolute(0.0, 0.0)
        .h(height)
        .w(width)
        .gradient(Color::srgb(0x3FB950), Color::srgb(0xE5534B))
        .origin(0.0, 0.5)
        .live_w_frac(level)
        .radius(height / 2.0);
    // the recent peak as a faint bar behind the level
    let peak_tick = el()
        .absolute(0.0, 0.0)
        .h(height)
        .w(width)
        .radius(height / 2.0)
        .fill(k.c.text_base.alpha(0.18))
        .origin(0.0, 0.5)
        .live_w_frac(peak);
    let clip_light = el()
        .absolute(width + 3.0, 0.0)
        .size(height, height)
        .radius(height / 2.0)
        .fill(Color::srgb(0xE5534B))
        .live_opacity(clip);
    el().key(key)
        .w(width + height + 3.0)
        .h(height)
        .child(bar(k.c.surface_weak).radius(height / 2.0))
        .child(peak_tick)
        .child(fill)
        .child(clip_light)
}

/// A small round light that glows while a live value is up (MIDI activity).
pub fn led(color: Color, size: f32, glow: &Live<f32>) -> El {
    el().size(size, size)
        .radius(size / 2.0)
        .fill(color.alpha(0.25))
        .child(
            el().absolute(0.0, 0.0)
                .size(size, size)
                .radius(size / 2.0)
                .fill(color)
                .live_opacity(glow),
        )
}

pub fn badge(k: &Kit, label: &str, color: Color) -> El {
    row()
        .px(6.0)
        .h(18.0)
        .center_y()
        .radius(9.0)
        .fill(color.alpha(0.16))
        .child(
            text(label.to_owned())
                .font(k.ty.text_xsmall_medium)
                .color(color),
        )
}

/// A section label inside a list.
pub fn eyebrow(k: &Kit, label: &str) -> El {
    text(label.to_uppercase())
        .font(TextStyle {
            tracking: 0.6,
            ..k.ty.text_xsmall_medium
        })
        .color(k.c.text_faint)
}

/// Secondary text, wrapping at the width it is given.
pub fn dim_text(k: &Kit, s: impl Into<String>) -> El {
    text(s.into())
        .font(k.ty.text_small)
        .color(k.c.text_muted)
        .wrap()
}
