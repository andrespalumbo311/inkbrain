#pragma once
#include <Arduino.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include "epd_canvas.h"
#include "ttf_renderer.h"
#include "ui_icons_aa.h"

extern EInkDisplay g_display;
extern PortraitCanvas g_canvas;
extern TtfMarkdownRenderer g_ttf;

extern uint8_t g_uiFontOffset;
extern uint8_t g_uiTheme;  // 0 = Classic, 1 = Astro Diner

// Hardware 3-tone grayscale helpers (PaperMonoDriver: grayPlane bit=1 renders solid mid-gray on light & dark)
inline void ui_clear_canvas(bool white = true) {
  g_canvas.clear(white);
  if (g_ttf.isReady()) g_ttf.clearGrayPlane();
}

inline void ui_present_frame(bool fullQuality = false) {
  if (g_ttf.isReady()) {
    g_display.displayGrayscaleBase(fullQuality ? EInkDisplay::FULL_REFRESH : EInkDisplay::FAST_REFRESH);
    g_display.copyGrayscaleLsbBuffers(g_ttf.grayPlane());
    g_display.copyGrayscaleMsbBuffers(g_ttf.grayPlane());
    g_display.displayGrayBuffer();
  } else {
    g_display.displayBuffer(fullQuality ? EInkDisplay::FULL_REFRESH : EInkDisplay::FAST_REFRESH);
  }
  g_display.controllerIdle();
}

inline void ui_draw_gray_pixel(int x, int y) {
  if (g_ttf.isReady()) {
    g_canvas.setPlaneBit(g_ttf.grayPlane(), x, y, true);
  } else {
    g_canvas.drawPixel(x, y, true);
  }
}

inline void ui_clear_gray_rect(int x, int y, int w, int h) {
  if (!g_ttf.isReady()) return;
  g_canvas.fillPlaneRect(g_ttf.grayPlane(), x, y, w, h, false);
}

inline void ui_draw_gray_hline(int x, int y, int w) {
  if (g_ttf.isReady()) {
    g_canvas.fillPlaneRect(g_ttf.grayPlane(), x, y, w, 1, true);
  } else {
    for (int i = 0; i < w; i += 2) g_canvas.drawPixel(x + i, y, true);
  }
}

inline void ui_draw_gray_vline(int x, int y, int h) {
  if (g_ttf.isReady()) {
    g_canvas.fillPlaneRect(g_ttf.grayPlane(), x, y, 1, h, true);
  } else {
    for (int j = 0; j < h; j += 2) g_canvas.drawPixel(x, y + j, true);
  }
}

// Exact SDF distance to a rounded rectangle centered at (0,0) with half-extents (hx, hy) and radius r.
inline float ui_sdf_rrect(float px, float py, float hx, float hy, float r) {
  float qx = std::fabs(px) - (hx - r);
  float qy = std::fabs(py) - (hy - r);
  float ox = std::max(qx, 0.0f);
  float oy = std::max(qy, 0.0f);
  return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

inline void ui_fill_aa_round_rect(int x, int y, int w, int h, int r, bool black = true) {
  if (w <= 0 || h <= 0) return;
  int maxR = std::min(w, h) / 2;
  if (r > maxR) r = maxR;
  if (r <= 1 || !g_ttf.isReady()) {
    g_canvas.fillRoundRect(x, y, w, h, r, black);
    return;
  }
  uint8_t* gp = g_ttf.grayPlane();
  // Fast interior fill (zero sqrt per pixel for the middle band)
  g_canvas.fillRect(x, y + r, w, h - 2 * r, black);
  ui_clear_gray_rect(x, y + r, w, h - 2 * r);
  g_canvas.fillRect(x + r, y, w - 2 * r, r, black);
  ui_clear_gray_rect(x + r, y, w - 2 * r, r);
  g_canvas.fillRect(x + r, y + h - r, w - 2 * r, r, black);
  ui_clear_gray_rect(x + r, y + h - r, w - 2 * r, r);

  // Smooth AA 4 corners only
  const float cx = (w - 1) * 0.5f;
  const float cy = (h - 1) * 0.5f;
  const float hx = w * 0.5f;
  const float hy = h * 0.5f;
  const float rf = static_cast<float>(r);
  auto paintCorner = [&](int x0, int y0) {
    for (int j = 0; j < r; ++j) {
      for (int i = 0; i < r; ++i) {
        int lx = x0 + i, ly = y0 + j;
        float d = ui_sdf_rrect((lx - x) - cx, (ly - y) - cy, hx, hy, rf);
        if (d <= -0.35f) {
          g_canvas.drawPixelClearGray(gp, lx, ly, black);
        } else if (d <= 0.35f) {
          g_canvas.setPlaneBit(gp, lx, ly, true);
        }
      }
    }
  };
  paintCorner(x, y);
  paintCorner(x + w - r, y);
  paintCorner(x, y + h - r);
  paintCorner(x + w - r, y + h - r);
}

inline void ui_fill_gray_round_rect(int x, int y, int w, int h, int r) {
  if (!g_ttf.isReady() || w <= 0 || h <= 0) return;
  uint8_t* gp = g_ttf.grayPlane();
  int maxR = std::min(w, h) / 2;
  if (r > maxR) r = maxR;
  g_canvas.fillPlaneRect(gp, x, y + r, w, h - 2 * r, true);
  g_canvas.fillPlaneRect(gp, x + r, y, w - 2 * r, r, true);
  g_canvas.fillPlaneRect(gp, x + r, y + h - r, w - 2 * r, r, true);
  if (r <= 0) return;
  const float cx = (w - 1) * 0.5f;
  const float cy = (h - 1) * 0.5f;
  const float hx = w * 0.5f;
  const float hy = h * 0.5f;
  const float rf = static_cast<float>(r);
  auto paintCorner = [&](int x0, int y0) {
    for (int j = 0; j < r; ++j) {
      for (int i = 0; i < r; ++i) {
        int lx = x0 + i, ly = y0 + j;
        if (ui_sdf_rrect((lx - x) - cx, (ly - y) - cy, hx, hy, rf) <= 0.15f) {
          g_canvas.setPlaneBit(gp, lx, ly, true);
        }
      }
    }
  };
  paintCorner(x, y);
  paintCorner(x + w - r, y);
  paintCorner(x, y + h - r);
  paintCorner(x + w - r, y + h - r);
}

inline void ui_draw_gray_round_rect(int x, int y, int w, int h, int r, int thickness = 1) {
  if (!g_ttf.isReady() || w <= 0 || h <= 0) return;
  uint8_t* gp = g_ttf.grayPlane();
  int maxR = std::min(w, h) / 2;
  if (r > maxR) r = maxR;
  const float t = static_cast<float>(thickness);
  // Straight edges
  for (int k = 0; k < thickness; ++k) {
    for (int i = r; i < w - r; ++i) {
      g_canvas.setPlaneBit(gp, x + i, y + k, true);
      g_canvas.setPlaneBit(gp, x + i, y + h - 1 - k, true);
    }
    for (int j = r; j < h - r; ++j) {
      g_canvas.setPlaneBit(gp, x + k, y + j, true);
      g_canvas.setPlaneBit(gp, x + w - 1 - k, y + j, true);
    }
  }
  // Smooth SDF corners (zero double-circle gaps!)
  const float cx = (w - 1) * 0.5f;
  const float cy = (h - 1) * 0.5f;
  const float hx = w * 0.5f;
  const float hy = h * 0.5f;
  const float rf = static_cast<float>(r);
  const int box = r + thickness + 1;
  auto strokeCorner = [&](int x0, int y0) {
    for (int j = 0; j < box; ++j) {
      for (int i = 0; i < box; ++i) {
        int lx = x0 + i, ly = y0 + j;
        if (lx < x || lx >= x + w || ly < y || ly >= y + h) continue;
        float d = ui_sdf_rrect((lx - x) - cx, (ly - y) - cy, hx, hy, rf);
        if (d <= 0.15f && d >= -(t + 0.15f)) {
          g_canvas.setPlaneBit(gp, lx, ly, true);
        }
      }
    }
  };
  strokeCorner(x, y);
  strokeCorner(x + w - box, y);
  strokeCorner(x, y + h - box);
  strokeCorner(x + w - box, y + h - box);
}


// ============================================================================
// Asymmetric Per-Corner SDF Rounded Rects (Astro Diner / Googie Geometry)
// ============================================================================
struct UiRadii {
  int tl = 0;
  int tr = 0;
  int br = 0;
  int bl = 0;

  static constexpr UiRadii uniform(int r) { return {r, r, r, r}; }
  static constexpr UiRadii pill() { return {999, 999, 999, 999}; }
  static constexpr UiRadii leftPill(int rRight) { return {999, rRight, rRight, 999}; }
  static constexpr UiRadii leaf(int rBig, int rSmall = 6) { return {rBig, rSmall, rBig, rSmall}; }
  static constexpr UiRadii visorBr(int r) { return {0, 0, r, 0}; }
};

inline UiRadii ui_clamp_radii(UiRadii r, int w, int h) {
  const int maxR = std::min(w, h) / 2;
  r.tl = std::clamp(r.tl, 0, maxR);
  r.tr = std::clamp(r.tr, 0, maxR);
  r.br = std::clamp(r.br, 0, maxR);
  r.bl = std::clamp(r.bl, 0, maxR);
  return r;
}

inline float ui_sdf_rrect_asym(float px, float py, float hx, float hy, const UiRadii& r) {
  const float rf = static_cast<float>((px < 0.0f) ? ((py < 0.0f) ? r.tl : r.bl)
                                                  : ((py < 0.0f) ? r.tr : r.br));
  const float qx = std::fabs(px) - hx + rf;
  const float qy = std::fabs(py) - hy + rf;
  const float ox = std::max(qx, 0.0f);
  const float oy = std::max(qy, 0.0f);
  return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - rf;
}

inline void ui_fill_aa_round_rect_asym(int x, int y, int w, int h, UiRadii r, bool black = true) {
  if (w <= 0 || h <= 0) return;
  r = ui_clamp_radii(r, w, h);
  if (!g_ttf.isReady() || (r.tl <= 1 && r.tr <= 1 && r.br <= 1 && r.bl <= 1)) {
    g_canvas.fillRect(x, y, w, h, black);
    ui_clear_gray_rect(x, y, w, h);
    return;
  }
  uint8_t* gp = g_ttf.grayPlane();
  const int topMax = std::max(r.tl, r.tr);
  const int botMax = std::max(r.bl, r.br);

  auto solidRect = [&](int rx, int ry, int rw, int rh) {
    if (rw > 0 && rh > 0) {
      g_canvas.fillRect(rx, ry, rw, rh, black);
      ui_clear_gray_rect(rx, ry, rw, rh);
    }
  };

  // Fast interior bands
  solidRect(x, y + topMax, w, h - topMax - botMax);
  solidRect(x + r.tl, y, w - r.tl - r.tr, topMax);
  solidRect(x, y + r.tl, r.tl, topMax - r.tl);
  solidRect(x + w - r.tr, y + r.tr, r.tr, topMax - r.tr);
  solidRect(x + r.bl, y + h - botMax, w - r.bl - r.br, botMax);
  solidRect(x, y + h - botMax, r.bl, botMax - r.bl);
  solidRect(x + w - r.br, y + h - botMax, r.br, botMax - r.br);

  // Smooth AA only on non-zero corners
  const float cx = (w - 1) * 0.5f;
  const float cy = (h - 1) * 0.5f;
  const float hx = w * 0.5f;
  const float hy = h * 0.5f;
  auto paintCorner = [&](int x0, int y0, int cr) {
    if (cr <= 0) return;
    for (int j = 0; j < cr; ++j) {
      for (int i = 0; i < cr; ++i) {
        int lx = x0 + i, ly = y0 + j;
        float d = ui_sdf_rrect_asym((lx - x) - cx, (ly - y) - cy, hx, hy, r);
        if (d <= -0.35f) {
          g_canvas.drawPixelClearGray(gp, lx, ly, black);
        } else if (d <= 0.35f) {
          g_canvas.setPlaneBit(gp, lx, ly, true);
        }
      }
    }
  };
  paintCorner(x, y, r.tl);
  paintCorner(x + w - r.tr, y, r.tr);
  paintCorner(x, y + h - r.bl, r.bl);
  paintCorner(x + w - r.br, y + h - r.br, r.br);
}

inline void ui_fill_gray_round_rect_asym(int x, int y, int w, int h, UiRadii r) {
  if (!g_ttf.isReady() || w <= 0 || h <= 0) return;
  uint8_t* gp = g_ttf.grayPlane();
  r = ui_clamp_radii(r, w, h);
  const int topMax = std::max(r.tl, r.tr);
  const int botMax = std::max(r.bl, r.br);

  g_canvas.fillPlaneRect(gp, x, y + topMax, w, h - topMax - botMax, true);
  g_canvas.fillPlaneRect(gp, x + r.tl, y, w - r.tl - r.tr, topMax, true);
  g_canvas.fillPlaneRect(gp, x, y + r.tl, r.tl, topMax - r.tl, true);
  g_canvas.fillPlaneRect(gp, x + w - r.tr, y + r.tr, r.tr, topMax - r.tr, true);
  g_canvas.fillPlaneRect(gp, x + r.bl, y + h - botMax, w - r.bl - r.br, botMax, true);
  g_canvas.fillPlaneRect(gp, x, y + h - botMax, r.bl, botMax - r.bl, true);
  g_canvas.fillPlaneRect(gp, x + w - r.br, y + h - botMax, r.br, botMax - r.br, true);

  const float cx = (w - 1) * 0.5f;
  const float cy = (h - 1) * 0.5f;
  const float hx = w * 0.5f;
  const float hy = h * 0.5f;
  auto paintCorner = [&](int x0, int y0, int cr) {
    if (cr <= 0) return;
    for (int j = 0; j < cr; ++j) {
      for (int i = 0; i < cr; ++i) {
        int lx = x0 + i, ly = y0 + j;
        if (ui_sdf_rrect_asym((lx - x) - cx, (ly - y) - cy, hx, hy, r) <= 0.15f) {
          g_canvas.setPlaneBit(gp, lx, ly, true);
        }
      }
    }
  };
  paintCorner(x, y, r.tl);
  paintCorner(x + w - r.tr, y, r.tr);
  paintCorner(x, y + h - r.bl, r.bl);
  paintCorner(x + w - r.br, y + h - r.br, r.br);
}

inline void ui_draw_thick_round_rect_asym(int x, int y, int w, int h, UiRadii r,
                                          int thickness = 2, bool black = true) {
  if (w <= 0 || h <= 0) return;
  r = ui_clamp_radii(r, w, h);
  if (!g_ttf.isReady()) {
    g_canvas.drawRect(x, y, w, h, black);
    return;
  }
  uint8_t* gp = g_ttf.grayPlane();
  // Crisp straight edges between corner radii (byte-level)
  auto solidEdge = [&](int rx, int ry, int rw, int rh) {
    if (rw > 0 && rh > 0) {
      g_canvas.fillRect(rx, ry, rw, rh, black);
      g_canvas.fillPlaneRect(gp, rx, ry, rw, rh, false);
    }
  };
  solidEdge(x + r.tl, y, w - r.tr - r.tl, thickness);
  solidEdge(x + r.bl, y + h - thickness, w - r.br - r.bl, thickness);
  solidEdge(x, y + r.tl, thickness, h - r.bl - r.tl);
  solidEdge(x + w - thickness, y + r.tr, thickness, h - r.br - r.tr);
  const float cx = (w - 1) * 0.5f;
  const float cy = (h - 1) * 0.5f;
  const float hx = w * 0.5f;
  const float hy = h * 0.5f;
  const float t = static_cast<float>(thickness);
  auto strokeCorner = [&](int x0, int y0, int cr) {
    if (cr <= 0) return;
    int box = cr + thickness + 1;
    for (int j = 0; j < box; ++j) {
      for (int i = 0; i < box; ++i) {
        int lx = x0 + i, ly = y0 + j;
        if (lx < x || lx >= x + w || ly < y || ly >= y + h) continue;
        float d = ui_sdf_rrect_asym((lx - x) - cx, (ly - y) - cy, hx, hy, r);
        if (d <= -0.15f && d >= -(t - 0.15f)) {
          g_canvas.drawPixelClearGray(gp, lx, ly, black);
        } else if (d <= 0.40f && d >= -(t + 0.40f)) {
          g_canvas.setPlaneBit(gp, lx, ly, true);
        }
      }
    }
  };
  strokeCorner(x, y, r.tl);
  strokeCorner(x + w - (r.tr + thickness + 1), y, r.tr);
  strokeCorner(x, y + h - (r.bl + thickness + 1), r.bl);
  strokeCorner(x + w - (r.br + thickness + 1), y + h - (r.br + thickness + 1), r.br);
}

inline void ui_draw_gray_round_rect_asym(int x, int y, int w, int h, UiRadii r, int thickness = 1) {
  if (!g_ttf.isReady() || w <= 0 || h <= 0) return;
  uint8_t* gp = g_ttf.grayPlane();
  r = ui_clamp_radii(r, w, h);
  const float t = static_cast<float>(thickness);
  for (int k = 0; k < thickness; ++k) {
    for (int i = r.tl; i < w - r.tr; ++i) g_canvas.setPlaneBit(gp, x + i, y + k, true);
    for (int i = r.bl; i < w - r.br; ++i) g_canvas.setPlaneBit(gp, x + i, y + h - 1 - k, true);
    for (int j = r.tl; j < h - r.bl; ++j) g_canvas.setPlaneBit(gp, x + k, y + j, true);
    for (int j = r.tr; j < h - r.br; ++j) g_canvas.setPlaneBit(gp, x + w - 1 - k, y + j, true);
  }
  const float cx = (w - 1) * 0.5f;
  const float cy = (h - 1) * 0.5f;
  const float hx = w * 0.5f;
  const float hy = h * 0.5f;
  auto strokeCorner = [&](int x0, int y0, int cr) {
    if (cr <= 0) return;
    int box = cr + thickness + 1;
    for (int j = 0; j < box; ++j) {
      for (int i = 0; i < box; ++i) {
        int lx = x0 + i, ly = y0 + j;
        if (lx < x || lx >= x + w || ly < y || ly >= y + h) continue;
        float d = ui_sdf_rrect_asym((lx - x) - cx, (ly - y) - cy, hx, hy, r);
        if (d <= 0.15f && d >= -(t + 0.15f)) {
          g_canvas.setPlaneBit(gp, lx, ly, true);
        }
      }
    }
  };
  strokeCorner(x, y, r.tl);
  strokeCorner(x + w - (r.tr + thickness + 1), y, r.tr);
  strokeCorner(x, y + h - (r.bl + thickness + 1), r.bl);
  strokeCorner(x + w - (r.br + thickness + 1), y + h - (r.br + thickness + 1), r.br);
}

inline int ui_scale_px(int scale) {
  int off = static_cast<int>(g_uiFontOffset);
  if (scale >= 4) return 36 + off;
  if (scale == 3) return 26 + off;
  if (scale == 2) return 20 + off;
  return 14 + (off / 2);
}

inline int ui_measure_width(const char* s, int scale) {
  if (!s) return 0;
  if (g_ttf.isReady()) {
    return g_ttf.measureTextWidth(s, ui_scale_px(scale));
  }
  return static_cast<int>(strlen(s)) * 6 * scale;
}

inline int ui_text_height(int scale) {
  if (g_ttf.isReady()) return ui_scale_px(scale);
  return 8 * scale;
}

inline int ui_text_y_for_center(int centerY, const char* s, int scale, FontRole role = FontRole::REGULAR) {
  if (!g_ttf.isReady()) return centerY - (8 * scale) / 2;
  int top = 0, bot = ui_scale_px(scale);
  g_ttf.measureTextInkY(s, ui_scale_px(scale), role, top, bot);
  return centerY - (top + bot) / 2;
}

inline void ui_draw_text_centered(int x, int y, int w, int h, const char* s, int scale = 2, bool black = true) {
  int tw = ui_measure_width(s, scale);
  int tx = x + (w - tw) / 2;
  int ty = ui_text_y_for_center(y + h / 2, s, scale, FontRole::REGULAR);
  g_canvas.drawText(tx, ty, s, scale, black);
}

inline void ui_draw_text_wrapped_centered(int x, int y, int w, int h, const String& s, int scale = 2, bool black = true) {
  const int maxW = w - 24;
  std::vector<String> lines;
  String cur;
  size_t i = 0;
  while (i < s.length()) {
    while (i < s.length() && (s[i] == ' ' || s[i] == '\r' || s[i] == '\n')) i++;
    if (i >= s.length()) break;
    size_t start = i;
    while (i < s.length() && s[i] != ' ' && s[i] != '\r' && s[i] != '\n') i++;
    String word = s.substring(start, i);
    String candidate = cur.isEmpty() ? word : (cur + " " + word);
    if (!cur.isEmpty() && ui_measure_width(candidate.c_str(), scale) > maxW) {
      lines.push_back(cur);
      cur = word;
    } else {
      cur = candidate;
    }
  }
  if (!cur.isEmpty()) lines.push_back(cur);
  if (lines.empty()) return;

  const int th = ui_text_height(scale);
  const int gap = 4;
  const int totalH = static_cast<int>(lines.size()) * th + (static_cast<int>(lines.size()) - 1) * gap;
  const int startY = y + std::max(6, (h - totalH) / 2);
  for (size_t idx = 0; idx < lines.size(); ++idx) {
    int lw = ui_measure_width(lines[idx].c_str(), scale);
    int tx = x + std::max(8, (w - lw) / 2);
    int ty = startY + static_cast<int>(idx) * (th + gap);
    g_canvas.drawText(tx, ty, lines[idx].c_str(), scale, black);
  }
}

// 16x16 1-bit icons (2 bytes per row, MSB first)
static const uint16_t ICON_MIC_16[16] = {
  0x03C0, 0x07E0, 0x07E0, 0x07E0, 0x07E0, 0x07E0, 0x1FF8, 0x1818,
  0x0FF0, 0x03C0, 0x0180, 0x0180, 0x07E0, 0x0000, 0x0000, 0x0000
};

static const uint16_t ICON_ASK_16[16] = {
  0x07E0, 0x1FF8, 0x381C, 0x300C, 0x001C, 0x0078, 0x01E0, 0x0180,
  0x0180, 0x0000, 0x0180, 0x0180, 0x0000, 0x0000, 0x0000, 0x0000
};

static const uint16_t ICON_FOLDER_16[16] = {
  0x0000, 0x0000, 0x3E00, 0x7F00, 0xFFFF, 0xC003, 0xC003, 0xC003,
  0xC003, 0xC003, 0xC003, 0xC003, 0xFFFF, 0x0000, 0x0000, 0x0000
};

static const uint16_t ICON_FILE_16[16] = {
  0x0000, 0x3FE0, 0x2030, 0x2028, 0x203C, 0x2004, 0x27E4, 0x2004,
  0x27E4, 0x2004, 0x27E4, 0x2004, 0x2004, 0x3FFC, 0x0000, 0x0000
};

static const uint16_t ICON_SYNC_16[16] = {
  0x03C0, 0x0FF0, 0x1C38, 0x381E, 0x300E, 0x0000, 0x0000, 0x700C,
  0x781C, 0x1C38, 0x0FF0, 0x03C0, 0x0000, 0x0000, 0x0000, 0x0000
};

static const uint16_t ICON_WIFI_16[16] = {
  0x0000, 0x0FF0, 0x3FFC, 0x700E, 0x43C2, 0x0FF0, 0x1C38, 0x0000,
  0x03C0, 0x07E0, 0x0000, 0x0180, 0x0180, 0x0000, 0x0000, 0x0000
};

static const uint16_t ICON_USB_16[16] = {
  0x0180, 0x03C0, 0x07E0, 0x0180, 0x0180, 0x3198, 0x3198, 0x3180,
  0x1D80, 0x07C0, 0x01E0, 0x0180, 0x0180, 0x03C0, 0x03C0, 0x0000
};

static const uint16_t ICON_CHIP_16[16] = {
  0x2424, 0x2424, 0x7FFE, 0xC003, 0x9FF9, 0x9FF9, 0x9FF9, 0x9FF9,
  0xC003, 0x7FFE, 0x2424, 0x2424, 0x0000, 0x0000, 0x0000, 0x0000
};

static const uint16_t ICON_CAL_16[16] = {
  0x0000, 0x0C30, 0x0C30, 0x7FFE, 0xFFFF, 0xC003, 0xFFFF, 0xC003,
  0xC003, 0xC003, 0xC003, 0xC003, 0xFFFF, 0x7FFE, 0x0000, 0x0000
};

static const uint16_t ICON_BAT_16[16] = {
  0x0000, 0x0000, 0x0000, 0x7FF0, 0xFFFC, 0xC00C, 0xDF8E, 0xDF8E,
  0xDF8E, 0xDF8E, 0xC00C, 0xFFFC, 0x7FF0, 0x0000, 0x0000, 0x0000
};

static const uint16_t ICON_BT_16[16] = {
  0x0180, 0x01C0, 0x01E0, 0x19B0, 0x0DB0, 0x07E0, 0x03C0, 0x03C0,
  0x07E0, 0x0DB0, 0x19B0, 0x01E0, 0x01C0, 0x0180, 0x0000, 0x0000
};

static const uint16_t ICON_CHECK_16[16] = {
  0x0000, 0x0000, 0x0006, 0x000E, 0x001C, 0x0038, 0x3070, 0x78E0,
  0x7DC0, 0x3F80, 0x1F00, 0x0E00, 0x0400, 0x0000, 0x0000, 0x0000
};

static const uint16_t ICON_STOP_16[16] = {
  0x0000, 0x0000, 0x3FFC, 0x3FFC, 0x3FFC, 0x3FFC, 0x3FFC, 0x3FFC,
  0x3FFC, 0x3FFC, 0x3FFC, 0x3FFC, 0x3FFC, 0x3FFC, 0x0000, 0x0000
};

static const uint16_t ICON_MARK_16[16] = {
  0x0000, 0x3FFC, 0x3FFC, 0x300C, 0x300C, 0x300C, 0x300C, 0x300C,
  0x300C, 0x300C, 0x318C, 0x33CC, 0x37EC, 0x3C3C, 0x300C, 0x0000
};

inline void ui_draw_dotted_hline(int x, int y, int w, bool black = true) {
  if (g_ttf.isReady()) {
    ui_draw_gray_hline(x, y, w);
  } else {
    for (int i = 0; i < w; i += 2) {
      g_canvas.drawPixel(x + i, y, black);
    }
  }
}

inline void ui_draw_dotted_vline(int x, int y, int h, bool black = true) {
  if (g_ttf.isReady()) {
    ui_draw_gray_vline(x, y, h);
  } else {
    for (int j = 0; j < h; j += 2) {
      g_canvas.drawPixel(x, y + j, black);
    }
  }
}

inline void ui_fill_round_rect_right(int x, int y, int w, int h, int r, bool black = true) {
  if (w <= 0 || h <= 0) return;
  if (r <= 0) {
    g_canvas.fillRect(x, y, w, h, black);
    return;
  }
  int maxR = ((w < h) ? w : h) / 2;
  if (r > maxR) r = maxR;
  g_canvas.fillRect(x, y, w - r, h, black);
  g_canvas.fillCircleHelper(x + w - r - 1, y + r, r, 1, h - 2 * r - 1, black);
}

inline void ui_draw_thick_round_rect(int x, int y, int w, int h, int r, int thickness = 2, bool black = true) {
  if (w <= 0 || h <= 0) return;
  int maxR = std::min(w, h) / 2;
  if (r > maxR) r = maxR;
  if (!g_ttf.isReady() || r <= 1) {
    for (int t = 0; t < thickness; ++t) {
      g_canvas.drawRoundRect(x + t, y + t, w - 2 * t, h - 2 * t, std::max(0, r - t), black);
    }
    return;
  }
  uint8_t* gp = g_ttf.grayPlane();
  // Crisp straight edges
  for (int k = 0; k < thickness; ++k) {
    for (int i = r; i < w - r; ++i) {
      g_canvas.drawPixel(x + i, y + k, black);
      g_canvas.setPlaneBit(gp, x + i, y + k, false);
      g_canvas.drawPixel(x + i, y + h - 1 - k, black);
      g_canvas.setPlaneBit(gp, x + i, y + h - 1 - k, false);
    }
    for (int j = r; j < h - r; ++j) {
      g_canvas.drawPixel(x + k, y + j, black);
      g_canvas.setPlaneBit(gp, x + k, y + j, false);
      g_canvas.drawPixel(x + w - 1 - k, y + j, black);
      g_canvas.setPlaneBit(gp, x + w - 1 - k, y + j, false);
    }
  }
  // Smooth SDF AA corners (zero double-circle notches!)
  const float cx = (w - 1) * 0.5f;
  const float cy = (h - 1) * 0.5f;
  const float hx = w * 0.5f;
  const float hy = h * 0.5f;
  const float rf = static_cast<float>(r);
  const float t = static_cast<float>(thickness);
  const int box = r + thickness + 1;
  auto strokeCorner = [&](int x0, int y0) {
    for (int j = 0; j < box; ++j) {
      for (int i = 0; i < box; ++i) {
        int lx = x0 + i, ly = y0 + j;
        if (lx < x || lx >= x + w || ly < y || ly >= y + h) continue;
        float d = ui_sdf_rrect((lx - x) - cx, (ly - y) - cy, hx, hy, rf);
        if (d <= -0.15f && d >= -(t - 0.15f)) {
          g_canvas.drawPixelClearGray(gp, lx, ly, black);
        } else if (d <= 0.40f && d >= -(t + 0.40f)) {
          g_canvas.setPlaneBit(gp, lx, ly, true);
        }
      }
    }
  };
  strokeCorner(x, y);
  strokeCorner(x + w - box, y);
  strokeCorner(x, y + h - box);
  strokeCorner(x + w - box, y + h - box);
}

inline int ui_measure_width_mono(const char* s, int scale) {
  if (!s) return 0;
  if (g_ttf.isReady()) return g_ttf.measureTextWidth(s, ui_scale_px(scale), FontRole::MONO);
  return static_cast<int>(strlen(s)) * 6 * scale;
}

inline void ui_draw_text_mono(int x, int y, const char* s, int scale = 1, bool black = true, bool mutedGray = false) {
  if (!s) return;
  if (g_ttf.isReady()) {
    g_ttf.drawTextLine(g_canvas, x, y, s, ui_scale_px(scale), black, false, mutedGray, FontRole::MONO);
  } else {
    g_canvas.drawText(x, y, s, scale, black);
  }
}

inline void ui_draw_text_mono_centered(int x, int y, int w, int h, const char* s, int scale = 1,
                                       bool black = true, bool mutedGray = false) {
  int tw = ui_measure_width_mono(s, scale);
  int ty = ui_text_y_for_center(y + h / 2, s, scale, FontRole::MONO);
  ui_draw_text_mono(x + (w - tw) / 2, ty, s, scale, black, mutedGray);
}

inline void ui_draw_text_mono_fit(int x, int y, int maxW, const char* s, int scale = 1,
                                  bool black = true, bool mutedGray = false) {
  if (!s || maxW <= 0) return;
  if (ui_measure_width_mono(s, scale) <= maxW) {
    ui_draw_text_mono(x, y, s, scale, black, mutedGray);
    return;
  }
  String str(s);
  while (str.length() > 1 && ui_measure_width_mono((str + "~").c_str(), scale) > maxW) {
    str.remove(str.length() - 1);
  }
  ui_draw_text_mono(x, y, (str + "~").c_str(), scale, black, mutedGray);
}

inline void ui_draw_text_muted(int x, int y, const char* s, int scale = 2) {
  if (!s) return;
  if (g_ttf.isReady()) {
    g_ttf.drawTextLine(g_canvas, x, y, s, ui_scale_px(scale), true, false, true);
  } else {
    g_canvas.drawText(x, y, s, scale, true);
  }
}

inline void ui_draw_text_muted_centered(int x, int y, int w, int h, const char* s, int scale = 2) {
  int tw = ui_measure_width(s, scale);
  int th = ui_text_height(scale);
  ui_draw_text_muted(x + (w - tw) / 2, y + (h - th) / 2, s, scale);
}

inline void ui_draw_text_muted_fit(int x, int y, int maxW, const char* s, int scale = 2) {
  if (!s || maxW <= 0) return;
  if (ui_measure_width(s, scale) <= maxW) {
    ui_draw_text_muted(x, y, s, scale);
    return;
  }
  String str(s);
  while (str.length() > 1 && ui_measure_width((str + "~").c_str(), scale) > maxW) {
    str.remove(str.length() - 1);
  }
  ui_draw_text_muted(x, y, (str + "~").c_str(), scale);
}

inline void ui_draw_text_bold(int x, int y, const char* s, int scale = 2, bool black = true) {
  if (!s) return;
  if (g_ttf.isReady()) {
    g_ttf.drawTextLine(g_canvas, x, y, s, ui_scale_px(scale), black, true, false, FontRole::BOLD);
  } else {
    g_canvas.drawText(x, y, s, scale, black);
    g_canvas.drawText(x + 1, y, s, scale, black);
  }
}

inline int ui_measure_width_bold(const char* s, int scale) {
  if (!s) return 0;
  if (g_ttf.isReady()) return g_ttf.measureTextWidth(s, ui_scale_px(scale), FontRole::BOLD);
  return ui_measure_width(s, scale) + static_cast<int>(strlen(s));
}

inline void ui_draw_text_bold_centered(int x, int y, int w, int h, const char* s, int scale = 2, bool black = true) {
  int tw = ui_measure_width_bold(s, scale);
  int tx = x + (w - tw) / 2;
  int ty = ui_text_y_for_center(y + h / 2, s, scale, FontRole::BOLD);
  ui_draw_text_bold(tx, ty, s, scale, black);
}

inline void ui_draw_text_fit(int x, int y, int maxW, const char* s, int scale = 2, bool black = true) {
  if (!s || maxW <= 0) return;
  if (ui_measure_width(s, scale) <= maxW) {
    g_canvas.drawText(x, y, s, scale, black);
    return;
  }
  String str(s);
  while (str.length() > 1 && ui_measure_width((str + "~").c_str(), scale) > maxW) {
    str.remove(str.length() - 1);
  }
  g_canvas.drawText(x, y, (str + "~").c_str(), scale, black);
}

inline void ui_draw_text_bold_fit(int x, int y, int maxW, const char* s, int scale = 2, bool black = true) {
  if (!s || maxW <= 0) return;
  if (ui_measure_width_bold(s, scale) <= maxW) {
    ui_draw_text_bold(x, y, s, scale, black);
    return;
  }
  String str(s);
  while (str.length() > 1 && ui_measure_width_bold((str + "~").c_str(), scale) > maxW) {
    str.remove(str.length() - 1);
  }
  ui_draw_text_bold(x, y, (str + "~").c_str(), scale, black);
}

inline void ui_blit_icon_aa(int x, int y, const UiIconAA& ic, bool black, bool mutedGray = false) {
  uint8_t* gp = g_ttf.isReady() ? g_ttf.grayPlane() : nullptr;
  const int sz = ic.size;
  for (int r = 0; r < sz; ++r) {
    for (int c = 0; c < sz; ++c) {
      int idx = r * sz + c;
      uint8_t v = (ic.data[idx >> 2] >> ((3 - (idx & 3)) * 2)) & 0x03;
      if (v == 0) continue;
      if (mutedGray && gp) {
        if (v == 2) g_canvas.setPlaneBit(gp, x + c, y + r, true);
      } else if (v == 2) {
        g_canvas.drawPixel(x + c, y + r, black);
        if (gp) g_canvas.setPlaneBit(gp, x + c, y + r, false);
      } else if (gp) {
        g_canvas.setPlaneBit(gp, x + c, y + r, true);
      }
    }
  }
}

inline void ui_draw_icon16(int x, int y, const uint16_t* rows, int scale = 1, bool black = true, bool mutedGray = false) {
  // Crisp pre-rasterized 3-tone AA Lucide SVG icons (ui_icons_aa.h)
  if (scale >= 2) {
    if (rows == ICON_MIC_16)    { ui_blit_icon_aa(x, y, ICON_AA_MIC_32, black, mutedGray); return; }
    if (rows == ICON_SYNC_16)   { ui_blit_icon_aa(x, y, ICON_AA_SYNC_32, black, mutedGray); return; }
    if (rows == ICON_ASK_16)    { ui_blit_icon_aa(x, y, ICON_AA_ASK_32, black, mutedGray); return; }
    if (rows == ICON_FOLDER_16) { ui_blit_icon_aa(x, y, ICON_AA_FOLDER_32, black, mutedGray); return; }
    if (rows == ICON_FILE_16)   { ui_blit_icon_aa(x, y, ICON_AA_FILE_32, black, mutedGray); return; }
    if (rows == ICON_STOP_16)   { ui_blit_icon_aa(x, y, ICON_AA_STOP_32, black, mutedGray); return; }
    if (rows == ICON_MARK_16)   { ui_blit_icon_aa(x, y, ICON_AA_MARK_32, black, mutedGray); return; }
  } else {
    if (rows == ICON_CAL_16)    { ui_blit_icon_aa(x - 1, y - 1, ICON_AA_CAL_18, black, mutedGray); return; }
    if (rows == ICON_BAT_16)    { ui_blit_icon_aa(x - 4, y - 4, ICON_AA_BAT_24, black, mutedGray); return; }
    if (rows == ICON_BT_16)     { ui_blit_icon_aa(x - 1, y - 1, ICON_AA_BT_18, black, mutedGray); return; }
    if (rows == ICON_WIFI_16)   { ui_blit_icon_aa(x - 1, y - 1, ICON_AA_WIFI_18, black, mutedGray); return; }
    if (rows == ICON_CHIP_16)   { ui_blit_icon_aa(x - 1, y - 1, ICON_AA_CHIP_18, black, mutedGray); return; }
    if (rows == ICON_FOLDER_16) { ui_blit_icon_aa(x - 1, y - 1, ICON_AA_FOLDER_18, black, mutedGray); return; }
    if (rows == ICON_ASK_16)    { ui_blit_icon_aa(x - 1, y - 1, ICON_AA_ASK_18, black, mutedGray); return; }
    if (rows == ICON_SYNC_16)   { ui_blit_icon_aa(x - 1, y - 1, ICON_AA_SYNC_18, black, mutedGray); return; }
    if (rows == ICON_CHECK_16)  { ui_blit_icon_aa(x, y, ICON_AA_CHECK_16, black, mutedGray); return; }
  }
  for (int r = 0; r < 16; ++r) {
    uint16_t bits = rows[r];
    for (int c = 0; c < 16; ++c) {
      if (bits & (0x8000 >> c)) {
        if (scale <= 1) g_canvas.drawPixel(x + c, y + r, black);
        else g_canvas.fillRect(x + c * scale, y + r * scale, scale, scale, black);
      }
    }
  }
}

inline void ui_draw_btn_hint(int x, int y, const char* label, bool black = false) {
  int top = 0, bot = ui_text_height(1);
  if (g_ttf.isReady()) g_ttf.measureTextInkY(label, ui_scale_px(1), FontRole::MONO, top, bot);
  int inkCy = y + (top + bot) / 2;
  ui_blit_icon_aa(x, inkCy - 5, ICON_AA_TRI_LEFT_10, black, true);
  ui_draw_text_mono(x + 14, y, label, 1, black, true);
}

// Vertically-aligned right status cluster: [Bigger 24px Battery] [86%] [BT/WiFi] [Chevron]
// Every icon AND text glyph is optically centered on `barCy` using real ink-bbox metrics.
inline void ui_draw_status_right(int rightX, int barCy, uint8_t batteryPct,
                                 bool blePaired, bool wifiEnabled, bool showChev, bool black) {
  int cx = rightX;
  if (showChev) {
    cx -= 14;
    ui_blit_icon_aa(cx, barCy - 7, ICON_AA_CHEV_DOWN_14, black, false);
    cx -= 10;
  }
  if (blePaired) {
    cx -= 18;
    ui_blit_icon_aa(cx, barCy - 9, ICON_AA_BT_18, black, false);
    cx -= 10;
  } else if (wifiEnabled) {
    cx -= 18;
    ui_blit_icon_aa(cx, barCy - 9, ICON_AA_WIFI_18, black, false);
    cx -= 10;
  }
  char batBuf[12];
  snprintf(batBuf, sizeof(batBuf), "%u%%", static_cast<unsigned>(batteryPct));
  int bw = ui_measure_width_mono(batBuf, 1);
  cx -= bw;
  ui_draw_text_mono(cx, ui_text_y_for_center(barCy, batBuf, 1, FontRole::MONO), batBuf, 1, black, false);
  cx -= 6 + 24;
  ui_blit_icon_aa(cx, barCy - 12, ICON_AA_BAT_24, black, false);
}

// Standardized 2-line tile builder: draws rounded tile + optically centers both ink lines inside (y..y+h)
inline void ui_draw_tile_2line(int tx, int ty, int tw, int th, int r, bool active,
                               const char* top, const char* sub) {
  if (active) ui_fill_aa_round_rect(tx, ty, tw, th, r, false);
  else ui_draw_gray_round_rect(tx, ty, tw, th, r, 1);

  int tTop = 0, tBot = ui_text_height(2);
  int sTop = 0, sBot = ui_text_height(1);
  if (g_ttf.isReady()) {
    g_ttf.measureTextInkY("Ag", ui_scale_px(2), FontRole::BOLD, tTop, tBot);
    g_ttf.measureTextInkY("Ag", ui_scale_px(1), FontRole::MONO, sTop, sBot);
  }
  const int topInkH = tBot - tTop;
  const int subInkH = sBot - sTop;
  const int gap = 9;
  const int blockTop = ty + (th - (topInkH + gap + subInkH)) / 2;
  ui_draw_text_bold_fit(tx + 16, blockTop - tTop, tw - 32, top, 2, active);
  ui_draw_text_mono_fit(tx + 16, blockTop + topInkH + gap - sTop, tw - 32, sub, 1, active, false);
}

// Standardized button box builder: guarantees optically dead-center icon + text on every button
enum class UiBoxStyle : uint8_t { OUTLINE_2PX = 0, OUTLINE_1PX = 1, FILLED_BLACK = 2, FILLED_WHITE = 3, GRAY_OUTLINE_1PX = 4, GRAY_OUTLINE_2PX = 5 };

inline void ui_draw_box(int x, int y, int w, int h, int r, UiBoxStyle style,
                        const char* label, int textScale = 2, FontRole role = FontRole::BOLD) {
  bool textBlack = true;
  bool muted = false;
  switch (style) {
    case UiBoxStyle::OUTLINE_2PX:      ui_draw_thick_round_rect(x, y, w, h, r, 2, true);  textBlack = true;  break;
    case UiBoxStyle::OUTLINE_1PX:      ui_draw_thick_round_rect(x, y, w, h, r, 1, true);  textBlack = true;  break;
    case UiBoxStyle::FILLED_BLACK:     ui_fill_aa_round_rect(x, y, w, h, r, true);        textBlack = false; break;
    case UiBoxStyle::FILLED_WHITE:     ui_fill_aa_round_rect(x, y, w, h, r, false);       textBlack = true;  break;
    case UiBoxStyle::GRAY_OUTLINE_1PX: ui_draw_gray_round_rect(x, y, w, h, r, 1);         textBlack = false; break;
    case UiBoxStyle::GRAY_OUTLINE_2PX: ui_draw_gray_round_rect(x, y, w, h, r, 2);         textBlack = true; muted = true; break;
  }
  if (!label || !*label) return;
  if (role == FontRole::BOLD) ui_draw_text_bold_centered(x, y, w, h, label, textScale, textBlack);
  else if (role == FontRole::MONO) ui_draw_text_mono_centered(x, y, w, h, label, textScale, textBlack, muted);
  else ui_draw_text_centered(x, y, w, h, label, textScale, textBlack);
}

inline void ui_draw_icon_text_centered(int x, int y, int w, int h, const uint16_t* icon,
                                       int iconScale, const char* s, int textScale, bool black, bool bold = false) {
  int iconW = 16 * iconScale;
  int gap = 10;
  int tw = bold ? ui_measure_width_bold(s, textScale) : ui_measure_width(s, textScale);
  int totalW = iconW + gap + tw;
  int sx = x + (w - totalW) / 2;
  int cy = y + h / 2;
  int iy = cy - iconW / 2;
  int ty = ui_text_y_for_center(cy, s, textScale, bold ? FontRole::BOLD : FontRole::REGULAR);
  ui_draw_icon16(sx, iy, icon, iconScale, black);
  if (bold) ui_draw_text_bold(sx + iconW + gap, ty, s, textScale, black);
  else g_canvas.drawText(sx + iconW + gap, ty, s, textScale, black);
}

inline void ui_draw_icon_text_left(int x, int y, int h, const uint16_t* icon,
                                   int iconScale, const char* s, int textScale, bool black, bool bold = false) {
  int iconW = 16 * iconScale;
  int gap = 12;
  int cy = y + h / 2;
  int iy = cy - iconW / 2;
  int ty = ui_text_y_for_center(cy, s, textScale, bold ? FontRole::BOLD : FontRole::REGULAR);
  ui_draw_icon16(x, iy, icon, iconScale, black);
  if (bold) ui_draw_text_bold(x + iconW + gap, ty, s, textScale, black);
  else g_canvas.drawText(x + iconW + gap, ty, s, textScale, black);
}
