#pragma once

#include <Arduino.h>
#include <algorithm>
#include <cstdio>
#include <vector>

#include "epd_canvas.h"
#include "ttf_renderer.h"
#include "ui_icons.h"

// ============================================================================
// InkBrain PaperMono — Atomic Declarative UI Kit (Single Canonical Theme)
//
// Design Principles:
//   1. Design Tokens (ui::Tok) — zero magic layout numbers inside screens.
//   2. Exact 2D Ink Bounding Box Centering — every Button, Tile, StatusBar,
//      and ListRow centers actual rendered glyph ink in both X and Y.
//   3. Single Source of Truth — layout Rects drive BOTH drawing & hit-testing.
//   4. Reusable Archetypes — StatusBar, TopDeck, Button, Tile, SectionHeader,
//      ListRow are implemented ONCE and composed across all 12 screens.
// ============================================================================

namespace ui {

struct Tok {
  static constexpr int W = PortraitCanvas::WIDTH;    // 480
  static constexpr int H = PortraitCanvas::HEIGHT;   // 800
  static constexpr int PAD = 20;
  static constexpr int CONTENT_W = W - 2 * PAD;      // 440
  static constexpr int BAR_H = 52;                   // Sub-screen top bar
  static constexpr int DECK_BAR_H = 40;              // TopDeck slim status strip
  static constexpr int DECK_H = 242;                 // Full-bleed dark TopDeck
  static constexpr int FOOTER_Y = H - 78;            // 722
  static constexpr int FOOTER_H = 58;
  static constexpr int R_CARD = 10;
  static constexpr int R_BTN = 8;
  static constexpr int R_DRAWER = 20;
};

inline bool isAstro() { return g_uiTheme == 1; }

struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;

  int right() const { return x + w; }
  int bottom() const { return y + h; }
  int cx() const { return x + w / 2; }
  int cy() const { return y + h / 2; }

  Rect inset(int dx, int dy) const { return {x + dx, y + dy, w - 2 * dx, h - 2 * dy}; }
  bool contains(int px, int py) const {
    return px >= x && px < x + w && py >= y && py < y + h;
  }
};

// Declarative vertical stack layout cursor
struct VStack {
  int x;
  int y;
  int w;
  int gap;

  VStack(int x_, int y_, int w_, int gap_ = 10) : x(x_), y(y_), w(w_), gap(gap_) {}

  Rect next(int h) {
    Rect r{x, y, w, h};
    y += h + gap;
    return r;
  }
  void space(int dy) { y += dy; }
};

// Declarative equal-column horizontal split of a Rect
inline std::vector<Rect> hsplit(const Rect& parent, int cols, int gap = 12) {
  std::vector<Rect> out;
  if (cols <= 0) return out;
  int colW = (parent.w - (cols - 1) * gap) / cols;
  for (int i = 0; i < cols; ++i) {
    out.push_back({parent.x + i * (colW + gap), parent.y, colW, parent.h});
  }
  return out;
}

// ============================================================================
// Core 2D Ink-BBox Text Positioning (ALWAYS optically centered in X and Y!)
// ============================================================================

inline void drawTextCenteredIn(const Rect& r, const char* s, int scale,
                               FontRole role, bool black, bool mutedGray = false) {
  if (!s || !*s) return;
  if (!g_ttf.isReady()) {
    int tw = static_cast<int>(strlen(s)) * 6 * scale;
    g_canvas.drawText(r.cx() - tw / 2, r.cy() - (8 * scale) / 2, s, scale, black);
    return;
  }
  const int px = ui_scale_px(scale);
  TtfMarkdownRenderer::InkBox b = g_ttf.measureTextInkBox(s, px, role);
  // Place ink midpoint (minX+maxX)/2 at r.cx(), and (minY+maxY)/2 at r.cy()
  int drawX = r.cx() - (b.minX + b.maxX) / 2;
  int drawY = r.cy() - (b.minY + b.maxY) / 2;
  g_ttf.drawTextLine(g_canvas, drawX, drawY, s, px, black, role == FontRole::BOLD, mutedGray, role);
}

inline void drawTextLeftCenteredY(int x, int cy, int maxW, const char* s, int scale,
                                  FontRole role, bool black, bool mutedGray = false) {
  if (!s || !*s || maxW <= 0) return;
  const int px = ui_scale_px(scale);
  String fitted(s);
  if (g_ttf.isReady() && g_ttf.measureTextWidth(fitted.c_str(), px, role) > maxW) {
    while (fitted.length() > 1 && g_ttf.measureTextWidth((fitted + "~").c_str(), px, role) > maxW) {
      fitted.remove(fitted.length() - 1);
    }
    fitted += "~";
  }
  if (!g_ttf.isReady()) {
    g_canvas.drawText(x, cy - (8 * scale) / 2, fitted.c_str(), scale, black);
    return;
  }
  TtfMarkdownRenderer::InkBox b = g_ttf.measureTextInkBox(fitted.c_str(), px, role);
  int drawY = cy - (b.minY + b.maxY) / 2;
  g_ttf.drawTextLine(g_canvas, x, drawY, fitted.c_str(), px, black, role == FontRole::BOLD, mutedGray, role);
}

inline void drawTextRightCenteredY(int rightX, int cy, const char* s, int scale,
                                   FontRole role, bool black, bool mutedGray = false) {
  if (!s || !*s) return;
  const int px = ui_scale_px(scale);
  if (!g_ttf.isReady()) {
    int tw = static_cast<int>(strlen(s)) * 6 * scale;
    g_canvas.drawText(rightX - tw, cy - (8 * scale) / 2, s, scale, black);
    return;
  }
  TtfMarkdownRenderer::InkBox b = g_ttf.measureTextInkBox(s, px, role);
  int drawX = rightX - b.maxX;
  int drawY = cy - (b.minY + b.maxY) / 2;
  g_ttf.drawTextLine(g_canvas, drawX, drawY, s, px, black, role == FontRole::BOLD, mutedGray, role);
}

// ============================================================================
// Archetype 1: Button (Outline / Filled / Gray + optional left/right AA icon)
// ============================================================================

enum class BtnStyle : uint8_t {
  OUTLINE_2PX = 0,
  OUTLINE_1PX = 1,
  FILLED_BLACK = 2,
  FILLED_WHITE = 3,
  GRAY_OUTLINE_1PX = 4,
  GRAY_OUTLINE_2PX = 5,
};

inline void drawButton(const Rect& r, BtnStyle style, const char* label,
                       int scale = 2, FontRole role = FontRole::BOLD, int radius = Tok::R_CARD,
                       const UiIconAA* leftIcon = nullptr, const UiIconAA* rightIcon = nullptr) {
  bool textBlack = true;
  bool muted = false;
  const bool astroLeaf = isAstro() && (r.w > 46 || r.h > 46);
  const UiRadii btnR = astroLeaf
      ? UiRadii::leaf(r.h / 2, std::clamp(r.h / 8, 5, 7))
      : UiRadii::uniform(radius);
  switch (style) {
    case BtnStyle::OUTLINE_2PX:      ui_draw_thick_round_rect_asym(r.x, r.y, r.w, r.h, btnR, 2, true);  textBlack = true;  break;
    case BtnStyle::OUTLINE_1PX:      ui_draw_thick_round_rect_asym(r.x, r.y, r.w, r.h, btnR, 1, true);  textBlack = true;  break;
    case BtnStyle::FILLED_BLACK:     ui_fill_aa_round_rect_asym(r.x, r.y, r.w, r.h, btnR, true);        textBlack = false; break;
    case BtnStyle::FILLED_WHITE:     ui_fill_aa_round_rect_asym(r.x, r.y, r.w, r.h, btnR, false);       textBlack = true;  break;
    case BtnStyle::GRAY_OUTLINE_1PX: ui_draw_gray_round_rect_asym(r.x, r.y, r.w, r.h, btnR, 1);         textBlack = false; break;
    case BtnStyle::GRAY_OUTLINE_2PX: ui_draw_gray_round_rect_asym(r.x, r.y, r.w, r.h, btnR, 2);         textBlack = true; muted = true; break;
  }
  if (!label || !*label) return;

  if (!leftIcon && !rightIcon) {
    drawTextCenteredIn(r, label, scale, role, textBlack, muted);
    return;
  }

  const int px = ui_scale_px(scale);
  TtfMarkdownRenderer::InkBox b = g_ttf.isReady()
      ? g_ttf.measureTextInkBox(label, px, role)
      : TtfMarkdownRenderer::InkBox{0, static_cast<int>(strlen(label)) * 6 * scale, 0, 8 * scale};
  const int gap = 9;
  const int lw = leftIcon ? (leftIcon->size + gap) : 0;
  const int rw = rightIcon ? (gap + rightIcon->size) : 0;
  const int totalW = lw + b.width() + rw;
  int curX = r.cx() - totalW / 2;

  if (leftIcon) {
    ui_blit_icon_aa(curX, r.cy() - leftIcon->size / 2, *leftIcon, textBlack, muted);
    curX += lw;
  }
  int drawX = curX - b.minX;
  int drawY = r.cy() - (b.minY + b.maxY) / 2;
  if (g_ttf.isReady()) {
    g_ttf.drawTextLine(g_canvas, drawX, drawY, label, px, textBlack, role == FontRole::BOLD, muted, role);
  } else {
    g_canvas.drawText(curX, r.cy() - (8 * scale) / 2, label, scale, textBlack);
  }
  curX += b.width();
  if (rightIcon) {
    ui_blit_icon_aa(curX + gap, r.cy() - rightIcon->size / 2, *rightIcon, textBlack, muted);
  }
}

// ============================================================================
// Archetype 2: Tile (2-line Control Center tile with exact vertical ink centering)
// ============================================================================

inline void drawTile(const Rect& r, bool active, const char* title, const char* subtitle) {
  if (isAstro()) {
    const UiRadii tileR = UiRadii::leaf(22, 6);
    if (active) ui_fill_aa_round_rect_asym(r.x, r.y, r.w, r.h, tileR, false);
    else ui_draw_thick_round_rect_asym(r.x, r.y, r.w, r.h, tileR, 2, false);
  } else {
    if (active) ui_fill_aa_round_rect(r.x, r.y, r.w, r.h, Tok::R_CARD, false);
    else ui_draw_gray_round_rect(r.x, r.y, r.w, r.h, Tok::R_CARD, 1);
  }

  const int topPx = ui_scale_px(2);
  const int subPx = ui_scale_px(1);
  TtfMarkdownRenderer::InkBox tb = g_ttf.isReady() ? g_ttf.measureTextInkBox("Ag", topPx, FontRole::BOLD)
                                                   : TtfMarkdownRenderer::InkBox{0, 0, 0, 16};
  TtfMarkdownRenderer::InkBox sb = g_ttf.isReady() ? g_ttf.measureTextInkBox("Ag", subPx, FontRole::MONO)
                                                   : TtfMarkdownRenderer::InkBox{0, 0, 0, 10};
  const int gap = 9;
  const int totalH = tb.height() + gap + sb.height();
  const int topCenterY = r.cy() - totalH / 2 + tb.height() / 2;
  const int subCenterY = r.cy() + totalH / 2 - sb.height() / 2;

  drawTextLeftCenteredY(r.x + 16, topCenterY, r.w - 32, title, 2, FontRole::BOLD, active, false);
  drawTextLeftCenteredY(r.x + 16, subCenterY, r.w - 32, subtitle, 1, FontRole::MONO, active, false);
}

// ============================================================================
// Archetype 3: StatusBar (Single canonical dark top bar reused across ALL screens)
// ============================================================================

struct StatusBarConfig {
  const UiIconAA* leftIcon = nullptr;
  bool leftDot = false;           // Solid white recording indicator dot
  const char* leftText = "";
  bool showBattery = false;
  uint8_t batteryPct = 100;
  bool blePaired = false;
  bool wifiEnabled = false;
  bool showChevDown = false;
  bool showChevUp = false;
  const char* rightAction = nullptr;  // e.g. "BACK x" or "CLOSE"
  int height = Tok::DECK_BAR_H;       // 40 inside TopDeck, 52 on sub-screens
  bool bottomDivider = false;         // 2px white inset line at bottom
};

inline void drawStatusBar(const StatusBarConfig& cfg) {
  const int w = Tok::W;
  const int cy = cfg.height / 2;
  const bool astro = isAstro();
  const bool curvedSubBar = astro && (cfg.height == Tok::BAR_H) && !cfg.bottomDivider;
  if (curvedSubBar) {
    g_canvas.fillRect(0, 0, w, cfg.height, false);
    ui_clear_gray_rect(0, 0, w, cfg.height);
    ui_fill_aa_round_rect_asym(0, 0, w, cfg.height, UiRadii::visorBr(26), true);
  } else {
    g_canvas.fillRect(0, 0, w, cfg.height, true);
    ui_clear_gray_rect(0, 0, w, cfg.height);
  }

  int lx = Tok::PAD;
  if (cfg.leftDot) {
    g_canvas.fillRoundRect(lx, cy - 4, 8, 8, 4, false);
    lx += 16;
  } else if (cfg.leftIcon) {
    ui_blit_icon_aa(lx, cy - cfg.leftIcon->size / 2, *cfg.leftIcon, false, false);
    lx += cfg.leftIcon->size + 8;
  } else if (astro) {
    ui_blit_icon_aa(lx, cy - ICON_AA_STAR4_14.size / 2, ICON_AA_STAR4_14, false, false);
    lx += ICON_AA_STAR4_14.size + 8;
  }
  if (cfg.leftText && *cfg.leftText) {
    drawTextLeftCenteredY(lx, cy, 260, cfg.leftText, 1, FontRole::MONO, false, false);
  }

  const bool useRightPill = astro && !cfg.rightAction && cfg.showBattery && (cfg.height == Tok::DECK_BAR_H);
  const bool rightInkBlack = useRightPill;
  int rx = w - Tok::PAD;
  if (useRightPill) {
    // Compute exact pill width for battery + radio + chevron
    char batBuf[12];
    snprintf(batBuf, sizeof(batBuf), "%u%%", static_cast<unsigned>(cfg.batteryPct));
    const int px = ui_scale_px(1);
    TtfMarkdownRenderer::InkBox bb = g_ttf.isReady()
        ? g_ttf.measureTextInkBox(batBuf, px, FontRole::MONO)
        : TtfMarkdownRenderer::InkBox{0, 24, 0, 12};
    int contentW = ICON_AA_BAT_24.size + 6 + bb.width();
    if (cfg.blePaired || cfg.wifiEnabled) contentW += 8 + ICON_AA_BT_18.size;
    if (cfg.showChevDown) contentW += 8 + ICON_AA_CHEV_DOWN_14.size;
    const int pillW = contentW + 22;
    const int pillH = 26;
    const int pillX = w - Tok::PAD - pillW;
    const int pillY = cy - pillH / 2;
    ui_fill_aa_round_rect_asym(pillX, pillY, pillW, pillH, UiRadii::leaf(pillH / 2, 4), false);
    rx = pillX + pillW - 11;
  }

  if (cfg.showChevUp) {
    rx -= ICON_AA_CHEV_UP_14.size;
    ui_blit_icon_aa(rx, cy - ICON_AA_CHEV_UP_14.size / 2, ICON_AA_CHEV_UP_14, rightInkBlack, false);
    rx -= 8;
  } else if (cfg.showChevDown) {
    rx -= ICON_AA_CHEV_DOWN_14.size;
    ui_blit_icon_aa(rx, cy - ICON_AA_CHEV_DOWN_14.size / 2, ICON_AA_CHEV_DOWN_14, rightInkBlack, false);
    rx -= (useRightPill ? 8 : 10);
  }

  if (cfg.rightAction && *cfg.rightAction) {
    drawTextRightCenteredY(rx, cy, cfg.rightAction, 1, FontRole::MONO, false, false);
  } else if (cfg.showBattery) {
    if (cfg.blePaired) {
      rx -= ICON_AA_BT_18.size;
      ui_blit_icon_aa(rx, cy - ICON_AA_BT_18.size / 2, ICON_AA_BT_18, rightInkBlack, false);
      rx -= (useRightPill ? 8 : 10);
    } else if (cfg.wifiEnabled) {
      rx -= ICON_AA_WIFI_18.size;
      ui_blit_icon_aa(rx, cy - ICON_AA_WIFI_18.size / 2, ICON_AA_WIFI_18, rightInkBlack, false);
      rx -= (useRightPill ? 8 : 10);
    }
    char batBuf[12];
    snprintf(batBuf, sizeof(batBuf), "%u%%", static_cast<unsigned>(cfg.batteryPct));
    const int px = ui_scale_px(1);
    TtfMarkdownRenderer::InkBox bb = g_ttf.isReady()
        ? g_ttf.measureTextInkBox(batBuf, px, FontRole::MONO)
        : TtfMarkdownRenderer::InkBox{0, 24, 0, 12};
    drawTextRightCenteredY(rx, cy, batBuf, 1, FontRole::MONO, rightInkBlack, false);
    rx -= bb.width() + (useRightPill ? 6 : 8) + ICON_AA_BAT_24.size;
    ui_blit_icon_aa(rx, cy - ICON_AA_BAT_24.size / 2, ICON_AA_BAT_24, rightInkBlack, false);
  }

  if (cfg.bottomDivider && !astro) {
    g_canvas.fillRect(Tok::PAD, cfg.height - 2, Tok::CONTENT_W, 2, false);
  }
}

// ============================================================================
// Archetype 4: TopDeck (242px dark upper deck shared by Home/Rec/Ask/Reply/Vault)
// ============================================================================

struct DeckAction {
  const char* hint = "";
  const UiIconAA* icon = nullptr;
  const char* label = "";
  const UiIconAA* trailingIcon = nullptr;  // e.g. solid UP/DOWN triangle
};

inline Rect deckRightCardRect() { return {218, 48, 242, 178}; }

inline void drawTopDeckBase(const StatusBarConfig& bar, const DeckAction& topAct, const DeckAction& botAct) {
  if (isAstro()) {
    g_canvas.fillRect(0, 0, Tok::W, Tok::DECK_H, false);
    ui_clear_gray_rect(0, 0, Tok::W, Tok::DECK_H);
    ui_fill_aa_round_rect_asym(0, 0, Tok::W, Tok::DECK_H, UiRadii::visorBr(42), true);

    StatusBarConfig barCfg = bar;
    barCfg.height = Tok::DECK_BAR_H;
    barCfg.bottomDivider = false;
    drawStatusBar(barCfg);

    auto drawCapsuleSlot = [&](const Rect& cap, bool filledWhite, const DeckAction& a) {
      const UiRadii capR = UiRadii::leftPill(10);
      if (filledWhite) {
        ui_fill_aa_round_rect_asym(cap.x, cap.y, cap.w, cap.h, capR, false);
      } else {
        ui_draw_thick_round_rect_asym(cap.x, cap.y, cap.w, cap.h, capR, 2, false);
      }
      const bool fgBlack = filledWhite;
      const int innerX = cap.x + 28;
      const int innerRight = cap.right() - 10;
      const int actionCy = cap.y + 31;
      const int hintCy = cap.y + 62;

      int lx = innerX;
      if (a.icon) {
        ui_blit_icon_aa(lx, actionCy - a.icon->size / 2, *a.icon, fgBlack, false);
        lx += a.icon->size + 10;
      }
      if (a.label && *a.label) {
        drawTextLeftCenteredY(lx, actionCy, innerRight - lx, a.label, 3, FontRole::BOLD, fgBlack, false);
        if (a.trailingIcon) {
          int lw = ui_measure_width_bold(a.label, 3);
          ui_blit_icon_aa(lx + lw + 8, actionCy - a.trailingIcon->size / 2, *a.trailingIcon, fgBlack, false);
        }
      }
      if (a.hint && *a.hint) {
        drawTextLeftCenteredY(innerX, hintCy, innerRight - innerX, a.hint, 1, FontRole::MONO, fgBlack, true);
      }
    };

    drawCapsuleSlot({16, 48, 188, 84}, true, topAct);
    drawCapsuleSlot({16, 142, 188, 84}, false, botAct);
    return;
  }

  g_canvas.fillRect(0, 0, Tok::W, Tok::DECK_H, true);
  ui_clear_gray_rect(0, 0, Tok::W, Tok::DECK_H);

  StatusBarConfig barCfg = bar;
  barCfg.height = Tok::DECK_BAR_H;
  barCfg.bottomDivider = true;
  drawStatusBar(barCfg);

  // Crisp 2px vertical divider & 2px horizontal left divider
  g_canvas.fillRect(205, 48, 2, 178, false);
  g_canvas.fillRect(Tok::PAD, 138, 172, 2, false);

  auto drawSlot = [&](int hintY, int actionCy, const DeckAction& a) {
    if (a.hint && *a.hint) {
      ui_blit_icon_aa(Tok::PAD, hintY - 5, ICON_AA_TRI_LEFT_10, false, true);
      drawTextLeftCenteredY(Tok::PAD + 14, hintY, 170, a.hint, 1, FontRole::MONO, false, true);
    }
    int lx = Tok::PAD;
    if (a.icon) {
      ui_blit_icon_aa(lx, actionCy - a.icon->size / 2, *a.icon, false, false);
      lx += a.icon->size + 12;
    }
    if (a.label && *a.label) {
      drawTextLeftCenteredY(lx, actionCy, 196 - lx, a.label, 3, FontRole::BOLD, false, false);
      if (a.trailingIcon) {
        int lw = ui_measure_width_bold(a.label, 3);
        ui_blit_icon_aa(lx + lw + 10, actionCy - a.trailingIcon->size / 2, *a.trailingIcon, false, false);
      }
    }
  };

  drawSlot(62, 102, topAct);
  drawSlot(158, 196, botAct);
}

// ============================================================================
// Archetype 5: SectionHeader (Optional icon + Mono title + right label + 2px line)
// ============================================================================

inline void drawSectionHeader(int y, const char* leftLabel, const char* rightLabel = nullptr,
                              const UiIconAA* leftIcon = nullptr) {
  const int cy = y + 12;
  int lx = Tok::PAD;
  if (isAstro()) {
    ui_blit_icon_aa(lx, cy - ICON_AA_STAR4_18.size / 2, ICON_AA_STAR4_18, true, false);
    lx += ICON_AA_STAR4_18.size + 8;
    drawTextLeftCenteredY(lx, cy, 320, leftLabel, 1, FontRole::BOLD, true, false);
    if (rightLabel && *rightLabel) {
      drawTextRightCenteredY(Tok::W - Tok::PAD, cy, rightLabel, 1, FontRole::MONO, true, true);
    }
    return;
  }
  if (leftIcon) {
    ui_blit_icon_aa(lx, cy - leftIcon->size / 2, *leftIcon, true, true);
    lx += leftIcon->size + 8;
  }
  drawTextLeftCenteredY(lx, cy, 320, leftLabel, 1, FontRole::MONO, true, true);
  if (rightLabel && *rightLabel) {
    drawTextRightCenteredY(Tok::W - Tok::PAD, cy, rightLabel, 1, FontRole::MONO, true, true);
  }
  g_canvas.fillRect(Tok::PAD, y + 32, Tok::CONTENT_W, 2, true);
}

// ============================================================================
// Archetype 6: Footer Bar Helpers (1-button or 3-button bottom bar)
// ============================================================================

inline Rect footerFullRect() { return {Tok::PAD, Tok::FOOTER_Y, Tok::CONTENT_W, Tok::FOOTER_H}; }

inline std::vector<Rect> footer3Rects() {
  return hsplit({Tok::PAD, Tok::FOOTER_Y, Tok::CONTENT_W, Tok::FOOTER_H}, 3, 10);
}

}  // namespace ui
