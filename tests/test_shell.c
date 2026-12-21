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
  sonic_shell_touch(1, 713, H - 86, W, H);
  CHECK(sonic_shell_pad() & PAD_A, "swipe to A (arc low-left)");
  sonic_shell_touch(2, 0, 0, W, H);
  CHECK(sonic_shell_pad() == 0, "release clears pad");
  /* A/B/C Genesis arc, no overlap: r=25, centers A(713,H-86) B(763,H-112)
   * C(813,H-138), center distance ~56 > diameter 50, all in right bar */
  sonic_shell_touch(0, 813, H - 138, W, H);
  CHECK(sonic_shell_pad() & PAD_C, "C arc high-right in right bar");
  sonic_shell_touch(1, 763, H - 112, W, H);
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
  /* screenshot PPM */
  sonic_shell_render(fb, W, H, game);
  char path[512]; snprintf(path, sizeof path, "%s/controls.ppm", docs);
  FILE *o = fopen(path, "wb"); fprintf(o, "P6\n%d %d\n255\n", W, H);
  for (int i = 0; i < W * H; i++) { uint8_t rgb[3] = { fb[i] >> 16, fb[i] >> 8, fb[i] }; fwrite(rgb, 1, 3, o); }
  fclose(o);
  printf("screenshot %s fails=%d\n", path, fails);
  return fails ? 1 : 0;
}
