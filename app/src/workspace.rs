//! The editor-style workspace: tab groups docked in splits, as in VS Code or Zed. Each dock leaf
//! is a group of tabs; a tab can move to a new group at any edge of another, or out to a window
//! of its own.

use std::collections::BTreeMap;

use rune_kit::shell::{DockEdge, DockLayout, TabDragState};
use serde::{Deserialize, Serialize};

/// What a tab shows.
#[derive(Clone, Debug, PartialEq, Eq, Hash, Serialize, Deserialize)]
pub enum Tab {
    /// The organ library (the start page)
    Library,
    /// The program settings, opened at a section
    Settings,
    /// One of the loaded organ's panels, by number
    Panel(usize),
    /// Every stop, coupler and tremulant as switches
    Stops,
    /// The organ's MIDI-configurable objects
    MidiObjects,
    /// Log messages
    Log,
}

impl Tab {
    /// A stable string for element keys and window keys.
    pub fn key(&self) -> String {
        match self {
            Tab::Library => "library".into(),
            Tab::Settings => "settings".into(),
            Tab::Panel(i) => format!("panel-{i}"),
            Tab::Stops => "stops".into(),
            Tab::MidiObjects => "midi-objects".into(),
            Tab::Log => "log".into(),
        }
    }

    pub fn from_key(key: &str) -> Option<Tab> {
        Some(match key {
            "library" => Tab::Library,
            "settings" => Tab::Settings,
            "stops" => Tab::Stops,
            "midi-objects" => Tab::MidiObjects,
            "log" => Tab::Log,
            _ => Tab::Panel(key.strip_prefix("panel-")?.parse().ok()?),
        })
    }
}

pub struct Group {
    pub tabs: Vec<Tab>,
    pub active: usize,
    pub drag: TabDragState,
}

impl Group {
    fn new(tab: Tab) -> Group {
        Group {
            tabs: vec![tab],
            active: 0,
            drag: TabDragState::new(),
        }
    }

    /// A group with no tabs (only a stand-in while a removed group's strip finishes a drag).
    pub fn empty() -> Group {
        Group {
            tabs: Vec::new(),
            active: 0,
            drag: TabDragState::new(),
        }
    }

    pub fn active_tab(&self) -> Option<&Tab> {
        self.tabs.get(self.active)
    }
}

pub struct Workspace {
    pub layout: DockLayout<u32>,
    pub groups: BTreeMap<u32, Group>,
    /// The group new tabs open in
    pub focused: u32,
    next_id: u32,
    /// Tabs in windows of their own
    pub windows: Vec<Tab>,
}

impl Default for Workspace {
    fn default() -> Self {
        Workspace::new(Tab::Library)
    }
}

impl Workspace {
    pub fn new(tab: Tab) -> Workspace {
        let mut groups = BTreeMap::new();
        groups.insert(1, Group::new(tab));
        Workspace {
            layout: DockLayout::single(1),
            groups,
            focused: 1,
            next_id: 2,
            windows: Vec::new(),
        }
    }

    /// Where a tab is: its group and index.
    pub fn find(&self, tab: &Tab) -> Option<(u32, usize)> {
        self.groups
            .iter()
            .find_map(|(id, g)| g.tabs.iter().position(|t| t == tab).map(|i| (*id, i)))
    }

    pub fn is_open(&self, tab: &Tab) -> bool {
        self.find(tab).is_some() || self.windows.contains(tab)
    }

    /// Every tab shown in the main window, as the groups show them.
    pub fn visible_tabs(&self) -> Vec<Tab> {
        self.groups
            .values()
            .filter_map(|g| g.active_tab().cloned())
            .collect()
    }

    pub fn all_tabs(&self) -> Vec<Tab> {
        let mut tabs: Vec<Tab> = self
            .groups
            .values()
            .flat_map(|g| g.tabs.iter().cloned())
            .collect();
        tabs.extend(self.windows.iter().cloned());
        tabs
    }

    /// Shows a tab: activates it where it is open, otherwise opens it in the focused group.
    pub fn open(&mut self, tab: Tab) {
        if let Some((id, i)) = self.find(&tab) {
            if let Some(g) = self.groups.get_mut(&id) {
                g.active = i;
            }
            self.focused = id;
        } else if !self.windows.contains(&tab) {
            if !self.groups.contains_key(&self.focused) {
                self.reset_to(tab);
                return;
            }
            let g = self.groups.get_mut(&self.focused).expect("focused group");
            let at = (g.active + 1).min(g.tabs.len());
            g.tabs.insert(at, tab);
            g.active = at;
        }
    }

    pub fn close(&mut self, tab: &Tab) {
        if let Some((id, i)) = self.find(tab) {
            self.close_at(id, i);
        }
        self.windows.retain(|t| t != tab);
    }

    pub fn close_at(&mut self, id: u32, index: usize) {
        let Some(g) = self.groups.get_mut(&id) else {
            return;
        };
        if index >= g.tabs.len() {
            return;
        }
        g.tabs.remove(index);
        if g.active >= g.tabs.len() || g.active > index {
            g.active = g.active.saturating_sub(1);
        }
        if g.tabs.is_empty() {
            self.remove_group(id);
        }
    }

    fn remove_group(&mut self, id: u32) {
        if self.groups.len() == 1 {
            // keep the last group so the workspace never empties: it shows the library
            if let Some(g) = self.groups.get_mut(&id) {
                g.tabs = vec![Tab::Library];
                g.active = 0;
            }
            return;
        }
        self.groups.remove(&id);
        self.layout.remove(&id);
        if self.focused == id {
            self.focused = *self.groups.keys().next().unwrap_or(&1);
        }
    }

    fn reset_to(&mut self, tab: Tab) {
        let windows = std::mem::take(&mut self.windows);
        *self = Workspace::new(tab);
        self.windows = windows;
    }

    /// Moves a tab into a new group docked at `edge` of the group `target`.
    pub fn split(&mut self, tab: &Tab, target: u32, edge: DockEdge) {
        let Some((from, i)) = self.find(tab) else {
            return;
        };
        if from == target && self.groups.get(&from).is_some_and(|g| g.tabs.len() == 1) {
            return; // nothing to split from
        }
        let id = self.next_id;
        self.next_id += 1;
        self.groups.insert(id, Group::new(tab.clone()));
        self.layout.dock_at_leaf(id, &target, edge, 0.5);
        self.focused = id;
        self.close_at(from, i);
    }

    /// Takes a tab out of the dock into a window of its own.
    pub fn pop_out(&mut self, tab: &Tab) {
        if let Some((id, i)) = self.find(tab) {
            self.close_at(id, i);
        }
        if !self.windows.contains(tab) {
            self.windows.push(tab.clone());
        }
    }

    /// Brings a tab from its window back into the dock.
    pub fn dock_back(&mut self, tab: &Tab) {
        self.windows.retain(|t| t != tab);
        self.open(tab.clone());
    }

    /// Closes every tab of a loaded organ (its panels and organ tools).
    pub fn close_organ_tabs(&mut self) {
        let organ = |t: &Tab| matches!(t, Tab::Panel(_) | Tab::Stops | Tab::MidiObjects);
        for tab in self.all_tabs().into_iter().filter(|t| organ(t)) {
            self.close(&tab);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn opening_an_open_tab_activates_it_instead_of_duplicating_it() {
        let mut ws = Workspace::new(Tab::Library);
        ws.open(Tab::Panel(0));
        ws.open(Tab::Settings);
        ws.open(Tab::Panel(0));
        assert_eq!(
            ws.all_tabs()
                .iter()
                .filter(|t| **t == Tab::Panel(0))
                .count(),
            1
        );
        assert_eq!(ws.visible_tabs(), vec![Tab::Panel(0)]);
    }

    #[test]
    fn splitting_moves_the_tab_into_a_new_group_beside_its_old_one() {
        let mut ws = Workspace::new(Tab::Panel(0));
        ws.open(Tab::Panel(1));
        ws.split(&Tab::Panel(1), 1, DockEdge::Right);
        assert_eq!(ws.groups.len(), 2);
        assert_eq!(ws.layout.pane_count(), 2);
        let visible = ws.visible_tabs();
        assert!(visible.contains(&Tab::Panel(0)) && visible.contains(&Tab::Panel(1)));
    }

    #[test]
    fn closing_the_last_tab_of_a_split_group_removes_the_group() {
        let mut ws = Workspace::new(Tab::Panel(0));
        ws.open(Tab::Panel(1));
        ws.split(&Tab::Panel(1), 1, DockEdge::Bottom);
        ws.close(&Tab::Panel(1));
        assert_eq!(ws.groups.len(), 1);
        assert_eq!(ws.layout.pane_count(), 1);
    }

    #[test]
    fn closing_everything_leaves_the_library() {
        let mut ws = Workspace::new(Tab::Panel(0));
        ws.close(&Tab::Panel(0));
        assert_eq!(ws.visible_tabs(), vec![Tab::Library]);
    }

    #[test]
    fn a_popped_out_tab_leaves_the_dock_and_comes_back() {
        let mut ws = Workspace::new(Tab::Panel(0));
        ws.open(Tab::Panel(2));
        ws.pop_out(&Tab::Panel(2));
        assert!(ws.find(&Tab::Panel(2)).is_none());
        assert!(ws.is_open(&Tab::Panel(2)));
        ws.dock_back(&Tab::Panel(2));
        assert!(ws.find(&Tab::Panel(2)).is_some());
        assert!(ws.windows.is_empty());
    }

    #[test]
    fn tab_keys_round_trip() {
        for tab in [
            Tab::Library,
            Tab::Settings,
            Tab::Panel(12),
            Tab::Stops,
            Tab::MidiObjects,
            Tab::Log,
        ] {
            assert_eq!(Tab::from_key(&tab.key()), Some(tab));
        }
    }
}
