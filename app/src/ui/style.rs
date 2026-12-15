//! Shared look: the component kit and the small building blocks every view uses.
//!
//! The organ's console is what people look at; the interface around it stays quiet. Type
//! hierarchy: a page title (20/600), group titles (13/500, muted), row labels (14/400) and,
//! rarely, a secondary line (13/400, muted). Groups are set apart by space and a shared
//! background, not by rules and capitals. Brass marks only what is on or chosen.

use std::sync::OnceLock;

use rune::{col, el, icon, row, text, Color, El, Icon, Live, TextStyle};
use rune_kit::{Kit, PaletteSeed};

use crate::icons;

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

pub const OK: u32 = 0x3FB950;
pub const BAD: u32 = 0xE5534B;

pub fn glyph(i: &'static Icon, size: f32, color: Color) -> El {
    icon(i, size).color(color)
}

pub fn page_title(k: &Kit, title: &str) -> El {
    text(title.to_owned())
        .font(TextStyle {
            line_height: 26.0,
            ..TextStyle::new(20.0, 600.0)
        })
        .color(k.c.text_base)
}

/// A titled group of rows on a shared background (common region): one setting per row.
pub fn group(k: &Kit, title: &str, rows: Vec<El>) -> El {
    let mut c = col().w_full().gap(8.0);
    if !title.is_empty() {
        c = c.child(
            text(title.to_owned())
                .font(k.ty.text_small_medium)
                .color(k.c.text_muted)
                .pl(2.0),
        );
    }
    c.child(rows_box(k, rows))
}

/// Rows on one rounded background, with hairlines between them.
pub fn rows_box(k: &Kit, rows: Vec<El>) -> El {
    let mut body = col().w_full().radius(10.0).fill(k.c.surface_raised_base);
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
    body
}

/// A row: its label on the left, its control on the right.
pub fn row_of(k: &Kit, label: &str, control: El) -> El {
    row()
        .w_full()
        .min_h(48.0)
        .px(16.0)
        .py(8.0)
        .gap(16.0)
        .center_y()
        .child(
            text(label.to_owned())
                .font(k.ty.body)
                .color(k.c.text_base)
                .wrap()
                .grow(1.0)
                .shrink()
                .min_w(0.0),
        )
        .child(control)
}

/// A row whose label needs a word of explanation: a muted second line.
pub fn row_sub(k: &Kit, label: &str, sub: &str, control: El) -> El {
    row()
        .w_full()
        .min_h(56.0)
        .px(16.0)
        .py(10.0)
        .gap(16.0)
        .center_y()
        .child(
            col()
                .gap(2.0)
                .grow(1.0)
                .shrink()
                .min_w(0.0)
                .child(text(label.to_owned()).font(k.ty.body).color(k.c.text_base))
                .child(
                    text(sub.to_owned())
                        .font(k.ty.text_small)
                        .color(k.c.text_muted)
                        .wrap(),
                ),
        )
        .child(control)
}

/// A row with a small help mark beside its label, for what only some people need to know.
pub fn row_help(k: &Kit, label: &str, help: &str, control: El) -> El {
    row()
        .w_full()
        .min_h(48.0)
        .px(16.0)
        .py(8.0)
        .gap(16.0)
        .center_y()
        .child(
            row()
                .gap(6.0)
                .center_y()
                .grow(1.0)
                .shrink()
                .min_w(0.0)
                .child(
                    text(label.to_owned())
                        .font(k.ty.body)
                        .color(k.c.text_base)
                        .wrap()
                        .shrink()
                        .min_w(0.0),
                )
                .child(
                    glyph(&icons::INFO, 14.0, k.c.icon_faint)
                        .help(help.to_owned())
                        .focusable(true)
                        .label(format!("About {label}")),
                ),
        )
        .child(control)
}

/// The header of something folded away: a chevron and a label. Attach `on_press` to toggle it.
pub fn disclosure(k: &Kit, key: &str, label: &str, open: bool) -> El {
    row()
        .key(key.to_owned())
        .h(32.0)
        .px(6.0)
        .gap(6.0)
        .center_y()
        .radius(6.0)
        .hover_fill(k.c.hover)
        .press_fill(k.c.pressed)
        .role("button")
        .expanded(open)
        .focusable(true)
        .child(glyph(
            if open { &icons::CHEVRON_DOWN } else { &icons::CHEVRON_RIGHT_SMALL },
            16.0,
            k.c.icon_muted,
        ))
        .child(text(label.to_owned()).font(k.ty.ui_medium).color(k.c.text_muted))
}

/// One quiet line under a group, for guidance that applies to the whole group.
pub fn hint(k: &Kit, s: impl Into<String>) -> El {
    text(s.into())
        .font(k.ty.text_small)
        .color(k.c.text_muted)
        .wrap()
        .pl(2.0)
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
        .gradient(Color::srgb(OK), Color::srgb(BAD))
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
        .fill(Color::srgb(BAD))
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

/// A steady status light.
pub fn dot(color: Color, size: f32) -> El {
    el().size(size, size).radius(size / 2.0).fill(color)
}

pub fn badge(k: &Kit, label: &str, color: Color) -> El {
    row()
        .px(7.0)
        .h(20.0)
        .center_y()
        .radius(10.0)
        .fill(color.alpha(0.14))
        .child(
            text(label.to_owned())
                .font(k.ty.text_xsmall_medium)
                .color(color),
        )
}

pub fn dim_text(k: &Kit, s: impl Into<String>) -> El {
    text(s.into())
        .font(k.ty.text_small)
        .color(k.c.text_muted)
        .wrap()
}
