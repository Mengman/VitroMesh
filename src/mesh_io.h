#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <vector>

enum class GeometryKind {
  SurfaceMesh,
  CurveNetwork,
  PointCloud,
};

struct MeshData {
  GeometryKind kind = GeometryKind::SurfaceMesh;
  std::vector<std::array<float, 3>> vertices;
  std::vector<std::vector<size_t>> faces;
  std::vector<std::array<size_t, 2>> edges;
  std::vector<std::array<float, 3>> vertexColors; // optional, 0..1 RGB
  bool hasVertexColors = false;
  std::string format;
};

// Returns true if extension is one of .stl, .ply, .obj, .off, .xyz, .pts (case-insensitive)
bool isSupportedMeshFile(const std::string& path);

// Collects supported geometry files from a file path or a directory (1-level, sorted)
std::vector<std::string> collectMeshFiles(const std::string& path);

// Loads mesh, curve network (edges/polylines), or point cloud from STL, PLY, OBJ, OFF, XYZ, PTS
bool loadMeshFile(const std::string& path, MeshData& out, std::string& errorMsg);
