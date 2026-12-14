//! Device names as people know them. GrandOrgue names a device after the audio or MIDI system
//! it is reached through, and each system spells it its own way: one keyboard can be
//! "alsa: Keystation 61 MK3(USB MIDI)" and "jack: Midi-Bridge:Keystation 61 MK3(USB MIDI)
//! (capture)", and an ALSA port can be named after its port alone ("alsa: out") while its
//! physical name holds its client ("alsa: go-test-keys:out 128:0").

/// A name without the system that reaches it, PipeWire's bridge, the direction and ALSA's
/// address; "client:port" becomes the port when the port repeats the client
/// ("Midi Through:Midi Through Port-0" → "Midi Through Port-0").
pub fn clean(name: &str) -> String {
    let mut s = name.trim();
    // "alsa: ", "jack: ", "winmm: ", ...
    if let Some((system, rest)) = s.split_once(": ") {
        if !system.contains(' ') && system.len() <= 12 {
            s = rest;
        }
    }
    s = s.strip_prefix("Midi-Bridge:").unwrap_or(s);
    for suffix in [" (capture)", " (playback)"] {
        s = s.strip_suffix(suffix).unwrap_or(s);
    }
    // ALSA's "client:port" address at the end ("24:0")
    let mut s = s.trim().to_owned();
    if let Some((rest, address)) = s.rsplit_once(' ') {
        let is_address = address.split_once(':').is_some_and(|(a, b)| {
            !a.is_empty()
                && !b.is_empty()
                && a.chars().all(|c| c.is_ascii_digit())
                && b.chars().all(|c| c.is_ascii_digit())
        });
        if is_address {
            s = rest.trim().to_owned();
        }
    }
    if let Some((client, port)) = s.split_once(':') {
        let (client, port) = (client.trim(), port.trim());
        if !client.is_empty() && port.starts_with(client) {
            return port.to_owned();
        }
    }
    s
}

fn alnum(s: &str) -> String {
    s.chars()
        .filter(|c| c.is_alphanumeric())
        .flat_map(|c| c.to_lowercase())
        .collect()
}

/// The keys a port is known by: two ports with a key in common are one device.
pub fn keys(logical: &str, physical: &str) -> Vec<String> {
    let mut keys = vec![alnum(&clean(logical)), alnum(&clean(physical))];
    keys.retain(|k| k.len() > 3);
    keys.dedup();
    keys
}

/// A short name to show: the device without its system and port ("Keystation 61 MK3").
pub fn short_name(name: &str) -> String {
    let key = clean(name);
    let key = match port_of(&key) {
        Some((device, _)) => device,
        None => key,
    };
    // JACK's and ALSA's "client:port", where the port only says which way MIDI flows
    match key.rsplit_once(':') {
        Some((client, port))
            if !client.trim().is_empty()
                && [
                    "out", "in", "output", "input", "midi_out", "midi_in", "capture", "playback",
                ]
                .contains(&port.trim().to_ascii_lowercase().as_str()) =>
        {
            client.trim().to_owned()
        }
        _ => key,
    }
}

/// The name to show for a port known by two names: the more telling one.
pub fn display(logical: &str, physical: &str) -> String {
    let a = short_name(logical);
    let b = short_name(physical);
    if b.len() > a.len() {
        b
    } else {
        a
    }
}

/// The devices among some port names, each once, by the names people know: the keyboards
/// that are on, for the toolbar and the setup.
pub fn distinct_devices(names: &[String]) -> Vec<String> {
    let mut seen: Vec<Vec<String>> = Vec::new();
    let mut out = Vec::new();
    for n in names {
        if is_virtual(n) || !is_main_port(n) {
            continue;
        }
        let k = keys(n, n);
        if seen.iter().any(|s| s.iter().any(|x| k.contains(x))) {
            continue;
        }
        seen.push(k);
        out.push(short_name(n));
    }
    out
}

/// The port of a device with several ("Transport" of "Keystation 61 MK3(Transport)").
pub fn port_label(name: &str) -> Option<String> {
    port_of(&clean(name)).map(|(_, port)| port)
}

fn port_of(key: &str) -> Option<(String, String)> {
    let open = key.rfind('(')?;
    let port = key[open + 1..].strip_suffix(')')?;
    let device = key[..open].trim();
    (!device.is_empty() && !port.is_empty()).then(|| (device.to_owned(), port.to_owned()))
}

/// A software port that only passes MIDI along (ALSA's "Midi Through").
pub fn is_virtual(name: &str) -> bool {
    alnum(name).contains("midithrough")
}

/// The main port of a keyboard, as opposed to its transport or DAW control port.
pub fn is_main_port(name: &str) -> bool {
    match port_label(name) {
        None => true,
        Some(port) => {
            let p = port.to_ascii_lowercase();
            p.contains("midi") || p.contains("usb") || p.contains("keyboard")
        }
    }
}

/// What an audio device is, in a word or two, for the status in the toolbar.
pub fn audio_short(name: &str) -> String {
    let lower = name.to_ascii_lowercase();
    if name.is_empty() || lower.contains("default") {
        "System audio".into()
    } else if lower.starts_with("jack: native") || lower == "jack" {
        "JACK".into()
    } else {
        // "RtAudio: alsa: HD-Audio Generic (ALC897 Analog)" -> "HD-Audio Generic (ALC897 Analog)"
        name.rsplit(": ").next().unwrap_or(name).to_owned()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn same(a: (&str, &str), b: (&str, &str)) -> bool {
        let ka = keys(a.0, a.1);
        keys(b.0, b.1).iter().any(|k| ka.contains(k))
    }

    #[test]
    fn one_keyboard_is_one_device_whatever_system_reaches_it() {
        let alsa = (
            "alsa: Keystation 61 MK3(USB MIDI)",
            "alsa: Keystation 61 MK3(USB MIDI)",
        );
        let jack = (
            "jack: Midi-Bridge:Keystation 61 MK3(USB MIDI) (capture)",
            "jack: Midi-Bridge:Keystation 61 MK3(USB MIDI) (capture)",
        );
        assert!(same(alsa, jack));
        assert_eq!(display(jack.0, jack.1), "Keystation 61 MK3");
        assert_eq!(port_label(alsa.0).as_deref(), Some("USB MIDI"));
    }

    #[test]
    fn ports_named_differently_by_alsa_and_pipewire_are_matched() {
        // as GrandOrgue lists them, logical then physical
        let alsa = ("alsa: out", "alsa: go-test-keys:out 128:0");
        let jack = (
            "jack: Midi-Bridge:go-test-keys:out (capture)",
            "jack: Midi-Bridge:go-test-keys:out (capture)",
        );
        assert!(same(alsa, jack));
        assert_eq!(display(alsa.0, alsa.1), "go-test-keys");
        let through_alsa = (
            "alsa: Midi Through Port-0",
            "alsa: Midi Through:Midi Through Port-0 14:0",
        );
        let through_jack = (
            "jack: Midi-Bridge:Midi Through: Port-0 (capture)",
            "jack: Midi-Bridge:Midi Through: Port-0 (capture)",
        );
        assert!(same(through_alsa, through_jack));
        assert!(!same(alsa, through_alsa));
    }

    #[test]
    fn ports_and_virtual_devices_are_told_apart() {
        assert!(is_main_port("alsa: Keystation 61 MK3(USB MIDI)"));
        assert!(!is_main_port("alsa: Keystation 61 MK3(Transport)"));
        assert!(is_virtual("alsa: Midi Through Port-0"));
        assert!(is_virtual(
            "jack: Midi-Bridge:Midi Through: Port-0 (capture)"
        ));
        assert!(!is_virtual("jack: BLE MIDI 1:out"));
        assert_eq!(short_name("jack: BLE MIDI 1:out"), "BLE MIDI 1");
    }

    #[test]
    fn audio_devices_have_short_names() {
        assert_eq!(audio_short("Jack: Native Output"), "JACK");
        assert_eq!(audio_short(""), "System audio");
        assert_eq!(
            audio_short("RtAudio: alsa: Default ALSA Device"),
            "System audio"
        );
        assert_eq!(
            audio_short("RtAudio: alsa: HD-Audio Generic (ALC897 Analog)"),
            "HD-Audio Generic (ALC897 Analog)"
        );
    }
}
