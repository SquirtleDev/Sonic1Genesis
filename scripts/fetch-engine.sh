#!/bin/sh
# Fetch the pinned Genesis engine + Sonic 1 title sources.
# No ROM is downloaded or needed: the iOS build is interpreter-only
# (GENESIS_EXECUTION_PROFILE=lle + src/sonic_dispatch_stub.c), and the
# player imports their own REV00 ROM on device.
# Engine/title code is PolyForm Noncommercial (see upstream LICENSE.md);
# it is fetched at build time, never vendored into this MIT repo.
set -eu
DEST="${1:-engine}"
TITLE_REPO="https://github.com/mstan/SonicTheHedgehogRecomp.git"
TITLE_PIN="f17bba28ab74f962a76bc210cc1152b0c2d27614"
if [ ! -d "$DEST/.git" ]; then
  git clone --filter=blob:none "$TITLE_REPO" "$DEST"
fi
git -C "$DEST" fetch --depth 1 origin "$TITLE_PIN"
git -C "$DEST" checkout --detach "$TITLE_PIN"
# Submodules: engine, recomp-ui, s1disasm, then engine cores.
# SDL2 is cloned shallow separately (full history is huge).
git -C "$DEST" submodule update --init --depth 1 segagenesisrecomp recomp-ui game/s1disasm
git -C "$DEST/segagenesisrecomp" submodule update --init --depth 1 \
  external/m68k-recomp-core external/z80-recomp-core external/rbengine \
  external/recomp-net external/shared-cores/recomp-audio-core \
  external/shared-cores/recomp-compression-core \
  external/shared-cores/recomp-diagnostics-core \
  external/shared-cores/recomp-input-core \
  external/shared-cores/recomp-mod-core \
  external/shared-cores/recomp-persistence-core \
  external/shared-cores/recomp-presentation-core \
  external/shared-cores/sega-psg-core
git -C "$DEST/segagenesisrecomp" submodule update --init --depth 1 external/SDL2
echo "engine ready: $DEST (title $TITLE_PIN)"
