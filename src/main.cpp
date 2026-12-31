#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <unordered_set>
#include <vector>

#include "imgui.h"
#include "polyscope/curve_network.h"
#include "polyscope/point_cloud.h"
#include "polyscope/polyscope.h"
#include "polyscope/slice_plane.h"
#include "polyscope/surface_mesh.h"
#include "polyscope/view.h"

#include "file_dialog.h"
#include "mesh_io.h"

namespace fs = std::filesystem;

namespace {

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
  std::array<float, 3> color = {0.25f, 0.55f, 0.85f};
  bool wireframe = false;
  bool smoothShade = true;
  float radius = 0.0025f; // relative radius for curves / point clouds
  bool hasVertexColors = false;
  bool showVertexColors = false;
};

// Pleasant distinct color palette for multi-object inspection
const std::vector<std::array<float, 3>> kPalette = {
    {0.22f, 0.56f, 0.86f}, // steel blue
    {0.90f, 0.45f, 0.28f}, // coral orange
    {0.28f, 0.74f, 0.52f}, // jade green
    {0.82f, 0.64f, 0.20f}, // warm gold
    {0.64f, 0.44f, 0.84f}, // soft purple
    {0.22f, 0.72f, 0.78f}, // teal
    {0.86f, 0.36f, 0.56f}, // rose
    {0.58f, 0.76f, 0.28f}, // olive lime
    {0.80f, 0.52f, 0.36f}, // terracotta
    {0.44f, 0.56f, 0.90f}, // periwinkle
};

struct ViewerState {
  std::vector<SceneEntry> items;
  size_t colorCursor = 0;
  bool autoResetCameraOnLoad = true;
  float defaultOpacity = 1.0f;
  std::string statusMessage =
      "Drop .stl/.ply/.obj/.off/.xyz files (meshes, curves, or points) or folders here.";
  bool statusIsError = false;
};

ViewerState gState;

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

void applyTransparencyModeIfNeeded() {
  bool anyTransparent = false;
  for (const auto& item : gState.items) {
    if (item.visible && item.opacity < 0.999f) {
      anyTransparent = true;
      break;
    }
  }
  if (anyTransparent && polyscope::options::transparencyMode == polyscope::TransparencyMode::None) {
    polyscope::options::transparencyMode = polyscope::TransparencyMode::Pretty;
  }
}

void loadPaths(const std::vector<std::string>& rawPaths) {
  std::vector<std::string> filesToLoad;
  for (const auto& p : rawPaths) {
    auto collected = collectMeshFiles(p);
    filesToLoad.insert(filesToLoad.end(), collected.begin(), collected.end());
  }

  if (filesToLoad.empty()) {
    gState.statusMessage = "No supported files (.stl/.ply/.obj/.off/.xyz/.pts) found.";
    gState.statusIsError = true;
    return;
  }

  bool wasEmpty = gState.items.empty();
  size_t loadedCount = 0;
  std::string lastErr;

  for (const auto& path : filesToLoad) {
    MeshData data;
    std::string err;
    if (!loadMeshFile(path, data, err)) {
      lastErr = err;
      std::cerr << "[VitroMesh] " << err << std::endl;
      continue;
    }

    std::string baseName = fs::u8path(path).filename().u8string();
    std::string uniqueName = makeUniqueName(baseName);

    const auto col = kPalette[gState.colorCursor % kPalette.size()];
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
    entry.opacity = gState.defaultOpacity;
    entry.color = col;
    entry.hasVertexColors = data.hasVertexColors;

    if (data.kind == GeometryKind::SurfaceMesh) {
      auto* psMesh = polyscope::registerSurfaceMesh(uniqueName, data.vertices, data.faces);
      psMesh->setSurfaceColor({col[0], col[1], col[2]});
      psMesh->setTransparency(gState.defaultOpacity);
      psMesh->setShadeStyle(polyscope::MeshShadeStyle::Smooth);
      psMesh->setEdgeWidth(0.0);
      if (data.hasVertexColors) {
        auto* q = psMesh->addVertexColorQuantity("vertex_colors", data.vertexColors);
        q->setEnabled(true);
        entry.showVertexColors = true;
      }
      entry.mesh = psMesh;
      entry.structure = psMesh;
    } else if (data.kind == GeometryKind::CurveNetwork) {
      auto* psCurve = polyscope::registerCurveNetwork(uniqueName, data.vertices, data.edges);
      entry.radius = 0.002f;
      psCurve->setColor({col[0], col[1], col[2]});
      psCurve->setRadius(entry.radius, true);
      psCurve->setTransparency(gState.defaultOpacity);
      if (data.hasVertexColors) {
        auto* q = psCurve->addNodeColorQuantity("vertex_colors", data.vertexColors);
        q->setEnabled(true);
        entry.showVertexColors = true;
      }
      entry.curve = psCurve;
      entry.structure = psCurve;
    } else {
      auto* psCloud = polyscope::registerPointCloud(uniqueName, data.vertices);
      entry.radius = 0.0035f;
      psCloud->setPointColor({col[0], col[1], col[2]});
      psCloud->setPointRadius(entry.radius, true);
      psCloud->setTransparency(gState.defaultOpacity);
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

  if (loadedCount > 0) {
    applyTransparencyModeIfNeeded();
    if (wasEmpty || gState.autoResetCameraOnLoad) {
      polyscope::view::resetCameraToHomeView();
    }
    gState.statusMessage = "Loaded " + std::to_string(loadedCount) + " object(s). Total: " +
                           std::to_string(gState.items.size());
    gState.statusIsError = false;
  } else {
    gState.statusMessage = lastErr.empty() ? "Failed to load file(s)." : lastErr;
    gState.statusIsError = true;
  }
}

void setAllOpacity(float val) {
  for (auto& item : gState.items) {
    item.opacity = val;
    if (item.structure) item.structure->setTransparency(val);
  }
  applyTransparencyModeIfNeeded();
}

void setMeshOnlyOpacity(float val) {
  for (auto& item : gState.items) {
    if (item.kind == GeometryKind::SurfaceMesh) {
      item.opacity = val;
      if (item.structure) item.structure->setTransparency(val);
    }
  }
  applyTransparencyModeIfNeeded();
}

void buildMeshManagerUI() {
  // Top action toolbar
  if (ImGui::Button("Open Files...")) {
    auto files = openMeshFilesDialog();
    if (!files.empty()) {
      loadPaths(files);
    }
  }
  ImGui::SameLine();
  if (ImGui::Button("Open Folder...")) {
    auto folder = openFolderDialog();
    if (!folder.empty()) {
      loadPaths({folder});
    }
  }
  ImGui::SameLine();
  if (ImGui::Button("Reset View")) {
    polyscope::view::resetCameraToHomeView();
  }

  if (ImGui::Button("Show All")) {
    for (auto& item : gState.items) {
      item.visible = true;
      if (item.structure) item.structure->setEnabled(true);
    }
  }
  ImGui::SameLine();
  if (ImGui::Button("Hide All")) {
    for (auto& item : gState.items) {
      item.visible = false;
      if (item.structure) item.structure->setEnabled(false);
    }
  }
  ImGui::SameLine();
  if (ImGui::Button("Slice Plane")) {
    polyscope::addSceneSlicePlane();
  }
  ImGui::SameLine();
  if (ImGui::Button("Clear All")) {
    for (auto& item : gState.items) {
      if (item.structure) polyscope::removeStructure(item.structure, false);
    }
    gState.items.clear();
    gState.statusMessage = "Cleared all objects.";
    gState.statusIsError = false;
  }

  // Global transparency quick controls
  ImGui::Separator();
  ImGui::TextUnformatted("All Opacity:");
  ImGui::SameLine();
  if (ImGui::SmallButton("100%##all")) setAllOpacity(1.0f);
  ImGui::SameLine();
  if (ImGui::SmallButton("70%##all")) setAllOpacity(0.7f);
  ImGui::SameLine();
  if (ImGui::SmallButton("45%##all")) setAllOpacity(0.45f);
  ImGui::SameLine();
  if (ImGui::SmallButton("20%##all")) setAllOpacity(0.2f);

  ImGui::TextUnformatted("Meshes Only:");
  ImGui::SameLine();
  if (ImGui::SmallButton("100%##m")) setMeshOnlyOpacity(1.0f);
  ImGui::SameLine();
  if (ImGui::SmallButton("50%##m")) setMeshOnlyOpacity(0.5f);
  ImGui::SameLine();
  if (ImGui::SmallButton("25%##m")) setMeshOnlyOpacity(0.25f);

  // Transparency rendering quality settings
  if (ImGui::TreeNode("Transparency & View Options")) {
    int modeIdx = static_cast<int>(polyscope::options::transparencyMode);
    const char* modeItems[] = {"None", "Simple (Fast)", "Pretty (Depth Peeling)"};
    if (ImGui::Combo("OIT Mode", &modeIdx, modeItems, 3)) {
      polyscope::options::transparencyMode = static_cast<polyscope::TransparencyMode>(modeIdx);
    }
    if (polyscope::options::transparencyMode == polyscope::TransparencyMode::Pretty) {
      int passes = polyscope::options::transparencyRenderPasses;
      if (ImGui::SliderInt("Peel Passes", &passes, 2, 24)) {
        polyscope::options::transparencyRenderPasses = passes;
      }
    }
    ImGui::Checkbox("Auto-reset camera on load", &gState.autoResetCameraOnLoad);
    ImGui::TreePop();
  }

  ImGui::Separator();

  // Status line
  if (gState.statusIsError) {
    ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "%s", gState.statusMessage.c_str());
  } else {
    ImGui::TextDisabled("%s", gState.statusMessage.c_str());
  }

  ImGui::Separator();

  if (gState.items.empty()) {
    ImGui::Spacing();
    ImGui::TextWrapped(
        "No objects loaded.\n\n"
        "Drag & drop .stl, .ply, .obj, .off, .xyz, or .pts files (or folders) here.\n"
        "Supports surface meshes, pure curve/line contours, and point clouds in one viewport.");
    return;
  }

  ImGui::Text("Loaded Objects (%zu)", gState.items.size());
  ImGui::Spacing();

  int removeIndex = -1;

  for (size_t i = 0; i < gState.items.size(); ++i) {
    auto& item = gState.items[i];
    ImGui::PushID(static_cast<int>(i));

    // Row 1: Visibility checkbox + color swatch + type badge + name
    if (ImGui::Checkbox("##vis", &item.visible)) {
      if (item.structure) item.structure->setEnabled(item.visible);
    }
    ImGui::SameLine();

    if (ImGui::ColorEdit3("##col", item.color.data(),
                          ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) {
      glm::vec3 c(item.color[0], item.color[1], item.color[2]);
      if (item.mesh) item.mesh->setSurfaceColor(c);
      if (item.curve) item.curve->setColor(c);
      if (item.cloud) item.cloud->setPointColor(c);
      if (item.showVertexColors && item.structure) {
        item.showVertexColors = false;
        if (auto* q = item.structure->getQuantity("vertex_colors")) q->setEnabled(false);
      }
    }
    ImGui::SameLine();

    if (item.kind == GeometryKind::SurfaceMesh) {
      ImGui::TextColored(ImVec4(0.55f, 0.80f, 1.0f, 1.0f), "[M]");
    } else if (item.kind == GeometryKind::CurveNetwork) {
      ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.35f, 1.0f), "[L]");
    } else {
      ImGui::TextColored(ImVec4(0.50f, 0.92f, 0.65f, 1.0f), "[P]");
    }
    ImGui::SameLine();

    ImGui::TextUnformatted(item.name.c_str());
    if (ImGui::IsItemHovered()) {
      ImGui::BeginTooltip();
      ImGui::Text("Path: %s", item.filepath.c_str());
      ImGui::Text("Format: %s", item.format.c_str());
      if (item.kind == GeometryKind::SurfaceMesh) {
        ImGui::Text("Vertices: %zu  |  Faces: %zu", item.nVertices, item.nFaces);
      } else if (item.kind == GeometryKind::CurveNetwork) {
        ImGui::Text("Nodes: %zu  |  Edges: %zu", item.nVertices, item.nEdges);
      } else {
        ImGui::Text("Points: %zu", item.nVertices);
      }
      ImGui::EndTooltip();
    }

    // Row 2: Direct Per-Object Opacity Slider + Solo + type toggle + Remove
    const float rightPad = (item.kind == GeometryKind::SurfaceMesh) ? -125.0f : -78.0f;
    ImGui::SetNextItemWidth(rightPad);
    if (ImGui::SliderFloat("##alpha", &item.opacity, 0.0f, 1.0f, "Opacity %.2f")) {
      if (item.structure) {
        item.structure->setTransparency(item.opacity);
        applyTransparencyModeIfNeeded();
      }
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Solo")) {
      for (size_t j = 0; j < gState.items.size(); ++j) {
        gState.items[j].visible = (j == i);
        if (gState.items[j].structure) gState.items[j].structure->setEnabled(j == i);
      }
    }
    if (item.kind == GeometryKind::SurfaceMesh) {
      ImGui::SameLine();
      if (ImGui::SmallButton(item.wireframe ? "Wire*" : "Wire")) {
        item.wireframe = !item.wireframe;
        if (item.mesh) item.mesh->setEdgeWidth(item.wireframe ? 1.0 : 0.0);
      }
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("X")) {
      removeIndex = static_cast<int>(i);
    }

    // Row 3: Compact metadata + type-specific controls
    if (item.kind == GeometryKind::SurfaceMesh) {
      ImGui::TextDisabled("  V:%zu F:%zu", item.nVertices, item.nFaces);
      ImGui::SameLine();
      if (ImGui::SmallButton(item.smoothShade ? "Smooth" : "Flat")) {
        item.smoothShade = !item.smoothShade;
        if (item.mesh) {
          item.mesh->setShadeStyle(item.smoothShade ? polyscope::MeshShadeStyle::Smooth
                                                    : polyscope::MeshShadeStyle::Flat);
        }
      }
    } else if (item.kind == GeometryKind::CurveNetwork) {
      ImGui::TextDisabled("  V:%zu E:%zu", item.nVertices, item.nEdges);
      ImGui::SameLine();
      ImGui::SetNextItemWidth(140.0f);
      if (ImGui::SliderFloat("##rad", &item.radius, 0.0002f, 0.03f, "Rad %.4f",
                             ImGuiSliderFlags_Logarithmic)) {
        if (item.curve) item.curve->setRadius(item.radius, true);
      }
    } else {
      ImGui::TextDisabled("  Pts:%zu", item.nVertices);
      ImGui::SameLine();
      ImGui::SetNextItemWidth(140.0f);
      if (ImGui::SliderFloat("##rad", &item.radius, 0.0003f, 0.05f, "Rad %.4f",
                             ImGuiSliderFlags_Logarithmic)) {
        if (item.cloud) item.cloud->setPointRadius(item.radius, true);
      }
    }

    if (item.hasVertexColors) {
      ImGui::SameLine();
      if (ImGui::SmallButton(item.showVertexColors ? "VColor*" : "VColor")) {
        item.showVertexColors = !item.showVertexColors;
        if (item.structure) {
          if (auto* q = item.structure->getQuantity("vertex_colors")) {
            q->setEnabled(item.showVertexColors);
          }
        }
      }
    }

    ImGui::Separator();
    ImGui::PopID();
  }

  if (removeIndex >= 0 && static_cast<size_t>(removeIndex) < gState.items.size()) {
    const std::string name = gState.items[removeIndex].name;
    if (gState.items[removeIndex].structure) {
      polyscope::removeStructure(gState.items[removeIndex].structure, false);
    }
    gState.items.erase(gState.items.begin() + removeIndex);
    gState.statusMessage = "Removed: " + name;
    gState.statusIsError = false;
  }
}

void printUsage(const char* argv0) {
  std::cout << "VitroMesh - Minimalist, fast multi-mesh, curve & point-cloud viewer\n"
            << "Usage:\n"
            << "  " << argv0 << " [options] [file1.stl curve.obj points.ply ... | folder]\n\n"
            << "Supported formats:\n"
            << "  .stl (mesh), .ply (mesh/curve/points), .obj (mesh/curve/points),\n"
            << "  .off (mesh/curve/points), .xyz / .pts (points)\n\n"
            << "Options:\n"
            << "  --opacity <0..1>   Initial opacity for loaded objects (default: 1.0)\n"
            << "  --headless-verify  Run headless verification test with openGL_mock backend and exit\n"
            << "  -h, --help         Show this help message\n";
}

} // namespace

int main(int argc, char** argv) {
  std::vector<std::string> initialPaths;
  bool headlessVerify = false;

  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    // macOS Finder passes -psn_0_xxxxx when launching .app bundles
    if (arg.rfind("-psn_", 0) == 0) continue;
    if (arg == "-h" || arg == "--help") {
      printUsage(argv[0]);
      return 0;
    } else if (arg == "--headless-verify") {
      headlessVerify = true;
    } else if (arg == "--opacity" && i + 1 < argc) {
      try {
        gState.defaultOpacity = std::clamp(std::stof(argv[++i]), 0.0f, 1.0f);
      } catch (...) {
        std::cerr << "Invalid --opacity value\n";
        return 1;
      }
    } else {
      initialPaths.push_back(arg);
    }
  }

  polyscope::options::programName = "VitroMesh";
  polyscope::options::groundPlaneMode = polyscope::GroundPlaneMode::None;
  polyscope::options::transparencyMode = polyscope::TransparencyMode::Pretty;
  polyscope::options::transparencyRenderPasses = 8;
  polyscope::options::userGuiIsOnRightSide = true;
  polyscope::options::rightGuiPaneWidth = 390;
  polyscope::options::giveFocusOnShow = true;
  polyscope::options::usePrefsFile = false;

  if (headlessVerify) {
    polyscope::options::allowHeadlessBackends = true;
    polyscope::init("openGL_mock");
  } else {
    polyscope::init();
  }

  polyscope::view::setWindowSize(1440, 900);
  polyscope::view::bgColor = {0.13f, 0.14f, 0.16f, 1.0f};

  polyscope::state::userCallback = buildMeshManagerUI;
  polyscope::state::filesDroppedCallback = [](const std::vector<std::string>& paths) {
    loadPaths(paths);
  };

  if (!initialPaths.empty()) {
    loadPaths(initialPaths);
  }

  if (headlessVerify) {
    for (size_t i = 0; i < gState.items.size(); ++i) {
      auto& item = gState.items[i];
      float alpha = (i % 2 == 0) ? 0.5f : 0.85f;
      item.opacity = alpha;
      item.structure->setTransparency(alpha);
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
