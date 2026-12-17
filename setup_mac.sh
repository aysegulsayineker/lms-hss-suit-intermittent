#!/usr/bin/env bash
# One-time setup on macOS (Apple Silicon or Intel). Needs Homebrew.
set -euo pipefail
cd "$(dirname "$0")"
brew install qemu coreutils
brew install --cask gcc-arm-embedded        # arm-none-eabi-gcc + newlib-nano
# Renode (optional, for the nRF52840 model): install the macOS package from
# the Renode GitHub releases page, then make sure `renode` is on PATH.
mkdir -p ../tools
if [ ! -d ../tools/wolfssl ]; then
  git clone --depth 1 --branch v5.9.4-stable https://github.com/wolfSSL/wolfssl ../tools/wolfssl
fi
arm-none-eabi-gcc --version | head -1
qemu-system-arm --version | head -1
echo "OK. Next: ./build_all.sh && ./run_qemu.sh && ./run_reset_qemu.sh"
