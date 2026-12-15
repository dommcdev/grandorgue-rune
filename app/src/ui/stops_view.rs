//! The organ's stops, couplers and tremulants, by division: a plain, readable way to register
//! that doesn't depend on the organ's panels.
//!
//! Each division is a jamb under a gilded nameplate. Its stops are ivory drawknobs that stand
//! out of the jamb when drawn; reeds are lettered in red, as on a console. The knobs shrink as
//! the organ grows, and a very large organ gets compact stop tablets instead.

use rune::{col, el, row, text, Align, Color, Cx, El, ScrollSpec};
use serde_json::{json, Value};

use crate::app::State;
use crate::ui::gfx::mat;
use crate::ui::style;

/// How the stops are drawn, by the organ's size.
#[derive(Clone, Copy, Debug, PartialEq)]
enum Layout {
    /// Round drawknobs this many points across
    Knobs(f32),
    /// Compact tablets, for organs too large for knobs
    Tablets,
}

fn layout_for(stops: usize) -> Layout {
    match stops {
        0..=32 => Layout::Knobs(74.0),
        33..=64 => Layout::Knobs(58.0),
        _ => Layout::Tablets,
    }
}

/// The colours of the stop faces, for the window's appearance.
struct Faces {
    on: Color,
    off: Color,
    ink: Color,
    ink_off: Color,
    reed: Color,
    reed_off: Color,
    bushing: Color,
    plate: Color,
    plate_ink: Color,
}

fn faces(dark: bool) -> Faces {
    if dark {
        Faces {
            on: Color::srgb(0xF4ECDD),
            off: Color::srgb(0x91877A),
            ink: Color::srgb(0x1E150C),
            ink_off: Color::srgb(0x2A2219),
            reed: Color::srgb(0xA3221B),
            reed_off: Color::srgb(0x7E2A20),
            bushing: Color::srgb(0x0A0806),
            plate: Color::srgb(0xEDE4D1),
            plate_ink: Color::srgb(0x2A1C10),
        }
    } else {
        Faces {
            on: Color::srgb(0xFFFDF8),
            off: Color::srgb(0xD8D0C2),
            ink: Color::srgb(0x1E150C),
            ink_off: Color::srgb(0x6B6257),
            reed: Color::srgb(0xA3221B),
            reed_off: Color::srgb(0xB07A70),
            bushing: Color::srgb(0xC9BFAE),
            plate: Color::srgb(0xFBF6EC),
            plate_ink: Color::srgb(0x2A1C10),
        }
    }
}

/// Reed stops are lettered in red, as on most consoles. GrandOrgue doesn't say which stops are
/// reeds, so this goes by the usual names.
fn is_reed(name: &str) -> bool {
    const REEDS: &[&str] = &[
        "trompet",
        "trumpet",
        "tromba",
        "posaun",
        "trombon",
        "bombard",
        "clairon",
        "hautbois",
        "oboe",
        "krumm",
        "cromorne",
        "fagott",
        "basson",
        "bassoon",
        "regal",
        "vox humana",
        "voix humaine",
        "schalmei",
        "chalumeau",
        "cornopean",
        "tuba",
        "ophicl",
        "dulzian",
        "rankett",
        "clarinet",
        "cor anglais",
        "zink",
        "musette",
        "cornet d'",
    ];
    let name = name.to_lowercase();
    REEDS.iter().any(|r| name.contains(r))
}

/// Whether a word is a stop's pitch or rank count: "8'", "2⅔'", "2/3'", "III", "IV-VI".
fn is_pitch(word: &str) -> bool {
    let feet = word.ends_with('\'') || word.ends_with('′');
    let roman = !word.is_empty() && word.chars().all(|c| matches!(c, 'I' | 'V' | 'X' | '-'));
    (feet && word.starts_with(|c: char| c.is_ascii_digit())) || roman
}

/// A stop's name and its pitch, as engraved on two lines: "Principal 8'" is "Principal", "8'".
fn split_name(name: &str) -> (String, String) {
    let words: Vec<&str> = name.split_whitespace().collect();
    let mut cut = words.len();
    while cut > 1 && is_pitch(words[cut - 1]) {
        cut -= 1;
    }
    // "2 2/3'" keeps its whole number
    if cut > 1 && cut < words.len() && words[cut - 1].chars().all(|c| c.is_ascii_digit()) {
        cut -= 1;
    }
    (words[..cut].join(" "), words[cut..].join(" "))
}

struct Stop {
    id: u64,
    on: bool,
    name: String,
    pitch: String,
    reed: bool,
}

fn stop_of(e: &Value) -> Stop {
    let full = e["name"].as_str().unwrap_or("");
    let kind = e["kind"].as_str().unwrap_or("stop");
    // couplers ("16' II/I") read as one name
    let (name, pitch) = if kind == "coupler" {
        (full.to_owned(), String::new())
    } else {
        split_name(full)
    };
    Stop {
        id: e["id"].as_u64().unwrap_or(0),
        on: e["on"].as_bool().unwrap_or(false),
        // some organs draw their stops through switches, so go by the name for both
        reed: matches!(kind, "stop" | "switch") && is_reed(full),
        name,
        pitch,
    }
}

fn ink(f: &Faces, st: &Stop) -> Color {
    match (st.reed, st.on) {
        (true, true) => f.reed,
        (true, false) => f.reed_off,
        (false, true) => f.ink,
        (false, false) => f.ink_off,
    }
}

/// Makes a stop's face a switch that draws or retires it.
fn switch(face: El, st: &Stop) -> El {
    let (id, on) = (st.id, st.on);
    face.key(format!("stop-{id}"))
        .role("switch")
        .label(format!("{} {}", st.name, st.pitch).trim().to_owned())
        .checked(on)
        .focusable(true)
        .on_press(move |s: &mut State| {
            s.post(json!({"cmd": "setStop", "id": id, "on": !on}));
            // the engine answers in order, so this reads the stop as just set
            s.refresh_stops();
        })
}

/// A drawknob: an ivory face in a dark bushing, lettered with the name over the pitch.
fn drawknob(f: &Faces, st: &Stop, size: f32) -> El {
    let ink = ink(f, st);
    let mut face = col()
        .size(size, size)
        .radius(size / 2.0)
        .center()
        .justify_center()
        .fill(if st.on { f.on } else { f.off })
        .mark(style::lit(if st.on { mat::KNOB_ON } else { mat::KNOB_OFF }))
        .child(
            text(st.name.clone())
                .font(style::serif((size * 0.155).max(9.5), 600.0))
                .color(ink)
                .align(Align::Center)
                .w(size - 8.0)
                .wrap(),
        );
    if !st.pitch.is_empty() {
        face = face.child(
            text(st.pitch.clone())
                .font(style::serif((size * 0.17).max(10.0), 400.0))
                .color(ink),
        );
    }
    let ring = size + (size * 0.16).round();
    el().size(ring, ring)
        .radius(ring / 2.0)
        .center()
        .justify_center()
        .fill(f.bushing)
        .mark(style::lit(mat::FLAT))
        .child(switch(face, st))
}

/// A stop tablet, for large organs: the name with the pitch at its end.
fn tablet(f: &Faces, st: &Stop) -> El {
    let ink = ink(f, st);
    let face = row()
        .w(172.0)
        .h(38.0)
        .px(12.0)
        .gap(8.0)
        .radius(5.0)
        .center_y()
        .fill(if st.on { f.on } else { f.off })
        .mark(style::lit(if st.on { mat::TAB_ON } else { mat::TAB_OFF }))
        .child(
            text(st.name.clone())
                .font(style::serif(14.5, if st.on { 600.0 } else { 500.0 }))
                .color(ink)
                .truncate()
                .grow(1.0)
                .shrink()
                .min_w(0.0),
        )
        .child(
            text(st.pitch.clone())
                .font(style::serif(14.0, 400.0))
                .color(ink.alpha(0.75)),
        );
    switch(face, st)
}

/// A division's gilded nameplate.
fn nameplate(f: &Faces, name: &str) -> El {
    row()
        .px(16.0)
        .h(28.0)
        .center_y()
        .radius(3.0)
        .fill(f.plate)
        .mark(style::gilded(mat::PLAQUE))
        .child(
            text(name.to_uppercase())
                .font(style::engraved(12.5))
                .color(f.plate_ink)
                .truncate(),
        )
}

/// One division: its nameplate over its stops, in a jamb of knobs or a column of tablets.
fn jamb(f: &Faces, name: &str, stops: &[Stop], layout: Layout) -> El {
    let body = match layout {
        Layout::Knobs(size) => {
            let per_row = if stops.len() > 10 { 3 } else { 2 };
            let gap = (size * 0.18).round();
            let mut grid = col().gap(gap);
            for chunk in stops.chunks(per_row) {
                let mut r = row().gap(gap);
                for st in chunk {
                    r = r.child(drawknob(f, st, size));
                }
                grid = grid.child(r);
            }
            grid
        }
        Layout::Tablets => {
            let mut list = col().gap(6.0);
            for st in stops {
                list = list.child(tablet(f, st));
            }
            list
        }
    };
    col()
        .gap(16.0)
        .items_center()
        .child(nameplate(f, name))
        .child(body)
}

pub fn view(s: &State, cx: &mut Cx<State>) -> El {
    let dark = cx.system_dark();
    let k = style::kit(dark);
    let f = faces(dark);
    let divisions = s
        .stops
        .as_ref()
        .and_then(|v| v.get("divisions"))
        .and_then(Value::as_array)
        .cloned()
        .unwrap_or_default();
    let jambs: Vec<(String, Vec<Stop>)> = divisions
        .iter()
        .map(|d| {
            let stops = d["elements"]
                .as_array()
                .into_iter()
                .flatten()
                .map(stop_of)
                .collect();
            (d["name"].as_str().unwrap_or("").to_owned(), stops)
        })
        .filter(|(_, stops): &(String, Vec<Stop>)| !stops.is_empty())
        .collect();
    let layout = layout_for(jambs.iter().map(|(_, st)| st.len()).sum());
    let gap = if layout == Layout::Tablets {
        24.0
    } else {
        44.0
    };
    let mut columns = row()
        .w_full()
        .gaps(32.0, gap)
        .items_start()
        .justify_center()
        .flex_wrap();
    for (di, (name, stops)) in jambs.iter().enumerate() {
        columns = columns.child(jamb(&f, name, stops, layout).key(format!("division-{di}")));
    }
    let body = if jambs.is_empty() {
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
            .gap(24.0)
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

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn names_split_from_their_pitch() {
        let split = |n: &str| split_name(n);
        assert_eq!(split("Principal 8'"), ("Principal".into(), "8'".into()));
        assert_eq!(split("Quinte 2 2/3'"), ("Quinte".into(), "2 2/3'".into()));
        assert_eq!(split("Plein jeu III"), ("Plein jeu".into(), "III".into()));
        assert_eq!(split("Mixtur IV-VI"), ("Mixtur".into(), "IV-VI".into()));
        assert_eq!(split("Tremulant"), ("Tremulant".into(), String::new()));
        assert_eq!(split("Flute Harm. 8'"), ("Flute Harm.".into(), "8'".into()));
    }

    #[test]
    fn reeds_are_known_by_name() {
        assert!(is_reed("Trompette 8'"));
        assert!(is_reed("Krummhorn 8'"));
        assert!(is_reed("Bombarde 16'"));
        assert!(!is_reed("Bourdon 16'"));
        assert!(!is_reed("Cornett III"));
    }

    #[test]
    fn knobs_shrink_then_become_tablets() {
        assert_eq!(layout_for(20), Layout::Knobs(74.0));
        assert_eq!(layout_for(50), Layout::Knobs(58.0));
        assert_eq!(layout_for(90), Layout::Tablets);
    }
}
