//! What the engine reports, as the interface reads it.

use serde::Deserialize;

#[derive(Deserialize, Default, Clone, Debug, PartialEq)]
#[serde(rename_all = "camelCase", default)]
pub struct EngineState {
    pub sound: SoundState,
    pub midi: MidiState,
    pub transpose: i32,
    pub polyphony_limit: u32,
    pub startup_reasons: Vec<Reason>,
    pub busy: bool,
    /// No configuration was found: GrandOrgue runs for the first time
    pub first_run: bool,
    pub organ: Option<OrganState>,
}

#[derive(Deserialize, Default, Clone, Debug, PartialEq)]
#[serde(rename_all = "camelCase", default)]
pub struct SoundState {
    pub open: bool,
    pub error: String,
    /// The output device as configured ("" is the system default)
    pub device: String,
    pub sample_rate: u32,
    pub samples_per_buffer: u32,
    /// The latency the device reports in ms (0 or less when it doesn't say)
    pub latency_ms: i32,
    pub channels: u32,
}

#[derive(Deserialize, Default, Clone, Debug, PartialEq)]
#[serde(rename_all = "camelCase", default)]
pub struct MidiState {
    pub has_active_input: bool,
    /// The MIDI inputs open now
    pub active_inputs: Vec<String>,
    pub monitor: bool,
}

#[derive(Deserialize, Default, Clone, Debug, PartialEq)]
#[serde(default)]
pub struct Reason {
    pub page: String,
    pub message: String,
}

#[derive(Deserialize, Default, Clone, Debug, PartialEq)]
#[serde(rename_all = "camelCase", default)]
pub struct OrganState {
    pub name: String,
    pub path: String,
    pub modified: bool,
    pub started: bool,
    pub cacheable: bool,
    pub cache_present: bool,
    pub customized: bool,
    pub volume: i32,
    pub release_tail: u32,
    pub temperament: String,
    pub temperament_title: String,
    pub pitch: String,
    pub setter_position: i32,
    pub setter_active: bool,
    pub panels: Vec<PanelInfo>,
}

#[derive(Deserialize, Default, Clone, Debug, PartialEq)]
#[serde(default)]
pub struct PanelInfo {
    pub name: String,
    pub group: String,
    pub width: f32,
    pub height: f32,
    pub open: bool,
    pub keyboard: bool,
}

#[derive(Deserialize, Default, Clone, Debug, PartialEq)]
#[serde(rename_all = "camelCase", default)]
pub struct OrganEntry {
    pub index: usize,
    pub name: String,
    pub title: String,
    pub builder: String,
    pub recording: String,
    pub odf: String,
    pub path: String,
    pub archive: String,
    pub last_use: i64,
    pub usable: bool,
    pub midi: bool,
}

#[derive(Deserialize, Default, Clone, Debug, PartialEq)]
#[serde(default)]
pub struct Temperament {
    pub name: String,
    pub title: String,
    pub group: String,
}

/// One drawing operation of a panel, in panel pixels: an image (`i`) or a text (`x`).
#[derive(Deserialize, Default, Clone, Debug, PartialEq)]
#[serde(default)]
pub struct Op {
    pub i: Option<u32>,
    pub r: [f32; 4],
    /// Tiling offset; `None` with `s` means scaled to `r`
    pub t: Option<[f32; 2]>,
    pub s: Option<bool>,
    pub x: Option<String>,
    pub c: Option<String>,
    pub f: Option<String>,
    pub p: Option<f32>,
    pub w: Option<f32>,
    pub top: Option<bool>,
}

/// A panel as the engine draws it: each control's operations, in drawing order.
#[derive(Deserialize, Default, Clone, Debug)]
#[serde(default)]
pub struct PanelData {
    pub width: f32,
    pub height: f32,
    pub name: String,
    pub controls: Vec<Vec<Op>>,
    /// Bumped per control when it changes, so its memoised elements rebuild
    #[serde(skip)]
    pub versions: Vec<u32>,
}

#[derive(Clone, Debug, PartialEq)]
pub struct LogEntry {
    pub level: String,
    pub message: String,
    pub time: i64,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Progress {
    pub title: String,
    pub message: String,
    pub value: f64,
    pub max: f64,
}

impl Progress {
    pub fn fraction(&self) -> f32 {
        if self.max > 0.0 {
            (self.value / self.max).clamp(0.0, 1.0) as f32
        } else {
            0.0
        }
    }
}
