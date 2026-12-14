//! The application state and what changes it: the engine's events and the user's actions.

use std::collections::{HashMap, HashSet};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Arc;
use std::time::Duration;

use rune::{AppHandle, Live, Pixels, Tx, Waker};
use serde_json::{json, Value};

use crate::engine::Engine;
use crate::midi_dialog::MidiDialog;
use crate::model::{EngineState, LogEntry, OrganEntry, PanelData, Progress, Temperament};
use crate::settings::SettingsUi;
use crate::workspace::{Tab, Workspace};

/// The most output channels the meters show.
pub const METER_CHANNELS: usize = 8;

/// What happens once the user has answered whether to save the organ's changes.
#[derive(Clone, Debug, PartialEq)]
pub enum Then {
    Load(LoadTarget),
    Close,
    Reload,
    Quit,
}

#[derive(Clone, Debug, PartialEq)]
pub enum LoadTarget {
    /// The organ at this index of the library
    Index(usize),
    /// An organ definition, package or Hauptwerk file
    Path(String),
}

#[derive(Clone, Debug, PartialEq)]
pub enum Dialog {
    Message {
        style: String,
        title: String,
        text: String,
    },
    Question {
        id: u32,
        title: String,
        text: String,
    },
    Unsaved(Then),
    Confirm {
        title: String,
        text: String,
        confirm: String,
        then: Confirmed,
    },
    Properties(Value),
    MidiFile {
        path: String,
    },
    About,
}

#[derive(Clone, Debug, PartialEq)]
pub enum Confirmed {
    ResetOrgan,
    DeleteCache,
    RemoveOrgan(usize),
}

#[derive(Clone, Debug, PartialEq)]
pub struct Notice {
    pub id: u64,
    pub style: String,
    pub text: String,
    pub due: f64,
}

/// Live values the meter thread moves without rebuilding the view.
pub struct Meters {
    /// Each channel's level, as a fraction of the meter (-60..0 dB)
    pub levels: Vec<Live<f32>>,
    /// The highest recent level, held a moment
    pub peaks: Vec<Live<f32>>,
    /// 1 while a channel has clipped recently
    pub clips: Vec<Live<f32>>,
    /// The polyphony in use, 0..1
    pub polyphony: Live<f32>,
    /// 1 when MIDI arrives, fading out
    pub midi: Live<f32>,
    stop: AtomicBool,
}

impl Meters {
    fn new() -> Meters {
        let lives = || {
            (0..METER_CHANNELS)
                .map(|_| Live::new(0.0))
                .collect::<Vec<_>>()
        };
        Meters {
            levels: lives(),
            peaks: lives(),
            clips: lives(),
            polyphony: Live::new(0.0),
            midi: Live::new(0.0),
            stop: AtomicBool::new(false),
        }
    }

    /// Reads the engine's meters 30 times a second until told to stop.
    fn run(meters: Arc<Meters>, engine: Engine) -> Option<std::thread::JoinHandle<()>> {
        std::thread::Builder::new()
            .name("meters".into())
            .spawn(move || {
                let mut values = Vec::new();
                let mut shown = [0f32; METER_CHANNELS];
                let mut peak = [(0f32, 0u32); METER_CHANNELS]; // (level, frames held)
                let mut clip_frames = [0u32; METER_CHANNELS];
                let mut generation = 0;
                let mut midi_count = engine.midi_activity();
                let mut midi_level = 0f32;

                while !meters.stop.load(Ordering::Relaxed) {
                    let now_generation = engine.meters(&mut values);
                    if now_generation != generation {
                        generation = now_generation;
                        clip_frames = [0; METER_CHANNELS];
                    }
                    let poly = values.first().copied().unwrap_or(0.0);
                    meters.polyphony.set(poly.clamp(0.0, 1.0));
                    for ch in 0..METER_CHANNELS {
                        let raw = values.get(ch + 1).copied().unwrap_or(0.0);
                        let frac = if raw > 0.0 {
                            ((20.0 * raw.log10() + 60.0) / 60.0).clamp(0.0, 1.0)
                        } else {
                            0.0
                        };
                        // rise at once, fall smoothly
                        shown[ch] = frac.max(shown[ch] - 0.04);
                        if shown[ch] < 0.002 {
                            shown[ch] = 0.0;
                        }
                        if frac >= peak[ch].0 {
                            peak[ch] = (frac, 0);
                        } else if peak[ch].1 > 30 {
                            peak[ch].0 = (peak[ch].0 - 0.02).max(shown[ch]);
                        } else {
                            peak[ch].1 += 1;
                        }
                        if raw >= 0.999 {
                            clip_frames[ch] = 90; // three seconds
                        } else {
                            clip_frames[ch] = clip_frames[ch].saturating_sub(1);
                        }
                        meters.levels[ch].set(shown[ch]);
                        meters.peaks[ch].set(peak[ch].0);
                        meters.clips[ch].set(if clip_frames[ch] > 0 { 1.0 } else { 0.0 });
                    }
                    let count = engine.midi_activity();
                    if count != midi_count {
                        midi_count = count;
                        midi_level = 1.0;
                    } else {
                        midi_level = (midi_level - 0.12).max(0.0);
                    }
                    meters.midi.set(midi_level);
                    std::thread::sleep(Duration::from_millis(33));
                }
            })
            .ok()
    }
}

pub struct State {
    pub engine: Option<Engine>,
    pub engine_error: Option<String>,
    pub waker: Option<Waker>,
    pub handle: Option<AppHandle<State>>,
    /// A file to open once the engine is ready (from the command line)
    pub open_at_start: Option<String>,

    pub es: EngineState,
    pub organs: Vec<OrganEntry>,
    pub temperaments: Vec<Temperament>,
    pub panels: HashMap<usize, PanelData>,
    pub images: HashMap<u32, Pixels>,
    requested_images: HashSet<u32>,
    /// Bumped when images arrive, so panels redraw with them
    pub images_version: u32,

    pub ws: Workspace,
    pub sidebar: bool,
    pub progress: Option<Progress>,
    pub log: Vec<LogEntry>,
    /// Warnings and errors since the log tab was last shown
    pub log_unseen: usize,
    pub dialog: Option<Dialog>,
    pub notices: Vec<Notice>,
    next_notice: u64,
    pub meters: Arc<Meters>,
    meter_thread: Option<std::thread::JoinHandle<()>>,
    pub menu_open: Option<&'static str>,
    pub settings: SettingsUi,
    pub midi_dialog: Option<MidiDialog>,
    /// The first-run setup, while it shows
    pub setup: Option<crate::setup::Setup>,
    /// The sidebar shows GrandOrgue's own panels
    pub sidebar_more: bool,
    /// The open submenu of the app menu
    pub submenu: Option<&'static str>,
    pub stops: Option<Value>,
    pub midi_objects: Option<Value>,
    pub midi_objects_filter: rune::TextEdit,
    /// Whether the window keeps the screen awake, as last told to the platform
    pub keep_awake: Option<bool>,
    pub release_picker: rune_kit::SelectState,
    pub temperament_picker: rune_kit::SelectState,
    pub library_filter: rune::TextEdit,
    /// The time of the frame being processed, for notices
    pub now: f64,
}

impl Default for State {
    fn default() -> Self {
        State::new()
    }
}

impl State {
    pub fn new() -> State {
        State {
            engine: None,
            engine_error: None,
            waker: None,
            handle: None,
            open_at_start: None,
            es: EngineState::default(),
            organs: Vec::new(),
            temperaments: Vec::new(),
            panels: HashMap::new(),
            images: HashMap::new(),
            requested_images: HashSet::new(),
            images_version: 0,
            ws: Workspace::new(Tab::Library),
            sidebar: true,
            progress: None,
            log: Vec::new(),
            log_unseen: 0,
            dialog: None,
            notices: Vec::new(),
            next_notice: 1,
            meters: Arc::new(Meters::new()),
            meter_thread: None,
            menu_open: None,
            settings: SettingsUi::default(),
            midi_dialog: None,
            setup: None,
            sidebar_more: false,
            submenu: None,
            stops: None,
            midi_objects: None,
            midi_objects_filter: rune::TextEdit::new(""),
            keep_awake: None,
            release_picker: Default::default(),
            temperament_picker: Default::default(),
            library_filter: rune::TextEdit::new(""),
            now: 0.0,
        }
    }

    /// Starts the engine off the interface thread; it reports back through the app handle.
    pub fn start_engine(&mut self) {
        let (Some(handle), Some(waker)) = (self.handle.clone(), self.waker.clone()) else {
            return;
        };
        let options = json!({
            "instance": std::env::var("GO_INSTANCE").unwrap_or_default(),
            "config": std::env::var("GO_CONFIG").unwrap_or_default(),
        });
        let _ = rune::task::spawn("engine start", move || {
            let engine = Engine::start(options, move || waker());
            handle.update(move |s: &mut State, tx| match engine {
                Some(engine) => s.engine_started(engine, tx),
                None => s.engine_error = Some("The audio engine could not start.".into()),
            });
        });
    }

    /// Stops the engine: the meter thread lets go of it, then the last handle drops.
    pub fn shutdown(&mut self) {
        self.meters.stop.store(true, Ordering::Relaxed);
        if let Some(thread) = self.meter_thread.take() {
            let _ = thread.join();
        }
        self.engine = None;
    }

    fn engine_started(&mut self, engine: Engine, tx: &mut Tx) {
        self.meter_thread = Meters::run(self.meters.clone(), engine.clone());
        self.engine = Some(engine);
        if let Some(e) = self.engine.clone() {
            self.settings.reload(&e);
        }
        self.refresh_state();
        self.refresh_organs();
        self.refresh_temperaments();
        if let Some(path) = self.open_at_start.take() {
            self.post(json!({"cmd": "openFile", "path": path}));
        } else {
            self.post(json!({"cmd": "loadInitial"}));
        }
        if self.es.first_run {
            crate::setup::open(self);
        } else if !self.es.startup_reasons.is_empty() {
            let page = self.es.startup_reasons[0].page.clone();
            self.settings.section = if page == "audio" {
                "audio".into()
            } else {
                "midi".into()
            };
            self.open_tab(Tab::Settings, tx);
            crate::settings::page_shown(self);
        }
    }

    pub fn call(&self, request: Value) -> Value {
        match &self.engine {
            Some(e) => e.call(request),
            None => json!({"error": "the engine is not running"}),
        }
    }

    pub fn post(&self, request: Value) {
        if let Some(e) = &self.engine {
            e.post(request);
        }
    }

    /// Runs a request and shows its error, if any. Returns the answer.
    pub fn act(&mut self, request: Value) -> Value {
        let answer = self.call(request);
        if let Some(err) = answer.get("error").and_then(Value::as_str) {
            self.notify("error", err.to_string());
        }
        answer
    }

    pub fn refresh_state(&mut self) {
        let state = self.call(json!({"cmd": "state"}));
        if !state
            .get("busy")
            .is_some_and(|b| b == true && state.get("organ").is_none())
        {
            if let Ok(es) = serde_json::from_value::<EngineState>(state) {
                self.set_engine_state(es);
            }
        }
    }

    pub fn refresh_organs(&mut self) {
        let answer = self.call(json!({"cmd": "organs"}));
        if let Some(list) = answer.get("organs") {
            self.organs = serde_json::from_value(list.clone()).unwrap_or_default();
        }
    }

    fn refresh_temperaments(&mut self) {
        let answer = self.call(json!({"cmd": "temperaments"}));
        if let Some(list) = answer.get("temperaments") {
            self.temperaments = serde_json::from_value(list.clone()).unwrap_or_default();
        }
    }

    fn set_engine_state(&mut self, es: EngineState) {
        let organ_changed = self.es.organ.as_ref().map(|o| (&o.path, o.panels.len()))
            != es.organ.as_ref().map(|o| (&o.path, o.panels.len()));
        self.es = es;
        if organ_changed && self.es.organ.is_none() {
            self.organ_closed();
        }
    }

    /// Shows a short message at the bottom of the window.
    pub fn notify(&mut self, style: &str, text: impl Into<String>) {
        let id = self.next_notice;
        self.next_notice += 1;
        let seconds = if style == "error" { 8.0 } else { 4.0 };
        self.notices.push(Notice {
            id,
            style: style.into(),
            text: text.into(),
            due: self.now + seconds,
        });
        if self.notices.len() > 4 {
            self.notices.remove(0);
        }
    }

    /// Applies what the engine reported. Returns whether anything visible changed.
    pub fn apply_events(&mut self, tx: &mut Tx) -> bool {
        let Some(engine) = self.engine.clone() else {
            return false;
        };
        let events = engine.take_events();
        let changed = !events.is_empty();
        for event in events {
            self.apply_event(event, tx);
        }
        changed
    }

    fn apply_event(&mut self, ev: Value, tx: &mut Tx) {
        let kind = ev.get("type").and_then(Value::as_str).unwrap_or("");
        let text = |k: &str| ev.get(k).and_then(Value::as_str).unwrap_or("").to_string();
        match kind {
            "state" => {
                if let Ok(es) = serde_json::from_value::<EngineState>(ev.clone()) {
                    self.set_engine_state(es);
                }
            }
            "loadStarted" => {
                self.progress = Some(Progress {
                    title: format!("Loading {}", text("name")),
                    ..Progress::default()
                });
            }
            "progress" => {
                let p = self.progress.get_or_insert_with(Progress::default);
                p.message = text("message");
                p.value = ev["value"].as_f64().unwrap_or(0.0);
                p.max = ev["max"].as_f64().unwrap_or(0.0);
                let title = text("title");
                if !title.is_empty() && p.title.is_empty() {
                    p.title = title;
                }
            }
            "progressDone" => self.progress = None,
            "organLoaded" => {
                self.progress = None;
                self.organ_loaded(tx);
            }
            "loadFailed" => {
                self.progress = None;
                self.dialog = Some(Dialog::Message {
                    style: "error".into(),
                    title: "The organ could not be loaded".into(),
                    text: text("error"),
                });
                self.refresh_state();
            }
            "organClosed" => self.organ_closed(),
            "panel" => {
                let index = ev["panel"].as_u64().unwrap_or(0) as usize;
                let mut new_images = Vec::new();
                if let (Some(panel), Some(controls)) =
                    (self.panels.get_mut(&index), ev["controls"].as_object())
                {
                    for (key, ops) in controls {
                        let Ok(ci) = key.parse::<usize>() else {
                            continue;
                        };
                        let Ok(ops) = serde_json::from_value::<Vec<crate::model::Op>>(ops.clone())
                        else {
                            continue;
                        };
                        new_images.extend(ops.iter().filter_map(|o| o.i));
                        if ci < panel.controls.len() {
                            panel.controls[ci] = ops;
                            panel.versions[ci] = panel.versions[ci].wrapping_add(1);
                        }
                    }
                }
                self.request_images(new_images);
            }
            "log" => {
                let level = text("level");
                if level == "error" || level == "warning" {
                    self.log_unseen += 1;
                }
                self.log.push(LogEntry {
                    level,
                    message: text("message"),
                    time: ev["time"].as_i64().unwrap_or(0),
                });
                if self.log.len() > 2000 {
                    self.log.drain(..500);
                }
            }
            "midi" => {
                self.log.push(LogEntry {
                    level: "midi".into(),
                    message: text("text"),
                    time: 0,
                });
            }
            "message" => {
                let style = text("style");
                if style == "error" {
                    self.dialog = Some(Dialog::Message {
                        style,
                        title: text("title"),
                        text: text("text"),
                    });
                } else {
                    self.notify(&style, format!("{}: {}", text("title"), text("text")));
                }
            }
            "question" => {
                self.dialog = Some(Dialog::Question {
                    id: ev["id"].as_u64().unwrap_or(0) as u32,
                    title: text("title"),
                    text: text("text"),
                });
            }
            "renameFile" => self.ask_recording_name(text("file"), text("directory"), tx),
            "midiLearn" => {
                if let Some(d) = &mut self.midi_dialog {
                    d.on_learn_event(&ev);
                }
                crate::settings::on_learn_event(self, &ev);
            }
            "exitRequested" => self.request(Then::Quit, tx),
            _ => {}
        }
    }

    fn organ_loaded(&mut self, tx: &mut Tx) {
        self.panels.clear();
        self.images.clear();
        self.requested_images.clear();
        self.stops = None;
        self.midi_objects = None;
        self.refresh_state();
        self.refresh_organs();
        self.ws.close_organ_tabs();
        let panels: Vec<usize> = self
            .es
            .organ
            .as_ref()
            .map(|o| {
                o.panels
                    .iter()
                    .enumerate()
                    .filter(|(i, p)| *i == 0 || p.open)
                    .map(|(i, _)| i)
                    .collect()
            })
            .unwrap_or_default();
        for i in panels {
            self.open_tab(Tab::Panel(i), tx);
        }
        self.open_tab(Tab::Panel(0), tx);
        // the settings and setup show the new organ's manuals and memory
        self.settings.manuals = None;
        self.settings.properties = None;
        if self.setup.is_some() || self.ws.is_open(&Tab::Settings) {
            crate::settings::page_shown(self);
            crate::settings::refresh_manuals(self);
        }
        // the library has done its job once an organ plays
        if self.ws.all_tabs().len() > 1 {
            self.ws.close(&Tab::Library);
        }
    }

    fn organ_closed(&mut self) {
        self.panels.clear();
        self.images.clear();
        self.requested_images.clear();
        self.stops = None;
        self.midi_objects = None;
        self.midi_dialog = None;
        self.settings.manuals = None;
        self.settings.properties = None;
        self.settings.learning = None;
        self.ws.close_organ_tabs();
        if self.ws.all_tabs().is_empty() || !self.ws.is_open(&Tab::Library) {
            self.ws.open(Tab::Library);
        }
    }

    /// Gets a panel's drawing operations, and then its images.
    pub fn ensure_panel(&mut self, index: usize) {
        if self.panels.contains_key(&index) || self.es.organ.is_none() {
            return;
        }
        let answer = self.call(json!({"cmd": "panel", "panel": index}));
        if answer.get("controls").is_none() {
            return;
        }
        if let Ok(mut panel) = serde_json::from_value::<PanelData>(answer) {
            panel.versions = vec![0; panel.controls.len()];
            let ids: Vec<u32> = panel
                .controls
                .iter()
                .flatten()
                .filter_map(|o| o.i)
                .collect();
            self.panels.insert(index, panel);
            self.request_images(ids);
        }
    }

    /// Fetches images not fetched yet, off the interface thread.
    fn request_images(&mut self, ids: Vec<u32>) {
        let missing: Vec<u32> = ids
            .into_iter()
            .filter(|id| self.requested_images.insert(*id))
            .collect();
        let (Some(engine), Some(handle)) = (self.engine.clone(), self.handle.clone()) else {
            return;
        };
        if missing.is_empty() {
            return;
        }
        let _ = rune::task::spawn("panel images", move || {
            for chunk in missing.chunks(64) {
                let images: Vec<(u32, Pixels)> = chunk
                    .iter()
                    .filter_map(|id| {
                        engine
                            .image(*id)
                            .map(|(w, h, px)| (*id, Pixels::from_rgba(w, h, px)))
                    })
                    .collect();
                handle.update(move |s: &mut State, _| {
                    s.images.extend(images);
                    s.images_version = s.images_version.wrapping_add(1);
                });
            }
        });
    }

    /// Shows a tab, fetching what it needs.
    pub fn open_tab(&mut self, tab: Tab, _tx: &mut Tx) {
        match &tab {
            Tab::Panel(i) => self.ensure_panel(*i),
            Tab::Stops => self.refresh_stops(),
            Tab::MidiObjects => self.refresh_midi_objects(),
            Tab::Log => self.log_unseen = 0,
            Tab::Settings => self.settings.ensure_loaded(self.engine.as_ref()),
            Tab::Library => self.refresh_organs(),
        }
        self.ws.open(tab);
        self.sync_open_panels();
    }

    /// Tells the engine which panels are open, to reopen them next time.
    pub fn sync_open_panels(&self) {
        let Some(organ) = &self.es.organ else { return };
        let open: Vec<bool> = (0..organ.panels.len())
            .map(|i| self.ws.is_open(&Tab::Panel(i)))
            .collect();
        self.post(json!({"cmd": "setOpenPanels", "open": open}));
    }

    pub fn refresh_stops(&mut self) {
        self.stops = Some(self.call(json!({"cmd": "stops"})));
    }

    pub fn refresh_midi_objects(&mut self) {
        self.midi_objects = Some(self.call(json!({"cmd": "midiObjects"})));
    }

    /// Does `then`, asking first whether to save the organ's changes.
    pub fn request(&mut self, then: Then, tx: &mut Tx) {
        let modified = self.es.organ.as_ref().is_some_and(|o| o.modified);
        if modified {
            self.dialog = Some(Dialog::Unsaved(then));
        } else {
            self.proceed(then, false, tx);
        }
    }

    /// Does `then`, saving the organ's changes first when `save`.
    pub fn proceed(&mut self, then: Then, save: bool, tx: &mut Tx) {
        self.dialog = None;
        match then {
            Then::Load(LoadTarget::Index(i)) => {
                if save {
                    self.post(json!({"cmd": "saveOrgan"}));
                }
                self.post(json!({"cmd": "loadOrgan", "index": i}));
            }
            Then::Load(LoadTarget::Path(path)) => {
                if save {
                    self.post(json!({"cmd": "saveOrgan"}));
                }
                self.post(json!({"cmd": "openFile", "path": path}));
            }
            Then::Close => self.post(json!({"cmd": "closeOrgan", "save": save})),
            Then::Reload => self.post(json!({"cmd": "reloadOrgan", "save": save})),
            Then::Quit => {
                if save {
                    self.call(json!({"cmd": "saveOrgan"}));
                }
                tx.quit();
            }
        }
    }

    pub fn confirmed(&mut self, what: Confirmed) {
        self.dialog = None;
        match what {
            Confirmed::ResetOrgan => self.post(json!({"cmd": "resetOrgan"})),
            Confirmed::DeleteCache => {
                self.act(json!({"cmd": "deleteCache"}));
            }
            Confirmed::RemoveOrgan(i) => {
                self.act(json!({"cmd": "removeOrgan", "index": i}));
                self.refresh_organs();
            }
        }
    }

    pub fn answer_question(&mut self, id: u32, yes: bool) {
        if let Some(e) = &self.engine {
            e.answer(id, yes);
        }
        self.dialog = None;
    }

    /// A recording finished: offer to save it under another name.
    fn ask_recording_name(&mut self, file: String, directory: String, tx: &mut Tx) {
        let name = std::path::Path::new(&file)
            .file_name()
            .map(|n| n.to_string_lossy().into_owned());
        let options = rune::FileDialogOptions {
            title: "Save recording as".into(),
            directory: Some(directory.into()),
            file_name: name,
            ..rune::FileDialogOptions::default()
        };
        tx.save_file(options, move |s: &mut State, result, _| match result {
            Ok(Some(path)) => {
                s.post(
                    json!({"cmd": "finishRename", "file": file, "target": path.to_string_lossy()}),
                );
            }
            Ok(None) => s.post(json!({"cmd": "finishRename", "file": file, "delete": true})),
            Err(_) => s.post(json!({"cmd": "finishRename", "file": file})),
        });
    }

    /// Keeps the screen awake while the window shows, as the settings say (awake until they
    /// are read).
    pub fn apply_keep_awake(&mut self, tx: &mut Tx) {
        let want = self
            .settings
            .get("keepScreenAwake")
            .as_bool()
            .unwrap_or(true);
        if self.keep_awake != Some(want) {
            tx.set_keep_awake(want);
            self.keep_awake = Some(want);
        }
    }

    /// Expires notices; returns whether any went.
    pub fn expire_notices(&mut self, now: f64, tx: &mut Tx) -> bool {
        self.now = now;
        let before = self.notices.len();
        self.notices.retain(|n| n.due > now);
        if let Some(next) = self.notices.iter().map(|n| n.due).reduce(f64::min) {
            tx.wake_after(Duration::from_secs_f64((next - now).max(0.05)));
        }
        before != self.notices.len()
    }
}
