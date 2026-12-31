#pragma once

#include <cstddef>
#include <string>

namespace vitro {

enum class LanguagePref {
  Auto = 0, // Follow OS locale: Simplified Chinese -> ZhCN, otherwise En
  ZhCN = 1,
  En = 2,
};

enum class ResolvedLang {
  En = 0,
  ZhCN = 1,
};

enum class StrId {
  // Top bar tooltips
  TipOpenFiles = 0,
  TipOpenFolder,
  TipClearAll,
  TipResetView,
  TipProjOrtho,
  TipProjPersp,
  TipSlicePlane,
  TipScreenshot,
  TipBatchOpacity,
  TipSettings,
  TipSwitchToLight,
  TipSwitchToDark,
  TipHideSidebar,
  TipShowSidebar,

  // Sidebar: Layers
  LayersHeader,
  FilterLayersTip,
  FilterLayersHint,
  HideAllLayersTip,
  ShowAllLayersTip,
  EmptyLayersHint,
  HideLayerTip,
  ShowLayerTip,
  RemoveLayerTip,
  SoloLayerTip,
  ToggleWireframeTip,

  // Sidebar: Properties
  PropertiesHeader,
  SelectLayerHint,
  PropOpacity,
  PropShading,
  PropSmooth,
  PropFlat,
  PropColor,
  PropPickColorTip,
  PropUniform,
  PropVertex,
  PropWireframe,
  PropEdgeWidthTip,
  PropBackFace,
  PropSame,
  PropDiff,
  PropCull,
  PropRadius,
  PropApplyToVisible,
  PropSolo,
  PropRemove,

  // Viewport HUD & Toasts
  HudDropHint,
  ToastRestoredVisibility,
  ToastClearedAll,
  ToastOrthoProj,
  ToastPerspProj,
  ToastSliceEnabled,
  ToastSliceRemoved,
  ToastCameraReset,
  ToastNoSupportedFiles,
  ToastLoadFailed,
  ToastNoVertexColors,
  ToastSettingsReset,

  // Settings Modal: Chrome & Navigation
  SettingsSearchHint,
  SettingsReset,
  SettingsCloseTip,
  SettingsFooterMac,
  SettingsFooterWin,
  SettingsNoMatches,
  SettingsSearchTitle,
  SettingsSearchSubtitle,

  // Settings Categories (pure text, no icons)
  CatGeneral,
  CatViewport,
  CatDefaults,
  CatShortcuts,
  CatAbout,

  // Category Subtitles
  SubGeneral,
  SubViewport,
  SubDefaults,
  SubShortcuts,
  SubAbout,

  // General settings
  SetLanguageTitle,
  SetLanguageDesc,
  OptFollowSystem,
  OptZhCN,
  OptEnglish,

  SetThemeTitle,
  SetThemeDesc,
  OptDark,
  OptLight,

  SetUiScaleTitle,
  SetUiScaleDesc,
  UiScaleStepperTip,

  SetAutoResetCamTitle,
  SetAutoResetCamDesc,

  SetDefaultSidebarTitle,
  SetDefaultSidebarDesc,

  SetEnableRemoteTitle,
  SetEnableRemoteDesc,

  SetAutoImportRemoteTitle,
  SetAutoImportRemoteDesc,

  // Remote SSH Explorer & Lazy Layers
  TabLayersTip,
  TabRemoteTip,
  RemoteHeader,
  RemoteRefreshHostsTip,
  RemoteAddHostTip,
  RemoteAddHostHint,
  RemoteSearchHint,
  RemoteOpenFolderAction,
  RemoteOpenFolderTip,
  RemoteRemovePathTip,
  RemoteRemoveHostTip,
  RemotePathInputHint,
  RemoteBrowseBtn,
  RemoteOpenBtn,
  RemoteNoHostsHint,
  RemoteLoadingDir,
  RemoteLoadAllTip,
  RemoteRefreshFolderTip,
  RemoteClickToLoadTip,
  RemoteCancelDownloadTip,
  RemoteEmptyFolderToast,
  RemoteBrowseSubdirsEmpty,

  // Viewport & Rendering settings
  SetOitModeTitle,
  SetOitModeDesc,
  OptDepthPeel,
  OptFast,
  OptOff,

  SetPeelLayersTitle,
  SetPeelLayersDesc,

  SetGroundPlaneTitle,
  SetGroundPlaneDesc,
  OptNone,
  OptGrid,
  OptShadow,

  SetNavStyleTitle,
  SetNavStyleDesc,
  OptTurntable,
  OptFree,
  OptPlanar,

  SetUpAxisTitle,
  SetUpAxisDesc,

  SetSsaaTitle,
  SetSsaaDesc,

  SetShowHudTitle,
  SetShowHudDesc,

  // Defaults & Loading settings
  SetDefShadingTitle,
  SetDefShadingDesc,

  SetDefBackFaceTitle,
  SetDefBackFaceDesc,

  SetDefOpacityTitle,
  SetDefOpacityDesc,

  SetDefCurveRadTitle,
  SetDefCurveRadDesc,

  SetDefPointRadTitle,
  SetDefPointRadDesc,

  SetBatchScopeTitle,
  SetBatchScopeDesc,
  OptAllLayers,
  OptMeshesOnly,

  SetScreenshotUiTitle,
  SetScreenshotUiDesc,

  // Shortcuts descriptions
  ScOpenFiles,
  ScFilterLayers,
  ScOpenSettings,
  ScZoomUiScale,
  ScToggleSidebar,
  ScResetCamera,
  ScToggleProjection,
  ScToggleSlice,
  ScToggleVisibility,
  ScToggleWireframe,
  ScSoloLayer,
  ScPrevNextLayer,
  ScCloseModal,

  // About tab
  AboutTagline,
  AboutVersionLabel,
  AboutArchLabel,
  AboutRendererLabel,
  AboutStackLabel,
  AboutRepoLabel,

  // macOS native app menu item
  MenuSettings,

  COUNT
};

void setLanguagePref(LanguagePref pref);
LanguagePref getLanguagePref();
ResolvedLang getResolvedLang();
bool isChinese();

// O(1) translated UTF-8 string lookup
const char* tr(StrId id);
// Look up in a specific language (used for bilingual search matching in Settings)
const char* trFor(StrId id, ResolvedLang lang);

// Dynamic localized toast formatters
std::string fmtLoadedFiles(size_t count, double ms);
std::string fmtOpacitySet(int pct);
std::string fmtRemovedItem(const std::string& name);
std::string fmtSoloItem(const std::string& name);
std::string fmtSavedFile(const std::string& filename);

} // namespace vitro
