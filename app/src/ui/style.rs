//! Shared look: the component kit and the small building blocks every view uses.
//!
//! The "ebony" look: a warm near-black case, ivory for what is on or chosen, brass for accents,
//! lit by a desk lamp over the window (see [`gfx`](super::gfx)). The organ's console is what
//! people look at; the interface around it stays quiet. Type hierarchy: a page title (serif,
//! 26), group titles (serif, 15/600), row labels (14/400) and, rarely, a secondary line (13/400,
//! muted). Groups are set apart by space and a raised panel, not by rules and capitals.

use std::sync::OnceLock;

use rune::{col, el, icon, row, text, Color, El, Family, Icon, Live, TextStyle, Tx};
use rune_kit::{Kit, PaletteFocus, PaletteSeed};

use crate::icons;
use crate::ui::gfx::{mat, mk, node};

/// The kit for the window's appearance: warm ebony in the dark, parchment in the light, with
/// ivory for what is chosen and a brass accent.
pub fn kit(dark: bool) -> &'static Kit {
    static DARK: OnceLock<Kit> = OnceLock::new();
    static LIGHT: OnceLock<Kit> = OnceLock::new();
    let build = |dark: bool| {
        let seed = if dark {
            PaletteSeed {
                bg: Color::srgb(0x17120E),
                fg: Color::srgb(0xECE3D3),
                accent: Color::srgb(0xD4A64C),
            }
        } else {
            PaletteSeed {
                bg: Color::srgb(0xF4EFE6),
                fg: Color::srgb(0x2B241B),
                accent: Color::srgb(0x9A6B1F),
            }
        };
        let mut k = Kit::from_palette_focus(seed, PaletteFocus::Accent);
        k.dark = dark;
        k
    };
    if dark {
        DARK.get_or_init(|| build(true))
    } else {
        LIGHT.get_or_init(|| build(false))
    }
}

/// The serif the organ's own words are set in: titles, division and stop names.
pub const SERIF: Family = Family::Named("Libertinus Serif");
const DISPLAY: Family = Family::Named("Libertinus Serif Display");

/// Registers the bundled serif (Libertinus, SIL Open Font License; see `assets/fonts`), so the
/// look doesn't depend on the fonts installed.
pub fn add_fonts(tx: &mut Tx) {
    for bytes in [
        &include_bytes!("../../assets/fonts/LibertinusSerif-Regular.otf")[..],
        &include_bytes!("../../assets/fonts/LibertinusSerif-Semibold.otf")[..],
        &include_bytes!("../../assets/fonts/LibertinusSerifDisplay-Regular.otf")[..],
    ] {
        tx.add_font(bytes);
    }
}

pub fn serif(size: f32, weight: f32) -> TextStyle {
    TextStyle {
        line_height: (size * 1.25).round(),
        ..TextStyle::new(size, weight).family(SERIF)
    }
}

/// Tracked serif capitals, as engraved on a nameplate.
pub fn engraved(size: f32) -> TextStyle {
    TextStyle {
        tracking: size * 0.19,
        ..serif(size, 600.0)
    }
}

/// A mark for [`El::mark`]: how the element stands on the lit window (see [`gfx`](super::gfx)).
pub fn lit(material: u8) -> u32 {
    mk(material, node::NONE)
}

/// A mark for an element with a thin rim of brushed gold.
pub fn gilded(material: u8) -> u32 {
    mk(material, node::GOLD)
}

pub const OK: u32 = 0x3FB950;
pub const BAD: u32 = 0xE5534B;

pub fn glyph(i: &'static Icon, size: f32, color: Color) -> El {
    icon(i, size).color(color)
}

pub fn page_title(k: &Kit, title: &str) -> El {
    text(title.to_owned())
        .font(TextStyle {
            line_height: 32.0,
            ..TextStyle::new(28.0, 400.0).family(DISPLAY)
        })
        .color(k.c.text_base)
}

/// A titled group of rows on a shared background (common region): one setting per row.
pub fn group(k: &Kit, title: &str, rows: Vec<El>) -> El {
    let mut c = col().w_full().gap(8.0);
    if !title.is_empty() {
        c = c.child(
            text(title.to_owned())
                .font(serif(15.5, 600.0))
                .color(k.c.text_base)
                .pl(2.0),
        );
    }
    c.child(rows_box(k, rows))
}

/// Rows on one rounded background, with hairlines between them.
pub fn rows_box(k: &Kit, rows: Vec<El>) -> El {
    let mut body = col()
        .w_full()
        .radius(10.0)
        .fill(k.c.surface_raised_base)
        .mark(lit(mat::PANEL));
    let n = rows.len();
    for (i, r) in rows.into_iter().enumerate() {
        body = body.child(r);
        if i + 1 < n {
            body = body.child(
                el().w_full().pl(16.0).child(
                    el().h(1.0)
                        .w_full()
                        .fill(k.c.border_weak)
                        .mark(lit(mat::FLAT)),
                ),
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
            if open {
                &icons::CHEVRON_DOWN
            } else {
                &icons::CHEVRON_RIGHT_SMALL
            },
            16.0,
            k.c.icon_muted,
        ))
        .child(
            text(label.to_owned())
                .font(k.ty.ui_medium)
                .color(k.c.text_muted),
        )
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
    el().size(size, size)
        .radius(size / 2.0)
        .fill(color)
        .mark(lit(mat::LED))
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
