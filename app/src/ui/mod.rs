//! The main window: the toolbar over the tab workspace, with the loading card, dialogs and
//! notices over them.

pub mod dialogs;
pub mod gfx;
pub mod library;
pub mod log_view;
pub mod midi_objects;
pub mod panel_view;
pub mod stops_view;
pub mod style;
pub mod toolbar;
pub mod workspace_view;

use std::path::PathBuf;

use rune::{col, el, row, Cx, El, Key, KeyEvent, Modifier, Tx};
use serde_json::json;

use crate::app::{LoadTarget, State, Then};
use crate::workspace::Tab;

/// The organ files the window takes when dropped on it.
const ORGAN_EXTENSIONS: &[&str] = &["organ", "orgue", "organ_hauptwerk_xml", "xml"];

pub fn is_organ_file(path: &std::path::Path) -> bool {
    path.extension()
        .and_then(|e| e.to_str())
        .is_some_and(|e| ORGAN_EXTENSIONS.contains(&e.to_ascii_lowercase().as_str()))
}

pub fn view(s: &State, cx: &mut Cx<State>) -> El {
    let k = style::kit(cx.system_dark());
    let mut layer = Vec::new();

    if let Some(error) = &s.engine_error {
        return col()
            .w_full()
            .h_full()
            .center()
            .gap(10.0)
            .fill(k.c.bg_base)
            .child(style::page_title(k, "GrandOrgue could not start"))
            .child(style::dim_text(k, error.clone()));
    }

    let toolbar = toolbar::view(s, cx, &mut layer);
    let workspace = workspace_view::view(s, cx, &mut layer);
    let middle = row().key("middle").w_full().grow(1.0).min_h(0.0).child(
        el().key("workspace")
            .grow(1.0)
            .h_full()
            .min_w(0.0)
            .child(workspace)
            .children(dialogs::progress(s, cx)),
    );
    let body = col()
        .key("window")
        .w_full()
        .h_full()
        .fill(k.c.bg_base)
        .on_drop_files(|s: &mut State, paths: &[PathBuf], tx: &mut Tx| {
            if let Some(path) = paths.iter().find(|p| is_organ_file(p)) {
                let path = path.to_string_lossy().into_owned();
                if path.to_ascii_lowercase().ends_with(".orgue") {
                    let answer = s.act(json!({"cmd": "installPackage", "path": path}));
                    if answer.get("ok").is_some() {
                        s.notify("info", "The organ package is installed.");
                        s.refresh_organs();
                    }
                } else {
                    s.request(Then::Load(LoadTarget::Path(path)), tx);
                }
            } else if !paths.is_empty() {
                s.notify(
                    "warning",
                    "That isn't an organ (.organ, .orgue or Hauptwerk .Organ_Hauptwerk_xml).",
                );
            }
        })
        .child(toolbar)
        .child(middle)
        .children(dialogs::notices(s, cx));
    dialogs::view(s, cx, &mut layer);
    crate::midi_dialog::view(s, cx, &mut layer);
    crate::setup::view(s, cx, &mut layer);
    rune_kit::root(body, layer)
}

/// The Windows virtual key code GrandOrgue's shortcuts use for a key, if it has one.
fn virtual_key(event: &KeyEvent) -> Option<i32> {
    Some(match &event.key {
        Key::Text(t) => {
            let mut chars = t.chars();
            let c = chars.next()?;
            if chars.next().is_some() {
                return None;
            }
            match c.to_ascii_uppercase() {
                c @ ('A'..='Z' | '0'..='9') => c as i32,
                ' ' => 32,
                ';' | ':' => 186,
                '=' | '+' => 187,
                ',' | '<' => 188,
                '-' | '_' => 189,
                '.' | '>' => 190,
                '/' | '?' => 191,
                '`' | '~' => 192,
                '[' | '{' => 219,
                '\\' | '|' => 220,
                ']' | '}' => 221,
                '\'' | '"' => 222,
                _ => return None,
            }
        }
        Key::Backspace => 8,
        Key::Tab => 9,
        Key::Enter => 13,
        Key::Pause => 20,
        Key::PageUp => 33,
        Key::PageDown => 34,
        Key::End => 35,
        Key::Home => 36,
        Key::Left => 37,
        Key::Up => 38,
        Key::Right => 39,
        Key::Down => 40,
        Key::Insert => 45,
        Key::Delete => 46,
        Key::Function(n) if (1..=24).contains(n) => 111 + *n as i32,
        _ => return None,
    })
}

/// Whether keys go to the organ: an organ is loaded, no field has the keyboard, and the
/// focused tab is a panel.
fn keys_to_organ(s: &State, tx: &Tx) -> bool {
    let panel_shown =
        s.ws.groups
            .get(&s.ws.focused)
            .and_then(|g| g.active_tab())
            .is_some_and(|t| matches!(t, Tab::Panel(_)));
    s.es.organ.is_some()
        && s.dialog.is_none()
        && s.midi_dialog.is_none()
        && tx.focused().is_none_or(|f| f.starts_with("panel"))
        && panel_shown
}

pub fn on_key(s: &mut State, event: &KeyEvent, tx: &mut Tx) -> bool {
    // Shift drives the combination setter, as it always has in GrandOrgue
    if let Key::Modifier {
        modifier: Modifier::ShiftLeft | Modifier::ShiftRight,
        pressed,
    } = event.key
    {
        if s.es.organ.is_some() {
            s.post(json!({"cmd": "panelKey", "key": if pressed { 260 } else { 259 }}));
        }
        return false;
    }
    let m = event.mods;
    if m.cmd || m.ctrl {
        let handled = match &event.key {
            _ if event.is_command('o') => {
                toolbar::open_organ_file(s, tx);
                true
            }
            _ if event.is_command('s') => {
                s.act(json!({"cmd": "saveOrgan"}));
                s.refresh_state();
                true
            }
            _ if event.is_command('l') => {
                s.open_tab(Tab::Library, tx);
                true
            }
            _ if event.is_command(',') => {
                crate::settings::open(s, "general", tx);
                true
            }
            _ if event.is_command('w') => {
                // a popped-out tab's window closes; in the main window, the focused pane
                match tx.window_key().and_then(Tab::from_key) {
                    Some(tab) => {
                        s.ws.windows.retain(|t| *t != tab);
                        tx.close_window();
                    }
                    None => s.ws.close_group(s.ws.focused),
                }
                s.sync_open_panels();
                true
            }
            _ if event.is_command('q') => {
                s.request(Then::Quit, tx);
                true
            }
            _ => false,
        };
        if handled {
            return true;
        }
    }
    if event.key == Key::Escape {
        if s.menu_open.is_some() {
            s.menu_open = None;
            return true;
        }
        if s.dialog.is_some() || s.midi_dialog.is_some() {
            return false;
        }
        if s.es.organ.is_some() {
            s.post(json!({"cmd": "panic"}));
            s.notify("info", "Panic: all notes off.");
            return true;
        }
        return false;
    }
    if !m.cmd && !m.ctrl && !m.alt && keys_to_organ(s, tx) {
        if let Some(vk) = virtual_key(event) {
            s.post(json!({"cmd": "panelKey", "key": vk}));
            return true;
        }
    }
    false
}
