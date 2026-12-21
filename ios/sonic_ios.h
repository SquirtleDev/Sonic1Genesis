/* iOS overlay hooks called from the patched engine runner (see
 * scripts/patch-engine-ios.py). The runner is fetched at build time
 * and never vendored; these three calls are the whole seam. */
#ifndef SONIC_IOS_H
#define SONIC_IOS_H
#include <stdint.h>
struct SDL_Renderer;
union SDL_Event;
/* Finger events -> shell touch (single primary finger, swipe model).
 * Synthetic mouse-from-touch is filtered (SDL_TOUCH_MOUSEID lesson). */
void sonic_ios_handle_event(const union SDL_Event *ev, struct SDL_Renderer *renderer);
/* Draw shell controls/menus over the engine frame, before present.
 * Covers the full renderer output incl. letterbox bars. */
void sonic_ios_draw_overlay(struct SDL_Renderer *renderer);
/* GPAD_* mask (genesis_bus.h bits) from shell pad + cheat macro. */
uint16_t sonic_ios_pad_mask(void);
#endif
