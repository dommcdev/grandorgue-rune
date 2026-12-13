//! Icons, from Lucide (https://lucide.dev, ISC licence), on a 24-point grid.

use rune::Icon;

macro_rules! icon {
    ($name:ident, $id:literal, $body:literal) => {
        pub static $name: Icon = Icon {
            name: $id,
            view: 24.0,
            body: concat!(
                r#"<g fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round">"#,
                $body,
                "</g>"
            ),
        };
    };
}

icon!(MENU, "menu", r#"<path d="M4 6h16M4 12h16M4 18h16"/>"#);
icon!(
    FOLDER_OPEN,
    "folder-open",
    r#"<path d="m6 14 1.5-2.9A2 2 0 0 1 9.24 10H20a2 2 0 0 1 1.94 2.5l-1.54 6a2 2 0 0 1-1.95 1.5H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h3.9a2 2 0 0 1 1.69.9l.81 1.2a2 2 0 0 0 1.67.9H18a2 2 0 0 1 2 2v2"/>"#
);
icon!(
    SAVE,
    "save",
    r#"<path d="M15.2 3a2 2 0 0 1 1.4.6l3.8 3.8a2 2 0 0 1 .6 1.4V19a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2z"/><path d="M17 21v-7a1 1 0 0 0-1-1H8a1 1 0 0 0-1 1v7"/><path d="M7 3v4a1 1 0 0 0 1 1h7"/>"#
);
icon!(
    SETTINGS,
    "settings",
    r#"<path d="M12.22 2h-.44a2 2 0 0 0-2 2v.18a2 2 0 0 1-1 1.73l-.43.25a2 2 0 0 1-2 0l-.15-.08a2 2 0 0 0-2.73.73l-.22.38a2 2 0 0 0 .73 2.73l.15.1a2 2 0 0 1 1 1.72v.51a2 2 0 0 1-1 1.74l-.15.09a2 2 0 0 0-.73 2.73l.22.38a2 2 0 0 0 2.73.73l.15-.08a2 2 0 0 1 2 0l.43.25a2 2 0 0 1 1 1.73V20a2 2 0 0 0 2 2h.44a2 2 0 0 0 2-2v-.18a2 2 0 0 1 1-1.73l.43-.25a2 2 0 0 1 2 0l.15.08a2 2 0 0 0 2.73-.73l.22-.39a2 2 0 0 0-.73-2.73l-.15-.08a2 2 0 0 1-1-1.74v-.5a2 2 0 0 1 1-1.74l.15-.09a2 2 0 0 0 .73-2.73l-.22-.38a2 2 0 0 0-2.73-.73l-.15.08a2 2 0 0 1-2 0l-.43-.25a2 2 0 0 1-1-1.73V4a2 2 0 0 0-2-2z"/><circle cx="12" cy="12" r="3"/>"#
);
icon!(
    KEYBOARD,
    "keyboard-music",
    r#"<rect width="20" height="16" x="2" y="4" rx="2"/><path d="M6 8h4M14 8h.01M18 8h.01M2 12h20M6 12v4M10 12v4M14 12v4M18 12v4"/>"#
);
icon!(
    SPEAKER,
    "audio-lines",
    r#"<path d="M2 10v3M6 6v11M10 3v18M14 8v7M18 5v13M22 10v3"/>"#
);
icon!(
    PANIC,
    "octagon-x",
    r#"<path d="m15 9-6 6m0-6 6 6"/><path d="M2.586 16.726A2 2 0 0 1 2 15.312V8.688a2 2 0 0 1 .586-1.414l4.688-4.688A2 2 0 0 1 8.688 2h6.624a2 2 0 0 1 1.414.586l4.688 4.688A2 2 0 0 1 22 8.688v6.624a2 2 0 0 1-.586 1.414l-4.688 4.688a2 2 0 0 1-1.414.586H8.688a2 2 0 0 1-1.414-.586z"/>"#
);
icon!(CLOSE, "x", r#"<path d="M18 6 6 18M6 6l12 12"/>"#);
icon!(PLUS, "plus", r#"<path d="M5 12h14M12 5v14"/>"#);
icon!(MINUS, "minus", r#"<path d="M5 12h14"/>"#);
icon!(CHEVRON_DOWN, "chevron-down", r#"<path d="m6 9 6 6 6-6"/>"#);
icon!(
    CHEVRON_RIGHT,
    "chevron-right",
    r#"<path d="m9 18 6-6-6-6"/>"#
);
icon!(
    CHEVRON_LEFT,
    "chevron-left",
    r#"<path d="m15 18-6-6 6-6"/>"#
);
icon!(
    SPLIT_RIGHT,
    "columns-2",
    r#"<rect width="18" height="18" x="3" y="3" rx="2"/><path d="M12 3v18"/>"#
);
icon!(
    SPLIT_DOWN,
    "rows-2",
    r#"<rect width="18" height="18" x="3" y="3" rx="2"/><path d="M3 12h18"/>"#
);
icon!(
    POP_OUT,
    "external-link",
    r#"<path d="M15 3h6v6M10 14 21 3"/><path d="M18 13v6a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h6"/>"#
);
icon!(
    SIDEBAR,
    "panel-left",
    r#"<rect width="18" height="18" x="3" y="3" rx="2"/><path d="M9 3v18"/>"#
);
icon!(
    LIBRARY,
    "library",
    r#"<path d="m16 6 4 14M12 6v14M8 8v12M4 4v16"/>"#
);
icon!(
    LOG,
    "scroll-text",
    r#"<path d="M15 12h-5M15 8h-5M19 17V5a2 2 0 0 0-2-2H4"/><path d="M8 21h12a2 2 0 0 0 2-2v-1a1 1 0 0 0-1-1H11a1 1 0 0 0-1 1v1a2 2 0 1 1-4 0V5a2 2 0 1 0-4 0v2a1 1 0 0 0 1 1h3"/>"#
);
icon!(
    SEARCH,
    "search",
    r#"<circle cx="11" cy="11" r="8"/><path d="m21 21-4.3-4.3"/>"#
);
icon!(
    REFRESH,
    "rotate-cw",
    r#"<path d="M21 12a9 9 0 1 1-9-9c2.52 0 4.93 1 6.74 2.74L21 8"/><path d="M21 3v5h-5"/>"#
);
icon!(
    CONSOLE,
    "layout-dashboard",
    r#"<rect width="7" height="9" x="3" y="3" rx="1"/><rect width="7" height="5" x="14" y="3" rx="1"/><rect width="7" height="9" x="14" y="12" rx="1"/><rect width="7" height="5" x="3" y="16" rx="1"/>"#
);
icon!(
    STOPS,
    "toggle-left",
    r#"<rect width="20" height="12" x="2" y="6" rx="6"/><circle cx="8" cy="12" r="2"/>"#
);
icon!(
    SLIDERS,
    "sliders-horizontal",
    r#"<path d="M21 4h-7M10 4H3M21 12h-9M8 12H3M21 20h-5M12 20H3M14 2v4M8 10v4M16 18v4"/>"#
);
icon!(
    MIDI,
    "cable",
    r#"<path d="M17 21v-2a1 1 0 0 1-1-1v-1a2 2 0 0 1 2-2h2a2 2 0 0 1 2 2v1a1 1 0 0 1-1 1"/><path d="M19 15V6.5a1 1 0 0 0-7 0v11a1 1 0 0 1-7 0V9"/><path d="M21 21v-2h-4M3 5h4V3"/><path d="M7 5a1 1 0 0 1 1 1v1a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V6a1 1 0 0 1 1-1V3"/>"#
);
icon!(
    INFO,
    "info",
    r#"<circle cx="12" cy="12" r="10"/><path d="M12 16v-4M12 8h.01"/>"#
);
icon!(
    WARNING,
    "triangle-alert",
    r#"<path d="m21.73 18-8-14a2 2 0 0 0-3.48 0l-8 14A2 2 0 0 0 4 21h16a2 2 0 0 0 1.73-3"/><path d="M12 9v4M12 17h.01"/>"#
);
icon!(
    ERROR,
    "circle-alert",
    r#"<circle cx="12" cy="12" r="10"/><path d="M12 8v4M12 16h.01"/>"#
);
icon!(
    MUSIC,
    "music",
    r#"<path d="M9 18V5l12-2v13"/><circle cx="6" cy="18" r="3"/><circle cx="18" cy="16" r="3"/>"#
);
icon!(
    TRASH,
    "trash-2",
    r#"<path d="M3 6h18M19 6v14c0 1-1 2-2 2H7c-1 0-2-1-2-2V6M8 6V4c0-1 1-2 2-2h4c1 0 2 1 2 2v2"/>"#
);
icon!(
    PACKAGE,
    "package",
    r#"<path d="M11 21.73a2 2 0 0 0 2 0l7-4A2 2 0 0 0 21 16V8a2 2 0 0 0-1-1.73l-7-4a2 2 0 0 0-2 0l-7 4A2 2 0 0 0 3 8v8a2 2 0 0 0 1 1.73z"/><path d="M12 22V12"/><polyline points="3.29 7 12 12 20.71 7"/><path d="m7.5 4.27 9 5.15"/>"#
);
icon!(
    ORGAN,
    "church",
    r#"<path d="M10 9h4M12 7v5M14 22v-4a2 2 0 0 0-4 0v4"/><path d="M18 22V5.618a1 1 0 0 0-.553-.894l-4.553-2.277a2 2 0 0 0-1.788 0L6.553 4.724A1 1 0 0 0 6 5.618V22"/><path d="m18 7 3.447 1.724a1 1 0 0 1 .553.894V20a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V9.618a1 1 0 0 1 .553-.894L6 7"/>"#
);
icon!(
    GAUGE,
    "gauge",
    r#"<path d="m12 14 4-4"/><path d="M3.34 19a10 10 0 1 1 17.32 0"/>"#
);
icon!(ARROW_UP, "arrow-up", r#"<path d="m5 12 7-7 7 7M12 19V5"/>"#);
icon!(
    ARROW_DOWN,
    "arrow-down",
    r#"<path d="M12 5v14M19 12l-7 7-7-7"/>"#
);
icon!(
    FILE_PLUS,
    "file-plus",
    r#"<path d="M15 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V7Z"/><path d="M14 2v4a2 2 0 0 0 2 2h4M9 15h6M12 18v-6"/>"#
);
icon!(
    AUDIO_FILE,
    "audio-waveform",
    r#"<path d="M2 13a2 2 0 0 0 2-2V7a2 2 0 0 1 4 0v13a2 2 0 0 0 4 0V4a2 2 0 0 1 4 0v13a2 2 0 0 0 4 0v-4a2 2 0 0 1 2-2"/>"#
);
icon!(
    DOT,
    "dot",
    r#"<circle cx="12" cy="12" r="4" fill="currentColor"/>"#
);
