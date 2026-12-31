#include "window_chrome.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <dwmapi.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

namespace {

constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;

void applyWindowsTitlebarTheme(bool darkMode) {
  HWND hwnd = GetActiveWindow();
  if (!hwnd) return;
  BOOL dark = darkMode ? TRUE : FALSE;
  DwmSetWindowAttribute(hwnd, kDwmwaUseImmersiveDarkMode, &dark, sizeof(dark));
}

std::string toLowerAscii(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

} // namespace

namespace vitro {

bool configureNativeTitlebar(bool darkMode) {
  applyWindowsTitlebarTheme(darkMode);
  return false; // Windows keeps its native titlebar above our toolbar
}

void updateNativeTitlebarTheme(bool darkMode, float) { applyWindowsTitlebarTheme(darkMode); }
void beginNativeWindowDrag() {}
void performNativeTitlebarDoubleClick() {}

bool isSystemSimplifiedChinese() {
  wchar_t localeName[LOCALE_NAME_MAX_LENGTH] = {0};
  if (GetUserDefaultLocaleName(localeName, LOCALE_NAME_MAX_LENGTH) <= 0) {
    return false;
  }
  std::string loc;
  for (wchar_t* p = localeName; *p; ++p) {
    if (*p < 128) loc.push_back(static_cast<char>(*p));
  }
  loc = toLowerAscii(loc);
  return loc.rfind("zh-cn", 0) == 0 || loc.rfind("zh-hans", 0) == 0 ||
         loc.rfind("zh-sg", 0) == 0;
}

bool isSystemDarkMode() {
  DWORD val = 1; // 1 = Light, 0 = Dark
  DWORD sz = sizeof(val);
  LSTATUS st = RegGetValueW(
      HKEY_CURRENT_USER,
      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
      L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &val, &sz);
  if (st == ERROR_SUCCESS) {
    return val == 0;
  }
  return true;
}

std::string findSystemCjkFontPath(int* outFontIndex) {
  if (outFontIndex) *outFontIndex = 0;
  wchar_t winDir[MAX_PATH] = {0};
  UINT len = GetWindowsDirectoryW(winDir, MAX_PATH);
  fs::path fontsDir = (len > 0) ? (fs::path(winDir) / L"Fonts") : fs::path(L"C:\\Windows\\Fonts");

  const wchar_t* candidates[] = {
      L"msyh.ttc",   // Microsoft YaHei UI / Regular
      L"msyh.ttf",
      L"simhei.ttf", // SimHei fallback
      L"Deng.ttf",   // DengXian fallback
  };
  std::error_code ec;
  for (const wchar_t* name : candidates) {
    fs::path p = fontsDir / name;
    if (fs::exists(p, ec)) {
      return p.u8string();
    }
  }
  return {};
}

void setupNativeAppMenu(std::function<void()>, bool) {}
void updateNativeAppMenuLanguage(bool) {}

} // namespace vitro
