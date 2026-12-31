#pragma once

#include <functional>

#include "settings.h"
#include "ui_theme.h"

namespace vitro {

struct SettingsUiState {
  bool isOpen = false;
  int activeCategory = 0; // 0: General, 1: Viewport, 2: Defaults, 3: Shortcuts, 4: About
  char searchBuf[128] = {0};
  bool focusSearchNextFrame = false;
};

struct SettingsUiCallbacks {
  std::function<void()> onLanguageChanged;
  std::function<void()> onThemeChanged;
  std::function<void()> onUiScaleChanged;
  std::function<void()> onRenderSettingsChanged;
  std::function<void()> onDefaultsChanged;
  std::function<void()> onResetAll;
};

// Draws the centered floating Settings modal dialog (fixed 1.42:1 aspect ratio, scrollable pane).
void drawSettingsModal(float winW, float winH, bool darkMode, const UiPalette& pal,
                       AppSettings& settings, SettingsUiState& uiState,
                       const SettingsUiCallbacks& cbs);

} // namespace vitro
