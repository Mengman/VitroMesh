#include "ui_icons.h"
#include "i18n.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "glm/vec3.hpp"

namespace vitro {

namespace {

constexpr float kPi = 3.14159265358979323846f;

void drawHexagon(ImDrawList* dl, ImVec2 c, float r, ImU32 col, bool filled, float thickness = 1.3f) {
  ImVec2 pts[6];
  for (int i = 0; i < 6; ++i) {
    float a = -kPi / 2.0f + i * (kPi / 3.0f);
    pts[i] = ImVec2(c.x + r * std::cos(a), c.y + r * std::sin(a));
  }
  if (filled) {
    dl->AddConvexPolyFilled(pts, 6, col);
  } else {
    dl->AddPolyline(pts, 6, col, ImDrawFlags_Closed, thickness);
  }
}

} // namespace

void drawVectorIcon(ImDrawList* dl, IconKind kind, ImVec2 c, float s, ImU32 col, bool filledState) {
  const float r = s * 0.5f;
  const float lw = std::max(1.25f, s * 0.11f);
  const ImU32 cutoutCol = IM_COL32(0, 0, 0, 90);

  switch (kind) {
  case IconKind::OpenFile: {
    // Solid document silhouette with folded top-right dog-ear
    float w = s * 0.72f, h = s * 0.88f, fold = s * 0.25f;
    float x0 = c.x - w * 0.5f, y0 = c.y - h * 0.5f;
    float x1 = x0 + w, y1 = y0 + h;
    ImVec2 body[5] = {
        {x0, y0}, {x1 - fold, y0}, {x1, y0 + fold}, {x1, y1}, {x0, y1},
    };
    dl->AddConvexPolyFilled(body, 5, col);
    // Subtle folded corner crease
    dl->AddLine({x1 - fold, y0}, {x1 - fold, y0 + fold}, cutoutCol, lw * 0.9f);
    dl->AddLine({x1 - fold, y0 + fold}, {x1, y0 + fold}, cutoutCol, lw * 0.9f);
    break;
  }

  case IconKind::OpenFolder: {
    // Solid macOS folder silhouette
    float w = s * 0.94f, h = s * 0.74f;
    float x0 = c.x - w * 0.5f, y0 = c.y - h * 0.5f;
    float x1 = x0 + w, y1 = y0 + h;
    float tabW = w * 0.42f, tabH = h * 0.22f;
    dl->AddRectFilled({x0, y0}, {x0 + tabW, y0 + tabH + 2.0f}, col, 2.0f);
    dl->AddRectFilled({x0, y0 + tabH}, {x1, y1}, col, 2.2f);
    break;
  }

  case IconKind::ClearTrash: {
    float w = s * 0.66f, h = s * 0.64f;
    float topY = c.y - s * 0.24f;
    // Lid bar + handle
    dl->AddRectFilled({c.x - w * 0.62f, topY - lw * 1.1f}, {c.x + w * 0.62f, topY}, col, 1.0f);
    dl->AddRect({c.x - w * 0.24f, topY - lw * 2.5f}, {c.x + w * 0.24f, topY - lw * 0.7f}, col,
                1.0f, 0, lw * 0.9f);
    // Tapered body
    ImVec2 bin[4] = {
        {c.x - w * 0.50f, topY + 1.5f},
        {c.x + w * 0.50f, topY + 1.5f},
        {c.x + w * 0.40f, topY + h},
        {c.x - w * 0.40f, topY + h},
    };
    dl->AddConvexPolyFilled(bin, 4, col);
    dl->AddLine({c.x - w * 0.16f, topY + 3.5f}, {c.x - w * 0.12f, topY + h - 2.0f}, cutoutCol,
                1.1f);
    dl->AddLine({c.x + w * 0.16f, topY + 3.5f}, {c.x + w * 0.12f, topY + h - 2.0f}, cutoutCol,
                1.1f);
    break;
  }

  case IconKind::ResetView: {
    // Bold counter-clockwise circular arrow
    float rr = r * 0.74f;
    dl->PathClear();
    dl->PathArcTo(c, rr, -kPi * 0.75f, kPi * 0.92f, 20);
    dl->PathStroke(col, 0, lw * 1.15f);
    // Arrowhead at top-left
    ImVec2 tip(c.x + rr * std::cos(-kPi * 0.78f), c.y + rr * std::sin(-kPi * 0.78f));
    ImVec2 a1(tip.x + s * 0.24f, tip.y - s * 0.04f);
    ImVec2 a2(tip.x - s * 0.03f, tip.y + s * 0.24f);
    dl->AddTriangleFilled(tip, a1, a2, col);
    break;
  }

  case IconKind::Projection: {
    // Isometric cube (solid top face + crisp lower faces)
    float rr = r * 0.86f;
    ImVec2 pts[6];
    for (int i = 0; i < 6; ++i) {
      float a = -kPi / 2.0f + i * (kPi / 3.0f);
      pts[i] = {c.x + rr * std::cos(a), c.y + rr * std::sin(a)};
    }
    if (filledState) {
      // Top diamond solid, bottom faces translucent
      ImVec2 topFace[4] = {pts[0], pts[1], c, pts[5]};
      dl->AddConvexPolyFilled(topFace, 4, col);
      dl->AddPolyline(pts, 6, col, ImDrawFlags_Closed, lw);
      dl->AddLine(c, pts[3], col, lw);
    } else {
      dl->AddPolyline(pts, 6, col, ImDrawFlags_Closed, lw);
      dl->AddLine(c, pts[1], col, lw * 0.9f);
      dl->AddLine(c, pts[3], col, lw * 0.9f);
      dl->AddLine(c, pts[5], col, lw * 0.9f);
    }
    break;
  }

  case IconKind::SlicePlane: {
    // Vertical slice plane cutting through a split geometric shell
    float h = s * 0.90f, w = s * 0.78f;
    // Left half solid block
    dl->AddRectFilled({c.x - w * 0.48f, c.y - h * 0.32f}, {c.x - 2.0f, c.y + h * 0.32f}, col,
                      1.8f);
    // Right half outline block
    dl->AddRect({c.x + 2.5f, c.y - h * 0.32f}, {c.x + w * 0.48f, c.y + h * 0.32f}, col, 1.8f, 0,
                lw);
    // Crisp central vertical cutting line
    dl->AddLine({c.x, c.y - h * 0.50f}, {c.x, c.y + h * 0.50f}, col, lw * 1.15f);
    break;
  }

  case IconKind::Camera: {
    float w = s * 0.92f, h = s * 0.64f;
    float x0 = c.x - w * 0.5f, y0 = c.y - h * 0.38f;
    // Top viewfinder bump
    dl->AddRectFilled({c.x - w * 0.22f, y0 - h * 0.22f}, {c.x + w * 0.22f, y0 + 1.5f}, col, 1.8f);
    // Main solid body
    dl->AddRectFilled({x0, y0}, {x0 + w, y0 + h}, col, 2.5f);
    // Lens cutout ring
    dl->AddCircleFilled({c.x, y0 + h * 0.52f}, h * 0.27f, cutoutCol, 18);
    dl->AddCircleFilled({c.x, y0 + h * 0.52f}, h * 0.14f, col, 16);
    break;
  }

  case IconKind::RenderSettings: {
    // Crisp 3-row horizontal equalizer sliders (Apple/Linear tuning icon)
    float w = s * 0.84f;
    float ys[3] = {c.y - s * 0.28f, c.y, c.y + s * 0.28f};
    float ks[3] = {-0.18f, 0.22f, -0.05f};
    for (int i = 0; i < 3; ++i) {
      dl->AddLine({c.x - w * 0.5f, ys[i]}, {c.x + w * 0.5f, ys[i]}, col, lw);
      dl->AddCircleFilled({c.x + w * ks[i], ys[i]}, lw * 1.35f, col, 14);
    }
    break;
  }

  case IconKind::ThemeSun: {
    dl->AddCircleFilled(c, r * 0.42f, col, 18);
    for (int i = 0; i < 8; ++i) {
      float a = i * (kPi / 4.0f);
      ImVec2 p0(c.x + r * 0.62f * std::cos(a), c.y + r * 0.62f * std::sin(a));
      ImVec2 p1(c.x + r * 0.90f * std::cos(a), c.y + r * 0.90f * std::sin(a));
      dl->AddLine(p0, p1, col, lw);
    }
    break;
  }

  case IconKind::ThemeMoon: {
    // Mathematically verified Apple SF-Symbol crescent moon (screen coords: +Y down)
    const float rr = r * 0.78f;
    const float aStart = -80.0f * (kPi / 180.0f);  // top tip (0.17, -0.98)
    const float aEnd = -330.0f * (kPi / 180.0f);   // lower-right tip (0.87, +0.50), CCW via left & bottom
    const ImVec2 pTop(c.x + rr * std::cos(aStart), c.y + rr * std::sin(aStart));
    const ImVec2 pBot(c.x + rr * std::cos(aEnd), c.y + rr * std::sin(aEnd));
    // Inner cutout circle centered upper-right, sweeping through near-center (+0.12, +0.02)
    const ImVec2 ic(c.x + rr * 0.76f, c.y - rr * 0.45f);
    const float ir = 0.5f * (std::hypot(pTop.x - ic.x, pTop.y - ic.y) +
                             std::hypot(pBot.x - ic.x, pBot.y - ic.y));
    float iaStart = std::atan2(pTop.y - ic.y, pTop.x - ic.x); // ~ -2.41 rad (+222 deg)
    if (iaStart < 0.0f) iaStart += 2.0f * kPi;
    float iaEnd = std::atan2(pBot.y - ic.y, pBot.x - ic.x);   // ~ +1.45 rad (+83 deg)
    if (iaEnd < 0.0f) iaEnd += 2.0f * kPi;

    constexpr int kSegs = 18;
    ImVec2 prevOut = pTop;
    ImVec2 prevIn = pTop;
    for (int i = 1; i <= kSegs; ++i) {
      float t = static_cast<float>(i) / kSegs;
      float ao = aStart + (aEnd - aStart) * t;
      float ai = iaStart + (iaEnd - iaStart) * t; // decreases from ~222 deg through ~144 deg to ~83 deg
      ImVec2 curOut(c.x + rr * std::cos(ao), c.y + rr * std::sin(ao));
      ImVec2 curIn(ic.x + ir * std::cos(ai), ic.y + ir * std::sin(ai));
      if (i == 1) {
        dl->AddTriangleFilled(pTop, curOut, curIn, col);
      } else if (i == kSegs) {
        dl->AddTriangleFilled(prevOut, pBot, prevIn, col);
      } else {
        dl->AddQuadFilled(prevOut, curOut, curIn, prevIn, col);
      }
      prevOut = curOut;
      prevIn = curIn;
    }
    break;
  }

  case IconKind::SidebarRight: {
    float w = s * 0.92f, h = s * 0.74f;
    ImVec2 p0(c.x - w * 0.5f, c.y - h * 0.5f);
    ImVec2 p1(c.x + w * 0.5f, c.y + h * 0.5f);
    float splitX = p1.x - w * 0.34f;
    dl->AddRect(p0, p1, col, 2.5f, 0, lw);
    if (filledState) {
      dl->AddRectFilled({splitX, p0.y + 1.0f}, {p1.x - 1.0f, p1.y - 1.0f}, col, 1.5f);
    } else {
      dl->AddLine({splitX, p0.y}, {splitX, p1.y}, col, lw);
    }
    break;
  }

  case IconKind::MeshSolid: {
    // Solid faceted icosahedron/cube silhouette with subtle geometric Y facet crease
    float rr = r * 0.92f;
    drawHexagon(dl, c, rr, col, true);
    ImVec2 v1(c.x + rr * std::cos(-kPi / 6.0f), c.y + rr * std::sin(-kPi / 6.0f));
    ImVec2 v3(c.x, c.y + rr);
    ImVec2 v5(c.x + rr * std::cos(-5.0f * kPi / 6.0f), c.y + rr * std::sin(-5.0f * kPi / 6.0f));
    dl->AddLine(c, v1, cutoutCol, 1.15f);
    dl->AddLine(c, v3, cutoutCol, 1.15f);
    dl->AddLine(c, v5, cutoutCol, 1.15f);
    break;
  }

  case IconKind::MeshHidden: {
    // Dimmed hollow geometric outline (MeshLab-inspired hidden state)
    float rr = r * 0.90f;
    drawHexagon(dl, c, rr, col, false, 1.15f);
    dl->AddLine({c.x - rr * 0.55f, c.y - rr * 0.25f}, {c.x, c.y}, col, 0.9f);
    dl->AddLine({c.x + rr * 0.55f, c.y - rr * 0.25f}, {c.x, c.y}, col, 0.9f);
    dl->AddLine({c.x, c.y}, {c.x, c.y + rr * 0.65f}, col, 0.9f);
    break;
  }

  case IconKind::CurveSolid: {
    // Crisp bold S-curve with solid terminal nodes
    ImVec2 p0(c.x - r * 0.72f, c.y + r * 0.62f);
    ImVec2 p1(c.x - r * 0.10f, c.y + r * 0.62f);
    ImVec2 p2(c.x + r * 0.10f, c.y - r * 0.62f);
    ImVec2 p3(c.x + r * 0.72f, c.y - r * 0.62f);
    dl->AddBezierCubic(p0, p1, p2, p3, col, std::max(1.6f, s * 0.14f), 16);
    dl->AddCircleFilled(p0, std::max(1.9f, s * 0.16f), col, 12);
    dl->AddCircleFilled(p3, std::max(1.9f, s * 0.16f), col, 12);
    break;
  }

  case IconKind::CurveHidden: {
    ImVec2 p0(c.x - r * 0.72f, c.y + r * 0.62f);
    ImVec2 p1(c.x - r * 0.10f, c.y + r * 0.62f);
    ImVec2 p2(c.x + r * 0.10f, c.y - r * 0.62f);
    ImVec2 p3(c.x + r * 0.72f, c.y - r * 0.62f);
    dl->AddBezierCubic(p0, p1, p2, p3, col, 1.0f, 16);
    dl->AddCircle(p0, 1.8f, col, 10, 1.0f);
    dl->AddCircle(p3, 1.8f, col, 10, 1.0f);
    break;
  }

  case IconKind::PointsSolid: {
    float d = r * 0.64f;
    float pr = std::max(1.55f, s * 0.14f);
    dl->AddCircleFilled({c.x, c.y - d}, pr, col, 10);
    dl->AddCircleFilled({c.x + d, c.y}, pr, col, 10);
    dl->AddCircleFilled({c.x, c.y + d}, pr, col, 10);
    dl->AddCircleFilled({c.x - d, c.y}, pr, col, 10);
    dl->AddCircleFilled(c, pr * 0.85f, col, 10);
    break;
  }

  case IconKind::PointsHidden: {
    float d = r * 0.64f;
    float pr = 1.6f;
    dl->AddCircle({c.x, c.y - d}, pr, col, 10, 1.0f);
    dl->AddCircle({c.x + d, c.y}, pr, col, 10, 1.0f);
    dl->AddCircle({c.x, c.y + d}, pr, col, 10, 1.0f);
    dl->AddCircle({c.x - d, c.y}, pr, col, 10, 1.0f);
    break;
  }

  case IconKind::WireframeMini: {
    float rr = r * 0.85f;
    ImVec2 t0(c.x, c.y - rr);
    ImVec2 t1(c.x + rr * 0.88f, c.y + rr * 0.72f);
    ImVec2 t2(c.x - rr * 0.88f, c.y + rr * 0.72f);
    dl->AddTriangle(t0, t1, t2, col, 1.15f);
    ImVec2 m01((t0.x + t1.x) * 0.5f, (t0.y + t1.y) * 0.5f);
    ImVec2 m12((t1.x + t2.x) * 0.5f, (t1.y + t2.y) * 0.5f);
    ImVec2 m20((t2.x + t0.x) * 0.5f, (t2.y + t0.y) * 0.5f);
    dl->AddTriangle(m01, m12, m20, col, 0.95f);
    break;
  }

  case IconKind::SoloTarget: {
    dl->AddCircle(c, r * 0.76f, col, 16, 1.15f);
    dl->AddCircleFilled(c, r * 0.30f, col, 12);
    break;
  }

  case IconKind::CloseX: {
    float d = r * 0.62f;
    dl->AddLine({c.x - d, c.y - d}, {c.x + d, c.y + d}, col, 1.3f);
    dl->AddLine({c.x + d, c.y - d}, {c.x - d, c.y + d}, col, 1.3f);
    break;
  }

  case IconKind::Search: {
    float rr = r * 0.56f;
    ImVec2 lc(c.x - r * 0.16f, c.y - r * 0.16f);
    dl->AddCircle(lc, rr, col, 16, 1.3f);
    dl->AddLine({lc.x + rr * 0.72f, lc.y + rr * 0.72f}, {c.x + r * 0.78f, c.y + r * 0.78f}, col,
                1.4f);
    break;
  }

  case IconKind::EyeAll:
  case IconKind::EyeNone: {
    float w = r * 0.92f, h = r * 0.55f;
    ImVec2 l(c.x - w, c.y), ri(c.x + w, c.y);
    dl->AddBezierQuadratic(l, {c.x, c.y - h * 1.4f}, ri, col, 1.25f, 12);
    dl->AddBezierQuadratic(l, {c.x, c.y + h * 1.4f}, ri, col, 1.25f, 12);
    if (kind == IconKind::EyeAll) {
      dl->AddCircleFilled(c, r * 0.30f, col, 12);
    } else {
      dl->AddLine({c.x - w * 0.75f, c.y + h * 0.95f}, {c.x + w * 0.75f, c.y - h * 0.95f}, col,
                  1.3f);
    }
    break;
  }

  case IconKind::LayersTab: {
    float dx = r * 0.90f;
    ImVec2 top[4] = {{c.x, c.y - r * 0.72f}, {c.x + dx, c.y - r * 0.30f},
                     {c.x, c.y + r * 0.12f}, {c.x - dx, c.y - r * 0.30f}};
    dl->AddConvexPolyFilled(top, 4, col);
    ImVec2 mid[3] = {{c.x - dx, c.y + r * 0.14f}, {c.x, c.y + r * 0.56f},
                     {c.x + dx, c.y + r * 0.14f}};
    dl->AddPolyline(mid, 3, col, ImDrawFlags_None, std::max(1.3f, r * 0.20f));
    ImVec2 bot[3] = {{c.x - dx, c.y + r * 0.48f}, {c.x, c.y + r * 0.90f},
                     {c.x + dx, c.y + r * 0.48f}};
    dl->AddPolyline(bot, 3, col, ImDrawFlags_None, std::max(1.3f, r * 0.20f));
    break;
  }

  case IconKind::RemoteSshTab: {
    float w = r * 0.96f;
    float h = r * 0.70f;
    float t = std::max(1.3f, r * 0.19f);
    ImVec2 p0(c.x - w, c.y - h - r * 0.10f);
    ImVec2 p1(c.x + w, c.y + h * 0.72f);
    dl->AddRect(p0, p1, col, 2.0f, 0, t);
    dl->AddLine({c.x, p1.y}, {c.x, c.y + r * 0.88f}, col, t);
    dl->AddLine({c.x - w * 0.48f, c.y + r * 0.88f}, {c.x + w * 0.48f, c.y + r * 0.88f}, col, t);
    float sy = (p0.y + p1.y) * 0.5f;
    ImVec2 chev[3] = {{c.x - w * 0.45f, sy - r * 0.22f}, {c.x - w * 0.15f, sy},
                      {c.x - w * 0.45f, sy + r * 0.22f}};
    dl->AddPolyline(chev, 3, col, ImDrawFlags_None, t * 0.95f);
    dl->AddLine({c.x + w * 0.05f, sy + r * 0.20f}, {c.x + w * 0.45f, sy + r * 0.20f}, col,
                t * 0.95f);
    break;
  }

  case IconKind::ServerMini: {
    float w = r * 0.88f;
    float h = r * 0.64f;
    float t = std::max(1.1f, r * 0.20f);
    ImVec2 p0(c.x - w, c.y - h - r * 0.08f);
    ImVec2 p1(c.x + w, c.y + h * 0.65f);
    dl->AddRect(p0, p1, col, 1.6f, 0, t);
    dl->AddLine({c.x, p1.y}, {c.x, c.y + r * 0.82f}, col, t);
    dl->AddLine({c.x - w * 0.45f, c.y + r * 0.82f}, {c.x + w * 0.45f, c.y + r * 0.82f}, col, t);
    break;
  }

  case IconKind::ChevronRight: {
    float t = std::max(1.2f, r * 0.26f);
    ImVec2 pts[3] = {{c.x - r * 0.28f, c.y - r * 0.58f}, {c.x + r * 0.34f, c.y},
                     {c.x - r * 0.28f, c.y + r * 0.58f}};
    dl->AddPolyline(pts, 3, col, ImDrawFlags_None, t);
    break;
  }

  case IconKind::ChevronDown: {
    float t = std::max(1.2f, r * 0.26f);
    ImVec2 pts[3] = {{c.x - r * 0.58f, c.y - r * 0.25f}, {c.x, c.y + r * 0.34f},
                     {c.x + r * 0.58f, c.y - r * 0.25f}};
    dl->AddPolyline(pts, 3, col, ImDrawFlags_None, t);
    break;
  }

  case IconKind::PlusMini: {
    float t = std::max(1.2f, r * 0.26f);
    float d = r * 0.68f;
    dl->AddLine({c.x - d, c.y}, {c.x + d, c.y}, col, t);
    dl->AddLine({c.x, c.y - d}, {c.x, c.y + d}, col, t);
    break;
  }

  case IconKind::RefreshMini: {
    float t = std::max(1.2f, r * 0.24f);
    float rad = r * 0.72f;
    dl->PathClear();
    dl->PathArcTo(c, rad, -0.35f, 4.95f, 18);
    dl->PathStroke(col, ImDrawFlags_None, t);
    ImVec2 tip(c.x + rad * std::cos(-0.35f), c.y + rad * std::sin(-0.35f));
    dl->AddLine(tip, {tip.x - r * 0.42f, tip.y - r * 0.08f}, col, t);
    dl->AddLine(tip, {tip.x + r * 0.06f, tip.y - r * 0.42f}, col, t);
    break;
  }

  case IconKind::DownloadAllMini: {
    float t = std::max(1.2f, r * 0.24f);
    dl->AddLine({c.x, c.y - r * 0.72f}, {c.x, c.y + r * 0.34f}, col, t);
    ImVec2 arr[3] = {{c.x - r * 0.46f, c.y - r * 0.06f}, {c.x, c.y + r * 0.38f},
                     {c.x + r * 0.46f, c.y - r * 0.06f}};
    dl->AddPolyline(arr, 3, col, ImDrawFlags_None, t);
    dl->AddLine({c.x - r * 0.68f, c.y + r * 0.74f}, {c.x + r * 0.68f, c.y + r * 0.74f}, col, t);
    break;
  }

  case IconKind::FolderUpMini: {
    float t = std::max(1.2f, r * 0.24f);
    dl->AddLine({c.x, c.y + r * 0.65f}, {c.x, c.y - r * 0.55f}, col, t);
    ImVec2 arr[3] = {{c.x - r * 0.48f, c.y - r * 0.08f}, {c.x, c.y - r * 0.58f},
                     {c.x + r * 0.48f, c.y - r * 0.08f}};
    dl->AddPolyline(arr, 3, col, ImDrawFlags_None, t);
    break;
  }
  }
}

void showDelayedTooltip(const char* label, const char* shortcut, const UiPalette& pal) {
  if (!label || !*label) return;
  if (!ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_NoSharedDelay)) return;

  const float s = getUiScale();
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * s, 4.5f * s));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 5.0f * s);
  ImGui::PushStyleColor(ImGuiCol_PopupBg, pal.popupBg);
  ImGui::PushStyleColor(ImGuiCol_Border, pal.dividerStrong);
  if (ImGui::BeginTooltip()) {
    if (gFonts.regular) ImGui::PushFont(gFonts.regular, 11.5f);
    ImGui::TextColored(pal.textPrimary, "%s", label);
    if (shortcut && *shortcut) {
      ImGui::SameLine(0.0f, 7.0f * s);
      if (gFonts.mono) ImGui::PushFont(gFonts.mono, 10.5f);
      ImGui::TextColored(pal.textMuted, "%s", shortcut);
      if (gFonts.mono) ImGui::PopFont();
    }
    if (gFonts.regular) ImGui::PopFont();
    ImGui::EndTooltip();
  }
  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar(2);
}

bool iconButton(const char* id, IconKind icon, float btnW, float btnH, float iconSize,
                const UiPalette& pal, bool active, bool danger, const char* tooltip,
                const char* shortcut, bool filledState) {
  ImVec2 pos = ImGui::GetCursorScreenPos();
  bool clicked = ImGui::InvisibleButton(id, ImVec2(btnW, btnH));
  bool hovered = ImGui::IsItemHovered();
  bool held = ImGui::IsItemActive();

  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

  ImGuiID itemId = ImGui::GetItemID();
  float hoverT = smoothAnim(itemId, hovered ? 1.0f : 0.0f, 18.0f);
  float pressT = smoothAnim(itemId ^ 0x5A3C11u, held ? 1.0f : 0.0f, 28.0f);
  float activeT = smoothAnim(itemId ^ 0x9E71B3u, active ? 1.0f : 0.0f, 16.0f);

  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p0 = pos;
  ImVec2 p1(pos.x + btnW, pos.y + btnH);

  // Smooth background fill (borderless ghost button)
  ImVec4 bgCol(0, 0, 0, 0);
  if (activeT > 0.005f) {
    bgCol = ImVec4(pal.accent.x, pal.accent.y, pal.accent.z, pal.accentSoft.w * activeT);
  }
  if (hoverT > 0.005f) {
    ImVec4 hCol = danger ? pal.dangerHoverBg : pal.surfaceHover;
    bgCol = lerpColor(bgCol, hCol, hoverT * (active ? 0.45f : 1.0f));
  }
  if (pressT > 0.005f) {
    bgCol = lerpColor(bgCol, pal.surfacePressed, pressT * 0.7f);
  }
  if (bgCol.w > 0.004f) {
    dl->AddRectFilled(p0, p1, colU32(bgCol), 5.0f);
  }

  // Smooth icon color + 1px click press micro-offset
  ImVec4 icCol = lerpColor(pal.iconDefault, danger ? pal.danger : pal.iconHovered, hoverT);
  if (activeT > 0.005f) {
    icCol = lerpColor(icCol, pal.accent, activeT);
  }
  ImVec2 center(pos.x + btnW * 0.5f, pos.y + btnH * 0.5f + pressT * 0.9f);
  drawVectorIcon(dl, icon, center, iconSize, colU32(icCol), filledState);

  if (tooltip) showDelayedTooltip(tooltip, shortcut, pal);
  return clicked;
}

bool segmentedControl(const char* id, int* currentIdx, const char* const* labels, int count,
                      float width, float height, const UiPalette& pal, bool darkMode) {
  if (count <= 0) return false;
  ImGui::PushID(id);
  ImVec2 pos = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();

  // Outer recessed trough (borderless)
  dl->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + height), colU32(pal.surfaceRecessed), 5.0f);

  const float pad = 2.0f;
  const float segW = (width - pad * 2.0f) / static_cast<float>(count);
  bool changed = false;

  // Smooth sliding active pill indicator
  ImGuiID animId = ImGui::GetID("##seg_slide");
  float targetIdx = (*currentIdx >= 0 && *currentIdx < count) ? static_cast<float>(*currentIdx) : -1.0f;
  if (targetIdx >= 0.0f) {
    float curSlide = smoothAnim(animId, targetIdx, 20.0f);
    ImVec2 s0(pos.x + pad + curSlide * segW, pos.y + pad);
    ImVec2 s1(s0.x + segW, pos.y + height - pad);
    dl->AddRectFilled(s0, s1, colU32(pal.surfaceRaised), 4.0f);
    if (!darkMode) {
      dl->AddRect(s0, s1, IM_COL32(0, 0, 0, 18), 4.0f, 0, 0.75f);
    }
  }

  for (int i = 0; i < count; ++i) {
    ImGui::PushID(i);
    ImVec2 sp(pos.x + pad + i * segW, pos.y + pad);
    ImGui::SetCursorScreenPos(sp);
    if (ImGui::InvisibleButton("##opt", ImVec2(segW, height - pad * 2.0f))) {
      if (*currentIdx != i) {
        *currentIdx = i;
        changed = true;
      }
    }
    bool hovered = ImGui::IsItemHovered();
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    bool isSel = (*currentIdx == i);
    if (hovered && !isSel) {
      dl->AddRectFilled(sp, ImVec2(sp.x + segW, sp.y + height - pad * 2.0f),
                        colU32(pal.surfaceHover), 4.0f);
    }

    ImVec4 txtCol = isSel ? pal.textPrimary : (hovered ? pal.textPrimary : pal.textSecondary);
    ImVec2 ts = ImGui::CalcTextSize(labels[i]);
    ImVec2 tp(sp.x + (segW - ts.x) * 0.5f, sp.y + (height - pad * 2.0f - ts.y) * 0.5f);
    dl->AddText(tp, colU32(txtCol), labels[i]);
    ImGui::PopID();
  }

  // Advance layout cursor cleanly past the whole control
  ImGui::SetCursorScreenPos(pos);
  ImGui::Dummy(ImVec2(width, height));
  ImGui::PopID();
  return changed;
}

bool opacityScrubberPill(const char* id, float* value, float width, float height,
                         const UiPalette& pal, bool dimmed) {
  ImVec2 pos = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton(id, ImVec2(width, height));
  bool hovered = ImGui::IsItemHovered();
  bool active = ImGui::IsItemActive();

  if (hovered || active) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
  }

  bool changed = false;
  if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
    *value = (*value > 0.75f) ? 0.50f : 1.0f;
    changed = true;
  } else if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.5f)) {
    float dx = ImGui::GetIO().MouseDelta.x;
    float speed = ImGui::GetIO().KeyShift ? 0.002f : 0.007f;
    float next = std::clamp(*value + dx * speed, 0.0f, 1.0f);
    if (std::fabs(next - *value) > 1e-4f) {
      *value = next;
      changed = true;
    }
  }

  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p0 = pos;
  ImVec2 p1(pos.x + width, pos.y + height);

  float hoverT = smoothAnim(ImGui::GetItemID(), (hovered || active) ? 1.0f : 0.0f, 18.0f);
  float alphaScale = dimmed ? 0.45f : 1.0f;

  // Recessed trough
  dl->AddRectFilled(p0, p1, colU32(pal.surfaceRecessed, alphaScale), 4.0f);

  // Proportional progress fill bar inside the pill
  float frac = std::clamp(*value, 0.0f, 1.0f);
  if (frac > 0.01f) {
    ImVec4 fillCol = lerpColor(pal.accentFill, pal.accent, hoverT * 0.25f);
    dl->AddRectFilled(p0, ImVec2(p0.x + width * frac, p1.y), colU32(fillCol, alphaScale), 4.0f);
  }
  if (active) {
    dl->AddRect(p0, p1, colU32(pal.accent, 0.75f), 4.0f, 0, 1.0f);
  }

  // Tabular percentage readout
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(std::round(*value * 100.0f)));
  if (gFonts.mono) ImGui::PushFont(gFonts.mono, 10.5f);
  ImVec2 ts = ImGui::CalcTextSize(buf);
  ImVec2 tp(pos.x + (width - ts.x) * 0.5f, pos.y + (height - ts.y) * 0.5f);
  ImVec4 txtCol = dimmed ? pal.textMuted : lerpColor(pal.textSecondary, pal.textPrimary, hoverT);
  dl->AddText(tp, colU32(txtCol), buf);
  if (gFonts.mono) ImGui::PopFont();

  showDelayedTooltip(
      isChinese() ? "拖动调整不透明度（双击切换 50% / 100%）"
                  : "Drag to adjust opacity (Double-click: 50% / 100%)",
      nullptr, pal);
  return changed;
}

bool thinSlider(const char* id, float* value, float minVal, float maxVal, float width,
                const UiPalette& pal, bool logarithmic) {
  const float s = getUiScale();
  const float height = std::round(18.0f * s);
  ImVec2 pos = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton(id, ImVec2(width, height));
  bool hovered = ImGui::IsItemHovered();
  bool active = ImGui::IsItemActive();
  if (hovered || active) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

  auto valToNorm = [&](float v) -> float {
    v = std::clamp(v, minVal, maxVal);
    if (logarithmic && minVal > 0.0f && maxVal > minVal) {
      return std::log(v / minVal) / std::log(maxVal / minVal);
    }
    return (maxVal > minVal) ? ((v - minVal) / (maxVal - minVal)) : 0.0f;
  };
  auto normToVal = [&](float t) -> float {
    t = std::clamp(t, 0.0f, 1.0f);
    if (logarithmic && minVal > 0.0f && maxVal > minVal) {
      return minVal * std::pow(maxVal / minVal, t);
    }
    return minVal + t * (maxVal - minVal);
  };

  const float padX = 5.0f * s;
  const float trackW = std::max(10.0f, width - padX * 2.0f);
  bool changed = false;
  if (active) {
    float t = (ImGui::GetIO().MousePos.x - (pos.x + padX)) / trackW;
    float next = normToVal(t);
    if (std::fabs(next - *value) > 1e-6f) {
      *value = next;
      changed = true;
    }
  }

  float norm = valToNorm(*value);
  float hoverT = smoothAnim(ImGui::GetItemID(), (hovered || active) ? 1.0f : 0.0f, 18.0f);

  ImDrawList* dl = ImGui::GetWindowDrawList();
  float cy = pos.y + height * 0.5f;
  float x0 = pos.x + padX;
  float x1 = x0 + trackW;
  float kx = x0 + trackW * norm;
  float halfTrack = std::max(1.2f, 1.5f * s);

  // Background track
  dl->AddRectFilled({x0, cy - halfTrack}, {x1, cy + halfTrack}, colU32(pal.surfaceRecessed),
                    halfTrack);
  // Active fill
  if (kx > x0 + 0.5f) {
    dl->AddRectFilled({x0, cy - halfTrack}, {kx, cy + halfTrack}, colU32(pal.accent), halfTrack);
  }
  // Crisp circular thumb
  float thumbR = (4.6f + hoverT * 0.8f) * s;
  dl->AddCircleFilled({kx, cy}, thumbR + 1.0f, IM_COL32(0, 0, 0, 40), 16);
  dl->AddCircleFilled({kx, cy}, thumbR, colU32(lerpColor(pal.accent, ImVec4(1, 1, 1, 1), 0.25f)),
                      16);
  return changed;
}

bool macToggleSwitch(const char* id, bool* value, const UiPalette& pal) {
  const float s = getUiScale();
  const float w = std::round(30.0f * s), h = std::round(16.0f * s);
  ImVec2 pos = ImGui::GetCursorScreenPos();
  bool clicked = ImGui::InvisibleButton(id, ImVec2(w, h));
  if (clicked) *value = !(*value);
  if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

  float t = smoothAnim(ImGui::GetItemID(), *value ? 1.0f : 0.0f, 18.0f);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec4 bg = lerpColor(pal.surfaceRecessed, pal.accent, t);
  dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), colU32(bg), h * 0.5f);
  if (t < 0.5f) {
    dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), colU32(pal.dividerStrong, 0.75f), h * 0.5f, 0,
                0.8f);
  }

  float inset = std::max(1.8f, 2.0f * s);
  float r = h * 0.5f - inset;
  float kx = pos.x + r + inset + t * (w - h);
  float cy = pos.y + h * 0.5f;
  dl->AddCircleFilled({kx, cy + 0.5f}, r, IM_COL32(0, 0, 0, 35), 16);
  dl->AddCircleFilled({kx, cy}, r, IM_COL32(255, 255, 255, 245), 16);
  return clicked;
}

bool flatCheckbox(const char* id, const char* label, bool* value, const UiPalette& pal) {
  const float s = getUiScale();
  const float box = std::round(14.0f * s);
  const float gap = std::round(7.0f * s);
  ImVec2 ts = ImGui::CalcTextSize(label);
  const float totalW = box + gap + ts.x;
  const float totalH = std::max(box, ts.y) + 2.0f;

  ImVec2 pos = ImGui::GetCursorScreenPos();
  bool clicked = ImGui::InvisibleButton(id, ImVec2(totalW, totalH));
  if (clicked) *value = !(*value);
  bool hov = ImGui::IsItemHovered();
  if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

  float t = smoothAnim(ImGui::GetItemID(), *value ? 1.0f : 0.0f, 20.0f);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  float by = pos.y + (totalH - box) * 0.5f;
  ImVec2 b0(pos.x, by);
  ImVec2 b1(pos.x + box, by + box);

  ImVec4 fill = lerpColor(pal.surfaceRecessed, pal.accent, t);
  dl->AddRectFilled(b0, b1, colU32(fill), 3.5f * s);
  if (t < 0.5f) {
    dl->AddRect(b0, b1, colU32(hov ? pal.textMuted : pal.dividerStrong), 3.5f * s, 0, 1.0f);
  }
  if (t > 0.15f) {
    ImU32 chkCol = IM_COL32(255, 255, 255, static_cast<int>(255 * t));
    ImVec2 p0(b0.x + box * 0.23f, b0.y + box * 0.51f);
    ImVec2 p1(b0.x + box * 0.41f, b0.y + box * 0.71f);
    ImVec2 p2(b0.x + box * 0.77f, b0.y + box * 0.30f);
    dl->AddLine(p0, p1, chkCol, std::max(1.4f, 1.6f * s));
    dl->AddLine(p1, p2, chkCol, std::max(1.4f, 1.6f * s));
  }
  dl->AddText(ImVec2(pos.x + box + gap, pos.y + (totalH - ts.y) * 0.5f),
              colU32(hov ? pal.textPrimary : pal.textSecondary), label);
  return clicked;
}

bool scaleStepperControl(const char* id, float* value, float minVal, float maxVal, float step,
                         float width, float height, const UiPalette& pal, bool darkMode,
                         const char* tooltip) {
  ImGui::PushID(id);
  const float s = getUiScale();
  ImVec2 pos = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();

  // Outer recessed trough matching segmentedControl visual language
  dl->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + height), colU32(pal.surfaceRecessed), 5.0f);

  const float pad = 2.0f;
  const float btnW = std::round(height + 4.0f * s);
  const float innerH = height - pad * 2.0f;
  const float midW = std::max(36.0f * s, width - btnW * 2.0f - pad * 2.0f);
  bool changed = false;

  const bool canDec = (*value > minVal + 1e-3f);
  const bool canInc = (*value < maxVal - 1e-3f);

  // Left [-] button
  ImVec2 decP0(pos.x + pad, pos.y + pad);
  ImVec2 decP1(decP0.x + btnW, decP0.y + innerH);
  ImGui::SetCursorScreenPos(decP0);
  if (ImGui::InvisibleButton("##dec", ImVec2(btnW, innerH)) && canDec) {
    float next = std::clamp(std::round((*value - step) / step) * step, minVal, maxVal);
    if (std::fabs(next - *value) > 1e-4f) {
      *value = next;
      changed = true;
    }
  }
  bool decHov = ImGui::IsItemHovered();
  bool decAct = ImGui::IsItemActive();
  if (decHov && canDec) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  if (canDec && (decHov || decAct)) {
    dl->AddRectFilled(decP0, decP1,
                      colU32(decAct ? pal.surfacePressed : pal.surfaceRaised), 4.0f);
    if (!darkMode) dl->AddRect(decP0, decP1, IM_COL32(0, 0, 0, 18), 4.0f, 0, 0.75f);
  }
  {
    ImVec2 c((decP0.x + decP1.x) * 0.5f, (decP0.y + decP1.y) * 0.5f);
    float half = 3.8f * s;
    ImVec4 ic = canDec ? (decHov ? pal.textPrimary : pal.iconDefault) : pal.iconHidden;
    dl->AddLine(ImVec2(c.x - half, c.y), ImVec2(c.x + half, c.y), colU32(ic), 1.4f);
  }
  if (tooltip) showDelayedTooltip(tooltip, nullptr, pal);

  // Center percentage readout (double-click resets to 100%)
  ImVec2 midP0(decP1.x, decP0.y);
  ImVec2 midP1(midP0.x + midW, decP1.y);
  ImGui::SetCursorScreenPos(midP0);
  ImGui::InvisibleButton("##mid", ImVec2(midW, innerH));
  bool midHov = ImGui::IsItemHovered();
  if (midHov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  if (midHov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
    if (std::fabs(*value - 1.0f) > 1e-4f) {
      *value = 1.0f;
      changed = true;
    }
  }
  if (tooltip) showDelayedTooltip(tooltip, nullptr, pal);

  // Crisp subtle vertical hairlines separating - | 100% | +
  dl->AddLine(ImVec2(midP0.x + 0.5f, pos.y + 4.0f), ImVec2(midP0.x + 0.5f, pos.y + height - 4.0f),
              colU32(pal.divider), 1.0f);
  dl->AddLine(ImVec2(midP1.x - 0.5f, pos.y + 4.0f), ImVec2(midP1.x - 0.5f, pos.y + height - 4.0f),
              colU32(pal.divider), 1.0f);

  char buf[16];
  std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(std::round(*value * 100.0f)));
  if (gFonts.mono) ImGui::PushFont(gFonts.mono, 10.5f);
  ImVec2 ts = ImGui::CalcTextSize(buf);
  dl->AddText(ImVec2(midP0.x + (midW - ts.x) * 0.5f, midP0.y + (innerH - ts.y) * 0.5f),
              colU32(pal.textPrimary), buf);
  if (gFonts.mono) ImGui::PopFont();

  // Right [+] button
  ImVec2 incP0(midP1.x, decP0.y);
  ImVec2 incP1(pos.x + width - pad, decP1.y);
  ImGui::SetCursorScreenPos(incP0);
  if (ImGui::InvisibleButton("##inc", ImVec2(incP1.x - incP0.x, innerH)) && canInc) {
    float next = std::clamp(std::round((*value + step) / step) * step, minVal, maxVal);
    if (std::fabs(next - *value) > 1e-4f) {
      *value = next;
      changed = true;
    }
  }
  bool incHov = ImGui::IsItemHovered();
  bool incAct = ImGui::IsItemActive();
  if (incHov && canInc) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  if (canInc && (incHov || incAct)) {
    dl->AddRectFilled(incP0, incP1,
                      colU32(incAct ? pal.surfacePressed : pal.surfaceRaised), 4.0f);
    if (!darkMode) dl->AddRect(incP0, incP1, IM_COL32(0, 0, 0, 18), 4.0f, 0, 0.75f);
  }
  {
    ImVec2 c((incP0.x + incP1.x) * 0.5f, (incP0.y + incP1.y) * 0.5f);
    float half = 3.8f * s;
    ImVec4 ic = canInc ? (incHov ? pal.textPrimary : pal.iconDefault) : pal.iconHidden;
    dl->AddLine(ImVec2(c.x - half, c.y), ImVec2(c.x + half, c.y), colU32(ic), 1.4f);
    dl->AddLine(ImVec2(c.x, c.y - half), ImVec2(c.x, c.y + half), colU32(ic), 1.4f);
  }
  if (tooltip) showDelayedTooltip(tooltip, nullptr, pal);

  ImGui::SetCursorScreenPos(pos);
  ImGui::Dummy(ImVec2(width, height));
  ImGui::PopID();
  return changed;
}

void drawOrientationTriad(ImDrawList* dl, ImVec2 center, float radius, const glm::mat4& viewMat) {
  struct AxisInfo {
    glm::vec3 dir;
    ImU32 col;
    const char* label;
  };
  // Transform canonical X, Y, Z axes by the upper-left 3x3 rotation of viewMat
  AxisInfo axes[3] = {
      {glm::vec3(viewMat[0][0], viewMat[0][1], viewMat[0][2]), IM_COL32(235, 92, 92, 225), "X"},
      {glm::vec3(viewMat[1][0], viewMat[1][1], viewMat[1][2]), IM_COL32(94, 208, 128, 225), "Y"},
      {glm::vec3(viewMat[2][0], viewMat[2][1], viewMat[2][2]), IM_COL32(92, 152, 245, 225), "Z"},
  };

  // Sort back-to-front by view-space Z
  int order[3] = {0, 1, 2};
  std::sort(order, order + 3,
            [&](int a, int b) { return axes[a].dir.z < axes[b].dir.z; });

  if (gFonts.mono) ImGui::PushFont(gFonts.mono, 9.5f);
  for (int idx : order) {
    const auto& ax = axes[idx];
    ImVec2 end(center.x + ax.dir.x * radius, center.y - ax.dir.y * radius);
    dl->AddLine(center, end, ax.col, 1.4f);
    dl->AddCircleFilled(end, 2.0f, ax.col, 10);
    ImVec2 lblPos(center.x + ax.dir.x * (radius + 7.5f) - 3.0f,
                  center.y - ax.dir.y * (radius + 7.5f) - 5.0f);
    dl->AddText(lblPos, ax.col, ax.label);
  }
  dl->AddCircleFilled(center, 2.0f, IM_COL32(200, 208, 220, 160), 10);
  if (gFonts.mono) ImGui::PopFont();
}

} // namespace vitro
