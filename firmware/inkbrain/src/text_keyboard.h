#pragma once
#include <Arduino.h>
#include <algorithm>
#include <vector>
#include "core/fsm_core.h"
#include "epd_canvas.h"
#include "ui_icons.h"
#include "ui_kit.h"

extern EInkDisplay g_display;
extern PortraitCanvas g_canvas;

static const char* KB_ROWS_LOWER[4] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
static const char* KB_ROWS_UPPER[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
static const char* KB_ROWS_SYMS[4]  = {"!@#$%^&*()", "-/:;\"$&@~|", ".,?!'[]{}", "_+=\\<>`"};

using inkbrain::KbMode;
using inkbrain::ShiftState;

enum class KbAction {
  NONE,
  REDRAW_FULL,
  REDRAW_TEXT,
  SAVE,
  CANCEL,
};

inline const char** kb_rows_for_mode(KbMode kbMode, ShiftState shift) {
  if (kbMode == KbMode::SYMBOLS) return KB_ROWS_SYMS;
  return (shift == ShiftState::OFF) ? KB_ROWS_LOWER : KB_ROWS_UPPER;
}

static constexpr int KB_SAVE_X = PortraitCanvas::WIDTH - 20 - 110;
static constexpr int KB_SAVE_Y = 12;
static constexpr int KB_SAVE_W = 110;
static constexpr int KB_SAVE_H = 42;
static constexpr int KB_BOX_X = 20;
static constexpr int KB_BOX_W = PortraitCanvas::WIDTH - 40;
static constexpr int KB_START_Y = 352;
static constexpr int KB_KEY_W = 40;
static constexpr int KB_KEY_H = 82;
static constexpr int KB_GAP = 4;
static constexpr int KB_SIDE_W = 64;
static constexpr int KB_BOT_Y = 714;
static constexpr int KB_BOT_H = 64;

inline void kb_box_rect(bool multiLine, int& outY, int& outH) {
  if (multiLine) {
    outY = 76;
    outH = 260;
  } else {
    outY = 266;
    outH = 70;
  }
}

inline void draw_text_keyboard_box(const String& text, bool multiLine) {
  int boxY = 0, boxH = 0;
  kb_box_rect(multiLine, boxY, boxH);
  g_canvas.fillRect(KB_BOX_X, boxY, KB_BOX_W, boxH, false);
  ui_clear_gray_rect(KB_BOX_X, boxY, KB_BOX_W, boxH);
  if (ui::isAstro()) ui_draw_thick_round_rect_asym(KB_BOX_X, boxY, KB_BOX_W, boxH, UiRadii::leaf(22, 6), 2, true);
  else ui_draw_thick_round_rect(KB_BOX_X, boxY, KB_BOX_W, boxH, 10, 2, true);

  const int maxTextPx = KB_BOX_W - 28;
  const int th = ui_text_height(2);

  if (!multiLine) {
    String shown = "_";
    if (text.length() > 0) {
      String best;
      for (int i = static_cast<int>(text.length()) - 1; i >= 0; --i) {
        String cand = text.substring(i) + "_";
        if (ui_measure_width_mono(cand.c_str(), 2) > maxTextPx && !best.isEmpty()) break;
        best = cand;
        if (ui_measure_width_mono(best.c_str(), 2) > maxTextPx) break;
      }
      if (!best.isEmpty()) shown = best;
    }
    int ty = boxY + (boxH - th) / 2;
    ui_draw_text_mono(KB_BOX_X + 16, ty, shown.c_str(), 2, true, false);
    return;
  }

  // Multi-line word-wrapped text with cursor '_'
  String withCursor = text + "_";
  std::vector<String> lines;
  String cur;
  size_t i = 0;
  while (i < withCursor.length()) {
    if (withCursor[i] == '\n') {
      lines.push_back(cur);
      cur = "";
      i++;
      continue;
    }
    if (withCursor[i] == ' ') {
      String cand = cur + " ";
      if (!cur.isEmpty() && ui_measure_width(cand.c_str(), 2) > maxTextPx) {
        lines.push_back(cur);
        cur = "";
      } else {
        cur = cand;
      }
      i++;
      continue;
    }
    size_t start = i;
    while (i < withCursor.length() && withCursor[i] != ' ' && withCursor[i] != '\n') i++;
    String word = withCursor.substring(start, i);
    String cand = cur + word;
    if (!cur.isEmpty() && ui_measure_width(cand.c_str(), 2) > maxTextPx) {
      lines.push_back(cur);
      cur = word;
    } else {
      cur = cand;
    }
  }
  lines.push_back(cur);

  const int lineH = th + 6;
  const int maxVisLines = std::max(1, (boxH - 24) / lineH);
  size_t startIdx = (lines.size() > static_cast<size_t>(maxVisLines))
                        ? (lines.size() - static_cast<size_t>(maxVisLines))
                        : 0;
  g_canvas.setClipRect(KB_BOX_X + 8, boxY + 8, KB_BOX_W - 16, boxH - 16);
  for (size_t idx = startIdx; idx < lines.size(); ++idx) {
    int y = boxY + 14 + static_cast<int>(idx - startIdx) * lineH;
    g_canvas.drawText(KB_BOX_X + 14, y, lines[idx].c_str(), 2, true);
  }
  g_canvas.clearClipRect();
}

inline void draw_text_keyboard_box_only(const String& text, bool multiLine) {
  int boxY = 0, boxH = 0;
  kb_box_rect(multiLine, boxY, boxH);
  draw_text_keyboard_box(text, multiLine);
  g_canvas.displayWindowPortrait(KB_BOX_X, boxY, KB_BOX_W, boxH);
}

inline void draw_text_keyboard(const String& title, const String& text, KbMode kbMode, ShiftState shift,
                               bool multiLine, const char* saveLabel = "SAVE") {
  ui_clear_canvas(true);
  const int w = PortraitCanvas::WIDTH;

  String hdr = title;
  if (hdr.length() > 18) hdr = hdr.substring(0, 17) + "~";
  // Canonical dark top bar + standardized SAVE/QUEUE button
  if (ui::isAstro()) {
    ui_fill_aa_round_rect_asym(0, 0, w, 58, UiRadii::visorBr(28), true);
  } else {
    g_canvas.fillRect(0, 0, w, 58, true);
  }
  ui::drawTextLeftCenteredY(20, 29, KB_SAVE_X - 30, hdr.c_str(), 1, FontRole::MONO, false, false);
  ui::drawButton({KB_SAVE_X, 10, KB_SAVE_W, 38}, ui::BtnStyle::FILLED_WHITE, saveLabel, 1, FontRole::MONO, 8);

  draw_text_keyboard_box(text, multiLine);

  const char** rows = kb_rows_for_mode(kbMode, shift);
  for (int r = 0; r < 3; ++r) {
    int len = strlen(rows[r]);
    int rowW = len * KB_KEY_W + (len - 1) * KB_GAP;
    int rowX = (PortraitCanvas::WIDTH - rowW) / 2;
    int y = KB_START_Y + r * (KB_KEY_H + 8);
    for (int c = 0; c < len; ++c) {
      int x = rowX + c * (KB_KEY_W + KB_GAP);
      char chStr[2] = {rows[r][c], 0};
      ui::drawButton({x, y, KB_KEY_W, KB_KEY_H}, ui::BtnStyle::OUTLINE_1PX, chStr, 3, FontRole::BOLD, 8);
    }
  }

  // Row 3: [SHF] [z x c v b n m] [DEL]
  const int r3Y = KB_START_Y + 3 * (KB_KEY_H + 8);
  if (shift == ShiftState::OFF || kbMode == KbMode::SYMBOLS) {
    ui::drawButton({20, r3Y, KB_SIDE_W, KB_KEY_H}, ui::BtnStyle::OUTLINE_1PX, "SHF", 1, FontRole::MONO, 8);
  } else {
    ui::drawButton({20, r3Y, KB_SIDE_W, KB_KEY_H}, ui::BtnStyle::FILLED_BLACK,
                   shift == ShiftState::ONESHOT ? "SHF" : "CAP", 1, FontRole::MONO, 8);
  }

  int r3Len = strlen(rows[3]);
  int r3StartX = 20 + KB_SIDE_W + KB_GAP;
  for (int c = 0; c < r3Len; ++c) {
    int x = r3StartX + c * (KB_KEY_W + KB_GAP);
    char chStr[2] = {rows[3][c], 0};
    ui::drawButton({x, r3Y, KB_KEY_W, KB_KEY_H}, ui::BtnStyle::OUTLINE_1PX, chStr, 3, FontRole::BOLD, 8);
  }

  const int delX = PortraitCanvas::WIDTH - 20 - KB_SIDE_W;
  ui::drawButton({delX, r3Y, KB_SIDE_W, KB_KEY_H}, ui::BtnStyle::OUTLINE_1PX, "DEL", 1, FontRole::MONO, 8);

  // Row 4: [BACK] [SPACE] [#+= / abc]
  const int sideBotW = 100;
  const int spaceW = PortraitCanvas::WIDTH - 40 - 2 * sideBotW - 20;
  ui::drawButton({20, KB_BOT_Y, sideBotW, KB_BOT_H}, ui::BtnStyle::OUTLINE_1PX, "BACK", 2, FontRole::BOLD, 8);

  const int spaceX = 20 + sideBotW + 10;
  ui::drawButton({spaceX, KB_BOT_Y, spaceW, KB_BOT_H}, ui::BtnStyle::OUTLINE_1PX, "SPACE", 2, FontRole::BOLD, 8);

  const int symX = spaceX + spaceW + 10;
  ui::drawButton({symX, KB_BOT_Y, sideBotW, KB_BOT_H}, ui::BtnStyle::OUTLINE_1PX,
                 kbMode == KbMode::LETTERS ? "#+=" : "abc", 2, FontRole::BOLD, 8);

  ui_present_frame(false);
}

inline KbAction handle_text_keyboard_tap(int tx, int ty, String& text, KbMode& kbMode, ShiftState& shift) {
  if (tx >= KB_SAVE_X - 6 && ty <= KB_SAVE_Y + KB_SAVE_H + 8) {
    return KbAction::SAVE;
  }

  const char** rows = kb_rows_for_mode(kbMode, shift);
  for (int r = 0; r < 3; ++r) {
    int y = KB_START_Y + r * (KB_KEY_H + 8);
    if (ty >= y && ty <= y + KB_KEY_H) {
      int len = strlen(rows[r]);
      int rowW = len * KB_KEY_W + (len - 1) * KB_GAP;
      int rowX = (PortraitCanvas::WIDTH - rowW) / 2;
      if (tx >= rowX) {
        int c = (tx - rowX) / (KB_KEY_W + KB_GAP);
        int inKeyX = (tx - rowX) % (KB_KEY_W + KB_GAP);
        if (c >= 0 && c < len && inKeyX < KB_KEY_W) {
          text += rows[r][c];
          if (inkbrain::kb_on_char_committed(kbMode, shift)) {
            return KbAction::REDRAW_FULL;
          }
          return KbAction::REDRAW_TEXT;
        }
      }
    }
  }

  const int r3Y = KB_START_Y + 3 * (KB_KEY_H + 8);
  if (ty >= r3Y && ty <= r3Y + KB_KEY_H) {
    if (tx >= 20 && tx < 20 + KB_SIDE_W) {
      inkbrain::kb_press_shift(kbMode, shift);
      return KbAction::REDRAW_FULL;
    }
    const int delX = PortraitCanvas::WIDTH - 20 - KB_SIDE_W;
    if (tx >= delX) {
      if (text.length() > 0) text.remove(text.length() - 1);
      return KbAction::REDRAW_TEXT;
    }
    int r3Len = strlen(rows[3]);
    int r3StartX = 20 + KB_SIDE_W + KB_GAP;
    if (tx >= r3StartX) {
      int c = (tx - r3StartX) / (KB_KEY_W + KB_GAP);
      int inKeyX = (tx - r3StartX) % (KB_KEY_W + KB_GAP);
      if (c >= 0 && c < r3Len && inKeyX < KB_KEY_W) {
        text += rows[3][c];
        if (inkbrain::kb_on_char_committed(kbMode, shift)) {
          return KbAction::REDRAW_FULL;
        }
        return KbAction::REDRAW_TEXT;
      }
    }
  }

  const int sideBotW = 100;
  const int spaceW = PortraitCanvas::WIDTH - 40 - 2 * sideBotW - 20;
  const int spaceX = 20 + sideBotW + 10;
  const int symX = spaceX + spaceW + 10;
  if (ty >= KB_BOT_Y && ty <= KB_BOT_Y + KB_BOT_H) {
    if (tx >= 20 && tx < 20 + sideBotW) {
      return KbAction::CANCEL;
    } else if (tx >= spaceX && tx < spaceX + spaceW) {
      text += ' ';
      return KbAction::REDRAW_TEXT;
    } else if (tx >= symX) {
      inkbrain::kb_toggle_mode(kbMode, shift);
      return KbAction::REDRAW_FULL;
    }
  }
  return KbAction::NONE;
}
