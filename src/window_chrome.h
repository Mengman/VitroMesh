#pragma once

namespace vitro {

// Configures platform-native window titlebar integration after polyscope::init().
// On macOS: enables NSWindowStyleMaskFullSizeContentView + transparent hidden titlebar so the
// traffic lights sit directly inside our single 38px top toolbar (returns true).
// On Windows: applies DWM immersive dark/light titlebar tint (returns false -> keep normal titlebar).
bool configureNativeTitlebar(bool darkMode);

// Updates native titlebar appearance when toggling Dark/Light theme at runtime.
void updateNativeTitlebarTheme(bool darkMode);

// Initiates native OS window drag when dragging empty space of the unified macOS top bar.
void beginNativeWindowDrag();

// Handles native double-click zoom on empty unified macOS top bar.
void performNativeTitlebarDoubleClick();

} // namespace vitro
