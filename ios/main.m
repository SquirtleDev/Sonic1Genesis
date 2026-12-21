/* iOS shell app: UIKit framebuffer + touch + ROM document import.
 * Engine integration point: sonic_engine_frame() must supply the
 * 320x224 frame and consume sonic_shell_pad() | macro. Until the
 * Genesis engine is wired (see README status), a ROM-present launch
 * shows the overlay over a blank frame and logs that fact. */
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "../src/sonic_shell.h"
#include <string.h>

static uint32_t g_game[320 * 224];
static int g_have_frame = 0;

@interface SonicView : UIView <UIDocumentPickerDelegate>
@end
@implementation SonicView
- (NSString *)docs {
  return NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
}
- (instancetype)initWithFrame:(CGRect)f {
  self = [super initWithFrame:f];
  self.multipleTouchEnabled = NO;
  self.backgroundColor = UIColor.blackColor;
  sonic_shell_init([self docs].UTF8String);
  NSString *rom = [[self docs] stringByAppendingPathComponent:@"sonic1.md"];
  if ([NSFileManager.defaultManager fileExistsAtPath:rom]) {
    NSData *d = [NSData dataWithContentsOfFile:rom];
    char msg[128];
    if (sonic_rom_check(d.bytes, d.length, msg, sizeof msg) == 0) {
      sonic_shell_set_rom_present(1);
      sonic_shell_log("[engine] ROM present, engine frame not wired yet");
    } else sonic_shell_log("[rom] stored ROM rejected: %s", msg);
  }
  [NSTimer scheduledTimerWithTimeInterval:1.0/60.0 target:self
                                 selector:@selector(tick) userInfo:nil repeats:YES];
  return self;
}
- (void)tick { [self setNeedsDisplay]; }
- (void)drawRect:(CGRect)rect {
  int W = (int)self.bounds.size.width, H = (int)self.bounds.size.height;
  if (W < 10 || H < 10) return;
  uint32_t *fb = malloc(W * H * 4);
  sonic_shell_render(fb, W, H, g_have_frame ? g_game : NULL);
  CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
  CGContextRef ctx = UIGraphicsGetCurrentContext();
  CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, fb, W * H * 4, NULL);
  CGImageRef img = CGImageCreate(W, H, 8, 32, W * 4, cs,
      kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little,
      dp, NULL, NO, kCGRenderingIntentDefault);
  CGContextSaveGState(ctx);
  CGContextTranslateCTM(ctx, 0, H); CGContextScaleCTM(ctx, 1, -1);
  CGContextDrawImage(ctx, CGRectMake(0, 0, W, H), img);
  CGContextRestoreGState(ctx);
  CGImageRelease(img); CGDataProviderRelease(dp); CGColorSpaceRelease(cs);
  free(fb);
}
- (void)handleTouch:(NSSet<UITouch *> *)touches phase:(int)phase {
  UITouch *t = touches.anyObject; if (!t) return;
  CGPoint p = [t locationInView:self];
  int tick = sonic_shell_touch(phase, (int)p.x, (int)p.y,
                                (int)self.bounds.size.width, (int)self.bounds.size.height);
  if (tick && sonic_shell_settings()->haptics)
    [[[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight] impactOccurred];
  if (phase == 0 && sonic_shell_mode() == SHELL_NOROM) [self importRom];
  [self setNeedsDisplay];
}
- (void)touchesBegan:(NSSet<UITouch *> *)t withEvent:(UIEvent *)e { [self handleTouch:t phase:0]; }
- (void)touchesMoved:(NSSet<UITouch *> *)t withEvent:(UIEvent *)e { [self handleTouch:t phase:1]; }
- (void)touchesEnded:(NSSet<UITouch *> *)t withEvent:(UIEvent *)e { [self handleTouch:t phase:2]; }
- (void)touchesCancelled:(NSSet<UITouch *> *)t withEvent:(UIEvent *)e { [self handleTouch:t phase:2]; }
- (void)importRom {
  NSMutableArray *types = [NSMutableArray array];
  for (NSString *ext in @[@"md", @"bin", @"gen"]) {
    UTType *ut = [UTType typeWithFilenameExtension:ext];
    if (ut) [types addObject:ut];
  }
  [types addObject:UTTypeData];
  UIDocumentPickerViewController *picker =
    [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:types asCopy:YES];
  picker.delegate = self;
  UIViewController *root = self.window.rootViewController;
  [root presentViewController:picker animated:YES completion:nil];
}
- (void)documentPicker:(UIDocumentPickerViewController *)c
    didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
  NSURL *url = urls.firstObject; if (!url) return;
  /* Copy-to-Inbox import (template for all ports): picker asCopy:YES,
   * copy selected file to Documents/Inbox, import from there. */
  NSString *inbox = [[self docs] stringByAppendingPathComponent:@"Inbox"];
  [NSFileManager.defaultManager createDirectoryAtPath:inbox
      withIntermediateDirectories:YES attributes:nil error:nil];
  NSString *inboxCopy = [inbox stringByAppendingPathComponent:
      url.lastPathComponent.length ? url.lastPathComponent : @"imported-rom.md"];
  [NSFileManager.defaultManager removeItemAtPath:inboxCopy error:nil];
  BOOL scoped = [url startAccessingSecurityScopedResource];
  BOOL copied = [NSFileManager.defaultManager copyItemAtURL:url
      toURL:[NSURL fileURLWithPath:inboxCopy] error:nil];
  if (scoped) [url stopAccessingSecurityScopedResource];
  NSData *d = copied ? [NSData dataWithContentsOfFile:inboxCopy] : nil;
  char msg[128];
  int rc = sonic_rom_check(d.bytes, d.length, msg, sizeof msg);
  sonic_shell_log("[rom] import %s rc=%d", msg, rc);
  if (rc == 0) {
    NSString *dest = [[self docs] stringByAppendingPathComponent:@"sonic1.md"];
    [d writeToFile:dest atomically:YES];
    sonic_shell_set_rom_present(1);
  }
  [self setNeedsDisplay];
}
@end

@interface AppDelegate : UIResponder <UIApplicationDelegate>
@property (strong) UIWindow *window;
@end
@implementation AppDelegate
- (BOOL)application:(UIApplication *)app
    didFinishLaunchingWithOptions:(NSDictionary *)opts {
  self.window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
  UIViewController *vc = [UIViewController new];
  vc.view = [[SonicView alloc] initWithFrame:UIScreen.mainScreen.bounds];
  self.window.rootViewController = vc;
  [self.window makeKeyAndVisible];
  return YES;
}
@end
int main(int argc, char **argv) {
  @autoreleasepool { return UIApplicationMain(argc, argv, nil, @"AppDelegate"); }
}
