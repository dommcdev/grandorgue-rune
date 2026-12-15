//! GrandOrgue, the virtual pipe organ: the GrandOrgue engine (`libgoengine`) with an interface
//! drawn by Rune.

mod app;
mod engine;
mod icons;
mod midi_dialog;
mod model;
mod names;
mod settings;
mod setup;
mod ui;
mod workspace;

use rune::{AppSpec, Tx, Waker};

use app::State;

fn init() -> State {
    State::new()
}

fn setup(s: &mut State, waker: Waker) {
    s.waker = Some(waker);
}

fn poll(s: &mut State, now: f64, tx: &mut Tx) -> bool {
    let events = s.apply_events(tx);
    let notices = s.expire_notices(now, tx);
    let lights = settings::poll_midi(s, now, tx);
    s.apply_keep_awake(tx);
    events || notices || lights
}

fn main() {
    let mut args: Vec<String> = std::env::args().skip(1).collect();
    if args.iter().any(|a| a == "--version" || a == "-V") {
        println!("grandorgue {}", env!("CARGO_PKG_VERSION"));
        return;
    }
    // -c FILE / --config FILE, as GrandOrgue has: another settings file (also GO_CONFIG)
    if let Some(i) = args.iter().position(|a| a == "-c" || a == "--config") {
        let Some(file) = args.get(i + 1).filter(|f| !f.starts_with('-')) else {
            eprintln!("Expected a settings file after {}", args[i]);
            std::process::exit(2);
        };
        // SAFETY: no other thread runs yet.
        unsafe { std::env::set_var("GO_CONFIG", file) };
        args.drain(i..=i + 1);
    }
    // A development build runs from cargo's target directory: point the engine at the sounds
    // and packages in its build tree unless installed resources sit beside the program.
    let installed = std::env::current_exe()
        .ok()
        .and_then(|exe| Some(exe.parent()?.parent()?.join("share/GrandOrgue")))
        .is_some_and(|dir| dir.is_dir());
    if !installed && std::env::var_os("GO_RESOURCE_DIR").is_none() {
        // SAFETY: no other thread runs yet.
        unsafe { std::env::set_var("GO_RESOURCE_DIR", env!("GO_DEV_RESOURCE_DIR")) };
    }

    let spec = AppSpec {
        min_size: Some((720.0, 480.0)),
        setup: Some(setup),
        poll: Some(poll),
        on_key: Some(ui::on_key),
        ..AppSpec::new("GrandOrgue", (1400.0, 900.0), init, ui::view)
    };
    // Matches the desktop file, so the window gets its icon.
    rune::set_app_id("net.dommcdev.grandorgue");
    // an organ to open, as a file manager passes it (Rune's own flags and values are left alone)
    let open_at_start = args
        .into_iter()
        .find(|a| ui::is_organ_file(std::path::Path::new(a)) && std::path::Path::new(a).is_file());
    // closing the main window quits: stop the engine (it closes audio and saves its settings)
    let app = rune::App::new(spec)
        .compositor(ui::gfx::Gfx::default())
        .on_close_request(|s: &mut State, _| {
            // ask first when the organ's combinations or settings changed
            if s.es.organ.as_ref().is_some_and(|o| o.modified) {
                s.dialog = Some(app::Dialog::Unsaved(app::Then::Quit));
                rune::CloseResponse::Defer
            } else {
                rune::CloseResponse::Close
            }
        })
        .on_close(|s: &mut State, _| s.shutdown());
    let handle = app.handle();
    let start = handle.clone();
    let app = app.on_ready(move |_| {
        let handle = start.clone();
        let open_at_start = open_at_start.clone();
        start.update(move |s: &mut State, tx: &mut Tx| {
            ui::style::add_fonts(tx);
            s.handle = Some(handle);
            s.open_at_start = open_at_start;
            s.start_engine();
        });
    });
    let _ = handle;
    app.run();
}
