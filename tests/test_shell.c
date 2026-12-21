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
  CHECK(fb[0] == 0xFF000000u, "side area black");
  /* CHEAT popup single-fire, BACK closes to controls only */
  sonic_shell_touch(0, 54, 26, W, H); sonic_shell_touch(2, 54, 26, W, H);
  CHECK(sonic_shell_mode() == SHELL_CHEATS, "CHEAT tap opens cheat popup");
  sonic_shell_touch(0, 70, 26, W, H);
  CHECK(sonic_shell_mode() == SHELL_CONTROLS, "BACK closes to controls");
  /* SET popup */
  sonic_shell_touch(0, W - 54, 26, W, H); sonic_shell_touch(2, W - 54, 26, W, H);
  CHECK(sonic_shell_mode() == SHELL_SETTINGS, "SET tap opens settings");
  sonic_shell_touch(0, W - 70, 26, W, H);
  CHECK(sonic_shell_mode() == SHELL_CONTROLS, "BACK from settings");
  /* D-pad + face + swipe */
  sonic_shell_touch(0, 150, H - 104, W, H);
  CHECK(sonic_shell_pad() & PAD_RIGHT, "dpad right");
  sonic_shell_touch(1, W - 196, H - 78, W, H);
  CHECK(sonic_shell_pad() & PAD_A, "swipe to A");
  sonic_shell_touch(2, 0, 0, W, H);
  CHECK(sonic_shell_pad() == 0, "release clears pad");
  /* cheat macro queues */
  sonic_shell_touch(0, 54, 26, W, H); sonic_shell_touch(2, 54, 26, W, H);
  sonic_shell_touch(0, W/4, 110, W, H); /* LEVEL SELECT */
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
