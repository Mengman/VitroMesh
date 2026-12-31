#include "remote_ui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "i18n.h"
#include "imgui.h"
#include "ui_icons.h"

namespace vitro {

namespace {

std::string toLowerCopy(const std::string& s) {
  std::string out = s;
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

std::string trimCopy(const std::string& s) {
  size_t a = 0;
  while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  size_t b = s.size();
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

bool containsCI(const std::string& hay, const std::string& needleLower) {
  if (needleLower.empty()) return true;
  return toLowerCopy(hay).find(needleLower) != std::string::npos;
}

std::string makeSubdirCacheKey(const std::string& host, const std::string& dirPath) {
  return host + "\n" + normalizeRemoteDirKey(dirPath);
}

void clearPickerCompletionState(RemoteUiState& ui) {
  ui.activeCompleteTaskId = 0;
  ui.completeMatches.clear();
  ui.completeMatchesJoinBase.clear();
  ui.completeCycleIdx = -1;
  ui.pendingApplyPickerText = false;
  ui.pendingPickerText.clear();
}

struct PickerInputCbCtx {
  RemoteUiState* ui = nullptr;
  std::string host;
  std::string* triggerCompleteHost = nullptr;
  RemotePathSplit* triggerCompleteSplit = nullptr;
  std::string* triggerCompleteOrig = nullptr;
};

int pickerPathInputCallback(ImGuiInputTextCallbackData* data) {
  auto* ctx = static_cast<PickerInputCbCtx*>(data->UserData);
  if (!ctx || !ctx->ui) return 0;
  RemoteUiState& ui = *ctx->ui;

  if (data->EventFlag == ImGuiInputTextFlags_CallbackAlways) {
    if (ui.pendingApplyPickerText) {
      data->DeleteChars(0, data->BufTextLen);
      data->InsertChars(0, ui.pendingPickerText.c_str());
      data->CursorPos = data->SelectionStart = data->SelectionEnd = data->BufTextLen;
      ui.pendingApplyPickerText = false;
      ui.moveCursorToEndNextFrame = false;
    } else if (ui.moveCursorToEndNextFrame) {
      data->CursorPos = data->SelectionStart = data->SelectionEnd = data->BufTextLen;
      ui.moveCursorToEndNextFrame = false;
    }
    return 0;
  }

  if (data->EventFlag == ImGuiInputTextFlags_CallbackEdit) {
    ui.completeMatches.clear();
    ui.completeCycleIdx = -1;
    ui.activeCompleteTaskId = 0;
    return 0;
  }

  if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion) {
    // If multiple candidates are already displayed from a previous Tab press, cycle through them!
    if (ui.completeMatches.size() > 1) {
      ui.completeCycleIdx =
          (ui.completeCycleIdx + 1) % static_cast<int>(ui.completeMatches.size());
      std::string nextVal =
          joinRemotePath(ui.completeMatchesJoinBase, ui.completeMatches[ui.completeCycleIdx]);
      data->DeleteChars(0, data->BufTextLen);
      data->InsertChars(0, nextVal.c_str());
      data->CursorPos = data->SelectionStart = data->SelectionEnd = data->BufTextLen;
      return 0;
    }

    std::string cur(data->Buf, static_cast<size_t>(data->BufTextLen));
    RemotePathSplit sp = splitRemotePathForCompletion(cur);
    auto it = ui.subdirCache.find(makeSubdirCacheKey(ctx->host, sp.parentDir));
    if (it != ui.subdirCache.end()) {
      RemoteCompletionOutcome res = computeRemotePathCompletion(sp, it->second);
      if (!res.completedPath.empty()) {
        data->DeleteChars(0, data->BufTextLen);
        data->InsertChars(0, res.completedPath.c_str());
        data->CursorPos = data->SelectionStart = data->SelectionEnd = data->BufTextLen;
      }
      if (res.exactSingle) {
        ui.completeMatches.clear();
        ui.completeCycleIdx = -1;
        ui.browsingSubdirs = false;
      } else if (res.matches.size() > 1) {
        ui.completeMatches = std::move(res.matches);
        ui.completeMatchesJoinBase = sp.joinBase;
        ui.completeCycleIdx = -1;
        ui.browsingSubdirs = false;
      } else {
        ui.completeMatches.clear();
        ui.completeCycleIdx = -1;
      }
      return 0;
    }

    // Cache miss: request async single-level listing for sp.parentDir
    if (ctx->triggerCompleteHost && ctx->triggerCompleteSplit && ctx->triggerCompleteOrig) {
      *ctx->triggerCompleteHost = ctx->host;
      *ctx->triggerCompleteSplit = sp;
      *ctx->triggerCompleteOrig = cur;
    }
    return 0;
  }

  return 0;
}

} // namespace

void cacheRemoteSubdirs(RemoteUiState& ui, const std::string& host, const std::string& dirPath,
                        const std::vector<std::string>& subdirs) {
  if (host.empty() || dirPath.empty()) return;
  if (ui.subdirCache.size() > 128) ui.subdirCache.clear();
  ui.subdirCache[makeSubdirCacheKey(host, dirPath)] = subdirs;
}

void applyRemoteAsyncCompletion(RemoteUiState& ui, const std::string& host,
                                const RemotePathSplit& split,
                                const std::vector<std::string>& subdirs) {
  if (ui.pickerHost != host) return;
  // Don't overwrite if user already typed something different while waiting for SSH
  if (std::string(ui.pickerPathBuf) != ui.completeOriginalBuf) return;

  RemoteCompletionOutcome res = computeRemotePathCompletion(split, subdirs);
  if (!res.completedPath.empty()) {
    std::strncpy(ui.pickerPathBuf, res.completedPath.c_str(), sizeof(ui.pickerPathBuf) - 1);
    ui.pickerPathBuf[sizeof(ui.pickerPathBuf) - 1] = '\0';
    ui.pendingPickerText = res.completedPath;
    ui.pendingApplyPickerText = true;
    ui.moveCursorToEndNextFrame = true;
  }
  if (res.exactSingle) {
    ui.completeMatches.clear();
    ui.completeCycleIdx = -1;
    ui.browsingSubdirs = false;
  } else if (res.matches.size() > 1) {
    ui.completeMatches = std::move(res.matches);
    ui.completeMatchesJoinBase = split.joinBase;
    ui.completeCycleIdx = -1;
    ui.browsingSubdirs = false;
  } else {
    ui.completeMatches.clear();
    ui.completeCycleIdx = -1;
  }
}

void drawRemoteExplorerPanel(float panelX, float panelY, float panelW, float panelH,
                             const UiPalette& pal, RemoteUiState& ui,
                             const RemoteUiCallbacks& cbs) {
  const float s = getUiScale();
  ImDrawList* dl = ImGui::GetWindowDrawList();

  // ==================== HEADER STRIP (28*s) ====================
  const float headerH = std::round(28.0f * s);
  const char* hdrTxt = tr(StrId::RemoteHeader);
  if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.5f);
  ImVec2 hdrSz = ImGui::CalcTextSize(hdrTxt);
  dl->AddText(ImVec2(panelX + 12.0f * s, panelY + (headerH - hdrSz.y) * 0.5f),
              colU32(pal.textMuted), hdrTxt);
  if (gFonts.regular) ImGui::PopFont();

  const float hdrBtn = std::round(22.0f * s);
  const float hdrBtnY = panelY + (headerH - hdrBtn) * 0.5f;

  // Header right actions: [+] Add custom host, [↻] Reload ~/.ssh/config
  ImGui::SetCursorScreenPos(ImVec2(panelX + panelW - hdrBtn * 2.0f - 12.0f * s, hdrBtnY));
  if (iconButton("##rem_add_host", IconKind::PlusMini, hdrBtn, hdrBtn, 11.5f * s, pal,
                 ui.showAddHostBar, false, tr(StrId::RemoteAddHostTip))) {
    ui.showAddHostBar = !ui.showAddHostBar;
    if (ui.showAddHostBar) {
      ui.focusAddHostNextFrame = true;
    } else {
      ui.addHostBuf[0] = '\0';
    }
  }

  ImGui::SetCursorScreenPos(ImVec2(panelX + panelW - hdrBtn - 9.0f * s, hdrBtnY));
  if (iconButton("##rem_reload_cfg", IconKind::RefreshMini, hdrBtn, hdrBtn, 11.5f * s, pal, false,
                 false, tr(StrId::RemoteRefreshHostsTip))) {
    if (cbs.onReloadHosts) cbs.onReloadHosts();
  }

  dl->AddLine(ImVec2(panelX + 1.0f, panelY + headerH - 0.5f),
              ImVec2(panelX + panelW, panelY + headerH - 0.5f), colU32(pal.divider), 1.0f);

  float curY = panelY + headerH + std::round(8.0f * s);
  const float padX = std::round(10.0f * s);
  const float innerW = panelW - padX * 2.0f;

  // ==================== OPTIONAL INLINE ADD-HOST BAR ====================
  if (ui.showAddHostBar) {
    const float barH = std::round(24.0f * s);
    ImGui::SetCursorScreenPos(ImVec2(panelX + padX, curY));
    ImGui::PushItemWidth(innerW - std::round(44.0f * s));
    if (gFonts.regular) ImGui::PushFont(gFonts.regular, 11.0f);
    const float addPadY = std::max(0.0f, (barH - ImGui::GetFontSize()) * 0.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f * s, addPadY));
    if (ui.focusAddHostNextFrame) {
      ImGui::SetKeyboardFocusHere();
      ui.focusAddHostNextFrame = false;
    }
    bool submit = ImGui::InputTextWithHint("##add_ssh_host", tr(StrId::RemoteAddHostHint),
                                           ui.addHostBuf, sizeof(ui.addHostBuf),
                                           ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::PopStyleVar();
    ImGui::PopItemWidth();

    ImGui::SetCursorScreenPos(ImVec2(panelX + padX + innerW - std::round(40.0f * s), curY));
    ImGui::PushStyleColor(ImGuiCol_Button, pal.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, lerpColor(pal.accent, ImVec4(1, 1, 1, 1), 0.12f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.accent);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
    if (ImGui::Button("+##do_add_host", ImVec2(std::round(40.0f * s), barH))) submit = true;
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::PopStyleColor(4);
    if (gFonts.regular) ImGui::PopFont();

    if (submit) {
      std::string newHost = trimCopy(ui.addHostBuf);
      if (!newHost.empty()) {
        bool exists = false;
        for (auto& h : ui.hosts) {
          if (h.name == newHost) {
            h.expanded = true;
            exists = true;
            break;
          }
        }
        if (!exists) {
          RemoteHostRecord rec;
          rec.name = newHost;
          rec.fromSshConfig = false;
          rec.expanded = true;
          ui.hosts.push_back(std::move(rec));
        }
        ui.pickerHost = newHost;
        std::strncpy(ui.pickerPathBuf, "~", sizeof(ui.pickerPathBuf) - 1);
        ui.pickerPathBuf[sizeof(ui.pickerPathBuf) - 1] = '\0';
        ui.focusPickerNextFrame = true;
        ui.browsingSubdirs = false;
        clearPickerCompletionState(ui);
        ui.addHostBuf[0] = '\0';
        ui.showAddHostBar = false;
        if (cbs.onSaveHistory) cbs.onSaveHistory();
      }
    }
    curY += barH + std::round(7.0f * s);
  }

  // ==================== SEARCH FILTER INPUT ====================
  {
    const float searchH = std::round(24.0f * s);
    ImVec2 sp0(panelX + padX, curY);
    ImVec2 sp1(sp0.x + innerW, sp0.y + searchH);
    dl->AddRectFilled(sp0, sp1, colU32(pal.surfaceRecessed), 5.0f);
    drawVectorIcon(dl, IconKind::Search, ImVec2(sp0.x + 11.0f * s, sp0.y + searchH * 0.5f),
                   10.5f * s, colU32(pal.iconMuted));

    if (gFonts.regular) ImGui::PushFont(gFonts.regular, 11.0f);
    const float searchPadY = std::max(0.0f, (searchH - ImGui::GetFontSize()) * 0.5f);
    ImGui::SetCursorScreenPos(ImVec2(sp0.x + 21.0f * s, sp0.y));
    ImGui::PushItemWidth(innerW - 25.0f * s);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f, searchPadY));
    ImGui::InputTextWithHint("##remote_search", tr(StrId::RemoteSearchHint), ui.searchBuf,
                             sizeof(ui.searchBuf));
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    ImGui::PopItemWidth();
    if (gFonts.regular) ImGui::PopFont();

    curY += searchH + std::round(7.0f * s);
  }

  // Subtle status / error bar at bottom
  const float footerH = (!ui.lastError.empty() || ui.listingInProgress) ? std::round(32.0f * s) : 0.0f;
  const float listAvailH = std::max(60.0f, (panelY + panelH - footerH) - curY - 2.0f);

  // ==================== COLLAPSIBLE HOST TREE (VS CODE STYLE) ====================
  ImGui::SetCursorScreenPos(ImVec2(panelX + 1.0f, curY));

  std::string qLower = toLowerCopy(ui.searchBuf);
  bool historyDirty = false;
  int removeHostIdx = -1;
  std::string triggerOpenHost, triggerOpenPath;
  std::string triggerBrowseHost, triggerBrowsePath;
  std::string triggerCompleteHost, triggerCompleteOrig;
  RemotePathSplit triggerCompleteSplit;

  if (ImGui::BeginChild("##RemoteHostsScroll", ImVec2(panelW - 1.0f, listAvailH), false)) {
    ImDrawList* cdl = ImGui::GetWindowDrawList();
    const float childW = ImGui::GetContentRegionAvail().x;

    if (ui.hosts.empty()) {
      if (gFonts.regular) ImGui::PushFont(gFonts.regular, 11.0f);
      ImGui::SetCursorPos(ImVec2(14.0f * s, 12.0f * s));
      ImGui::PushTextWrapPos(childW - 24.0f * s);
      ImGui::TextColored(pal.textMuted, "%s", tr(StrId::RemoteNoHostsHint));
      ImGui::PopTextWrapPos();
      if (gFonts.regular) ImGui::PopFont();
    } else {
      const float hostRowH = std::round(25.0f * s);
      const float pathRowH = std::round(24.0f * s);
      const float guideXOffset = std::round(16.0f * s);
      const float childIndent = std::round(26.0f * s);

      for (int hi = 0; hi < static_cast<int>(ui.hosts.size()); ++hi) {
        auto& host = ui.hosts[hi];

        // Search filter: show host if host name matches OR any saved folder matches
        bool hostMatches = containsCI(host.name, qLower);
        bool anyFolderMatches = false;
        if (!qLower.empty()) {
          for (const auto& f : host.recentFolders) {
            if (containsCI(f, qLower)) {
              anyFolderMatches = true;
              break;
            }
          }
          if (!hostMatches && !anyFolderMatches) continue;
        }

        ImGui::PushID(hi);
        ImVec2 rowPos = ImGui::GetCursorScreenPos();
        ImVec2 rowEnd(rowPos.x + childW, rowPos.y + hostRowH);
        ImVec2 mp = ImGui::GetIO().MousePos;
        bool rowHov = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                      mp.x >= rowPos.x && mp.x <= rowEnd.x && mp.y >= rowPos.y && mp.y < rowEnd.y;
        bool isActiveHost = (!ui.activeRemoteHost.empty() && ui.activeRemoteHost == host.name);

        if (rowHov) {
          cdl->AddRectFilled(rowPos, rowEnd, colU32(pal.rowHoverBg));
        }

        // Right-side actions on Host row: [+] Open Folder (shown on hover, expanded, or active picker),
        // and [x] on hover if custom host
        const float actBtn = std::round(18.0f * s);
        const float actY = rowPos.y + (hostRowH - actBtn) * 0.5f;
        float rightEdge = rowEnd.x - 8.0f * s;
        if (rowHov || host.expanded || ui.pickerHost == host.name) {
          if (!host.fromSshConfig && rowHov) {
            rightEdge -= actBtn;
            ImGui::SetCursorScreenPos(ImVec2(rightEdge, actY));
            if (iconButton("##rm_host", IconKind::CloseX, actBtn, actBtn, 8.5f * s, pal, false,
                           true, tr(StrId::RemoteRemoveHostTip))) {
              removeHostIdx = hi;
            }
            rightEdge -= 2.0f * s;
          }
          rightEdge -= actBtn;
          ImGui::SetCursorScreenPos(ImVec2(rightEdge, actY));
          if (iconButton("##add_folder", IconKind::PlusMini, actBtn, actBtn, 10.5f * s, pal,
                         ui.pickerHost == host.name, false, tr(StrId::RemoteOpenFolderTip))) {
            if (ui.pickerHost == host.name) {
              ui.pickerHost.clear();
              ui.browsingSubdirs = false;
              clearPickerCompletionState(ui);
            } else {
              host.expanded = true;
              ui.pickerHost = host.name;
              std::string seed = host.recentFolders.empty() ? "~" : host.recentFolders.front();
              std::strncpy(ui.pickerPathBuf, seed.c_str(), sizeof(ui.pickerPathBuf) - 1);
              ui.pickerPathBuf[sizeof(ui.pickerPathBuf) - 1] = '\0';
              ui.focusPickerNextFrame = true;
              ui.browsingSubdirs = false;
              ui.browseSubdirs.clear();
              clearPickerCompletionState(ui);
              historyDirty = true;
            }
          }
          rightEdge -= 4.0f * s;
        }

        // Clickable Host header area toggles fold/unfold
        ImGui::SetCursorScreenPos(rowPos);
        if (ImGui::InvisibleButton("##toggle_host", ImVec2(std::max(30.0f, rightEdge - rowPos.x),
                                                           hostRowH))) {
          host.expanded = !host.expanded;
          if (!host.expanded && ui.pickerHost == host.name) {
            ui.pickerHost.clear();
            ui.browsingSubdirs = false;
            clearPickerCompletionState(ui);
          }
          historyDirty = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

        const bool showChildren = host.expanded || (!qLower.empty() && anyFolderMatches);
        float cy = rowPos.y + hostRowH * 0.5f;

        // Chevron (› collapsed / ⌄ expanded)
        drawVectorIcon(cdl, showChildren ? IconKind::ChevronDown : IconKind::ChevronRight,
                       ImVec2(rowPos.x + 14.0f * s, cy), 8.5f * s, colU32(pal.iconMuted));

        // Server mini icon
        drawVectorIcon(cdl, IconKind::ServerMini, ImVec2(rowPos.x + 29.0f * s, cy), 11.5f * s,
                       colU32(isActiveHost ? pal.accent : pal.iconDefault));

        // Host name + subtle active green dot
        if (gFonts.regular) ImGui::PushFont(gFonts.regular, 11.5f);
        ImVec2 hsz = ImGui::CalcTextSize(host.name.c_str());
        float hx = rowPos.x + 41.0f * s;
        ImVec4 hClip(hx, rowPos.y, rightEdge, rowEnd.y);
        cdl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(hx, cy - hsz.y * 0.5f),
                     colU32(showChildren || isActiveHost ? pal.textPrimary : pal.textSecondary),
                     host.name.c_str(), nullptr, 0.0f, &hClip);
        if (isActiveHost && hx + hsz.x + 12.0f * s < rightEdge) {
          cdl->AddCircleFilled(ImVec2(hx + hsz.x + 8.0f * s, cy), 3.0f * s,
                               IM_COL32(72, 199, 128, 240), 12);
        }
        if (gFonts.regular) ImGui::PopFont();

        ImGui::SetCursorScreenPos(ImVec2(rowPos.x, rowPos.y + hostRowH));

        // ==================== EXPANDED CHILDREN: SAVED FOLDERS ====================
        if (showChildren) {
          float childrenStartY = ImGui::GetCursorScreenPos().y;
          int removeFolderIdx = -1;

          for (int fi = 0; fi < static_cast<int>(host.recentFolders.size()); ++fi) {
            const std::string& fullPath = host.recentFolders[fi];
            if (!qLower.empty() && !hostMatches && !containsCI(fullPath, qLower)) continue;

            ImGui::PushID(fi);
            ImVec2 fPos = ImGui::GetCursorScreenPos();
            ImVec2 fEnd(fPos.x + childW, fPos.y + pathRowH);
            bool fHov = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                        mp.x >= fPos.x && mp.x <= fEnd.x && mp.y >= fPos.y && mp.y < fEnd.y;
            bool isActiveFolder = isActiveHost && (ui.activeRemoteFolder == fullPath);

            if (isActiveFolder) {
              cdl->AddRectFilled(fPos, fEnd, colU32(pal.rowSelectedBg));
              cdl->AddRectFilled(fPos, ImVec2(fPos.x + 2.0f, fEnd.y), colU32(pal.accent));
            } else if (fHov) {
              cdl->AddRectFilled(fPos, fEnd, colU32(pal.rowHoverBg));
            }

            // Far-right Delete [x] button on hover (VS Code Remote Explorer pattern!)
            float textRight = fEnd.x - 8.0f * s;
            if (fHov) {
              float dx = fEnd.x - actBtn - 6.0f * s;
              ImGui::SetCursorScreenPos(ImVec2(dx, fPos.y + (pathRowH - actBtn) * 0.5f));
              if (iconButton("##rm_path", IconKind::CloseX, actBtn, actBtn, 8.5f * s, pal, false,
                             true, tr(StrId::RemoteRemovePathTip))) {
                removeFolderIdx = fi;
              }
              textRight = dx - 4.0f * s;
            }

            // Clickable folder row -> opens this folder directly into Layers tab!
            float tx = fPos.x + childIndent;
            ImGui::SetCursorScreenPos(ImVec2(tx, fPos.y));
            if (ImGui::InvisibleButton("##open_saved_folder",
                                       ImVec2(std::max(24.0f, textRight - tx), pathRowH))) {
              triggerOpenHost = host.name;
              triggerOpenPath = fullPath;
            }
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            showDelayedTooltip(fullPath.c_str(), host.name.c_str(), pal);

            // VS Code visual hierarchy: crisp folder basename first + muted full parent path
            std::string baseName = remoteBasename(fullPath);
            std::string parentDir = remoteParentDir(fullPath);

            float fcy = fPos.y + pathRowH * 0.5f;
            if (gFonts.regular) ImGui::PushFont(gFonts.regular, 11.2f);
            ImVec2 bsz = ImGui::CalcTextSize(baseName.c_str());
            ImVec4 bClip(tx, fPos.y, textRight, fEnd.y);
            cdl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(tx, fcy - bsz.y * 0.5f),
                         colU32(isActiveFolder || fHov ? pal.textPrimary : pal.textSecondary),
                         baseName.c_str(), nullptr, 0.0f, &bClip);
            if (gFonts.regular) ImGui::PopFont();

            float parentX = tx + bsz.x + 6.0f * s;
            if (parentX + 18.0f * s < textRight && !parentDir.empty() && parentDir != baseName) {
              if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.0f);
              ImVec2 psz = ImGui::CalcTextSize(parentDir.c_str());
              ImVec4 pClip(parentX, fPos.y, textRight, fEnd.y);
              cdl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                           ImVec2(parentX, fcy - psz.y * 0.5f), colU32(pal.textMuted, 0.85f),
                           parentDir.c_str(), nullptr, 0.0f, &pClip);
              if (gFonts.regular) ImGui::PopFont();
            }

            ImGui::SetCursorScreenPos(ImVec2(fPos.x, fPos.y + pathRowH));
            ImGui::PopID();
          }

          if (removeFolderIdx >= 0) {
            host.recentFolders.erase(host.recentFolders.begin() + removeFolderIdx);
            historyDirty = true;
          }

          // Inline "Open Folder" input + optional folder-only subdir browser (triggered via host row '+')
          if (ui.pickerHost == host.name) {
            ImVec2 pPos = ImGui::GetCursorScreenPos();
            float px = pPos.x + childIndent;
            float pw = std::max(120.0f, childW - childIndent - 10.0f * s);
            float py = pPos.y + 3.0f * s;
            const float inpH = std::round(23.0f * s);

            ImGui::SetCursorScreenPos(ImVec2(px, py));
            ImGui::PushItemWidth(pw);
            if (gFonts.mono) ImGui::PushFont(gFonts.mono, 10.2f);
            const float inpPadY = std::max(0.0f, (inpH - ImGui::GetFontSize()) * 0.5f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f * s, inpPadY));
            if (ui.focusPickerNextFrame) {
              ImGui::SetKeyboardFocusHere();
              ui.focusPickerNextFrame = false;
            }
            PickerInputCbCtx cbCtx;
            cbCtx.ui = &ui;
            cbCtx.host = host.name;
            cbCtx.triggerCompleteHost = &triggerCompleteHost;
            cbCtx.triggerCompleteSplit = &triggerCompleteSplit;
            cbCtx.triggerCompleteOrig = &triggerCompleteOrig;
            ImGuiInputTextFlags inpFlags = ImGuiInputTextFlags_EnterReturnsTrue |
                                           ImGuiInputTextFlags_CallbackCompletion |
                                           ImGuiInputTextFlags_CallbackAlways |
                                           ImGuiInputTextFlags_CallbackEdit;
            bool enterOpen = ImGui::InputTextWithHint(
                "##picker_path", tr(StrId::RemotePathInputHint), ui.pickerPathBuf,
                sizeof(ui.pickerPathBuf), inpFlags, pickerPathInputCallback, &cbCtx);
            bool pickerActive = ImGui::IsItemActive();
            if (!pickerActive && ui.pendingApplyPickerText && !ui.focusPickerNextFrame) {
              ui.pendingApplyPickerText = false;
            }
            ImGui::PopStyleVar();
            if (gFonts.mono) ImGui::PopFont();
            ImGui::PopItemWidth();

            // Subtle inline spinning arc inside right edge of input while Tab completion queries SSH
            if (ui.activeCompleteTaskId != 0 && ui.completeRequestHost == host.name) {
              ImVec2 sc(px + pw - 10.0f * s, py + inpH * 0.5f - 1.0f);
              float sr = 3.8f * s;
              float a0 = static_cast<float>(ImGui::GetTime() * 5.6);
              cdl->PathClear();
              cdl->PathArcTo(sc, sr, a0, a0 + 4.1f, 16);
              cdl->PathStroke(colU32(pal.accent), ImDrawFlags_None, std::max(1.2f, 1.3f * s));
            }
            py += inpH + 4.0f * s;

            // Compact action buttons: [Browse] (subfolders only) | [Open] (open folder into Layers)
            const float bH = std::round(21.0f * s);
            const float halfW = std::floor((pw - 6.0f * s) * 0.5f);
            if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.5f);

            ImGui::SetCursorScreenPos(ImVec2(px, py));
            ImGui::PushStyleColor(ImGuiCol_Button, pal.surfaceRecessed);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.surfaceHover);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.surfacePressed);
            ImGui::PushStyleColor(ImGuiCol_Text, pal.textPrimary);
            std::string brLbl = std::string(tr(StrId::RemoteBrowseBtn)) + "##rem_br";
            if (ImGui::Button(brLbl.c_str(), ImVec2(halfW, bH))) {
              std::string p = trimCopy(ui.pickerPathBuf);
              if (p.empty()) p = "~";
              ui.completeMatches.clear();
              ui.completeCycleIdx = -1;
              triggerBrowseHost = host.name;
              triggerBrowsePath = p;
            }
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::PopStyleColor(4);

            ImGui::SetCursorScreenPos(ImVec2(px + halfW + 6.0f * s, py));
            ImGui::PushStyleColor(ImGuiCol_Button, pal.accent);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                                  lerpColor(pal.accent, ImVec4(1, 1, 1, 1), 0.12f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.accent);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
            std::string opLbl = std::string(tr(StrId::RemoteOpenBtn)) + "##rem_op";
            if (ImGui::Button(opLbl.c_str(), ImVec2(pw - halfW - 6.0f * s, bH)) || enterOpen) {
              std::string p = trimCopy(ui.pickerPathBuf);
              if (p.empty()) p = "~";
              clearPickerCompletionState(ui);
              triggerOpenHost = host.name;
              triggerOpenPath = p;
            }
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::PopStyleColor(4);
            if (gFonts.regular) ImGui::PopFont();

            py += bH + 5.0f * s;

            // Inline Tab-completion candidates (click to accept + keep typing, or press Tab to cycle)
            if (!ui.completeMatches.empty()) {
              const float subRowH = std::round(21.0f * s);
              const int maxShow = std::min(static_cast<int>(ui.completeMatches.size()), 16);
              int pickedCand = -1;
              for (int ci = 0; ci < maxShow; ++ci) {
                const std::string& cname = ui.completeMatches[ci];
                bool isCycled = (ci == ui.completeCycleIdx);
                ImGui::PushID(ci + 20000);
                ImVec2 sp0(px, py);
                ImVec2 sp1(px + pw, py + subRowH);
                ImGui::SetCursorScreenPos(sp0);
                if (ImGui::InvisibleButton("##tab_cand", ImVec2(pw, subRowH))) {
                  pickedCand = ci;
                }
                bool sh = ImGui::IsItemHovered();
                if (sh) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if (isCycled) {
                  cdl->AddRectFilled(sp0, sp1, colU32(pal.rowSelectedBg), 3.0f);
                  cdl->AddRectFilled(sp0, ImVec2(sp0.x + 2.0f, sp1.y), colU32(pal.accent));
                } else if (sh) {
                  cdl->AddRectFilled(sp0, sp1, colU32(pal.rowHoverBg), 3.0f);
                }
                drawVectorIcon(cdl, IconKind::OpenFolder,
                               ImVec2(px + 9.0f * s, py + subRowH * 0.5f), 9.5f * s,
                               colU32((sh || isCycled) ? pal.accent : pal.iconMuted));
                if (gFonts.mono) ImGui::PushFont(gFonts.mono, 10.0f);
                ImVec2 dsz = ImGui::CalcTextSize(cname.c_str());
                ImVec4 dClip(px + 19.0f * s, py, px + pw - 4.0f, py + subRowH);
                cdl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                             ImVec2(px + 19.0f * s, py + (subRowH - dsz.y) * 0.5f),
                             colU32((sh || isCycled) ? pal.textPrimary : pal.textSecondary),
                             cname.c_str(), nullptr, 0.0f, &dClip);
                if (gFonts.mono) ImGui::PopFont();
                py += subRowH;
                ImGui::PopID();
              }
              if (static_cast<int>(ui.completeMatches.size()) > maxShow) {
                char moreBuf[32];
                std::snprintf(moreBuf, sizeof(moreBuf), "+%d...",
                              static_cast<int>(ui.completeMatches.size()) - maxShow);
                if (gFonts.mono) ImGui::PushFont(gFonts.mono, 9.5f);
                cdl->AddText(ImVec2(px + 19.0f * s, py + 2.0f * s), colU32(pal.textMuted),
                             moreBuf);
                if (gFonts.mono) ImGui::PopFont();
                py += std::round(17.0f * s);
              }
              if (pickedCand >= 0) {
                std::string nextP =
                    joinRemotePath(ui.completeMatchesJoinBase, ui.completeMatches[pickedCand]) +
                    "/";
                std::strncpy(ui.pickerPathBuf, nextP.c_str(), sizeof(ui.pickerPathBuf) - 1);
                ui.pickerPathBuf[sizeof(ui.pickerPathBuf) - 1] = '\0';
                ui.pendingPickerText = nextP;
                ui.pendingApplyPickerText = true;
                ui.focusPickerNextFrame = true;
                ui.moveCursorToEndNextFrame = true;
                ui.completeMatches.clear();
                ui.completeCycleIdx = -1;
              }
            } else if (ui.browsingSubdirs) {
              const float subRowH = std::round(21.0f * s);
              // Up parent directory row
              ImVec2 upP0(px, py);
              ImVec2 upP1(px + pw, py + subRowH);
              ImGui::SetCursorScreenPos(upP0);
              if (ImGui::InvisibleButton("##sub_up", ImVec2(pw, subRowH))) {
                std::string par = remoteParentDir(ui.browseCurrentPath);
                std::strncpy(ui.pickerPathBuf, par.c_str(), sizeof(ui.pickerPathBuf) - 1);
                ui.pickerPathBuf[sizeof(ui.pickerPathBuf) - 1] = '\0';
                triggerBrowseHost = host.name;
                triggerBrowsePath = par;
              }
              if (ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                cdl->AddRectFilled(upP0, upP1, colU32(pal.rowHoverBg), 3.0f);
              }
              drawVectorIcon(cdl, IconKind::FolderUpMini,
                             ImVec2(px + 8.0f * s, py + subRowH * 0.5f), 9.5f * s,
                             colU32(pal.iconMuted));
              if (gFonts.mono) ImGui::PushFont(gFonts.mono, 10.0f);
              cdl->AddText(ImVec2(px + 18.0f * s, py + (subRowH - 11.0f * s) * 0.5f),
                           colU32(pal.textMuted), "..");
              if (gFonts.mono) ImGui::PopFont();
              py += subRowH;

              if (ui.browseSubdirs.empty()) {
                if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.0f);
                cdl->AddText(ImVec2(px + 6.0f * s, py + 3.0f * s), colU32(pal.textMuted),
                             tr(StrId::RemoteBrowseSubdirsEmpty));
                if (gFonts.regular) ImGui::PopFont();
                py += subRowH;
              } else {
                const int maxShow = std::min(static_cast<int>(ui.browseSubdirs.size()), 12);
                for (int si = 0; si < maxShow; ++si) {
                  const std::string& dname = ui.browseSubdirs[si];
                  ImGui::PushID(si + 10000);
                  ImVec2 sp0(px, py);
                  ImVec2 sp1(px + pw, py + subRowH);
                  ImGui::SetCursorScreenPos(sp0);
                  if (ImGui::InvisibleButton("##sub_dir", ImVec2(pw, subRowH))) {
                    std::string nextP = joinRemotePath(ui.browseCurrentPath, dname);
                    std::strncpy(ui.pickerPathBuf, nextP.c_str(), sizeof(ui.pickerPathBuf) - 1);
                    ui.pickerPathBuf[sizeof(ui.pickerPathBuf) - 1] = '\0';
                    triggerBrowseHost = host.name;
                    triggerBrowsePath = nextP;
                  }
                  bool sh = ImGui::IsItemHovered();
                  if (sh) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    cdl->AddRectFilled(sp0, sp1, colU32(pal.rowHoverBg), 3.0f);
                  }
                  drawVectorIcon(cdl, IconKind::OpenFolder,
                                 ImVec2(px + 8.0f * s, py + subRowH * 0.5f), 9.5f * s,
                                 colU32(sh ? pal.accent : pal.iconMuted));
                  if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.5f);
                  ImVec2 dsz = ImGui::CalcTextSize(dname.c_str());
                  ImVec4 dClip(px + 18.0f * s, py, px + pw - 4.0f, py + subRowH);
                  cdl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                               ImVec2(px + 18.0f * s, py + (subRowH - dsz.y) * 0.5f),
                               colU32(sh ? pal.textPrimary : pal.textSecondary), dname.c_str(),
                               nullptr, 0.0f, &dClip);
                  if (gFonts.regular) ImGui::PopFont();
                  py += subRowH;
                  ImGui::PopID();
                }
              }
            }
            ImGui::SetCursorScreenPos(ImVec2(pPos.x, py + 4.0f * s));
            ImGui::Dummy(ImVec2(0.0f, 0.0f));
          }

          // Crisp 1px vertical VS Code tree guide line along all children of this host
          float childrenEndY = ImGui::GetCursorScreenPos().y - 3.0f * s;
          if (childrenEndY > childrenStartY) {
            cdl->AddLine(ImVec2(rowPos.x + guideXOffset, childrenStartY),
                         ImVec2(rowPos.x + guideXOffset, childrenEndY), colU32(pal.divider), 1.0f);
          }
        }

        ImGui::PopID();
      }
      ImGui::Dummy(ImVec2(0.0f, 8.0f * s));
    }
  }
  ImGui::EndChild();

  if (removeHostIdx >= 0) {
    if (ui.pickerHost == ui.hosts[removeHostIdx].name) {
      ui.pickerHost.clear();
      ui.browsingSubdirs = false;
      clearPickerCompletionState(ui);
    }
    ui.hosts.erase(ui.hosts.begin() + removeHostIdx);
    historyDirty = true;
  }
  if (historyDirty && cbs.onSaveHistory) {
    cbs.onSaveHistory();
  }
  if (!triggerOpenHost.empty() && cbs.onOpenFolder) {
    cbs.onOpenFolder(triggerOpenHost, triggerOpenPath);
  } else if (!triggerBrowseHost.empty() && cbs.onBrowseSubdirs) {
    cbs.onBrowseSubdirs(triggerBrowseHost, triggerBrowsePath);
  } else if (!triggerCompleteHost.empty() && cbs.onCompletePath) {
    cbs.onCompletePath(triggerCompleteHost, triggerCompleteSplit, triggerCompleteOrig);
  }

  // ==================== BOTTOM STATUS / ERROR STRIP ====================
  if (footerH > 0.0f) {
    float fy = panelY + panelH - footerH;
    dl->AddLine(ImVec2(panelX + 1.0f, fy), ImVec2(panelX + panelW, fy), colU32(pal.divider), 1.0f);
    if (ui.listingInProgress) {
      if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.5f);
      const char* txt = tr(StrId::RemoteLoadingDir);
      ImVec2 tsz = ImGui::CalcTextSize(txt);
      dl->AddText(ImVec2(panelX + 12.0f * s, fy + (footerH - tsz.y) * 0.5f), colU32(pal.accent),
                  txt);
      if (gFonts.regular) ImGui::PopFont();
    } else if (!ui.lastError.empty()) {
      const float xBtn = std::round(18.0f * s);
      ImGui::SetCursorScreenPos(ImVec2(panelX + panelW - xBtn - 6.0f * s, fy + (footerH - xBtn) * 0.5f));
      if (iconButton("##dismiss_rem_err", IconKind::CloseX, xBtn, xBtn, 8.5f * s, pal)) {
        ui.lastError.clear();
      }
      if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.0f);
      ImVec4 eClip(panelX + 10.0f * s, fy + 2.0f, panelX + panelW - xBtn - 10.0f * s,
                   fy + footerH - 2.0f);
      dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                  ImVec2(panelX + 10.0f * s, fy + (footerH - 11.0f * s) * 0.5f),
                  colU32(pal.danger), ui.lastError.c_str(), nullptr, 0.0f, &eClip);
      if (gFonts.regular) ImGui::PopFont();
    }
  }
}

} // namespace vitro
