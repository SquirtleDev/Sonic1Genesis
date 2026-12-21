# Sonic the Hedgehog — Sega Genesis iOS Port

A native iOS port shell for **Sonic the Hedgehog** (Sega Genesis / Mega
Drive, 1991), built the same way as the SNES ports: bring your own ROM,
touch controls that never cover or stretch the game, cheat/settings
menus, a fresh-every-boot log, and unsigned IPAs published to GitHub
Releases.

> **This repository contains no ROM and no ROM-derived code.** You must
> supply your own legally obtained copy of the game.

## Download

Grab the latest unsigned `Sonic1Genesis.ipa` from
[Releases](https://github.com/SquirtleDev/Sonic1Genesis/releases),
sign/install it with your own method, launch it, and import your ROM
on first launch. No ROM is included in the IPA.

## Required ROM

Exactly one revision is accepted, verified by content on import:

| Field | Value |
|---|---|
| Game | Sonic the Hedgehog |
| Region / revision | USA/Europe, **REV00** |
| Size | 524,288 bytes (512 KiB) |
| CRC32 | `f9394e97` |
| SHA-256 | `46160baa06362c711c9f1a5017cb7371026444936c8af5e93a78996cf32ff2a6` |
| Header | `GM 00001009-00`, regions `JUE`, Apr 1991 |
| Extensions | `.md`, `.bin`, `.gen` |

A wrong revision is rejected on screen with the expected CRC instead
of booting to a black screen. With no ROM imported the app shows an
explicit **NO ROM** screen; tap it to open the document picker. A ROM
dropped into the app's Documents folder via Files is picked up on the
next launch.

## Status — read this first

**Engine gameplay verified on Linux (interpreter-only); iOS engine
link not device-tested yet.** The pinned `segagenesisrecomp` engine +
Sonic 1 title were built on Linux with
`GENESIS_EXECUTION_PROFILE=lle` and run headlessly with the supplied
REV00 ROM: title → Green Hill Zone gameplay, 100% interpreted
(68K native share 0%, ~24.7M guest instructions), screenshot captured.
Relinking with this repo's empty `src/sonic_dispatch_stub.c` in place
of all recompiler-generated code produced the same Green Hill
gameplay — so CI needs no ROM and no ROM-derived code; the imported
ROM is interpreted on device, same model as the SNES ports.
`scripts/fetch-engine.sh` fetches the pinned engine/title at build
time (PolyForm Noncommercial upstream, never vendored here).
What exists and is tested today:

- Transparent overlay controls over an exact 4:3, full-height,
  never-stretched game picture (Genesis renders 320×224; sidebars
  would be too small on a phone, so controls overlay the edges).
- Genesis 3-button layout: D-pad (tilts toward the pressed direction),
  A/B/C arc, START, CHEAT and SET top buttons.
- Press sink/darken animation, swipe-between-buttons (default on,
  toggle in settings), button haptics, nearest-center hit testing so
  one tap fires once.
- CHEAT popup and SET popup split across both sides with BACK on both
  sides closing to controls only.
- Settings: panel style **White / Dark / None**, opacity, swipe
  toggle, haptics toggle, drag-to-position layout editor with
  DONE/RESET. Settings persist.
- ROM import with exact REV00 identity check (size + header + CRC32).
- `GENESIS.log` in Documents, truncated and rewritten every boot,
  flushed stage lines so the last line shows where it died.
- App version **1.0** (the actual game revision, REV00); build number
  increments per CI run. Bundle ID `com.sonic1.genesis`.
- App icon: user-chosen cover option 4 (running key art + title), clean square, embedded in `ios/make_icon.py`.

What does **not** work yet: the engine is not yet linked into the
iOS app bundle (SDL2 iOS build + launcher/OpenGL exclusion + overlay
input/present hooks are the remaining wiring), so the current IPA is
still the shell. Linux gameplay above is real engine output, not a
mock; iOS gameplay is not claimed until a device test passes.

## Controls

| Control | Action |
|---|---|
| D-pad | Move (diagonals supported) |
| A / B / C | Genesis A / B / C (jump / spin) |
| START | Start / pause |
| CHEAT | Cheat popup |
| SET | Settings popup |

## Cheats

Only built-in title-screen codes, cross-checked against two sources,
auto-input like entering them by hand. You must be on the title screen
first. No RAM-poke cheats are claimed.

| Cheat | Sequence |
|---|---|
| LEVEL SELECT | Up, Down, Left, Right, hold A + Start |
| DEBUG MODE | C, C, Up, Down, Left, Right, hold A + Start, keep A held until Sonic appears |

## Building

CI builds the unsigned IPA and publishes it to Releases automatically
(workflow **Build Genesis IPA**, manual dispatch). The workflow file
is uploaded by the repo owner to `.github/workflows/`.

Local shell test (Linux/macOS):

```sh
cmake -S . -B build && cmake --build build
./build/test_shell /tmp/sonic-docs /path/to/your/sonic1.md
```

## Layout

```
src/sonic_shell.*   overlay controls, menus, ROM check, GENESIS.log
src/sonic_dispatch_stub.c  empty dispatch for interpreter-only CI
src/sonic_layout_stub.c    RAM layout from upstream game.toml
scripts/fetch-engine.sh    pinned engine/title fetch (no ROM)
src/sonic_font.h    Noto Sans Display ExtraBold glyph atlas (font 4)
ios/main.m          UIKit app: framebuffer, touch, document import
ios/make_icon.py    cover-4 icon generator (embedded base64)
tests/test_shell.c  Linux shell tests + controls screenshot
```

## License

MIT for this repository's code (see LICENSE). Sonic the Hedgehog is a
trademark of Sega. Unofficial fan project, not affiliated with Sega.
