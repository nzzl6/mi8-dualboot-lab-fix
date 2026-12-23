#!/usr/bin/env bash
set -euo pipefail
sudo apt update
sudo apt install -y git curl ca-certificates build-essential clang lld llvm llvm-21 clang-21 lld-21 \
  python3 python3-venv perl xz-utils flex bison m4 acpica-tools nasm gettext bc rsync \
  device-tree-compiler gcc-aarch64-linux-gnu g++-aarch64-linux-gnu binutils-aarch64-linux-gnu \
  uuid-dev zlib1g-dev libssl-dev 7zip meson ninja-build autoconf automake cmake zip unzip file util-linux
