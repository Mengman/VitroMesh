#include "window_chrome.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <dwmapi.h>

namespace {

constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;

void applyWindowsTitlebarTheme(bool darkMode) {
  HWND hwnd = GetActiveWindow();
  if (!hwnd) return;
  BOOL dark = darkMode ? TRUE : FALSE;
  DwmSetWindowAttribute(hwnd, kDwmwaUseImmersiveDarkMode, &dark, sizeof(dark));
}

} // namespace

namespace vitro {

bool configureNativeTitlebar(bool darkMode) {
  applyWindowsTitlebarTheme(darkMode);
  return false; // Windows keeps its native titlebar above our toolbar
}

void updateNativeTitlebarTheme(bool darkMode) { applyWindowsTitlebarTheme(darkMode); }
void beginNativeWindowDrag() {}
void performNativeTitlebarDoubleClick() {}

} // namespace vitro
