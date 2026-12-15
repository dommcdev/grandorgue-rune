//! An organ panel: the console's drawstops, pistons, keyboards and swell shoes as the organ's
//! own images, scaled to fit, and played with the mouse.
//!
//! The engine draws each panel as a list of operations per control (see the bridge's
//! GOBridgePanels.cpp): images, tiled or scaled into a rectangle, and text centred in one.
//! Controls rebuild one at a time, as they change.

use std::collections::HashMap;
use std::sync::{Mutex, OnceLock};

use rune::{
    col, el, memo, row, text, Color, Cx, Drag, El, Family, Phase, PixelsWrap, TextStyle, Tx,
    WheelEvent,
};
use serde_json::json;

use crate::app::State;
use crate::model::{Op, PanelData};
use crate::ui::{gfx, style};

/// One panel point is this many points of line height per font point, as the wx panels drew
/// text whatever the screen's resolution (62 pixels of line height for 39 points).
const LINE_PER_POINT: f32 = 62.0 / 39.0;

/// The organ's font, with serif faces to fall back to (organ consoles name Times New Roman, which
/// Linux rarely has).
fn family(name: &str) -> Family {
    static FAMILIES: OnceLock<Mutex<HashMap<String, &'static str>>> = OnceLock::new();
    let map = FAMILIES.get_or_init(|| Mutex::new(HashMap::new()));
    let mut map = map.lock().unwrap();
    let list = map.entry(name.to_owned()).or_insert_with(|| {
        let fallbacks = "Liberation Serif, Tinos, Times, DejaVu Serif, Noto Serif";
        let list = if name.is_empty() {
            fallbacks.to_owned()
        } else {
            format!("\"{name}\", {fallbacks}")
        };
        Box::leak(list.into_boxed_str())
    });
    Family::Named(list)
}

fn colour(hex: &str) -> Color {
    let v = u32::from_str_radix(hex.trim_start_matches('#'), 16).unwrap_or(0);
    Color::srgb(v)
}

/// The scale that fits the panel into the space, as large as it goes.
pub fn fit_scale(space: [f32; 2], panel: &PanelData) -> f32 {
    if panel.width <= 0.0 || panel.height <= 0.0 || space[0] <= 0.0 || space[1] <= 0.0 {
        return 1.0;
    }
    (space[0] / panel.width)
        .min(space[1] / panel.height)
        .clamp(0.1, 4.0)
}

fn op_el(s: &State, op: &Op, scale: f32) -> Option<El> {
    let [x, y, w, h] = op.r;
    let at = |e: El| e.absolute(x * scale, y * scale).size(w * scale, h * scale);
    if let Some(id) = op.i {
        let pixels = s.images.get(&id)?;
        let (iw, ih) = pixels_size(pixels);
        let e = match op.t {
            // a whole image in its own size: plain
            Some([0.0, 0.0]) if (iw - w).abs() < 0.5 && (ih - h).abs() < 0.5 => el().pixels(pixels),
            Some([tx, ty]) => el().pixels_wrap(
                pixels,
                [-tx * scale, -ty * scale, iw * scale, ih * scale],
                PixelsWrap::Repeat,
            ),
            None => el().pixels(pixels),
        };
        return Some(at(e));
    }
    let content = op.x.as_deref()?;
    let points = op.p.unwrap_or(7.0);
    let line = points * LINE_PER_POINT * scale;
    let style = TextStyle {
        line_height: line,
        ..TextStyle::new(line / 1.18, 400.0).family(family(op.f.as_deref().unwrap_or("")))
    };
    let wrap = op.w.unwrap_or(w) * scale;
    let label = text(content.to_owned())
        .font(style)
        .color(colour(op.c.as_deref().unwrap_or("#000000")))
        .align(rune::Align::Center)
        .wrap()
        .max_w(wrap.max(line));
    // centred in the rectangle, or along its top for an enclosure's name
    let holder = if op.top.unwrap_or(false) {
        row().justify_center().child(label)
    } else {
        col()
            .justify_center()
            .items_center()
            .child(row().justify_center().child(label))
    };
    Some(at(holder))
}

fn pixels_size(p: &rune::Pixels) -> (f32, f32) {
    let (w, h) = p.size();
    (w as f32, h as f32)
}

/// The panel numbered `index`, fitted into the element keyed `area`.
pub fn panel_view(s: &State, index: usize, area: &str, cx: &mut Cx<State>) -> El {
    let k = style::kit(cx.system_dark());
    let Some(panel) = s.panels.get(&index) else {
        return col()
            .key(area.to_owned())
            .w_full()
            .h_full()
            .center()
            .fill(Color::srgb(0x111111))
            .mark(style::lit(gfx::mat::UNLIT))
            .child(style::dim_text(k, "Drawing the panel…"));
    };
    let space = cx.layout_size(area).unwrap_or([panel.width, panel.height]);
    let scale = fit_scale(space, panel);
    let (w, h) = (panel.width * scale, panel.height * scale);
    let scale_bits = scale.to_bits();
    let images = s.images_version;

    let mut canvas = el()
        .key(format!("{area}-canvas"))
        .size(w, h)
        .clip_rounded(0.0);
    for (ci, ops) in panel.controls.iter().enumerate() {
        let version = panel.versions.get(ci).copied().unwrap_or(0);
        canvas = canvas.child(memo(
            format!("{area}-c{ci}"),
            (version, scale_bits, images),
            || {
                let mut layer = el().absolute(0.0, 0.0).size(w, h);
                for op in ops {
                    if let Some(e) = op_el(s, op, scale) {
                        layer = layer.child(e);
                    }
                }
                layer
            },
        ));
    }

    // The mouse plays the panel as it did in GrandOrgue: pressing (or dragging onto) a
    // control works it, a right click opens its MIDI settings, the wheel moves a shoe.
    let canvas = canvas
        .on_drag(move |s: &mut State, d: &mut Drag, _tx: &mut Tx| {
            let (x, y) = ((d.x / scale) as i32, (d.y / scale) as i32);
            let action = match d.phase {
                Phase::Down => "down",
                Phase::Move => "drag",
                Phase::Up => "up",
            };
            s.post(json!({"cmd": "panelMouse", "panel": index, "x": x, "y": y, "action": action}));
        })
        .on_secondary_press_local(move |s: &mut State, p: rune::PointerEvent, tx: &mut Tx| {
            let (x, y) = ((p.x / scale) as i32, (p.y / scale) as i32);
            let answer = s.call(json!({"cmd": "panelMouse", "panel": index, "x": x, "y": y, "action": "down", "right": true}));
            if let Some(id) = answer.get("midiObject").and_then(|v| v.as_i64()) {
                s.open_midi_dialog(id, tx);
            }
        })
        .on_wheel(move |s: &mut State, wheel: WheelEvent, _tx: &mut Tx| {
            if wheel.dy.abs() < 0.5 {
                return false;
            }
            let (x, y) = ((wheel.x / scale) as i32, (wheel.y / scale) as i32);
            let amount = if wheel.dy < 0.0 { 1 } else { -1 };
            s.post(json!({"cmd": "panelWheel", "panel": index, "x": x, "y": y, "amount": amount}));
            true
        });

    col()
        .key(area.to_owned())
        .w_full()
        .h_full()
        .min_w(0.0)
        .min_h(0.0)
        .center()
        .fill(Color::srgb(0x0E0E0E))
        // the organ's own pictures keep their colours: the window's lamp doesn't light them
        .mark(style::lit(gfx::mat::UNLIT))
        .child(canvas)
}
