#include "window_chrome.h"

#import <Cocoa/Cocoa.h>

namespace {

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
  // Center 12px buttons at 19px from window top inside standard ~28px titlebar container
  CGFloat targetY = containerH - 19.0 - btnH * 0.5;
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

static id gResizeObserver = nil;

} // namespace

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

void updateNativeTitlebarTheme(bool darkMode) {
  @autoreleasepool {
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

} // namespace vitro
