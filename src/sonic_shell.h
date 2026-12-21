/* Sonic 1 Genesis iOS shell: black-sidebar controls, menus,
 * ROM identity check, GENESIS.log. Engine-agnostic: the Genesis core
 * supplies a 320x224 RGBA frame and reads the pad bitmask; this shell
 * composites it 4:3 full-height centered;
 * ALL controls live in the black side bars, none over the game.
 * No ROM or ROM-derived code lives in this repository. */
#ifndef SONIC_SHELL_H
#define SONIC_SHELL_H
#include <stdint.h>
#include <stddef.h>

enum { PAD_UP=1,PAD_DOWN=2,PAD_LEFT=4,PAD_RIGHT=8,
       PAD_A=16,PAD_B=32,PAD_C=64,PAD_START=128 };
enum { SHELL_CONTROLS=0, SHELL_CHEATS=1, SHELL_SETTINGS=2,
       SHELL_EDIT=3, SHELL_NOROM=4 };
enum { STYLE_WHITE=0, STYLE_DARK=1, STYLE_NONE=2 };
enum { PAD_GENESIS=0, PAD_MEGADRIVE=1 };

typedef struct {
  int style;        /* STYLE_* sidebar shell: White / Dark / None */
  int opacity;      /* 20..100 */
  int swipe;        /* swipe between buttons, default on */
  int haptics;      /* button haptics */
  int pad;          /* PAD_*: Genesis / Mega Drive, color only */
  int crt;          /* CRT scanlines live + engine crt color model at boot */
  int dx[4], dy[4]; /* layout offsets: dpad, abc, start, top */
} SonicSettings;

void sonic_shell_init(const char *documents_dir);
void sonic_shell_log(const char *fmt, ...);
int  sonic_shell_mode(void);
void sonic_shell_set_rom_present(int present);
uint16_t sonic_shell_pad(void);
/* Queued cheat macro: returns pad mask to OR in this frame, or 0. */
uint16_t sonic_shell_macro_pad(void);
/* Touch in framebuffer coordinates. phase: 0 down, 1 move, 2 up.
 * Returns 1 if a haptic tick should fire (button change / press). */
int sonic_shell_touch(int phase, int x, int y, int fb_w, int fb_h);
/* Multi-touch variant: id distinguishes simultaneous fingers
 * (D-pad + A/B/C held together). phase/x/y as above. */
int sonic_shell_touch_id(int phase, int x, int y, int fb_w, int fb_h,
                         long long id);
/* Undo SDL2's logical-size event-watch remap: with
 * SDL_RenderSetLogicalSize(320,224) the renderer rewrites finger
 * coords to be normalized to the letterboxed viewport, so touches
 * in the black side bars arrive with x<0 or x>1. Given the renderer
 * viewport rect, recover physical output pixels. */
void sonic_touch_unmap(float fx, float fy, int vx, int vy, int vw, int vh,
                       int *x, int *y);
/* Composite game frame (320x224 RGBA, may be NULL for no-ROM screen)
 * into fb (RGBA, fb_w x fb_h). Game rect is exact 4:3, full height,
 * never stretched; controls only in the black side bars. */
void sonic_shell_render(uint32_t *fb, int fb_w, int fb_h,
                        const uint32_t *game320x224);
/* Controls/menus only on transparent (alpha=0) background, for SDL
 * overlay compositing over the engine's own present. fb is ARGB8888. */
void sonic_shell_render_overlay(uint32_t *fb, int fb_w, int fb_h);
/* ROM identity: exact Sonic 1 REV00 (USA/Europe) only.
 * 524288 bytes, CRC32 f9394e97, header GM 00001009-00.
 * Returns 0 ok, else error code; msg filled for on-screen display. */
int sonic_rom_check(const uint8_t *data, size_t len, char *msg, size_t msg_len);
uint32_t sonic_crc32(const uint8_t *data, size_t len);
const SonicSettings *sonic_shell_settings(void);
#endif
