#!/bin/bash
# Installs what building GrandOrgue Rune needs on Ubuntu 22.04 or later (CI
# builds the AppImage on 22.04, so it asks for no newer glibc than that, and
# runs the tests on 24.04): the engine's libraries and headers, the Rune
# interface's, and a stable Rust.

set -euo pipefail

sudo apt-get update
sudo DEBIAN_FRONTEND=noninteractive apt-get install -y \
  cmake \
  file \
  g++ \
  libasound2-dev \
  libfftw3-dev \
  libjack-jackd2-dev \
  libudev-dev \
  libwavpack-dev \
  libwayland-dev \
  libxkbcommon-dev \
  libyaml-cpp-dev \
  libzstd-dev \
  ninja-build \
  pkg-config \
  zlib1g-dev

rustup toolchain install stable --profile minimal
rustup default stable
