#pragma once

#include <array>
#include <unordered_map>
#include <vector>

#include "imgui.h"

namespace vitro {

struct UiPalette {
  // Chrome & surfaces
  ImVec4 topBarBg;
  ImVec4 sidebarBg;
  ImVec4 sidebarHeaderBg;
  ImVec4 popupBg;
  ImVec4 divider;
  ImVec4 dividerStrong;

  // Recessed / interactive fills (surface-contrast instead of border soup)
  ImVec4 surfaceRecessed;
  ImVec4 surfaceRaised;
  ImVec4 surfaceHover;
  ImVec4 surfacePressed;
  ImVec4 rowHoverBg;
  ImVec4 rowSelectedBg;

  // Typography & icons
  ImVec4 textPrimary;
  ImVec4 textSecondary;
  ImVec4 textMuted;
  ImVec4 iconDefault;
  ImVec4 iconHovered;
  ImVec4 iconMuted;
  ImVec4 iconHidden;

  // Accents
  ImVec4 accent;
  ImVec4 accentSoft;
  ImVec4 accentFill; // translucent fill inside opacity scrubber pill
  ImVec4 danger;
  ImVec4 dangerHoverBg;

  // 3D Viewport background (passed to polyscope::view::bgColor)
  std::array<float, 4> viewportBg;
  ImVec4 hudText;
  ImVec4 toastBg;
  ImVec4 toastText;
};

struct UiFonts {
  ImFont* regular = nullptr;
  ImFont* mono = nullptr;
};

extern UiFonts gFonts;

const UiPalette& getPalette(bool darkMode);
const std::vector<std::array<float, 3>>& getCeramicMeshPalette();

// Calibrated baseline multiplier: nominal 100% renders at 1.10x logical size
constexpr float kUiScaleBaseline = 1.10f;

// Applies semantic colors and scaled flat metrics to ImGuiStyle + Polyscope viewport bgColor
void applyTheme(bool darkMode, float uiScale = 1.0f);

// Returns current effective UI render scale (nominal uiScale * kUiScaleBaseline)
float getUiScale();

// Custom Polyscope font loader (Lato + Cousine with crisp Retina rasterization)
std::tuple<ImFont*, ImFont*> loadVitroFonts(ImFontAtlas* atlas);

// Smooth exponential hover/toggle animation helper keyed by ImGuiID
float smoothAnim(ImGuiID id, float target, float speed = 14.0f);

// Color helpers
ImVec4 lerpColor(const ImVec4& a, const ImVec4& b, float t);
ImU32 colU32(const ImVec4& c, float alphaMul = 1.0f);

} // namespace vitro
