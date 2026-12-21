#!/usr/bin/env python3
"""Patch the fetched segagenesisrecomp runner for iOS overlay hooks.

The engine/title are fetched at build time (PolyForm Noncommercial,
never vendored into this MIT repo). This script makes the smallest
seam edits to runner/main.c, each anchored on exact upstream text and
verified: if an anchor is missing or already patched unexpectedly,
it fails loudly instead of silently shipping a shell-only IPA.
Idempotent: re-running on a patched tree is a no-op.

Usage: patch-engine-ios.py <engine-title-root>
  (the fetch-engine.sh destination, containing segagenesisrecomp/)
"""
import pathlib
import sys

MARK = "SONIC_IOS_OVERLAY_PATCHED"


def patch(path: pathlib.Path, edits):
    text = path.read_text()
    if MARK in text:
        print(f"{path}: already patched")
        return
    for name, old, new, count in edits:
        found = text.count(old)
        if found != count:
            sys.exit(f"PATCH FAIL {name}: anchor found {found}x, "
                     f"expected {count}x in {path}")
        text = text.replace(old, new)
        print(f"patch ok: {name}")
    path.write_text(text)


def main():
    root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "engine")
    main_c = root / "segagenesisrecomp" / "runner" / "main.c"
    if not main_c.exists():
        sys.exit(f"runner main.c not found: {main_c}")

    edits = [
        # 1. Hook declarations after the SDL include.
        ("hook-decls",
         '#include <SDL2/SDL.h>\n#include "host_window_events.h"',
         '#include <SDL2/SDL.h>\n'
         f'/* {MARK}: iOS overlay seam (Sonic1Genesis ios/sonic_ios.h). */\n'
         '#ifdef SONIC_IOS_OVERLAY\n'
         'extern void sonic_ios_handle_event(const SDL_Event *ev, SDL_Renderer *renderer);\n'
         'extern void sonic_ios_draw_overlay(SDL_Renderer *renderer);\n'
         'extern unsigned short sonic_ios_pad_mask(void);\n'
         '#endif\n'
         '#include "host_window_events.h"',
         1),
        # 2. Desktop popen file picker cannot exist on iOS; ROM is
        #    positional (imported via document picker before boot).
        ("picker-guard",
         '#if !defined(_WIN32) && !defined(__ANDROID__)\n'
         '/* Run one shell-wrapped native file chooser;',
         '#if !defined(_WIN32) && !defined(__ANDROID__) && !defined(SONIC_IOS_OVERLAY)\n'
         '/* Run one shell-wrapped native file chooser;',
         1),
        ("picker-callsite",
         '#else\n'
         '        /* Native graphical chooser, preference order;',
         '#elif !defined(SONIC_IOS_OVERLAY)\n'
         '        /* Native graphical chooser, preference order;',
         1),
        # 3. Entry rename: our SDL_main does shell init + ROM import,
        #    then calls genesis_runner_main with the ROM path.
        ("entry-rename",
         '#if defined(__ANDROID__)\n'
         'DECLSPEC int SDLCALL SDL_main(int argc, char *argv[])\n'
         '#else\n'
         'int main(int argc, char *argv[])\n'
         '#endif',
         '#if defined(SONIC_IOS_OVERLAY)\n'
         'int genesis_runner_main(int argc, char *argv[])\n'
         '#elif defined(__ANDROID__)\n'
         'DECLSPEC int SDLCALL SDL_main(int argc, char *argv[])\n'
         '#else\n'
         'int main(int argc, char *argv[])\n'
         '#endif',
         1),
        # 4. Touch events -> shell, in both event drains (paused +
        #    main loop). Renderer is in scope at both sites.
        ("touch-events",
         '            load_hold_event(&ev, window);',
         '            load_hold_event(&ev, window);\n'
         '#ifdef SONIC_IOS_OVERLAY\n'
         '            sonic_ios_handle_event(&ev, renderer);\n'
         '#endif',
         1),
        ("touch-events-paused",
         '                load_hold_event(&pev, window);',
         '                load_hold_event(&pev, window);\n'
         '#ifdef SONIC_IOS_OVERLAY\n'
         '                sonic_ios_handle_event(&pev, renderer);\n'
         '#endif',
         1),
        # 5. Overlay present: both draw_load_hold sites in the frame
        #    loop sit immediately before SDL_RenderPresent.
        ("overlay-present",
         '                draw_load_hold(renderer);\n'
         '                SDL_RenderPresent(renderer);',
         '                draw_load_hold(renderer);\n'
         '#ifdef SONIC_IOS_OVERLAY\n'
         '                sonic_ios_draw_overlay(renderer);\n'
         '#endif\n'
         '                SDL_RenderPresent(renderer);',
         1),
        ("overlay-present-main",
         '            draw_load_hold(renderer);\n'
         '        if (capture_out) {',
         '            draw_load_hold(renderer);\n'
         '#ifdef SONIC_IOS_OVERLAY\n'
         '            sonic_ios_draw_overlay(renderer);\n'
         '#endif\n'
         '        if (capture_out) {',
         1),
        # 6. Pad: OR shell pad+macro into port 0 of the sealed tick
        #    input, after both ports are collected.
        ("pad-mask",
         '    for (int p = 2; p < GENESIS_SIM_MAX_PLAYERS; p++)',
         '#ifdef SONIC_IOS_OVERLAY\n'
         '    in->pad[0] = (uint16_t)(in->pad[0] | sonic_ios_pad_mask());\n'
         '#endif\n'
         '    for (int p = 2; p < GENESIS_SIM_MAX_PLAYERS; p++)',
         1),
        # 7. Capture-mode mkdir via system(): system() is explicitly
        #    unavailable on iOS (run 4 build.log, main.c:2935). Use
        #    mkdir(2) directly; capture mode is unused on device but
        #    the call must compile.
        ("capture-mkdir-include",
         '#include <time.h>\n',
         '#include <time.h>\n'
         '#ifdef SONIC_IOS_OVERLAY\n'
         '#include <sys/stat.h>  /* mkdir(2), system() unavailable on iOS */\n'
         '#endif\n',
         1),
        ("capture-mkdir-ios",
         '            (void)system(mk);',
         '#ifdef SONIC_IOS_OVERLAY\n'
         '            (void)mkdir(capture_out, 0777);\n'
         '#else\n'
         '            (void)system(mk);\n'
         '#endif',
         1),
    ]
    patch(main_c, edits)

    # 7. HD GPU path is desktop OpenGL (SDL_opengl.h + ES2 shader
    #    calls); iOS has no desktop GL. The file already ships a
    #    no-op stub branch for Android/Emscripten -- route iOS there.
    hd_gpu = (root / "segagenesisrecomp" / "runner" / "video"
              / "genesis_hd_gpu.c")
    if not hd_gpu.exists():
        sys.exit(f"genesis_hd_gpu.c not found: {hd_gpu}")
    patch(hd_gpu, [
        ("hd-gpu-ios-stub",
         "#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)\n"
         "#include <SDL2/SDL_opengl.h>",
         f"/* {MARK}: desktop OpenGL HD path off on iOS (stub below). */\n"
         "#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__) "
         "&& !defined(SONIC_IOS_OVERLAY)\n"
         "#include <SDL2/SDL_opengl.h>",
         1),
    ])
    print("engine iOS patch complete")


if __name__ == "__main__":
    main()
