#pragma once
#include <algorithm>
#include <vector>

#include "epd_canvas.h"
#include "inkbrain_core.h"
#include "ui_icons.h"
#include "ui_kit.h"
#include "ttf_renderer.h"

extern EInkDisplay g_display;
extern PortraitCanvas g_canvas;
extern TtfMarkdownRenderer g_ttf;

static constexpr int NOTES_LIST_Y = 262;
static constexpr int NOTES_ROW_H = 68;
static constexpr int NOTES_ROWS_PER_PAGE = 6;

struct VaultEntry {
  String name;
  String fullPath;
  bool isDir;
};

struct RenderedCheckbox {
  int yTop;
  int yBottom;
  int boxY;
  bool checked;
  size_t lineIndex;
  String candId;
};

static constexpr const char* VAULT_ROOT = inkbrain::paths::kVaultRoot;
static constexpr const char* DIRTY_LIST_PATH = inkbrain::paths::kDirtyListPath;

inline String clean_inline_md(const String& s) {
  std::string cleaned = inkbrain::clean_inline_md_std(std::string(s.c_str(), s.length()));
  return String(cleaned.c_str());
}

inline void draw_vault_browser(const String& currentDir, const std::vector<VaultEntry>& entries, int scrollOffset,
                               bool fullQuality = true) {
  ui_clear_canvas(true);
  const int w = PortraitCanvas::WIDTH;
  const int h = PortraitCanvas::HEIGHT;

  char countBuf[24];
  snprintf(countBuf, sizeof(countBuf), "%d items", static_cast<int>(entries.size()));
  std::string dirLabelStd = inkbrain::vault_display_dir_label(
      std::string_view(currentDir.c_str(), currentDir.length()), VAULT_ROOT);
  String dirLabel(dirLabelStd.c_str());

  char hdr[32];
  snprintf(hdr, sizeof(hdr), "NOTES · %d FILES", static_cast<int>(entries.size()));
  ui::StatusBarConfig bar;
  bar.leftIcon = &ICON_AA_FOLDER_18;
  bar.leftText = hdr;
  bar.showBattery = true;
  bar.batteryPct = 86;
  bar.showChevDown = true;

  ui::drawTopDeckBase(bar,
                      {"BTNA · OPEN", nullptr, "UP", &ICON_AA_TRI_UP_16},
                      {"BTNB", nullptr, "DOWN", &ICON_AA_TRI_DOWN_16});

  const ui::Rect card = ui::deckRightCardRect();
  if (ui::isAstro()) ui_fill_aa_round_rect_asym(card.x, card.y, card.w, card.h, UiRadii::leaf(26, 6), false);
  else ui_fill_aa_round_rect(card.x, card.y, card.w, card.h, ui::Tok::R_CARD, false);
  ui::drawTextLeftCenteredY(card.x + 16, card.y + 24, card.w - 32, "FOLDER", 1, FontRole::MONO, true, true);
  ui::drawTextLeftCenteredY(card.x + 16, card.cy(), card.w - 32, dirLabel.c_str(), 3, FontRole::BOLD, true, false);
  ui::drawTextLeftCenteredY(card.x + 16, card.bottom() - 24, card.w - 32, countBuf, 1, FontRole::MONO, true, false);

  // Open hairline file list
  int y = NOTES_LIST_Y;
  for (int i = 0; i < NOTES_ROWS_PER_PAGE && (scrollOffset + i) < static_cast<int>(entries.size()); ++i) {
    const VaultEntry& ent = entries[scrollOffset + i];
    const int cy = y + NOTES_ROW_H / 2;
    ui_blit_icon_aa(24, cy - 16, ent.isDir ? ICON_AA_FOLDER_32 : ICON_AA_FILE_32, true, false);
    ui::drawTextLeftCenteredY(68, cy, w - 92, ent.name.c_str(), 2,
                              ent.isDir ? FontRole::BOLD : FontRole::REGULAR, true, false);
    if (i + 1 < NOTES_ROWS_PER_PAGE && (scrollOffset + i + 1) < static_cast<int>(entries.size())) {
      ui_draw_gray_hline(20, y + NOTES_ROW_H - 1, ui::Tok::CONTENT_W);
    }
    y += NOTES_ROW_H;
  }

  if (entries.empty()) {
    ui::drawTextLeftCenteredY(24, 340, ui::Tok::CONTENT_W, "Folder empty. Run SYNC.", 2, FontRole::REGULAR, true, true);
  }

  auto fBtns = ui::footer3Rects();
  ui::drawButton(fBtns[0], ui::BtnStyle::OUTLINE_2PX, "PREV", 2, FontRole::BOLD, ui::Tok::R_CARD, &ICON_AA_ARROW_LEFT_16);
  ui::drawButton(fBtns[1], ui::BtnStyle::OUTLINE_2PX, currentDir == VAULT_ROOT ? "HOME" : "UP (..)", 2, FontRole::BOLD, ui::Tok::R_CARD);
  ui::drawButton(fBtns[2], ui::BtnStyle::OUTLINE_2PX, "NEXT", 2, FontRole::BOLD, ui::Tok::R_CARD, nullptr, &ICON_AA_ARROW_RIGHT_16);

  ui_present_frame(fullQuality);
}

inline void draw_markdown_page(
    const String& path,
    const std::vector<String>& lines,
    size_t startLine,
    size_t& outNextLine,
    std::vector<RenderedCheckbox>& outCheckboxes,
    bool fullQuality = false) {
  outCheckboxes.clear();
  g_canvas.clear(true);
  if (g_ttf.isReady()) g_ttf.clearGrayPlane();

  int slash = path.lastIndexOf('/');
  String title = (slash >= 0) ? path.substring(slash + 1) : path;
  const int mw = PortraitCanvas::WIDTH;
  // Canonical dark top bar (optically centered on cy=26)
  if (ui::isAstro()) {
    ui_fill_aa_round_rect_asym(0, 0, mw, ui::Tok::BAR_H, UiRadii::visorBr(26), true);
  } else {
    g_canvas.fillRect(0, 0, mw, ui::Tok::BAR_H, true);
  }
  ui::drawTextLeftCenteredY(20, ui::Tok::BAR_H / 2, mw - 236, title.c_str(), 1, FontRole::MONO, false, false);
  ui::drawTextCenteredIn({mw - 208, 0, 80, ui::Tok::BAR_H}, "EDIT", 1, FontRole::MONO, false);
  ui::drawTextCenteredIn({mw - 134, 0, 12, ui::Tok::BAR_H}, "·", 1, FontRole::MONO, false, true);
  ui::drawTextCenteredIn({mw - 122, 0, 48, ui::Tok::BAR_H}, "A-", 1, FontRole::MONO, false);
  ui::drawTextCenteredIn({mw - 68, 0, 48, ui::Tok::BAR_H}, "A+", 1, FontRole::MONO, false);

  int y = 70;
  const int maxY = PortraitCanvas::HEIGHT - 95;
  const int maxX = PortraitCanvas::WIDTH - 20;
  g_canvas.setClipRect(0, 0, PortraitCanvas::WIDTH, maxY);

  size_t i = startLine;
  if (startLine == 0 && !lines.empty()) {
    String first = lines[0];
    first.trim();
    if (first == "---") {
      for (size_t k = 1; k < lines.size(); ++k) {
        String probe = lines[k];
        probe.trim();
        if (probe == "---") {
          i = k + 1;
          break;
        }
      }
    }
  }

  for (; i < lines.size() && y < maxY; ++i) {
    String ln = lines[i];
    ln.trim();
    if (ln.isEmpty()) {
      y += 14;
      continue;
    }

    int newY = y;
    bool isCheckbox = false;
    bool cbChecked = false;
    int cbTop = y;

    const int h1Px = 38 + static_cast<int>(g_uiFontOffset);
    const int h2Px = 15 + static_cast<int>(g_uiFontOffset / 2);
    const int bodyPx = 25 + static_cast<int>(g_uiFontOffset);
    if (ln.startsWith("# ")) {
      newY = g_ttf.drawTextWrapped(g_canvas, 20, y + 4, maxX, clean_inline_md(ln.substring(2)), h1Px, true, false, FontRole::BOLD) + 10;
      g_canvas.fillRect(20, newY, PortraitCanvas::WIDTH - 40, 2, true);
      newY += 18;
    } else if (ln.startsWith("## ") || ln.startsWith("### ")) {
      int skip = ln.startsWith("## ") ? 3 : 4;
      String h2 = clean_inline_md(ln.substring(skip));
      for (size_t k = 0; k < h2.length(); ++k) {
        if (h2[k] >= 'a' && h2[k] <= 'z') h2[k] = static_cast<char>(h2[k] - 'a' + 'A');
      }
      newY = g_ttf.drawTextWrapped(g_canvas, 20, y + 10, maxX, h2, h2Px, false, true, FontRole::MONO) + 8;
      g_canvas.fillRect(20, newY, PortraitCanvas::WIDTH - 40, 2, true);
      newY += 16;
    } else if (ln.startsWith("- [ ] ") || ln.startsWith("- [x] ") || ln.startsWith("- [X] ")) {
      cbChecked = !ln.startsWith("- [ ] ");
      int textCenterOffset = (bodyPx * 9) / 20;
      int cbBoxY = y + std::max(0, textCenterOffset - 13);
      int textY = y + std::max(0, 13 - textCenterOffset);
      ui_draw_thick_round_rect(22, cbBoxY, 26, 26, 5, 2, true);
      if (cbChecked) {
        ui_fill_aa_round_rect(22, cbBoxY, 26, 26, 5, true);
        ui_draw_icon16(27, cbBoxY + 5, ICON_CHECK_16, 1, false);
      }
      cbTop = cbBoxY - 2;
      newY = std::max(cbBoxY + 30, g_ttf.drawTextWrapped(g_canvas, 60, textY, maxX, clean_inline_md(ln.substring(6)), bodyPx, false, cbChecked)) + 14;
      ui_draw_gray_hline(20, newY - 2, PortraitCanvas::WIDTH - 40);
      newY += 10;
      isCheckbox = true;
    } else if (ln.startsWith("- ") || ln.startsWith("* ")) {
      String item = clean_inline_md(ln.substring(2));
      // Recognize HH:MM event lines (e.g. "- 10:00 Project standup") and render timestamp in muted Mono
      if (item.length() >= 6 && item[2] == ':' && item[5] == ' ' &&
          item[0] >= '0' && item[0] <= '2' && item[1] >= '0' && item[1] <= '9') {
        String ts = item.substring(0, 5);
        String ev = item.substring(6);
        ui_draw_text_mono(20, y + 3, ts.c_str(), 2, true, true);
        newY = g_ttf.drawTextWrapped(g_canvas, 102, y, maxX, ev, bodyPx) + 14;
      } else {
        newY = g_ttf.drawTextWrapped(g_canvas, 24, y, maxX, "• " + item, bodyPx) + 12;
      }
    } else {
      newY = g_ttf.drawTextWrapped(g_canvas, 20, y, maxX, clean_inline_md(ln), bodyPx) + 8;
    }

    if (newY > maxY && i > startLine) {
      break;
    }
    y = newY;
    if (isCheckbox) {
      std::string cidStd = inkbrain::extract_speaker_cand_id(
          std::string_view(ln.c_str(), ln.length()));
      outCheckboxes.push_back({cbTop - 4, y, cbTop + 2, cbChecked, i, String(cidStd.c_str())});
    }
  }
  outNextLine = i;
  g_canvas.clearClipRect();

  g_canvas.fillRect(0, ui::Tok::FOOTER_Y - 10, ui::Tok::W, ui::Tok::H - ui::Tok::FOOTER_Y + 10, false);
  ui_clear_gray_rect(0, ui::Tok::FOOTER_Y - 10, ui::Tok::W, ui::Tok::H - ui::Tok::FOOTER_Y + 10);
  auto fBtns = ui::footer3Rects();
  ui::drawButton(fBtns[0], ui::BtnStyle::OUTLINE_2PX, "PREV", 2, FontRole::BOLD, ui::Tok::R_CARD, &ICON_AA_ARROW_LEFT_16);
  ui::drawButton(fBtns[1], ui::BtnStyle::OUTLINE_2PX, "HOME", 2, FontRole::BOLD, ui::Tok::R_CARD);
  ui::drawButton(fBtns[2], ui::BtnStyle::OUTLINE_2PX, "NEXT", 2, FontRole::BOLD, ui::Tok::R_CARD, nullptr, &ICON_AA_ARROW_RIGHT_16);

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

inline void redraw_checkbox_only(RenderedCheckbox& cb) {
  cb.checked = !cb.checked;
  g_canvas.fillRect(22, cb.boxY, 26, 26, false);
  ui_draw_thick_round_rect(22, cb.boxY, 26, 26, 5, 2, true);
  if (cb.checked) {
    g_canvas.fillRoundRect(22, cb.boxY, 26, 26, 5, true);
    ui_draw_icon16(27, cb.boxY + 5, ICON_CHECK_16, 1, false);
  }
  g_canvas.displayWindowPortrait(20, cb.boxY - 2, 34, 34);
  g_display.controllerIdle();
}
