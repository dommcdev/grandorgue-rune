//! Builds the GrandOrgue engine (the C++ in ../src, as libgoengine.so) with CMake and links it.
//!
//! The engine always builds optimised (Release): the sound engine can't keep up with an organ
//! otherwise, whatever the profile of the interface. It builds once into
//! `<target dir>/engine` for every profile. Set `GO_ENGINE_BUILD_DIR` to use an engine already
//! built there instead (CI builds it in a step of its own).

use std::env;
use std::path::{Path, PathBuf};
use std::process::Command;

fn run(cmd: &mut Command) {
    let status = cmd
        .status()
        .unwrap_or_else(|e| panic!("could not run {cmd:?}: {e}"));
    assert!(status.success(), "{cmd:?} failed");
}

fn main() {
    let app = PathBuf::from(env::var("CARGO_MANIFEST_DIR").unwrap());
    let root = app.parent().unwrap().to_path_buf();

    for dir in [
        "src",
        "ext",
        "cmake",
        "sounds",
        "packages",
        "CMakeLists.txt",
        "version.txt",
    ] {
        println!("cargo:rerun-if-changed={}", root.join(dir).display());
    }
    println!("cargo:rerun-if-env-changed=GO_ENGINE_BUILD_DIR");

    let build = match env::var_os("GO_ENGINE_BUILD_DIR") {
        Some(dir) => PathBuf::from(dir),
        None => {
            // OUT_DIR is <target>/<profile>/build/grandorgue-<hash>/out (or .../grandorgue/<hash>/out)
            let out = PathBuf::from(env::var("OUT_DIR").unwrap());
            let target = out
                .ancestors()
                .find(|a| a.file_name().is_some_and(|n| n == "build"))
                .and_then(|build| build.parent()?.parent())
                .unwrap_or(&out)
                .to_path_buf();
            let build = target.join("engine");

            build_engine(&root, &build);
            build
        }
    };
    let lib = build.join("lib");
    let resources = build.join("share").join("GrandOrgue");

    println!("cargo:rustc-link-search=native={}", lib.display());
    println!("cargo:rustc-link-lib=dylib=goengine");
    // Installed: lib/ beside bin/. In development: the engine's build tree.
    println!("cargo:rustc-link-arg=-Wl,-rpath,$ORIGIN/../lib");
    println!("cargo:rustc-link-arg=-Wl,-rpath,{}", lib.display());
    println!(
        "cargo:rustc-env=GO_DEV_RESOURCE_DIR={}",
        resources.display()
    );
}

fn build_engine(root: &Path, build: &Path) {
    let jobs = std::thread::available_parallelism().map_or(4, |n| n.get());

    if !build.join("CMakeCache.txt").exists() {
        let generator = if Command::new("ninja").arg("--version").output().is_ok() {
            "Ninja"
        } else {
            "Unix Makefiles"
        };

        run(Command::new("cmake")
            .arg("-S")
            .arg(root)
            .arg("-B")
            .arg(build)
            .args([
                "-G",
                generator,
                "-DCMAKE_BUILD_TYPE=Release",
                "-DGO_BUILD_TESTING=OFF",
            ]));
    }
    run(Command::new("cmake").arg("--build").arg(build).args([
        "--target",
        "goengine",
        "sounds",
        "packages",
        "--parallel",
        &jobs.to_string(),
    ]));
}
