//! General: what opens at start-up, where organs live, and the metronome.

use rune::El;
use rune_kit::Kit;
use serde_json::{json, Value};

use super::rows::{self, row_help, row_of};
use super::{Group, Page};
use crate::app::State;

fn startup(s: &State, k: &Kit, layer: &mut Vec<El>) -> Group {
    let load: Vec<(Value, String)> = [
        ("last", "The last organ played"),
        ("first", "The first organ in the library"),
        ("none", "No organ"),
    ]
    .iter()
    .map(|(v, l)| (json!(v), l.to_string()))
    .collect();
    Group::new(
        "Start-up",
        vec![
            row_of(
                k,
                "Open at start-up",
                rows::choice(s, k, layer, "loadLastFile", &load, 240.0),
                "startup launch last organ load",
            ),
            row_of(
                k,
                "Organs folder",
                rows::path(s, k, "organPath", "Organs folder", true, &[]),
                "folder directory path location",
            ),
        ],
    )
}

fn playing(s: &State, k: &Kit) -> Group {
    Group::new(
        "While playing",
        vec![row_of(
            k,
            "Keep the screen awake",
            rows::toggle(s, k, "keepScreenAwake", "Keep the screen awake"),
            "screen sleep idle inhibit display dim lock screensaver",
        )],
    )
}

fn metronome(s: &State, k: &Kit, layer: &mut Vec<El>) -> Group {
    let mut list = vec![
        row_of(
            k,
            "Tempo",
            rows::number(s, k, "metronomeBpm", 1, 500, 1, "BPM"),
            "metronome speed beats per minute",
        ),
        row_help(
            k,
            "Beats per bar",
            "0 plays every beat alike.",
            rows::number(s, k, "metronomeMeasure", 0, 32, 1, ""),
            "metronome measure accent",
        ),
        row_of(
            k,
            "Sound",
            rows::choice(
                s,
                k,
                layer,
                "metronomeSound",
                &rows::opts(&[(0, "Bell"), (1, "Click"), (2, "Your own")]),
                160.0,
            ),
            "metronome click bell",
        ),
    ];
    if s.settings.get("metronomeSound").as_u64() == Some(2) {
        list.push(row_of(
            k,
            "First beat",
            rows::path(
                s,
                k,
                "metronomeFirstBeat",
                "First beat",
                false,
                &["wav", "wv"],
            ),
            "metronome sample",
        ));
        list.push(row_of(
            k,
            "Other beats",
            rows::path(s, k, "metronomeBeat", "Other beats", false, &["wav", "wv"]),
            "metronome sample",
        ));
    }
    Group::new("Metronome", list)
}

fn advanced(s: &State, k: &Kit, layer: &mut Vec<El>) -> Vec<Group> {
    let folder = |key: &'static str, label: &str, words: &str| {
        row_of(
            k,
            label,
            rows::path(s, k, key, label, true, &[]),
            &format!("folder directory path {words}"),
        )
    };
    let presets: Vec<(Value, String)> = (0..=10)
        .map(|i| {
            (
                json!(i),
                if i == 0 {
                    "Standard".into()
                } else {
                    format!("Set {i}")
                },
            )
        })
        .collect();
    vec![
        Group::new(
            "Folders",
            vec![
                folder("organPackagePath", "Organ packages", "orgue"),
                folder("organCachePath", "Sample cache", "cache"),
                folder(
                    "organSettingsPath",
                    "Organ settings",
                    "combinations voicing",
                ),
                folder("combinationsPath", "Combinations", "export"),
                folder("exportImportPath", "Exported settings", "export import"),
                folder("audioRecorderPath", "Audio recordings", "wav recorder"),
                folder("midiRecorderPath", "MIDI recordings", "recorder"),
                folder("midiPlayerPath", "MIDI files", "player"),
            ],
        ),
        Group::new(
            "Organs",
            vec![
                row_help(
                    k,
                    "Volume of a new organ",
                    "Each organ then keeps its own volume.",
                    rows::number(s, k, "volume", -60, 20, 1, "dB"),
                    "gain loudness",
                ),
                row_help(
                    k,
                    "Settings set",
                    "Keep separate combinations and voicing for each organ, one set at a time.",
                    rows::choice(s, k, layer, "preset", &presets, 160.0),
                    "preset combinations voicing",
                ),
                row_help(
                    k,
                    "Check organ files strictly",
                    "Report every questionable entry in an organ's definition.",
                    rows::toggle(s, k, "odfCheck", "Check organ files strictly"),
                    "odf errors warnings",
                ),
                row_of(
                    k,
                    "Check Hauptwerk 1 compatibility",
                    rows::toggle(s, k, "odfHw1Check", "Check Hauptwerk 1 compatibility"),
                    "odf",
                ),
            ],
        ),
    ]
}

pub fn page(s: &State, k: &Kit, layer: &mut Vec<El>) -> Page {
    Page {
        notices: Vec::new(),
        groups: vec![startup(s, k, layer), playing(s, k), metronome(s, k, layer)],
        advanced: advanced(s, k, layer),
    }
}
