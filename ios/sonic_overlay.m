/* Sonic1Genesis iOS entry + overlay.
 *
 * SDL2main owns UIApplicationMain and calls SDL_main below. Flow:
 *   1. Shell init (GENESIS.log fresh in Documents).
 *   2. ROM already in Documents and valid REV00 -> straight to engine.
 *   3. No/invalid ROM -> SDL no-ROM screen (real shell render), tap
 *      opens the document picker in copy mode (asCopy:YES, never
 *      open-in-place -- fixes picker not responding on Open), the
 *      selected file is copied to Documents/Inbox/<original name>
 *      (viewable in Files > On My iPhone > Sonic 1 > Inbox),
 *      validated from that Inbox copy (size+header+CRC32), then
 *      imported to Documents/sonic1.md. A valid ROM already sitting
 *      in Inbox is imported on boot too.
 *   4. Engine runner main (renamed genesis_runner_main by
 *      scripts/patch-engine-ios.py) with the ROM as positional arg,
 *      GENESIS_USER_DIR=Documents so saves/settings land in Documents,
 *      launcher off. Overlay hooks feed touch + pad + present.
 * No ROM or ROM-derived code is in the app bundle. */
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>
#include <stdlib.h>
#include <string.h>
#include "../src/sonic_shell.h"
#include "sonic_ios.h"

extern int genesis_runner_main(int argc, char *argv[]);

static NSString *docs_dir(void) {
  return NSSearchPathForDirectoriesInDomains(
      NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
}
static NSString *rom_path(void) {
  return [docs_dir() stringByAppendingPathComponent:@"sonic1.md"];
}
static NSString *inbox_dir(void) {
  NSString *inbox = [docs_dir() stringByAppendingPathComponent:@"Inbox"];
  [NSFileManager.defaultManager createDirectoryAtPath:inbox
                          withIntermediateDirectories:YES
                                           attributes:nil
                                                error:nil];
  return inbox;
}
/* Copy a picked file into Documents/Inbox under its original name
 * (unique-ified on collision, never overwriting). Returns the Inbox
 * path, or nil. This is the copy-to-Inbox import: the picker is
 * presented with asCopy:YES and we never read the original in place. */
static NSString *copy_to_inbox(NSURL *url) {
  NSString *name = url.lastPathComponent;
  if (!name.length) name = @"imported-rom.md";
  NSString *dest = [inbox_dir() stringByAppendingPathComponent:name];
  NSFileManager *fm = NSFileManager.defaultManager;
  if ([fm fileExistsAtPath:dest]) {
    NSString *base = [name stringByDeletingPathExtension];
    NSString *ext = name.pathExtension;
    for (int i = 1;; i++) {
      NSString *cand = ext.length
          ? [NSString stringWithFormat:@"%@ (%d).%@", base, i, ext]
          : [NSString stringWithFormat:@"%@ (%d)", base, i];
      dest = [inbox_dir() stringByAppendingPathComponent:cand];
      if (![fm fileExistsAtPath:dest]) break;
    }
  }
  BOOL scoped = [url startAccessingSecurityScopedResource];
  NSError *err = nil;
  BOOL ok = [fm copyItemAtURL:url
                        toURL:[NSURL fileURLWithPath:dest]
                        error:&err];
  if (scoped) [url stopAccessingSecurityScopedResource];
  sonic_shell_log("[rom] inbox copy %s -> %s ok=%d %s",
                  url.path.UTF8String, dest.UTF8String, (int)ok,
                  err ? err.localizedDescription.UTF8String : "");
  return ok ? dest : nil;
}
/* Validate the Inbox copy and import it to Documents/sonic1.md. */
static int import_from_inbox_path(NSString *path) {
  NSData *d = [NSData dataWithContentsOfFile:path];
  char msg[128];
  int rc = d ? sonic_rom_check(d.bytes, d.length, msg, sizeof msg) : -1;
  sonic_shell_log("[rom] import from inbox %s rc=%d %s",
                  path.UTF8String, rc, d ? msg : "unreadable");
  if (rc == 0 && [d writeToFile:rom_path() atomically:YES]) return 1;
  return 0;
}
/* Boot: a valid ROM already in Documents/Inbox imports itself. */
static int import_from_inbox_scan(void) {
  NSArray<NSString *> *files = [NSFileManager.defaultManager
      contentsOfDirectoryAtPath:inbox_dir() error:nil];
  for (NSString *name in files) {
    NSString *ext = name.pathExtension.lowercaseString;
    if (![@[ @"md", @"bin", @"gen" ] containsObject:ext]) continue;
    if (import_from_inbox_path(
            [inbox_dir() stringByAppendingPathComponent:name]))
      return 1;
  }
  return 0;
}
static int stored_rom_valid(void) {
  NSData *d = [NSData dataWithContentsOfFile:rom_path()];
  if (!d) return 0;
  char msg[128];
  int rc = sonic_rom_check(d.bytes, d.length, msg, sizeof msg);
  sonic_shell_log("[rom] stored check rc=%d %s", rc, msg);
  return rc == 0;
}

/* ---------- document picker (no-ROM screen) ---------- */
@interface SonicPicker : NSObject <UIDocumentPickerDelegate>
@property (nonatomic) BOOL done;
@property (nonatomic) BOOL picked;
@end
@implementation SonicPicker
- (void)documentPicker:(UIDocumentPickerViewController *)c
    didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
  NSURL *url = urls.firstObject;
  if (url) {
    /* Copy to Documents/Inbox first, import from there. Never read
     * the picked file in place. */
    NSString *inbox_copy = copy_to_inbox(url);
    if (inbox_copy && import_from_inbox_path(inbox_copy))
      self.picked = YES;
  }
  self.done = YES;
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)c {
  self.done = YES;
}
@end

static void present_picker(SDL_Window *window, SonicPicker *picker) {
  SDL_SysWMinfo info;
  SDL_VERSION(&info.version);
  if (!SDL_GetWindowWMInfo(window, &info)) return;
  UIWindow *uiwin = info.info.uikit.window;
  UIViewController *root = uiwin.rootViewController;
  if (!root || root.presentedViewController) return;
  NSMutableArray *types = [NSMutableArray array];
  for (NSString *ext in @[ @"md", @"bin", @"gen" ]) {
    UTType *ut = [UTType typeWithFilenameExtension:ext];
    if (ut) [types addObject:ut];
  }
  [types addObject:UTTypeData];
  UIDocumentPickerViewController *vc =
      [[UIDocumentPickerViewController alloc]
          initForOpeningContentTypes:types asCopy:YES];
  vc.delegate = picker;
  picker.done = NO;
  picker.picked = NO;
  [root presentViewController:vc animated:YES completion:nil];
}

/* SDL no-ROM loop: renders the real shell screen until a valid ROM
 * is imported. Returns 1 when sonic1.md is ready, 0 on quit. */
static int run_no_rom_screen(void) {
  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    sonic_shell_log("[boot] SDL_Init failed: %s", SDL_GetError());
    return 0;
  }
  SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
  SDL_Window *window = SDL_CreateWindow(
      "Sonic 1", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 844, 390,
      SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN_DESKTOP |
          SDL_WINDOW_ALLOW_HIGHDPI);
  SDL_Renderer *renderer =
      window ? SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED) : NULL;
  if (!window || !renderer) {
    sonic_shell_log("[boot] no-ROM window failed: %s", SDL_GetError());
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
  }
  sonic_shell_set_rom_present(0);
  SonicPicker *picker = [SonicPicker new];
  SDL_Texture *tex = NULL;
  int tex_w = 0, tex_h = 0, ready = 0, running = 1;
  while (running && !ready) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) running = 0;
      if (ev.type == SDL_FINGERDOWN &&
          ev.tfinger.touchId != SDL_MOUSE_TOUCHID)
        present_picker(window, picker);
    }
    if (picker.done && picker.picked && stored_rom_valid()) ready = 1;
    /* Let UIKit run the picker presentation/animation. */
    [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                             beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.001]];
    int ow = 0, oh = 0;
    SDL_GetRendererOutputSize(renderer, &ow, &oh);
    if (ow < 10 || oh < 10) { SDL_Delay(16); continue; }
    if (!tex || tex_w != ow || tex_h != oh) {
      if (tex) SDL_DestroyTexture(tex);
      tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                              SDL_TEXTUREACCESS_STREAMING, ow, oh);
      tex_w = ow; tex_h = oh;
      if (!tex) { SDL_Delay(16); continue; }
    }
    uint32_t *fb = malloc((size_t)ow * oh * 4);
    sonic_shell_render(fb, ow, oh, NULL);
    SDL_UpdateTexture(tex, NULL, fb, ow * 4);
    free(fb);
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, tex, NULL, NULL);
    SDL_RenderPresent(renderer);
    SDL_Delay(16);
  }
  if (tex) SDL_DestroyTexture(tex);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return ready;
}

/* ---------- overlay hooks (patched runner calls these) ---------- */
static SDL_Texture *g_overlay_tex = NULL;
static int g_overlay_w = 0, g_overlay_h = 0;
static int g_touch_log_left = 12;

void sonic_ios_handle_event(const SDL_Event *ev, SDL_Renderer *renderer) {
  int phase;
  if (ev->type == SDL_FINGERDOWN) phase = 0;
  else if (ev->type == SDL_FINGERMOTION) phase = 1;
  else if (ev->type == SDL_FINGERUP) phase = 2;
  else return;
  if (ev->tfinger.touchId == SDL_MOUSE_TOUCHID) return;
  int ow = 0, oh = 0;
  SDL_GetRendererOutputSize(renderer, &ow, &oh);
  if (ow < 10 || oh < 10) return;
  /* CRITICAL: engine sets SDL_RenderSetLogicalSize(320,224); SDL2's
   * renderer event watch rewrites finger coords normalized to the
   * letterboxed viewport, so bar touches arrive x<0 / x>1 (device:
   * every sidebar button dead, no press animation). Invert through
   * the viewport to physical output pixels, which is the space the
   * overlay is rendered/hit-tested in. */
  SDL_Rect vp;
  SDL_RenderGetViewport(renderer, &vp);
  if (vp.w < 10 || vp.h < 10) { vp.x = 0; vp.y = 0; vp.w = ow; vp.h = oh; }
  int x, y;
  sonic_touch_unmap(ev->tfinger.x, ev->tfinger.y, vp.x, vp.y, vp.w, vp.h,
                    &x, &y);
  if (g_touch_log_left > 0 && phase != 1) {
    g_touch_log_left--;
    sonic_shell_log("[touch] phase=%d raw=%.3f,%.3f vp=%d,%d,%d,%d "
                    "out=%dx%d -> px=%d,%d",
                    phase, ev->tfinger.x, ev->tfinger.y,
                    vp.x, vp.y, vp.w, vp.h, ow, oh, x, y);
  }
  int tick = sonic_shell_touch_id(phase, x, y, ow, oh,
                                  (long long)ev->tfinger.fingerId);
  if (tick && sonic_shell_settings()->haptics) {
    UIImpactFeedbackGenerator *gen = [[UIImpactFeedbackGenerator alloc]
        initWithStyle:UIImpactFeedbackStyleLight];
    [gen impactOccurred];
  }
}

void sonic_ios_draw_overlay(SDL_Renderer *renderer) {
  int ow = 0, oh = 0;
  SDL_GetRendererOutputSize(renderer, &ow, &oh);
  if (ow < 10 || oh < 10) return;
  if (!g_overlay_tex || g_overlay_w != ow || g_overlay_h != oh) {
    if (g_overlay_tex) SDL_DestroyTexture(g_overlay_tex);
    g_overlay_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                      SDL_TEXTUREACCESS_STREAMING, ow, oh);
    g_overlay_w = ow; g_overlay_h = oh;
    if (!g_overlay_tex) return;
    SDL_SetTextureBlendMode(g_overlay_tex, SDL_BLENDMODE_BLEND);
  }
  uint32_t *fb = malloc((size_t)ow * oh * 4);
  sonic_shell_render_overlay(fb, ow, oh);
  SDL_UpdateTexture(g_overlay_tex, NULL, fb, ow * 4);
  free(fb);
  /* Engine presents with a 320x224 logical size; overlay must cover
   * the full output including letterbox bars where controls live. */
  int lw = 0, lh = 0;
  SDL_RenderGetLogicalSize(renderer, &lw, &lh);
  SDL_RenderSetLogicalSize(renderer, 0, 0);
  SDL_RenderCopy(renderer, g_overlay_tex, NULL, NULL);
  if (lw > 0 && lh > 0) SDL_RenderSetLogicalSize(renderer, lw, lh);
}

uint16_t sonic_ios_pad_mask(void) {
  /* Shell bits -> GPAD_* (genesis_bus.h): Up1 Down2 Left4 Right8
   * B 0x10 C 0x20 A 0x40 Start 0x80. */
  uint16_t s = sonic_shell_pad() | sonic_shell_macro_pad();
  uint16_t m = 0;
  if (s & PAD_UP) m |= 0x01;
  if (s & PAD_DOWN) m |= 0x02;
  if (s & PAD_LEFT) m |= 0x04;
  if (s & PAD_RIGHT) m |= 0x08;
  if (s & PAD_B) m |= 0x10;
  if (s & PAD_C) m |= 0x20;
  if (s & PAD_A) m |= 0x40;
  if (s & PAD_START) m |= 0x80;
  return m;
}

/* ---------- entry (SDL2main -> SDL_main) ---------- */
int SDL_main(int argc, char *argv[]) {
  @autoreleasepool {
    NSString *docs = docs_dir();
    sonic_shell_init(docs.UTF8String);
    (void)inbox_dir(); /* Documents/Inbox exists + viewable in Files */
    sonic_shell_log("[boot] Sonic1Genesis iOS, docs=%s", docs.UTF8String);
    if (!stored_rom_valid() && !import_from_inbox_scan()) {
      sonic_shell_log("[boot] no valid ROM, showing import screen");
      if (!run_no_rom_screen()) return 0;
    }
    sonic_shell_set_rom_present(1);
    /* First boot: seed engine settings for phone presentation --
     * fullscreen, authentic 4:3 (title defaults to widescreen "fit",
     * which would stretch/pillarbox differently than the shell UI
     * screenshots), no launcher. Existing settings are never touched. */
    NSString *settings = [docs stringByAppendingPathComponent:@"settings.ini"];
    if (![NSFileManager.defaultManager fileExistsAtPath:settings]) {
      NSString *seed = @"[video]\nfullscreen = 1\nwidescreen = 0\n\n"
                       @"[launcher]\nskip_launcher = 1\n\n"
                       @"[mods.widescreen]\nenabled = 0\n";
      [seed writeToFile:settings atomically:YES
               encoding:NSUTF8StringEncoding error:nil];
      sonic_shell_log("[boot] seeded settings.ini (fullscreen, 4:3)");
    }
    /* CRT setting: engine present-time crt color model (GENESIS_SCREEN)
     * is read once at runner start; scanlines toggle live in shell. */
    if (sonic_shell_settings()->crt) setenv("GENESIS_SCREEN", "crt", 1);
    sonic_shell_log("[boot] crt=%d", sonic_shell_settings()->crt);
    setenv("GENESIS_USER_DIR", docs.UTF8String, 1);
    setenv("GENESIS_NO_LAUNCHER", "1", 1);
    sonic_shell_log("[engine] starting runner, ROM=%s", rom_path().UTF8String);
    char *rom = strdup(rom_path().UTF8String);
    char *args[] = { argv[0], rom, (char *)"--no-launcher", NULL };
    int rc = genesis_runner_main(3, args);
    sonic_shell_log("[engine] runner exited rc=%d", rc);
    free(rom);
    return rc;
  }
}
