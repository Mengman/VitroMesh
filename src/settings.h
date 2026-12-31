#pragma once

#include "i18n.h"

namespace vitro {

enum class ThemePref {
  Auto = 0, // Follow OS dark/light appearance
  Dark = 1,
  Light = 2,
};

struct AppSettings {
  // General
  LanguagePref language = LanguagePref::Auto;
  ThemePref theme = ThemePref::Dark;
  float uiScale = 1.0f; // 0.85 .. 1.30 (step 0.05)
  bool autoResetCameraOnLoad = true;
  bool defaultSidebarOpen = true;
  bool enableRemoteSsh = false;        // default OFF
  bool autoImportRemoteFolder = false; // default OFF (lazy on-demand load on click)

  // Viewport & Rendering
  int oitMode = 0;         // 0: Depth Peel (Pretty), 1: Fast (Simple), 2: Off (None)
  int depthPeelLayers = 8; // 2..24
  int groundPlaneMode = 0; // 0: None, 1: Grid (Tile), 2: Shadow (ShadowOnly)
  int navStyle = 0;        // 0: Turntable, 1: Free, 2: Planar
  int upAxis = 0;          // 0: +Y, 1: +Z, 2: -Y, 3: -Z
  int ssaaFactor = 1;      // 1 or 2
  bool showViewportHud = true;

  // Defaults & Loading
  int defaultShading = 0;  // 0: Smooth, 1: Flat
  int defaultBackFace = 0; // 0: Same, 1: Diff, 2: Cull
  float defaultOpacity = 1.0f;
  float defaultCurveRadius = 0.002f;
  float defaultPointRadius = 0.0035f;
  bool batchMeshesOnly = false;
  bool screenshotIncludeUI = false;
};

// Returns platform-appropriate config file path (silent background persistence)
std::string getSettingsFilePath();

// Loads persisted settings from disk; missing/corrupt fields retain clean defaults
AppSettings loadAppSettings();

// Silently saves current settings to disk as clean flat JSON
bool saveAppSettings(const AppSettings& s);

// Resolves ThemePref::Auto using OS dark/light mode
bool resolveDarkMode(ThemePref pref);

} // namespace vitro
