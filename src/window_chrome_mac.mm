#include "window_chrome.h"

#import <Cocoa/Cocoa.h>
#import <CoreText/CoreText.h>

#include <filesystem>

namespace fs = std::filesystem;

@interface VitroMenuTarget : NSObject
@end

namespace {

std::function<void()> gOnOpenSettings;
NSMenuItem* gSettingsMenuItem = nil;
VitroMenuTarget* gMenuTarget = nil;
static id gResizeObserver = nil;
static float gTopBarHeight = 38.0f;

NSWindow* getMainAppWindow() {
  NSWindow* win = [NSApp mainWindow];
  if (!win) win = [NSApp keyWindow];
  if (!win) {
    for (NSWindow* w in [NSApp windows]) {
      if ([w canBecomeKeyWindow]) {
        win = w;
        break;
      }
    }
  }
  return win;
}

void applyMacAppearance(NSWindow* win, bool darkMode) {
  if (!win) return;
  NSAppearanceName name = darkMode ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua;
  [win setAppearance:[NSAppearance appearanceNamed:name]];
}

// Centers macOS traffic lights vertically inside our 38px unified top bar
void alignTrafficLights(NSWindow* win) {
  if (!win) return;
  NSButton* closeBtn = [win standardWindowButton:NSWindowCloseButton];
  NSButton* miniBtn = [win standardWindowButton:NSWindowMiniaturizeButton];
  NSButton* zoomBtn = [win standardWindowButton:NSWindowZoomButton];
  if (!closeBtn || !closeBtn.superview) return;

  NSView* titlebarView = closeBtn.superview;
  CGFloat containerH = titlebarView.frame.size.height;
  CGFloat btnH = closeBtn.frame.size.height;
  CGFloat targetY = containerH - (gTopBarHeight * 0.5) - btnH * 0.5;
  if (targetY < 2.0) targetY = 2.0;

  NSButton* btns[3] = {closeBtn, miniBtn, zoomBtn};
  CGFloat xs[3] = {14.0, 34.0, 54.0};
  for (int i = 0; i < 3; ++i) {
    if (!btns[i]) continue;
    NSRect f = btns[i].frame;
    f.origin.x = xs[i];
    f.origin.y = targetY;
    [btns[i] setFrame:f];
  }
}

bool resolveCoreTextFont(NSString* psName, std::string& outPath, int& outIndex) {
  CTFontDescriptorRef desc = CTFontDescriptorCreateWithNameAndSize((__bridge CFStringRef)psName, 0.0);
  if (!desc) return false;
  CFURLRef url = (CFURLRef)CTFontDescriptorCopyAttribute(desc, kCTFontURLAttribute);
  CFRelease(desc);
  if (!url) return false;

  NSString* pathStr = [(__bridge NSURL*)url path];
  std::string path = pathStr ? std::string([pathStr UTF8String]) : std::string();
  int faceIdx = 0;

  // Match exact PostScript name index inside .ttc font collections
  CFArrayRef allDescs = CTFontManagerCreateFontDescriptorsFromURL(url);
  if (allDescs) {
    CFIndex count = CFArrayGetCount(allDescs);
    for (CFIndex i = 0; i < count; ++i) {
      CTFontDescriptorRef d = (CTFontDescriptorRef)CFArrayGetValueAtIndex(allDescs, i);
      CFStringRef nameRef = (CFStringRef)CTFontDescriptorCopyAttribute(d, kCTFontNameAttribute);
      if (nameRef) {
        bool match = [(__bridge NSString*)nameRef isEqualToString:psName];
        CFRelease(nameRef);
        if (match) {
          faceIdx = static_cast<int>(i);
          break;
        }
      }
    }
    CFRelease(allDescs);
  }
  CFRelease(url);

  std::error_code ec;
  if (!path.empty() && fs::exists(fs::u8path(path), ec)) {
    outPath = path;
    outIndex = faceIdx;
    return true;
  }
  return false;
}

} // namespace

@implementation VitroMenuTarget
- (void)openSettingsAction:(id)sender {
  (void)sender;
  if (gOnOpenSettings) {
    gOnOpenSettings();
  }
}
@end

namespace vitro {

bool configureNativeTitlebar(bool darkMode) {
  @autoreleasepool {
    NSWindow* win = getMainAppWindow();
    if (!win) return false;

    NSWindowStyleMask mask = [win styleMask];
    mask |= NSWindowStyleMaskFullSizeContentView;
    [win setStyleMask:mask];
    [win setTitlebarAppearsTransparent:YES];
    [win setTitleVisibility:NSWindowTitleHidden];
    [win setMovableByWindowBackground:NO];

    applyMacAppearance(win, darkMode);

    // Trigger a 1px layout bounce so GLFW immediately resyncs framebuffer & mouse Y coordinates
    // to the expanded full-size contentView on frame 1
    NSRect origFrame = [win frame];
    NSRect tmpFrame = origFrame;
    tmpFrame.size.width += 1.0;
    [win setFrame:tmpFrame display:NO];
    [win setFrame:origFrame display:YES];

    alignTrafficLights(win);

    if (!gResizeObserver) {
      gResizeObserver = [[NSNotificationCenter defaultCenter]
          addObserverForName:NSWindowDidResizeNotification
                      object:win
                       queue:[NSOperationQueue mainQueue]
                  usingBlock:^(NSNotification* note) {
                    NSWindow* w = (NSWindow*)note.object;
                    alignTrafficLights(w);
                  }];
    }
    return true;
  }
}

void updateNativeTitlebarTheme(bool darkMode, float topBarHeight) {
  @autoreleasepool {
    gTopBarHeight = (topBarHeight > 28.0f) ? topBarHeight : 38.0f;
    NSWindow* win = getMainAppWindow();
    if (!win) return;
    applyMacAppearance(win, darkMode);
    alignTrafficLights(win);
  }
}

void beginNativeWindowDrag() {
  @autoreleasepool {
    NSWindow* win = getMainAppWindow();
    NSEvent* ev = [NSApp currentEvent];
    if (win && ev) {
      [win performWindowDragWithEvent:ev];
    }
  }
}

void performNativeTitlebarDoubleClick() {
  @autoreleasepool {
    NSWindow* win = getMainAppWindow();
    if (win) {
      [win performZoom:nil];
    }
  }
}

bool isSystemSimplifiedChinese() {
  @autoreleasepool {
    NSArray<NSString*>* langs = [NSLocale preferredLanguages];
    if (!langs || [langs count] == 0) return false;
    NSString* first = [[langs objectAtIndex:0] lowercaseString];
    if ([first hasPrefix:@"zh-hans"] || [first hasPrefix:@"zh-cn"] ||
        [first hasPrefix:@"zh_cn"] || [first hasPrefix:@"zh-sg"]) {
      return true;
    }
    return false;
  }
}

bool isSystemDarkMode() {
  @autoreleasepool {
    NSAppearance* eff = [NSApp effectiveAppearance];
    if (!eff) return true;
    NSAppearanceName best =
        [eff bestMatchFromAppearancesWithNames:@[NSAppearanceNameAqua, NSAppearanceNameDarkAqua]];
    return [best isEqualToString:NSAppearanceNameDarkAqua];
  }
}

std::string findSystemCjkFontPath(int* outFontIndex) {
  @autoreleasepool {
    int idx = 0;
    std::string path;
    // Prefer PingFang SC Regular (exact macOS native UI CJK font), then Hiragino Sans GB, then STHeiti
    NSArray<NSString*>* candidates =
        @[@"PingFangSC-Regular", @"HiraginoSansGB-W3", @"STHeitiSC-Light"];
    for (NSString* name in candidates) {
      if (resolveCoreTextFont(name, path, idx)) {
        if (outFontIndex) *outFontIndex = idx;
        return path;
      }
    }
    // Static fallback paths
    const char* fallbacks[] = {
        "/System/Library/Fonts/Hiragino Sans GB.ttc",
        "/System/Library/Fonts/STHeiti Light.ttc",
    };
    std::error_code ec;
    for (const char* p : fallbacks) {
      if (fs::exists(p, ec)) {
        if (outFontIndex) *outFontIndex = 0;
        return p;
      }
    }
    if (outFontIndex) *outFontIndex = 0;
    return {};
  }
}

void setupNativeAppMenu(std::function<void()> onOpenSettings, bool isChinese) {
  @autoreleasepool {
    gOnOpenSettings = std::move(onOpenSettings);

    NSMenu* mainMenu = [NSApp mainMenu];
    if (!mainMenu || [mainMenu numberOfItems] == 0) return;

    NSMenuItem* appMenuItem = [mainMenu itemAtIndex:0];
    NSMenu* appMenu = [appMenuItem submenu];
    if (!appMenu) return;

    if (!gMenuTarget) {
      gMenuTarget = [[VitroMenuTarget alloc] init];
    }

    NSString* title = isChinese ? @"设置..." : @"Settings...";
    if (gSettingsMenuItem) {
      [gSettingsMenuItem setTitle:title];
      return;
    }

    // Check if an item with Cmd+, already exists
    for (NSMenuItem* item in [appMenu itemArray]) {
      if ([[item keyEquivalent] isEqualToString:@","] &&
          ([item keyEquivalentModifierMask] & NSEventModifierFlagCommand)) {
        gSettingsMenuItem = item;
        [gSettingsMenuItem setTitle:title];
        [gSettingsMenuItem setTarget:gMenuTarget];
        [gSettingsMenuItem setAction:@selector(openSettingsAction:)];
        return;
      }
    }

    NSMenuItem* settingsItem =
        [[NSMenuItem alloc] initWithTitle:title
                                   action:@selector(openSettingsAction:)
                            keyEquivalent:@","];
    [settingsItem setKeyEquivalentModifierMask:NSEventModifierFlagCommand];
    [settingsItem setTarget:gMenuTarget];

    // Insert right after "About VitroMesh" + separator (standard macOS HIG position)
    NSInteger insertIdx = ([appMenu numberOfItems] >= 2) ? 2 : [appMenu numberOfItems];
    // Ensure there's a separator right before Settings if index 1 isn't already a separator
    if (insertIdx == 2 && ![[appMenu itemAtIndex:1] isSeparatorItem]) {
      [appMenu insertItem:[NSMenuItem separatorItem] atIndex:1];
    }
    [appMenu insertItem:settingsItem atIndex:insertIdx];
    if (insertIdx + 1 < [appMenu numberOfItems] &&
        ![[appMenu itemAtIndex:insertIdx + 1] isSeparatorItem]) {
      [appMenu insertItem:[NSMenuItem separatorItem] atIndex:insertIdx + 1];
    }
    gSettingsMenuItem = settingsItem;
  }
}

void updateNativeAppMenuLanguage(bool isChinese) {
  @autoreleasepool {
    if (!gSettingsMenuItem) return;
    [gSettingsMenuItem setTitle:(isChinese ? @"设置..." : @"Settings...")];
  }
}

} // namespace vitro
