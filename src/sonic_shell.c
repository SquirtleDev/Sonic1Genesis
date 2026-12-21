#include "sonic_shell.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include "sonic_font.h"

static SonicSettings g_set = { STYLE_DARK, 100, 1, 1, PAD_GENESIS, 0, {0,0,0,0}, {0,0,0,0} };
static int g_mode = SHELL_NOROM;
static int g_rom = 0;
static uint16_t g_pad = 0;
static char g_docs[1024] = ".";
static int g_pressed_btn = -1;      /* face/start/top button index */
static int g_pressed_dir = 0;       /* dpad direction bits held */
/* Simultaneous fingers (D-pad + jump): one slot per finger id. */
static struct { int active; long long id; int dir; int btn; } g_touch[4];
static int g_edit_group = -1, g_edit_last_x, g_edit_last_y;
/* cheat macro queue: (mask, frames) steps */
static struct MacroStep { uint16_t mask; int frames; } g_macro[24];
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
        else if (!strcmp(k,"pad")) g_set.pad = v ? PAD_MEGADRIVE : PAD_GENESIS;
        else if (!strcmp(k,"crt")) g_set.crt = !!v;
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
  fprintf(f, "style=%d\nopacity=%d\nswipe=%d\nhaptics=%d\npad=%d\ncrt=%d\n",
          g_set.style, g_set.opacity, g_set.swipe, g_set.haptics, g_set.pad, g_set.crt);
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

/* ---------- drawing helpers ----------
 * Smooth analytic shapes like the SNES ports: signed-distance edges
 * with analytic coverage, gradient plastic, bevel light/shade, press
 * sink/darken, D-pad tilt. Shapes are the Genesis 3-button pad:
 * charcoal cross in a circular dish, big black convex A/B/C domes in
 * the rising arc, small angled START pill. Sidebar shell, menus and
 * settings follow the SNES template (White/Dark/None, opacity slider,
 * swipe, layout editor); pad style is color-only Genesis/Mega Drive. */
static uint32_t *g_fb; static int g_w, g_h;
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static double clamp01(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static uint32_t mixc(uint32_t a, uint32_t b, int t) {
  t = clampi(t, 0, 255);
  int r = ((a >> 16) & 255) + ((int)((b >> 16) & 255) - (int)((a >> 16) & 255)) * t / 255;
  int g = ((a >> 8) & 255) + ((int)((b >> 8) & 255) - (int)((a >> 8) & 255)) * t / 255;
  int bl = (a & 255) + ((int)(b & 255) - (int)(a & 255)) * t / 255;
  return (r << 16) | (g << 8) | bl;
}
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
static double sdf_rrect(double px, double py, double x, double y,
                        double w, double h, double r) {
  double cx = x + w / 2, cy = y + h / 2;
  double qx = fabs(px - cx) - (w / 2 - r), qy = fabs(py - cy) - (h / 2 - r);
  double ax = qx > 0 ? qx : 0, ay = qy > 0 ? qy : 0;
  return sqrt(ax * ax + ay * ay) + (qx > qy ? qx : qy > 0 ? qy : 0) - r;
}
static void fill_rrect(double x, double y, double w, double h, double r,
                       uint32_t top, uint32_t bot, int pressed, int shadow,
                       int alpha) {
  int x0 = (int)floor(x - 2), y0 = (int)floor(y - 2);
  int x1 = (int)ceil(x + w + 2), y1 = (int)ceil(y + h + 4);
  for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) {
    if (shadow) {
      double sd = sdf_rrect(i + 0.5, j + 0.5, x, y + 3, w, h, r);
      blend_px(i, j, 0x000000, (int)(clamp01(0.5 - sd / 2) * alpha * 0.45));
    }
    double dist = sdf_rrect(i + 0.5, j + 0.5, x, y, w, h, r);
    double a = clamp01(0.5 - dist / 2); if (a <= 0) continue;
    double t = clamp01((j + 0.5 - y) / h);
    uint32_t c = mixc(top, bot, (int)((pressed ? 1 - t : t) * 255));
    if (dist > -3) { /* bevel: light top edge, shade bottom edge */
      double band = clamp01(1 + dist / 3);
      double topness = clamp01(1 - (j + 0.5 - y) / (h < 22 ? h : 22));
      double botness = clamp01(1 - (y + h - j - 0.5) / (h < 22 ? h : 22));
      c = mixc(c, pressed ? 0x000000 : 0xFFFFFF, (int)(band * topness * 70));
      c = mixc(c, pressed ? 0xFFFFFF : 0x000000, (int)(band * botness * 60));
    }
    blend_px(i, j, c, (int)(a * alpha));
  }
}
static void fill_circle_grad(double cx, double cy, double r,
                             uint32_t top, uint32_t bot, int alpha) {
  int x0 = (int)floor(cx - r - 2), y0 = (int)floor(cy - r - 2);
  int x1 = (int)ceil(cx + r + 2), y1 = (int)ceil(cy + r + 2);
  for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) {
    double dx = i + 0.5 - cx, dy = j + 0.5 - cy;
    double dist = sqrt(dx * dx + dy * dy) - r;
    double a = clamp01(0.5 - dist / 2); if (a <= 0) continue;
    blend_px(i, j, mixc(top, bot, (int)(clamp01((dy / r + 1) / 2) * 255)),
             (int)(a * alpha));
  }
}
static double edge_dist(double px, double py, double x1, double y1,
                        double x2, double y2) {
  double vx = x2 - x1, vy = y2 - y1, len = sqrt(vx * vx + vy * vy);
  return len > 0 ? ((px - x1) * vy - (py - y1) * vx) / len : 0;
}
static void fill_triangle(double x1, double y1, double x2, double y2,
                          double x3, double y3, uint32_t c, int alpha) {
  int x0 = (int)floor(fmin(x1, fmin(x2, x3)) - 2);
  int x1b = (int)ceil(fmax(x1, fmax(x2, x3)) + 2);
  int y0 = (int)floor(fmin(y1, fmin(y2, y3)) - 2);
  int y1b = (int)ceil(fmax(y1, fmax(y2, y3)) + 2);
  double area = edge_dist(x3, y3, x1, y1, x2, y2);
  for (int j = y0; j < y1b; j++) for (int i = x0; i < x1b; i++) {
    double px = i + 0.5, py = j + 0.5;
    double d1 = edge_dist(px, py, x1, y1, x2, y2);
    double d2 = edge_dist(px, py, x2, y2, x3, y3);
    double d3 = edge_dist(px, py, x3, y3, x1, y1);
    double dist = area < 0 ? fmax(d1, fmax(d2, d3)) : -fmin(d1, fmin(d2, d3));
    blend_px(i, j, c, (int)(clamp01(0.5 - dist / 2) * alpha));
  }
}
static void stroke_segment(double x1, double y1, double x2, double y2,
                           double width, uint32_t c, int alpha) {
  double vx = x2 - x1, vy = y2 - y1, len2 = vx * vx + vy * vy;
  int x0 = (int)floor(fmin(x1, x2) - width), x1b = (int)ceil(fmax(x1, x2) + width);
  int y0 = (int)floor(fmin(y1, y2) - width), y1b = (int)ceil(fmax(y1, y2) + width);
  for (int j = y0; j < y1b; j++) for (int i = x0; i < x1b; i++) {
    double px = i + 0.5, py = j + 0.5;
    double t = len2 > 0 ? clamp01(((px - x1) * vx + (py - y1) * vy) / len2) : 0;
    double dx = px - x1 - vx * t, dy = py - y1 - vy * t;
    double dist = sqrt(dx * dx + dy * dy) - width / 2;
    blend_px(i, j, c, (int)(clamp01(0.5 - dist / 2) * alpha));
  }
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
static void draw_text_fit(int cx, int cy, const char *s, int scale_pct,
                          int max_w, uint32_t rgb, int alpha) {
  int w = text_w(s, scale_pct);
  if (w > max_w && w > 0) scale_pct = scale_pct * max_w / w;
  draw_text_c(cx, cy, s, scale_pct, rgb, alpha);
}

/* Rotated label (START text tilted with its pill, approved preview). */
static void draw_text_rot(int cx, int cy, const char *s, int scale_pct,
                          double ang, uint32_t rgb, int alpha) {
  int tw = text_w(s, scale_pct), th = SONIC_FONT_CAP * scale_pct / 100;
  double ca = cos(ang), sa = sin(ang);
  int cur = -tw / 2;
  for (; *s; s++) { const SonicGlyph *gl = glyph(*s);
    int gw = gl->w * scale_pct / 100, gh = gl->h * scale_pct / 100;
    for (int j = 0; j < gh; j++) for (int i = 0; i < gw; i++) {
      int sx = i * 100 / scale_pct, sy = j * 100 / scale_pct;
      if (sx >= gl->w || sy >= gl->h) continue;
      int idx = gl->off + (sy * gl->w + sx) / 2;
      int a = ((sx + sy * gl->w) & 1) ? (kSonicFontData[idx] & 15) : (kSonicFontData[idx] >> 4);
      if (!a) continue;
      double lx = cur + i + gl->bx * scale_pct / 100;
      double ly = j + (SONIC_FONT_CAP - gl->by) * scale_pct / 100 - th / 2;
      /* 2x2 splat keeps rotated glyphs solid */
      for (int oy = 0; oy < 2; oy++) for (int ox = 0; ox < 2; ox++)
        blend_px(cx + (int)lround(lx * ca - ly * sa) + ox,
                 cy + (int)lround(lx * sa + ly * ca) + oy, rgb, alpha * a / 15);
    }
    cur += gl->adv / 4 * scale_pct / 100; }
}

/* ---------- layout ---------- */
typedef struct { int x, y, r, w, h; const char *label; int action; uint16_t pad; } Btn;
/* actions: 0 pad, 1 CHEAT, 2 SET. kind by w>0: pill rect, else circle.
 * Black sidebar width: game is exact 4:3 full-height centered, so
 * each side bar is (w - 4h/3)/2 (162pt on 844x390). ALL controls
 * live inside the bars; nothing overlays the game. Layout-editor
 * offsets are clamped so dragged controls stay in their bar. */
static int sidebar_w(int w, int h) { int sb = (w - h * 4 / 3) / 2; return sb > 0 ? sb : 0; }
static int layout(Btn *b, int w, int h) {
  int u = h / 390; if (u < 1) u = 1;
  int sb = sidebar_w(w, h), lc = sb / 2, rc = w - sb / 2;
  int n = 0;
  /* CHEAT / SET func pills top of each bar (offset 3), SNES shape */
  int pw = sb - 24 * u; if (pw < 60 * u) pw = 60 * u;
  b[n++] = (Btn){ clampi(lc + g_set.dx[3], pw / 2 + 4 * u, sb - pw / 2 - 4 * u),
                  30 * u + g_set.dy[3], 0, pw, 38 * u, "CHEAT", 1, 0 };
  b[n++] = (Btn){ clampi(rc + g_set.dx[3], w - sb + pw / 2 + 4 * u, w - pw / 2 - 4 * u),
                  30 * u + g_set.dy[3], 0, pw, 38 * u, "SET", 2, 0 };
  /* A/B/C like the real Genesis 3-button pad (offset 1): three equal
   * domes in a shallow rising arc, A low-left, B middle, C high-right,
   * with a real gap between domes -- never overlapping. Sized from
   * the bar: diameter 50, center step 50 across / 26 up (center
   * distance ~56, ~6 gap) on a 162-wide bar, scaled down if narrower. */
  int r = (sb - 8 * u) / 6; if (r > 30 * u) r = 30 * u; if (r < 14 * u) r = 14 * u;
  int spread = 2 * r + 4 * u, rise = r;
  int bx = rc + g_set.dx[1], by = h - 118 * u + g_set.dy[1];
  b[n++] = (Btn){ clampi(bx - spread, w - sb + r + 4 * u, w - r - 4 * u),
                  by + rise, r, 0, 0, "A", 0, PAD_A };
  b[n++] = (Btn){ clampi(bx, w - sb + r + 4 * u, w - r - 4 * u),
                  by, r, 0, 0, "B", 0, PAD_B };
  b[n++] = (Btn){ clampi(bx + spread, w - sb + r + 4 * u, w - r - 4 * u),
                  by - rise, r, 0, 0, "C", 0, PAD_C };
  /* START angled pill in right bar (offset 2) */
  b[n++] = (Btn){ clampi(rc + g_set.dx[2], w - sb + 48 * u, w - 48 * u),
                  132 * u + g_set.dy[2], 0, 112 * u, 34 * u, "START", 0, PAD_START };
  return n;
}
static void dpad_center(int w, int h, int *cx, int *cy, int *r) {
  int u = h / 390; if (u < 1) u = 1;
  int sb = sidebar_w(w, h);
  /* margin r+22u: dish (r+12u) plus red arrows OUTSIDE the ring
   * (tip at r+22u) must stay fully inside the bar, even dragged */
  *r = 54 * u; if (*r + 22 * u > sb / 2) *r = sb / 2 - 22 * u;
  *cx = clampi(sb / 2 + g_set.dx[0], *r + 22 * u, sb - *r - 22 * u);
  *cy = h - 108 * u + g_set.dy[0];
}
/* ---------- palette (SNES shell, Genesis pad colors) ---------- */
static int darkish(void) { return g_set.style != STYLE_WHITE; }
static uint32_t shell_solid(void) {
  /* Approved preview: one solid color, no gradient/texture. */
  return g_set.style == STYLE_NONE ? 0x000000 : darkish() ? 0x1F1F21 : 0xD8D8DC; }
static uint32_t ink_rgb(void) { return darkish() ? 0xFFFFFF : 0x3C3C44; }
static uint32_t accent_top(void) { return 0xD8232A; }  /* Genesis red */
static uint32_t accent_bot(void) { return 0x8F0F16; }
static uint32_t letter_rgb(void) {
  return g_set.pad == PAD_MEGADRIVE ? 0xFF4A42 : 0xE8231A; }

/* Full-bleed sidebar shell edge to edge, seam flush against gameplay,
 * case screw + grip lines, like the SNES ports. None = pure black
 * bars, floating controls only. Bars only: game rect never written. */
static void draw_shells(int w, int h) {
  if (g_set.style == STYLE_NONE) return;
  int sb = sidebar_w(w, h);
  fill_rect(0, 0, sb, h, shell_solid(), 255);
  fill_rect(w - sb, 0, sb, h, shell_solid(), 255);
}
static void func_pill(const Btn *b, const char *label, int pressed, int alpha) {
  int u = g_h / 390; if (u < 1) u = 1;
  double y = b->y - b->h / 2.0 + (pressed ? 3 * u : 0);
  fill_rrect(b->x - b->w / 2.0, y, b->w, b->h, b->h / 2.0,
             pressed ? accent_top() : 0x34343A,
             pressed ? accent_bot() : 0x101013, pressed, !pressed, alpha);
  /* Broad soft gloss shine across the top (not a highlight line). */
  int x0 = (int)(b->x - b->w / 2), x1 = (int)(b->x + b->w / 2);
  int y0 = (int)y, y1 = (int)(y + b->h);
  for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) {
    double d = sdf_rrect(i + 0.5, j + 0.5, b->x - b->w / 2.0, y, b->w, b->h, b->h / 2.0);
    if (d > -2) continue;
    double t = clamp01(1 - (j + 0.5 - y) / (b->h * 0.62));
    double side = clamp01(1 - fabs(i + 0.5 - b->x) / (b->w * 0.62));
    blend_px(i, j, 0xFFFFFF, (int)(t * t * side * (pressed ? 26 : 58) * alpha / 255));
  }
  draw_text_fit(b->x, (int)(y + b->h / 2), label, 52 * u, b->w - 24 * u,
                0xFFFFFF, alpha);
}
/* Short real Genesis button: socket recess, thin cylindrical side
 * wall, beveled domed top face (approved preview, not a tall pillar
 * and not a flat circle). Press sinks it into the socket, darkens,
 * and the soft shadow closes. */
static void abc_button(const Btn *b, int pressed, int alpha) {
  int u = g_h / 390; if (u < 1) u = 1;
  double sink = pressed ? 4 * u : 0;
  double cy = b->y + sink;
  /* soft shadow + socket */
  fill_circle_grad(b->x, b->y + (pressed ? 2 * u : 6 * u), b->r + 2 * u,
                   0x000000, 0x000000, alpha * (pressed ? 30 : 52) / 100);
  fill_circle_grad(b->x, b->y + 2 * u, b->r + 3 * u, 0x0A0A0C, 0x17171B, alpha);
  int x0 = (int)(b->x - b->r - 3), x1 = (int)(b->x + b->r + 3);
  int y0 = (int)(cy - b->r - 3), y1 = (int)(cy + b->r + 8 * u);
  for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) {
    double dx = i + 0.5 - b->x, dy = j + 0.5 - cy;
    double rr = sqrt(dx * dx + dy * dy);
    /* side wall: same circle shifted down a few px, behind top face */
    double wy = j + 0.5 - (cy + 5 * u);
    double wr = sqrt(dx * dx + wy * wy);
    double wa = clamp01(0.5 - (wr - b->r) / 2);
    if (wa > 0 && dy > 0)
      blend_px(i, j, pressed ? 0x08080A : 0x131318, (int)(wa * alpha));
    double a = clamp01(0.5 - (rr - b->r) / 2); if (a <= 0) continue;
    uint32_t c = mixc(0x2B2B31, 0x0D0D10,
                      (int)(clamp01((dy / b->r + 1) / 2) * 255));
    /* dome shading + soft specular, no hard ring/line */
    double hx = dx + b->r * 0.38, hy = dy + b->r * 0.42;
    double hd = sqrt(hx * hx + hy * hy);
    c = mixc(c, 0xFFFFFF, (int)(clamp01(1 - hd / (b->r * 0.8)) * 52));
    if (dy > b->r * 0.5)
      c = mixc(c, 0x000000, (int)(clamp01((dy - b->r * 0.5) / (b->r * 0.5)) * 70));
    if (pressed) c = mixc(c, 0x000000, 85);
    blend_px(i, j, c, (int)(a * alpha));
  }
  draw_text_c(b->x, (int)cy, b->label, 62 * u, letter_rgb(), alpha);
}
/* Angled START pill: label above, tilted at the pill angle; soft
 * shadow is the same tilted capsule, blurred by falloff. Press
 * sinks + darkens + shadow closes. */
static void start_pill(const Btn *b, int pressed, int alpha) {
  int u = g_h / 390; if (u < 1) u = 1;
  const double ang = -0.315; /* ~-18 degrees, matches capsule below */
  draw_text_rot(b->x, b->y - 34 * u, "START", 44 * u, ang,
                g_set.pad == PAD_MEGADRIVE ? 0xFF4A42 : ink_rgb(), alpha);
  double cx = b->x, cy = b->y + (pressed ? 3 * u : 0);
  double hw = b->w / 2.0 - 13 * u, rad = 13 * u;
  int x0 = (int)(cx - b->w / 2 - 8), x1 = (int)(cx + b->w / 2 + 8);
  int y0 = (int)(cy - 30 * u), y1 = (int)(cy + 32 * u);
  for (int pass = 0; pass < 2; pass++)
    for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) {
      double dx = i + 0.5 - cx, dy = j + 0.5 - cy - (pass ? 0 : (pressed ? 2 * u : 6 * u));
      double uu = dx * cos(-ang) - dy * sin(-ang);
      double vv = dx * sin(-ang) + dy * cos(-ang);
      double ex = uu > hw ? uu - hw : uu < -hw ? uu + hw : 0;
      double dist = sqrt(ex * ex + vv * vv) - rad;
      if (!pass) { /* tilted soft shadow */
        blend_px(i, j, 0x000000,
                 (int)(clamp01(0.5 - dist / (7 * u)) * alpha * (pressed ? 0.22 : 0.42)));
        continue;
      }
      double a = clamp01(0.5 - dist / 2); if (a <= 0) continue;
      uint32_t c = mixc(0xF2F2EE, 0xA8A8A2,
                        (int)(clamp01((vv / rad + 1) / 2) * 255));
      if (vv < -rad * 0.4) c = mixc(c, 0xFFFFFF, 36);
      if (vv > rad * 0.55) c = mixc(c, 0x000000, 46); /* side wall shade */
      if (pressed) c = mixc(c, 0x000000, 85);
      blend_px(i, j, c, (int)(a * alpha));
    }
}
static void draw_dpad(int w, int h, int alpha) {
  int u = h / 390; if (u < 1) u = 1;
  int cx, cy, r; dpad_center(w, h, &cx, &cy, &r);
  if (g_set.style != STYLE_NONE) { /* circular recess dish */
    int dr = r + 12 * u;
    int x0 = cx - dr - 2, x1 = cx + dr + 2, y0 = cy - dr - 2, y1 = cy + dr + 2;
    for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) {
      double dx = i + 0.5 - cx, dy = j + 0.5 - cy;
      double rr = sqrt(dx * dx + dy * dy);
      double a = clamp01(0.5 - (rr - dr) / 2); if (a <= 0) continue;
      uint32_t c = mixc(0x141418, 0x24242B,
                        (int)(clamp01((dy / dr + 1) / 2) * 255));
      if (rr > dr - 7 * u)
        c = mixc(c, dy < 0 ? 0x3A3A42 : 0x6A6A72,
                 (int)(clamp01((rr - (dr - 7 * u)) / (7 * u)) * 55));
      blend_px(i, j, c, (int)(a * 255));
    }
  }
  /* Tilt, don't highlight: cross pivots toward the pressed direction,
   * sunk side dark, lifted side light, shadow closes on sunk side. */
  double tx = ((g_pressed_dir & PAD_RIGHT) ? 1 : 0) - ((g_pressed_dir & PAD_LEFT) ? 1 : 0);
  double ty = ((g_pressed_dir & PAD_DOWN) ? 1 : 0) - ((g_pressed_dir & PAD_UP) ? 1 : 0);
  double tl = sqrt(tx * tx + ty * ty); if (tl > 0) { tx /= tl; ty /= tl; }
  double kx = cx + tx * 3 * u, ky = cy + ty * 3 * u;
  double hw = 19 * u, ext = r;
  for (int pass = 0; pass < 2; pass++) {
    double ox = pass ? 0 : -tx * 3 * u, oy = pass ? 0 : 4 * u - ty * 3 * u;
    int x0 = (int)(kx - ext - 6 * u), x1 = (int)(kx + ext + 6 * u);
    int y0 = (int)(ky - ext - 6 * u), y1 = (int)(ky + ext + 6 * u);
    for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) {
      double px = i + 0.5 - ox, py = j + 0.5 - oy;
      double v = sdf_rrect(px, py, kx - hw, ky - ext, 2 * hw, 2 * ext, 5 * u);
      double hz = sdf_rrect(px, py, kx - ext, ky - hw, 2 * ext, 2 * hw, 5 * u);
      double dist = v < hz ? v : hz;
      double a = clamp01(0.5 - dist / 2); if (a <= 0) continue;
      if (!pass) { blend_px(i, j, 0x000000, (int)(a * alpha * 0.45)); continue; }
      uint32_t c = mixc(0x2E2E35, 0x141418,
                        (int)(clamp01((py - (cy - ext)) / (2 * ext)) * 255));
      if (tl > 0) {
        double along = ((px - cx) * tx + (py - cy) * ty) / ext;
        c = mixc(c, 0x000000, (int)(clamp01(along) * 95));
        c = mixc(c, 0xFFFFFF, (int)(clamp01(-along) * 55));
      }
      /* No edge highlight line: approved D-pad has no vertical
       * highlight splitting the cross; smooth gradient + tilt only. */
      blend_px(i, j, c, (int)(a * alpha));
    }
  }
  fill_circle_grad(kx, ky, 10 * u, 0x1A1A1F, 0x2A2A31, alpha);
  fill_circle_grad(kx, ky - 1 * u, 6 * u, 0x121216, 0x222228, alpha);
  /* Genesis pad markings (user photo): small dark arrows in the four
   * DIAGONAL quadrants between the cross arms, pointing diagonally
   * out -- not at the horizontal/vertical arm ends. Stationary on
   * the dish floor, so they use cx/cy, not the tilting kx/ky. */
  for (int q = 0; q < 4; q++) {
    double sx = (q & 1) ? 1 : -1, sy = (q & 2) ? 1 : -1;
    double dx = sx * 0.7071, dy = sy * 0.7071;   /* diagonal direction */
    double px = -dy, py = dx;                    /* perpendicular */
    double dist = ext * 0.71, len = 12 * u, wid = 6 * u;
    double txp = cx + dx * (dist + len / 2), typ = cy + dy * (dist + len / 2);
    double bxp = cx + dx * (dist - len / 2), byp = cy + dy * (dist - len / 2);
    fill_triangle(txp, typ, bxp + px * wid, byp + py * wid,
                  bxp - px * wid, byp - py * wid, 0x101014, alpha);
  }
  /* Red triangle arrows OUTSIDE the ring: cardinal up/down/left/
   * right, pointing outward, bases just past the dish edge
   * (ext + 12u), tips at ext + 22u -- on the shell around the dish,
   * not in the ring band. dpad_center margin keeps tips in the bar. */
  {
    double dist = ext + 17.5 * u, len = 9 * u, wid = 7 * u;
    const double dirs[4][2] = { {0,-1}, {0,1}, {-1,0}, {1,0} };
    for (int q = 0; q < 4; q++) {
      double dx = dirs[q][0], dy = dirs[q][1];
      double px = -dy, py = dx;
      double txp = cx + dx * (dist + len / 2), typ = cy + dy * (dist + len / 2);
      double bxp = cx + dx * (dist - len / 2), byp = cy + dy * (dist - len / 2);
      fill_triangle(txp, typ, bxp + px * wid, byp + py * wid,
                    bxp - px * wid, byp - py * wid, 0xE8231A, alpha);
    }
  }
}
static void draw_controls(int w, int h) {
  draw_shells(w, h);
  int alpha = 255 * g_set.opacity / 100;
  Btn b[8]; int n = layout(b, w, h);
  draw_dpad(w, h, alpha);
  for (int i = 0; i < n; i++) {
    if (g_mode == SHELL_EDIT && (b[i].action == 1 || b[i].action == 2)) continue;
    int pressed = (g_pressed_btn == i);
    if (b[i].action == 1 || b[i].action == 2) func_pill(&b[i], b[i].label, pressed, alpha);
    else if (b[i].pad == PAD_START) start_pill(&b[i], pressed, alpha);
    else abc_button(&b[i], pressed, alpha);
  }
}

/* Menus split across both bars like the SNES ports: BACK pill both
 * bars, rounded rows, ON = accent fill, opacity slider row. Center
 * game stays uncovered. Settings about the same as SNES, adapted:
 * no CRT (engine presents the game, overlay cannot filter it) and
 * no hit haptics (no verified hit address) -- nothing fake. */
static const char *kCheats[] = { "LEVEL SELECT", "DEBUG MODE" };
#define NCHEATS 2
#define NSETTINGS 7
enum { SET_HAPTIC, SET_SIDEBAR, SET_PAD, SET_CRT, SET_OPACITY, SET_SWIPE, SET_EDIT };
static int menu_row_rect(int idx, int count, int w, int h,
                         int *x, int *y, int *rw, int *rh) {
  int u = h / 390; if (u < 1) u = 1;
  int sb = sidebar_w(w, h), half = (count + 1) / 2;
  *rw = sb - 20 * u; *rh = 46 * u;
  *x = (idx < half ? 10 * u : w - sb + 10 * u);
  *y = 78 * u + (idx % half) * 58 * u;
  return idx < half ? 0 : 1;
}
static void back_pill(int cx, int w, int h, int alpha) {
  int u = h / 390; if (u < 1) u = 1;
  int sb = sidebar_w(w, h), pw = sb - 24 * u;
  Btn b = { cx, 30 * u, 0, pw, 38 * u, "BACK", 3, 0 };
  func_pill(&b, "BACK", 0, alpha);
}
static void draw_menu(int w, int h, int mode) {
  int u = h / 390; if (u < 1) u = 1;
  int sb = sidebar_w(w, h);
  int count = mode == SHELL_CHEATS ? NCHEATS : NSETTINGS;
  draw_shells(w, h);
  if (g_set.style == STYLE_NONE) { /* floating rows on black bars */
    fill_rect(0, 0, sb, h, 0x000000, 235);
    fill_rect(w - sb, 0, sb, h, 0x000000, 235);
  }
  int alpha = 255 * g_set.opacity / 100;
  back_pill(sb / 2, w, h, alpha);
  back_pill(w - sb / 2, w, h, alpha);
  for (int i = 0; i < count; i++) {
    int x, y, rw, rh; menu_row_rect(i, count, w, h, &x, &y, &rw, &rh);
    int on = 0; char label[48];
    if (mode == SHELL_CHEATS) {
      snprintf(label, sizeof label, "%s", kCheats[i]);
    } else if (i == SET_HAPTIC) {
      on = g_set.haptics; snprintf(label, sizeof label, "BTN HAPTIC %s", on ? "ON" : "OFF");
    } else if (i == SET_SIDEBAR) {
      snprintf(label, sizeof label, "SIDE:%s",
               g_set.style == STYLE_WHITE ? "WHITE" : g_set.style == STYLE_DARK ? "DARK" : "NONE");
    } else if (i == SET_PAD) {
      snprintf(label, sizeof label, "PAD:%s", g_set.pad == PAD_MEGADRIVE ? "MEGA" : "GENESIS");
    } else if (i == SET_CRT) {
      on = g_set.crt; snprintf(label, sizeof label, "CRT %s", on ? "ON" : "OFF");
    } else if (i == SET_OPACITY) {
      snprintf(label, sizeof label, "OPACITY %d", g_set.opacity);
    } else if (i == SET_SWIPE) {
      on = g_set.swipe; snprintf(label, sizeof label, "SWIPE %s", on ? "ON" : "OFF");
    } else snprintf(label, sizeof label, "EDIT LAYOUT");
    if (on) fill_rrect(x, y, rw, rh, 14 * u, accent_top(), accent_bot(), 0, 1, alpha);
    else if (darkish()) fill_rrect(x, y, rw, rh, 14 * u, 0x2C2C33, 0x1A1A1F, 0, 1, alpha);
    else fill_rrect(x, y, rw, rh, 14 * u, 0xE2E2E6, 0xB2B2B9, 0, 1, alpha);
    int cy = y + rh / 2 - (mode == SHELL_SETTINGS && i == SET_OPACITY ? 9 * u : 0);
    draw_text_fit(x + rw / 2, cy, label, 42 * u, rw - 18 * u,
                  on ? 0xFFFFFF : ink_rgb(), alpha);
    if (mode == SHELL_SETTINGS && i == SET_OPACITY) {
      double tx = x + 16 * u, tw = rw - 32 * u, ty = y + rh - 13 * u;
      stroke_segment(tx, ty, tx + tw, ty, 4 * u,
                     darkish() ? 0x2B2B32 : 0x8F8F97, alpha);
      double t = (g_set.opacity - 20) / 80.0;
      stroke_segment(tx, ty, tx + tw * t, ty, 4 * u, accent_top(), alpha);
      fill_circle_grad(tx + tw * t, ty, 8 * u, 0xFF6B62, accent_bot(), alpha);
    }
    if (mode == SHELL_CHEATS)
      draw_text_c(x + rw / 2, y + rh + 22 * u, "TITLE SCREEN CODE", 34 * u,
                  ink_rgb(), alpha * 3 / 4);
  }
}
static void group_outline(double x, double y, double w, double h, int u) {
  for (double t = 0; t < w; t += 12 * u) {
    stroke_segment(x + t, y, x + fmin(t + 6 * u, w), y, 2 * u, 0x00FF66, 255);
    stroke_segment(x + t, y + h, x + fmin(t + 6 * u, w), y + h, 2 * u, 0x00FF66, 255);
  }
  for (double t = 0; t < h; t += 12 * u) {
    stroke_segment(x, y + t, x, y + fmin(t + 6 * u, h), 2 * u, 0x00FF66, 255);
    stroke_segment(x + w, y + t, x + w, y + fmin(t + 6 * u, h), 2 * u, 0x00FF66, 255);
  }
}
static void draw_edit_bar(int w, int h) {
  int u = h / 390; if (u < 1) u = 1;
  int sb = sidebar_w(w, h);
  draw_controls(w, h);
  int alpha = 255 * g_set.opacity / 100;
  int pw = sb - 24 * u;
  Btn done = { sb / 2, 30 * u, 0, pw, 38 * u, "DONE", 4, 0 };
  Btn reset = { w - sb / 2, 30 * u, 0, pw, 38 * u, "RESET", 5, 0 };
  fill_rrect(done.x - pw / 2.0, done.y - 19 * u, pw, 38 * u, 19 * u,
             accent_top(), accent_bot(), 0, 1, alpha);
  draw_text_c(done.x, done.y, "DONE", 52 * u, 0xFFFFFF, alpha);
  func_pill(&reset, "RESET", 0, alpha);
  /* dashed outlines around each draggable group, bars only */
  int cx, cy, r; dpad_center(w, h, &cx, &cy, &r);
  group_outline(cx - r - 12 * u, cy - r - 12 * u, 2 * (r + 12 * u), 2 * (r + 12 * u), u);
  Btn b[8]; layout(b, w, h);
  group_outline(b[2].x - b[2].r - 6 * u, b[4].y - b[4].r - 6 * u,
                (b[4].x + b[4].r) - (b[2].x - b[2].r) + 12 * u,
                (b[2].y + b[2].r) - (b[4].y - b[4].r) + 12 * u, u);
  group_outline(b[5].x - b[5].w / 2 - 4 * u, b[5].y - 44 * u,
                b[5].w + 8 * u, 68 * u, u);
  draw_text_c(sb / 2, 78 * u, "DRAG", 40 * u, ink_rgb(), alpha * 3 / 4);
}
/* CRT filter: scanlines over the game rect only (live), plus the
 * engine GENESIS_SCREEN=crt color model set at boot from this
 * setting (ios/sonic_overlay.m). Bars/controls never filtered. */
static void draw_crt(int w, int h) {
  if (!g_set.crt) return;
  int gw = h * 4 / 3, gx = (w - gw) / 2;
  int period = h / 224; if (period < 2) period = 2;
  for (int j = 0; j < h; j++) {
    int ph = j % (period * 2);
    int a = ph >= period ? 92 : 26;
    for (int i = gx; i < gx + gw; i++) blend_px(i, j, 0x000000, a);
  }
  /* slight vignette at game edges */
  for (int i = 0; i < gw; i++) {
    int edge = i < gw / 2 ? i : gw - 1 - i;
    int a = edge < 40 ? (40 - edge) * 2 : 0;
    if (a) for (int j = 0; j < h; j++) blend_px(gx + i, j, 0x000000, a);
  }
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
    draw_shells(fb_w, fb_h);
    return;
  }
  draw_crt(fb_w, fb_h);
  if (g_mode == SHELL_CHEATS || g_mode == SHELL_SETTINGS) draw_menu(fb_w, fb_h, g_mode);
  else if (g_mode == SHELL_EDIT) draw_edit_bar(fb_w, fb_h);
  else draw_controls(fb_w, fb_h);
}
void sonic_shell_render_overlay(uint32_t *fb, int fb_w, int fb_h) {
  g_fb = fb; g_w = fb_w; g_h = fb_h;
  for (int i = 0; i < fb_w * fb_h; i++) fb[i] = 0;
  if (g_mode != SHELL_NOROM) draw_crt(fb_w, fb_h);
  if (g_mode == SHELL_CHEATS || g_mode == SHELL_SETTINGS) draw_menu(fb_w, fb_h, g_mode);
  else if (g_mode == SHELL_EDIT) draw_edit_bar(fb_w, fb_h);
  else if (g_mode != SHELL_NOROM) draw_controls(fb_w, fb_h);
}

/* ---------- touch ---------- */
static void queue_macro(const uint16_t *seq, int n) {
  g_macro_len = 0; g_macro_pos = 0; g_macro_left = 0;
  for (int i = 0; i < n && g_macro_len < 22; i++) {
    g_macro[g_macro_len++] = (struct MacroStep){ seq[i], 10 };
    g_macro[g_macro_len++] = (struct MacroStep){ 0, 8 };
  }
  sonic_shell_log("[cheat] macro queued steps=%d", n);
}
static void cheat_press(int idx) {
  /* Built-in title-screen codes, cross-checked two sources.
   * LEVEL SELECT: Up Down Left Right, hold A + Start.
   * DEBUG MODE: Up C Down C Left C Right C, hold A + Start, keep A held.
   * User must be on title screen; macro inputs like by hand. */
  static const uint16_t level[] = { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_A|PAD_START };
  static const uint16_t debug[] = { PAD_UP, PAD_C, PAD_DOWN, PAD_C, PAD_LEFT, PAD_C, PAD_RIGHT, PAD_C, PAD_A|PAD_START, PAD_A, PAD_A };
  if (idx == 0) queue_macro(level, 5); else queue_macro(debug, 11);
  g_mode = SHELL_CONTROLS;
}
static void setting_press(int idx) {
  if (idx == SET_HAPTIC) g_set.haptics = !g_set.haptics;
  else if (idx == SET_SIDEBAR) g_set.style = (g_set.style + 1) % 3;
  else if (idx == SET_PAD) g_set.pad = g_set.pad == PAD_GENESIS ? PAD_MEGADRIVE : PAD_GENESIS;
  else if (idx == SET_SWIPE) g_set.swipe = !g_set.swipe;
  else if (idx == SET_CRT) g_set.crt = !g_set.crt;
  else if (idx == SET_EDIT) { g_mode = SHELL_EDIT; return; }
  else return; /* opacity is slider-drag */
  save_settings();
  sonic_shell_log("[set] style=%d pad=%d opacity=%d swipe=%d haptics=%d crt=%d",
                  g_set.style, g_set.pad, g_set.opacity, g_set.swipe, g_set.haptics, g_set.crt);
}
static int g_slider = 0;
static void opacity_from_x(int x, int w, int h) {
  int u = h / 390; if (u < 1) u = 1;
  int rx, ry, rw, rh; menu_row_rect(SET_OPACITY, NSETTINGS, w, h, &rx, &ry, &rw, &rh);
  double tx = rx + 16 * u, tw = rw - 32 * u;
  double t = clamp01((x - tx) / tw);
  g_set.opacity = 20 + (int)lround(t * 80);
}
static int hit_btn(int x, int y, int w, int h) {
  Btn b[8]; int n = layout(b, w, h); int best = -1; long bd = 1L << 60;
  for (int i = 0; i < n; i++) {
    long dx = x - b[i].x, dy = y - b[i].y, d = dx * dx + dy * dy;
    if (b[i].w > 0) { /* pill rect, expanded */
      if (labs(dx) <= b[i].w / 2 + 10 && labs(dy) <= b[i].h / 2 + 12 && d < bd) {
        bd = d; best = i; }
    } else {
      long rr = (long)(b[i].r + 14) * (b[i].r + 14);
      if (d <= rr && d < bd) { bd = d; best = i; }
    }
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
void sonic_touch_unmap(float fx, float fy, int vx, int vy, int vw, int vh,
                       int *x, int *y) {
  *x = vx + (int)(fx * vw);
  *y = vy + (int)(fy * vh);
}
static void touch_aggregate(int w, int h) {
  Btn b[8]; layout(b, w, h);
  g_pad = 0; g_pressed_dir = 0; g_pressed_btn = -1;
  for (int i = 0; i < 4; i++) if (g_touch[i].active) {
    g_pressed_dir |= g_touch[i].dir;
    g_pad |= (uint16_t)g_touch[i].dir;
    if (g_touch[i].btn >= 0) {
      g_pressed_btn = g_touch[i].btn;
      if (b[g_touch[i].btn].action == 0) g_pad |= b[g_touch[i].btn].pad;
    }
  }
}
int sonic_shell_touch_id(int phase, int x, int y, int w, int h,
                         long long id) {
  int u = h / 390; if (u < 1) u = 1;
  if (g_mode == SHELL_CHEATS || g_mode == SHELL_SETTINGS) {
    int sb = sidebar_w(w, h);
    if (phase == 1 && g_slider) { opacity_from_x(x, w, h); return 0; }
    if (phase == 2) { if (g_slider) { g_slider = 0; save_settings(); } return 0; }
    if (phase != 0) return 0;
    if (y < 56 * u && (x < sb || x > w - sb)) {
      g_mode = SHELL_CONTROLS; sonic_shell_log("[ui] BACK -> controls"); return 1; }
    int count = g_mode == SHELL_CHEATS ? NCHEATS : NSETTINGS;
    for (int i = 0; i < count; i++) {
      int rx, ry, rw, rh; menu_row_rect(i, count, w, h, &rx, &ry, &rw, &rh);
      if (x >= rx && x < rx + rw && y >= ry && y < ry + rh) {
        if (g_mode == SHELL_CHEATS) cheat_press(i);
        else if (i == SET_OPACITY) { g_slider = 1; opacity_from_x(x, w, h); }
        else setting_press(i);
        return 1; }
    }
    return 0;
  }
  if (g_mode == SHELL_EDIT) {
    if (phase == 0) {
      int sb = sidebar_w(w, h);
      if (y < 56 * u && x < sb) { g_mode = SHELL_CONTROLS; save_settings();
        sonic_shell_log("[ui] layout DONE"); return 1; }
      if (y < 56 * u && x > w - sb) { memset(g_set.dx,0,sizeof g_set.dx);
        memset(g_set.dy,0,sizeof g_set.dy); save_settings(); return 1; }
      int cx, cy, r; dpad_center(w, h, &cx, &cy, &r);
      if (abs(x-cx) < r+20 && abs(y-cy) < r+20) g_edit_group = 0;
      else if (x > w - sb && y > h/2) g_edit_group = 1;
      else if (x > w - sb && y >= 56*u) g_edit_group = 2;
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
  /* controls / no-rom: per-finger slots, aggregate pad+press state */
  int slot = -1;
  for (int i = 0; i < 4; i++)
    if (g_touch[i].active && g_touch[i].id == id) slot = i;
  if (phase == 2) {
    if (slot >= 0) g_touch[slot].active = 0;
    touch_aggregate(w, h);
    return 0;
  }
  if (slot < 0) {
    if (phase != 0) return 0;
    for (int i = 0; i < 4; i++) if (!g_touch[i].active) { slot = i; break; }
    if (slot < 0) return 0;
    g_touch[slot].active = 1; g_touch[slot].id = id;
    g_touch[slot].dir = 0; g_touch[slot].btn = -1;
  }
  if (phase == 1 && !g_set.swipe) return 0;
  int dir = dpad_dir(x, y, w, h);
  int btn = dir ? -1 : hit_btn(x, y, w, h);
  int changed = (dir != g_touch[slot].dir) || (btn != g_touch[slot].btn);
  g_touch[slot].dir = dir; g_touch[slot].btn = btn;
  Btn b[8]; layout(b, w, h);
  if (phase == 0 && btn >= 0 && b[btn].action != 0) {
    int action = b[btn].action;
    memset(g_touch, 0, sizeof g_touch);
    g_pressed_btn = -1; g_pressed_dir = 0; g_pad = 0;
    g_mode = action == 1 ? SHELL_CHEATS : SHELL_SETTINGS;
    sonic_shell_log("[ui] %s popup", action == 1 ? "CHEAT" : "SET");
    return 1;
  }
  touch_aggregate(w, h);
  return changed && (dir || btn >= 0) ? 1 : 0;
}
int sonic_shell_touch(int phase, int x, int y, int w, int h) {
  return sonic_shell_touch_id(phase, x, y, w, h, 0);
}
