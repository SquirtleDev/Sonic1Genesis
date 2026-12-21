#include "sonic_shell.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include "sonic_font.h"

static SonicSettings g_set = { STYLE_DARK, 85, 1, 1, {0,0,0,0}, {0,0,0,0} };
static int g_mode = SHELL_NOROM;
static int g_rom = 0;
static uint16_t g_pad = 0;
static char g_docs[1024] = ".";
static int g_pressed_btn = -1;      /* face/start/top button index */
static int g_pressed_dir = 0;       /* dpad direction bits held */
static int g_edit_group = -1, g_edit_last_x, g_edit_last_y;
/* cheat macro queue: (mask, frames) steps */
static struct { uint16_t mask; int frames; } g_macro[24];
static int g_macro_len = 0, g_macro_pos = 0, g_macro_left = 0;

void sonic_shell_log(const char *fmt, ...) {
  char path[1200]; snprintf(path, sizeof path, "%s/GENESIS.log", g_docs);
  FILE *f = fopen(path, "a"); if (!f) return;
  va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
  fputc('\n', f); fflush(f); fclose(f);
}
void sonic_shell_init(const char *documents_dir) {
  if (documents_dir) snprintf(g_docs, sizeof g_docs, "%s", documents_dir);
  char path[1200]; snprintf(path, sizeof path, "%s/GENESIS.log", g_docs);
  FILE *f = fopen(path, "w"); /* fresh every boot */
  if (f) { fprintf(f, "[boot] Sonic1Genesis shell, GENESIS.log rewritten\n"
                      "[boot] expected ROM Sonic 1 REV00 USA/EU crc32=f9394e97 size=524288\n");
           fflush(f); fclose(f); }
  /* settings */
  snprintf(path, sizeof path, "%s/sonic_settings.ini", g_docs);
  f = fopen(path, "r");
  if (f) { char line[128];
    while (fgets(line, sizeof line, f)) {
      int v; char k[32];
      if (sscanf(line, "%31[^=]=%d", k, &v) == 2) {
        if (!strcmp(k,"style")) g_set.style = v;
        else if (!strcmp(k,"opacity")) g_set.opacity = v;
        else if (!strcmp(k,"swipe")) g_set.swipe = v;
        else if (!strcmp(k,"haptics")) g_set.haptics = v;
        else if (k[0]=='d' && k[2]>='0' && k[2]<'4') {
          if (k[1]=='x') g_set.dx[k[2]-'0'] = v; else g_set.dy[k[2]-'0'] = v; }
      } }
    fclose(f); }
  if (g_set.opacity < 20) g_set.opacity = 20;
  if (g_set.opacity > 100) g_set.opacity = 100;
}
static void save_settings(void) {
  char path[1200]; snprintf(path, sizeof path, "%s/sonic_settings.ini", g_docs);
  FILE *f = fopen(path, "w"); if (!f) return;
  fprintf(f, "style=%d\nopacity=%d\nswipe=%d\nhaptics=%d\n",
          g_set.style, g_set.opacity, g_set.swipe, g_set.haptics);
  for (int i = 0; i < 4; i++) fprintf(f, "dx%d=%d\ndy%d=%d\n", i, g_set.dx[i], i, g_set.dy[i]);
  fclose(f);
}
int sonic_shell_mode(void) { return g_mode; }
void sonic_shell_set_rom_present(int present) {
  g_rom = present; g_mode = present ? SHELL_CONTROLS : SHELL_NOROM;
  sonic_shell_log("[rom] present=%d mode=%d", present, g_mode);
}
uint16_t sonic_shell_pad(void) { return g_pad; }
const SonicSettings *sonic_shell_settings(void) { return &g_set; }
uint16_t sonic_shell_macro_pad(void) {
  if (g_macro_pos >= g_macro_len) return 0;
  if (g_macro_left <= 0) { g_macro_left = g_macro[g_macro_pos].frames; }
  uint16_t m = g_macro[g_macro_pos].mask;
  if (--g_macro_left <= 0) g_macro_pos++;
  return m;
}
uint32_t sonic_crc32(const uint8_t *data, size_t len) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; i++) { crc ^= data[i];
    for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int)(crc & 1)); }
  return crc ^ 0xFFFFFFFFu;
}
int sonic_rom_check(const uint8_t *data, size_t len, char *msg, size_t msg_len) {
  if (len != 524288) { snprintf(msg, msg_len, "WRONG SIZE %zu EXPECTED 524288", len); return 1; }
  if (memcmp(data + 0x100, "SEGA", 4)) { snprintf(msg, msg_len, "NOT A GENESIS ROM"); return 2; }
  uint32_t crc = sonic_crc32(data, len);
  if (crc != 0xf9394e97u) { snprintf(msg, msg_len, "WRONG REVISION CRC %08X EXPECTED F9394E97 REV00", crc); return 3; }
  snprintf(msg, msg_len, "SONIC 1 REV00 OK"); return 0;
}

/* ---------- drawing helpers ---------- */
static uint32_t *g_fb; static int g_w, g_h;
static void blend_px(int x, int y, uint32_t rgb, int alpha) {
  if (x < 0 || y < 0 || x >= g_w || y >= g_h || alpha <= 0) return;
  if (alpha > 255) alpha = 255;
  uint32_t d = g_fb[y * g_w + x];
  int r = ((d >> 16) & 255) + (int)(((rgb >> 16) & 255) - (int)((d >> 16) & 255)) * alpha / 255;
  int g = ((d >> 8) & 255) + (int)(((rgb >> 8) & 255) - (int)((d >> 8) & 255)) * alpha / 255;
  int b = (d & 255) + (int)((rgb & 255) - (int)(d & 255)) * alpha / 255;
  int a = (int)(d >> 24) + alpha * (255 - (int)(d >> 24)) / 255;
  g_fb[y * g_w + x] = ((uint32_t)a << 24) | (r << 16) | (g << 8) | b;
}
static void fill_rect(int x, int y, int w, int h, uint32_t rgb, int alpha) {
  for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) blend_px(i, j, rgb, alpha);
}
static void fill_circle(int cx, int cy, int r, uint32_t rgb, int alpha) {
  for (int j = cy - r; j <= cy + r; j++) for (int i = cx - r; i <= cx + r; i++) {
    int dx = i - cx, dy = j - cy; if (dx*dx + dy*dy <= r*r) blend_px(i, j, rgb, alpha); }
}
static void ring_circle(int cx, int cy, int r, uint32_t rgb, int alpha) {
  for (int j = cy - r - 2; j <= cy + r + 2; j++) for (int i = cx - r - 2; i <= cx + r + 2; i++) {
    int d = (int)sqrt((double)((i-cx)*(i-cx) + (j-cy)*(j-cy)));
    if (d >= r - 1 && d <= r + 1) blend_px(i, j, rgb, alpha); }
}
static const SonicGlyph *glyph(char c) {
  if (c >= 'a' && c <= 'z') c -= 32;
  for (size_t i = 0; i < sizeof(kSonicGlyphs)/sizeof(kSonicGlyphs[0]); i++)
    if (kSonicGlyphs[i].c == c) return &kSonicGlyphs[i];
  return &kSonicGlyphs[36]; /* space */
}
static int text_w(const char *s, int scale_pct) {
  int w = 0; for (; *s; s++) w += glyph(*s)->adv / 4 * scale_pct / 100; return w;
}
static void draw_text(int x, int y, const char *s, int scale_pct, uint32_t rgb, int alpha) {
  int cx = x;
  for (; *s; s++) { const SonicGlyph *gl = glyph(*s);
    int gw = gl->w * scale_pct / 100, gh = gl->h * scale_pct / 100;
    for (int j = 0; j < gh; j++) for (int i = 0; i < gw; i++) {
      int sx = i * 100 / scale_pct, sy = j * 100 / scale_pct;
      if (sx >= gl->w || sy >= gl->h) continue;
      int idx = gl->off + (sy * gl->w + sx) / 2;
      int a = ((sx + sy * gl->w) & 1) ? (kSonicFontData[idx] & 15) : (kSonicFontData[idx] >> 4);
      if (a) blend_px(cx + i + gl->bx * scale_pct / 100,
                      y + j + (SONIC_FONT_CAP - gl->by) * scale_pct / 100, rgb, alpha * a / 15);
    }
    cx += gl->adv / 4 * scale_pct / 100; }
}
static void draw_text_c(int cx, int cy, const char *s, int scale_pct, uint32_t rgb, int alpha) {
  draw_text(cx - text_w(s, scale_pct) / 2, cy - SONIC_FONT_CAP * scale_pct / 200, s, scale_pct, rgb, alpha);
}

/* ---------- layout ---------- */
typedef struct { int x, y, r; const char *label; int action; uint16_t pad; } Btn;
/* actions: 0 pad, 1 CHEAT, 2 SET, 3 BACK, 4 DONE, 5 RESET */
/* Black sidebar width: game is exact 4:3 full-height centered, so
 * each side bar is (w - 4h/3)/2 (162pt on 844x390). ALL controls
 * live inside the bars; nothing overlays the game. Layout-editor
 * offsets are clamped so dragged controls stay in their bar. */
static int sidebar_w(int w, int h) { int sb = (w - h * 4 / 3) / 2; return sb > 0 ? sb : 0; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int layout(Btn *b, int w, int h) {
  int u = h / 390; if (u < 1) u = 1;
  int sb = sidebar_w(w, h), lc = sb / 2, rc = w - sb / 2;
  int n = 0;
  /* top bar group (offset 3): CHEAT left bar, SET right bar */
  b[n++] = (Btn){ clampi(lc + g_set.dx[3], 24*u, sb - 24*u), 26*u + g_set.dy[3], 20*u, "CHEAT", 1, 0 };
  b[n++] = (Btn){ clampi(rc + g_set.dx[3], w - sb + 24*u, w - 24*u), 26*u + g_set.dy[3], 20*u, "SET", 2, 0 };
  /* A B C triangle inside right bar (offset 1): B top-center,
   * A bottom-left, C bottom-right, all fully in the bar */
  int bx = rc + g_set.dx[1], by = h - 168*u + g_set.dy[1];
  int r = 30*u; if (r > sb/2 - 34*u) r = sb/2 - 34*u; if (r < 18*u) r = 18*u;
  int spread = sb/2 - r - 6*u; if (spread < 0) spread = 0;
  b[n++] = (Btn){ clampi(bx - spread, w - sb + r, w - r), by + 84*u, r, "A", 0, PAD_A };
  b[n++] = (Btn){ clampi(bx, w - sb + r, w - r), by, r, "B", 0, PAD_B };
  b[n++] = (Btn){ clampi(bx + spread, w - sb + r, w - r), by + 84*u, r, "C", 0, PAD_C };
  /* Start pill in right bar under SET (offset 2) */
  b[n++] = (Btn){ clampi(rc + g_set.dx[2], w - sb + 24*u, w - 24*u), 82*u + g_set.dy[2], 20*u, "START", 0, PAD_START };
  return n;
}
static void dpad_center(int w, int h, int *cx, int *cy, int *r) {
  int u = h / 390; if (u < 1) u = 1;
  int sb = sidebar_w(w, h);
  *r = 58*u; if (*r + 10*u > sb/2) *r = sb/2 - 10*u;
  *cx = clampi(sb/2 + g_set.dx[0], *r + 10*u, sb - *r - 10*u);
  *cy = h - 104*u + g_set.dy[0];
}
static int panel_alpha(void) { return g_set.style == STYLE_NONE ? 0 : 120 * g_set.opacity / 100; }
static uint32_t panel_rgb(void) { return g_set.style == STYLE_WHITE ? 0xE8E8E8 : 0x101014; }
static uint32_t ink_rgb(void) { return g_set.style == STYLE_WHITE ? 0x111111 : 0xFFFFFF; }

static void draw_controls(int w, int h) {
  int u = h / 390; if (u < 1) u = 1;
  int alpha = 255 * g_set.opacity / 100;
  /* D-pad: dish + cross, tilts toward pressed direction */
  int cx, cy, r; dpad_center(w, h, &cx, &cy, &r);
  fill_circle(cx, cy, r + 10*u, panel_rgb(), panel_alpha());
  int tx = ((g_pressed_dir & PAD_RIGHT) ? 4*u : 0) - ((g_pressed_dir & PAD_LEFT) ? 4*u : 0);
  int ty = ((g_pressed_dir & PAD_DOWN) ? 4*u : 0) - ((g_pressed_dir & PAD_UP) ? 4*u : 0);
  uint32_t cross = g_pressed_dir ? 0x3A3A42 : 0x24242B;
  fill_rect(cx - 18*u + tx, cy - r + ty, 36*u, 2*r, cross, alpha);
  fill_rect(cx - r + tx, cy - 18*u + ty, 2*r, 36*u, cross, alpha);
  fill_circle(cx + tx, cy + ty, 10*u, 0x17171C, alpha);
  /* arrows */
  for(int i=0;i<10*u;i++) fill_rect(cx+tx-i, cy-r+18*u+i, 2*i+1, 1, 0xFFFFFF, alpha/2);
  for(int i=0;i<10*u;i++) fill_rect(cx+tx-i, cy+r-18*u-i, 2*i+1, 1, 0xFFFFFF, alpha/2);
  Btn b[8]; int n = layout(b, w, h);
  for (int i = 0; i < n; i++) {
    if (g_mode == SHELL_EDIT && (b[i].action == 1 || b[i].action == 2)) continue;
    int pressed = (g_pressed_btn == i);
    int sink = pressed ? 3*u : 0;
    fill_circle(b[i].x, b[i].y + 4*u, b[i].r, 0x000000, panel_alpha());
    fill_circle(b[i].x, b[i].y + sink, b[i].r,
                pressed ? 0x55555F : (g_set.style == STYLE_WHITE ? 0xF2F2F2 : 0x2A2A33), alpha);
    ring_circle(b[i].x, b[i].y + sink, b[i].r, ink_rgb(), alpha / 2);
    int scale = strlen(b[i].label) > 2 ? 34 : 62;
    draw_text_c(b[i].x, b[i].y + sink, b[i].label, scale, ink_rgb(), alpha);
  }
}
/* menus split left/right halves, center game visible */
static const char *kCheats[] = { "LEVEL SELECT", "DEBUG MODE" };
static const char *kSettings[] = { "STYLE", "OPACITY", "SWIPE BTNS", "HAPTICS", "EDIT LAYOUT" };
static void draw_menu(int w, int h, int mode) {
  int u = h / 390; if (u < 1) u = 1;
  int sb = sidebar_w(w, h);
  int count = mode == SHELL_CHEATS ? 2 : 5;
  /* panels are the black bars only; game center stays uncovered */
  fill_rect(0, 0, sb, h, panel_rgb(), 235);
  fill_rect(w - sb, 0, sb, h, panel_rgb(), 235);
  draw_text_c(sb/2, 26*u, "BACK", 44, ink_rgb(), 255);
  draw_text_c(w - sb/2, 26*u, "BACK", 44, ink_rgb(), 255);
  draw_text_c(sb/2, 66*u, mode == SHELL_CHEATS ? "CHEATS" : "SETTINGS", 40, ink_rgb(), 255);
  for (int i = 0; i < count; i++) {
    int left = i % 2 == 0;
    int x = left ? sb/2 : w - sb/2, y = 116*u + (i/2) * 54*u;
    const char *label = mode == SHELL_CHEATS ? kCheats[i] : kSettings[i];
    char buf[64];
    if (mode == SHELL_SETTINGS) {
      if (i == 0) snprintf(buf, sizeof buf, "STYLE %s",
        g_set.style == STYLE_WHITE ? "WHITE" : g_set.style == STYLE_DARK ? "DARK" : "NONE");
      else if (i == 1) snprintf(buf, sizeof buf, "OPACITY %d%%", g_set.opacity);
      else if (i == 2) snprintf(buf, sizeof buf, "SWIPE %s", g_set.swipe ? "ON" : "OFF");
      else if (i == 3) snprintf(buf, sizeof buf, "HAPTICS %s", g_set.haptics ? "ON" : "OFF");
      else snprintf(buf, sizeof buf, "EDIT LAYOUT");
      label = buf;
    }
    draw_text_c(x, y, label, 34, ink_rgb(), 255);
  }
  if (mode == SHELL_CHEATS) {
    draw_text_c(w - sb/2, h - 52*u, "TITLE SCREEN", 30, ink_rgb(), 200);
    draw_text_c(w - sb/2, h - 26*u, "CODES", 30, ink_rgb(), 200);
  }
}
static void draw_edit_bar(int w, int h) {
  int u = h / 390; if (u < 1) u = 1;
  int sb = sidebar_w(w, h);
  fill_rect(0, 0, sb, 56*u, panel_rgb(), 200);
  fill_rect(w - sb, 0, sb, 56*u, panel_rgb(), 200);
  draw_text_c(sb/2, 26*u, "RESET", 44, ink_rgb(), 255);
  draw_text_c(w - sb/2, 26*u, "DONE", 44, ink_rgb(), 255);
  draw_text_c(sb/2, 82*u, "DRAG", 34, ink_rgb(), 200);
  draw_controls(w, h);
}
void sonic_shell_render(uint32_t *fb, int fb_w, int fb_h, const uint32_t *game) {
  g_fb = fb; g_w = fb_w; g_h = fb_h;
  for (int i = 0; i < fb_w * fb_h; i++) fb[i] = 0xFF000000u;
  /* exact 4:3, full height, centered, no stretch */
  int gh = fb_h, gw = gh * 4 / 3, gx = (fb_w - gw) / 2;
  if (game) {
    for (int y = 0; y < gh; y++) {
      int sy = y * 224 / gh;
      for (int x = 0; x < gw; x++) fb[y * fb_w + gx + x] = game[sy * 320 + x * 320 / gw];
    }
  } else {
    fill_rect(gx, 0, gw, gh, 0x0A1A3A, 255);
    draw_text_c(fb_w/2, fb_h/2 - 40, "NO ROM", 90, 0xFFFFFF, 255);
    draw_text_c(fb_w/2, fb_h/2 + 10, "IMPORT SONIC 1 REV00", 44, 0xFFFFFF, 255);
    draw_text_c(fb_w/2, fb_h/2 + 44, ".MD .BIN .GEN", 44, 0x9FC4FF, 255);
  }
  if (g_mode == SHELL_CHEATS || g_mode == SHELL_SETTINGS) draw_menu(fb_w, fb_h, g_mode);
  else if (g_mode == SHELL_EDIT) draw_edit_bar(fb_w, fb_h);
  else draw_controls(fb_w, fb_h);
}
void sonic_shell_render_overlay(uint32_t *fb, int fb_w, int fb_h) {
  g_fb = fb; g_w = fb_w; g_h = fb_h;
  for (int i = 0; i < fb_w * fb_h; i++) fb[i] = 0;
  if (g_mode == SHELL_CHEATS || g_mode == SHELL_SETTINGS) draw_menu(fb_w, fb_h, g_mode);
  else if (g_mode == SHELL_EDIT) draw_edit_bar(fb_w, fb_h);
  else if (g_mode != SHELL_NOROM) draw_controls(fb_w, fb_h);
}

/* ---------- touch ---------- */
static void queue_macro(const uint16_t *seq, int n) {
  g_macro_len = 0; g_macro_pos = 0; g_macro_left = 0;
  for (int i = 0; i < n && g_macro_len < 22; i++) {
    g_macro[g_macro_len++] = (typeof(g_macro[0])){ seq[i], 10 };
    g_macro[g_macro_len++] = (typeof(g_macro[0])){ 0, 8 };
  }
  sonic_shell_log("[cheat] macro queued steps=%d", n);
}
static void cheat_press(int idx) {
  /* Built-in title-screen codes, cross-checked two sources.
   * LEVEL SELECT: Up Down Left Right, hold A + Start.
   * DEBUG MODE: C C Up Down Left Right, hold A + Start, keep A held.
   * User must be on title screen; macro inputs like by hand. */
  static const uint16_t level[] = { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_A|PAD_START };
  static const uint16_t debug[] = { PAD_C, PAD_C, PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_A|PAD_START, PAD_A };
  if (idx == 0) queue_macro(level, 5); else queue_macro(debug, 8);
  g_mode = SHELL_CONTROLS;
}
static void setting_press(int idx) {
  if (idx == 0) g_set.style = (g_set.style + 1) % 3;
  else if (idx == 1) { g_set.opacity += 15; if (g_set.opacity > 100) g_set.opacity = 35; }
  else if (idx == 2) g_set.swipe = !g_set.swipe;
  else if (idx == 3) g_set.haptics = !g_set.haptics;
  else if (idx == 4) { g_mode = SHELL_EDIT; return; }
  save_settings();
  sonic_shell_log("[set] style=%d opacity=%d swipe=%d haptics=%d",
                  g_set.style, g_set.opacity, g_set.swipe, g_set.haptics);
}
static int hit_btn(int x, int y, int w, int h) {
  Btn b[8]; int n = layout(b, w, h); int best = -1; long bd = 1L << 60;
  for (int i = 0; i < n; i++) {
    long dx = x - b[i].x, dy = y - b[i].y, d = dx*dx + dy*dy;
    long rr = (long)(b[i].r + 14) * (b[i].r + 14);
    if (d <= rr && d < bd) { bd = d; best = i; }
  }
  return best;
}
static int dpad_dir(int x, int y, int w, int h) {
  int cx, cy, r; dpad_center(w, h, &cx, &cy, &r);
  int dx = x - cx, dy = y - cy;
  if (dx*dx + dy*dy > (r + 22) * (r + 22)) return 0;
  int dir = 0;
  if (abs(dx) > 14) dir |= dx > 0 ? PAD_RIGHT : PAD_LEFT;
  if (abs(dy) > 14) dir |= dy > 0 ? PAD_DOWN : PAD_UP;
  if (abs(dx) > abs(dy) * 2) dir &= PAD_LEFT | PAD_RIGHT;
  if (abs(dy) > abs(dx) * 2) dir &= PAD_UP | PAD_DOWN;
  return dir;
}
int sonic_shell_touch(int phase, int x, int y, int w, int h) {
  int u = h / 390; if (u < 1) u = 1;
  if (g_mode == SHELL_CHEATS || g_mode == SHELL_SETTINGS) {
    if (phase != 0) return 0;
    int sb = sidebar_w(w, h);
    if (y < 52*u && (x < sb || x > w - sb)) {
      g_mode = SHELL_CONTROLS; sonic_shell_log("[ui] BACK -> controls"); return 1; }
    int count = g_mode == SHELL_CHEATS ? 2 : 5;
    for (int i = 0; i < count; i++) {
      int ix = (i % 2 == 0) ? sb/2 : w - sb/2, iy = 116*u + (i/2) * 54*u;
      if (abs(x - ix) < sb/2 && abs(y - iy) < 27*u) {
        if (g_mode == SHELL_CHEATS) cheat_press(i); else setting_press(i);
        return 1; }
    }
    return 0;
  }
  if (g_mode == SHELL_EDIT) {
    if (phase == 0) {
      int sb = sidebar_w(w, h);
      if (y < 52*u && x > w - sb) { g_mode = SHELL_CONTROLS; save_settings();
        sonic_shell_log("[ui] layout DONE"); return 1; }
      if (y < 52*u && x < sb) { memset(g_set.dx,0,sizeof g_set.dx);
        memset(g_set.dy,0,sizeof g_set.dy); save_settings(); return 1; }
      int cx, cy, r; dpad_center(w, h, &cx, &cy, &r);
      if (abs(x-cx) < r+20 && abs(y-cy) < r+20) g_edit_group = 0;
      else if (x > w - sb && y > h/3) g_edit_group = 1;
      else if (x > w - sb && y >= 52*u) g_edit_group = 2;
      else g_edit_group = 3;
      g_edit_last_x = x; g_edit_last_y = y; return 0;
    }
    if (phase == 1 && g_edit_group >= 0) {
      g_set.dx[g_edit_group] += x - g_edit_last_x;
      g_set.dy[g_edit_group] += y - g_edit_last_y;
      g_edit_last_x = x; g_edit_last_y = y; return 0;
    }
    if (phase == 2) { g_edit_group = -1; save_settings(); }
    return 0;
  }
  /* controls / no-rom */
  if (phase == 2) { g_pressed_btn = -1; g_pressed_dir = 0; g_pad = 0; return 0; }
  if (phase == 1 && !g_set.swipe) return 0;
  int dir = dpad_dir(x, y, w, h);
  int btn = dir ? -1 : hit_btn(x, y, w, h);
  int changed = (dir != g_pressed_dir) || (btn != g_pressed_btn);
  g_pressed_dir = dir; g_pressed_btn = btn;
  Btn b[8]; layout(b, w, h);
  g_pad = (uint16_t)dir;
  if (btn >= 0 && b[btn].action == 0) g_pad |= b[btn].pad;
  if (phase == 0 && btn >= 0 && b[btn].action == 1) {
    g_mode = SHELL_CHEATS; g_pad = 0; sonic_shell_log("[ui] CHEAT popup"); return 1; }
  if (phase == 0 && btn >= 0 && b[btn].action == 2) {
    g_mode = SHELL_SETTINGS; g_pad = 0; sonic_shell_log("[ui] SET popup"); return 1; }
  return changed && (dir || btn >= 0) ? 1 : 0;
}
