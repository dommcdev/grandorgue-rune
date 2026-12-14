//! Controls for one setting each, and the rows that hold them.

use rune::{row, text, El, Tx};
use rune_kit::{
    Button, ButtonVariant, ControlSize, IconButton, IconButtonVariant, Kit, Select, SelectOption,
    Switch,
};
use serde_json::{json, Value};

use super::{set, Row};
use crate::app::State;
use crate::icons;
use crate::ui::style;

/// A row; `words` are other words a search should find it by.
pub fn row_of(k: &Kit, label: &str, control: El, words: &str) -> Row {
    Row {
        words: format!("{label} {words}"),
        el: style::row_of(k, label, control),
    }
}

/// A row with a help mark beside its label.
pub fn row_help(k: &Kit, label: &str, help: &str, control: El, words: &str) -> Row {
    Row {
        words: format!("{label} {help} {words}"),
        el: style::row_help(k, label, help, control),
    }
}

/// A row with a second, muted line under its label.
pub fn row_sub(k: &Kit, label: &str, sub: &str, control: El, words: &str) -> Row {
    Row {
        words: format!("{label} {sub} {words}"),
        el: style::row_sub(k, label, sub, control),
    }
}

pub fn opts(list: &[(i64, &str)]) -> Vec<(Value, String)> {
    list.iter()
        .map(|(v, l)| (json!(v), l.to_string()))
        .collect()
}

pub fn toggle(s: &State, k: &Kit, key: &'static str, label: &str) -> El {
    let on = s.settings.get(key).as_bool().unwrap_or(false);
    Switch::new(on)
        .label(label.to_owned())
        .hide_label()
        .on_toggle(move |s: &mut State| set(s, key, json!(!on)))
        .build(k)
}

pub fn choice(
    s: &State,
    k: &Kit,
    layer: &mut Vec<El>,
    key: &'static str,
    options: &[(Value, String)],
    width: f32,
) -> El {
    let current = s.settings.get(key).clone();
    let opts: Vec<SelectOption> = options
        .iter()
        .map(|(v, l)| SelectOption::new(v.to_string(), l.clone()))
        .collect();
    let values: Vec<Value> = options.iter().map(|(v, _)| v.clone()).collect();
    let picker = format!("setting-{key}");
    let state = s.settings.pickers.get(&picker).cloned().unwrap_or_default();
    Select::options(picker.clone(), &opts)
        .current(Some(&current.to_string()))
        .open_state(&state, move |s: &mut State| {
            s.settings.pickers.entry(picker.clone()).or_default()
        })
        .width(width)
        .max_height(360.0)
        .on_choose(move |s: &mut State, id: &str, _tx: &mut Tx| {
            if let Some(v) = values.iter().find(|v| v.to_string() == id) {
                set(s, key, v.clone());
            }
        })
        .build(k, layer)
}

/// `− value +`, for a whole number.
pub fn stepper(
    k: &Kit,
    value: i64,
    shown: String,
    min: i64,
    max: i64,
    step: i64,
    apply: impl Fn(&mut State, i64) + Clone + 'static,
) -> El {
    let button = |glyph: &'static rune::Icon, to: i64, help: &str| {
        let apply = apply.clone();
        IconButton::new(glyph)
            .control_size(ControlSize::Small)
            .variant(IconButtonVariant::GhostMuted)
            .help(help.to_owned())
            .disabled(to == value)
            .on_press(move |s: &mut State| apply(s, to))
            .build(k)
    };
    row()
        .gap(2.0)
        .center_y()
        .child(button(&icons::MINUS, (value - step).max(min), "Less"))
        .child(
            text(shown)
                .font(k.ty.ui_medium)
                .color(k.c.text_base)
                .min_w(72.0)
                .align(rune::Align::Center),
        )
        .child(button(&icons::PLUS, (value + step).min(max), "More"))
}

/// A stepper for a numeric setting.
pub fn number(
    s: &State,
    k: &Kit,
    key: &'static str,
    min: i64,
    max: i64,
    step: i64,
    unit: &str,
) -> El {
    let v = s.settings.get(key).as_f64().unwrap_or(0.0).round() as i64;
    let shown = if unit.is_empty() {
        v.to_string()
    } else {
        format!("{v} {unit}")
    };
    stepper(k, v, shown, min, max, step, move |s, to| {
        set(s, key, json!(to))
    })
}

/// A file or folder, chosen with the system's dialog.
pub fn path(
    s: &State,
    k: &Kit,
    key: &'static str,
    title: &str,
    folder: bool,
    filters: &'static [&'static str],
) -> El {
    let current = s.settings.get(key).as_str().unwrap_or("").to_owned();
    let home = std::env::var("HOME").unwrap_or_default();
    let shown = if current.is_empty() {
        "None".to_owned()
    } else if !home.is_empty() && current.starts_with(&home) {
        format!("~{}", &current[home.len()..])
    } else {
        current.clone()
    };
    let title = title.to_owned();
    let choose = Button::new(if folder { "Change…" } else { "Choose…" })
        .variant(ButtonVariant::Ghost)
        .on_press(move |_: &mut State, tx: &mut Tx| {
            let start = std::path::PathBuf::from(&current);
            let dir = if folder && start.is_dir() {
                Some(start.clone())
            } else {
                start.parent().map(|p| p.to_path_buf())
            };
            let mut options = rune::FileDialogOptions {
                title: title.clone(),
                directory: dir,
                ..Default::default()
            };
            if !filters.is_empty() {
                options = options.filter("Files", filters);
            }
            let answer = move |s: &mut State, result: rune::FileDialogResult, _tx: &mut Tx| {
                if let Ok(Some(p)) = result {
                    set(s, key, json!(p.to_string_lossy()));
                }
            };
            if folder {
                tx.open_folder(options, answer)
            } else {
                tx.open_file(options, answer)
            }
        })
        .build(k);
    row()
        .gap(8.0)
        .center_y()
        .shrink()
        .min_w(0.0)
        .child(
            text(shown.clone())
                .font(k.ty.text_small)
                .color(k.c.text_muted)
                .truncate_middle()
                .max_w(280.0)
                .help(shown),
        )
        .child(choose)
}
