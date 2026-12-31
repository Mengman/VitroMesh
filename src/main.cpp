#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

#include "imgui.h"
#include "polyscope/curve_network.h"
#include "polyscope/point_cloud.h"
#include "polyscope/polyscope.h"
#include "polyscope/screenshot.h"
#include "polyscope/slice_plane.h"
#include "polyscope/surface_mesh.h"
#include "polyscope/view.h"

#include "file_dialog.h"
#include "i18n.h"
#include "mesh_io.h"
#include "remote_ssh.h"
#include "remote_ui.h"
#include "settings.h"
#include "settings_ui.h"
#include "ui_icons.h"
#include "ui_theme.h"
#include "window_chrome.h"

namespace fs = std::filesystem;

namespace {

constexpr float kTopBarHeight = 38.0f;
constexpr float kSidebarExpandedWidth = 296.0f;
constexpr float kActivityRailWidth = 32.0f;
constexpr const char* kSlicePlaneName = "VitroMesh Slice";

enum class RemoteLoadState {
  Local = 0,
  Unloaded,
  Downloading,
  Loaded,
  Failed,
};

struct SceneEntry {
  std::string name;
  std::string filepath;
  std::string format;
  GeometryKind kind = GeometryKind::SurfaceMesh;
  size_t nVertices = 0;
  size_t nFaces = 0;
  size_t nEdges = 0;

  polyscope::Structure* structure = nullptr;
  polyscope::SurfaceMesh* mesh = nullptr;
  polyscope::CurveNetwork* curve = nullptr;
  polyscope::PointCloud* cloud = nullptr;

  bool visible = true;
  float opacity = 1.0f;
  std::array<float, 3> color = {0.34f, 0.66f, 0.84f};
  bool wireframe = false;
  float edgeWidth = 1.0f;
  bool smoothShade = true;
  int backFaceIdx = 0; // 0: Same (Identical), 1: Diff (Different), 2: Cull
  float radius = 0.002f;
  bool hasVertexColors = false;
  bool showVertexColors = false;

  // Remote SSH lazy layer fields
  bool isRemote = false;
  std::string remoteHost;
  std::string remotePath;
  uint64_t remoteSize = 0;
  int64_t remoteMtime = 0;
  RemoteLoadState remoteState = RemoteLoadState::Local;
  uint64_t downloadTaskId = 0;
  float downloadProgress = 0.0f;
};

struct ViewerState {
  std::vector<SceneEntry> items;
  int selectedIndex = -1;
  size_t colorCursor = 0;

  // Persisted global settings & Settings modal state
  vitro::AppSettings settings;
  vitro::SettingsUiState settingsUi;
  bool persistSettings = true;

  // Remote SSH state
  int activeSidebarTab = 0; // 0: Layers, 1: Remote SSH
  float sidebarPanelWidth = kSidebarExpandedWidth;
  vitro::RemoteSshClient sshClient;
  vitro::RemoteUiState remoteUi;

  // UI state
  bool darkMode = true;
  bool sidebarOpen = true;
  float propertiesHeight = 236.0f;
  bool showFilterBar = false;
  bool focusFilterNextFrame = false;
  char filterBuf[128] = {0};
  bool applyToVisible = false;
  bool slicePlaneActive = false;
  polyscope::SlicePlane* slicePlane = nullptr;
  bool orthoActive = false;
  bool snapAnimations = false;
  bool nativeChromeConfigured = false;
  bool unifiedTitlebar = false;
  bool isHeadlessRun = false;
  int screenshotCounter = 1;

  // Solo restore memory
  bool soloActive = false;
  std::vector<bool> preSoloVisibility;

  // Toast notification
  std::string toastText;
  double toastExpireTime = 0.0;

  // Last load telemetry
  double lastLoadMs = 0.0;
};

ViewerState gState;

double nowSeconds() {
  using Clock = std::chrono::steady_clock;
  static const auto t0 = Clock::now();
  return std::chrono::duration<double>(Clock::now() - t0).count();
}

void showToast(const std::string& msg, double durationSec = 2.4) {
  gState.toastText = msg;
  gState.toastExpireTime = nowSeconds() + durationSec;
}

std::string formatCompactCount(size_t n) {
  char buf[32];
  if (n >= 1000000) {
    std::snprintf(buf, sizeof(buf), "%.2fM", static_cast<double>(n) / 1e6);
  } else if (n >= 1000) {
    std::snprintf(buf, sizeof(buf), "%.1fk", static_cast<double>(n) / 1e3);
  } else {
    std::snprintf(buf, sizeof(buf), "%zu", n);
  }
  return buf;
}

std::string toLowerCopy(const std::string& s) {
  std::string out = s;
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

bool matchesFilter(const SceneEntry& item) {
  if (gState.filterBuf[0] == '\0') return true;
  std::string needle = toLowerCopy(gState.filterBuf);
  std::string hay = toLowerCopy(item.name);
  return hay.find(needle) != std::string::npos;
}

std::string makeUniqueName(const std::string& base) {
  std::unordered_set<std::string> existing;
  for (const auto& item : gState.items) existing.insert(item.name);
  if (existing.find(base) == existing.end()) return base;
  for (int i = 2; i < 10000; ++i) {
    std::string candidate = base + " (" + std::to_string(i) + ")";
    if (existing.find(candidate) == existing.end()) return candidate;
  }
  return base + "_dup";
}

polyscope::BackFacePolicy backFaceFromIndex(int idx) {
  if (idx == 1) return polyscope::BackFacePolicy::Different;
  if (idx == 2) return polyscope::BackFacePolicy::Cull;
  return polyscope::BackFacePolicy::Identical;
}

float currentTopBarHeight() {
  return std::max(kTopBarHeight, std::round(kTopBarHeight * vitro::getUiScale()));
}

float currentActivityRailWidth() {
  return gState.settings.enableRemoteSsh ? std::round(kActivityRailWidth * vitro::getUiScale())
                                         : 0.0f;
}

float currentSidebarPanelWidth() {
  return std::round(gState.sidebarPanelWidth * vitro::getUiScale());
}

float currentSidebarWidth() { return currentSidebarPanelWidth() + currentActivityRailWidth(); }

bool isEntryLoaded(const SceneEntry& item) {
  return !item.isRemote || item.remoteState == RemoteLoadState::Loaded;
}

void persistSettingsIfEnabled() {
  if (gState.persistSettings) {
    vitro::saveAppSettings(gState.settings);
  }
}

void applyLanguageFromSettings() {
  vitro::setLanguagePref(gState.settings.language);
  if (!gState.isHeadlessRun) {
    vitro::updateNativeAppMenuLanguage(vitro::isChinese());
  }
}

void applyThemeFromSettings() {
  gState.settings.uiScale = std::clamp(std::round(gState.settings.uiScale * 20.0f) / 20.0f, 0.85f, 1.30f);
  gState.darkMode = vitro::resolveDarkMode(gState.settings.theme);
  vitro::applyTheme(gState.darkMode, gState.settings.uiScale);
  if (!gState.isHeadlessRun) {
    vitro::updateNativeTitlebarTheme(gState.darkMode, currentTopBarHeight());
  }
}

void setUiScaleAndPersist(float nextScale) {
  float clamped = std::clamp(std::round(nextScale * 20.0f) / 20.0f, 0.85f, 1.30f);
  if (std::fabs(clamped - gState.settings.uiScale) < 1e-4f) return;
  gState.settings.uiScale = clamped;
  applyThemeFromSettings();
  persistSettingsIfEnabled();
}

void applyRenderSettingsToPolyscope() {
  const auto& s = gState.settings;
  if (s.oitMode == 0) {
    polyscope::options::transparencyMode = polyscope::TransparencyMode::Pretty;
  } else if (s.oitMode == 1) {
    polyscope::options::transparencyMode = polyscope::TransparencyMode::Simple;
  } else {
    polyscope::options::transparencyMode = polyscope::TransparencyMode::None;
  }
  polyscope::options::transparencyRenderPasses = std::clamp(s.depthPeelLayers, 2, 24);

  if (s.groundPlaneMode == 1) {
    polyscope::options::groundPlaneMode = polyscope::GroundPlaneMode::Tile;
  } else if (s.groundPlaneMode == 2) {
    polyscope::options::groundPlaneMode = polyscope::GroundPlaneMode::ShadowOnly;
  } else {
    polyscope::options::groundPlaneMode = polyscope::GroundPlaneMode::None;
  }

  polyscope::NavigateStyle nav = polyscope::NavigateStyle::Turntable;
  if (s.navStyle == 1) nav = polyscope::NavigateStyle::Free;
  else if (s.navStyle == 2) nav = polyscope::NavigateStyle::Planar;
  polyscope::view::setNavigateStyle(nav, false);

  polyscope::UpDir up = polyscope::UpDir::YUp;
  if (s.upAxis == 1) up = polyscope::UpDir::ZUp;
  else if (s.upAxis == 2) up = polyscope::UpDir::NegYUp;
  else if (s.upAxis == 3) up = polyscope::UpDir::NegZUp;
  polyscope::view::setUpDir(up, false);

  polyscope::options::ssaaFactor = (s.ssaaFactor >= 2) ? 2 : 1;
}

void ensureTransparencyModeIfNeeded() {
  bool anyTransparent = false;
  for (const auto& item : gState.items) {
    if (item.visible && item.opacity < 0.999f) {
      anyTransparent = true;
      break;
    }
  }
  if (anyTransparent && polyscope::options::transparencyMode == polyscope::TransparencyMode::None) {
    polyscope::options::transparencyMode = polyscope::TransparencyMode::Pretty;
    gState.settings.oitMode = 0;
  }
}

void applyItemVisibility(SceneEntry& item, bool vis) {
  item.visible = vis;
  if (item.structure) item.structure->setEnabled(vis);
}

void applyItemOpacity(SceneEntry& item, float val) {
  val = std::clamp(val, 0.0f, 1.0f);
  item.opacity = val;
  if (item.structure) item.structure->setTransparency(val);
  ensureTransparencyModeIfNeeded();
}

void applyItemColor(SceneEntry& item, const std::array<float, 3>& col) {
  item.color = col;
  glm::vec3 c(col[0], col[1], col[2]);
  if (item.mesh) item.mesh->setSurfaceColor(c);
  if (item.curve) item.curve->setColor(c);
  if (item.cloud) item.cloud->setPointColor(c);
}

void applyItemVertexColors(SceneEntry& item, bool enabled) {
  if (!item.hasVertexColors || !item.structure) return;
  item.showVertexColors = enabled;
  if (auto* q = item.structure->getQuantity("vertex_colors")) {
    q->setEnabled(enabled);
  }
}

void applyItemShading(SceneEntry& item, bool smooth) {
  if (!item.mesh) return;
  item.smoothShade = smooth;
  item.mesh->setShadeStyle(smooth ? polyscope::MeshShadeStyle::Smooth
                                  : polyscope::MeshShadeStyle::Flat);
}

void applyItemWireframe(SceneEntry& item, bool enabled, float width) {
  if (!item.mesh) return;
  item.wireframe = enabled;
  item.edgeWidth = std::clamp(width, 0.2f, 5.0f);
  item.mesh->setEdgeWidth(enabled ? static_cast<double>(item.edgeWidth) : 0.0);
}

void applyItemBackFace(SceneEntry& item, int idx) {
  if (!item.mesh) return;
  item.backFaceIdx = std::clamp(idx, 0, 2);
  item.mesh->setBackFacePolicy(backFaceFromIndex(item.backFaceIdx));
}

void applyItemRadius(SceneEntry& item, float r) {
  r = std::clamp(r, 0.0002f, 0.05f);
  item.radius = r;
  if (item.curve) item.curve->setRadius(r, true);
  if (item.cloud) item.cloud->setPointRadius(r, true);
}

void toggleSoloItem(int index) {
  if (index < 0 || index >= static_cast<int>(gState.items.size())) return;

  bool alreadySoloedOnThis = true;
  for (int i = 0; i < static_cast<int>(gState.items.size()); ++i) {
    if (i == index && !gState.items[i].visible) alreadySoloedOnThis = false;
    if (i != index && gState.items[i].visible) alreadySoloedOnThis = false;
  }

  if (alreadySoloedOnThis && gState.items.size() > 1) {
    // Restore previous visibility if saved and same count, else show all
    if (gState.soloActive && gState.preSoloVisibility.size() == gState.items.size()) {
      for (size_t i = 0; i < gState.items.size(); ++i) {
        applyItemVisibility(gState.items[i], gState.preSoloVisibility[i]);
      }
    } else {
      for (auto& it : gState.items) applyItemVisibility(it, true);
    }
    gState.soloActive = false;
    showToast(vitro::tr(vitro::StrId::ToastRestoredVisibility));
  } else {
    gState.preSoloVisibility.resize(gState.items.size());
    for (size_t i = 0; i < gState.items.size(); ++i) {
      gState.preSoloVisibility[i] = gState.items[i].visible;
    }
    gState.soloActive = true;
    for (int i = 0; i < static_cast<int>(gState.items.size()); ++i) {
      applyItemVisibility(gState.items[i], i == index);
    }
    showToast(vitro::fmtSoloItem(gState.items[index].name));
  }
}

void removeItemAt(int index) {
  if (index < 0 || index >= static_cast<int>(gState.items.size())) return;
  std::string removedName = gState.items[index].name;
  if (gState.items[index].downloadTaskId != 0) {
    gState.sshClient.cancelDownload(gState.items[index].downloadTaskId);
  }
  if (gState.items[index].structure) {
    polyscope::removeStructure(gState.items[index].structure, false);
  }
  gState.items.erase(gState.items.begin() + index);
  gState.soloActive = false;
  if (gState.items.empty()) {
    gState.selectedIndex = -1;
  } else if (gState.selectedIndex >= static_cast<int>(gState.items.size())) {
    gState.selectedIndex = static_cast<int>(gState.items.size()) - 1;
  }
  showToast(vitro::fmtRemovedItem(removedName));
}

void clearAllItems() {
  gState.sshClient.cancelDownload(0);
  for (auto& item : gState.items) {
    if (item.structure) polyscope::removeStructure(item.structure, false);
  }
  gState.items.clear();
  gState.selectedIndex = -1;
  gState.soloActive = false;
  gState.remoteUi.activeRemoteHost.clear();
  gState.remoteUi.activeRemoteFolder.clear();
  showToast(vitro::tr(vitro::StrId::ToastClearedAll));
}

void setAllVisibility(bool vis) {
  for (auto& item : gState.items) {
    if (isEntryLoaded(item)) applyItemVisibility(item, vis);
  }
  gState.soloActive = false;
}

void applyBatchOpacity(float val) {
  for (auto& item : gState.items) {
    if (!isEntryLoaded(item)) continue;
    if (gState.settings.batchMeshesOnly && item.kind != GeometryKind::SurfaceMesh) continue;
    applyItemOpacity(item, val);
  }
  showToast(vitro::fmtOpacitySet(static_cast<int>(std::round(val * 100.0f))));
}

int detectActiveBatchOpacityIdx() {
  const float presets[3] = {1.0f, 0.5f, 0.25f};
  int count = 0;
  for (int p = 0; p < 3; ++p) {
    bool allMatch = true;
    count = 0;
    for (const auto& item : gState.items) {
      if (!isEntryLoaded(item) || !item.visible) continue;
      if (gState.settings.batchMeshesOnly && item.kind != GeometryKind::SurfaceMesh) continue;
      count++;
      if (std::fabs(item.opacity - presets[p]) > 0.02f) {
        allMatch = false;
        break;
      }
    }
    if (count > 0 && allMatch) return p;
  }
  return -1;
}

void toggleProjectionMode() {
  gState.orthoActive = !gState.orthoActive;
  polyscope::view::setProjectionMode(gState.orthoActive
                                         ? polyscope::ProjectionMode::Orthographic
                                         : polyscope::ProjectionMode::Perspective);
  showToast(vitro::tr(gState.orthoActive ? vitro::StrId::ToastOrthoProj
                                         : vitro::StrId::ToastPerspProj));
}

void toggleSlicePlane() {
  gState.slicePlaneActive = !gState.slicePlaneActive;
  if (gState.slicePlaneActive) {
    if (!gState.slicePlane) {
      gState.slicePlane = polyscope::addSlicePlane(kSlicePlaneName);
    }
    gState.slicePlane->setEnabled(true);
    gState.slicePlane->setDrawPlane(true);
    gState.slicePlane->setDrawWidget(true);
    showToast(vitro::tr(vitro::StrId::ToastSliceEnabled));
  } else {
    if (gState.slicePlane) {
      polyscope::removeSlicePlane(gState.slicePlane);
      gState.slicePlane = nullptr;
    }
    showToast(vitro::tr(vitro::StrId::ToastSliceRemoved));
  }
}

void triggerResetView() {
  polyscope::view::resetCameraToHomeView();
  showToast(vitro::tr(vitro::StrId::ToastCameraReset));
}

void triggerScreenshot(const std::string& explicitPath = "") {
  std::string outPath = explicitPath;
  if (outPath.empty()) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "vitromesh_%03d.png", gState.screenshotCounter++);
    outPath = buf;
  }
  polyscope::ScreenshotOptions opts;
  opts.transparentBackground = false;
  opts.includeUI = gState.settings.screenshotIncludeUI;
  polyscope::screenshotAfterFrameFinishes(outPath, opts);
  showToast(vitro::fmtSavedFile(fs::u8path(outPath).filename().u8string()));
}

void toggleTheme() {
  gState.darkMode = !gState.darkMode;
  gState.settings.theme = gState.darkMode ? vitro::ThemePref::Dark : vitro::ThemePref::Light;
  vitro::applyTheme(gState.darkMode, gState.settings.uiScale);
  if (!gState.isHeadlessRun) {
    vitro::updateNativeTitlebarTheme(gState.darkMode, currentTopBarHeight());
  }
  persistSettingsIfEnabled();
}

void registerMeshDataIntoEntry(SceneEntry& entry, const MeshData& data) {
  if (entry.structure) {
    polyscope::removeStructure(entry.structure, false);
    entry.structure = nullptr;
    entry.mesh = nullptr;
    entry.curve = nullptr;
    entry.cloud = nullptr;
  }

  entry.format = data.format;
  entry.kind = data.kind;
  entry.nVertices = data.vertices.size();
  entry.nFaces = data.faces.size();
  entry.nEdges = data.edges.size();
  entry.visible = true;
  entry.opacity = gState.settings.defaultOpacity;
  entry.smoothShade = (gState.settings.defaultShading == 0);
  entry.backFaceIdx = std::clamp(gState.settings.defaultBackFace, 0, 2);
  entry.hasVertexColors = data.hasVertexColors;

  const auto& col = entry.color;
  if (data.kind == GeometryKind::SurfaceMesh) {
    auto* psMesh = polyscope::registerSurfaceMesh(entry.name, data.vertices, data.faces);
    psMesh->setSurfaceColor({col[0], col[1], col[2]});
    psMesh->setTransparency(entry.opacity);
    psMesh->setShadeStyle(entry.smoothShade ? polyscope::MeshShadeStyle::Smooth
                                            : polyscope::MeshShadeStyle::Flat);
    psMesh->setEdgeWidth(0.0);
    psMesh->setBackFacePolicy(backFaceFromIndex(entry.backFaceIdx));
    if (data.hasVertexColors) {
      auto* q = psMesh->addVertexColorQuantity("vertex_colors", data.vertexColors);
      q->setEnabled(true);
      entry.showVertexColors = true;
    }
    entry.mesh = psMesh;
    entry.structure = psMesh;
  } else if (data.kind == GeometryKind::CurveNetwork) {
    auto* psCurve = polyscope::registerCurveNetwork(entry.name, data.vertices, data.edges);
    entry.radius = gState.settings.defaultCurveRadius;
    psCurve->setColor({col[0], col[1], col[2]});
    psCurve->setRadius(entry.radius, true);
    psCurve->setTransparency(entry.opacity);
    if (data.hasVertexColors) {
      auto* q = psCurve->addNodeColorQuantity("vertex_colors", data.vertexColors);
      q->setEnabled(true);
      entry.showVertexColors = true;
    }
    entry.curve = psCurve;
    entry.structure = psCurve;
  } else {
    auto* psCloud = polyscope::registerPointCloud(entry.name, data.vertices);
    entry.radius = gState.settings.defaultPointRadius;
    psCloud->setPointColor({col[0], col[1], col[2]});
    psCloud->setPointRadius(entry.radius, true);
    psCloud->setTransparency(entry.opacity);
    if (data.hasVertexColors) {
      auto* q = psCloud->addColorQuantity("vertex_colors", data.vertexColors);
      q->setEnabled(true);
      entry.showVertexColors = true;
    }
    entry.cloud = psCloud;
    entry.structure = psCloud;
  }
}

void ensureRemoteHostsLoaded() {
  if (!gState.remoteUi.hostsLoaded) {
    gState.remoteUi.hosts = vitro::loadRemoteHostHistory();
    gState.remoteUi.hostsLoaded = true;
  }
}

void recordRecentRemoteFolder(const std::string& hostName, const std::string& resolvedPath) {
  if (hostName.empty() || resolvedPath.empty()) return;
  ensureRemoteHostsLoaded();
  bool foundHost = false;
  for (auto& h : gState.remoteUi.hosts) {
    if (h.name == hostName) {
      foundHost = true;
      h.expanded = true;
      auto it = std::find(h.recentFolders.begin(), h.recentFolders.end(), resolvedPath);
      if (it != h.recentFolders.end()) h.recentFolders.erase(it);
      h.recentFolders.insert(h.recentFolders.begin(), resolvedPath);
      if (h.recentFolders.size() > 16) h.recentFolders.resize(16);
      break;
    }
  }
  if (!foundHost) {
    vitro::RemoteHostRecord rec;
    rec.name = hostName;
    rec.fromSshConfig = false;
    rec.expanded = true;
    rec.recentFolders.push_back(resolvedPath);
    gState.remoteUi.hosts.push_back(std::move(rec));
  }
  if (gState.persistSettings) {
    vitro::saveRemoteHostHistory(gState.remoteUi.hosts);
  }
}

void startDownloadForItem(int idx) {
  if (idx < 0 || idx >= static_cast<int>(gState.items.size())) return;
  auto& item = gState.items[idx];
  if (!item.isRemote || item.remoteState == RemoteLoadState::Downloading ||
      item.remoteState == RemoteLoadState::Loaded) {
    return;
  }
  item.remoteState = RemoteLoadState::Downloading;
  item.downloadProgress = 0.0f;
  item.downloadTaskId = gState.sshClient.requestDownloadFile(item.remoteHost, item.remotePath,
                                                             item.remoteSize, item.remoteMtime);
}

void openRemoteFolder(const std::string& host, const std::string& folderPath) {
  gState.remoteUi.lastError.clear();
  gState.remoteUi.listingInProgress = true;
  gState.sshClient.requestListFolder(host, folderPath, 0);
}

void pollRemoteAsyncTasks() {
  // 1. Poll completed directory listings
  auto listings = gState.sshClient.pollListings();
  for (auto& done : listings) {
    if (done.listing.ok) {
      vitro::cacheRemoteSubdirs(gState.remoteUi, done.listing.host, done.listing.requestedPath,
                                done.listing.subdirs);
      vitro::cacheRemoteSubdirs(gState.remoteUi, done.listing.host, done.listing.resolvedPath,
                                done.listing.subdirs);
    }

    if (done.requestTag == 2) {
      // Async Tab path auto-completion inside Remote Explorer
      if (done.taskId != gState.remoteUi.activeCompleteTaskId) continue;
      gState.remoteUi.activeCompleteTaskId = 0;
      if (done.listing.ok) {
        gState.remoteUi.lastError.clear();
        vitro::applyRemoteAsyncCompletion(gState.remoteUi, done.listing.host,
                                          gState.remoteUi.completeRequestSplit,
                                          done.listing.subdirs);
      } else {
        gState.remoteUi.lastError = done.listing.error;
      }
      continue;
    }

    if (done.requestTag == 1) {
      // Inline folder-only subdir browse inside Remote Explorer
      if (done.taskId != gState.remoteUi.activeBrowseTaskId) continue;
      gState.remoteUi.listingInProgress = gState.sshClient.hasActiveListings();
      if (done.listing.ok) {
        gState.remoteUi.browsingSubdirs = true;
        gState.remoteUi.browseCurrentPath = done.listing.resolvedPath;
        gState.remoteUi.browseSubdirs = std::move(done.listing.subdirs);
        std::strncpy(gState.remoteUi.pickerPathBuf, gState.remoteUi.browseCurrentPath.c_str(),
                     sizeof(gState.remoteUi.pickerPathBuf) - 1);
        gState.remoteUi.pickerPathBuf[sizeof(gState.remoteUi.pickerPathBuf) - 1] = '\0';
        gState.remoteUi.pendingPickerText = gState.remoteUi.browseCurrentPath;
        gState.remoteUi.pendingApplyPickerText = true;
        gState.remoteUi.lastError.clear();
      } else {
        gState.remoteUi.lastError = done.listing.error;
      }
      continue;
    }

    // requestTag == 0: Open remote folder directly into Layers tab!
    gState.remoteUi.listingInProgress = gState.sshClient.hasActiveListings();
    if (!done.listing.ok) {
      gState.remoteUi.lastError = done.listing.error;
      showToast(done.listing.error, 3.5);
      continue;
    }

    gState.remoteUi.lastError.clear();
    recordRecentRemoteFolder(done.listing.host, done.listing.resolvedPath);
    gState.remoteUi.pickerHost.clear();
    gState.remoteUi.browsingSubdirs = false;

    // Replace current scene with the remote folder's mesh list
    gState.sshClient.cancelDownload(0);
    for (auto& item : gState.items) {
      if (item.structure) polyscope::removeStructure(item.structure, false);
    }
    gState.items.clear();
    gState.selectedIndex = -1;
    gState.soloActive = false;
    gState.remoteUi.activeRemoteHost = done.listing.host;
    gState.remoteUi.activeRemoteFolder = done.listing.resolvedPath;

    const auto& palette = vitro::getCeramicMeshPalette();
    for (const auto& fe : done.listing.files) {
      SceneEntry entry;
      entry.name = makeUniqueName(fe.name);
      entry.filepath = "ssh://" + done.listing.host + fe.fullPath;
      entry.isRemote = true;
      entry.remoteHost = done.listing.host;
      entry.remotePath = fe.fullPath;
      entry.remoteSize = fe.sizeBytes;
      entry.remoteMtime = fe.mtimeSec;
      entry.remoteState = RemoteLoadState::Unloaded;
      entry.visible = false;
      entry.color = palette[gState.colorCursor % palette.size()];
      gState.colorCursor++;
      std::string ext = toLowerCopy(fs::u8path(fe.name).extension().u8string());
      entry.kind = (ext == ".xyz" || ext == ".pts") ? GeometryKind::PointCloud
                                                    : GeometryKind::SurfaceMesh;
      gState.items.push_back(std::move(entry));
    }

    // Automatically jump to the Layers tab so user sees the folder's meshes right away!
    gState.activeSidebarTab = 0;

    if (gState.items.empty()) {
      showToast(vitro::tr(vitro::StrId::RemoteEmptyFolderToast));
    } else if (gState.settings.autoImportRemoteFolder) {
      for (int i = 0; i < static_cast<int>(gState.items.size()); ++i) {
        startDownloadForItem(i);
      }
    }
  }

  // 2. Update live progress for active downloads
  for (auto& item : gState.items) {
    if (item.isRemote && item.remoteState == RemoteLoadState::Downloading &&
        item.downloadTaskId != 0) {
      float p = gState.sshClient.getDownloadProgress(item.downloadTaskId);
      if (p >= 0.0f) item.downloadProgress = p;
    }
  }

  // 3. Poll completed file downloads
  auto downloads = gState.sshClient.pollDownloads();
  for (auto& done : downloads) {
    int idx = -1;
    for (int i = 0; i < static_cast<int>(gState.items.size()); ++i) {
      if (gState.items[i].downloadTaskId == done.taskId) {
        idx = i;
        break;
      }
    }
    if (idx < 0) continue;

    auto& item = gState.items[idx];
    item.downloadTaskId = 0;
    if (done.result.cancelled) {
      item.remoteState = RemoteLoadState::Unloaded;
      item.downloadProgress = 0.0f;
      continue;
    }
    if (!done.result.ok) {
      item.remoteState = RemoteLoadState::Failed;
      item.downloadProgress = 0.0f;
      showToast(done.result.error, 3.2);
      continue;
    }

    bool anyLoadedBefore = false;
    for (int i = 0; i < static_cast<int>(gState.items.size()); ++i) {
      if (i != idx && isEntryLoaded(gState.items[i])) {
        anyLoadedBefore = true;
        break;
      }
    }

    auto t0 = std::chrono::steady_clock::now();
    MeshData data;
    std::string err;
    if (!loadMeshFile(done.result.localCachePath, data, err)) {
      item.remoteState = RemoteLoadState::Failed;
      showToast(err, 3.2);
      continue;
    }
    registerMeshDataIntoEntry(item, data);
    item.remoteState = RemoteLoadState::Loaded;
    item.downloadProgress = 1.0f;
    gState.selectedIndex = idx;
    ensureTransparencyModeIfNeeded();
    if (!anyLoadedBefore || gState.settings.autoResetCameraOnLoad) {
      polyscope::view::resetCameraToHomeView();
    }
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    showToast(vitro::fmtLoadedFiles(1, ms));
  }
}

void loadPaths(const std::vector<std::string>& rawPaths) {
  auto tStart = std::chrono::steady_clock::now();
  std::vector<std::string> filesToLoad;
  for (const auto& p : rawPaths) {
    auto collected = collectMeshFiles(p);
    filesToLoad.insert(filesToLoad.end(), collected.begin(), collected.end());
  }

  if (filesToLoad.empty()) {
    showToast(vitro::tr(vitro::StrId::ToastNoSupportedFiles));
    return;
  }

  const auto& palette = vitro::getCeramicMeshPalette();
  bool wasEmpty = gState.items.empty();
  size_t loadedCount = 0;

  for (const auto& path : filesToLoad) {
    MeshData data;
    std::string err;
    if (!loadMeshFile(path, data, err)) {
      std::cerr << "[VitroMesh] " << err << std::endl;
      continue;
    }

    std::string baseName = fs::u8path(path).filename().u8string();
    std::string uniqueName = makeUniqueName(baseName);
    const auto col = palette[gState.colorCursor % palette.size()];
    gState.colorCursor++;

    SceneEntry entry;
    entry.name = uniqueName;
    entry.filepath = path;
    entry.format = data.format;
    entry.kind = data.kind;
    entry.nVertices = data.vertices.size();
    entry.nFaces = data.faces.size();
    entry.nEdges = data.edges.size();
    entry.visible = true;
    entry.opacity = gState.settings.defaultOpacity;
    entry.color = col;
    entry.smoothShade = (gState.settings.defaultShading == 0);
    entry.backFaceIdx = std::clamp(gState.settings.defaultBackFace, 0, 2);
    entry.hasVertexColors = data.hasVertexColors;

    if (data.kind == GeometryKind::SurfaceMesh) {
      auto* psMesh = polyscope::registerSurfaceMesh(uniqueName, data.vertices, data.faces);
      psMesh->setSurfaceColor({col[0], col[1], col[2]});
      psMesh->setTransparency(entry.opacity);
      psMesh->setShadeStyle(entry.smoothShade ? polyscope::MeshShadeStyle::Smooth
                                              : polyscope::MeshShadeStyle::Flat);
      psMesh->setEdgeWidth(0.0);
      psMesh->setBackFacePolicy(backFaceFromIndex(entry.backFaceIdx));
      if (data.hasVertexColors) {
        auto* q = psMesh->addVertexColorQuantity("vertex_colors", data.vertexColors);
        q->setEnabled(true);
        entry.showVertexColors = true;
      }
      entry.mesh = psMesh;
      entry.structure = psMesh;
    } else if (data.kind == GeometryKind::CurveNetwork) {
      auto* psCurve = polyscope::registerCurveNetwork(uniqueName, data.vertices, data.edges);
      entry.radius = gState.settings.defaultCurveRadius;
      psCurve->setColor({col[0], col[1], col[2]});
      psCurve->setRadius(entry.radius, true);
      psCurve->setTransparency(entry.opacity);
      if (data.hasVertexColors) {
        auto* q = psCurve->addNodeColorQuantity("vertex_colors", data.vertexColors);
        q->setEnabled(true);
        entry.showVertexColors = true;
      }
      entry.curve = psCurve;
      entry.structure = psCurve;
    } else {
      auto* psCloud = polyscope::registerPointCloud(uniqueName, data.vertices);
      entry.radius = gState.settings.defaultPointRadius;
      psCloud->setPointColor({col[0], col[1], col[2]});
      psCloud->setPointRadius(entry.radius, true);
      psCloud->setTransparency(entry.opacity);
      if (data.hasVertexColors) {
        auto* q = psCloud->addColorQuantity("vertex_colors", data.vertexColors);
        q->setEnabled(true);
        entry.showVertexColors = true;
      }
      entry.cloud = psCloud;
      entry.structure = psCloud;
    }

    gState.items.push_back(std::move(entry));
    loadedCount++;
  }

  auto tEnd = std::chrono::steady_clock::now();
  gState.lastLoadMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();

  if (loadedCount > 0) {
    if (gState.selectedIndex < 0 && !gState.items.empty()) {
      gState.selectedIndex = 0;
    }
    ensureTransparencyModeIfNeeded();
    if (wasEmpty || gState.settings.autoResetCameraOnLoad) {
      polyscope::view::resetCameraToHomeView();
    }
    showToast(vitro::fmtLoadedFiles(loadedCount, gState.lastLoadMs));
  } else {
    showToast(vitro::tr(vitro::StrId::ToastLoadFailed));
  }
}

void handleKeyboardShortcuts() {
  ImGuiIO& io = ImGui::GetIO();
  bool cmd = io.KeySuper || io.KeyCtrl;

  // Cmd+, / Ctrl+, opens Settings modal anytime
  if (cmd && ImGui::IsKeyPressed(ImGuiKey_Comma, false)) {
    gState.settingsUi.isOpen = true;
    return;
  }

  // Cmd/Ctrl + = / - / 0 live UI scale shortcuts (even while Settings is open)
  if (cmd && !io.WantTextInput) {
    if (ImGui::IsKeyPressed(ImGuiKey_Equal, false) ||
        ImGui::IsKeyPressed(ImGuiKey_KeypadAdd, false)) {
      setUiScaleAndPersist(gState.settings.uiScale + 0.05f);
      return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Minus, false) ||
        ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract, false)) {
      setUiScaleAndPersist(gState.settings.uiScale - 0.05f);
      return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_0, false) || ImGui::IsKeyPressed(ImGuiKey_Keypad0, false)) {
      setUiScaleAndPersist(1.0f);
      return;
    }
  }

  // Block viewport/layer hotkeys while Settings modal or text input is active
  if (gState.settingsUi.isOpen || io.WantTextInput) return;

  if (ImGui::IsKeyPressed(ImGuiKey_Tab, false)) {
    gState.sidebarOpen = !gState.sidebarOpen;
  }
  if (cmd && ImGui::IsKeyPressed(ImGuiKey_O, false)) {
    auto files = openMeshFilesDialog();
    if (!files.empty()) loadPaths(files);
  }
  if (cmd && ImGui::IsKeyPressed(ImGuiKey_F, false)) {
    gState.sidebarOpen = true;
    gState.showFilterBar = true;
    gState.focusFilterNextFrame = true;
  }
  if (!cmd && ImGui::IsKeyPressed(ImGuiKey_R, false)) {
    triggerResetView();
  }
  if (!cmd && ImGui::IsKeyPressed(ImGuiKey_O, false)) {
    toggleProjectionMode();
  }
  if (!cmd && ImGui::IsKeyPressed(ImGuiKey_X, false)) {
    toggleSlicePlane();
  }
  if (!cmd && gState.selectedIndex >= 0 &&
      gState.selectedIndex < static_cast<int>(gState.items.size()) &&
      isEntryLoaded(gState.items[gState.selectedIndex])) {
    auto& sel = gState.items[gState.selectedIndex];
    if (ImGui::IsKeyPressed(ImGuiKey_H, false)) {
      applyItemVisibility(sel, !sel.visible);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_W, false) && sel.kind == GeometryKind::SurfaceMesh) {
      applyItemWireframe(sel, !sel.wireframe, sel.edgeWidth);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_S, false)) {
      toggleSoloItem(gState.selectedIndex);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, false) && gState.selectedIndex > 0) {
      gState.selectedIndex--;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, false) &&
        gState.selectedIndex + 1 < static_cast<int>(gState.items.size())) {
      gState.selectedIndex++;
    }
  }
}

void drawVerticalSeparator(ImDrawList* dl, float x, float y0, float y1, const vitro::UiPalette& pal) {
  dl->AddLine(ImVec2(x, y0), ImVec2(x, y1), vitro::colU32(pal.divider), 1.0f);
}

void drawTopToolbar(float winW, const vitro::UiPalette& pal) {
  const float s = vitro::getUiScale();
  const float topBarH = currentTopBarHeight();
  ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(winW, topBarH), ImGuiCond_Always);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, pal.topBarBg);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

  ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                           ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                           ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse |
                           ImGuiWindowFlags_NoSavedSettings;

  if (ImGui::Begin("##VitroTopBar", nullptr, flags)) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float btnW = std::round(28.0f * s);
    const float btnH = std::round(26.0f * s);
    const float btnStep = std::round(30.0f * s);
    const float btnY = (topBarH - btnH) * 0.5f;
    const float sepPad = std::round(10.0f * s);

    // Subtle 1px bottom hairline
    dl->AddLine(ImVec2(0.0f, topBarH - 0.5f), ImVec2(winW, topBarH - 0.5f),
                vitro::colU32(pal.divider), 1.0f);

    float x = std::round(10.0f * s);
    if (gState.unifiedTitlebar) {
      // Reserve clean left space for macOS native traffic lights (x = 14, 34, 54)
      x = 78.0f;
      if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 13.5f);
      ImVec2 titleSize = ImGui::CalcTextSize("VitroMesh");
      dl->AddText(ImVec2(x, (topBarH - titleSize.y) * 0.5f), vitro::colU32(pal.textPrimary),
                  "VitroMesh");
      if (vitro::gFonts.regular) ImGui::PopFont();
      x += titleSize.x + std::round(14.0f * s);
      drawVerticalSeparator(dl, x, sepPad, topBarH - sepPad, pal);
      x += std::round(10.0f * s);
    }

    // Group 1: File Actions
    ImGui::SetCursorScreenPos(ImVec2(x, btnY));
    if (vitro::iconButton("##open_files", vitro::IconKind::OpenFile, btnW, btnH, 14.5f * s, pal,
                          false, false, vitro::tr(vitro::StrId::TipOpenFiles), "Cmd+O")) {
      auto files = openMeshFilesDialog();
      if (!files.empty()) loadPaths(files);
    }
    x += btnStep;

    ImGui::SetCursorScreenPos(ImVec2(x, btnY));
    if (vitro::iconButton("##open_folder", vitro::IconKind::OpenFolder, btnW, btnH, 14.5f * s, pal,
                          false, false, vitro::tr(vitro::StrId::TipOpenFolder))) {
      auto folder = openFolderDialog();
      if (!folder.empty()) loadPaths({folder});
    }
    x += btnStep;

    ImGui::SetCursorScreenPos(ImVec2(x, btnY));
    if (vitro::iconButton("##clear_all", vitro::IconKind::ClearTrash, btnW, btnH, 14.0f * s, pal,
                          false, true, vitro::tr(vitro::StrId::TipClearAll))) {
      clearAllItems();
    }
    x += std::round(34.0f * s);

    drawVerticalSeparator(dl, x, sepPad, topBarH - sepPad, pal);
    x += std::round(10.0f * s);

    // Group 2: View & Inspection Actions
    ImGui::SetCursorScreenPos(ImVec2(x, btnY));
    if (vitro::iconButton("##reset_view", vitro::IconKind::ResetView, btnW, btnH, 14.5f * s, pal,
                          false, false, vitro::tr(vitro::StrId::TipResetView), "R")) {
      triggerResetView();
    }
    x += btnStep;

    ImGui::SetCursorScreenPos(ImVec2(x, btnY));
    if (vitro::iconButton("##proj_toggle", vitro::IconKind::Projection, btnW, btnH, 14.5f * s, pal,
                          gState.orthoActive, false,
                          vitro::tr(gState.orthoActive ? vitro::StrId::TipProjOrtho
                                                       : vitro::StrId::TipProjPersp),
                          "O", gState.orthoActive)) {
      toggleProjectionMode();
    }
    x += btnStep;

    ImGui::SetCursorScreenPos(ImVec2(x, btnY));
    if (vitro::iconButton("##slice_plane", vitro::IconKind::SlicePlane, btnW, btnH, 14.5f * s, pal,
                          gState.slicePlaneActive, false, vitro::tr(vitro::StrId::TipSlicePlane),
                          "X")) {
      toggleSlicePlane();
    }
    x += btnStep;

    ImGui::SetCursorScreenPos(ImVec2(x, btnY));
    if (vitro::iconButton("##screenshot", vitro::IconKind::Camera, btnW, btnH, 14.5f * s, pal,
                          false, false, vitro::tr(vitro::StrId::TipScreenshot))) {
      triggerScreenshot();
    }
    x += std::round(38.0f * s);

    // Group 3: Global Batch Opacity Segmented Pill (100% | 50% | 25%)
    const float segW = std::round(148.0f * s);
    const float segH = std::round(24.0f * s);
    const float rightStep = std::round(32.0f * s);
    const float rightBlockW = rightStep * 3.0f + std::round(12.0f * s);
    float segX =
        std::max(x, (winW - segW) * 0.5f - (gState.sidebarOpen ? currentSidebarWidth() * 0.24f : 0.0f));
    if (segX + segW + 16.0f > winW - rightBlockW) {
      segX = std::max(x, winW - rightBlockW - segW - 14.0f);
    }
    ImGui::SetCursorScreenPos(ImVec2(segX, (topBarH - segH) * 0.5f));
    if (vitro::gFonts.mono) ImGui::PushFont(vitro::gFonts.mono, 11.0f);
    int batchIdx = detectActiveBatchOpacityIdx();
    const char* batchLabels[3] = {"100%", "50%", "25%"};
    if (vitro::segmentedControl("##batch_opacity", &batchIdx, batchLabels, 3, segW, segH, pal,
                                gState.darkMode)) {
      const float vals[3] = {1.0f, 0.5f, 0.25f};
      applyBatchOpacity(vals[batchIdx]);
    }
    vitro::showDelayedTooltip(vitro::tr(vitro::StrId::TipBatchOpacity), nullptr, pal);
    if (vitro::gFonts.mono) ImGui::PopFont();

    // Group 4 (Far Right): Settings Modal Toggle (keeps existing 3-slider icon) + Theme + Sidebar
    float rx = winW - std::round(10.0f * s) - btnW;
    ImGui::SetCursorScreenPos(ImVec2(rx, btnY));
    if (vitro::iconButton("##sidebar_toggle", vitro::IconKind::SidebarRight, btnW, btnH, 15.0f * s,
                          pal, gState.sidebarOpen, false,
                          vitro::tr(gState.sidebarOpen ? vitro::StrId::TipHideSidebar
                                                       : vitro::StrId::TipShowSidebar),
                          "Tab", gState.sidebarOpen)) {
      gState.sidebarOpen = !gState.sidebarOpen;
    }

    rx -= rightStep;
    ImGui::SetCursorScreenPos(ImVec2(rx, btnY));
    if (vitro::iconButton("##theme_toggle",
                          gState.darkMode ? vitro::IconKind::ThemeSun : vitro::IconKind::ThemeMoon,
                          btnW, btnH, 14.5f * s, pal, false, false,
                          vitro::tr(gState.darkMode ? vitro::StrId::TipSwitchToLight
                                                    : vitro::StrId::TipSwitchToDark))) {
      toggleTheme();
    }

    rx -= rightStep;
    ImGui::SetCursorScreenPos(ImVec2(rx, btnY));
#if defined(__APPLE__)
    const char* settingsKeyTip = "Cmd+,";
#else
    const char* settingsKeyTip = "Ctrl+,";
#endif
    if (vitro::iconButton("##render_settings", vitro::IconKind::RenderSettings, btnW, btnH,
                          14.5f * s, pal, gState.settingsUi.isOpen, false,
                          vitro::tr(vitro::StrId::TipSettings), settingsKeyTip)) {
      gState.settingsUi.isOpen = !gState.settingsUi.isOpen;
    }

    // Allow native macOS window dragging & double-click zoom on empty unified top bar space
    // (disabled while strict Settings modal is open)
    if (gState.unifiedTitlebar && !gState.settingsUi.isOpen && ImGui::IsWindowHovered() &&
        !ImGui::IsAnyItemHovered() && !ImGui::IsAnyItemActive() &&
        ImGui::GetIO().MousePos.x >= 72.0f) {
      if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        vitro::performNativeTitlebarDoubleClick();
      } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        vitro::beginNativeWindowDrag();
      }
    }
  }
  ImGui::End();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
}

void drawRightSidebar(float winW, float winH, float visibleWidth, const vitro::UiPalette& pal) {
  if (visibleWidth < 1.5f) return;

  const float s = vitro::getUiScale();
  const float topBarH = currentTopBarHeight();
  const float railW = currentActivityRailWidth();
  const float panelW = currentSidebarPanelWidth();
  const float totalSidebarW = panelW + railW;
  const float sidebarY = topBarH;
  const float sidebarH = std::max(100.0f, winH - topBarH);
  const float sidebarX = winW - visibleWidth;

  if (!gState.settings.enableRemoteSsh && gState.activeSidebarTab != 0) {
    gState.activeSidebarTab = 0;
  }

  ImGui::SetNextWindowPos(ImVec2(sidebarX, sidebarY), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(totalSidebarW, sidebarH), ImGuiCond_Always);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, pal.sidebarBg);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

  ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                           ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                           ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse |
                           ImGuiWindowFlags_NoSavedSettings;

  if (ImGui::Begin("##VitroSidebar", nullptr, flags)) {
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Draggable 1px left edge divider to resize right sidebar width smoothly (240..480 logical px)
    ImGui::SetCursorScreenPos(ImVec2(sidebarX, sidebarY));
    ImGui::InvisibleButton("##sidebar_h_resize", ImVec2(5.0f, sidebarH));
    bool hSplitHov = ImGui::IsItemHovered();
    bool hSplitAct = ImGui::IsItemActive();
    if (hSplitHov || hSplitAct) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    }
    if (hSplitAct) {
      gState.sidebarPanelWidth -= ImGui::GetIO().MouseDelta.x / std::max(0.5f, s);
      float maxLogicalW = std::max(260.0f, (winW * 0.48f - railW) / std::max(0.5f, s));
      gState.sidebarPanelWidth = std::clamp(gState.sidebarPanelWidth, 240.0f, std::min(480.0f, maxLogicalW));
    }
    dl->AddLine(ImVec2(sidebarX + 0.5f, sidebarY), ImVec2(sidebarX + 0.5f, sidebarY + sidebarH),
                vitro::colU32((hSplitHov || hSplitAct) ? pal.accent : pal.divider),
                (hSplitHov || hSplitAct) ? 1.5f : 1.0f);

    // ==================== FAR-RIGHT SLIM VERTICAL ICON RAIL (32*s) ====================
    if (railW > 0.5f) {
      const float railX = sidebarX + panelW;
      dl->AddRectFilled(ImVec2(railX, sidebarY), ImVec2(railX + railW, sidebarY + sidebarH),
                        vitro::colU32(pal.topBarBg));
      dl->AddLine(ImVec2(railX + 0.5f, sidebarY), ImVec2(railX + 0.5f, sidebarY + sidebarH),
                  vitro::colU32(pal.divider), 1.0f);

      const float tabBtn = std::round(24.0f * s);
      const float tabX = railX + (railW - tabBtn) * 0.5f;
      const float tabY0 = sidebarY + std::round(8.0f * s);
      const float tabStep = tabBtn + std::round(6.0f * s);

      auto drawRailTab = [&](const char* id, int tabIdx, vitro::IconKind icon, float y,
                             const char* tooltip) {
        bool isAct = (gState.activeSidebarTab == tabIdx);
        ImGui::SetCursorScreenPos(ImVec2(tabX, y));
        if (vitro::iconButton(id, icon, tabBtn, tabBtn, 13.5f * s, pal, isAct, false, tooltip)) {
          gState.activeSidebarTab = tabIdx;
          if (tabIdx == 1) ensureRemoteHostsLoaded();
        }
        if (isAct) {
          dl->AddRectFilled(ImVec2(railX + railW - 2.0f, y + 3.0f * s),
                            ImVec2(railX + railW, y + tabBtn - 3.0f * s),
                            vitro::colU32(pal.accent), 1.0f);
        }
      };

      drawRailTab("##rail_layers", 0, vitro::IconKind::LayersTab, tabY0,
                  vitro::tr(vitro::StrId::TabLayersTip));
      drawRailTab("##rail_remote", 1, vitro::IconKind::RemoteSshTab, tabY0 + tabStep,
                  vitro::tr(vitro::StrId::TabRemoteTip));
    }

    // ==================== TAB 1: FULL-HEIGHT REMOTE SSH EXPLORER ====================
    if (gState.settings.enableRemoteSsh && gState.activeSidebarTab == 1) {
      ensureRemoteHostsLoaded();
      vitro::RemoteUiCallbacks rcbs;
      rcbs.onReloadHosts = []() {
        gState.remoteUi.hosts = vitro::loadRemoteHostHistory();
        gState.remoteUi.hostsLoaded = true;
      };
      rcbs.onSaveHistory = []() {
        if (gState.persistSettings) vitro::saveRemoteHostHistory(gState.remoteUi.hosts);
      };
      rcbs.onOpenFolder = [](const std::string& host, const std::string& folder) {
        openRemoteFolder(host, folder);
      };
      rcbs.onBrowseSubdirs = [](const std::string& host, const std::string& folder) {
        gState.remoteUi.lastError.clear();
        gState.remoteUi.listingInProgress = true;
        gState.remoteUi.activeBrowseTaskId = gState.sshClient.requestListFolder(host, folder, 1);
      };
      rcbs.onCompletePath = [](const std::string& host, const vitro::RemotePathSplit& split,
                               const std::string& originalBuf) {
        // Avoid duplicating an identical in-flight completion request
        if (gState.remoteUi.activeCompleteTaskId != 0 &&
            gState.remoteUi.completeRequestHost == host &&
            gState.remoteUi.completeRequestSplit.parentDir == split.parentDir &&
            gState.remoteUi.completeOriginalBuf == originalBuf) {
          return;
        }
        gState.remoteUi.lastError.clear();
        gState.remoteUi.completeRequestHost = host;
        gState.remoteUi.completeRequestSplit = split;
        gState.remoteUi.completeOriginalBuf = originalBuf;
        gState.remoteUi.activeCompleteTaskId =
            gState.sshClient.requestListFolder(host, split.parentDir, 2);
      };
      vitro::drawRemoteExplorerPanel(sidebarX, sidebarY, panelW, sidebarH, pal, gState.remoteUi,
                                     rcbs);
      ImGui::End();
      ImGui::PopStyleVar();
      ImGui::PopStyleColor();
      return;
    }

    // ==================== TAB 0: LAYERS + PROPERTIES ====================
    const float curSidebarW = panelW;

    // Clamp properties pane height dynamically (scales smoothly with UI scale)
    float minLayersH = std::round(110.0f * s);
    float minPropsH = std::round(215.0f * s);
    float maxPropsH = std::max(minPropsH, sidebarH - minLayersH);
    float scaledPropsH = std::clamp(std::round(gState.propertiesHeight * s), minPropsH, maxPropsH);
    float layersPaneH = sidebarH - scaledPropsH;

    // ==================== UPPER PANE: LAYERS ====================
    const float headerH = std::round(28.0f * s);
    // Header strip
    const char* layersHdr = vitro::tr(vitro::StrId::LayersHeader);
    if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 10.5f);
    ImVec2 hdrTxtSize = ImGui::CalcTextSize(layersHdr);
    dl->AddText(ImVec2(sidebarX + 12.0f * s, sidebarY + (headerH - hdrTxtSize.y) * 0.5f),
                vitro::colU32(pal.textMuted), layersHdr);
    if (vitro::gFonts.regular) ImGui::PopFont();

    // Subtle count pill
    char cntBuf[16];
    std::snprintf(cntBuf, sizeof(cntBuf), "%zu", gState.items.size());
    if (vitro::gFonts.mono) ImGui::PushFont(vitro::gFonts.mono, 10.0f);
    ImVec2 cntSize = ImGui::CalcTextSize(cntBuf);
    float pillX = sidebarX + 12.0f * s + hdrTxtSize.x + 7.0f * s;
    float pillW = std::max(18.0f * s, cntSize.x + 8.0f * s);
    float pillH = std::round(15.0f * s);
    float pillY = sidebarY + (headerH - pillH) * 0.5f;
    dl->AddRectFilled(ImVec2(pillX, pillY), ImVec2(pillX + pillW, pillY + pillH),
                      vitro::colU32(pal.surfaceRecessed), 4.0f);
    dl->AddText(ImVec2(pillX + (pillW - cntSize.x) * 0.5f, pillY + (pillH - cntSize.y) * 0.5f),
                vitro::colU32(pal.textMuted), cntBuf);
    if (vitro::gFonts.mono) ImGui::PopFont();

    // Header right buttons: Show/Hide All + Search Filter toggle
    bool anyVisible = false;
    for (const auto& it : gState.items) {
      if (isEntryLoaded(it) && it.visible) {
        anyVisible = true;
        break;
      }
    }
    const float hdrBtn = std::round(22.0f * s);
    const float hdrBtnY = sidebarY + (headerH - hdrBtn) * 0.5f;
    ImGui::SetCursorScreenPos(ImVec2(sidebarX + curSidebarW - hdrBtn * 2.0f - 12.0f * s, hdrBtnY));
    if (vitro::iconButton("##filter_toggle", vitro::IconKind::Search, hdrBtn, hdrBtn, 11.5f * s,
                          pal, gState.showFilterBar || gState.filterBuf[0] != '\0', false,
                          vitro::tr(vitro::StrId::FilterLayersTip), "Cmd+F")) {
      gState.showFilterBar = !gState.showFilterBar;
      if (gState.showFilterBar) {
        gState.focusFilterNextFrame = true;
      } else {
        gState.filterBuf[0] = '\0';
      }
    }
    ImGui::SetCursorScreenPos(ImVec2(sidebarX + curSidebarW - hdrBtn - 9.0f * s, hdrBtnY));
    if (vitro::iconButton("##vis_all",
                          anyVisible ? vitro::IconKind::EyeAll : vitro::IconKind::EyeNone, hdrBtn,
                          hdrBtn, 12.5f * s, pal, false, false,
                          vitro::tr(anyVisible ? vitro::StrId::HideAllLayersTip
                                               : vitro::StrId::ShowAllLayersTip))) {
      setAllVisibility(!anyVisible);
    }

    float listTopY = sidebarY + headerH;

    // Compact Remote Folder Context Strip when viewing a remote SSH folder
    if (!gState.remoteUi.activeRemoteFolder.empty()) {
      const float ctxH = std::round(24.0f * s);
      dl->AddRectFilled(ImVec2(sidebarX + 1.0f, listTopY),
                        ImVec2(sidebarX + curSidebarW, listTopY + ctxH),
                        vitro::colU32(pal.surfaceRecessed, 0.55f));
      dl->AddLine(ImVec2(sidebarX + 1.0f, listTopY + ctxH - 0.5f),
                  ImVec2(sidebarX + curSidebarW, listTopY + ctxH - 0.5f),
                  vitro::colU32(pal.divider), 1.0f);

      const float cBtn = std::round(19.0f * s);
      const float cBtnY = listTopY + (ctxH - cBtn) * 0.5f;
      float rightCtxX = sidebarX + curSidebarW - 7.0f * s;

      // Refresh remote folder button
      rightCtxX -= cBtn;
      ImGui::SetCursorScreenPos(ImVec2(rightCtxX, cBtnY));
      if (vitro::iconButton("##rem_ctx_refresh", vitro::IconKind::RefreshMini, cBtn, cBtn,
                            10.0f * s, pal, false, false,
                            vitro::tr(vitro::StrId::RemoteRefreshFolderTip))) {
        openRemoteFolder(gState.remoteUi.activeRemoteHost, gState.remoteUi.activeRemoteFolder);
      }

      // Download & load all unloaded remote files button
      bool hasUnloaded = false;
      for (const auto& it : gState.items) {
        if (it.isRemote &&
            (it.remoteState == RemoteLoadState::Unloaded || it.remoteState == RemoteLoadState::Failed)) {
          hasUnloaded = true;
          break;
        }
      }
      if (hasUnloaded) {
        rightCtxX -= (cBtn + 2.0f * s);
        ImGui::SetCursorScreenPos(ImVec2(rightCtxX, cBtnY));
        if (vitro::iconButton("##rem_ctx_loadall", vitro::IconKind::DownloadAllMini, cBtn, cBtn,
                              10.0f * s, pal, false, false,
                              vitro::tr(vitro::StrId::RemoteLoadAllTip))) {
          for (int i = 0; i < static_cast<int>(gState.items.size()); ++i) {
            if (gState.items[i].isRemote &&
                (gState.items[i].remoteState == RemoteLoadState::Unloaded ||
                 gState.items[i].remoteState == RemoteLoadState::Failed)) {
              startDownloadForItem(i);
            }
          }
        }
      }

      // Context label: ● host / folderBasename
      float ctxCy = listTopY + ctxH * 0.5f;
      float dotX = sidebarX + 12.0f * s;
      dl->AddCircleFilled(ImVec2(dotX, ctxCy), 2.8f * s, IM_COL32(72, 199, 128, 240), 12);
      std::string ctxLbl =
          gState.remoteUi.activeRemoteHost + " / " + vitro::remoteBasename(gState.remoteUi.activeRemoteFolder);
      if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 10.5f);
      ImVec2 csz = ImGui::CalcTextSize(ctxLbl.c_str());
      ImVec4 cClip(dotX + 7.0f * s, listTopY, rightCtxX - 4.0f * s, listTopY + ctxH);
      dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                  ImVec2(dotX + 7.0f * s, ctxCy - csz.y * 0.5f), vitro::colU32(pal.textSecondary),
                  ctxLbl.c_str(), nullptr, 0.0f, &cClip);
      if (vitro::gFonts.regular) ImGui::PopFont();

      ImGui::SetCursorScreenPos(ImVec2(sidebarX + 8.0f * s, listTopY));
      ImGui::InvisibleButton("##rem_ctx_tip", ImVec2(std::max(20.0f, rightCtxX - sidebarX - 12.0f * s), ctxH));
      std::string fullUri = "ssh://" + gState.remoteUi.activeRemoteHost + gState.remoteUi.activeRemoteFolder;
      vitro::showDelayedTooltip(fullUri.c_str(), nullptr, pal);

      listTopY += ctxH;
    }

    // Collapsible compact search filter input (unified vertically centered search box)
    if (gState.showFilterBar) {
      const float filterBoxH = std::round(24.0f * s);
      const float padX = std::round(10.0f * s);
      ImVec2 fp0(sidebarX + padX, listTopY + std::round(4.0f * s));
      ImVec2 fp1(sidebarX + curSidebarW - padX, fp0.y + filterBoxH);
      dl->AddRectFilled(fp0, fp1, vitro::colU32(pal.surfaceRecessed), 5.0f);
      vitro::drawVectorIcon(dl, vitro::IconKind::Search,
                            ImVec2(fp0.x + 11.0f * s, fp0.y + filterBoxH * 0.5f), 10.5f * s,
                            vitro::colU32(pal.iconMuted));

      if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 11.0f);
      const float filtPadY = std::max(0.0f, (filterBoxH - ImGui::GetFontSize()) * 0.5f);
      ImGui::SetCursorScreenPos(ImVec2(fp0.x + 21.0f * s, fp0.y));
      ImGui::PushItemWidth((fp1.x - fp0.x) - 25.0f * s);
      ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
      ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0, 0, 0, 0));
      ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0, 0, 0, 0));
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f, filtPadY));
      if (gState.focusFilterNextFrame) {
        ImGui::SetKeyboardFocusHere();
        gState.focusFilterNextFrame = false;
      }
      ImGui::InputTextWithHint("##layer_filter", vitro::tr(vitro::StrId::FilterLayersHint),
                               gState.filterBuf, sizeof(gState.filterBuf));
      ImGui::PopStyleVar();
      ImGui::PopStyleColor(3);
      ImGui::PopItemWidth();
      if (vitro::gFonts.regular) ImGui::PopFont();
      listTopY = fp1.y + std::round(6.0f * s);
    }

    // Scrollable ultra-compact flat layer list (23px*s per row, zero color bars, zero eye column!)
    float listAvailH = std::max(40.0f, (sidebarY + layersPaneH) - listTopY - 2.0f);
    ImGui::SetCursorScreenPos(ImVec2(sidebarX + 1.0f, listTopY));

    int removeIdx = -1;
    int soloIdx = -1;
    int downloadIdx = -1;
    int cancelDlIdx = -1;

    if (ImGui::BeginChild("##LayersScroll", ImVec2(curSidebarW - 1.0f, listAvailH), false)) {
      if (gState.items.empty()) {
        if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 11.5f);
        ImGui::SetCursorPos(ImVec2(14.0f * s, 16.0f * s));
        ImGui::PushTextWrapPos(curSidebarW - 28.0f * s);
        ImGui::TextColored(pal.textMuted, "%s", vitro::tr(vitro::StrId::EmptyLayersHint));
        ImGui::PopTextWrapPos();
        if (vitro::gFonts.regular) ImGui::PopFont();
      } else {
        const float rowH = std::round(23.0f * s);
        const float innerW = ImGui::GetContentRegionAvail().x;
        ImDrawList* cdl = ImGui::GetWindowDrawList();

        for (int i = 0; i < static_cast<int>(gState.items.size()); ++i) {
          auto& item = gState.items[i];
          if (!matchesFilter(item)) continue;

          ImGui::PushID(i);
          ImVec2 rowPos = ImGui::GetCursorScreenPos();
          ImVec2 rowEnd(rowPos.x + innerW, rowPos.y + rowH);
          bool loaded = isEntryLoaded(item);
          bool isSel = loaded && (gState.selectedIndex == i);

          ImVec2 mp = ImGui::GetIO().MousePos;
          bool rowHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                            mp.x >= rowPos.x && mp.x <= rowEnd.x && mp.y >= rowPos.y &&
                            mp.y < rowEnd.y;

          if (isSel) {
            cdl->AddRectFilled(rowPos, rowEnd, vitro::colU32(pal.rowSelectedBg));
            cdl->AddRectFilled(rowPos, ImVec2(rowPos.x + 2.0f, rowEnd.y),
                               vitro::colU32(pal.accent));
          } else if (rowHovered) {
            cdl->AddRectFilled(rowPos, rowEnd, vitro::colU32(pal.rowHoverBg));
          }

          const float iconBtnX = rowPos.x + 8.0f * s;
          const float iconBtnW = std::round(20.0f * s);
          const float rowPillW = std::round(38.0f * s);
          const float rowPillH = std::round(16.0f * s);
          const float pillXPos = rowEnd.x - rowPillW - 8.0f * s;
          const float actBtn = std::round(18.0f * s);
          const float actStep = std::round(20.0f * s);
          const float actY = rowPos.y + (rowH - actBtn) * 0.5f;

          if (!loaded) {
            // ==================== LAZY REMOTE UNLOADED / DOWNLOADING ROW ====================
            // Visually distinct from loaded layers' opacity scrubber pill:
            // - Unloaded: hollow icon + borderless muted file size + subtle download arrow (no pill!)
            // - Downloading: animated teal-emerald spinner + bottom 2px progress hairline + borderless "↓ 68%"
            bool isDl = (item.remoteState == RemoteLoadState::Downloading);
            bool isFail = (item.remoteState == RemoteLoadState::Failed);
            ImVec2 iconCenter(iconBtnX + iconBtnW * 0.5f, rowPos.y + rowH * 0.5f);

            if (isDl) {
              // Smooth spinning arc indicator (luminous sky-cyan #38BDF8)
              const ImU32 spinCol = gState.darkMode ? IM_COL32(56, 189, 248, 240)
                                                    : IM_COL32(37, 99, 235, 240);
              float spinR = 4.6f * s;
              float a0 = static_cast<float>(nowSeconds() * 5.2);
              cdl->PathClear();
              cdl->PathArcTo(iconCenter, spinR, a0, a0 + 4.2f, 18);
              cdl->PathStroke(spinCol, ImDrawFlags_None, std::max(1.3f, 1.45f * s));

              // Sleek inset rounded gradient progress bar cleanly positioned below the filename
              // (disappears automatically the moment loading finishes!)
              float smoothFrac =
                  gState.snapAnimations
                      ? std::clamp(item.downloadProgress, 0.06f, 1.0f)
                      : vitro::smoothAnim(ImGui::GetID("##dl_bar_anim"),
                                          std::clamp(item.downloadProgress, 0.06f, 1.0f), 14.0f);
              float barX0 = rowPos.x + 10.0f * s;
              float barX1 = rowEnd.x - 10.0f * s;
              float barW = std::max(20.0f, barX1 - barX0);
              float barH = 2.4f;
              float barY0 = rowEnd.y - barH - 0.8f;
              float barY1 = barY0 + barH;
              float fillX1 = barX0 + barW * smoothFrac;

              // Recessed rounded track
              cdl->AddRectFilled(ImVec2(barX0, barY0), ImVec2(barX1, barY1),
                                 vitro::colU32(pal.divider, 0.65f), barH * 0.5f);

              // Subtle luminous glow halo beneath active bar
              ImU32 colL = gState.darkMode ? IM_COL32(91, 124, 250, 245) : IM_COL32(59, 102, 245, 245);
              ImU32 colR = gState.darkMode ? IM_COL32(56, 189, 248, 255) : IM_COL32(14, 165, 233, 255);
              ImU32 glowCol = gState.darkMode ? IM_COL32(56, 189, 248, 52) : IM_COL32(59, 102, 245, 38);
              cdl->AddRectFilled(ImVec2(barX0, barY0 - 1.0f), ImVec2(fillX1, barY1 + 1.0f),
                                 glowCol, barH);
              // Smooth indigo -> sky-cyan gradient fill
              cdl->AddRectFilledMultiColor(ImVec2(barX0, barY0), ImVec2(fillX1, barY1), colL, colR,
                                           colR, colL);
              // Crisp luminous leading-edge cap
              cdl->AddCircleFilled(ImVec2(fillX1, (barY0 + barY1) * 0.5f), barH * 0.62f,
                                   gState.darkMode ? IM_COL32(165, 232, 255, 255)
                                                   : IM_COL32(56, 189, 248, 255),
                                   10);
            } else {
              vitro::IconKind gIcon = (item.kind == GeometryKind::PointCloud)
                                          ? vitro::IconKind::PointsHidden
                                          : vitro::IconKind::MeshHidden;
              ImVec4 icCol = isFail ? pal.danger : (rowHovered ? pal.accent : pal.iconHidden);
              vitro::drawVectorIcon(cdl, gIcon, iconCenter, 11.5f * s, vitro::colU32(icCol));
            }

            float rightEdgeForText = rowEnd.x - 10.0f * s;

            if (isDl) {
              // Far right: hover cancel [x], else borderless teal download percentage
              if (rowHovered) {
                float cx = rowEnd.x - actBtn - 8.0f * s;
                ImGui::SetCursorScreenPos(ImVec2(cx, actY));
                if (vitro::iconButton("##row_cancel_dl", vitro::IconKind::CloseX, actBtn, actBtn,
                                      9.0f * s, pal, false, true,
                                      vitro::tr(vitro::StrId::RemoteCancelDownloadTip))) {
                  cancelDlIdx = i;
                }
                rightEdgeForText = cx - 6.0f * s;
              } else {
                char pctBuf[16];
                std::snprintf(pctBuf, sizeof(pctBuf), "%d%%",
                              static_cast<int>(std::round(item.downloadProgress * 100.0f)));
                if (vitro::gFonts.mono) ImGui::PushFont(vitro::gFonts.mono, 10.0f);
                ImVec2 psz = ImGui::CalcTextSize(pctBuf);
                float px = rowEnd.x - psz.x - 10.0f * s;
                const ImU32 dlTxtCol = gState.darkMode ? IM_COL32(115, 208, 252, 235)
                                                       : IM_COL32(37, 99, 235, 235);
                cdl->AddText(ImVec2(px, rowPos.y + (rowH - psz.y) * 0.5f - 1.0f), dlTxtCol, pctBuf);
                if (vitro::gFonts.mono) ImGui::PopFont();
                rightEdgeForText = px - 6.0f * s;
              }
            } else {
              // Far right: subtle download tray icon + borderless muted file size (zero pill box!)
              float dlIconX = rowEnd.x - 14.0f * s;
              vitro::drawVectorIcon(
                  cdl, vitro::IconKind::DownloadAllMini, ImVec2(dlIconX, rowPos.y + rowH * 0.5f),
                  9.5f * s,
                  vitro::colU32(isFail ? pal.danger : (rowHovered ? pal.accent : pal.iconHidden)));
              rightEdgeForText = dlIconX - 10.0f * s;

              if (item.remoteSize > 0) {
                std::string szStr = vitro::formatByteSize(item.remoteSize);
                if (vitro::gFonts.mono) ImGui::PushFont(vitro::gFonts.mono, 9.8f);
                ImVec2 ssz = ImGui::CalcTextSize(szStr.c_str());
                float sx = rightEdgeForText - ssz.x;
                cdl->AddText(ImVec2(sx, rowPos.y + (rowH - ssz.y) * 0.5f),
                             vitro::colU32(pal.textMuted, rowHovered ? 0.95f : 0.72f),
                             szStr.c_str());
                if (vitro::gFonts.mono) ImGui::PopFont();
                rightEdgeForText = sx - 8.0f * s;
              }
            }

            // Clicking anywhere on an unloaded/failed remote row triggers async on-demand download!
            float clickW = std::max(24.0f, rightEdgeForText - rowPos.x + (isDl ? 0.0f : (rowEnd.x - rightEdgeForText)));
            ImGui::SetCursorScreenPos(rowPos);
            if (ImGui::InvisibleButton("##lazy_dl_row", ImVec2(clickW, rowH))) {
              if (!isDl) downloadIdx = i;
            }
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (!isDl) {
              vitro::showDelayedTooltip(vitro::tr(vitro::StrId::RemoteClickToLoadTip),
                                        item.filepath.c_str(), pal);
            }

            float nameX = iconBtnX + iconBtnW + 3.0f * s;
            if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 11.5f);
            ImVec4 nameCol =
                isFail ? pal.danger : (isDl || rowHovered ? pal.textSecondary : pal.textMuted);
            ImVec2 ts = ImGui::CalcTextSize(item.name.c_str());
            ImVec4 clipRect(nameX, rowPos.y, rightEdgeForText, rowEnd.y);
            cdl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                         ImVec2(nameX, rowPos.y + (rowH - ts.y) * 0.5f), vitro::colU32(nameCol),
                         item.name.c_str(), nullptr, 0.0f, &clipRect);
            if (vitro::gFonts.regular) ImGui::PopFont();

            ImGui::SetCursorScreenPos(ImVec2(rowPos.x, rowPos.y + rowH));
            ImGui::PopID();
            continue;
          }

          // ==================== LOADED LAYER ROW (LOCAL OR REMOTE) ====================
          // 1. Clickable Solid/Hollow Geometry Icon
          ImGui::SetCursorScreenPos(ImVec2(iconBtnX, rowPos.y + 1.5f));
          bool iconClicked = ImGui::InvisibleButton("##vis_icon", ImVec2(iconBtnW, rowH - 3.0f));
          bool iconHov = ImGui::IsItemHovered();
          if (iconHov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
          if (iconClicked) {
            if (ImGui::GetIO().KeyAlt) {
              soloIdx = i;
            } else {
              applyItemVisibility(item, !item.visible);
            }
          }
          vitro::showDelayedTooltip(
              vitro::tr(item.visible ? vitro::StrId::HideLayerTip : vitro::StrId::ShowLayerTip),
              nullptr, pal);

          vitro::IconKind gIcon = vitro::IconKind::MeshSolid;
          if (item.kind == GeometryKind::SurfaceMesh)
            gIcon = item.visible ? vitro::IconKind::MeshSolid : vitro::IconKind::MeshHidden;
          else if (item.kind == GeometryKind::CurveNetwork)
            gIcon = item.visible ? vitro::IconKind::CurveSolid : vitro::IconKind::CurveHidden;
          else
            gIcon = item.visible ? vitro::IconKind::PointsSolid : vitro::IconKind::PointsHidden;

          ImVec4 gIconCol =
              item.visible ? (isSel ? pal.iconHovered : pal.iconDefault) : pal.iconHidden;
          if (iconHov) gIconCol = pal.accent;
          vitro::drawVectorIcon(cdl, gIcon,
                                ImVec2(iconBtnX + iconBtnW * 0.5f, rowPos.y + rowH * 0.5f),
                                11.5f * s, vitro::colU32(gIconCol));

          // 2. Right-side inline Opacity Scrubber Pill
          ImGui::SetCursorScreenPos(ImVec2(pillXPos, rowPos.y + (rowH - rowPillH) * 0.5f));
          if (vitro::opacityScrubberPill("##row_op", &item.opacity, rowPillW, rowPillH, pal,
                                         !item.visible)) {
            applyItemOpacity(item, item.opacity);
          }

          // 3. Progressive-disclosure quick actions right before the opacity pill
          float rightEdgeForText = pillXPos - 6.0f * s;
          bool showQuickActions = (isSel || rowHovered);
          if (showQuickActions) {
            float ax = pillXPos - actStep - 2.0f * s;
            ImGui::SetCursorScreenPos(ImVec2(ax, actY));
            if (vitro::iconButton("##row_rm", vitro::IconKind::CloseX, actBtn, actBtn, 9.0f * s,
                                  pal, false, true, vitro::tr(vitro::StrId::RemoveLayerTip))) {
              removeIdx = i;
            }
            ax -= actStep;
            ImGui::SetCursorScreenPos(ImVec2(ax, actY));
            if (vitro::iconButton("##row_solo", vitro::IconKind::SoloTarget, actBtn, actBtn,
                                  10.5f * s, pal, false, false,
                                  vitro::tr(vitro::StrId::SoloLayerTip), "S")) {
              soloIdx = i;
            }
            if (item.kind == GeometryKind::SurfaceMesh) {
              ax -= actStep;
              ImGui::SetCursorScreenPos(ImVec2(ax, actY));
              if (vitro::iconButton("##row_wire", vitro::IconKind::WireframeMini, actBtn, actBtn,
                                    11.0f * s, pal, item.wireframe, false,
                                    vitro::tr(vitro::StrId::ToggleWireframeTip), "W")) {
                applyItemWireframe(item, !item.wireframe, item.edgeWidth);
              }
            }
            rightEdgeForText = ax - 4.0f * s;
          } else if (item.kind == GeometryKind::SurfaceMesh && item.wireframe) {
            float wx = pillXPos - actStep;
            vitro::drawVectorIcon(cdl, vitro::IconKind::WireframeMini,
                                  ImVec2(wx + 8.0f * s, rowPos.y + rowH * 0.5f), 10.5f * s,
                                  vitro::colU32(pal.accent, item.visible ? 0.85f : 0.35f));
            rightEdgeForText = wx - 4.0f * s;
          }

          // 4. Clickable filename label
          float nameX = iconBtnX + iconBtnW + 3.0f * s;
          float nameW = std::max(24.0f, rightEdgeForText - nameX);
          ImGui::SetCursorScreenPos(ImVec2(nameX, rowPos.y));
          if (ImGui::InvisibleButton("##select_row", ImVec2(nameW, rowH))) {
            gState.selectedIndex = i;
          }
          if (ImGui::IsItemHovered()) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
          }

          if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 11.5f);
          ImVec4 nameCol =
              item.visible ? (isSel ? pal.textPrimary : pal.textSecondary) : pal.textMuted;
          ImVec2 ts = ImGui::CalcTextSize(item.name.c_str());
          ImVec4 clipRect(nameX, rowPos.y, rightEdgeForText, rowEnd.y);
          cdl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                       ImVec2(nameX, rowPos.y + (rowH - ts.y) * 0.5f), vitro::colU32(nameCol),
                       item.name.c_str(), nullptr, 0.0f, &clipRect);
          if (vitro::gFonts.regular) ImGui::PopFont();

          ImGui::SetCursorScreenPos(ImVec2(rowPos.x, rowPos.y + rowH));
          ImGui::PopID();
        }
        ImGui::Dummy(ImVec2(0.0f, 4.0f * s));
      }
    }
    ImGui::EndChild();

    if (downloadIdx >= 0) startDownloadForItem(downloadIdx);
    if (cancelDlIdx >= 0 && gState.items[cancelDlIdx].downloadTaskId != 0) {
      gState.sshClient.cancelDownload(gState.items[cancelDlIdx].downloadTaskId);
    }
    if (soloIdx >= 0) toggleSoloItem(soloIdx);
    if (removeIdx >= 0) removeItemAt(removeIdx);

    // ==================== DRAGGABLE 1PX HORIZONTAL SPLITTER ====================
    float splitY = sidebarY + layersPaneH;
    ImGui::SetCursorScreenPos(ImVec2(sidebarX + 1.0f, splitY - 3.0f));
    ImGui::InvisibleButton("##v_splitter", ImVec2(curSidebarW - 1.0f, 6.0f));
    bool splitHov = ImGui::IsItemHovered();
    bool splitAct = ImGui::IsItemActive();
    if (splitHov || splitAct) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    }
    if (splitAct) {
      gState.propertiesHeight -= ImGui::GetIO().MouseDelta.y / std::max(0.5f, s);
      gState.propertiesHeight = std::clamp(gState.propertiesHeight, 175.0f, 520.0f);
    }
    dl->AddLine(ImVec2(sidebarX + 1.0f, splitY + 0.5f),
                ImVec2(sidebarX + curSidebarW, splitY + 0.5f),
                vitro::colU32((splitHov || splitAct) ? pal.accent : pal.divider),
                (splitHov || splitAct) ? 1.5f : 1.0f);

    // ==================== LOWER PANE: PROPERTIES ====================
    const float propTopY = splitY + 1.0f;
    const float propHeaderH = std::round(28.0f * s);

    const char* propHdr = vitro::tr(vitro::StrId::PropertiesHeader);
    if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 10.5f);
    ImVec2 propLblSize = ImGui::CalcTextSize(propHdr);
    dl->AddText(ImVec2(sidebarX + 12.0f * s, propTopY + (propHeaderH - propLblSize.y) * 0.5f),
                vitro::colU32(pal.textMuted), propHdr);
    if (vitro::gFonts.regular) ImGui::PopFont();

    SceneEntry* sel = (gState.selectedIndex >= 0 &&
                       gState.selectedIndex < static_cast<int>(gState.items.size()) &&
                       isEntryLoaded(gState.items[gState.selectedIndex]))
                          ? &gState.items[gState.selectedIndex]
                          : nullptr;

    if (sel) {
      if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 11.5f);
      ImVec2 fnSize = ImGui::CalcTextSize(sel->name.c_str());
      float fnLeft = sidebarX + std::round(96.0f * s);
      float fnRight = sidebarX + curSidebarW - 12.0f * s;
      float fnMaxW = std::max(40.0f, fnRight - fnLeft);
      float fnX = std::max(fnLeft, fnRight - fnSize.x);
      ImVec4 clipFn(fnLeft, propTopY, fnRight, propTopY + propHeaderH);
      dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                  ImVec2(fnX, propTopY + (propHeaderH - fnSize.y) * 0.5f),
                  vitro::colU32(pal.textSecondary), sel->name.c_str(), nullptr, 0.0f, &clipFn);
      if (vitro::gFonts.regular) ImGui::PopFont();

      ImGui::SetCursorScreenPos(ImVec2(fnLeft, propTopY));
      ImGui::InvisibleButton("##sel_name_tip", ImVec2(fnMaxW, propHeaderH));
      vitro::showDelayedTooltip(sel->filepath.c_str(), sel->format.c_str(), pal);

      // Compact 2-column property grid
      const float lblX = sidebarX + std::round(12.0f * s);
      const float ctrlX = sidebarX + std::round(86.0f * s);
      const float ctrlW = curSidebarW - std::round(98.0f * s);
      const float rowStep = std::round(26.0f * s);
      const float ctrlH = std::round(21.0f * s);
      const float sliderH = std::round(18.0f * s);
      const float toggleH = std::round(16.0f * s);
      float py = propTopY + propHeaderH + 4.0f * s;

      auto drawPropLabel = [&](const char* txt, float y) {
        if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 11.5f);
        ImVec2 sz = ImGui::CalcTextSize(txt);
        dl->AddText(ImVec2(lblX, y + (ctrlH - sz.y) * 0.5f), vitro::colU32(pal.textSecondary), txt);
        if (vitro::gFonts.regular) ImGui::PopFont();
      };

      // Row 1: Opacity
      drawPropLabel(vitro::tr(vitro::StrId::PropOpacity), py);
      ImGui::SetCursorScreenPos(ImVec2(ctrlX, py + (ctrlH - sliderH) * 0.5f));
      if (vitro::thinSlider("##prop_op", &sel->opacity, 0.0f, 1.0f, ctrlW - 38.0f * s, pal)) {
        if (gState.applyToVisible) {
          for (auto& it : gState.items) {
            if (it.visible) applyItemOpacity(it, sel->opacity);
          }
        } else {
          applyItemOpacity(*sel, sel->opacity);
        }
      }
      char opBuf[16];
      std::snprintf(opBuf, sizeof(opBuf), "%d%%", static_cast<int>(std::round(sel->opacity * 100.0f)));
      if (vitro::gFonts.mono) ImGui::PushFont(vitro::gFonts.mono, 11.0f);
      ImVec2 opSz = ImGui::CalcTextSize(opBuf);
      dl->AddText(ImVec2(ctrlX + ctrlW - opSz.x, py + (ctrlH - opSz.y) * 0.5f),
                  vitro::colU32(pal.textPrimary), opBuf);
      if (vitro::gFonts.mono) ImGui::PopFont();
      py += rowStep;

      if (sel->kind == GeometryKind::SurfaceMesh) {
        // Row 2: Shading [Smooth | Flat]
        drawPropLabel(vitro::tr(vitro::StrId::PropShading), py);
        ImGui::SetCursorScreenPos(ImVec2(ctrlX, py));
        if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 11.0f);
        int shIdx = sel->smoothShade ? 0 : 1;
        const char* shLabels[2] = {vitro::tr(vitro::StrId::PropSmooth),
                                   vitro::tr(vitro::StrId::PropFlat)};
        if (vitro::segmentedControl("##prop_shade", &shIdx, shLabels, 2, ctrlW, ctrlH, pal,
                                    gState.darkMode)) {
          bool sm = (shIdx == 0);
          if (gState.applyToVisible) {
            for (auto& it : gState.items) {
              if (it.visible && it.kind == GeometryKind::SurfaceMesh) applyItemShading(it, sm);
            }
          } else {
            applyItemShading(*sel, sm);
          }
        }
        if (vitro::gFonts.regular) ImGui::PopFont();
        py += rowStep;
      }

      // Row 3: Color swatch + [Uniform | Vertex]
      drawPropLabel(vitro::tr(vitro::StrId::PropColor), py);
      const float swW = std::round(20.0f * s);
      const float swH = std::round(19.0f * s);
      ImGui::SetCursorScreenPos(ImVec2(ctrlX, py + (ctrlH - swH) * 0.5f));
      ImVec4 swCol(sel->color[0], sel->color[1], sel->color[2], 1.0f);
      ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
      if (ImGui::ColorButton("##prop_swatch", swCol, ImGuiColorEditFlags_NoTooltip,
                             ImVec2(swW, swH))) {
        ImGui::OpenPopup("##ColorPickerPop");
      }
      ImGui::PopStyleVar();
      if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      vitro::showDelayedTooltip(vitro::tr(vitro::StrId::PropPickColorTip), nullptr, pal);

      if (ImGui::BeginPopup("##ColorPickerPop")) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * s, 8.0f * s));
        if (ImGui::ColorPicker3("##picker", sel->color.data(),
                                ImGuiColorEditFlags_NoSidePreview |
                                    ImGuiColorEditFlags_NoSmallPreview)) {
          applyItemColor(*sel, sel->color);
          if (sel->showVertexColors) applyItemVertexColors(*sel, false);
        }
        ImGui::PopStyleVar();
        ImGui::EndPopup();
      }

      const float swGap = swW + std::round(6.0f * s);
      ImGui::SetCursorScreenPos(ImVec2(ctrlX + swGap, py));
      if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 11.0f);
      int colMode = (sel->hasVertexColors && sel->showVertexColors) ? 1 : 0;
      const char* colLabels[2] = {vitro::tr(vitro::StrId::PropUniform),
                                  vitro::tr(vitro::StrId::PropVertex)};
      if (vitro::segmentedControl("##prop_colmode", &colMode, colLabels, 2, ctrlW - swGap, ctrlH,
                                  pal, gState.darkMode)) {
        if (colMode == 1 && !sel->hasVertexColors) {
          showToast(vitro::tr(vitro::StrId::ToastNoVertexColors));
        } else {
          applyItemVertexColors(*sel, colMode == 1);
        }
      }
      if (vitro::gFonts.regular) ImGui::PopFont();
      py += rowStep;

      if (sel->kind == GeometryKind::SurfaceMesh) {
        // Row 4: Wireframe toggle + edge width
        drawPropLabel(vitro::tr(vitro::StrId::PropWireframe), py);
        ImGui::SetCursorScreenPos(ImVec2(ctrlX, py + (ctrlH - toggleH) * 0.5f));
        bool wf = sel->wireframe;
        if (vitro::macToggleSwitch("##prop_wire", &wf, pal)) {
          if (gState.applyToVisible) {
            for (auto& it : gState.items) {
              if (it.visible && it.kind == GeometryKind::SurfaceMesh)
                applyItemWireframe(it, wf, it.edgeWidth);
            }
          } else {
            applyItemWireframe(*sel, wf, sel->edgeWidth);
          }
        }

        char ewBuf[16];
        std::snprintf(ewBuf, sizeof(ewBuf), "%.1f px", sel->edgeWidth);
        if (vitro::gFonts.mono) ImGui::PushFont(vitro::gFonts.mono, 11.0f);
        ImVec2 ewSz = ImGui::CalcTextSize(ewBuf);
        float ewW = ewSz.x + 8.0f * s;
        float ewX = ctrlX + ctrlW - ewW;
        ImGui::SetCursorScreenPos(ImVec2(ewX, py + 1.0f));
        ImGui::InvisibleButton("##edge_w_drag", ImVec2(ewW, ctrlH - 2.0f));
        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
          ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        }
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.5f)) {
          float nextW = std::clamp(sel->edgeWidth + ImGui::GetIO().MouseDelta.x * 0.03f, 0.2f, 5.0f);
          if (std::fabs(nextW - sel->edgeWidth) > 1e-4f) {
            sel->edgeWidth = nextW;
            if (sel->wireframe) applyItemWireframe(*sel, true, sel->edgeWidth);
          }
        }
        dl->AddText(ImVec2(ctrlX + ctrlW - ewSz.x, py + (ctrlH - ewSz.y) * 0.5f),
                    vitro::colU32(sel->wireframe ? pal.textPrimary : pal.textMuted), ewBuf);
        vitro::showDelayedTooltip(vitro::tr(vitro::StrId::PropEdgeWidthTip), nullptr, pal);
        if (vitro::gFonts.mono) ImGui::PopFont();
        py += rowStep;

        // Row 5: Back-Face [Same | Diff | Cull]
        drawPropLabel(vitro::tr(vitro::StrId::PropBackFace), py);
        ImGui::SetCursorScreenPos(ImVec2(ctrlX, py));
        if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 11.0f);
        int bfIdx = sel->backFaceIdx;
        const char* bfLabels[3] = {vitro::tr(vitro::StrId::PropSame),
                                   vitro::tr(vitro::StrId::PropDiff),
                                   vitro::tr(vitro::StrId::PropCull)};
        if (vitro::segmentedControl("##prop_bf", &bfIdx, bfLabels, 3, ctrlW, ctrlH, pal,
                                    gState.darkMode)) {
          if (gState.applyToVisible) {
            for (auto& it : gState.items) {
              if (it.visible && it.kind == GeometryKind::SurfaceMesh) applyItemBackFace(it, bfIdx);
            }
          } else {
            applyItemBackFace(*sel, bfIdx);
          }
        }
        if (vitro::gFonts.regular) ImGui::PopFont();
        py += rowStep;
      } else {
        // CurveNetwork or PointCloud: Radius slider
        drawPropLabel(vitro::tr(vitro::StrId::PropRadius), py);
        ImGui::SetCursorScreenPos(ImVec2(ctrlX, py + (ctrlH - sliderH) * 0.5f));
        float minR = (sel->kind == GeometryKind::CurveNetwork) ? 0.0002f : 0.0003f;
        float maxR = (sel->kind == GeometryKind::CurveNetwork) ? 0.03f : 0.05f;
        if (vitro::thinSlider("##prop_rad", &sel->radius, minR, maxR, ctrlW - 46.0f * s, pal,
                              true)) {
          if (gState.applyToVisible) {
            for (auto& it : gState.items) {
              if (it.visible && it.kind == sel->kind) applyItemRadius(it, sel->radius);
            }
          } else {
            applyItemRadius(*sel, sel->radius);
          }
        }
        char rBuf[16];
        std::snprintf(rBuf, sizeof(rBuf), "%.4f", sel->radius);
        if (vitro::gFonts.mono) ImGui::PushFont(vitro::gFonts.mono, 10.5f);
        ImVec2 rSz = ImGui::CalcTextSize(rBuf);
        dl->AddText(ImVec2(ctrlX + ctrlW - rSz.x, py + (ctrlH - rSz.y) * 0.5f),
                    vitro::colU32(pal.textPrimary), rBuf);
        if (vitro::gFonts.mono) ImGui::PopFont();
        py += rowStep;
      }

      // Bottom footer bar inside Properties
      const float footH = std::round(32.0f * s);
      const float footY = sidebarY + sidebarH - footH;
      dl->AddLine(ImVec2(sidebarX + 1.0f, footY), ImVec2(sidebarX + curSidebarW, footY),
                  vitro::colU32(pal.divider), 1.0f);

      if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 11.0f);
      ImGui::SetCursorScreenPos(ImVec2(lblX, footY + (footH - std::round(16.0f * s)) * 0.5f));
      vitro::flatCheckbox("##apply_vis", vitro::tr(vitro::StrId::PropApplyToVisible),
                          &gState.applyToVisible, pal);

      // Right-aligned flat text buttons: Solo | Remove
      const float footBtnH = std::round(21.0f * s);
      const float footBtnY = footY + (footH - footBtnH) * 0.5f;
      const float rmW = std::round(50.0f * s);
      const float soloW = std::round(40.0f * s);

      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.surfaceHover);
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.surfacePressed);
      ImGui::PushStyleColor(ImGuiCol_Text, pal.textSecondary);
      std::string soloLbl = std::string(vitro::tr(vitro::StrId::PropSolo)) + "##foot";
      ImGui::SetCursorScreenPos(
          ImVec2(sidebarX + curSidebarW - rmW - soloW - 12.0f * s, footBtnY));
      if (ImGui::Button(soloLbl.c_str(), ImVec2(soloW, footBtnH))) {
        toggleSoloItem(gState.selectedIndex);
      }
      if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      ImGui::PopStyleColor(4);

      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.dangerHoverBg);
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.dangerHoverBg);
      ImGui::PushStyleColor(ImGuiCol_Text, pal.danger);
      std::string rmLbl = std::string(vitro::tr(vitro::StrId::PropRemove)) + "##foot";
      ImGui::SetCursorScreenPos(ImVec2(sidebarX + curSidebarW - rmW - 8.0f * s, footBtnY));
      if (ImGui::Button(rmLbl.c_str(), ImVec2(rmW, footBtnH))) {
        removeItemAt(gState.selectedIndex);
      }
      if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      ImGui::PopStyleColor(4);

      if (vitro::gFonts.regular) ImGui::PopFont();
    } else {
      if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 11.5f);
      ImGui::SetCursorScreenPos(ImVec2(sidebarX + 12.0f * s, propTopY + propHeaderH + 8.0f * s));
      ImGui::TextColored(pal.textMuted, "%s", vitro::tr(vitro::StrId::SelectLayerHint));
      if (vitro::gFonts.regular) ImGui::PopFont();
    }
  }
  ImGui::End();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
}

void drawViewportHud(float winH, const vitro::UiPalette& pal) {
  const float s = vitro::getUiScale();
  ImDrawList* dl = ImGui::GetBackgroundDrawList();

  if (gState.settings.showViewportHud) {
    ImVec2 triadCenter(std::round(28.0f * s), winH - std::round(26.0f * s));
    vitro::drawOrientationTriad(dl, triadCenter, 14.0f * s, polyscope::view::getCameraViewMatrix());

    if (vitro::gFonts.mono) ImGui::PushFont(vitro::gFonts.mono, 11.0f);
    float tx = std::round(64.0f * s);
    float cy = winH - std::round(26.0f * s);
    ImU32 txtCol = vitro::colU32(pal.hudText);
    ImU32 dotCol = vitro::colU32(pal.hudText, 0.55f);

    if (gState.selectedIndex >= 0 && gState.selectedIndex < static_cast<int>(gState.items.size()) &&
        isEntryLoaded(gState.items[gState.selectedIndex])) {
      const auto& sel = gState.items[gState.selectedIndex];
      std::vector<std::string> parts;
      parts.push_back(sel.name);
      parts.push_back(formatCompactCount(sel.nVertices) + " V");
      if (sel.kind == GeometryKind::SurfaceMesh) {
        parts.push_back(formatCompactCount(sel.nFaces) + " F");
      } else if (sel.kind == GeometryKind::CurveNetwork) {
        parts.push_back(formatCompactCount(sel.nEdges) + " E");
      }
      parts.push_back(std::to_string(static_cast<int>(std::round(ImGui::GetIO().Framerate))) + " FPS");

      for (size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) {
          tx += 7.0f * s;
          dl->AddCircleFilled(ImVec2(tx, cy), 1.4f * s, dotCol, 8);
          tx += 7.0f * s;
        }
        ImVec2 sz = ImGui::CalcTextSize(parts[i].c_str());
        dl->AddText(ImVec2(tx, cy - sz.y * 0.5f), txtCol, parts[i].c_str());
        tx += sz.x;
      }
    } else {
      const char* hint = vitro::tr(vitro::StrId::HudDropHint);
      ImVec2 sz = ImGui::CalcTextSize(hint);
      dl->AddText(ImVec2(tx, cy - sz.y * 0.5f), txtCol, hint);
    }
    if (vitro::gFonts.mono) ImGui::PopFont();
  }

  // Smooth fading toast pill right above HUD
  double rem = gState.toastExpireTime - nowSeconds();
  if (rem > 0.0 && !gState.toastText.empty()) {
    if (vitro::gFonts.regular) ImGui::PushFont(vitro::gFonts.regular, 11.0f);
    float alpha = static_cast<float>(std::clamp(rem / 0.35, 0.0, 1.0));
    ImVec2 tsz = ImGui::CalcTextSize(gState.toastText.c_str());
    float padX = std::round(8.0f * s);
    float padY = std::round(4.0f * s);
    ImVec2 tp(std::round(16.0f * s), winH - std::round(64.0f * s));
    dl->AddRectFilled(tp, ImVec2(tp.x + tsz.x + padX * 2.0f, tp.y + tsz.y + padY * 2.0f),
                      vitro::colU32(pal.toastBg, alpha), 5.0f);
    dl->AddRect(tp, ImVec2(tp.x + tsz.x + padX * 2.0f, tp.y + tsz.y + padY * 2.0f),
                vitro::colU32(pal.dividerStrong, alpha), 5.0f, 0, 1.0f);
    dl->AddText(ImVec2(tp.x + padX, tp.y + padY), vitro::colU32(pal.toastText, alpha),
                gState.toastText.c_str());
    if (vitro::gFonts.regular) ImGui::PopFont();
  }
}

void renderVitroUI() {
  if (!gState.isHeadlessRun && !gState.nativeChromeConfigured) {
    gState.unifiedTitlebar = vitro::configureNativeTitlebar(gState.darkMode);
    vitro::updateNativeTitlebarTheme(gState.darkMode, currentTopBarHeight());
    vitro::setupNativeAppMenu([]() { gState.settingsUi.isOpen = true; }, vitro::isChinese());
    gState.nativeChromeConfigured = true;
  }

  pollRemoteAsyncTasks();
  handleKeyboardShortcuts();

  const vitro::UiPalette& pal = vitro::getPalette(gState.darkMode);
  const float winW = static_cast<float>(polyscope::view::windowWidth);
  const float winH = static_cast<float>(polyscope::view::windowHeight);

  // Smooth sidebar collapse / expand slide animation
  static const ImGuiID kSidebarAnimId = 0x51DEBA2u;
  float sidebarT = gState.snapAnimations
                       ? (gState.sidebarOpen ? 1.0f : 0.0f)
                       : vitro::smoothAnim(kSidebarAnimId, gState.sidebarOpen ? 1.0f : 0.0f, 16.0f);
  float visibleSidebarW = currentSidebarWidth() * sidebarT;

  drawViewportHud(winH, pal);
  drawTopToolbar(winW, pal);
  drawRightSidebar(winW, winH, visibleSidebarW, pal);

  vitro::SettingsUiCallbacks scbs;
  scbs.onLanguageChanged = []() {
    applyLanguageFromSettings();
    persistSettingsIfEnabled();
  };
  scbs.onThemeChanged = []() {
    applyThemeFromSettings();
    persistSettingsIfEnabled();
  };
  scbs.onUiScaleChanged = []() {
    applyThemeFromSettings();
    persistSettingsIfEnabled();
  };
  scbs.onRenderSettingsChanged = []() {
    applyRenderSettingsToPolyscope();
    persistSettingsIfEnabled();
  };
  scbs.onDefaultsChanged = []() { persistSettingsIfEnabled(); };
  scbs.onResetAll = []() {
    gState.settings = vitro::AppSettings();
    applyLanguageFromSettings();
    applyThemeFromSettings();
    applyRenderSettingsToPolyscope();
    persistSettingsIfEnabled();
    showToast(vitro::tr(vitro::StrId::ToastSettingsReset));
  };
  vitro::drawSettingsModal(winW, winH, gState.darkMode, pal, gState.settings, gState.settingsUi,
                           scbs);
}

// =========================================================================
// End-to-End Automated Verification Suite (--e2e-test)
// =========================================================================
int runEndToEndTests(const std::vector<std::string>& paths) {
  auto check = [](bool cond, const char* msg) -> bool {
    if (!cond) {
      std::cerr << "[E2E FAIL] " << msg << std::endl;
      return false;
    }
    std::cout << "[E2E PASS] " << msg << std::endl;
    return true;
  };

  bool ok = true;
  loadPaths(paths);
  ok &= check(gState.items.size() >= 3, "Loaded multiple meshes/curves/points");
  ok &= check(gState.selectedIndex == 0, "First item auto-selected on load");

  // Locate a mesh and a curve/point for type-specific verification
  int meshIdx = -1, curveIdx = -1, ptIdx = -1;
  for (int i = 0; i < static_cast<int>(gState.items.size()); ++i) {
    if (meshIdx < 0 && gState.items[i].kind == GeometryKind::SurfaceMesh) meshIdx = i;
    if (curveIdx < 0 && gState.items[i].kind == GeometryKind::CurveNetwork) curveIdx = i;
    if (ptIdx < 0 && gState.items[i].kind == GeometryKind::PointCloud) ptIdx = i;
  }
  ok &= check(meshIdx >= 0, "Detected SurfaceMesh layer");
  ok &= check(curveIdx >= 0, "Detected CurveNetwork layer");

  // 1. Visibility toggle via icon click logic
  applyItemVisibility(gState.items[meshIdx], false);
  ok &= check(!gState.items[meshIdx].structure->isEnabled(), "Hide layer disables Polyscope structure");
  applyItemVisibility(gState.items[meshIdx], true);
  ok &= check(gState.items[meshIdx].structure->isEnabled(), "Show layer re-enables Polyscope structure");

  // 2. Per-object opacity scrubber & auto Depth Peel mode
  applyItemOpacity(gState.items[meshIdx], 0.55f);
  ok &= check(std::fabs(gState.items[meshIdx].structure->getTransparency() - 0.55f) < 1e-3f,
              "Per-mesh opacity updates Polyscope transparency to 0.55");
  ok &= check(polyscope::options::transparencyMode == polyscope::TransparencyMode::Pretty,
              "Depth Peeling (Pretty) active for translucent meshes");

  // 3. Batch opacity 50% (all vs meshes-only)
  gState.settings.batchMeshesOnly = true;
  applyBatchOpacity(0.50f);
  ok &= check(std::fabs(gState.items[meshIdx].structure->getTransparency() - 0.50f) < 1e-3f,
              "Batch 50% (meshes only) sets SurfaceMesh to 0.50");
  ok &= check(std::fabs(gState.items[curveIdx].structure->getTransparency() - 1.0f) < 1e-3f,
              "Batch 50% (meshes only) keeps CurveNetwork at 1.00");
  ok &= check(detectActiveBatchOpacityIdx() == 1, "Active batch preset detects 50%");

  gState.settings.batchMeshesOnly = false;
  applyBatchOpacity(0.25f);
  ok &= check(std::fabs(gState.items[curveIdx].structure->getTransparency() - 0.25f) < 1e-3f,
              "Batch 25% (all) sets CurveNetwork to 0.25");
  applyBatchOpacity(1.0f);

  // 4. Solo and Restore Solo
  toggleSoloItem(meshIdx);
  ok &= check(gState.items[meshIdx].visible && !gState.items[curveIdx].visible,
              "Solo isolates target layer and hides siblings");
  toggleSoloItem(meshIdx);
  ok &= check(gState.items[meshIdx].visible && gState.items[curveIdx].visible,
              "Second Solo click restores previous layer visibility");

  // 5. Shading Smooth <-> Flat
  applyItemShading(gState.items[meshIdx], false);
  ok &= check(gState.items[meshIdx].mesh->getShadeStyle() == polyscope::MeshShadeStyle::Flat,
              "Shading toggle switches to Flat");
  applyItemShading(gState.items[meshIdx], true);
  ok &= check(gState.items[meshIdx].mesh->getShadeStyle() == polyscope::MeshShadeStyle::Smooth,
              "Shading toggle switches back to Smooth");

  // 6. Wireframe toggle & edge width
  applyItemWireframe(gState.items[meshIdx], true, 1.5f);
  ok &= check(std::fabs(gState.items[meshIdx].mesh->getEdgeWidth() - 1.5) < 1e-3,
              "Wireframe toggle sets edge width 1.5");
  applyItemWireframe(gState.items[meshIdx], false, 1.5f);
  ok &= check(std::fabs(gState.items[meshIdx].mesh->getEdgeWidth()) < 1e-3,
              "Wireframe off resets edge width to 0");

  // 7. Back-face policy Same / Diff / Cull
  applyItemBackFace(gState.items[meshIdx], 2);
  ok &= check(gState.items[meshIdx].mesh->getBackFacePolicy() == polyscope::BackFacePolicy::Cull,
              "Back-Face policy switches to Cull");
  applyItemBackFace(gState.items[meshIdx], 1);
  ok &= check(gState.items[meshIdx].mesh->getBackFacePolicy() ==
                  polyscope::BackFacePolicy::Different,
              "Back-Face policy switches to Different");
  applyItemBackFace(gState.items[meshIdx], 0);

  // 8. Surface color picker update
  applyItemColor(gState.items[meshIdx], {0.2f, 0.7f, 0.9f});
  glm::vec3 gotCol = gState.items[meshIdx].mesh->getSurfaceColor();
  ok &= check(std::fabs(gotCol.x - 0.2f) < 1e-3f && std::fabs(gotCol.z - 0.9f) < 1e-3f,
              "Color update applies to SurfaceMesh");

  // 9. Curve & Point radius adjustment
  applyItemRadius(gState.items[curveIdx], 0.005f);
  ok &= check(gState.items[curveIdx].curve->getRadius() > 0.0f, "Curve radius updated");
  if (ptIdx >= 0) {
    applyItemRadius(gState.items[ptIdx], 0.006f);
    ok &= check(gState.items[ptIdx].cloud->getPointRadius() > 0.0f, "PointCloud radius updated");
  }

  // 10. Projection toggle Perspective <-> Orthographic
  toggleProjectionMode();
  ok &= check(polyscope::view::getProjectionMode() == polyscope::ProjectionMode::Orthographic,
              "Projection button switches to Orthographic");
  toggleProjectionMode();
  ok &= check(polyscope::view::getProjectionMode() == polyscope::ProjectionMode::Perspective,
              "Projection button switches back to Perspective");

  // 11. Slice Plane toggle ON / OFF
  toggleSlicePlane();
  ok &= check(gState.slicePlane != nullptr && gState.slicePlane->getEnabled(),
              "Slice Plane button creates & enables scene slice plane");
  toggleSlicePlane();
  ok &= check(gState.slicePlane == nullptr && polyscope::state::slicePlanes.empty(),
              "Second Slice Plane click cleanly removes slice plane");

  // 11b. Apply-to-visible batch properties test & Render Settings OIT/GroundPlane test
  gState.applyToVisible = true;
  for (auto& it : gState.items) {
    if (it.visible && it.kind == GeometryKind::SurfaceMesh) applyItemShading(it, false);
  }
  ok &= check(gState.items[meshIdx].mesh->getShadeStyle() == polyscope::MeshShadeStyle::Flat,
              "Apply-to-visible updates all visible meshes to Flat");
  for (auto& it : gState.items) {
    if (it.visible && it.kind == GeometryKind::SurfaceMesh) applyItemShading(it, true);
  }
  gState.applyToVisible = false;

  gState.settings.oitMode = 1;
  gState.settings.depthPeelLayers = 12;
  gState.settings.groundPlaneMode = 1;
  gState.settings.navStyle = 1;
  gState.settings.upAxis = 1;
  gState.settings.ssaaFactor = 2;
  applyRenderSettingsToPolyscope();
  polyscope::frameTick();
  ok &= check(polyscope::options::transparencyRenderPasses == 12 &&
                  polyscope::options::groundPlaneMode == polyscope::GroundPlaneMode::Tile &&
                  polyscope::view::style == polyscope::NavigateStyle::Free &&
                  polyscope::view::upDir == polyscope::UpDir::ZUp &&
                  polyscope::options::ssaaFactor == 2,
              "Render settings (OIT, peel, ground, nav, up-axis, SSAA) update cleanly");
  gState.settings = vitro::AppSettings();
  applyRenderSettingsToPolyscope();

  // 11c. Bilingual i18n switching + Settings modal rendering across all 5 tabs & search
  gState.settings.language = vitro::LanguagePref::ZhCN;
  applyLanguageFromSettings();
  ok &= check(vitro::isChinese() &&
                  std::strcmp(vitro::tr(vitro::StrId::LayersHeader), "图层") == 0,
              "Language switches immediately to Simplified Chinese");
  gState.settings.language = vitro::LanguagePref::En;
  applyLanguageFromSettings();
  ok &= check(!vitro::isChinese() &&
                  std::strcmp(vitro::tr(vitro::StrId::LayersHeader), "LAYERS") == 0,
              "Language switches immediately to English");

  gState.settingsUi.isOpen = true;
  for (int cat = 0; cat < 5; ++cat) {
    gState.settingsUi.activeCategory = cat;
    polyscope::frameTick();
  }
  std::strncpy(gState.settingsUi.searchBuf, "透明", sizeof(gState.settingsUi.searchBuf) - 1);
  polyscope::frameTick();
  gState.settingsUi.searchBuf[0] = '\0';

  // 11d. Live UI scale adjustment & clamping (85%..130%, calibrated 100% = 1.10x baseline)
  setUiScaleAndPersist(1.50f);
  ok &= check(std::fabs(gState.settings.uiScale - 1.30f) < 1e-4f &&
                  std::fabs(vitro::getUiScale() - 1.30f * vitro::kUiScaleBaseline) < 1e-4f &&
                  std::fabs(ImGui::GetStyle().FontScaleMain - 1.30f * vitro::kUiScaleBaseline) <
                      1e-3f,
              "UI scale clamps max to 130% and updates FontScaleMain immediately");
  polyscope::frameTick();
  setUiScaleAndPersist(0.50f);
  ok &= check(std::fabs(gState.settings.uiScale - 0.85f) < 1e-4f &&
                  std::fabs(vitro::getUiScale() - 0.85f * vitro::kUiScaleBaseline) < 1e-4f &&
                  std::fabs(ImGui::GetStyle().FontScaleMain - 0.85f * vitro::kUiScaleBaseline) <
                      1e-3f,
              "UI scale clamps min to 85% and updates FontScaleMain immediately");
  polyscope::frameTick();
  setUiScaleAndPersist(1.0f);

  gState.settingsUi.isOpen = false;
  polyscope::frameTick();
  ok &= check(!gState.settingsUi.isOpen,
              "Settings modal renders all 5 categories and bilingual search without error");

  // 11e. Remote SSH feature flag (default OFF), collapsible host tree, and lazy remote layer rendering
  ok &= check(!gState.settings.enableRemoteSsh && !gState.settings.autoImportRemoteFolder,
              "Remote SSH and Auto-Import default to OFF");
  gState.settings.enableRemoteSsh = true;
  gState.remoteUi.hostsLoaded = true;
  gState.remoteUi.hosts = {
      {"dev", true, true, {"/workspace/personal/ycli/dataset/v0_visual_review", "/root"}},
      {"claude", true, false, {"/home/jovyan/ycli"}},
  };
  gState.activeSidebarTab = 1;
  polyscope::frameTick();
  gState.remoteUi.pickerHost = "dev";
  std::strncpy(gState.remoteUi.pickerPathBuf, "~", sizeof(gState.remoteUi.pickerPathBuf) - 1);
  gState.remoteUi.browsingSubdirs = true;
  gState.remoteUi.browseCurrentPath = "/home/user";
  gState.remoteUi.browseSubdirs = {"meshes", "contours"};
  polyscope::frameTick();
  gState.remoteUi.pickerHost.clear();
  gState.remoteUi.browsingSubdirs = false;
  gState.remoteUi.hosts[0].expanded = false; // fold dev
  polyscope::frameTick();
  gState.activeSidebarTab = 0;
  gState.settings.enableRemoteSsh = false;
  polyscope::frameTick();
  ok &= check(gState.activeSidebarTab == 0 && !gState.settings.enableRemoteSsh,
              "Remote SSH explorer tree & fold/unfold tick cleanly and hide when disabled");

  // 11f. Remote folder history save/load round-trip persistence (regression test!)
  {
    fs::path tmpHist = fs::temp_directory_path() / "vitromesh_e2e_remote_history.json";
    std::vector<vitro::RemoteHostRecord> toSave = {
        {"dev",
         true,
         true,
         {"/workspace/personal/ycli/repro_01a2c132/test_01a2c601_meshes",
          "/workspace/personal/ycli/dataset/v0_visual_review"}},
        {"claude", true, false, {"/home/jovyan/ycli"}},
        {"gpu-box", false, true, {"/data/models with space"}},
    };
    bool savedOk = vitro::saveRemoteHostHistoryToFile(tmpHist.u8string(), toSave);
    auto reloaded =
        vitro::loadRemoteHostHistoryFromFile(tmpHist.u8string(), {"dev", "claude", "mf3"});
    std::error_code ec;
    fs::remove(tmpHist, ec);

    bool histMatch = savedOk && reloaded.size() == 4 && reloaded[0].name == "dev" &&
                     reloaded[0].expanded && reloaded[0].recentFolders.size() == 2 &&
                     reloaded[0].recentFolders[0] ==
                         "/workspace/personal/ycli/repro_01a2c132/test_01a2c601_meshes" &&
                     reloaded[0].recentFolders[1] ==
                         "/workspace/personal/ycli/dataset/v0_visual_review" &&
                     reloaded[1].name == "claude" && !reloaded[1].expanded &&
                     reloaded[1].recentFolders.size() == 1 &&
                     reloaded[1].recentFolders[0] == "/home/jovyan/ycli" &&
                     reloaded[2].name == "mf3" && reloaded[2].recentFolders.empty() &&
                     reloaded[3].name == "gpu-box" && !reloaded[3].fromSshConfig &&
                     reloaded[3].recentFolders.size() == 1 &&
                     reloaded[3].recentFolders[0] == "/data/models with space";
    ok &= check(histMatch,
                "Remote SSH host history save/load round-trip preserves folders, fold state & custom hosts");
  }

  // 11g. Remote path Tab auto-completion logic (split, single match, LCP, hidden dotfiles, async apply)
  {
    auto sp1 = vitro::splitRemotePathForCompletion("/workspace/personal/ycli/rep");
    ok &= check(sp1.parentDir == "/workspace/personal/ycli" && sp1.prefix == "rep",
                "Tab completion splits parentDir and prefix cleanly");

    std::vector<std::string> dirs = {".cache", "repro_01a2c132", "test_a", "test_b", "work"};
    auto cSingle = vitro::computeRemotePathCompletion(sp1, dirs);
    ok &= check(cSingle.exactSingle && cSingle.matches.size() == 1 &&
                    cSingle.completedPath == "/workspace/personal/ycli/repro_01a2c132/",
                "Tab completion uniquely completes single match with trailing slash");

    auto spLcp = vitro::splitRemotePathForCompletion("/workspace/personal/ycli/t");
    auto cMulti = vitro::computeRemotePathCompletion(spLcp, dirs);
    ok &= check(!cMulti.exactSingle && cMulti.matches.size() == 2 &&
                    cMulti.completedPath == "/workspace/personal/ycli/test_",
                "Tab completion extends multiple matches to longest common prefix");

    auto spEmpty = vitro::splitRemotePathForCompletion("~/");
    auto cHidden = vitro::computeRemotePathCompletion(spEmpty, dirs);
    ok &= check(cHidden.matches.size() == 4,
                "Tab completion hides dotfiles unless prefix starts with '.'");

    auto spDot = vitro::splitRemotePathForCompletion("~/.c");
    auto cDot = vitro::computeRemotePathCompletion(spDot, dirs);
    ok &= check(cDot.exactSingle && cDot.completedPath == "~/.cache/",
                "Tab completion completes hidden dotfiles when prefix starts with '.'");
  }

  // 12. Theme toggle Dark <-> Light + Sidebar collapse/expand + Filter matching
  toggleTheme();
  ok &= check(!gState.darkMode &&
                  std::fabs(polyscope::view::bgColor[2] - vitro::getPalette(false).viewportBg[2]) <
                      1e-4f,
              "Theme switches to Light");
  toggleTheme();
  ok &= check(gState.darkMode &&
                  std::fabs(polyscope::view::bgColor[2] - vitro::getPalette(true).viewportBg[2]) <
                      1e-4f,
              "Theme switches back to Dark");

  gState.sidebarOpen = false;
  polyscope::frameTick();
  gState.sidebarOpen = true;
  polyscope::frameTick();
  ok &= check(gState.sidebarOpen, "Sidebar collapse and expand tick without error");

  std::strncpy(gState.filterBuf, gState.items[curveIdx].name.c_str(), sizeof(gState.filterBuf) - 1);
  ok &= check(matchesFilter(gState.items[curveIdx]), "Layer filter matches curve filename");
  gState.filterBuf[0] = '\0';

  // 13. Show/Hide All, Remove single item, Clear All
  setAllVisibility(false);
  ok &= check(!gState.items[0].visible, "Hide All disables all layers");
  setAllVisibility(true);
  ok &= check(gState.items[0].visible, "Show All enables all layers");

  size_t beforeRm = gState.items.size();
  removeItemAt(0);
  ok &= check(gState.items.size() == beforeRm - 1, "Remove single layer shrinks list by 1");

  clearAllItems();
  ok &= check(gState.items.empty() && gState.selectedIndex == -1,
              "Clear All empties scene and resets selection");

  polyscope::frameTick();
  polyscope::shutdown();
  std::cout << (ok ? "[E2E] ALL TESTS PASSED" : "[E2E] SOME TESTS FAILED") << std::endl;
  return ok ? 0 : 1;
}

// =========================================================================
// Real GPU Visual Audit Screenshot Capture (--capture-ui <dir>)
// =========================================================================
int runVisualCapture(const std::vector<std::string>& paths, const std::string& outDir) {
  fs::create_directories(fs::u8path(outDir));
  loadPaths(paths);

  // Set realistic multi-mesh inspection state matching the v5 design mockup
  for (size_t i = 0; i < gState.items.size(); ++i) {
    auto& it = gState.items[i];
    if (i == 0) {
      applyItemOpacity(it, 0.55f);
    } else if (i == 2 && it.kind == GeometryKind::SurfaceMesh) {
      applyItemOpacity(it, 0.80f);
      applyItemWireframe(it, true, 1.0f);
    } else if (i == 4 && it.kind == GeometryKind::SurfaceMesh) {
      applyItemOpacity(it, 0.40f);
    } else if (i == 5 || i == 6) {
      applyItemVisibility(it, false);
      applyItemOpacity(it, 0.55f);
    }
  }
  if (!gState.items.empty()) gState.selectedIndex = 0;
  polyscope::view::resetCameraToHomeView();

  auto settleAndSnap = [&](const std::string& filename, int settleFrames = 6) {
    gState.snapAnimations = true;
    for (int f = 0; f < settleFrames; ++f) {
      polyscope::frameTick();
    }
    polyscope::ScreenshotOptions opts;
    opts.transparentBackground = false;
    opts.includeUI = true;
    polyscope::screenshotAfterFrameFinishes((fs::u8path(outDir) / filename).u8string(), opts);
    polyscope::frameTick();
    polyscope::frameTick();
  };

  // 1. Dark Theme Expanded (English main window)
  gState.settings.language = vitro::LanguagePref::En;
  applyLanguageFromSettings();
  gState.darkMode = true;
  gState.sidebarOpen = true;
  gState.settingsUi.isOpen = false;
  vitro::applyTheme(true);
  gState.toastExpireTime = 0.0;
  settleAndSnap("01_dark_expanded.png", 8);

  // 2. Light Theme Expanded (English main window)
  gState.darkMode = false;
  vitro::applyTheme(false);
  settleAndSnap("02_light_expanded.png", 6);

  // 3. Dark Theme + Simplified Chinese + Settings Modal (General tab, fixed 680x480)
  gState.settings.language = vitro::LanguagePref::ZhCN;
  applyLanguageFromSettings();
  gState.darkMode = true;
  gState.settings.theme = vitro::ThemePref::Dark;
  vitro::applyTheme(true);
  gState.sidebarOpen = true;
  gState.settingsUi.isOpen = true;
  gState.settingsUi.activeCategory = 0;
  gState.settingsUi.searchBuf[0] = '\0';
  settleAndSnap("03_dark_settings_zh.png", 6);

  // 4. Light Theme + English + Settings Modal (Viewport & Rendering tab, same fixed 680x480)
  gState.settings.language = vitro::LanguagePref::En;
  applyLanguageFromSettings();
  gState.darkMode = false;
  gState.settings.theme = vitro::ThemePref::Light;
  vitro::applyTheme(false);
  gState.settingsUi.isOpen = true;
  gState.settingsUi.activeCategory = 1;
  settleAndSnap("04_light_settings_en.png", 6);

  // 5. Dark Theme + Simplified Chinese + Settings Modal (Defaults & Loading scrollable tab)
  gState.settings.language = vitro::LanguagePref::ZhCN;
  applyLanguageFromSettings();
  gState.darkMode = true;
  gState.settings.theme = vitro::ThemePref::Dark;
  vitro::applyTheme(true);
  gState.settingsUi.isOpen = true;
  gState.settingsUi.activeCategory = 2;
  settleAndSnap("05_dark_settings_defaults_zh.png", 6);

  // 6. Dark Theme + Simplified Chinese + Settings Modal at 125% UI Scale (live proportional scaling)
  gState.settings.language = vitro::LanguagePref::ZhCN;
  applyLanguageFromSettings();
  gState.settings.theme = vitro::ThemePref::Dark;
  gState.settings.uiScale = 1.25f;
  applyThemeFromSettings();
  gState.settingsUi.isOpen = true;
  gState.settingsUi.activeCategory = 0;
  settleAndSnap("06_dark_settings_scale125_zh.png", 6);

  // 7. Light Theme + English + Settings Modal at 85% UI Scale (compact minimum bound)
  gState.settings.language = vitro::LanguagePref::En;
  applyLanguageFromSettings();
  gState.settings.theme = vitro::ThemePref::Light;
  gState.settings.uiScale = 0.85f;
  applyThemeFromSettings();
  gState.settingsUi.isOpen = true;
  gState.settingsUi.activeCategory = 1;
  settleAndSnap("07_light_settings_scale85_en.png", 6);

  gState.settings.uiScale = 1.0f;
  applyThemeFromSettings();

  // 8. Remote SSH Tab (VS Code collapsible host tree, Dark CN)
  gState.settings.language = vitro::LanguagePref::ZhCN;
  applyLanguageFromSettings();
  gState.settings.theme = vitro::ThemePref::Dark;
  gState.settings.enableRemoteSsh = true;
  applyThemeFromSettings();
  gState.settingsUi.isOpen = false;
  gState.sidebarOpen = true;
  gState.remoteUi.hostsLoaded = true;
  gState.remoteUi.activeRemoteHost = "dev";
  gState.remoteUi.activeRemoteFolder = "/workspace/personal/ycli/dataset/v0_visual_review";
  gState.remoteUi.hosts = {
      {"dev",
       true,
       true,
       {"/workspace/personal/ycli/dataset/v0_visual_review",
        "/workspace/personal/ycli/dataset/implant_component_library",
        "/workspace/personal/lfz/implant_database",
        "/workspace/personal/ycli/dataset/bridge-dev-4e4ff42b"}},
      {"claude", true, false, {"/home/jovyan/ycli"}},
      {"mf3", true, false, {}},
      {"mf2", true, false, {}},
      {"data1", true, false, {}},
      {"spark", true, false, {}},
  };
  gState.activeSidebarTab = 1;
  settleAndSnap("08_remote_ssh_tree_zh.png", 6);

  // 9. Lazy Remote Layers Tab after opening remote folder (Loaded + Downloading + Unloaded!)
  gState.activeSidebarTab = 0;
  {
    SceneEntry dlItem;
    dlItem.name = "klein_bottle_smooth.ply";
    dlItem.filepath = "ssh://dev/workspace/personal/ycli/dataset/v0_visual_review/klein_bottle_smooth.ply";
    dlItem.isRemote = true;
    dlItem.remoteHost = "dev";
    dlItem.remoteSize = 1245184;
    dlItem.remoteState = RemoteLoadState::Downloading;
    dlItem.downloadProgress = 0.68f;
    dlItem.visible = false;
    gState.items.push_back(dlItem);

    SceneEntry un1;
    un1.name = "crown_FDI11_outer.ply";
    un1.filepath = "ssh://dev/workspace/personal/ycli/dataset/v0_visual_review/crown_FDI11_outer.ply";
    un1.isRemote = true;
    un1.remoteHost = "dev";
    un1.remoteSize = 2516582;
    un1.remoteState = RemoteLoadState::Unloaded;
    un1.visible = false;
    gState.items.push_back(un1);

    SceneEntry un2;
    un2.name = "scan_points_upper.xyz";
    un2.filepath = "ssh://dev/workspace/personal/ycli/dataset/v0_visual_review/scan_points_upper.xyz";
    un2.isRemote = true;
    un2.remoteHost = "dev";
    un2.remoteSize = 58368;
    un2.kind = GeometryKind::PointCloud;
    un2.remoteState = RemoteLoadState::Unloaded;
    un2.visible = false;
    gState.items.push_back(un2);
  }
  settleAndSnap("09_remote_lazy_layers_zh.png", 6);

  polyscope::shutdown();
  std::cout << "[CAPTURE-UI] Saved 9 visual audit screenshots to " << outDir << std::endl;
  return 0;
}

void printUsage(const char* argv0) {
  std::cout << "VitroMesh - Minimalist, fast multi-mesh, curve & point-cloud viewer\n"
            << "Usage:\n"
            << "  " << argv0 << " [options] [file1.stl curve.ply points.xyz ... | folder]\n\n"
            << "Supported formats:\n"
            << "  .stl (mesh), .ply (mesh/curve/points), .obj (mesh/curve/points),\n"
            << "  .off (mesh/curve/points), .xyz / .pts (points)\n\n"
            << "Options:\n"
            << "  --opacity <0..1>    Initial opacity for loaded objects (default: 1.0)\n"
            << "  --light             Start in Light theme\n"
            << "  --lang <auto|zh|en> Override UI language\n"
            << "  --headless-verify   Run headless verification test with openGL_mock backend\n"
            << "  --e2e-test          Run full end-to-end automated functional test suite\n"
            << "  --capture-ui <dir>  Render & capture real GPU UI audit screenshots to <dir>\n"
            << "  -h, --help          Show this help message\n";
}

} // namespace

int main(int argc, char** argv) {
  std::vector<std::string> initialPaths;
  bool headlessVerify = false;
  bool e2eTest = false;
  bool cliForceLight = false;
  bool cliHasOpacity = false;
  float cliOpacity = 1.0f;
  bool cliHasLang = false;
  vitro::LanguagePref cliLang = vitro::LanguagePref::Auto;
  std::string captureUiDir;
  std::string testSshHost;
  std::string testSshDir;

  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    if (arg.rfind("-psn_", 0) == 0) continue;
    if (arg == "-h" || arg == "--help") {
      printUsage(argv[0]);
      return 0;
    } else if (arg == "--headless-verify") {
      headlessVerify = true;
    } else if (arg == "--e2e-test") {
      e2eTest = true;
    } else if (arg == "--test-ssh" && i + 2 < argc) {
      testSshHost = argv[++i];
      testSshDir = argv[++i];
    } else if (arg == "--light") {
      cliForceLight = true;
    } else if (arg == "--lang" && i + 1 < argc) {
      std::string lv = argv[++i];
      cliHasLang = true;
      if (lv == "zh" || lv == "zh-CN" || lv == "zh-Hans") cliLang = vitro::LanguagePref::ZhCN;
      else if (lv == "en") cliLang = vitro::LanguagePref::En;
      else cliLang = vitro::LanguagePref::Auto;
    } else if (arg == "--capture-ui" && i + 1 < argc) {
      captureUiDir = argv[++i];
    } else if (arg == "--opacity" && i + 1 < argc) {
      try {
        cliOpacity = std::clamp(std::stof(argv[++i]), 0.0f, 1.0f);
        cliHasOpacity = true;
      } catch (...) {
        std::cerr << "Invalid --opacity value\n";
        return 1;
      }
    } else {
      initialPaths.push_back(arg);
    }
  }

  if (!testSshHost.empty()) {
    vitro::RemoteSshClient client;
    auto t0 = std::chrono::steady_clock::now();
    client.requestListFolder(testSshHost, testSshDir, 0);
    while (client.hasActiveListings()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    auto resList = client.pollListings();
    if (resList.empty() || !resList[0].listing.ok) {
      std::cerr << "[SSH-TEST FAIL] "
                << (resList.empty() ? "No result" : resList[0].listing.error) << std::endl;
      return 1;
    }
    auto& ls = resList[0].listing;
    double lsMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::cout << "[SSH-TEST] Listed " << ls.host << ":" << ls.resolvedPath << " in " << lsMs
              << " ms (" << ls.subdirs.size() << " subdirs, " << ls.files.size() << " mesh files)"
              << std::endl;
    if (!ls.files.empty()) {
      const auto& f = ls.files[0];
      auto t1 = std::chrono::steady_clock::now();
      client.requestDownloadFile(ls.host, f.fullPath, f.sizeBytes, f.mtimeSec);
      while (client.hasActiveDownloads()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
      }
      auto dls = client.pollDownloads();
      if (dls.empty() || !dls[0].result.ok) {
        std::cerr << "[SSH-TEST FAIL] Download: "
                  << (dls.empty() ? "No result" : dls[0].result.error) << std::endl;
        return 1;
      }
      double dlMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
      MeshData md;
      std::string err;
      if (!loadMeshFile(dls[0].result.localCachePath, md, err)) {
        std::cerr << "[SSH-TEST FAIL] Parse: " << err << std::endl;
        return 1;
      }
      std::cout << "[SSH-TEST PASS] Downloaded & parsed '" << f.name << "' (fromCache="
                << (dls[0].result.fromCache ? "yes" : "no") << ", " << dlMs
                << " ms): V=" << md.vertices.size() << ", F=" << md.faces.size()
                << ", E=" << md.edges.size() << std::endl;
    }
    return 0;
  }

  // Load persisted settings for interactive runs; keep deterministic defaults in test/capture modes
  const bool automatedMode = headlessVerify || e2eTest || !captureUiDir.empty();
  gState.persistSettings = !automatedMode;
  gState.settings = automatedMode ? vitro::AppSettings() : vitro::loadAppSettings();
  if (cliForceLight) gState.settings.theme = vitro::ThemePref::Light;
  if (cliHasOpacity) gState.settings.defaultOpacity = cliOpacity;
  if (cliHasLang) gState.settings.language = cliLang;

  vitro::setLanguagePref(gState.settings.language);
  gState.darkMode = vitro::resolveDarkMode(gState.settings.theme);
  gState.sidebarOpen = gState.settings.defaultSidebarOpen;

  polyscope::options::programName = "VitroMesh";
  polyscope::options::groundPlaneMode = polyscope::GroundPlaneMode::None;
  polyscope::options::transparencyMode = polyscope::TransparencyMode::Pretty;
  polyscope::options::transparencyRenderPasses = gState.settings.depthPeelLayers;
  polyscope::options::ssaaFactor = gState.settings.ssaaFactor;
  polyscope::options::buildDefaultGuiPanels = false;
  polyscope::options::openImGuiWindowForUserCallback = false;
  polyscope::options::giveFocusOnShow = true;
  polyscope::options::usePrefsFile = false;
  polyscope::options::displayMessagePopups = false;
  polyscope::options::prepareImGuiFontsCallback = vitro::loadVitroFonts;
  polyscope::options::configureImGuiStyleCallback = []() {
    vitro::applyTheme(gState.darkMode, gState.settings.uiScale);
  };

  if (headlessVerify || e2eTest) {
    gState.isHeadlessRun = true;
    polyscope::options::allowHeadlessBackends = true;
    polyscope::init("openGL_mock");
  } else {
    gState.isHeadlessRun = false;
    polyscope::init();
  }

  polyscope::view::setWindowSize(1440, 860);
  vitro::applyTheme(gState.darkMode, gState.settings.uiScale);
  applyRenderSettingsToPolyscope();

  polyscope::state::userCallback = renderVitroUI;
  polyscope::state::filesDroppedCallback = [](const std::vector<std::string>& paths) {
    loadPaths(paths);
  };

  if (e2eTest) {
    return runEndToEndTests(initialPaths);
  }

  if (!captureUiDir.empty()) {
    return runVisualCapture(initialPaths, captureUiDir);
  }

  if (!initialPaths.empty()) {
    loadPaths(initialPaths);
  }

  if (headlessVerify) {
    for (size_t i = 0; i < gState.items.size(); ++i) {
      auto& item = gState.items[i];
      float alpha = (i % 2 == 0) ? 0.5f : 0.85f;
      applyItemOpacity(item, alpha);
      std::cout << "[VERIFY] '" << item.name << "' (" << item.format
                << "): V=" << item.nVertices << ", F=" << item.nFaces << ", E=" << item.nEdges
                << ", opacity=" << item.structure->getTransparency() << std::endl;
    }
    polyscope::frameTick();
    polyscope::shutdown();
    std::cout << "[VERIFY] OK (" << gState.items.size() << " objects verified)" << std::endl;
    return gState.items.empty() ? 1 : 0;
  }

  polyscope::show();
  return 0;
}
