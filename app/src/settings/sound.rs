//! Sound: reverb, how much memory organs take, and what limits the playing.

use rune::{El, Tx};
use rune_kit::{
    Button, ButtonVariant, Callout, Kit, SegmentedControl, Select, SelectOption,
};
use serde_json::{json, Value};

use super::rows::{self, row_help, row_of, row_sub};
use super::{set, set_many, Group, Page};
use crate::app::{State, Then};

const MEMORY_KEYS: [&str; 6] = [
    "bitsPerSample",
    "losslessCompression",
    "releaseLoad",
    "attackLoad",
    "loopLoad",
    "loadChannels",
];

/// Memory presets, in the order GrandOrgue's maintainers advise saving memory: lossless
/// compression, a single release, fewer bits, a single attack, then the first loop only.
fn presets() -> [(&'static str, Value); 3] {
    [
        (
            "Full quality",
            json!({"bitsPerSample": 24, "losslessCompression": false, "releaseLoad": 1, "attackLoad": 1, "loopLoad": 2, "loadChannels": 2}),
        ),
        (
            "Balanced",
            json!({"bitsPerSample": 20, "losslessCompression": true, "releaseLoad": 0, "attackLoad": 1, "loopLoad": 2, "loadChannels": 2}),
        ),
        (
            "Low memory",
            json!({"bitsPerSample": 16, "losslessCompression": true, "releaseLoad": 0, "attackLoad": 0, "loopLoad": 0, "loadChannels": 2}),
        ),
    ]
}

const RELEASE_TAILS: [u32; 15] = [
    0, 50, 100, 150, 200, 300, 400, 500, 750, 1000, 1250, 1500, 2000, 2500, 3000,
];

fn gigabytes(bytes: f64) -> String {
    let gb = bytes / 1_073_741_824.0;
    if gb >= 10.0 {
        format!("{gb:.0} GB")
    } else {
        format!("{gb:.1} GB")
    }
}

fn notices(s: &State, k: &Kit) -> Vec<El> {
    if !(s.settings.need_reload && s.es.organ.is_some()) {
        return Vec::new();
    }
    vec![Callout::info()
        .title("Reload the organ to hear this")
        .action(
            Button::new("Reload")
                .variant(ButtonVariant::Outline)
                .on_press(|s: &mut State, tx: &mut Tx| {
                    s.settings.need_reload = false;
                    s.request(Then::Reload, tx);
                })
                .build(k),
        )
        .build(k)]
}

fn reverb(s: &State, k: &Kit) -> Group {
    let on = s.settings.get("reverbEnabled").as_bool().unwrap_or(false);
    let mut list = vec![row_of(
        k,
        "Reverb",
        rows::toggle(s, k, "reverbEnabled", "Reverb"),
        "reverb room acoustics echo hall church",
    )];
    if on {
        list.push(row_help(
            k,
            "Room",
            "A recording of how a room answers a short sound (an impulse response, as a WAV file).",
            rows::path(s, k, "reverbFile", "Impulse response", false, &["wav"]),
            "reverb impulse response wav file room",
        ));
        let gain = s.settings.get("reverbGain").as_f64().unwrap_or(1.0);
        let steps = (gain * 20.0).round() as i64;
        list.push(row_of(
            k,
            "Amount",
            rows::stepper(k, steps, format!("{gain:.2}"), 1, 1000, 1, |s, to| {
                set(s, "reverbGain", json!(to as f64 / 20.0))
            }),
            "reverb gain level wet",
        ));
    }
    Group::new("Reverb", list)
}

fn memory(s: &State, k: &Kit) -> Group {
    let choices = presets();
    let matches = |p: &Value| {
        MEMORY_KEYS
            .iter()
            .all(|key| s.settings.get(key) == &p[*key])
    };
    let selected = choices.iter().position(|(_, p)| matches(p));
    let labels: Vec<&str> = choices.iter().map(|(l, _)| *l).collect();
    let control = SegmentedControl::new(&labels, selected)
        .fit()
        .label("Memory use")
        .on_pick(|s: &mut State, i: usize, _tx: &mut Tx| set_many(s, presets()[i].1.clone()))
        .build(k);
    let props = s.settings.properties.as_ref();
    let used = props
        .and_then(|p| p["memoryAllocated"].as_f64())
        .filter(|b| *b > 1_048_576.0)
        .filter(|_| s.es.organ.is_some());
    let limit = s.settings.get("memoryLimit").as_f64().unwrap_or(0.0) * 1_048_576.0;
    let sub = match (used, selected) {
        (Some(u), _) if limit > 0.0 => {
            format!("This organ takes {} of {}", gigabytes(u), gigabytes(limit))
        }
        (Some(u), _) => format!("This organ takes {}", gigabytes(u)),
        (None, None) => "Custom, set under Advanced".into(),
        (None, Some(_)) => "Lighter settings let larger organs fit".into(),
    };
    Group::new(
        "Memory",
        vec![row_sub(
            k,
            "Sample quality",
            &sub,
            control,
            "memory ram quality bits compression loading size large organ",
        )],
    )
}

fn playing(s: &State, k: &Kit, layer: &mut Vec<El>) -> Group {
    let mut list = vec![row_help(
        k,
        "Polyphony",
        "The most pipes that sound at once. Lower it if the sound breaks up on full chords.",
        rows::number(s, k, "polyphonyLimit", 64, 100_000, 512, ""),
        "polyphony voices pipes cpu load crackling",
    )];
    if let Some(organ) = &s.es.organ {
        let current = organ.release_tail;
        let options: Vec<SelectOption> = RELEASE_TAILS
            .iter()
            .map(|ms| {
                SelectOption::new(
                    ms.to_string(),
                    if *ms == 0 {
                        "As recorded".to_owned()
                    } else {
                        format!("{ms} ms")
                    },
                )
            })
            .collect();
        let select = Select::options("release", &options)
            .current(Some(&current.to_string()))
            .open_state(&s.release_picker, |s: &mut State| &mut s.release_picker)
            .width(160.0)
            .on_choose(|s: &mut State, id: &str, _tx: &mut Tx| {
                let ms: u32 = id.parse().unwrap_or(0);
                if let Some(o) = &mut s.es.organ {
                    o.release_tail = ms;
                }
                s.post(json!({"cmd": "setReleaseTail", "value": ms}));
            })
            .build(k, layer);
        list.push(row_help(
            k,
            "Release length",
            "How long this organ's sound lingers after a key is let go. Shorter saves effort.",
            select,
            "release tail reverb decay organ",
        ));
    }
    Group::new("Playing", list)
}

fn advanced(s: &State, k: &Kit, layer: &mut Vec<El>) -> Vec<Group> {
    let bits: Vec<(Value, String)> = [8, 12, 16, 20, 24]
        .iter()
        .map(|b| (json!(b), format!("{b} bits")))
        .collect();
    let cpus = s.settings.cpus.max(1);
    let samples = Group::new(
        "Samples",
        vec![
            row_of(
                k,
                "Sample size",
                rows::choice(s, k, layer, "bitsPerSample", &bits, 140.0),
                "bits memory quality",
            ),
            row_of(
                k,
                "Channels",
                rows::choice(
                    s,
                    k,
                    layer,
                    "loadChannels",
                    &rows::opts(&[(0, "Don't load"), (1, "Mono"), (2, "Stereo")]),
                    140.0,
                ),
                "mono stereo memory",
            ),
            row_of(
                k,
                "Compress in memory",
                rows::toggle(s, k, "losslessCompression", "Compress in memory"),
                "lossless memory",
            ),
            row_of(
                k,
                "Loops",
                rows::choice(
                    s,
                    k,
                    layer,
                    "loopLoad",
                    &rows::opts(&[(0, "First only"), (1, "Longest only"), (2, "All")]),
                    140.0,
                ),
                "memory",
            ),
            row_of(
                k,
                "Attacks",
                rows::choice(
                    s,
                    k,
                    layer,
                    "attackLoad",
                    &rows::opts(&[(0, "One"), (1, "All")]),
                    140.0,
                ),
                "memory",
            ),
            row_of(
                k,
                "Releases",
                rows::choice(
                    s,
                    k,
                    layer,
                    "releaseLoad",
                    &rows::opts(&[(0, "One"), (1, "All")]),
                    140.0,
                ),
                "memory",
            ),
            row_help(
                k,
                "Memory limit",
                "0 for no limit",
                rows::number(s, k, "memoryLimit", 0, 1_048_576, 1024, "MB"),
                "ram",
            ),
            row_of(
                k,
                "Loading threads",
                rows::number(s, k, "loadConcurrency", 0, 256, 1, ""),
                "cpu cores speed",
            ),
        ],
    );
    let interpolation = rows::opts(&[(0, "Linear"), (1, "Polyphase"), (2, "Band-limited sinc")]);
    let engine = Group::new(
        "Sound engine",
        vec![
            row_of(
                k,
                "Interpolation",
                rows::choice(s, k, layer, "interpolation", &interpolation, 180.0),
                "pitch resampling quality",
            ),
            row_help(
                k,
                "Audio threads",
                &format!("This computer has {cpus} processors."),
                rows::number(s, k, "concurrency", 1, 256, 1, ""),
                "cpu cores",
            ),
            row_of(
                k,
                "Release threads",
                rows::number(s, k, "releaseConcurrency", 1, 256, 1, ""),
                "cpu cores",
            ),
            row_help(
                k,
                "Manage polyphony",
                "Fade the quietest pipes as the limit nears.",
                rows::toggle(s, k, "managePolyphony", "Manage polyphony"),
                "voices",
            ),
            row_help(
                k,
                "Scale releases",
                "Shorter releases after shorter notes.",
                rows::toggle(s, k, "scaleRelease", "Scale releases"),
                "release",
            ),
            row_help(
                k,
                "Randomize pipe speech",
                "A slight random detune, as real pipes have.",
                rows::toggle(s, k, "randomizeSpeaking", "Randomize pipe speech"),
                "tuning realism",
            ),
            row_help(
                k,
                "New bass and melody couplers",
                "Takes effect when the organ reloads.",
                rows::toggle(s, k, "newBasMelBehaviour", "New bass and melody couplers"),
                "coupler",
            ),
        ],
    );
    let cache = Group::new(
        "Sample cache",
        vec![
            row_help(
                k,
                "Manage the cache",
                "Create each organ's cache automatically and remove stale ones.",
                rows::toggle(s, k, "manageCache", "Manage the cache"),
                "loading speed",
            ),
            row_of(
                k,
                "Compress the cache",
                rows::toggle(s, k, "compressCache", "Compress the cache"),
                "disk size",
            ),
        ],
    );
    let wave = rows::opts(&[
        (1, "8-bit"),
        (2, "16-bit"),
        (3, "24-bit"),
        (4, "32-bit float"),
    ]);
    let recording = Group::new(
        "Recordings",
        vec![
            row_of(
                k,
                "Format",
                rows::choice(s, k, layer, "waveFormat", &wave, 160.0),
                "wav recorder audio",
            ),
            row_of(
                k,
                "Mix down to stereo",
                rows::toggle(s, k, "recordDownmix", "Mix down to stereo"),
                "wav recorder audio",
            ),
        ],
    );
    let mut groups = vec![samples, engine, cache, recording];
    if s.settings.get("reverbEnabled").as_bool().unwrap_or(false) {
        groups.push(Group::new(
            "Reverb details",
            vec![
                row_of(
                    k,
                    "Keep the direct sound",
                    rows::toggle(s, k, "reverbDirect", "Keep the direct sound"),
                    "reverb dry",
                ),
                row_of(
                    k,
                    "Channel of the recording",
                    rows::number(s, k, "reverbChannel", 1, 4, 1, ""),
                    "reverb impulse",
                ),
                row_of(
                    k,
                    "Delay",
                    rows::number(s, k, "reverbDelay", 0, 10_000, 10, "ms"),
                    "reverb pre-delay",
                ),
                row_of(
                    k,
                    "Skip at the start",
                    rows::number(s, k, "reverbStartOffset", 0, 158_760_000, 100, "samples"),
                    "reverb impulse offset",
                ),
                row_help(
                    k,
                    "Length",
                    "0 uses the whole recording.",
                    rows::number(s, k, "reverbLength", 0, 158_760_000, 1000, "samples"),
                    "reverb impulse",
                ),
            ],
        ));
    }
    groups
}

pub fn page(s: &State, k: &Kit, layer: &mut Vec<El>) -> Page {
    Page {
        notices: notices(s, k),
        groups: vec![reverb(s, k), memory(s, k), playing(s, k, layer)],
        advanced: advanced(s, k, layer),
    }
}
