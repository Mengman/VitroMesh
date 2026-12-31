#include "i18n.h"

#include <array>
#include <cstdio>

#include "window_chrome.h"

namespace vitro {

namespace {

LanguagePref gLangPref = LanguagePref::Auto;
ResolvedLang gResolved = ResolvedLang::En;

struct BilingualEntry {
  const char* en;
  const char* zh;
};

// Ordered strictly to match StrId enum values
constexpr std::array<BilingualEntry, static_cast<size_t>(StrId::COUNT)> kStrings = {{
    // Top bar tooltips
    {"Open Files", "打开文件"},
    {"Open Folder", "打开文件夹"},
    {"Clear All Layers", "清空所有图层"},
    {"Reset Camera View", "重置相机视角"},
    {"Orthographic Projection (Click for Perspective)", "正交投影（点击切换为透视）"},
    {"Perspective Projection (Click for Orthographic)", "透视投影（点击切换为正交）"},
    {"Toggle Slice Plane", "开关剖切平面"},
    {"Save Viewport Screenshot (PNG)", "保存视口截图（PNG）"},
    {"Quick opacity for all visible layers", "快捷调整可见图层不透明度"},
    {"Settings", "设置"},
    {"Switch to Light Theme", "切换为浅色主题"},
    {"Switch to Dark Theme", "切换为深色主题"},
    {"Hide Layers Sidebar", "收起图层侧栏"},
    {"Show Layers Sidebar", "展开图层侧栏"},

    // Sidebar: Layers
    {"LAYERS", "图层"},
    {"Filter Layers", "筛选图层"},
    {"Filter layers...", "筛选图层..."},
    {"Hide All Layers", "隐藏所有图层"},
    {"Show All Layers", "显示所有图层"},
    {"No layers loaded.\nDrag & drop .stl, .ply, .obj, .off, or .xyz files here, or click Open in the toolbar.",
     "尚未加载图层。\n可将 .stl / .ply / .obj / .off / .xyz 文件或文件夹拖入窗口，或点击顶栏打开。"},
    {"Hide layer (Alt+Click: Solo)", "隐藏图层（Alt+点击：独显）"},
    {"Show layer (Alt+Click: Solo)", "显示图层（Alt+点击：独显）"},
    {"Remove Layer", "移除图层"},
    {"Solo Layer", "独显图层"},
    {"Toggle Wireframe", "开关线框"},

    // Sidebar: Properties
    {"PROPERTIES", "属性"},
    {"Select a layer to inspect its properties.", "请选择一个图层以查看和调整属性。"},
    {"Opacity", "不透明度"},
    {"Shading", "着色"},
    {"Smooth", "平滑"},
    {"Flat", "平面"},
    {"Color", "颜色"},
    {"Pick object color", "选择对象颜色"},
    {"Uniform", "纯色"},
    {"Vertex", "顶点"},
    {"Wireframe", "线框"},
    {"Drag to adjust wireframe edge width", "左右拖动调整线框粗细"},
    {"Back-Face", "背面"},
    {"Same", "一致"},
    {"Diff", "区分"},
    {"Cull", "剔除"},
    {"Radius", "粗细"},
    {"Apply to visible", "应用到可见图层"},
    {"Solo", "独显"},
    {"Remove", "移除"},

    // Viewport HUD & Toasts
    {"Drop .stl .ply .obj .off .xyz files or folders", "拖入 .stl / .ply / .obj / .off / .xyz 文件或文件夹"},
    {"Restored layer visibility", "已恢复图层可见性"},
    {"Cleared all layers", "已清空所有图层"},
    {"Orthographic projection", "已切换为正交投影"},
    {"Perspective projection", "已切换为透视投影"},
    {"Slice plane enabled", "已开启剖切平面"},
    {"Slice plane removed", "已关闭剖切平面"},
    {"Camera reset", "已重置相机视角"},
    {"No supported files (.stl/.ply/.obj/.off/.xyz/.pts) found", "未找到支持的模型文件（.stl/.ply/.obj/.off/.xyz/.pts）"},
    {"Failed to load file(s)", "文件加载失败"},
    {"This file has no vertex colors", "该文件不包含顶点颜色"},
    {"Settings reset to defaults", "已恢复全部默认设置"},

    // Settings Modal: Chrome & Navigation
    {"Search settings...", "搜索设置..."},
    {"Reset", "恢复默认"},
    {"Close Settings", "关闭设置"},
    {"Esc Close · Cmd+,", "Esc 关闭 · Cmd+,"},
    {"Esc Close · Ctrl+,", "Esc 关闭 · Ctrl+,"},
    {"No matching settings found.", "未找到匹配的设置项。"},
    {"Search Results", "搜索结果"},
    {"Matching preferences across all categories", "跨全部设置分类的实时筛选结果"},

    // Settings Categories
    {"General", "通用"},
    {"Viewport & Rendering", "视口与渲染"},
    {"Defaults & Loading", "默认与加载"},
    {"Shortcuts", "快捷键"},
    {"About", "关于"},

    // Category Subtitles
    {"Language, theme, and window startup preferences", "语言、主题与窗口启动偏好"},
    {"Transparency accuracy, camera navigation, and viewport overlays", "透明渲染精度、相机操控方式与视口信息叠层"},
    {"Initial appearance for newly loaded meshes, curves, and screenshots", "新加载模型、曲线点云的默认外观与截图选项"},
    {"Keyboard shortcuts for fast 3D inspection", "高频三维浏览与图层操作快捷键速查"},
    {"Minimalist, fast multi-mesh & point-cloud viewer", "克制、小巧、极速的多网格与点云查看器"},

    // General settings
    {"Language", "界面语言"},
    {"Follow system language by default; switches immediately", "默认跟随系统语言，切换后立即生效"},
    {"System", "跟随系统"},
    {"简体中文", "简体中文"},
    {"English", "English"},

    {"Appearance Theme", "外观主题"},
    {"Choose dark, light, or follow operating system appearance", "选择界面的深色、浅色或跟随系统外观"},
    {"Dark", "深色"},
    {"Light", "浅色"},

    {"Interface Scale", "界面缩放"},
    {"Scale all UI text and controls proportionally (85% - 130%)", "等比缩放所有界面字体与控件尺寸（85% - 130%），即时生效"},
    {"Decrease / increase UI scale (Double-click % to reset 100%)", "点击 −/+ 调整界面缩放（双击百分比恢复 100%）"},

    {"Auto-Reset Camera on Load", "加载时自动重置视角"},
    {"Automatically fit and center the camera after importing files", "导入新模型或点云后自动缩放并居中相机"},

    {"Expand Sidebar on Startup", "启动时默认展开图层栏"},
    {"Show the right-hand layers and properties sidebar when launching", "打开应用时显示右侧图层列表与属性面板"},

    {"Enable Remote SSH", "启用远程 SSH 浏览"},
    {"Show the right-edge Remote SSH tab to open folders via system OpenSSH", "在右侧边缘显示远程 SSH 切换栏，通过本机 OpenSSH 打开服务器文件夹"},

    {"Auto-Import Remote Folder", "自动导入远程文件夹模型"},
    {"Automatically download all meshes on open; when off, click layers to load", "打开远程文件夹时自动下载全部模型；关闭时仅列出文件，点击后按需下载"},

    // Remote SSH Explorer & Lazy Layers
    {"Layers", "图层"},
    {"Remote SSH", "远程 SSH"},
    {"REMOTE SSH", "远程 SSH"},
    {"Reload ~/.ssh/config", "重新读取 ~/.ssh/config"},
    {"Add SSH Host", "添加 SSH 主机"},
    {"user@host", "user@host"},
    {"Search hosts or folders...", "搜索主机或文件夹..."},
    {"Open Folder...", "打开文件夹..."},
    {"Open a remote folder on this host", "在此主机上打开远程文件夹"},
    {"Remove saved folder", "删除该路径记录"},
    {"Remove custom host", "移除自定义主机"},
    {"/path/to/folder (Tab complete · Enter)", "/远程路径（Tab 补全 · 回车打开）"},
    {"Browse", "浏览"},
    {"Open", "打开"},
    {"No hosts found in ~/.ssh/config.\nClick + above to add a host.", "未在 ~/.ssh/config 中找到主机。\n可点击上方 + 手动添加主机。"},
    {"Connecting...", "正在连接..."},
    {"Download & load all remote meshes in this folder", "下载并加载当前文件夹内所有未导入模型"},
    {"Refresh remote folder", "刷新当前远程文件夹"},
    {"Click to download and load from SSH", "点击从远程 SSH 下载并加载"},
    {"Cancel download", "取消下载"},
    {"No supported 3D files found in remote folder", "该远程文件夹下未找到支持的 3D 模型文件"},
    {"No subfolders", "无子文件夹"},

    // Viewport & Rendering settings
    {"Transparency Mode (OIT)", "透明渲染模式（OIT）"},
    {"Order-independent transparency accuracy for overlapping meshes", "多层半透明网格叠加时的透明混合精度"},
    {"Depth Peel", "深度剥离"},
    {"Fast", "快速"},
    {"Off", "关闭"},

    {"Depth Peel Layers", "深度剥离层数"},
    {"Translucent layers resolved per pixel (higher is more accurate)", "每像素解析的半透明层数（数值越高多层嵌套越精准）"},

    {"Ground Plane", "地面参考"},
    {"Reference grid or contact shadow beneath loaded models", "在模型下方显示参考网格或接触阴影"},
    {"None", "无"},
    {"Grid", "网格"},
    {"Shadow", "仅阴影"},

    {"Camera Navigation", "相机操控模式"},
    {"Orbit rotation behavior when dragging in the 3D viewport", "在三维视口中拖动旋转时的相机轨迹模式"},
    {"Turntable", "转盘"},
    {"Free", "自由"},
    {"Planar", "平面"},

    {"Up Axis", "世界上方向轴"},
    {"World vertical reference axis for orbit and ground plane", "相机旋转与参考地面的默认竖直向上轴"},

    {"Anti-Aliasing (SSAA)", "超采样抗锯齿（SSAA）"},
    {"Supersampling factor for sharper mesh edges and wireframes", "超采样倍率，2x 边缘更锐利但显存开销更高"},

    {"Show Viewport HUD", "显示视口状态信息"},
    {"Display bottom-left XYZ triad and mesh telemetry overlay", "显示左下角三维坐标轴与网格顶点/面数状态栏"},

    // Defaults & Loading settings
    {"Default Mesh Shading", "网格默认着色"},
    {"Initial shading mode applied to newly loaded surface meshes", "新导入三角网格默认使用的表面着色方式"},

    {"Default Back-Face Policy", "默认背面渲染"},
    {"How back-facing triangles are rendered on newly loaded meshes", "新导入网格背面三角形的默认显示策略"},

    {"Default Opacity", "新加载默认不透明度"},
    {"Initial opacity assigned to newly imported meshes and curves", "新导入网格、曲线与点云的初始不透明度"},

    {"Default Curve Radius", "曲线默认粗细"},
    {"Relative tube radius for newly loaded polyline / contour files", "新导入轮廓线 / 线段文件的默认相对管径"},

    {"Default Point Radius", "点云默认大小"},
    {"Relative point size for newly loaded point cloud files", "新导入点云文件的默认相对点半径"},

    {"Batch Opacity Scope", "顶栏快捷透明度范围"},
    {"Which layers are affected by the top bar 100% / 50% / 25% preset", "点击顶栏 100% / 50% / 25% 快捷按钮时作用的图层类型"},
    {"All Layers", "全部图层"},
    {"Meshes Only", "仅网格"},

    {"Include UI in Screenshots", "截图包含界面元素"},
    {"Capture toolbar and sidebar alongside the 3D viewport when saving PNG", "保存截图时是否包含顶栏与侧栏（关闭则仅导出纯净视口）"},

    // Shortcuts descriptions
    {"Open 3D files (multi-select)", "打开三维模型文件（支持多选）"},
    {"Filter layers by name", "按名称筛选图层"},
    {"Open Settings window", "打开设置窗口"},
    {"Scale UI larger / smaller / reset 100%", "放大 / 缩小 / 重置界面缩放（100%）"},
    {"Collapse or expand Layers sidebar", "收起或展开右侧图层栏"},
    {"Reset camera to fit all layers", "重置相机以完整显示所有图层"},
    {"Toggle Perspective / Orthographic projection", "切换透视 / 正交投影"},
    {"Toggle interactive Slice Plane", "开关交互式剖切平面"},
    {"Hide / show selected layer", "隐藏 / 显示当前选中图层"},
    {"Toggle wireframe on selected mesh", "开关当前选中网格的线框"},
    {"Solo / restore selected layer", "独显 / 恢复当前选中图层"},
    {"Select previous / next layer", "切换选中上一个 / 下一个图层"},
    {"Close Settings modal", "关闭设置弹窗"},

    // About tab
    {"Minimalist, fast native viewer for meshes, curves & point clouds", "克制、小巧、极速的原生网格、轮廓线与点云查看器"},
    {"Version", "版本"},
    {"Architecture", "架构"},
    {"Renderer", "渲染后端"},
    {"Tech Stack", "技术栈"},
    {"Repository", "开源仓库"},

    // macOS native app menu item
    {"Settings...", "设置..."},
}};

ResolvedLang resolvePreference(LanguagePref pref) {
  if (pref == LanguagePref::ZhCN) return ResolvedLang::ZhCN;
  if (pref == LanguagePref::En) return ResolvedLang::En;
  return isSystemSimplifiedChinese() ? ResolvedLang::ZhCN : ResolvedLang::En;
}

} // namespace

void setLanguagePref(LanguagePref pref) {
  gLangPref = pref;
  gResolved = resolvePreference(pref);
}

LanguagePref getLanguagePref() { return gLangPref; }

ResolvedLang getResolvedLang() { return gResolved; }

bool isChinese() { return gResolved == ResolvedLang::ZhCN; }

const char* tr(StrId id) { return trFor(id, gResolved); }

const char* trFor(StrId id, ResolvedLang lang) {
  size_t idx = static_cast<size_t>(id);
  if (idx >= kStrings.size()) return "";
  return (lang == ResolvedLang::ZhCN) ? kStrings[idx].zh : kStrings[idx].en;
}

std::string fmtLoadedFiles(size_t count, double ms) {
  char buf[128];
  if (isChinese()) {
    std::snprintf(buf, sizeof(buf), "已加载 %zu 个文件（%.0f ms）", count, ms);
  } else {
    std::snprintf(buf, sizeof(buf), "Loaded %zu file%s in %.0f ms", count,
                  count > 1 ? "s" : "", ms);
  }
  return buf;
}

std::string fmtOpacitySet(int pct) {
  char buf[96];
  if (isChinese()) {
    std::snprintf(buf, sizeof(buf), "不透明度已设为 %d%%", pct);
  } else {
    std::snprintf(buf, sizeof(buf), "Opacity set to %d%%", pct);
  }
  return buf;
}

std::string fmtRemovedItem(const std::string& name) {
  return (isChinese() ? "已移除 " : "Removed ") + name;
}

std::string fmtSoloItem(const std::string& name) {
  return (isChinese() ? "独显：" : "Solo: ") + name;
}

std::string fmtSavedFile(const std::string& filename) {
  return (isChinese() ? "已保存 " : "Saved ") + filename;
}

} // namespace vitro
