#!/usr/bin/env bash
# Installs GrandOrgue Rune for the current user (Linux x86_64):
#
#   curl -fsSL https://raw.githubusercontent.com/dommcdev/grandorgue-rune/main/install.sh | bash
#
# Run it again to update. GRANDORGUE_VERSION=v0.2.0 installs a specific
# release, PREFIX changes where it goes (default ~/.local), and
# `bash -s -- --uninstall` removes it (your organs and settings stay).
set -euo pipefail

repo=dommcdev/grandorgue-rune
id=net.dommcdev.grandorgue
prefix="${PREFIX:-$HOME/.local}"
files=(
  share/applications/$id.desktop
  share/icons/hicolor/scalable/apps/$id.svg
  share/mime/packages/$id.xml
)

refresh() {
  if command -v update-mime-database >/dev/null; then update-mime-database "$prefix/share/mime" || true; fi
  if command -v update-desktop-database >/dev/null; then update-desktop-database -q "$prefix/share/applications" || true; fi
  touch "$prefix/share/icons/hicolor" 2>/dev/null || true
}

if [[ "${1:-}" == "--uninstall" ]]; then
  rm -f "$prefix/bin/grandorgue-rune"
  for f in "${files[@]}"; do rm -f "$prefix/$f"; done
  refresh
  echo "Removed GrandOrgue Rune from $prefix."
  exit 0
fi

if [[ "$(uname -s)" != Linux || "$(uname -m)" != x86_64 ]]; then
  echo "GrandOrgue Rune release builds are Linux x86_64 only. Build from source instead." >&2
  exit 1
fi

if [[ -n "${GRANDORGUE_VERSION:-}" ]]; then
  url="https://github.com/$repo/releases/download/$GRANDORGUE_VERSION/GrandOrgue_Rune-x86_64.AppImage"
else
  url="https://github.com/$repo/releases/latest/download/GrandOrgue_Rune-x86_64.AppImage"
fi

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
echo "Downloading $url"
curl -fL --progress-bar -o "$tmp/app" "$url"
chmod +x "$tmp/app"

# The launcher, icon and file types come from inside the AppImage.
(cd "$tmp" && for f in "${files[@]}"; do ./app --appimage-extract "usr/$f" >/dev/null; done)

install -Dm755 "$tmp/app" "$prefix/bin/grandorgue-rune"
for f in "${files[@]}"; do install -Dm644 "$tmp/squashfs-root/usr/$f" "$prefix/$f"; done
# Launchers often don't have ~/.local/bin on PATH, so point Exec at the program.
sed -i "s|^Exec=grandorgue-rune |Exec=\"$prefix/bin/grandorgue-rune\" |" "$prefix/share/applications/$id.desktop"
refresh

echo "Installed GrandOrgue Rune to $prefix/bin/grandorgue-rune."
case ":$PATH:" in
  *":$prefix/bin:"*) ;;
  *) echo "Add $prefix/bin to your PATH to run \`grandorgue-rune\` from a terminal." ;;
esac
