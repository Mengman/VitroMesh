#pragma once

#include <functional>
#include <string>

namespace vitro {

// Configures platform-native window titlebar integration after polyscope::init().
// On macOS: enables NSWindowStyleMaskFullSizeContentView + transparent hidden titlebar so the
// traffic lights sit directly inside our single 38px top toolbar (returns true).
// On Windows: applies DWM immersive dark/light titlebar tint (returns false -> keep normal titlebar).
bool configureNativeTitlebar(bool darkMode);

// Updates native titlebar appearance & traffic light vertical alignment when theme or UI scale changes.
void updateNativeTitlebarTheme(bool darkMode, float topBarHeight = 38.0f);

// Initiates native OS window drag when dragging empty space of the unified macOS top bar.
void beginNativeWindowDrag();

// Handles native double-click zoom on empty unified macOS top bar.
void performNativeTitlebarDoubleClick();

// Returns true if the OS preferred language is Simplified Chinese (zh-Hans / zh-CN / zh-SG).
bool isSystemSimplifiedChinese();

// Returns true if the OS is currently using Dark Mode appearance.
bool isSystemDarkMode();

// Locates a clean OS-bundled Simplified Chinese font file (zero binary bloat!).
// Returns empty string if none found; sets *outFontIndex to the TTC face index if applicable.
std::string findSystemCjkFontPath(int* outFontIndex = nullptr);

// Adds native "Settings... (Cmd+,)" item to macOS top-left application menu (no-op on other OS).
void setupNativeAppMenu(std::function<void()> onOpenSettings, bool isChinese);

// Updates macOS native application menu labels when UI language changes at runtime.
void updateNativeAppMenuLanguage(bool isChinese);

} // namespace vitro
