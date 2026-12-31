#pragma once

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "remote_ssh.h"
#include "ui_theme.h"

namespace vitro {

struct RemoteUiState {
  std::vector<RemoteHostRecord> hosts;
  bool hostsLoaded = false;

  char searchBuf[128] = {0};

  // Inline "Add Custom SSH Host" input
  bool showAddHostBar = false;
  bool focusAddHostNextFrame = false;
  char addHostBuf[128] = {0};

  // Inline "Open Folder..." picker under a specific host
  std::string pickerHost;
  bool focusPickerNextFrame = false;
  bool moveCursorToEndNextFrame = false;
  bool pendingApplyPickerText = false;
  std::string pendingPickerText;
  char pickerPathBuf[1024] = {0};

  // Per-host single-level subdirectory cache for instant Tab completion (key: host + "\n" + dir)
  std::unordered_map<std::string, std::vector<std::string>> subdirCache;

  // Async Tab completion tracking
  uint64_t activeCompleteTaskId = 0;
  std::string completeRequestHost;
  RemotePathSplit completeRequestSplit;
  std::string completeOriginalBuf;
  std::string completeMatchesJoinBase;
  std::vector<std::string> completeMatches;
  int completeCycleIdx = -1;

  // Optional single-level subfolder browse state inside picker
  bool browsingSubdirs = false;
  std::string browseCurrentPath;
  std::vector<std::string> browseSubdirs;
  uint64_t activeBrowseTaskId = 0;

  // Currently active remote folder shown in Layers tab
  std::string activeRemoteHost;
  std::string activeRemoteFolder;
  bool listingInProgress = false;
  std::string lastError;
};

struct RemoteUiCallbacks {
  std::function<void()> onReloadHosts;
  std::function<void()> onSaveHistory;
  std::function<void(const std::string& host, const std::string& folderPath)> onOpenFolder;
  std::function<void(const std::string& host, const std::string& folderPath)> onBrowseSubdirs;
  std::function<void(const std::string& host, const RemotePathSplit& split,
                     const std::string& originalBuf)>
      onCompletePath;
};

// Stores single-level subdirs into the per-host Tab completion cache.
void cacheRemoteSubdirs(RemoteUiState& ui, const std::string& host, const std::string& dirPath,
                        const std::vector<std::string>& subdirs);

// Applies a completed async directory listing (tag 2) to the active picker input box.
void applyRemoteAsyncCompletion(RemoteUiState& ui, const std::string& host,
                                const RemotePathSplit& split,
                                const std::vector<std::string>& subdirs);

// Draws the full-height VS Code-style collapsible Remote SSH Explorer inside the right sidebar.
void drawRemoteExplorerPanel(float panelX, float panelY, float panelW, float panelH,
                             const UiPalette& pal, RemoteUiState& ui,
                             const RemoteUiCallbacks& cbs);

} // namespace vitro
