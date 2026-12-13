#!/bin/bash
# Builds GrandOrgue Rune as an AppImage, build/appimage/GrandOrgue_Rune-x86_64.AppImage:
# the Rune program, the engine (libgoengine and the GrandOrgue libraries), the
# sounds and demo organ, and the libraries a system may lack. JACK, ALSA, the
# graphics drivers and glibc come from the system the AppImage runs on.
#
#   build-appimage.sh [extra CMake arguments for the engine]
#
# For a portable AppImage, link wxBase statically (build-wxbase-static.sh)
# and pass -DwxWidgets_CONFIG_EXECUTABLE=<prefix>/bin/wx-config.

set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
out="${OUT_DIR:-$root/build/appimage}"
engine="$out/engine"
appdir="$out/AppDir"
tools="$out/tools"
id=net.dommcdev.grandorgue
name=GrandOrgue_Rune-x86_64.AppImage

mkdir -p "$engine" "$tools"

generator=()
command -v ninja >/dev/null && generator=(-G Ninja)
cmake -S "$root" -B "$engine" "${generator[@]}" \
  -DCMAKE_BUILD_TYPE=Release -DGO_BUILD_TESTING=OFF -DGO_SPLIT_DEBUG_SYMBOLS=OFF "$@"
cmake --build "$engine" --target goengine sounds packages --parallel "$(nproc)"
(cd "$root/app" && GO_ENGINE_BUILD_DIR="$engine" cargo build --release --locked)

rm -rf "$appdir"
install -Dm755 "$root/app/target/release/grandorgue" "$appdir/usr/bin/grandorgue-rune"
mkdir -p "$appdir/usr/lib" "$appdir/usr/share"
cp -a "$engine/lib/." "$appdir/usr/lib/"
cp -a "$engine/share/GrandOrgue" "$appdir/usr/share/"
install -Dm644 "$root/app/linux/$id.desktop" "$appdir/usr/share/applications/$id.desktop"
install -Dm644 "$root/resources/GrandOrgue.svg" "$appdir/usr/share/icons/hicolor/scalable/apps/$id.svg"
install -Dm644 "$root/app/linux/$id.xml" "$appdir/usr/share/mime/packages/$id.xml"
install -Dm644 "$root/LICENSE" "$appdir/usr/share/doc/grandorgue-rune/LICENSE"

fetch() {
  [[ -x "$tools/$1" ]] || { curl -fsSL -o "$tools/$1" "$2" && chmod +x "$tools/$1"; }
}
fetch linuxdeploy https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
fetch appimagetool https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage

# Copy in the libraries the program and the engine need that aren't on every
# system (linuxdeploy leaves out glibc, ALSA, the graphics stack and the like),
# and make the AppRun entry point.
export APPIMAGE_EXTRACT_AND_RUN=1
deps=()
for lib in "$appdir"/usr/lib/*.so*; do
  [[ -L "$lib" ]] || deps+=(--deploy-deps-only "$lib")
done
"$tools/linuxdeploy" --appdir "$appdir" \
  --executable "$appdir/usr/bin/grandorgue-rune" \
  "${deps[@]}" \
  --desktop-file "$appdir/usr/share/applications/$id.desktop" \
  --icon-file "$appdir/usr/share/icons/hicolor/scalable/apps/$id.svg"

# The static AppImage runtime needs no libfuse2 on the system.
ARCH=x86_64 "$tools/appimagetool" --no-appstream "$appdir" "$out/$name"
echo "Built $out/$name"
