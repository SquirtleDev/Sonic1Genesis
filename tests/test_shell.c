#include "../src/sonic_shell.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int fails = 0;
#define CHECK(c, m) do { printf("%s %s\n", (c) ? "PASS" : "FAIL", m); if (!(c)) fails++; } while (0)
int main(int argc, char **argv) {
  const char *docs = argc > 1 ? argv[1] : "/tmp/sonic-docs";
  const char *rompath = argc > 2 ? argv[2] : NULL;
  sonic_shell_init(docs);
  CHECK(sonic_shell_mode() == SHELL_NOROM, "boots to no-ROM screen");
  if (rompath) {
    FILE *f = fopen(rompath, "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc(n); if (fread(d, 1, n, f) != (size_t)n) return 2; fclose(f);
    char msg[128]; int rc = sonic_rom_check(d, n, msg, sizeof msg);
    printf("rom check: %s\n", msg);
    CHECK(rc == 0, "supplied ROM is Sonic 1 REV00 crc f9394e97");
    d[1000] ^= 1; CHECK(sonic_rom_check(d, n, msg, sizeof msg) != 0, "corrupted ROM rejected");
    free(d);
  }
  sonic_shell_set_rom_present(1);
  int W = 844, H = 390;
  uint32_t *fb = malloc(W * H * 4), *game = malloc(320 * 224 * 4);
  for (int i = 0; i < 320 * 224; i++) game[i] = 0xFF2040C0u; /* solid test frame, not gameplay */
  sonic_shell_render(fb, W, H, game);
  /* game rect exact 4:3 full height: gw=520 gx=162, corners are game color */
  CHECK(fb[162] == 0xFF2040C0u && fb[162 + 519] == 0xFF2040C0u, "4:3 full-height game rect");
  CHECK((fb[0]>>24) == 0xFFu, "sidebar shell opaque, game untouched");
  /* CHEAT popup single-fire, BACK closes to controls only */
  sonic_shell_touch(0, 81, 30, W, H); sonic_shell_touch(2, 81, 30, W, H);
  CHECK(sonic_shell_mode() == SHELL_CHEATS, "CHEAT tap opens cheat popup");
  sonic_shell_touch(0, 81, 30, W, H);
  CHECK(sonic_shell_mode() == SHELL_CONTROLS, "BACK closes to controls");
  /* SET popup */
  sonic_shell_touch(0, W - 81, 30, W, H); sonic_shell_touch(2, W - 81, 30, W, H);
  CHECK(sonic_shell_mode() == SHELL_SETTINGS, "SET tap opens settings");
  sonic_shell_touch(0, W - 81, 30, W, H);
  CHECK(sonic_shell_mode() == SHELL_CONTROLS, "BACK from settings");
  /* D-pad + face + swipe */
  sonic_shell_touch(0, 140, H - 104, W, H);
  CHECK(sonic_shell_pad() & PAD_RIGHT, "dpad right");
  sonic_shell_touch(1, 709, H - 93, W, H);
  CHECK(sonic_shell_pad() & PAD_A, "swipe to A (arc low-left)");
  sonic_shell_touch(2, 0, 0, W, H);
  CHECK(sonic_shell_pad() == 0, "release clears pad");
  /* A/B/C Genesis arc, no overlap: r=25, centers A(709,H-93) B(763,H-118)
   * C(817,H-143), center distance ~59 > diameter 50, all in right bar */
  sonic_shell_touch(0, 817, H - 143, W, H);
  CHECK(sonic_shell_pad() & PAD_C, "C arc high-right in right bar");
  sonic_shell_touch(1, 763, H - 118, W, H);
  CHECK(sonic_shell_pad() & PAD_B, "swipe to B in right bar");
  sonic_shell_touch(1, 763, 128, W, H);
  CHECK(sonic_shell_pad() & PAD_START, "START in right bar");
  sonic_shell_touch(2, 0, 0, W, H);
  /* game rect untouched by controls: center + corners stay game color */
  sonic_shell_render(fb, W, H, game);
  CHECK(fb[W/2 + W*(H/2)] == 0xFF2040C0u && fb[162 + W*(H-1)] == 0xFF2040C0u
        && fb[681] == 0xFF2040C0u, "no control pixels over game rect");
  /* settings rows: PAD STYLE cycles, opacity slider drags */
  sonic_shell_touch(0, W - 81, 30, W, H); sonic_shell_touch(2, W - 81, 30, W, H);
  sonic_shell_touch(0, 81, 217, W, H); /* PAD STYLE row left bar */
  CHECK(sonic_shell_settings()->pad == PAD_MEGADRIVE, "pad style -> Mega Drive");
  sonic_shell_touch(0, W - 81, 101, W, H); /* OPACITY slider right bar */
  sonic_shell_touch(1, W - 30, 101, W, H); sonic_shell_touch(2, W - 30, 101, W, H);
  CHECK(sonic_shell_settings()->opacity > 80, "opacity slider drag");
  sonic_shell_touch(0, 81, 30, W, H); /* BACK */
  CHECK(sonic_shell_mode() == SHELL_CONTROLS, "BACK after settings edits");
  /* cheat macro queues */
  sonic_shell_touch(0, 81, 30, W, H); sonic_shell_touch(2, 81, 30, W, H);
  sonic_shell_touch(0, 81, 101, W, H); /* LEVEL SELECT row, left bar */
  CHECK(sonic_shell_macro_pad() == PAD_UP, "level-select macro starts Up");
  /* SDL logical-size touch remap: iPhone 14 output 1688x780, engine
   * logical 320x224 -> viewport x=287 w=1114. Bar touches arrive
   * x<0 / x>1; unmap must recover physical pixels (device bug:
   * all sidebar buttons dead). */
  { int x, y;
    sonic_touch_unmap(-0.112f, 0.5f, 287, 0, 1114, 780, &x, &y);
    CHECK(x > 150 && x < 175 && y == 390, "unmap left-bar touch x<0");
    sonic_touch_unmap(1.022f, 0.5f, 287, 0, 1114, 780, &x, &y);
    CHECK(x > 1410 && x < 1445, "unmap right-bar touch x>1");
    sonic_touch_unmap(0.5f, 0.5f, 287, 0, 1114, 780, &x, &y);
    CHECK(x == 844 && y == 390, "unmap center"); }
  /* multitouch: D-pad held by finger 1, A by finger 2, release A
   * keeps D-pad (run + jump) */
  sonic_shell_touch_id(0, 140, H - 104, W, H, 11);
  sonic_shell_touch_id(0, 709, H - 93, W, H, 22);
  CHECK((sonic_shell_pad() & PAD_RIGHT) && (sonic_shell_pad() & PAD_A),
        "multitouch dpad+A together");
  sonic_shell_touch_id(2, 709, H - 93, W, H, 22);
  CHECK((sonic_shell_pad() & PAD_RIGHT) && !(sonic_shell_pad() & PAD_A),
        "release A keeps dpad");
  sonic_shell_touch_id(2, 140, H - 104, W, H, 11);
  CHECK(sonic_shell_pad() == 0, "release all clears pad");
  /* device scale 1688x780 (u=2): unmapped bar pixels hit buttons */
  { int x, y;
    sonic_touch_unmap(-0.006f, 0.733f, 287, 0, 1114, 780, &x, &y);
    sonic_shell_touch_id(0, x, y, 1688, 780, 33);
    CHECK(sonic_shell_pad() & PAD_RIGHT, "device-scale dpad right via unmap");
    sonic_shell_touch_id(2, x, y, 1688, 780, 33);
    sonic_touch_unmap(1.022f, 0.779f, 287, 0, 1114, 780, &x, &y);
    sonic_shell_touch_id(0, x, y, 1688, 780, 44);
    CHECK(sonic_shell_pad() & PAD_A, "device-scale A via unmap");
    sonic_shell_touch_id(2, x, y, 1688, 780, 44); }
  /* solid shell + press animation + CRT + debug macro sequence */
  sonic_shell_render(fb, W, H, game);
  CHECK(fb[2] == fb[2 + W * (H - 3)] && fb[W - 3] == fb[2],
        "solid sidebar background both bars");
  uint32_t a_unpressed = fb[709 + W * (H - 110)];
  sonic_shell_touch_id(0, 709, H - 93, W, H, 55);
  sonic_shell_render(fb, W, H, game);
  CHECK(fb[709 + W * (H - 110)] != a_unpressed, "A press animation changes pixels");
  sonic_shell_touch_id(2, 709, H - 93, W, H, 55);
  sonic_shell_touch(0, W - 81, 30, W, H); sonic_shell_touch(2, W - 81, 30, W, H);
  sonic_shell_touch(0, 81, 275, W, H); /* CRT row left bar */
  CHECK(sonic_shell_settings()->crt == 1, "CRT setting toggles on");
  sonic_shell_render(fb, W, H, game);
  CHECK(fb[W/2 + W*(H/2)] != 0xFF2040C0u, "CRT scanlines filter game rect");
  sonic_shell_touch(0, 81, 275, W, H);
  CHECK(sonic_shell_settings()->crt == 0, "CRT setting toggles off");
  sonic_shell_touch(0, 81, 30, W, H); /* BACK */
  sonic_shell_touch(0, 81, 30, W, H); sonic_shell_touch(2, 81, 30, W, H);
  sonic_shell_touch(0, W - 81, 101, W, H); /* DEBUG MODE row right bar */
  { uint16_t seq[16]; int n = 0; uint16_t prev = 0;
    for (int i = 0; i < 400; i++) { uint16_t m = sonic_shell_macro_pad();
      if (m && m != prev && n < 16) seq[n++] = m; prev = m; }
    CHECK(n >= 9 && seq[0]==PAD_UP && seq[1]==PAD_C && seq[2]==PAD_DOWN &&
          seq[3]==PAD_C && seq[4]==PAD_LEFT && seq[5]==PAD_C &&
          seq[6]==PAD_RIGHT && seq[7]==PAD_C &&
          seq[8]==(PAD_A|PAD_START), "debug macro Up C Down C Left C Right C A+Start"); }
  /* screenshot PPM */
  sonic_shell_render(fb, W, H, game);
  char path[512]; snprintf(path, sizeof path, "%s/controls.ppm", docs);
  FILE *o = fopen(path, "wb"); fprintf(o, "P6\n%d %d\n255\n", W, H);
  for (int i = 0; i < W * H; i++) { uint8_t rgb[3] = { fb[i] >> 16, fb[i] >> 8, fb[i] }; fwrite(rgb, 1, 3, o); }
  fclose(o);
  printf("screenshot %s fails=%d\n", path, fails);
  return fails ? 1 : 0;
}
