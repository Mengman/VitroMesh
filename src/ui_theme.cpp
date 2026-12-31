#include "ui_theme.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <tuple>

#include "polyscope/options.h"
#include "polyscope/view.h"
#include "window_chrome.h"

namespace polyscope {
namespace render {
unsigned int getCousineRegularCompressedSize();
const unsigned int* getCousineRegularCompressedData();
unsigned int getLatoRegularCompressedSize();
const unsigned int* getLatoRegularCompressedData();
} // namespace render
} // namespace polyscope

namespace vitro {

UiFonts gFonts;

namespace {

std::unordered_map<ImGuiID, float> gAnimMap;
float gEffectiveUiScale = kUiScaleBaseline;

ImVec4 rgba(int r, int g, int b, float a = 1.0f) {
  return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a);
}

const UiPalette kDarkPalette = {
    // Chrome & surfaces (Linear / Figma / Blender 4.x obsidian-slate)
    rgba(21, 23, 28, 1.0f),   // topBarBg        #15171C
    rgba(22, 24, 29, 1.0f),   // sidebarBg       #16181D
    rgba(22, 24, 29, 1.0f),   // sidebarHeaderBg #16181D
    rgba(28, 31, 38, 0.98f),  // popupBg         #1C1F26
    rgba(255, 255, 255, 0.08f), // divider
    rgba(255, 255, 255, 0.14f), // dividerStrong

    // Recessed / interactive fills
    rgba(32, 35, 43, 1.0f),   // surfaceRecessed #20232B
    rgba(50, 55, 67, 1.0f),   // surfaceRaised   #323743
    rgba(255, 255, 255, 0.07f), // surfaceHover
    rgba(255, 255, 255, 0.12f), // surfacePressed
    rgba(255, 255, 255, 0.04f), // rowHoverBg
    rgba(35, 42, 58, 1.0f),   // rowSelectedBg   #232A3A

    // Typography & icons
    rgba(232, 235, 242, 1.0f), // textPrimary     #E8EBF2
    rgba(166, 173, 188, 1.0f), // textSecondary   #A6ADBC
    rgba(116, 124, 142, 1.0f), // textMuted       #747C8E
    rgba(182, 190, 206, 1.0f), // iconDefault     #B6BECE
    rgba(242, 245, 250, 1.0f), // iconHovered     #F2F5FA
    rgba(128, 136, 152, 1.0f), // iconMuted       #808898
    rgba(82, 89, 104, 0.65f),  // iconHidden

    // Accents (Klein crystal indigo-blue)
    rgba(91, 124, 250, 1.0f),  // accent          #5B7CFA
    rgba(91, 124, 250, 0.18f), // accentSoft
    rgba(91, 124, 250, 0.34f), // accentFill
    rgba(235, 98, 102, 1.0f),  // danger
    rgba(235, 98, 102, 0.16f), // dangerHoverBg

    // 3D Viewport (linear RGB; Polyscope applies ~2.2 gamma when tonemapping)
    {0.0075f, 0.0090f, 0.0135f, 1.0f}, // renders as deep calm #151820 dark studio
    rgba(210, 218, 232, 0.78f),        // hudText
    rgba(26, 30, 40, 0.94f),           // toastBg
    rgba(238, 242, 248, 0.96f),        // toastText
};

const UiPalette kLightPalette = {
    // Chrome & surfaces (Apple HIG / Figma Light)
    rgba(245, 246, 248, 1.0f), // topBarBg        #F5F6F8
    rgba(255, 255, 255, 1.0f), // sidebarBg       #FFFFFF
    rgba(249, 250, 252, 1.0f), // sidebarHeaderBg #F9FAFC
    rgba(255, 255, 255, 0.98f), // popupBg
    rgba(0, 0, 0, 0.09f),      // divider
    rgba(0, 0, 0, 0.15f),      // dividerStrong

    // Recessed / interactive fills
    rgba(236, 238, 242, 1.0f), // surfaceRecessed #ECEEF2
    rgba(255, 255, 255, 1.0f), // surfaceRaised   #FFFFFF
    rgba(0, 0, 0, 0.055f),     // surfaceHover
    rgba(0, 0, 0, 0.10f),      // surfacePressed
    rgba(0, 0, 0, 0.032f),     // rowHoverBg
    rgba(232, 240, 254, 1.0f), // rowSelectedBg   #E8F0FE

    // Typography & icons
    rgba(24, 27, 34, 1.0f),    // textPrimary     #181B22
    rgba(88, 96, 112, 1.0f),   // textSecondary   #586070
    rgba(130, 138, 154, 1.0f), // textMuted       #828A9A
    rgba(72, 80, 96, 1.0f),    // iconDefault     #485060
    rgba(20, 24, 32, 1.0f),    // iconHovered     #141820
    rgba(128, 136, 152, 1.0f), // iconMuted       #808898
    rgba(160, 168, 182, 0.65f), // iconHidden

    // Accents (Klein crystal sapphire-indigo)
    rgba(59, 102, 245, 1.0f),  // accent          #3B66F5
    rgba(59, 102, 245, 0.14f), // accentSoft
    rgba(59, 102, 245, 0.22f), // accentFill
    rgba(218, 66, 72, 1.0f),   // danger
    rgba(218, 66, 72, 0.12f),  // dangerHoverBg

    // 3D Viewport (linear RGB; renders as rich deep slate-navy #1B2336)
    {0.0115f, 0.0175f, 0.0365f, 1.0f},
    rgba(222, 230, 244, 0.82f),        // hudText
    rgba(24, 30, 44, 0.92f),           // toastBg
    rgba(244, 247, 252, 0.96f),        // toastText
};

// Low-saturation architectural/ceramic mesh palette (distinguishable in 3D without neon glare)
const std::vector<std::array<float, 3>> kCeramicPalette = {
    {0.34f, 0.66f, 0.84f}, // misty sapphire-cyan
    {0.84f, 0.54f, 0.44f}, // warm matte terracotta/coral
    {0.42f, 0.72f, 0.58f}, // sage jade
    {0.58f, 0.54f, 0.80f}, // twilight indigo-violet
    {0.78f, 0.68f, 0.42f}, // warm sand ochre
    {0.36f, 0.68f, 0.70f}, // slate sea-teal
    {0.76f, 0.48f, 0.60f}, // dusty rose
    {0.60f, 0.72f, 0.44f}, // muted olive
    {0.50f, 0.60f, 0.76f}, // steel slate-blue
    {0.74f, 0.60f, 0.50f}, // warm sandstone
};

} // namespace

const UiPalette& getPalette(bool darkMode) { return darkMode ? kDarkPalette : kLightPalette; }

const std::vector<std::array<float, 3>>& getCeramicMeshPalette() { return kCeramicPalette; }

float getUiScale() { return gEffectiveUiScale; }

void applyTheme(bool darkMode, float uiScale) {
  const float nominal = std::clamp(uiScale, 0.85f, 1.30f);
  gEffectiveUiScale = nominal * kUiScaleBaseline;
  const UiPalette& p = getPalette(darkMode);
  ImGuiStyle& s = ImGui::GetStyle();
  s = ImGuiStyle();

  s.WindowPadding = ImVec2(0.0f, 0.0f);
  s.FramePadding = ImVec2(6.0f, 3.0f);
  s.CellPadding = ImVec2(4.0f, 2.0f);
  s.ItemSpacing = ImVec2(6.0f, 4.0f);
  s.ItemInnerSpacing = ImVec2(4.0f, 4.0f);
  s.ScrollbarSize = 8.0f;
  s.GrabMinSize = 8.0f;

  s.WindowBorderSize = 0.0f;
  s.ChildBorderSize = 0.0f;
  s.PopupBorderSize = 1.0f;
  s.FrameBorderSize = 0.0f;

  s.WindowRounding = 0.0f;
  s.ChildRounding = 0.0f;
  s.FrameRounding = 4.0f;
  s.PopupRounding = 6.0f;
  s.ScrollbarRounding = 4.0f;
  s.GrabRounding = 4.0f;
  s.TabRounding = 4.0f;

  const float baseScale = (polyscope::options::uiScale > 0.1f) ? polyscope::options::uiScale : 1.0f;
  const float effScale = baseScale * gEffectiveUiScale;
  s.ScaleAllSizes(effScale);
  s.FontScaleMain = effScale;

  ImVec4* c = s.Colors;
  c[ImGuiCol_Text] = p.textPrimary;
  c[ImGuiCol_TextDisabled] = p.textMuted;
  c[ImGuiCol_WindowBg] = p.sidebarBg;
  c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_PopupBg] = p.popupBg;
  c[ImGuiCol_Border] = p.dividerStrong;
  c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_FrameBg] = p.surfaceRecessed;
  c[ImGuiCol_FrameBgHovered] = lerpColor(p.surfaceRecessed, p.textPrimary, 0.06f);
  c[ImGuiCol_FrameBgActive] = lerpColor(p.surfaceRecessed, p.accent, 0.18f);
  c[ImGuiCol_TitleBg] = p.topBarBg;
  c[ImGuiCol_TitleBgActive] = p.topBarBg;
  c[ImGuiCol_MenuBarBg] = p.topBarBg;
  c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_ScrollbarGrab] = ImVec4(p.textMuted.x, p.textMuted.y, p.textMuted.z, 0.30f);
  c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(p.textMuted.x, p.textMuted.y, p.textMuted.z, 0.55f);
  c[ImGuiCol_ScrollbarGrabActive] = ImVec4(p.textMuted.x, p.textMuted.y, p.textMuted.z, 0.75f);
  c[ImGuiCol_CheckMark] = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
  c[ImGuiCol_SliderGrab] = p.accent;
  c[ImGuiCol_SliderGrabActive] = p.accent;
  c[ImGuiCol_Button] = p.surfaceRecessed;
  c[ImGuiCol_ButtonHovered] = p.surfaceHover;
  c[ImGuiCol_ButtonActive] = p.surfacePressed;
  c[ImGuiCol_Header] = p.rowSelectedBg;
  c[ImGuiCol_HeaderHovered] = p.rowHoverBg;
  c[ImGuiCol_HeaderActive] = p.rowSelectedBg;
  c[ImGuiCol_Separator] = p.divider;
  c[ImGuiCol_SeparatorHovered] = p.accent;
  c[ImGuiCol_SeparatorActive] = p.accent;
  c[ImGuiCol_TextSelectedBg] = p.accentSoft;

  polyscope::view::bgColor = p.viewportBg;
}

std::tuple<ImFont*, ImFont*> loadVitroFonts(ImFontAtlas* atlas) {
  ImFontConfig cfg;
  cfg.OversampleH = 2;
  cfg.OversampleV = 2;

  int cjkFontIdx = 0;
  std::string cjkFontPath = findSystemCjkFontPath(&cjkFontIdx);

  ImFont* regular = atlas->AddFontFromMemoryCompressedTTF(
      polyscope::render::getLatoRegularCompressedData(),
      polyscope::render::getLatoRegularCompressedSize(), 13.0f, &cfg);

  if (!cjkFontPath.empty()) {
    ImFontConfig cjkCfg;
    cjkCfg.MergeMode = true;
    cjkCfg.FontNo = cjkFontIdx;
    cjkCfg.OversampleH = 2;
    cjkCfg.OversampleV = 2;
    cjkCfg.GlyphOffset = ImVec2(0.0f, -0.75f);
    atlas->AddFontFromFileTTF(cjkFontPath.c_str(), 13.0f, &cjkCfg);
  }

  ImFont* mono = atlas->AddFontFromMemoryCompressedTTF(
      polyscope::render::getCousineRegularCompressedData(),
      polyscope::render::getCousineRegularCompressedSize(), 11.5f, &cfg);

  if (!cjkFontPath.empty()) {
    ImFontConfig cjkMonoCfg;
    cjkMonoCfg.MergeMode = true;
    cjkMonoCfg.FontNo = cjkFontIdx;
    cjkMonoCfg.OversampleH = 2;
    cjkMonoCfg.OversampleV = 2;
    cjkMonoCfg.GlyphOffset = ImVec2(0.0f, -0.65f);
    atlas->AddFontFromFileTTF(cjkFontPath.c_str(), 11.5f, &cjkMonoCfg);
  }

  gFonts.regular = regular;
  gFonts.mono = mono;
  return {regular, mono};
}

float smoothAnim(ImGuiID id, float target, float speed) {
  float dt = ImGui::GetIO().DeltaTime;
  if (dt <= 0.0f || dt > 0.25f) dt = 1.0f / 60.0f;
  auto it = gAnimMap.find(id);
  if (it == gAnimMap.end()) {
    gAnimMap[id] = target;
    return target;
  }
  float cur = it->second;
  float alpha = 1.0f - std::exp(-dt * speed);
  cur += (target - cur) * alpha;
  if (std::fabs(target - cur) < 0.002f) cur = target;
  it->second = cur;
  return cur;
}

ImVec4 lerpColor(const ImVec4& a, const ImVec4& b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t,
                a.w + (b.w - a.w) * t);
}

ImU32 colU32(const ImVec4& c, float alphaMul) {
  return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, std::clamp(c.w * alphaMul, 0.0f, 1.0f)));
}

} // namespace vitro
