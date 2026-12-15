//! The workspace: tab groups in resizable splits, and tabs popped out into windows.

use std::cell::RefCell;
use std::collections::HashMap;

use rune::{col, el, row, text, Cx, El, SharedWindowSpec, Tx};
use rune_kit::shell::{
    Dock, DockDropTarget, DockEdge, DockZoneConfig, TabItem, TabOrientation, TabReorder, TabStrip,
    TabTearMove, TabTearOut, TearOutSpec, resolve_drop_target,
};
use rune_kit::{IconButton, IconButtonVariant, Kit};

use crate::app::State;
use crate::icons;
use crate::ui::{library, log_view, midi_objects, panel_view, stops_view, style};
use crate::workspace::Tab;

/// A tab's title.
pub fn title(s: &State, tab: &Tab) -> String {
    match tab {
        Tab::Library => "Organs".into(),
        Tab::Settings => "Settings".into(),
        Tab::Stops => "Stops".into(),
        Tab::MidiObjects => "MIDI assignments".into(),
        Tab::Log => "Log".into(),
        Tab::Panel(i) => {
            let name =
                s.es.organ
                    .as_ref()
                    .and_then(|o| o.panels.get(*i))
                    .map(|p| p.name.clone())
                    .unwrap_or_default();
            if name.is_empty() {
                format!("Panel {}", i + 1)
            } else {
                name
            }
        }
    }
}

fn tab_icon(tab: &Tab) -> &'static rune::Icon {
    match tab {
        Tab::Library => &icons::LIBRARY,
        Tab::Settings => &icons::SETTINGS,
        Tab::Panel(_) => &icons::CONSOLE,
        Tab::Stops => &icons::STOPS,
        Tab::MidiObjects => &icons::MIDI,
        Tab::Log => &icons::LOG,
    }
}

/// What a tab shows; `area` keys the space it fills.
pub fn tab_content(s: &State, tab: &Tab, area: &str, cx: &mut Cx<State>) -> El {
    match tab {
        Tab::Panel(i) => panel_view::panel_view(s, *i, area, cx),
        Tab::Library => library::view(s, cx),
        Tab::Settings => crate::settings::view(s, cx),
        Tab::Stops => stops_view::view(s, cx),
        Tab::MidiObjects => midi_objects::view(s, cx),
        Tab::Log => log_view::view(s, cx),
    }
}

fn select(s: &mut State, id: &str, tx: &mut Tx) {
    if let Some(tab) = Tab::from_key(id) {
        s.open_tab(tab, tx);
    }
}

fn close(s: &mut State, id: &str, _tx: &mut Tx) {
    if let Some(tab) = Tab::from_key(id) {
        s.ws.close(&tab);
        s.sync_open_panels();
    }
}

/// Moves the active tab of a group into a new group beside it.
pub fn split(s: &mut State, group: u32, edge: DockEdge) {
    if let Some(tab) =
        s.ws.groups
            .get(&group)
            .and_then(|g| g.active_tab().cloned())
    {
        s.ws.split(&tab, group, edge);
    }
}

/// Opens a tab in a window of its own.
pub fn pop_out(s: &mut State, tab: Tab, tx: &mut Tx) {
    s.ws.pop_out(&tab);
    let title = title(s, &tab);
    let size = match &tab {
        Tab::Panel(i) => s
            .panels
            .get(i)
            .map(|p| {
                let scale = (1100.0 / p.width).min(800.0 / p.height).min(1.0);
                (p.width * scale, p.height * scale)
            })
            .unwrap_or((1000.0, 700.0)),
        _ => (900.0, 700.0),
    };
    let spec = SharedWindowSpec::new(
        tab.key(),
        format!("{title} — GrandOrgue"),
        size,
        window_view,
    )
    .compositor(crate::ui::gfx::Gfx::default())
    .on_close(window_closed);
    tx.open_shared_window(spec);
}

/// A popped-out tab's window.
fn window_view(s: &State, cx: &mut Cx<State>) -> El {
    let k = style::kit(cx.system_dark());
    let tab = cx.window_key().and_then(Tab::from_key);
    let body = match &tab {
        Some(tab) if s.ws.windows.contains(tab) => {
            tab_content(s, tab, &format!("win-{}", tab.key()), cx)
        }
        _ => col()
            .w_full()
            .h_full()
            .center()
            .child(style::dim_text(k, "This panel is closed.")),
    };
    let bar = tab.as_ref().map(|tab| {
        let tab_back = tab.clone();
        row()
            .h(36.0)
            .px(10.0)
            .gap(8.0)
            .center_y()
            .fill(k.c.bg_deep)
            .child(style::glyph(tab_icon(tab), 14.0, k.c.icon_muted))
            .child(
                text(title(s, tab))
                    .font(k.ty.ui_medium)
                    .color(k.c.text_base)
                    .grow(1.0),
            )
            .child(
                IconButton::new(&icons::SIDEBAR)
                    .variant(IconButtonVariant::GhostMuted)
                    .help("Move back to the main window")
                    .on_press(move |s: &mut State, tx: &mut Tx| {
                        s.ws.dock_back(&tab_back);
                        tx.close_window();
                    })
                    .build(k),
            )
    });
    col()
        .key("window-root")
        .w_full()
        .h_full()
        .fill(k.c.bg_base)
        .children(bar)
        .child(body.grow(1.0).min_h(0.0))
}

fn window_closed(s: &mut State, tx: &mut Tx) {
    if let Some(tab) = tx.window_key().and_then(Tab::from_key) {
        s.ws.windows.retain(|t| *t != tab);
        s.sync_open_panels();
    }
}

/// Where a tab dragged out of its strip drops: the group or edge under the pointer.
fn zones() -> DockZoneConfig {
    DockZoneConfig::default().outer_edge_band(16.0)
}

/// Where the tab at `index` of group `gid` would drop with the pointer at `point` (window
/// points): `None` outside the dock, `Some(None)` over it where a drop changes nothing.
fn drop_target(
    s: &State,
    gid: u32,
    index: usize,
    point: [f32; 2],
) -> Option<Option<DockDropTarget<u32>>> {
    let tab = s.ws.groups.get(&gid)?.tabs.get(index)?;
    let rect = s.ws.rect?;
    let target = resolve_drop_target(&s.ws.layout, rect, point, zones())?;
    Some((!s.ws.drop_is_noop(tab, &target)).then_some(target))
}

fn group_view(s: &State, gid: u32, cx: &mut Cx<State>, k: &'static Kit, layer: &mut Vec<El>) -> El {
    let Some(group) = s.ws.groups.get(&gid) else {
        return el();
    };
    let strip_key = format!("tabs-{gid}");
    let items: Vec<TabItem<'_, State>> = group
        .tabs
        .iter()
        .map(|tab| {
            let key: &'static str = Box::leak(tab.key().into_boxed_str());
            TabItem::new(key, title(s, tab)).icon(tab_icon(tab))
        })
        .collect();
    let active_key = group.active_tab().map(|t| t.key());
    let strip = TabStrip::new(strip_key.clone(), TabOrientation::Horizontal)
        .tabs(items)
        .active(active_key.as_deref())
        .viewport_width(cx.layout_size(&strip_key).map(|z| z[0]))
        .drag_state(&group.drag, move |s: &mut State| {
            &mut s
                .ws
                .groups
                .entry(gid)
                .or_insert_with(|| crate::workspace::Group::empty())
                .drag
        })
        .tear_out(Some(TearOutSpec {
            lone: true, // a group's only tab can move to another group too
            ..TearOutSpec::default()
        }))
        .close_icon(&icons::CLOSE)
        .on_select(select)
        .on_close(close)
        .on_reorder(move |s: &mut State, r: TabReorder, _tx: &mut Tx| {
            if let Some(g) = s.ws.groups.get_mut(&gid) {
                if r.from < g.tabs.len() && r.to < g.tabs.len() {
                    let t = g.tabs.remove(r.from);
                    g.tabs.insert(r.to, t);
                    g.active = r.to;
                }
            }
        })
        .on_tear_move(move |s: &mut State, t: TabTearMove, tx: &mut Tx| {
            let next = if t.torn {
                drop_target(s, gid, t.index, t.window_point).flatten()
            } else {
                None
            };
            if s.ws.drop == next {
                tx.live_only();
            } else {
                s.ws.drop = next;
            }
        })
        .on_tear_out(move |s: &mut State, t: TabTearOut, tx: &mut Tx| {
            s.ws.drop = None;
            let Some(tab) =
                s.ws.groups
                    .get(&gid)
                    .and_then(|g| g.tabs.get(t.index).cloned())
            else {
                return;
            };
            // over the dock: tile it there; outside it (the toolbar, another app): a window
            match t.window_point.and_then(|p| drop_target(s, gid, t.index, p)) {
                Some(Some(target)) => {
                    let ratio = zones().split_ratio_for(&target);
                    s.ws.drop_tab(&tab, &target, ratio);
                }
                Some(None) => {}
                None => pop_out(s, tab, tx),
            }
        })
        .build_layered(k, layer);

    let action = |glyph: &'static rune::Icon, help: &str, f: fn(&mut State, u32, &mut Tx)| {
        IconButton::new(glyph)
            .variant(IconButtonVariant::GhostMuted)
            .help(help.to_owned())
            .on_press(move |s: &mut State, tx: &mut Tx| f(s, gid, tx))
            .build(k)
    };
    let actions = row()
        .gap(2.0)
        .pr(6.0)
        .center_y()
        .child(action(&icons::SPLIT_RIGHT, "Split right", |s, g, _| {
            split(s, g, DockEdge::Right)
        }))
        .child(action(&icons::SPLIT_DOWN, "Split down", |s, g, _| {
            split(s, g, DockEdge::Bottom)
        }))
        .child(action(
            &icons::POP_OUT,
            "Open in a new window",
            |s, g, tx| {
                if let Some(tab) = s.ws.groups.get(&g).and_then(|g| g.active_tab().cloned()) {
                    pop_out(s, tab, tx);
                }
            },
        ));

    let focused = s.ws.focused == gid && s.ws.groups.len() > 1;
    let header = row()
        .key(format!("group-head-{gid}"))
        .h(38.0)
        .w_full()
        .center_y()
        .fill(k.c.bg_deep)
        .border_sides(
            [0.0, 0.0, 1.0, 0.0],
            if focused {
                k.c.border_focus.alpha(0.6)
            } else {
                k.c.border_weak
            },
        )
        .child(
            el().key(strip_key)
                .grow(1.0)
                .min_w(0.0)
                .h_full()
                .pl(4.0)
                .center_y()
                .child(strip),
        )
        .child(actions);
    let area = format!("area-{gid}");
    let body = match group.active_tab() {
        Some(tab) => tab_content(s, tab, &area, cx),
        None => el(),
    };
    col()
        .key(format!("group-{gid}"))
        .w_full()
        .h_full()
        .min_w(0.0)
        .min_h(0.0)
        .fill(k.c.bg_base)
        .on_any_press(move |s: &mut State, _b, _p, _tx| {
            if s.ws.focused != gid && s.ws.groups.contains_key(&gid) {
                s.ws.focused = gid;
            }
        })
        .child(header)
        .child(
            col()
                .w_full()
                .grow(1.0)
                .min_h(0.0)
                .child(body.grow(1.0).min_h(0.0)),
        )
}

/// The tab groups, docked in their splits.
pub fn view(s: &State, cx: &mut Cx<State>, layer: &mut Vec<El>) -> El {
    let k = style::kit(cx.system_dark());
    let ids: Vec<u32> = s.ws.groups.keys().copied().collect();
    let built: RefCell<HashMap<u32, El>> = RefCell::new(
        ids.iter()
            .map(|id| (*id, group_view(s, *id, cx, k, layer)))
            .collect(),
    );
    // the drop preview shows only while a tab is torn out (an Escape ends the drag unannounced)
    let hovered =
        s.ws.drop
            .as_ref()
            .filter(|_| s.ws.groups.values().any(|g| g.drag.torn_out()));
    let dock = Dock::new(&s.ws.layout, move |id: &u32| {
        built.borrow_mut().remove(id).unwrap_or_else(el)
    })
    .key("dock")
    .zones(zones())
    .hovered(hovered)
    .min_pane_size(180.0)
    .divider_width(1.0)
    .divider_color(k.c.border_weak)
    .on_ratio_change(|s: &mut State, path, ratio| {
        s.ws.layout.set_ratio(&path, ratio);
    })
    .build(k);
    el().key("dock-area")
        .w_full()
        .h_full()
        .min_w(0.0)
        .min_h(0.0)
        .on_layout(|s: &mut State, rect| s.ws.rect = Some(rect))
        .child(dock)
}
