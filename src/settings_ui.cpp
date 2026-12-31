#include "settings_ui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "i18n.h"
#include "imgui.h"
#include "ui_icons.h"

namespace vitro {

namespace {

std::string toLowerUtf8(const char* s) {
  std::string out(s ? s : "");
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

bool containsCaseInsensitive(const std::string& hay, const std::string& needleLower) {
  if (needleLower.empty()) return true;
  return toLowerUtf8(hay.c_str()).find(needleLower) != std::string::npos;
}

bool matchesSettingQuery(const std::string& queryLower, StrId titleId, StrId descId,
                         const char* extraKeywords = nullptr) {
  if (queryLower.empty()) return true;
  if (containsCaseInsensitive(trFor(titleId, ResolvedLang::En), queryLower)) return true;
  if (containsCaseInsensitive(trFor(titleId, ResolvedLang::ZhCN), queryLower)) return true;
  if (containsCaseInsensitive(trFor(descId, ResolvedLang::En), queryLower)) return true;
  if (containsCaseInsensitive(trFor(descId, ResolvedLang::ZhCN), queryLower)) return true;
  if (extraKeywords && containsCaseInsensitive(extraKeywords, queryLower)) return true;
  return false;
}

// Draws a crisp single setting row: left (title + 1-line muted desc), right (aligned control),
// bottom 1px hairline divider. Zero card boxes; scales proportionally with getUiScale().
template <typename DrawControlFn>
void drawSettingRow(ImDrawList* dl, float rowX, float rowW, float s, const UiPalette& pal,
                    StrId titleId, StrId descId, float controlW, DrawControlFn&& drawControl,
                    bool drawBottomDivider = true) {
  const float rowH = std::round(54.0f * s);
  ImVec2 startPos = ImGui::GetCursorScreenPos();
  float y = startPos.y;

  const float textMaxW = std::max(100.0f * s, rowW - controlW - 20.0f * s);
  const char* titleTxt = tr(titleId);
  const char* descTxt = tr(descId);

  // Title (11.5px * FontScaleMain)
  if (gFonts.regular) ImGui::PushFont(gFonts.regular, 11.5f);
  ImVec2 titleSz = ImGui::CalcTextSize(titleTxt);
  float topPad = std::round(10.0f * s);
  ImVec4 titleClip(rowX, y, rowX + textMaxW, y + topPad + titleSz.y + 4.0f * s);
  dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(rowX, y + topPad),
              colU32(pal.textPrimary), titleTxt, nullptr, 0.0f, &titleClip);
  if (gFonts.regular) ImGui::PopFont();

  // Description (10.0px * FontScaleMain)
  if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.0f);
  float descY = y + topPad + titleSz.y + 3.5f * s;
  ImVec4 descClip(rowX, descY - 2.0f, rowX + textMaxW, y + rowH - 3.0f * s);
  dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(rowX, descY), colU32(pal.textMuted),
              descTxt, nullptr, 0.0f, &descClip);
  if (gFonts.regular) ImGui::PopFont();

  // Right-aligned control vertically centered in the row
  float ctrlX = rowX + rowW - controlW;
  drawControl(ctrlX, y, rowH);

  // Crisp 1px bottom hairline
  if (drawBottomDivider) {
    dl->AddLine(ImVec2(rowX, y + rowH - 0.5f), ImVec2(rowX + rowW, y + rowH - 0.5f),
                colU32(pal.divider, 0.85f), 1.0f);
  }

  ImGui::SetCursorScreenPos(ImVec2(rowX, y + rowH));
}

void drawSearchCategoryBanner(ImDrawList* dl, float rowX, float rowW, float s, const UiPalette& pal,
                              StrId catId) {
  ImVec2 pos = ImGui::GetCursorScreenPos();
  float h = std::round(24.0f * s);
  if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.0f);
  dl->AddText(ImVec2(rowX, pos.y + 7.0f * s), colU32(pal.accent), tr(catId));
  if (gFonts.regular) ImGui::PopFont();
  dl->AddLine(ImVec2(rowX, pos.y + h - 0.5f), ImVec2(rowX + rowW, pos.y + h - 0.5f),
              colU32(pal.divider, 0.65f), 1.0f);
  ImGui::SetCursorScreenPos(ImVec2(rowX, pos.y + h));
}

void drawKeycapBadge(ImDrawList* dl, float rightX, float centerY, float s, const char* keys,
                     const UiPalette& pal) {
  if (gFonts.mono) ImGui::PushFont(gFonts.mono, 10.0f);
  ImVec2 sz = ImGui::CalcTextSize(keys);
  float padX = 7.0f * s;
  float h = std::round(20.0f * s);
  float w = sz.x + padX * 2.0f;
  ImVec2 p0(rightX - w, centerY - h * 0.5f);
  ImVec2 p1(rightX, centerY + h * 0.5f);
  dl->AddRectFilled(p0, p1, colU32(pal.surfaceRecessed), 4.0f * s);
  dl->AddRect(p0, p1, colU32(pal.dividerStrong, 0.75f), 4.0f * s, 0, 1.0f);
  dl->AddText(ImVec2(p0.x + padX, centerY - sz.y * 0.5f), colU32(pal.textPrimary), keys);
  if (gFonts.mono) ImGui::PopFont();
}

void drawAboutInfoRow(ImDrawList* dl, float rowX, float rowW, float s, const UiPalette& pal,
                      const char* label, const char* value, bool monoVal = false) {
  const float rowH = std::round(34.0f * s);
  ImVec2 pos = ImGui::GetCursorScreenPos();
  if (gFonts.regular) ImGui::PushFont(gFonts.regular, 11.0f);
  ImVec2 lsz = ImGui::CalcTextSize(label);
  dl->AddText(ImVec2(rowX, pos.y + (rowH - lsz.y) * 0.5f), colU32(pal.textMuted), label);
  if (gFonts.regular) ImGui::PopFont();

  ImFont* vFont = (monoVal && gFonts.mono) ? gFonts.mono : gFonts.regular;
  float vSize = monoVal ? 10.5f : 11.0f;
  if (vFont) ImGui::PushFont(vFont, vSize);
  ImVec2 vsz = ImGui::CalcTextSize(value);
  dl->AddText(ImVec2(rowX + rowW - vsz.x, pos.y + (rowH - vsz.y) * 0.5f), colU32(pal.textPrimary),
              value);
  if (vFont) ImGui::PopFont();

  dl->AddLine(ImVec2(rowX, pos.y + rowH - 0.5f), ImVec2(rowX + rowW, pos.y + rowH - 0.5f),
              colU32(pal.divider, 0.8f), 1.0f);
  ImGui::SetCursorScreenPos(ImVec2(rowX, pos.y + rowH));
}

} // namespace

void drawSettingsModal(float winW, float winH, bool darkMode, const UiPalette& pal,
                       AppSettings& settings, SettingsUiState& uiState,
                       const SettingsUiCallbacks& cbs) {
  constexpr const char* kModalPopupId = "##VitroSettingsModal";

  if (uiState.isOpen && !ImGui::IsPopupOpen(kModalPopupId)) {
    ImGui::OpenPopup(kModalPopupId);
  }
  if (!uiState.isOpen && !ImGui::IsPopupOpen(kModalPopupId)) {
    return;
  }

  const float s = getUiScale();
  const float segH = std::round(22.0f * s);
  const float toggleW = std::round(30.0f * s);
  const float toggleH = std::round(16.0f * s);
  const float sliderH = std::round(18.0f * s);

  // Centered floating Settings Modal with FIXED 1.42:1 aspect ratio (680*s x 480*s).
  // Uses native ImGui BeginPopupModal so the entire background UI & 3D viewport are strictly
  // locked and dimmed; clicking outside the modal does NOT close it or pass through clicks.
  const float kTargetW = 680.0f * s;
  const float kTargetH = 480.0f * s;
  const float topBarSafe = std::max(46.0f, std::round(38.0f * s) + 12.0f);
  const float maxW = std::max(440.0f, winW - 48.0f);
  const float maxH = std::max(340.0f, winH - topBarSafe - 24.0f);
  float fit = std::min(1.0f, std::min(maxW / kTargetW, maxH / kTargetH));
  const float modalW = std::round(kTargetW * fit);
  const float modalH = std::round(kTargetH * fit);
  const float modalX = std::round((winW - modalW) * 0.5f);
  const float modalY = std::round(std::max(topBarSafe, (winH - modalH) * 0.5f + 6.0f));

  const float railW = std::round(174.0f * s * fit);
  const float paneX = modalX + railW;
  const float paneW = modalW - railW;
  const float headerH = std::round(54.0f * s);

  ImVec4 scrimCol = darkMode ? ImVec4(0.03f, 0.04f, 0.06f, 0.58f)
                             : ImVec4(0.06f, 0.08f, 0.12f, 0.34f);
  ImVec4 paneBg = darkMode ? ImVec4(25 / 255.0f, 28 / 255.0f, 34 / 255.0f, 1.0f) : pal.sidebarBg;

  ImGui::SetNextWindowPos(ImVec2(modalX, modalY), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(modalW, modalH), ImGuiCond_Always);
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, scrimCol);
  ImGui::PushStyleColor(ImGuiCol_PopupBg, paneBg);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, paneBg);
  ImGui::PushStyleColor(ImGuiCol_Border, pal.dividerStrong);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);

  ImGuiWindowFlags modalFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                                ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse |
                                ImGuiWindowFlags_NoSavedSettings;

  bool modalOpened = ImGui::BeginPopupModal(kModalPopupId, nullptr, modalFlags);
  if (modalOpened) {
    auto closeModal = [&]() {
      uiState.isOpen = false;
      uiState.searchBuf[0] = '\0';
      ImGui::CloseCurrentPopup();
    };

    if (!uiState.isOpen) {
      closeModal();
      ImGui::EndPopup();
      ImGui::PopStyleVar(3);
      ImGui::PopStyleColor(4);
      return;
    }

    // Keyboard close: Esc on all platforms + Cmd+W on macOS
    ImGuiIO& io = ImGui::GetIO();
    bool wantCloseKey = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
#if defined(__APPLE__)
    if (!io.WantTextInput && io.KeySuper && ImGui::IsKeyPressed(ImGuiKey_W, false)) {
      wantCloseKey = true;
    }
#endif
    if (wantCloseKey) {
      closeModal();
      ImGui::EndPopup();
      ImGui::PopStyleVar(3);
      ImGui::PopStyleColor(4);
      return;
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Left rail solid fill (rounded on left corners only)
    dl->AddRectFilled(ImVec2(modalX + 1.0f, modalY + 1.0f),
                      ImVec2(paneX, modalY + modalH - 1.0f), colU32(pal.topBarBg), 9.0f,
                      ImDrawFlags_RoundCornersLeft);
    // Crisp 1px vertical separator between left rail and right detail pane
    dl->AddLine(ImVec2(paneX + 0.5f, modalY), ImVec2(paneX + 0.5f, modalY + modalH),
                colU32(pal.divider), 1.0f);

    // ==================== LEFT NAVIGATION RAIL ====================
    const float railPad = std::round(12.0f * s);
    float railTopY = modalY + std::round(14.0f * s);

#if defined(__APPLE__)
    // macOS HIG native top-left window controls: active red Close traffic light (hover 'x')
    // + 2 subtle inactive utility dots (Settings modal does not minimize/fullscreen)
    {
      const float dotDia = std::round(11.5f * s);
      const float dotR = dotDia * 0.5f;
      const float dotGap = std::round(7.5f * s);
      const float dotsX0 = modalX + railPad + dotR;
      const float dotsCY = modalY + std::round(15.0f * s);

      // Hit area covering the red close dot
      ImGui::SetCursorScreenPos(ImVec2(dotsX0 - dotR - 2.0f, dotsCY - dotR - 2.0f));
      bool closeClicked =
          ImGui::InvisibleButton("##mac_settings_close", ImVec2(dotDia + 4.0f, dotDia + 4.0f));
      bool closeHov = ImGui::IsItemHovered();
      bool closeHeld = ImGui::IsItemActive();
      if (closeHov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

      // Subtle hover group check so all 3 traffic light dots feel authentic
      ImU32 redFill = closeHeld ? IM_COL32(204, 72, 65, 255) : IM_COL32(255, 95, 87, 255);
      ImU32 redBorder = IM_COL32(218, 66, 60, 210);
      dl->AddCircleFilled(ImVec2(dotsX0, dotsCY), dotR, redFill, 20);
      dl->AddCircle(ImVec2(dotsX0, dotsCY), dotR, redBorder, 20, 0.8f);
      if (closeHov || closeHeld) {
        float cr = dotR * 0.44f;
        ImU32 xCol = IM_COL32(78, 12, 10, 220);
        dl->AddLine(ImVec2(dotsX0 - cr, dotsCY - cr), ImVec2(dotsX0 + cr, dotsCY + cr), xCol,
                    1.3f);
        dl->AddLine(ImVec2(dotsX0 + cr, dotsCY - cr), ImVec2(dotsX0 - cr, dotsCY + cr), xCol,
                    1.3f);
      }

      // Inactive minimize & zoom dots (authentic macOS modal preferences window style)
      ImU32 inactiveFill = darkMode ? IM_COL32(62, 66, 76, 210) : IM_COL32(214, 218, 226, 230);
      ImU32 inactiveBorder = darkMode ? IM_COL32(84, 90, 102, 140) : IM_COL32(188, 194, 204, 180);
      for (int k = 1; k <= 2; ++k) {
        float cx = dotsX0 + k * (dotDia + dotGap);
        dl->AddCircleFilled(ImVec2(cx, dotsCY), dotR, inactiveFill, 20);
        dl->AddCircle(ImVec2(cx, dotsCY), dotR, inactiveBorder, 20, 0.7f);
      }

      showDelayedTooltip(tr(StrId::SettingsCloseTip), "Esc", pal);
      if (closeClicked) {
        closeModal();
        ImGui::EndPopup();
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor(4);
        return;
      }
      railTopY = modalY + std::round(32.0f * s);
    }
#endif

    const float searchW = railW - railPad * 2.0f;
    const float searchH = std::round(25.0f * s);
    ImVec2 searchP0(modalX + railPad, railTopY);
    ImVec2 searchP1(searchP0.x + searchW, searchP0.y + searchH);

    // Recessed search box background
    dl->AddRectFilled(searchP0, searchP1, colU32(pal.surfaceRecessed), 5.0f);
    drawVectorIcon(dl, IconKind::Search,
                   ImVec2(searchP0.x + 12.0f * s, searchP0.y + searchH * 0.5f), 10.5f * s,
                   colU32(pal.iconMuted));

    if (gFonts.regular) ImGui::PushFont(gFonts.regular, 11.0f);
    const float searchPadY = std::max(0.0f, (searchH - ImGui::GetFontSize()) * 0.5f);
    ImGui::SetCursorScreenPos(ImVec2(searchP0.x + 22.0f * s, searchP0.y));
    ImGui::PushItemWidth(searchW - 26.0f * s);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f, searchPadY));
    if (uiState.focusSearchNextFrame) {
      ImGui::SetKeyboardFocusHere();
      uiState.focusSearchNextFrame = false;
    }
    ImGui::InputTextWithHint("##settings_search", tr(StrId::SettingsSearchHint), uiState.searchBuf,
                             sizeof(uiState.searchBuf));
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    if (gFonts.regular) ImGui::PopFont();
    ImGui::PopItemWidth();

    // 5 pure-text category rows (ZERO icons in front, compact height)
    const StrId catIds[5] = {StrId::CatGeneral, StrId::CatViewport, StrId::CatDefaults,
                             StrId::CatShortcuts, StrId::CatAbout};
    const bool isSearching = (uiState.searchBuf[0] != '\0');
    float navY = searchP1.y + std::round(12.0f * s);
    const float navRowH = std::round(26.0f * s);

    if (gFonts.regular) ImGui::PushFont(gFonts.regular, 11.5f);
    for (int i = 0; i < 5; ++i) {
      ImVec2 p0(modalX + 8.0f * s, navY);
      ImVec2 p1(paneX - 8.0f * s, navY + navRowH);
      ImGui::SetCursorScreenPos(p0);
      ImGui::PushID(i);
      bool clicked = ImGui::InvisibleButton("##nav_cat", ImVec2(p1.x - p0.x, navRowH));
      bool hovered = ImGui::IsItemHovered();
      if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      if (clicked) {
        uiState.activeCategory = i;
        uiState.searchBuf[0] = '\0';
      }
      bool selected = (!isSearching && uiState.activeCategory == i);
      if (selected) {
        dl->AddRectFilled(p0, p1, colU32(pal.rowSelectedBg), 5.0f);
        dl->AddRectFilled(ImVec2(p0.x, p0.y + 4.0f * s), ImVec2(p0.x + 2.0f, p1.y - 4.0f * s),
                          colU32(pal.accent), 1.0f);
      } else if (hovered) {
        dl->AddRectFilled(p0, p1, colU32(pal.rowHoverBg), 5.0f);
      }

      const char* lbl = tr(catIds[i]);
      ImVec2 lsz = ImGui::CalcTextSize(lbl);
      ImVec4 txtCol = selected ? pal.textPrimary : (hovered ? pal.textPrimary : pal.textSecondary);
      dl->AddText(ImVec2(p0.x + 12.0f * s, p0.y + (navRowH - lsz.y) * 0.5f), colU32(txtCol), lbl);
      ImGui::PopID();
      navY += navRowH + 2.0f * s;
    }
    if (gFonts.regular) ImGui::PopFont();

    // Subtle footer shortcut hint at bottom-left of rail
    if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.0f);
#if defined(__APPLE__)
    const char* footerHint = tr(StrId::SettingsFooterMac);
#else
    const char* footerHint = tr(StrId::SettingsFooterWin);
#endif
    ImVec2 fsz = ImGui::CalcTextSize(footerHint);
    dl->AddText(ImVec2(modalX + railPad, modalY + modalH - fsz.y - 11.0f * s),
                colU32(pal.textMuted, 0.85f), footerHint);
    if (gFonts.regular) ImGui::PopFont();

    // ==================== RIGHT DETAIL PANE HEADER ====================
    const float padX = std::round(22.0f * s);
    const StrId subIds[5] = {StrId::SubGeneral, StrId::SubViewport, StrId::SubDefaults,
                             StrId::SubShortcuts, StrId::SubAbout};
    const char* hdrTitle =
        isSearching ? tr(StrId::SettingsSearchTitle) : tr(catIds[uiState.activeCategory]);
    const char* hdrSub =
        isSearching ? tr(StrId::SettingsSearchSubtitle) : tr(subIds[uiState.activeCategory]);

    if (gFonts.regular) ImGui::PushFont(gFonts.regular, 13.5f);
    ImVec2 htsz = ImGui::CalcTextSize(hdrTitle);
    dl->AddText(ImVec2(paneX + padX, modalY + 12.0f * s), colU32(pal.textPrimary), hdrTitle);
    if (gFonts.regular) ImGui::PopFont();

    if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.0f);
    dl->AddText(ImVec2(paneX + padX, modalY + 12.0f * s + htsz.y + 3.0f * s),
                colU32(pal.textMuted), hdrSub);
    if (gFonts.regular) ImGui::PopFont();

    // Header right actions:
    // - macOS: top-left traffic light closes modal, so top-right has ONLY Reset
    // - Windows/Linux: top-right has Reset + native right-aligned X close button (danger hover)
    const float closeSz = std::round(22.0f * s);
    const float headerBtnY = modalY + (headerH - closeSz) * 0.5f;
    float resetRightEdge = modalX + modalW - padX;

#if !defined(__APPLE__)
    const float closeXPos = modalX + modalW - closeSz - 12.0f * s;
    ImGui::SetCursorScreenPos(ImVec2(closeXPos, headerBtnY));
    if (iconButton("##settings_close", IconKind::CloseX, closeSz, closeSz, 10.0f * s, pal, false,
                   true, tr(StrId::SettingsCloseTip), "Esc")) {
      closeModal();
    }
    resetRightEdge = closeXPos - 8.0f * s;
#endif

    if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.5f);
    const char* resetLbl = tr(StrId::SettingsReset);
    ImVec2 rsz = ImGui::CalcTextSize(resetLbl);
    float resetW = std::max(48.0f * s, rsz.x + 16.0f * s);
    float resetX = resetRightEdge - resetW;
    ImGui::SetCursorScreenPos(ImVec2(resetX, headerBtnY));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.surfaceHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.surfacePressed);
    ImGui::PushStyleColor(ImGuiCol_Border, pal.dividerStrong);
    ImGui::PushStyleColor(ImGuiCol_Text, pal.textSecondary);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    if (ImGui::Button("##settings_reset_btn", ImVec2(resetW, closeSz))) {
      if (cbs.onResetAll) cbs.onResetAll();
    }
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImVec2 rmin = ImGui::GetItemRectMin();
    dl->AddText(ImVec2(rmin.x + (resetW - rsz.x) * 0.5f, rmin.y + (closeSz - rsz.y) * 0.5f),
                colU32(ImGui::IsItemHovered() ? pal.textPrimary : pal.textSecondary), resetLbl);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(5);
    if (gFonts.regular) ImGui::PopFont();

    // Crisp 1px header bottom divider
    dl->AddLine(ImVec2(paneX + 1.0f, modalY + headerH - 0.5f),
                ImVec2(modalX + modalW - 1.0f, modalY + headerH - 0.5f), colU32(pal.divider), 1.0f);

    // ==================== SCROLLABLE CONTENT PANE ====================
    ImGui::SetCursorScreenPos(ImVec2(paneX + 1.0f, modalY + headerH));
    float scrollH = std::max(80.0f, modalH - headerH - 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    if (ImGui::BeginChild("##SettingsScroll", ImVec2(paneW - 2.0f, scrollH), false)) {
      ImDrawList* cdl = ImGui::GetWindowDrawList();
      const float availW = ImGui::GetContentRegionAvail().x;
      ImGui::SetCursorPos(ImVec2(padX, 4.0f * s));
      const float rowX = ImGui::GetCursorScreenPos().x;
      const float rowW = std::max(240.0f, availW - padX * 2.0f - 4.0f * s);

      std::string qLower = toLowerUtf8(uiState.searchBuf);
      int matchCount = 0;

      // ---------- GENERAL SECTION ----------
      bool showGeneral = (!isSearching && uiState.activeCategory == 0) || isSearching;
      if (showGeneral) {
        bool mLang = matchesSettingQuery(qLower, StrId::SetLanguageTitle, StrId::SetLanguageDesc,
                                         "language zh english chinese 语言 中文 英文");
        bool mTheme = matchesSettingQuery(qLower, StrId::SetThemeTitle, StrId::SetThemeDesc,
                                          "theme dark light system 主题 深色 浅色");
        bool mScale = matchesSettingQuery(qLower, StrId::SetUiScaleTitle, StrId::SetUiScaleDesc,
                                          "font size scale zoom ui 字体 大小 缩放 比例");
        bool mCam = matchesSettingQuery(qLower, StrId::SetAutoResetCamTitle,
                                        StrId::SetAutoResetCamDesc, "camera reset auto 相机 视角");
        bool mSide = matchesSettingQuery(qLower, StrId::SetDefaultSidebarTitle,
                                         StrId::SetDefaultSidebarDesc, "sidebar layers 侧栏 图层");
        bool mRem = matchesSettingQuery(qLower, StrId::SetEnableRemoteTitle,
                                        StrId::SetEnableRemoteDesc, "ssh remote server 远程 服务器");
        bool mAutoRem =
            settings.enableRemoteSsh &&
            matchesSettingQuery(qLower, StrId::SetAutoImportRemoteTitle,
                                StrId::SetAutoImportRemoteDesc, "ssh remote auto import 远程 自动 导入");
        if (isSearching && (mLang || mTheme || mScale || mCam || mSide || mRem || mAutoRem)) {
          drawSearchCategoryBanner(cdl, rowX, rowW, s, pal, StrId::CatGeneral);
        }

        if (mLang) {
          matchCount++;
          const float w = std::round(184.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetLanguageTitle, StrId::SetLanguageDesc,
                         w, [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - segH) * 0.5f));
                           if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.5f);
                           int idx = static_cast<int>(settings.language);
                           const char* opts[3] = {tr(StrId::OptFollowSystem), tr(StrId::OptZhCN),
                                                  tr(StrId::OptEnglish)};
                           if (segmentedControl("##set_lang", &idx, opts, 3, w, segH, pal,
                                                darkMode)) {
                             settings.language = static_cast<LanguagePref>(idx);
                             if (cbs.onLanguageChanged) cbs.onLanguageChanged();
                           }
                           if (gFonts.regular) ImGui::PopFont();
                         });
        }

        if (mTheme) {
          matchCount++;
          const float w = std::round(166.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetThemeTitle, StrId::SetThemeDesc, w,
                         [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - segH) * 0.5f));
                           if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.5f);
                           int idx = static_cast<int>(settings.theme);
                           const char* opts[3] = {tr(StrId::OptFollowSystem), tr(StrId::OptDark),
                                                  tr(StrId::OptLight)};
                           if (segmentedControl("##set_theme", &idx, opts, 3, w, segH, pal,
                                                darkMode)) {
                             settings.theme = static_cast<ThemePref>(idx);
                             if (cbs.onThemeChanged) cbs.onThemeChanged();
                           }
                           if (gFonts.regular) ImGui::PopFont();
                         });
        }

        if (mScale) {
          matchCount++;
          const float w = std::round(118.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetUiScaleTitle, StrId::SetUiScaleDesc, w,
                         [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - segH) * 0.5f));
                           if (scaleStepperControl("##set_uiscale", &settings.uiScale, 0.85f, 1.30f,
                                                   0.05f, w, segH, pal, darkMode,
                                                   tr(StrId::UiScaleStepperTip))) {
                             if (cbs.onUiScaleChanged) cbs.onUiScaleChanged();
                           }
                         });
        }

        if (mCam) {
          matchCount++;
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetAutoResetCamTitle,
                         StrId::SetAutoResetCamDesc, toggleW + 4.0f,
                         [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx + 2.0f, y + (rh - toggleH) * 0.5f));
                           if (macToggleSwitch("##set_autoreset", &settings.autoResetCameraOnLoad,
                                               pal)) {
                             if (cbs.onDefaultsChanged) cbs.onDefaultsChanged();
                           }
                         });
        }

        if (mSide) {
          matchCount++;
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetDefaultSidebarTitle,
                         StrId::SetDefaultSidebarDesc, toggleW + 4.0f,
                         [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx + 2.0f, y + (rh - toggleH) * 0.5f));
                           if (macToggleSwitch("##set_defsidebar", &settings.defaultSidebarOpen,
                                               pal)) {
                             if (cbs.onDefaultsChanged) cbs.onDefaultsChanged();
                           }
                         });
        }

        if (mRem) {
          matchCount++;
          drawSettingRow(
              cdl, rowX, rowW, s, pal, StrId::SetEnableRemoteTitle, StrId::SetEnableRemoteDesc,
              toggleW + 4.0f,
              [&](float cx, float y, float rh) {
                ImGui::SetCursorScreenPos(ImVec2(cx + 2.0f, y + (rh - toggleH) * 0.5f));
                if (macToggleSwitch("##set_enableremote", &settings.enableRemoteSsh, pal)) {
                  if (cbs.onDefaultsChanged) cbs.onDefaultsChanged();
                }
              },
              mAutoRem || isSearching);
        }

        if (mAutoRem) {
          matchCount++;
          drawSettingRow(
              cdl, rowX, rowW, s, pal, StrId::SetAutoImportRemoteTitle,
              StrId::SetAutoImportRemoteDesc, toggleW + 4.0f,
              [&](float cx, float y, float rh) {
                ImGui::SetCursorScreenPos(ImVec2(cx + 2.0f, y + (rh - toggleH) * 0.5f));
                if (macToggleSwitch("##set_autoremote", &settings.autoImportRemoteFolder, pal)) {
                  if (cbs.onDefaultsChanged) cbs.onDefaultsChanged();
                }
              },
              isSearching);
        }
      }

      // ---------- VIEWPORT & RENDERING SECTION ----------
      bool showViewport = (!isSearching && uiState.activeCategory == 1) || isSearching;
      if (showViewport) {
        bool mOit = matchesSettingQuery(qLower, StrId::SetOitModeTitle, StrId::SetOitModeDesc,
                                        "oit transparency depth peel pretty simple 透明 深度剥离");
        bool mPeel = (settings.oitMode == 0) &&
                     matchesSettingQuery(qLower, StrId::SetPeelLayersTitle,
                                         StrId::SetPeelLayersDesc, "peel layers passes 层数");
        bool mGp = matchesSettingQuery(qLower, StrId::SetGroundPlaneTitle,
                                       StrId::SetGroundPlaneDesc,
                                       "ground plane grid shadow 地面 网格 阴影");
        bool mNav = matchesSettingQuery(qLower, StrId::SetNavStyleTitle, StrId::SetNavStyleDesc,
                                        "camera orbit turntable free planar 相机 转盘 自由");
        bool mUp = matchesSettingQuery(qLower, StrId::SetUpAxisTitle, StrId::SetUpAxisDesc,
                                       "up axis y z 坐标轴 上方向");
        bool mSsaa = matchesSettingQuery(qLower, StrId::SetSsaaTitle, StrId::SetSsaaDesc,
                                         "ssaa antialiasing msaa 抗锯齿 超采样");
        bool mHud = matchesSettingQuery(qLower, StrId::SetShowHudTitle, StrId::SetShowHudDesc,
                                        "hud triad fps overlay 坐标轴 状态栏");
        if (isSearching && (mOit || mPeel || mGp || mNav || mUp || mSsaa || mHud)) {
          drawSearchCategoryBanner(cdl, rowX, rowW, s, pal, StrId::CatViewport);
        }

        if (mOit) {
          matchCount++;
          const float w = std::round(172.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetOitModeTitle, StrId::SetOitModeDesc, w,
                         [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - segH) * 0.5f));
                           if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.5f);
                           const char* opts[3] = {tr(StrId::OptDepthPeel), tr(StrId::OptFast),
                                                  tr(StrId::OptOff)};
                           if (segmentedControl("##set_oit", &settings.oitMode, opts, 3, w, segH,
                                                pal, darkMode)) {
                             if (cbs.onRenderSettingsChanged) cbs.onRenderSettingsChanged();
                           }
                           if (gFonts.regular) ImGui::PopFont();
                         });
        }

        if (mPeel) {
          matchCount++;
          const float w = std::round(168.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetPeelLayersTitle,
                         StrId::SetPeelLayersDesc, w, [&](float cx, float y, float rh) {
                           float valF = static_cast<float>(settings.depthPeelLayers);
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - sliderH) * 0.5f));
                           if (thinSlider("##set_peel", &valF, 2.0f, 24.0f, w - 34.0f * s, pal)) {
                             int next = static_cast<int>(std::round(valF));
                             if (next != settings.depthPeelLayers) {
                               settings.depthPeelLayers = next;
                               if (cbs.onRenderSettingsChanged) cbs.onRenderSettingsChanged();
                             }
                           }
                           char buf[16];
                           std::snprintf(buf, sizeof(buf), "%d", settings.depthPeelLayers);
                           if (gFonts.mono) ImGui::PushFont(gFonts.mono, 10.5f);
                           ImVec2 sz = ImGui::CalcTextSize(buf);
                           cdl->AddText(ImVec2(cx + w - sz.x, y + (rh - sz.y) * 0.5f),
                                        colU32(pal.textPrimary), buf);
                           if (gFonts.mono) ImGui::PopFont();
                         });
        }

        if (mGp) {
          matchCount++;
          const float w = std::round(164.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetGroundPlaneTitle,
                         StrId::SetGroundPlaneDesc, w, [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - segH) * 0.5f));
                           if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.5f);
                           const char* opts[3] = {tr(StrId::OptNone), tr(StrId::OptGrid),
                                                  tr(StrId::OptShadow)};
                           if (segmentedControl("##set_gp", &settings.groundPlaneMode, opts, 3, w,
                                                segH, pal, darkMode)) {
                             if (cbs.onRenderSettingsChanged) cbs.onRenderSettingsChanged();
                           }
                           if (gFonts.regular) ImGui::PopFont();
                         });
        }

        if (mNav) {
          matchCount++;
          const float w = std::round(168.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetNavStyleTitle, StrId::SetNavStyleDesc,
                         w, [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - segH) * 0.5f));
                           if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.5f);
                           const char* opts[3] = {tr(StrId::OptTurntable), tr(StrId::OptFree),
                                                  tr(StrId::OptPlanar)};
                           if (segmentedControl("##set_nav", &settings.navStyle, opts, 3, w, segH,
                                                pal, darkMode)) {
                             if (cbs.onRenderSettingsChanged) cbs.onRenderSettingsChanged();
                           }
                           if (gFonts.regular) ImGui::PopFont();
                         });
        }

        if (mUp) {
          matchCount++;
          const float w = std::round(148.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetUpAxisTitle, StrId::SetUpAxisDesc, w,
                         [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - segH) * 0.5f));
                           if (gFonts.mono) ImGui::PushFont(gFonts.mono, 10.5f);
                           const char* opts[4] = {"+Y", "+Z", "-Y", "-Z"};
                           if (segmentedControl("##set_up", &settings.upAxis, opts, 4, w, segH, pal,
                                                darkMode)) {
                             if (cbs.onRenderSettingsChanged) cbs.onRenderSettingsChanged();
                           }
                           if (gFonts.mono) ImGui::PopFont();
                         });
        }

        if (mSsaa) {
          matchCount++;
          const float w = std::round(88.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetSsaaTitle, StrId::SetSsaaDesc, w,
                         [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - segH) * 0.5f));
                           if (gFonts.mono) ImGui::PushFont(gFonts.mono, 10.5f);
                           int idx = (settings.ssaaFactor >= 2) ? 1 : 0;
                           const char* opts[2] = {"1x", "2x"};
                           if (segmentedControl("##set_ssaa", &idx, opts, 2, w, segH, pal,
                                                darkMode)) {
                             settings.ssaaFactor = (idx == 1) ? 2 : 1;
                             if (cbs.onRenderSettingsChanged) cbs.onRenderSettingsChanged();
                           }
                           if (gFonts.mono) ImGui::PopFont();
                         });
        }

        if (mHud) {
          matchCount++;
          drawSettingRow(
              cdl, rowX, rowW, s, pal, StrId::SetShowHudTitle, StrId::SetShowHudDesc,
              toggleW + 4.0f,
              [&](float cx, float y, float rh) {
                ImGui::SetCursorScreenPos(ImVec2(cx + 2.0f, y + (rh - toggleH) * 0.5f));
                if (macToggleSwitch("##set_hud", &settings.showViewportHud, pal)) {
                  if (cbs.onRenderSettingsChanged) cbs.onRenderSettingsChanged();
                }
              },
              isSearching);
        }
      }

      // ---------- DEFAULTS & LOADING SECTION ----------
      bool showDefaults = (!isSearching && uiState.activeCategory == 2) || isSearching;
      if (showDefaults) {
        bool mSh = matchesSettingQuery(qLower, StrId::SetDefShadingTitle, StrId::SetDefShadingDesc,
                                       "shading smooth flat 着色 平滑 平面");
        bool mBf = matchesSettingQuery(qLower, StrId::SetDefBackFaceTitle,
                                       StrId::SetDefBackFaceDesc, "backface cull 背面 剔除");
        bool mOp = matchesSettingQuery(qLower, StrId::SetDefOpacityTitle, StrId::SetDefOpacityDesc,
                                       "opacity default transparency 默认 不透明度");
        bool mCr = matchesSettingQuery(qLower, StrId::SetDefCurveRadTitle,
                                       StrId::SetDefCurveRadDesc, "curve radius line 曲线 粗细");
        bool mPr = matchesSettingQuery(qLower, StrId::SetDefPointRadTitle,
                                       StrId::SetDefPointRadDesc, "point cloud radius 点云 大小");
        bool mBs = matchesSettingQuery(qLower, StrId::SetBatchScopeTitle, StrId::SetBatchScopeDesc,
                                       "batch opacity meshes scope 批量 透明度");
        bool mSc = matchesSettingQuery(qLower, StrId::SetScreenshotUiTitle,
                                       StrId::SetScreenshotUiDesc, "screenshot png ui 截图");
        if (isSearching && (mSh || mBf || mOp || mCr || mPr || mBs || mSc)) {
          drawSearchCategoryBanner(cdl, rowX, rowW, s, pal, StrId::CatDefaults);
        }

        if (mSh) {
          matchCount++;
          const float w = std::round(124.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetDefShadingTitle,
                         StrId::SetDefShadingDesc, w, [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - segH) * 0.5f));
                           if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.5f);
                           const char* opts[2] = {tr(StrId::PropSmooth), tr(StrId::PropFlat)};
                           if (segmentedControl("##set_defsh", &settings.defaultShading, opts, 2, w,
                                                segH, pal, darkMode)) {
                             if (cbs.onDefaultsChanged) cbs.onDefaultsChanged();
                           }
                           if (gFonts.regular) ImGui::PopFont();
                         });
        }

        if (mBf) {
          matchCount++;
          const float w = std::round(152.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetDefBackFaceTitle,
                         StrId::SetDefBackFaceDesc, w, [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - segH) * 0.5f));
                           if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.5f);
                           const char* opts[3] = {tr(StrId::PropSame), tr(StrId::PropDiff),
                                                  tr(StrId::PropCull)};
                           if (segmentedControl("##set_defbf", &settings.defaultBackFace, opts, 3,
                                                w, segH, pal, darkMode)) {
                             if (cbs.onDefaultsChanged) cbs.onDefaultsChanged();
                           }
                           if (gFonts.regular) ImGui::PopFont();
                         });
        }

        if (mOp) {
          matchCount++;
          const float w = std::round(168.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetDefOpacityTitle,
                         StrId::SetDefOpacityDesc, w, [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - sliderH) * 0.5f));
                           if (thinSlider("##set_defop", &settings.defaultOpacity, 0.1f, 1.0f,
                                          w - 40.0f * s, pal)) {
                             if (cbs.onDefaultsChanged) cbs.onDefaultsChanged();
                           }
                           char buf[16];
                           std::snprintf(
                               buf, sizeof(buf), "%d%%",
                               static_cast<int>(std::round(settings.defaultOpacity * 100.0f)));
                           if (gFonts.mono) ImGui::PushFont(gFonts.mono, 10.5f);
                           ImVec2 sz = ImGui::CalcTextSize(buf);
                           cdl->AddText(ImVec2(cx + w - sz.x, y + (rh - sz.y) * 0.5f),
                                        colU32(pal.textPrimary), buf);
                           if (gFonts.mono) ImGui::PopFont();
                         });
        }

        if (mCr) {
          matchCount++;
          const float w = std::round(168.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetDefCurveRadTitle,
                         StrId::SetDefCurveRadDesc, w, [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - sliderH) * 0.5f));
                           if (thinSlider("##set_defcr", &settings.defaultCurveRadius, 0.0002f,
                                          0.03f, w - 50.0f * s, pal, true)) {
                             if (cbs.onDefaultsChanged) cbs.onDefaultsChanged();
                           }
                           char buf[16];
                           std::snprintf(buf, sizeof(buf), "%.4f", settings.defaultCurveRadius);
                           if (gFonts.mono) ImGui::PushFont(gFonts.mono, 10.0f);
                           ImVec2 sz = ImGui::CalcTextSize(buf);
                           cdl->AddText(ImVec2(cx + w - sz.x, y + (rh - sz.y) * 0.5f),
                                        colU32(pal.textPrimary), buf);
                           if (gFonts.mono) ImGui::PopFont();
                         });
        }

        if (mPr) {
          matchCount++;
          const float w = std::round(168.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetDefPointRadTitle,
                         StrId::SetDefPointRadDesc, w, [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - sliderH) * 0.5f));
                           if (thinSlider("##set_defpr", &settings.defaultPointRadius, 0.0003f,
                                          0.05f, w - 50.0f * s, pal, true)) {
                             if (cbs.onDefaultsChanged) cbs.onDefaultsChanged();
                           }
                           char buf[16];
                           std::snprintf(buf, sizeof(buf), "%.4f", settings.defaultPointRadius);
                           if (gFonts.mono) ImGui::PushFont(gFonts.mono, 10.0f);
                           ImVec2 sz = ImGui::CalcTextSize(buf);
                           cdl->AddText(ImVec2(cx + w - sz.x, y + (rh - sz.y) * 0.5f),
                                        colU32(pal.textPrimary), buf);
                           if (gFonts.mono) ImGui::PopFont();
                         });
        }

        if (mBs) {
          matchCount++;
          const float w = std::round(156.0f * s);
          drawSettingRow(cdl, rowX, rowW, s, pal, StrId::SetBatchScopeTitle,
                         StrId::SetBatchScopeDesc, w, [&](float cx, float y, float rh) {
                           ImGui::SetCursorScreenPos(ImVec2(cx, y + (rh - segH) * 0.5f));
                           if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.5f);
                           int idx = settings.batchMeshesOnly ? 1 : 0;
                           const char* opts[2] = {tr(StrId::OptAllLayers),
                                                  tr(StrId::OptMeshesOnly)};
                           if (segmentedControl("##set_bscope", &idx, opts, 2, w, segH, pal,
                                                darkMode)) {
                             settings.batchMeshesOnly = (idx == 1);
                             if (cbs.onDefaultsChanged) cbs.onDefaultsChanged();
                           }
                           if (gFonts.regular) ImGui::PopFont();
                         });
        }

        if (mSc) {
          matchCount++;
          drawSettingRow(
              cdl, rowX, rowW, s, pal, StrId::SetScreenshotUiTitle, StrId::SetScreenshotUiDesc,
              toggleW + 4.0f,
              [&](float cx, float y, float rh) {
                ImGui::SetCursorScreenPos(ImVec2(cx + 2.0f, y + (rh - toggleH) * 0.5f));
                if (macToggleSwitch("##set_shotui", &settings.screenshotIncludeUI, pal)) {
                  if (cbs.onDefaultsChanged) cbs.onDefaultsChanged();
                }
              },
              isSearching);
        }
      }

      // ---------- SHORTCUTS SECTION ----------
      bool showShortcuts = (!isSearching && uiState.activeCategory == 3) || isSearching;
      if (showShortcuts) {
        struct ScRow {
          StrId desc;
          const char* macKey;
          const char* winKey;
        };
        const ScRow rows[] = {
            {StrId::ScOpenFiles, "Cmd + O", "Ctrl + O"},
            {StrId::ScFilterLayers, "Cmd + F", "Ctrl + F"},
            {StrId::ScOpenSettings, "Cmd + ,", "Ctrl + ,"},
            {StrId::ScZoomUiScale, "Cmd + / - / 0", "Ctrl + / - / 0"},
            {StrId::ScToggleSidebar, "Tab", "Tab"},
            {StrId::ScResetCamera, "R", "R"},
            {StrId::ScToggleProjection, "O", "O"},
            {StrId::ScToggleSlice, "X", "X"},
            {StrId::ScToggleVisibility, "H", "H"},
            {StrId::ScToggleWireframe, "W", "W"},
            {StrId::ScSoloLayer, "S", "S"},
            {StrId::ScPrevNextLayer, "Up / Down", "Up / Down"},
            {StrId::ScCloseModal, "Esc / Cmd + W", "Esc"},
        };
        bool bannerDrawn = false;
        const float scRowH = std::round(34.0f * s);
        for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {
#if defined(__APPLE__)
          const char* keyStr = rows[i].macKey;
#else
          const char* keyStr = rows[i].winKey;
#endif
          if (isSearching && !matchesSettingQuery(qLower, rows[i].desc, rows[i].desc, keyStr)) {
            continue;
          }
          if (isSearching && !bannerDrawn) {
            drawSearchCategoryBanner(cdl, rowX, rowW, s, pal, StrId::CatShortcuts);
            bannerDrawn = true;
          }
          matchCount++;
          ImVec2 p = ImGui::GetCursorScreenPos();
          if (gFonts.regular) ImGui::PushFont(gFonts.regular, 11.0f);
          const char* descTxt = tr(rows[i].desc);
          ImVec2 dsz = ImGui::CalcTextSize(descTxt);
          cdl->AddText(ImVec2(rowX, p.y + (scRowH - dsz.y) * 0.5f), colU32(pal.textPrimary),
                       descTxt);
          if (gFonts.regular) ImGui::PopFont();

          drawKeycapBadge(cdl, rowX + rowW, p.y + scRowH * 0.5f, s, keyStr, pal);

          cdl->AddLine(ImVec2(rowX, p.y + scRowH - 0.5f),
                       ImVec2(rowX + rowW, p.y + scRowH - 0.5f), colU32(pal.divider, 0.75f), 1.0f);
          ImGui::SetCursorScreenPos(ImVec2(rowX, p.y + scRowH));
        }
      }

      // ---------- ABOUT SECTION ----------
      if (!isSearching && uiState.activeCategory == 4) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (gFonts.regular) ImGui::PushFont(gFonts.regular, 16.0f);
        cdl->AddText(ImVec2(rowX, p.y + 14.0f * s), colU32(pal.textPrimary), "VitroMesh");
        if (gFonts.regular) ImGui::PopFont();

        if (gFonts.regular) ImGui::PushFont(gFonts.regular, 10.5f);
        cdl->AddText(ImVec2(rowX, p.y + 38.0f * s), colU32(pal.textMuted),
                     tr(StrId::AboutTagline));
        if (gFonts.regular) ImGui::PopFont();

        cdl->AddLine(ImVec2(rowX, p.y + 62.0f * s), ImVec2(rowX + rowW, p.y + 62.0f * s),
                     colU32(pal.divider, 0.85f), 1.0f);
        ImGui::SetCursorScreenPos(ImVec2(rowX, p.y + 66.0f * s));

#ifndef VITROMESH_VERSION
#define VITROMESH_VERSION "0.2.0"
#endif
        drawAboutInfoRow(cdl, rowX, rowW, s, pal, tr(StrId::AboutVersionLabel), VITROMESH_VERSION,
                         true);
#if defined(__APPLE__) && (defined(__arm64__) || defined(__aarch64__))
        const char* archStr = "macOS · Apple Silicon (arm64)";
#elif defined(__APPLE__)
        const char* archStr = "macOS · x86_64";
#elif defined(_WIN32)
        const char* archStr = "Windows · x86_64 (amd64)";
#else
        const char* archStr = "Linux · Native";
#endif
        drawAboutInfoRow(cdl, rowX, rowW, s, pal, tr(StrId::AboutArchLabel), archStr, true);
        drawAboutInfoRow(cdl, rowX, rowW, s, pal, tr(StrId::AboutRendererLabel),
                         "OpenGL 3.3+ / Polyscope 2.7", true);
        drawAboutInfoRow(cdl, rowX, rowW, s, pal, tr(StrId::AboutStackLabel),
                         "C++17 · Polyscope · Dear ImGui · GLFW", false);
        drawAboutInfoRow(cdl, rowX, rowW, s, pal, tr(StrId::AboutRepoLabel),
                         "github.com/Mengman/VitroMesh", true);
      }

      if (isSearching && matchCount == 0) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (gFonts.regular) ImGui::PushFont(gFonts.regular, 11.0f);
        cdl->AddText(ImVec2(rowX, p.y + 18.0f * s), colU32(pal.textMuted),
                     tr(StrId::SettingsNoMatches));
        if (gFonts.regular) ImGui::PopFont();
      }

      // Bottom breathing padding inside scroll area
      ImGui::Dummy(ImVec2(1.0f, 14.0f * s));
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::EndPopup();
  }

  ImGui::PopStyleVar(3);
  ImGui::PopStyleColor(4);
}

} // namespace vitro
