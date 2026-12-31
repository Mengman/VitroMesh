#include "mesh_io.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>

#include "happly.h"

namespace fs = std::filesystem;

namespace {

fs::path pathFromUtf8(const std::string& utf8) {
  return fs::u8path(utf8);
}

std::string toLowerExt(const std::string& path) {
  std::string ext = pathFromUtf8(path).extension().u8string();
  std::transform(ext.begin(), ext.end(), ext.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return ext;
}

struct Vec3Key {
  uint32_t x, y, z;
  bool operator==(const Vec3Key& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};

struct Vec3KeyHash {
  size_t operator()(const Vec3Key& k) const noexcept {
    size_t h = static_cast<size_t>(k.x);
    h ^= static_cast<size_t>(k.y) + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    h ^= static_cast<size_t>(k.z) + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    return h;
  }
};

uint32_t floatToCanonicalBits(float v) {
  if (v == 0.0f) v = 0.0f; // canonicalize -0.0f to +0.0f
  uint32_t bits = 0;
  std::memcpy(&bits, &v, sizeof(float));
  return bits;
}

size_t addWeldedVertex(float x, float y, float z,
                       std::vector<std::array<float, 3>>& vertices,
                       std::unordered_map<Vec3Key, size_t, Vec3KeyHash>& table) {
  Vec3Key key{floatToCanonicalBits(x), floatToCanonicalBits(y), floatToCanonicalBits(z)};
  auto it = table.find(key);
  if (it != table.end()) return it->second;
  size_t idx = vertices.size();
  vertices.push_back({x, y, z});
  table.emplace(key, idx);
  return idx;
}

void resetMeshData(MeshData& out) {
  out.kind = GeometryKind::SurfaceMesh;
  out.vertices.clear();
  out.faces.clear();
  out.edges.clear();
  out.vertexColors.clear();
  out.hasVertexColors = false;
  out.format.clear();
}

bool readPlyIndexProperty(happly::Element& elem, const std::string& propName,
                          std::vector<size_t>& out) {
  if (!elem.hasProperty(propName)) return false;
  try {
    auto vals = elem.getProperty<int64_t>(propName);
    out.resize(vals.size());
    for (size_t i = 0; i < vals.size(); ++i) {
      out[i] = (vals[i] >= 0) ? static_cast<size_t>(vals[i]) : 0;
    }
    return true;
  } catch (...) {
  }
  try {
    auto vals = elem.getProperty<uint64_t>(propName);
    out.resize(vals.size());
    for (size_t i = 0; i < vals.size(); ++i) {
      out[i] = static_cast<size_t>(vals[i]);
    }
    return true;
  } catch (...) {
  }
  return false;
}

bool loadSTL(const std::string& path, MeshData& out, std::string& err) {
  std::ifstream in(pathFromUtf8(path), std::ios::binary | std::ios::ate);
  if (!in) {
    err = "Cannot open file: " + path;
    return false;
  }
  const std::streamoff fileSizeOff = in.tellg();
  if (fileSizeOff < 0) {
    err = "Failed to determine file size: " + path;
    return false;
  }
  const size_t fileSize = static_cast<size_t>(fileSizeOff);
  in.seekg(0, std::ios::beg);

  bool isBinary = false;
  uint32_t numTriangles = 0;
  if (fileSize >= 84) {
    in.seekg(80, std::ios::beg);
    in.read(reinterpret_cast<char*>(&numTriangles), sizeof(uint32_t));
    if (in && (84ULL + static_cast<uint64_t>(numTriangles) * 50ULL == fileSize)) {
      isBinary = true;
    }
  }

  resetMeshData(out);
  out.kind = GeometryKind::SurfaceMesh;
  out.format = isBinary ? "STL (binary)" : "STL (ASCII)";

  std::unordered_map<Vec3Key, size_t, Vec3KeyHash> weldMap;

  if (isBinary) {
    out.vertices.reserve(static_cast<size_t>(numTriangles) / 2 + 16);
    out.faces.reserve(numTriangles);
    weldMap.max_load_factor(0.7f);
    weldMap.reserve(static_cast<size_t>(numTriangles) / 2 + 16);
    std::vector<char> buf(static_cast<size_t>(numTriangles) * 50);
    in.seekg(84, std::ios::beg);
    if (!in.read(buf.data(), static_cast<std::streamsize>(buf.size()))) {
      err = "Unexpected EOF while reading binary STL: " + path;
      return false;
    }
    for (uint32_t i = 0; i < numTriangles; ++i) {
      const char* rec = buf.data() + static_cast<size_t>(i) * 50;
      float v[9];
      std::memcpy(v, rec + 12, 9 * sizeof(float)); // skip 12-byte normal
      size_t i0 = addWeldedVertex(v[0], v[1], v[2], out.vertices, weldMap);
      size_t i1 = addWeldedVertex(v[3], v[4], v[5], out.vertices, weldMap);
      size_t i2 = addWeldedVertex(v[6], v[7], v[8], out.vertices, weldMap);
      if (i0 != i1 && i1 != i2 && i2 != i0) {
        out.faces.push_back({i0, i1, i2});
      }
    }
    return true;
  }

  // ASCII STL fallback
  in.clear();
  in.seekg(0, std::ios::beg);
  std::string line;
  std::vector<size_t> currentFace;
  currentFace.reserve(3);
  while (std::getline(in, line)) {
    std::istringstream iss(line);
    std::string tok;
    if (!(iss >> tok)) continue;
    if (tok == "vertex") {
      float x = 0.f, y = 0.f, z = 0.f;
      if (iss >> x >> y >> z) {
        currentFace.push_back(addWeldedVertex(x, y, z, out.vertices, weldMap));
        if (currentFace.size() == 3) {
          if (currentFace[0] != currentFace[1] && currentFace[1] != currentFace[2] &&
              currentFace[2] != currentFace[0]) {
            out.faces.push_back(currentFace);
          }
          currentFace.clear();
        }
      }
    } else if (tok == "endloop") {
      currentFace.clear();
    }
  }

  if (out.vertices.empty() || out.faces.empty()) {
    err = "No valid triangles parsed from STL: " + path;
    return false;
  }
  return true;
}

bool loadPLY(const std::string& path, MeshData& out, std::string& err) {
  try {
    resetMeshData(out);
    std::ifstream in(pathFromUtf8(path), std::ios::binary);
    if (!in) {
      err = "Cannot open file: " + path;
      return false;
    }
    happly::PLYData plyIn(in);
    auto vPos = plyIn.getVertexPositions();
    out.vertices.resize(vPos.size());
    for (size_t i = 0; i < vPos.size(); ++i) {
      out.vertices[i] = {static_cast<float>(vPos[i][0]), static_cast<float>(vPos[i][1]),
                         static_cast<float>(vPos[i][2])};
    }

    // Faces (optional)
    if (plyIn.hasElement("face")) {
      try {
        out.faces = plyIn.getFaceIndices<size_t>();
      } catch (...) {
        out.faces.clear();
      }
    }

    // Edges (optional - for contour / polyline / wireframe PLY files)
    if (out.faces.empty() && plyIn.hasElement("edge")) {
      auto& edgeElem = plyIn.getElement("edge");
      std::vector<size_t> e1, e2;
      bool gotPair = false;
      const std::vector<std::pair<std::string, std::string>> pairNames = {
          {"vertex1", "vertex2"}, {"v1", "v2"}, {"start", "end"}, {"source", "target"}};
      for (const auto& [a, b] : pairNames) {
        if (readPlyIndexProperty(edgeElem, a, e1) && readPlyIndexProperty(edgeElem, b, e2) &&
            e1.size() == e2.size()) {
          gotPair = true;
          break;
        }
      }
      if (gotPair) {
        out.edges.reserve(e1.size());
        for (size_t i = 0; i < e1.size(); ++i) {
          if (e1[i] < out.vertices.size() && e2[i] < out.vertices.size() && e1[i] != e2[i]) {
            out.edges.push_back({e1[i], e2[i]});
          }
        }
      } else {
        for (const std::string& listName : {"vertex_indices", "vertex_index"}) {
          if (edgeElem.hasProperty(listName)) {
            try {
              auto lists = edgeElem.getListPropertyAnySign<size_t>(listName);
              for (const auto& poly : lists) {
                for (size_t j = 1; j < poly.size(); ++j) {
                  size_t a = poly[j - 1];
                  size_t b = poly[j];
                  if (a < out.vertices.size() && b < out.vertices.size() && a != b) {
                    out.edges.push_back({a, b});
                  }
                }
              }
              break;
            } catch (...) {
            }
          }
        }
      }
    }

    // Optional vertex colors
    if (plyIn.hasElement("vertex")) {
      auto& vElem = plyIn.getElement("vertex");
      if (vElem.hasProperty("red") && vElem.hasProperty("green") && vElem.hasProperty("blue")) {
        try {
          auto cols = plyIn.getVertexColors();
          if (cols.size() == out.vertices.size()) {
            out.vertexColors.resize(cols.size());
            for (size_t i = 0; i < cols.size(); ++i) {
              out.vertexColors[i] = {cols[i][0] / 255.0f, cols[i][1] / 255.0f, cols[i][2] / 255.0f};
            }
            out.hasVertexColors = true;
          }
        } catch (...) {
          try {
            auto r = vElem.getProperty<float>("red");
            auto g = vElem.getProperty<float>("green");
            auto b = vElem.getProperty<float>("blue");
            if (r.size() == out.vertices.size()) {
              out.vertexColors.resize(r.size());
              bool scale255 = false;
              for (size_t i = 0; i < r.size(); ++i) {
                if (r[i] > 1.0f || g[i] > 1.0f || b[i] > 1.0f) {
                  scale255 = true;
                  break;
                }
              }
              float inv = scale255 ? (1.0f / 255.0f) : 1.0f;
              for (size_t i = 0; i < r.size(); ++i) {
                out.vertexColors[i] = {r[i] * inv, g[i] * inv, b[i] * inv};
              }
              out.hasVertexColors = true;
            }
          } catch (...) {
          }
        }
      }
    }

    if (out.vertices.empty()) {
      err = "PLY file contains no vertices: " + path;
      return false;
    }

    if (!out.faces.empty()) {
      out.kind = GeometryKind::SurfaceMesh;
      out.format = "PLY (mesh)";
    } else if (!out.edges.empty()) {
      out.kind = GeometryKind::CurveNetwork;
      out.format = "PLY (curve)";
    } else {
      out.kind = GeometryKind::PointCloud;
      out.format = "PLY (points)";
    }
    return true;
  } catch (const std::exception& e) {
    err = std::string("Failed to load PLY (") + e.what() + "): " + path;
    return false;
  }
}

bool parseObjIndexSpan(const char* tok, const char* tokEnd, size_t nVerts, size_t& outIdx) {
  if (tok >= tokEnd) return false;
  char* endPtr = nullptr;
  long long idx = std::strtoll(tok, &endPtr, 10);
  if (endPtr == tok || endPtr > tokEnd) return false;
  if (endPtr < tokEnd && *endPtr != '/') return false;
  if (idx < 0) {
    idx = static_cast<long long>(nVerts) + idx;
  } else {
    idx -= 1;
  }
  if (idx >= 0 && static_cast<size_t>(idx) < nVerts) {
    outIdx = static_cast<size_t>(idx);
    return true;
  }
  return false;
}

inline const char* skipWS(const char* p, const char* end) {
  while (p < end && (*p == ' ' || *p == '\t' || *p == '\r')) ++p;
  return p;
}

inline bool parseFloatFast(const char*& p, const char* end, float& outVal) {
  p = skipWS(p, end);
  if (p >= end) return false;
  char* next = nullptr;
  float v = std::strtof(p, &next);
  if (next == p) return false;
  outVal = v;
  p = next;
  return true;
}

bool loadOBJ(const std::string& path, MeshData& out, std::string& err) {
  std::ifstream in(pathFromUtf8(path), std::ios::binary | std::ios::ate);
  if (!in) {
    err = "Cannot open file: " + path;
    return false;
  }
  const std::streamoff fsize = in.tellg();
  in.seekg(0, std::ios::beg);

  resetMeshData(out);
  if (fsize > 0) {
    // Rough pre-reservation (~60 bytes per vertex/face in typical OBJ)
    out.vertices.reserve(static_cast<size_t>(fsize) / 80 + 16);
    out.faces.reserve(static_cast<size_t>(fsize) / 60 + 16);
  }

  bool allHaveColors = true;
  bool anyColor = false;
  std::string line;
  std::vector<size_t> scratch;
  scratch.reserve(8);
  while (std::getline(in, line)) {
    const char* p = line.data();
    const char* end = p + line.size();
    p = skipWS(p, end);
    if (p >= end || *p == '#') continue;

    if (*p == 'v' && (p + 1 < end) && (p[1] == ' ' || p[1] == '\t')) {
      p += 2;
      float x = 0.f, y = 0.f, z = 0.f;
      if (parseFloatFast(p, end, x) && parseFloatFast(p, end, y) && parseFloatFast(p, end, z)) {
        out.vertices.push_back({x, y, z});
        float r = 0.f, g = 0.f, b = 0.f;
        if (parseFloatFast(p, end, r) && parseFloatFast(p, end, g) && parseFloatFast(p, end, b)) {
          anyColor = true;
          out.vertexColors.push_back({r, g, b});
        } else {
          allHaveColors = false;
        }
      }
    } else if (*p == 'f' && (p + 1 < end) && (p[1] == ' ' || p[1] == '\t')) {
      p += 2;
      scratch.clear();
      while (true) {
        p = skipWS(p, end);
        if (p >= end || *p == '#') break;
        const char* tokStart = p;
        while (p < end && *p != ' ' && *p != '\t' && *p != '\r' && *p != '#') ++p;
        size_t idx = 0;
        if (parseObjIndexSpan(tokStart, p, out.vertices.size(), idx)) {
          scratch.push_back(idx);
        }
      }
      if (scratch.size() >= 3) {
        out.faces.emplace_back(scratch.begin(), scratch.end());
      }
    } else if (*p == 'l' && (p + 1 < end) && (p[1] == ' ' || p[1] == '\t')) {
      p += 2;
      scratch.clear();
      while (true) {
        p = skipWS(p, end);
        if (p >= end || *p == '#') break;
        const char* tokStart = p;
        while (p < end && *p != ' ' && *p != '\t' && *p != '\r' && *p != '#') ++p;
        size_t idx = 0;
        if (parseObjIndexSpan(tokStart, p, out.vertices.size(), idx)) {
          scratch.push_back(idx);
        }
      }
      for (size_t j = 1; j < scratch.size(); ++j) {
        if (scratch[j - 1] != scratch[j]) {
          out.edges.push_back({scratch[j - 1], scratch[j]});
        }
      }
    }
  }

  if (anyColor && allHaveColors && out.vertexColors.size() == out.vertices.size()) {
    bool scale255 = false;
    for (const auto& c : out.vertexColors) {
      if (c[0] > 1.0f || c[1] > 1.0f || c[2] > 1.0f) {
        scale255 = true;
        break;
      }
    }
    if (scale255) {
      for (auto& c : out.vertexColors) {
        c[0] /= 255.0f;
        c[1] /= 255.0f;
        c[2] /= 255.0f;
      }
    }
    out.hasVertexColors = true;
  } else {
    out.vertexColors.clear();
  }

  if (out.vertices.empty()) {
    err = "No valid vertices found in OBJ: " + path;
    return false;
  }

  if (!out.faces.empty()) {
    out.kind = GeometryKind::SurfaceMesh;
    out.format = "OBJ (mesh)";
  } else if (!out.edges.empty()) {
    out.kind = GeometryKind::CurveNetwork;
    out.format = "OBJ (curve)";
  } else {
    out.kind = GeometryKind::PointCloud;
    out.format = "OBJ (points)";
  }
  return true;
}

bool loadOFF(const std::string& path, MeshData& out, std::string& err) {
  std::ifstream in(pathFromUtf8(path));
  if (!in) {
    err = "Cannot open file: " + path;
    return false;
  }

  auto nextNonCommentLine = [&](std::string& s) -> bool {
    while (std::getline(in, s)) {
      if (!s.empty() && s.back() == '\r') s.pop_back();
      auto pos = s.find('#');
      if (pos != std::string::npos) s.erase(pos);
      auto first = s.find_first_not_of(" \t");
      if (first != std::string::npos) {
        s = s.substr(first);
        return true;
      }
    }
    return false;
  };

  std::string header;
  if (!nextNonCommentLine(header)) {
    err = "Empty OFF file: " + path;
    return false;
  }

  size_t nVerts = 0, nFaces = 0, nEdges = 0;
  {
    std::istringstream iss(header);
    std::string magic;
    iss >> magic;
    if (magic.find("OFF") == std::string::npos) {
      err = "Invalid OFF header in file: " + path;
      return false;
    }
    if (!(iss >> nVerts >> nFaces)) {
      std::string countsLine;
      if (!nextNonCommentLine(countsLine)) {
        err = "Missing vertex/face counts in OFF: " + path;
        return false;
      }
      std::istringstream ciss(countsLine);
      if (!(ciss >> nVerts >> nFaces)) {
        err = "Failed to parse vertex/face counts in OFF: " + path;
        return false;
      }
      ciss >> nEdges;
    } else {
      iss >> nEdges;
    }
  }

  resetMeshData(out);
  out.vertices.reserve(nVerts);
  out.faces.reserve(nFaces);

  std::string line;
  for (size_t i = 0; i < nVerts; ++i) {
    if (!nextNonCommentLine(line)) {
      err = "Unexpected EOF reading vertices in OFF: " + path;
      return false;
    }
    std::istringstream iss(line);
    float x = 0.f, y = 0.f, z = 0.f;
    if (!(iss >> x >> y >> z)) {
      err = "Invalid vertex line in OFF: " + path;
      return false;
    }
    out.vertices.push_back({x, y, z});
  }

  for (size_t i = 0; i < nFaces; ++i) {
    if (!nextNonCommentLine(line)) break;
    std::istringstream iss(line);
    size_t k = 0;
    if (!(iss >> k) || k < 2) continue;
    std::vector<size_t> elem;
    elem.reserve(k);
    for (size_t j = 0; j < k; ++j) {
      size_t idx = 0;
      if (iss >> idx && idx < nVerts) {
        elem.push_back(idx);
      }
    }
    if (elem.size() >= 3) {
      out.faces.push_back(std::move(elem));
    } else if (elem.size() == 2 && elem[0] != elem[1]) {
      out.edges.push_back({elem[0], elem[1]});
    }
  }

  if (out.vertices.empty()) {
    err = "No valid vertices found in OFF: " + path;
    return false;
  }

  if (!out.faces.empty()) {
    out.kind = GeometryKind::SurfaceMesh;
    out.format = "OFF (mesh)";
  } else if (!out.edges.empty()) {
    out.kind = GeometryKind::CurveNetwork;
    out.format = "OFF (curve)";
  } else {
    out.kind = GeometryKind::PointCloud;
    out.format = "OFF (points)";
  }
  return true;
}

bool loadXYZ(const std::string& path, MeshData& out, std::string& err) {
  std::ifstream in(pathFromUtf8(path));
  if (!in) {
    err = "Cannot open file: " + path;
    return false;
  }

  resetMeshData(out);
  out.kind = GeometryKind::PointCloud;
  out.format = "XYZ (points)";

  bool firstDataLine = true;
  bool allHaveColors = true;
  bool anyColor = false;
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    auto hash = line.find('#');
    if (hash != std::string::npos) line.erase(hash);
    std::istringstream iss(line);
    std::vector<float> nums;
    float v = 0.f;
    while (iss >> v) nums.push_back(v);
    if (nums.empty()) continue;

    // .pts files often have a single integer count on the first line
    if (firstDataLine && nums.size() == 1) {
      firstDataLine = false;
      continue;
    }
    firstDataLine = false;

    if (nums.size() >= 3) {
      out.vertices.push_back({nums[0], nums[1], nums[2]});
      if (nums.size() >= 6) {
        anyColor = true;
        out.vertexColors.push_back({nums[3], nums[4], nums[5]});
      } else {
        allHaveColors = false;
      }
    }
  }

  if (anyColor && allHaveColors && out.vertexColors.size() == out.vertices.size()) {
    bool scale255 = false;
    for (const auto& c : out.vertexColors) {
      if (c[0] > 1.0f || c[1] > 1.0f || c[2] > 1.0f) {
        scale255 = true;
        break;
      }
    }
    if (scale255) {
      for (auto& c : out.vertexColors) {
        c[0] /= 255.0f;
        c[1] /= 255.0f;
        c[2] /= 255.0f;
      }
    }
    out.hasVertexColors = true;
  } else {
    out.vertexColors.clear();
  }

  if (out.vertices.empty()) {
    err = "No valid points found in file: " + path;
    return false;
  }
  return true;
}

} // namespace

bool isSupportedMeshFile(const std::string& path) {
  std::string ext = toLowerExt(path);
  return ext == ".stl" || ext == ".ply" || ext == ".obj" || ext == ".off" || ext == ".xyz" ||
         ext == ".pts";
}

std::vector<std::string> collectMeshFiles(const std::string& path) {
  std::vector<std::string> result;
  std::error_code ec;
  fs::path p = pathFromUtf8(path);
  if (!fs::exists(p, ec)) return result;

  if (fs::is_regular_file(p, ec)) {
    std::string u8 = p.u8string();
    if (isSupportedMeshFile(u8)) {
      result.push_back(std::move(u8));
    }
  } else if (fs::is_directory(p, ec)) {
    for (const auto& entry : fs::directory_iterator(p, ec)) {
      if (entry.is_regular_file(ec)) {
        std::string u8 = entry.path().u8string();
        if (isSupportedMeshFile(u8)) {
          result.push_back(std::move(u8));
        }
      }
    }
    std::sort(result.begin(), result.end());
  }
  return result;
}

bool loadMeshFile(const std::string& path, MeshData& out, std::string& errorMsg) {
  std::string ext = toLowerExt(path);
  if (ext == ".stl") return loadSTL(path, out, errorMsg);
  if (ext == ".ply") return loadPLY(path, out, errorMsg);
  if (ext == ".obj") return loadOBJ(path, out, errorMsg);
  if (ext == ".off") return loadOFF(path, out, errorMsg);
  if (ext == ".xyz" || ext == ".pts") return loadXYZ(path, out, errorMsg);

  errorMsg = "Unsupported extension '" + ext + "' for file: " + path;
  return false;
}
