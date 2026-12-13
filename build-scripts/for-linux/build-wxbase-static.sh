#!/bin/bash
# Builds wxBase (wxWidgets without its GUI) as static, position-independent
# libraries into $1, for an engine that carries wxWidgets inside it and so
# runs on any Linux whatever wxWidgets it has, if any.
#
#   build-wxbase-static.sh /opt/wxbase [version]
#
# Then configure the engine with
#   -DwxWidgets_CONFIG_EXECUTABLE=/opt/wxbase/bin/wx-config

set -euo pipefail

prefix="$1"
version="${2:-3.2.12}"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

curl -fsSL "https://github.com/wxWidgets/wxWidgets/releases/download/v$version/wxWidgets-$version.tar.bz2" \
  | tar xj -C "$work"
cd "$work/wxWidgets-$version"

./configure \
  --prefix="$prefix" \
  --disable-gui \
  --disable-shared \
  --enable-unicode \
  --disable-secretstore \
  --disable-webrequest \
  --disable-tests \
  --without-libcurl \
  --with-regex=builtin \
  --with-zlib=sys \
  --with-expat=builtin \
  CFLAGS="-fPIC -O2" \
  CXXFLAGS="-fPIC -O2"
make -j"$(nproc)"
make install
# The engine's panel model uses wxRect, wxSize and wxPoint, whose inline code
# needs no GUI library; a GUI-less install leaves their header out.
cp include/wx/gdicmn.h "$prefix/include/wx-${version%.*}/wx/"
