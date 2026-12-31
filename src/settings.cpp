#include "settings.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "window_chrome.h"

namespace fs = std::filesystem;

namespace vitro {

namespace {

std::string trimCopy(const std::string& s) {
  size_t a = 0;
  while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  size_t b = s.size();
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

std::string unquoteCopy(const std::string& s) {
  std::string t = trimCopy(s);
  if (t.size() >= 2 && t.front() == '"' && t.back() == '"') {
    return t.substr(1, t.size() - 2);
  }
  return t;
}

bool parseBoolVal(const std::string& v, bool fallback) {
  std::string t = trimCopy(v);
  if (t == "true" || t == "1") return true;
  if (t == "false" || t == "0") return false;
  return fallback;
}

int parseIntVal(const std::string& v, int fallback) {
  try {
    return std::stoi(trimCopy(v));
  } catch (...) {
    return fallback;
  }
}

float parseFloatVal(const std::string& v, float fallback) {
  try {
    return std::stof(trimCopy(v));
  } catch (...) {
    return fallback;
  }
}

const char* langToStr(LanguagePref p) {
  if (p == LanguagePref::ZhCN) return "zh-CN";
  if (p == LanguagePref::En) return "en";
  return "auto";
}

LanguagePref langFromStr(const std::string& s) {
  if (s == "zh-CN" || s == "zh" || s == "zh-Hans") return LanguagePref::ZhCN;
  if (s == "en") return LanguagePref::En;
  return LanguagePref::Auto;
}

const char* themeToStr(ThemePref p) {
  if (p == ThemePref::Dark) return "dark";
  if (p == ThemePref::Light) return "light";
  return "auto";
}

ThemePref themeFromStr(const std::string& s) {
  if (s == "dark") return ThemePref::Dark;
  if (s == "light") return ThemePref::Light;
  return ThemePref::Auto;
}

} // namespace

std::string getSettingsFilePath() {
#if defined(__APPLE__)
  const char* home = std::getenv("HOME");
  if (home && *home) {
    return (fs::path(home) / "Library" / "Application Support" / "VitroMesh" / "settings.json")
        .u8string();
  }
  return "vitromesh_settings.json";
#elif defined(_WIN32)
  const char* appData = std::getenv("APPDATA");
  if (appData && *appData) {
    return (fs::u8path(appData) / "VitroMesh" / "settings.json").u8string();
  }
  return "vitromesh_settings.json";
#else
  const char* xdg = std::getenv("XDG_CONFIG_HOME");
  if (xdg && *xdg) {
    return (fs::path(xdg) / "VitroMesh" / "settings.json").u8string();
  }
  const char* home = std::getenv("HOME");
  if (home && *home) {
    return (fs::path(home) / ".config" / "VitroMesh" / "settings.json").u8string();
  }
  return "vitromesh_settings.json";
#endif
}

AppSettings loadAppSettings() {
  AppSettings s;
  std::ifstream in(fs::u8path(getSettingsFilePath()));
  if (!in) return s;

  std::string line;
  while (std::getline(in, line)) {
    auto colon = line.find(':');
    if (colon == std::string::npos) continue;
    std::string key = unquoteCopy(line.substr(0, colon));
    std::string val = trimCopy(line.substr(colon + 1));
    if (!val.empty() && val.back() == ',') val.pop_back();
    val = trimCopy(val);

    if (key == "language") {
      s.language = langFromStr(unquoteCopy(val));
    } else if (key == "theme") {
      s.theme = themeFromStr(unquoteCopy(val));
    } else if (key == "uiScale") {
      float raw = std::clamp(parseFloatVal(val, s.uiScale), 0.85f, 1.30f);
      s.uiScale = std::round(raw * 20.0f) / 20.0f;
    } else if (key == "autoResetCameraOnLoad") {
      s.autoResetCameraOnLoad = parseBoolVal(val, s.autoResetCameraOnLoad);
    } else if (key == "defaultSidebarOpen") {
      s.defaultSidebarOpen = parseBoolVal(val, s.defaultSidebarOpen);
    } else if (key == "enableRemoteSsh") {
      s.enableRemoteSsh = parseBoolVal(val, s.enableRemoteSsh);
    } else if (key == "autoImportRemoteFolder") {
      s.autoImportRemoteFolder = parseBoolVal(val, s.autoImportRemoteFolder);
    } else if (key == "oitMode") {
      s.oitMode = std::clamp(parseIntVal(val, s.oitMode), 0, 2);
    } else if (key == "depthPeelLayers") {
      s.depthPeelLayers = std::clamp(parseIntVal(val, s.depthPeelLayers), 2, 24);
    } else if (key == "groundPlaneMode") {
      s.groundPlaneMode = std::clamp(parseIntVal(val, s.groundPlaneMode), 0, 2);
    } else if (key == "navStyle") {
      s.navStyle = std::clamp(parseIntVal(val, s.navStyle), 0, 2);
    } else if (key == "upAxis") {
      s.upAxis = std::clamp(parseIntVal(val, s.upAxis), 0, 3);
    } else if (key == "ssaaFactor") {
      s.ssaaFactor = (parseIntVal(val, s.ssaaFactor) >= 2) ? 2 : 1;
    } else if (key == "showViewportHud") {
      s.showViewportHud = parseBoolVal(val, s.showViewportHud);
    } else if (key == "defaultShading") {
      s.defaultShading = std::clamp(parseIntVal(val, s.defaultShading), 0, 1);
    } else if (key == "defaultBackFace") {
      s.defaultBackFace = std::clamp(parseIntVal(val, s.defaultBackFace), 0, 2);
    } else if (key == "defaultOpacity") {
      s.defaultOpacity = std::clamp(parseFloatVal(val, s.defaultOpacity), 0.1f, 1.0f);
    } else if (key == "defaultCurveRadius") {
      s.defaultCurveRadius = std::clamp(parseFloatVal(val, s.defaultCurveRadius), 0.0002f, 0.03f);
    } else if (key == "defaultPointRadius") {
      s.defaultPointRadius = std::clamp(parseFloatVal(val, s.defaultPointRadius), 0.0003f, 0.05f);
    } else if (key == "batchMeshesOnly") {
      s.batchMeshesOnly = parseBoolVal(val, s.batchMeshesOnly);
    } else if (key == "screenshotIncludeUI") {
      s.screenshotIncludeUI = parseBoolVal(val, s.screenshotIncludeUI);
    }
  }
  return s;
}

bool saveAppSettings(const AppSettings& s) {
  try {
    fs::path p = fs::u8path(getSettingsFilePath());
    if (p.has_parent_path()) {
      std::error_code ec;
      fs::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << "{\n"
        << "  \"language\": \"" << langToStr(s.language) << "\",\n"
        << "  \"theme\": \"" << themeToStr(s.theme) << "\",\n"
        << "  \"uiScale\": " << s.uiScale << ",\n"
        << "  \"autoResetCameraOnLoad\": " << (s.autoResetCameraOnLoad ? "true" : "false") << ",\n"
        << "  \"defaultSidebarOpen\": " << (s.defaultSidebarOpen ? "true" : "false") << ",\n"
        << "  \"enableRemoteSsh\": " << (s.enableRemoteSsh ? "true" : "false") << ",\n"
        << "  \"autoImportRemoteFolder\": " << (s.autoImportRemoteFolder ? "true" : "false") << ",\n"
        << "  \"oitMode\": " << s.oitMode << ",\n"
        << "  \"depthPeelLayers\": " << s.depthPeelLayers << ",\n"
        << "  \"groundPlaneMode\": " << s.groundPlaneMode << ",\n"
        << "  \"navStyle\": " << s.navStyle << ",\n"
        << "  \"upAxis\": " << s.upAxis << ",\n"
        << "  \"ssaaFactor\": " << s.ssaaFactor << ",\n"
        << "  \"showViewportHud\": " << (s.showViewportHud ? "true" : "false") << ",\n"
        << "  \"defaultShading\": " << s.defaultShading << ",\n"
        << "  \"defaultBackFace\": " << s.defaultBackFace << ",\n"
        << "  \"defaultOpacity\": " << s.defaultOpacity << ",\n"
        << "  \"defaultCurveRadius\": " << s.defaultCurveRadius << ",\n"
        << "  \"defaultPointRadius\": " << s.defaultPointRadius << ",\n"
        << "  \"batchMeshesOnly\": " << (s.batchMeshesOnly ? "true" : "false") << ",\n"
        << "  \"screenshotIncludeUI\": " << (s.screenshotIncludeUI ? "true" : "false") << "\n"
        << "}\n";
    return out.good();
  } catch (...) {
    return false;
  }
}

bool resolveDarkMode(ThemePref pref) {
  if (pref == ThemePref::Dark) return true;
  if (pref == ThemePref::Light) return false;
  return isSystemDarkMode();
}

} // namespace vitro
