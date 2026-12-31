#pragma once

#include <string>

#include "glm/mat4x4.hpp"
#include "imgui.h"
#include "ui_theme.h"

namespace vitro {

enum class IconKind {
  // Top bar solid/medium Apple SF-Symbol style icons
  OpenFile,
  OpenFolder,
  ClearTrash,
  ResetView,
  Projection,
  SlicePlane,
  Camera,
  RenderSettings,
  ThemeSun,
  ThemeMoon,
  SidebarRight,

  // Layer list icons (Solid = visible, Hidden = dimmed hollow outline)
  MeshSolid,
  MeshHidden,
  CurveSolid,
  CurveHidden,
  PointsSolid,
  PointsHidden,

  // Utility micro icons
  WireframeMini,
  SoloTarget,
  CloseX,
  Search,
  EyeAll,
  EyeNone,

  // Activity rail & Remote SSH explorer icons
  LayersTab,
  RemoteSshTab,
  ServerMini,
  ChevronRight,
  ChevronDown,
  PlusMini,
  RefreshMini,
  DownloadAllMini,
  FolderUpMini,
};

// Draws a crisp vector icon centered at `center` with logical `size`
void drawVectorIcon(ImDrawList* dl, IconKind kind, ImVec2 center, float size, ImU32 col,
                    bool filledState = true);

// Delayed sleek tooltip with optional keyboard shortcut pill
void showDelayedTooltip(const char* label, const char* shortcut, const UiPalette& pal);

// Borderless ghost icon button with smooth hover interpolation, 1px click press micro-animation,
// persistent active toggle styling, hand cursor, and delayed tooltip.
bool iconButton(const char* id, IconKind icon, float btnW, float btnH, float iconSize,
                const UiPalette& pal, bool active = false, bool danger = false,
                const char* tooltip = nullptr, const char* shortcut = nullptr,
                bool filledState = true);

// Recessed borderless segmented control (2 or 3 options), returns true if selection changed
bool segmentedControl(const char* id, int* currentIdx, const char* const* labels, int count,
                      float width, float height, const UiPalette& pal, bool darkMode);

// Inline recessed percentage scrubber pill (e.g. "55%") with proportional progress bar fill.
// Drag horizontally to adjust 0..1; double-click toggles 1.0 <-> 0.5. Returns true if changed.
bool opacityScrubberPill(const char* id, float* value, float width, float height,
                         const UiPalette& pal, bool dimmed = false);

// Sleek thin-track slider with circular thumb (for Properties Opacity & Radius)
bool thinSlider(const char* id, float* value, float minVal, float maxVal, float width,
                const UiPalette& pal, bool logarithmic = false);

// Native macOS-style smooth animated toggle switch
bool macToggleSwitch(const char* id, bool* value, const UiPalette& pal);

// Crisp flat custom checkbox with accent fill and white checkmark
bool flatCheckbox(const char* id, const char* label, bool* value, const UiPalette& pal);

// Recessed [ - | 100% | + ] UI scale stepper (double-click center to reset 100%).
bool scaleStepperControl(const char* id, float* value, float minVal, float maxVal, float step,
                         float width, float height, const UiPalette& pal, bool darkMode,
                         const char* tooltip = nullptr);

// Live 3D XYZ orientation axis triad in viewport corner
void drawOrientationTriad(ImDrawList* dl, ImVec2 center, float radius, const glm::mat4& viewMat);

} // namespace vitro
