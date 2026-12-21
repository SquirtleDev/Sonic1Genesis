# Sonic the Hedgehog — Sega Genesis iOS Port

A native iOS port for **Sonic the Hedgehog** (Sega Genesis / Mega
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
explicit **NO ROM** screen; tap it to open the document picker. The
picker copies the selected file into the app's **Inbox** folder
(`Documents/Inbox`, viewable in Files > On My iPhone > Sonic 1 >
Inbox) and imports from there — it never opens the picked file in
place, which fixes the picker not responding when hitting Open. A ROM
dropped into Documents or Documents/Inbox via Files is picked up on
the next launch.

## Status — read this first

**Engine now linked into the iOS app; device test pending.**
The CI build assembles the pinned engine + Sonic title + SDL2 (static,
iOS) + this repo's touch overlay into one playable app
(`ios/sonic_overlay.m` + `scripts/patch-engine-ios.py` hooks:
touch in, overlay drawn before present, pad mask OR'd into the
runner). **Engine gameplay verified on Linux (interpreter-only);
iOS gameplay not claimed until a device test passes.** The pinned `segagenesisrecomp` engine +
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

- Controls live in the black side bars (162pt each on iPhone
  landscape) beside an exact 4:3, full-height, no-stretch game rect:
  D-pad + CHEAT in the left bar, A/B/C arc + START + SET in the
  right bar, menus split across both bars. Nothing overlays the game;
  layout-editor drags are clamped inside the bars.
- Genesis 3-button pad, SNES-port shell, approved 3D preview applied:
  solid-color sidebar shell (no gradient), charcoal D-pad cross in a
  circular dish (tilts toward the pressed direction, no highlight
  line splitting it), short real A/B/C buttons with socket + side
  wall + domed top in the rising arc (no overlap, no underline),
  light angled START pill with tilted START text + tilted soft
  shadow, CHEAT/SET pills with broad gloss shine.
- Press sink/darken animation, swipe-between-buttons (default on,
  toggle in settings), button haptics, nearest-center hit testing so
  one tap fires once.
- CHEAT popup and SET popup split across both sides with BACK on both
  sides closing to controls only.
- Settings about the same as the SNES ports: **BTN HAPTIC**,
  sidebar **White / Dark / None** (Dark default), **PAD STYLE
  Genesis / Mega Drive** (color only), **OPACITY** slider,
  **CRT** on/off (scanlines over the game rect toggle live; the
  engine `GENESIS_SCREEN=crt` present-time color model is set from
  the same setting at boot, so that part applies next launch),
  **SWIPE BTNS** (default on), **EDIT LAYOUT** drag editor with
  DONE/RESET and dashed group outlines. Settings persist. No hit
  haptics (no verified hit address) — nothing fake.
- ROM import with exact REV00 identity check (size + header + CRC32),
  copy-to-Inbox picker import (`Documents/Inbox`, viewable in Files).
- `GENESIS.log` in Documents, truncated and rewritten every boot,
  flushed stage lines so the last line shows where it died.
- App version **1.0** (the actual game revision, REV00); build number
  increments per CI run. Bundle ID `com.sonic1.genesis`.
- App icon: user-chosen cover option 4 (running key art + title), clean square, embedded in `ios/make_icon.py`.

The same assembly (patched runner + title + stubs + overlay hooks)
was built and run on Linux headlessly: title → Green Hill Zone,
overlay drawing every frame, authentic 4:3 window (first boot seeds
`settings.ini` fullscreen + widescreen off; the title otherwise
defaults to widescreen "fit"). Stock Z80 sound driver is interpreted;
the clone-driver sound mod and desktop recomp-ui launcher are not
included. If the iOS build crashes or black-screens, send
`GENESIS.log` from Files > On My iPhone > Sonic 1.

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
| DEBUG MODE | Up, C, Down, C, Left, C, Right, C, hold A + Start, keep A held until Sonic appears |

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
src/sonic_shell.*   sidebar controls, menus, ROM check, GENESIS.log
src/sonic_dispatch_stub.c  empty dispatch for interpreter-only CI
src/sonic_layout_stub.c    RAM layout from upstream game.toml
scripts/fetch-engine.sh    pinned engine/title fetch (no ROM)
scripts/patch-engine-ios.py  overlay hooks into fetched runner
ios/sonic_overlay.m   SDL2main entry, ROM import, overlay hooks
src/sonic_font.h    Noto Sans Display ExtraBold glyph atlas (font 4)
ios/make_icon.py    cover-4 icon generator (embedded base64)
tests/test_shell.c  Linux shell tests + controls screenshot
```

## License

MIT for this repository's code (see LICENSE). Sonic the Hedgehog is a
trademark of Sega. Unofficial fan project, not affiliated with Sega.
