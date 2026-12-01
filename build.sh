#!/usr/bin/env bash
# Build a Digitone mk1 OS 1.44 firmware with the Multitrack Sequencer.
#
#   ./build.sh /path/to/Digitone_and_Digitone_Keys_OS1.44.syx [output.syx]
#
# The Multitrack Sequencer is Drum Mode plus the patches in patches/. This script fetches Drum Mode at
# a fixed commit (into .cache/drum-mode), applies the patches, and runs Drum Mode's own build.
# Needs: git, python3, and an m68k cross toolchain (m68k-elf-gcc or m68k-linux-gnu-gcc).
# The stock OS file is yours; it is never copied into this repo.
set -euo pipefail

DRUMMODE_REPO="https://github.com/morriess/Digitone-Drum-Mode.git"
DRUMMODE_COMMIT="3a11242d1985a3ec9ec8fb400aa25aee28879400"   # Drum Mode 0.11.0 + Modwerk base patches

here="$(cd "$(dirname "$0")" && pwd)"
stock="${1:?usage: ./build.sh /path/to/Digitone_and_Digitone_Keys_OS1.44.syx [output.syx]}"
stock="$(cd "$(dirname "$stock")" && pwd)/$(basename "$stock")"
out="${2:-$here/out/Digitone_OS1.44_Multitrack.syx}"
mkdir -p "$(dirname "$out")"
out="$(cd "$(dirname "$out")" && pwd)/$(basename "$out")"

dm="$here/.cache/drum-mode"
if [ ! -d "$dm/.git" ]; then
    git clone --quiet "$DRUMMODE_REPO" "$dm"
fi
git -C "$dm" fetch --quiet origin "$DRUMMODE_COMMIT" 2>/dev/null || true
# A clean Drum Mode at the pinned commit, then the patches in order. (Its .cache, elekloader, is kept.)
git -C "$dm" checkout --quiet --force "$DRUMMODE_COMMIT"
git -C "$dm" clean --quiet -fd -e .cache -e out
for p in "$here"/patches/*.patch; do
    git -C "$dm" apply --whitespace=nowarn "$p"
done

"$dm/build.sh" "$stock" "$out"
