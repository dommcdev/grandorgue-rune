[![Build](https://github.com/dommcdev/grandorgue-rune/actions/workflows/build.yml/badge.svg)](https://github.com/dommcdev/grandorgue-rune/actions/workflows/build.yml)

# GrandOrgue Rune

[GrandOrgue](https://github.com/GrandOrgue/grandorgue), the sample-based pipe
organ simulator, with a new interface drawn by
[Rune](https://github.com/anomalyco/rune) in place of wxWidgets. The sound
engine, organ formats, settings and organ library are GrandOrgue's own;
Rune saves plain-text INI settings in `~/.config/grandorgue-rune/grandorgue.conf`,
data in `~/.local/share/grandorgue-rune/` and samples in `~/.cache/grandorgue-rune/`
(respecting XDG overrides). To carry over a library, pass a **copy** of your old
`GrandOrgueConfig` with `-c FILE` or `GO_CONFIG`. Rune reads compressed files
and saves them as plain text, retaining their existing folder paths.

- **One window, docked tabs.** Organ panels, the settings, the organ library,
  the stops, the MIDI objects and the log open as tabs that split side by side
  or one above the other, as in an editor. Any tab can move out into a window
  of its own and back. Use Panels to open organ panels, stops and MIDI assignments.
- **What you need while playing, always in view.** Volume with level meters
  and clip lights, transpose, temperament and the combination memory sit in
  the toolbar, beside two lights that say whether sound and keyboards work;
  each opens its settings.
- **Settings a newcomer can follow.** The Settings tab has its own sidebar
  for Audio output, MIDI keyboards, Organ sound and General. In narrow panes
  the categories move above the controls. Less common options wait under Advanced, and
  the search knows other words for things ("lag", "crackling", "RAM"). Pick an
  output from a short list (JACK is recommended when it is running and set to
  match it), a speed (Fastest, Fast, Balanced or Safe, in milliseconds), and the
  keyboard for each manual by pressing one of its keys. Problems come with a
  button that fixes them.
- **JACK without the fiddling.** On PipeWire, GrandOrgue asks for the speed
  you choose (Fastest is 128 samples) while it is open, as `PIPEWIRE_LATENCY`
  in a launcher would; with a JACK server it plays at the server's block size
  instead of refusing to start. It connects its outputs to the default output
  by itself, and keeps the screen awake while it is open (both can be turned
  off).
- **First-run setup.** Choose your organs folder (default `~/Organs`),
  audio output and keyboard, then check the setup. Change the folder later
  in Settings → General. Run it again from the menu.
- **Hauptwerk organs.** Unencrypted Hauptwerk organ definitions
  (`.Organ_Hauptwerk_xml`) open directly, converted as they load (a C++ port of
  [OdfEdit](https://github.com/GrandOrgue/OdfEdit)'s converter).
- **Runs on any x86_64 Linux.** The AppImage carries the engine with
  wxWidgets linked in, and loads JACK from the system at run time, so it works
  with jackd or PipeWire, or without JACK at all.

## Install

```sh
curl -fsSL https://raw.githubusercontent.com/dommcdev/grandorgue-rune/main/install.sh | bash
```

This puts the AppImage at `~/.local/bin/grandorgue-rune` with a launcher,
icon and file types. Run it again to update; `GRANDORGUE_VERSION=v0.2.0`
installs a particular release, and `bash -s -- --uninstall` removes it (organs
and settings stay). Or download `GrandOrgue_Rune-x86_64.AppImage` from the
[releases](https://github.com/dommcdev/grandorgue-rune/releases) and run it.

## Build from source

You need CMake, a C++20 compiler, a stable Rust, wxWidgets 3.2 (only its
base library) and the engine's libraries: ALSA, FFTW, JACK headers, udev,
WavPack, yaml-cpp, zlib and zstd. On Ubuntu,
`build-scripts/for-linux/prepare-rune-ubuntu.sh` installs them.

```sh
git clone --recursive https://github.com/dommcdev/grandorgue-rune
cd grandorgue-rune/app
cargo run --release            # builds the engine with CMake first
cargo run --release -- my.organ
```

The engine always builds optimised, into `app/target/engine`. The engine's
own tests: configure with `-DGO_BUILD_TESTING=ON` and run `bin/GOTestExe`.
`build-scripts/for-linux/build-appimage.sh` makes the AppImage.

Releases: `bun scripts/release.ts 0.2.0` tags and publishes one; the Release
workflow attaches the AppImage.

## License

GrandOrgue is GPL-2.0-or-later. The bundled zita-convolver and the Hauptwerk
converter (`src/grandorgue/loader/hauptwerk`, ported from OdfEdit) are
GPL-3.0-or-later, so the program as built is distributed under the GPL 3.0 or
later. pugixml, stb_image and nlohmann/json are MIT.

Upstream GrandOrgue: [repository](https://github.com/GrandOrgue/grandorgue),
[discussions](https://github.com/GrandOrgue/grandorgue/discussions).
