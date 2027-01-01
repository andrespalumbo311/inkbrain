#pragma once

#include <Arduino.h>
#include <algorithm>
#include <cstdio>
#include <vector>

#include "epd_canvas.h"
#include "ttf_renderer.h"
#include "ui_icons.h"
#include "core/fsm_core.h"
#include "ui_kit.h"

extern EInkDisplay g_display;
extern PortraitCanvas g_canvas;
extern TtfMarkdownRenderer g_ttf;
extern uint8_t g_uiFontOffset;

struct AgendaPreviewItem {
  String timeStr;
  String text;
  bool isTask = false;
  bool checked = false;
};

struct NotifItem {
  bool isReplies = false;
  String id;
  String text;
};

struct HomeUpperView {
  String clockStr;
  uint8_t batteryPct = 100;
  int pendingWavs = 0;
  int unreadReplies = 0;
  bool sdOk = true;
  bool blePaired = false;
  bool wifiEnabled = false;
  bool isRecording = false;
  bool isAskRec = false;
  uint32_t recMinutes = 0;
  uint32_t recSeconds = 0;
  uint32_t droppedChunks = 0;
  int highlightCount = 0;
};

struct ControlCenterView {
  String clockStr;
  bool wifiEnabled = false;
  bool blePaired = false;
  bool autoRotate = true;
  uint8_t frontlightPct = 0;
  std::vector<String> appLabels;
};

struct WifiScanEntry {
  String ssid;
  int rssi = -60;
  bool saved = false;
};

struct OtaCardView {
  String cpInstalled;
  String cpLatest;
  uint32_t cpSize = 0;
  bool cpUpdateAvail = false;
  String mmInstalled;
  String mmLatest;
  uint32_t mmSize = 0;
  bool mmUpdateAvail = false;
};

// ============================================================================
// Single Source of Truth: Control Center Layout (drives BOTH draw & touch!)
// ============================================================================
struct CcLayout {
  ui::Rect wifiTile;
  ui::Rect bleTile;
  ui::Rect rotateTile;
  ui::Rect textSizeTile;
  ui::Rect themeTile;
  ui::Rect sliderArea;
  ui::Rect wifiScanTile;
  ui::Rect usbSdTile;
  ui::Rect blePadTile;
  ui::Rect otaTile;
  ui::Rect appRow;
  int drawerBottomY = 588;

  static CcLayout compute() {
    CcLayout L;
    ui::VStack col(34, ui::Tok::BAR_H + 16, ui::Tok::W - 68, 12);

    auto r1 = ui::hsplit(col.next(72), 2, 12);
    L.wifiTile = r1[0];
    L.bleTile  = r1[1];

    auto r2 = ui::hsplit(col.next(72), 3, 10);
    L.rotateTile   = r2[0];
    L.textSizeTile = r2[1];
    L.themeTile    = r2[2];

    col.space(4);
    L.sliderArea = col.next(52);
    col.space(4);

    auto r3 = ui::hsplit(col.next(62), 2, 12);
    L.wifiScanTile = r3[0];
    L.usbSdTile    = r3[1];

    auto r4 = ui::hsplit(col.next(62), 2, 12);
    L.blePadTile = r4[0];
    L.otaTile    = r4[1];

    L.appRow = col.next(62);
    L.drawerBottomY = L.appRow.bottom() + 24;
    return L;
  }
};


// ============================================================================
// Single Source of Truth Layouts for All Interactive Screens (draw + touch)
// ============================================================================
struct HomeLayout {
  ui::Rect statusBar{0, 0, ui::Tok::W, ui::Tok::DECK_BAR_H + 5};
  ui::Rect recSlot{0, 16, 208, 115};
  ui::Rect syncSlot{0, 131, 208, 112};
  ui::Rect askCard{214, 46, ui::Tok::W - 214, 197};
  ui::Rect notifZone{0, 256, ui::Tok::W, 121};
  ui::Rect notifDismissBtn{ui::Tok::W - 66, 300, 66, 69};
  ui::Rect agendaZone{0, 256, ui::Tok::W, 449};
  ui::Rect notesFooter{0, 712, ui::Tok::W, ui::Tok::H - 712};

  static HomeLayout compute() { return {}; }
};

struct AskReplyLayout {
  ui::Rect fontMinus{ui::Tok::W - 126, 0, 54, 61};
  ui::Rect fontPlus{ui::Tok::W - 72, 0, 72, 61};

  static AskReplyLayout compute() { return {}; }
};

struct VaultLayout {
  ui::Rect statusBar{0, 0, ui::Tok::W, ui::Tok::DECK_BAR_H + 5};
  ui::Rect deckUpSlot{0, 16, 208, 115};
  ui::Rect deckDownSlot{0, 131, 208, 112};
  ui::Rect footerPrev{0, ui::Tok::H - 90, ui::Tok::W / 3, 90};
  ui::Rect footerCenter{ui::Tok::W / 3, ui::Tok::H - 90, ui::Tok::W / 3, 90};
  ui::Rect footerNext{(2 * ui::Tok::W) / 3, ui::Tok::H - 90, ui::Tok::W - (2 * ui::Tok::W) / 3, 90};
  int listY = 262;
  int rowH = 68;
  int rowsPerPage = 6;

  int rowIndexAt(int y) const {
    if (y < listY || y >= listY + rowsPerPage * rowH) return -1;
    return (y - listY) / rowH;
  }
  static VaultLayout compute() { return {}; }
};

struct MdViewLayout {
  ui::Rect editBtn{ui::Tok::W - 208, 0, 82, 57};
  ui::Rect fontMinus{ui::Tok::W - 126, 0, 54, 57};
  ui::Rect fontPlus{ui::Tok::W - 72, 0, 72, 57};
  ui::Rect footerPrev{0, ui::Tok::H - 90, ui::Tok::W / 3, 90};
  ui::Rect footerBack{ui::Tok::W / 3, ui::Tok::H - 90, ui::Tok::W / 3, 90};
  ui::Rect footerNext{(2 * ui::Tok::W) / 3, ui::Tok::H - 90, ui::Tok::W - (2 * ui::Tok::W) / 3, 90};

  static MdViewLayout compute() { return {}; }
};

struct WifiScanLayout {
  ui::Rect topBar{0, 0, ui::Tok::W, 57};
  ui::Rect footerRescan{0, ui::Tok::H - 90, ui::Tok::W, 90};
  int listY = 78;
  int rowH = 82;
  int maxRows = 7;

  int rowIndexAt(int y) const {
    if (y < listY || y >= listY + maxRows * rowH) return -1;
    return (y - listY) / rowH;
  }
  static WifiScanLayout compute() { return {}; }
};

struct OtaLayout {
  ui::Rect topBar{0, 0, ui::Tok::W, 57};
  ui::Rect footerHome{0, ui::Tok::H - 90, ui::Tok::W, 90};
  ui::Rect cpCard;
  ui::Rect mmCard;

  static OtaLayout compute() {
    OtaLayout L;
    ui::VStack cards(ui::Tok::PAD, 84, ui::Tok::CONTENT_W, 18);
    L.cpCard = cards.next(112);
    L.mmCard = cards.next(112);
    return L;
  }
};

struct UsbMscLayout {
  ui::Rect exitBtn{20, ui::Tok::H - 120, ui::Tok::W - 40, 80};
  ui::Rect exitHitZone{0, ui::Tok::H - 140, ui::Tok::W, 140};

  static UsbMscLayout compute() { return {}; }
};

// ============================================================================
// 1. HOME / RECORDING / ASK — Upper Deck
// ============================================================================
inline void ui_draw_home_upper_deck(const HomeUpperView& v, bool partialWindow = false) {
  char qBuf[20];
  snprintf(qBuf, sizeof(qBuf), "BTNB · Q:%02d", v.pendingWavs);
  char repliesBuf[28];
  if (!v.sdOk) snprintf(repliesBuf, sizeof(repliesBuf), "No MicroSD!");
  else if (v.unreadReplies == 1) snprintf(repliesBuf, sizeof(repliesBuf), "1 reply ->");
  else if (v.unreadReplies > 1) snprintf(repliesBuf, sizeof(repliesBuf), "%d replies ->", v.unreadReplies);
  else snprintf(repliesBuf, sizeof(repliesBuf), "Tap to ask ->");

  char durBuf[24];
  uint32_t totalS = v.recMinutes * 60 + v.recSeconds;
  snprintf(durBuf, sizeof(durBuf), "%02lu:%02lu",
           static_cast<unsigned long>(totalS / 60),
           static_cast<unsigned long>(totalS % 60));

  char hdrL[32];
  ui::StatusBarConfig bar;
  bar.showBattery = true;
  bar.batteryPct = v.batteryPct;
  if (v.isRecording) {
    bar.leftDot = true;
    bar.leftText = v.isAskRec ? "ASK · 16kHz WAV" : "RECORDING · 16kHz WAV";
  } else {
    snprintf(hdrL, sizeof(hdrL), "INKBRAIN · %s", v.clockStr.c_str());
    bar.leftText = hdrL;
    bar.blePaired = v.blePaired;
    bar.wifiEnabled = v.wifiEnabled;
    bar.showChevDown = true;
  }

  ui::DeckAction topAct, botAct;
  if (v.isRecording && v.isAskRec) {
    topAct = {"RELEASE", &ICON_AA_ASK_32, "ASK", nullptr};
    botAct = {"BTNB", nullptr, "CANCEL", nullptr};
  } else if (v.isRecording) {
    topAct = {"BTNA", &ICON_AA_STOP_32, "STOP", nullptr};
    botAct = {"BTNB", &ICON_AA_MARK_32, "MARK", nullptr};
  } else {
    topAct = {"BTNA · HOLD ASK", &ICON_AA_MIC_32, "REC", nullptr};
    botAct = {qBuf, &ICON_AA_SYNC_32, "SYNC", nullptr};
  }

  ui::drawTopDeckBase(bar, topAct, botAct);

  const ui::Rect card = ui::deckRightCardRect();
  if (v.isRecording) {
    char subBuf[32];
    if (v.isAskRec) snprintf(subBuf, sizeof(subBuf), "Release to send");
    else if (v.droppedChunks > 0) snprintf(subBuf, sizeof(subBuf), "Dropped: %lu", static_cast<unsigned long>(v.droppedChunks));
    else snprintf(subBuf, sizeof(subBuf), "Highlights: %d", v.highlightCount);

    if (ui::isAstro()) {
      ui_draw_thick_round_rect_asym(card.x, card.y, card.w, card.h, UiRadii::leaf(26, 6), 2, false);
      ui::drawTextLeftCenteredY(card.x + 18, card.y + 24, card.w - 32,
                                v.isAskRec ? "LISTENING..." : "DURATION", 1, FontRole::MONO, false, true);
      ui::drawTextLeftCenteredY(card.x + 18, card.cy() - 2, card.w - 32, durBuf, 4, FontRole::BOLD, false, false);
      ui::drawTextLeftCenteredY(card.x + 18, card.bottom() - 24, card.w - 32, subBuf, 1, FontRole::MONO, false, true);
    } else {
      ui::drawTextLeftCenteredY(card.x + 6, card.y + 20, card.w - 12,
                                v.isAskRec ? "LISTENING..." : "DURATION", 1, FontRole::MONO, false, true);
      ui::drawTextLeftCenteredY(card.x + 6, card.cy() - 4, card.w - 12, durBuf, 4, FontRole::BOLD, false, false);
      ui::drawTextLeftCenteredY(card.x + 6, card.bottom() - 22, card.w - 12, subBuf, 1, FontRole::MONO, false, true);
    }
  } else if (ui::isAstro()) {
    ui_fill_aa_round_rect_asym(card.x, card.y, card.w, card.h, UiRadii::leaf(26, 6), false);
    ui_blit_icon_aa(card.right() - ICON_AA_ATOM_ORBIT_64.size - 8, card.y + 8, ICON_AA_ATOM_ORBIT_64, true, true);
    ui::drawTextLeftCenteredY(card.x + 18, card.y + 24, card.w - 86, "VOICE Q&A", 1, FontRole::MONO, true, true);
    ui::drawTextLeftCenteredY(card.x + 18, card.cy() + 20, card.w - 36, "ASK", 4, FontRole::BOLD, true, false);
    ui::drawTextLeftCenteredY(card.x + 18, card.bottom() - 24, card.w - 36, repliesBuf, 1, FontRole::MONO, true, true);
  } else {
    ui_fill_aa_round_rect(card.x, card.y, card.w, card.h, ui::Tok::R_CARD, false);
    ui::drawTextLeftCenteredY(card.x + 16, card.y + 24, card.w - 32, "TOUCH · VOICE Q&A", 1, FontRole::MONO, true, true);
    ui_blit_icon_aa(card.x + 16, card.cy() - 16, ICON_AA_ASK_32, true, false);
    ui::drawTextLeftCenteredY(card.x + 60, card.cy(), card.w - 72, "ASK", 4, FontRole::BOLD, true, false);
    ui::drawTextLeftCenteredY(card.x + 16, card.bottom() - 24, card.w - 32, repliesBuf, 1, FontRole::MONO, true, false);
  }

  if (partialWindow) {
    g_canvas.displayWindowPortrait(0, 0, ui::Tok::W, ui::Tok::DECK_H + 2);
    g_display.controllerIdle();
  }
}

// ============================================================================
// 2. HOME / RECORDING / ASK — Lower Agenda / Pocket Area
// ============================================================================
inline void ui_draw_home_agenda_area(bool isRecording,
                                     const std::vector<NotifItem>& activeNotifs, int& notifIdx,
                                     const std::vector<AgendaPreviewItem>& agendaPreview,
                                     bool partialWindow = false, bool isAskRec = false) {
  const int w = ui::Tok::W;
  const int areaY = 256;
  const int areaH = isRecording ? (ui::Tok::H - areaY) : 454;
  g_canvas.fillRect(0, areaY, w, areaH, false);
  ui_clear_gray_rect(0, areaY, w, areaH);

  if (isRecording) {
    if (ui::isAstro()) {
      const ui::Rect cap{ui::Tok::PAD, 286, ui::Tok::CONTENT_W, 276};
      ui_draw_thick_round_rect_asym(cap.x, cap.y, cap.w, cap.h, UiRadii::leaf(28, 8), 2, true);
      static constexpr int kBarH[7] = {28, 56, 78, 44, 68, 36, 24};
      const int barW = 10;
      const int barGap = 10;
      const int totalW = 7 * barW + 6 * barGap;
      const int bx0 = cap.cx() - totalW / 2;
      const int baseY = cap.y + 121;
      for (int i = 0; i < 7; ++i) {
        ui_fill_aa_round_rect(bx0 + i * (barW + barGap), baseY - kBarH[i], barW, kBarH[i], barW / 2, true);
      }
      ui::VStack col(cap.x + 16, cap.y + 143, cap.w - 32, 8);
      if (isAskRec) {
        ui::drawTextCenteredIn(col.next(22), "VOICE Q&A ACTIVE", 1, FontRole::MONO, true, true);
        ui::drawTextCenteredIn(col.next(26), "Release BtnA to send", 2, FontRole::BOLD, true);
        ui::drawTextCenteredIn(col.next(26), "Press BtnB to cancel", 2, FontRole::BOLD, true);
      } else {
        ui::drawTextCenteredIn(col.next(22), "TOUCH DISABLED IN POCKET", 1, FontRole::MONO, true, true);
        ui::drawTextCenteredIn(col.next(26), "Press BtnA to save", 2, FontRole::BOLD, true);
        ui::drawTextCenteredIn(col.next(26), "Press BtnB to mark", 2, FontRole::BOLD, true);
      }
    } else {
      ui::VStack col(ui::Tok::PAD, 452, ui::Tok::CONTENT_W, 10);
      if (isAskRec) {
        ui::drawTextCenteredIn(col.next(26), "VOICE Q&A ACTIVE", 1, FontRole::MONO, true, true);
        ui::drawTextCenteredIn(col.next(32), "Release BtnA to send", 2, FontRole::BOLD, true);
        ui::drawTextCenteredIn(col.next(32), "Press BtnB to cancel", 2, FontRole::BOLD, true);
      } else {
        ui::drawTextCenteredIn(col.next(26), "TOUCH DISABLED IN POCKET", 1, FontRole::MONO, true, true);
        ui::drawTextCenteredIn(col.next(32), "Press BtnA to save", 2, FontRole::BOLD, true);
        ui::drawTextCenteredIn(col.next(32), "Press BtnB to mark", 2, FontRole::BOLD, true);
      }
    }
    if (partialWindow) {
      g_canvas.displayWindowPortrait(0, areaY, w, areaH);
      g_display.controllerIdle();
    }
    return;
  }

  ui::drawSectionHeader(260, "TODAY · AGENDA & TASKS", "OPEN", &ICON_AA_CAL_18);

  int curY = 304;
  if (!activeNotifs.empty()) {
    if (notifIdx < 0 || notifIdx >= static_cast<int>(activeNotifs.size())) notifIdx = 0;
    const ui::Rect xb{w - 20 - 38, curY + 6, 38, 38};
    ui::drawButton(xb, ui::BtnStyle::OUTLINE_1PX, "x", 1, FontRole::MONO, 6);

    const String& txt = activeNotifs[notifIdx].text;
    ui::drawTextLeftCenteredY(20, curY + 25, xb.x - 32, txt.c_str(), 2, FontRole::REGULAR, true);

    const int n = static_cast<int>(activeNotifs.size());
    if (n > 1 && n <= 8) {
      const int gap = 14;
      const int startX = (w - (n - 1) * gap) / 2;
      for (int i = 0; i < n; ++i) {
        if (i == notifIdx) g_canvas.fillRoundRect(startX + i * gap - 3, curY + 54, 7, 7, 3, true);
        else g_canvas.drawRoundRect(startX + i * gap - 3, curY + 54, 7, 7, 3, true);
      }
    }
    curY += 68;
    ui_draw_gray_hline(20, curY, ui::Tok::CONTENT_W);
    curY += 10;
  }

  const bool astro = ui::isAstro();
  const int rowH = astro ? 74 : 82;
  int maxRows = (700 - curY) / rowH;
  if (agendaPreview.empty()) {
    ui::drawTextLeftCenteredY(24, curY + 40, ui::Tok::CONTENT_W, "No agenda items for today.", 2, FontRole::REGULAR, true);
    ui::drawTextLeftCenteredY(24, curY + 74, ui::Tok::CONTENT_W, "Tap to open /Notes/00_Agenda_Oggi.md", 1, FontRole::MONO, true, true);
  } else if (astro) {
    for (int i = 0; i < maxRows && i < static_cast<int>(agendaPreview.size()); ++i) {
      const AgendaPreviewItem& it = agendaPreview[i];
      const ui::Rect cap{ui::Tok::PAD, curY + 4, ui::Tok::CONTENT_W, rowH - 12};
      const UiRadii capR = UiRadii::leaf(999, 7);
      const bool done = it.isTask && it.checked;
      if (done) {
        ui_draw_gray_round_rect_asym(cap.x, cap.y, cap.w, cap.h, capR, 2);
      } else {
        ui_draw_thick_round_rect_asym(cap.x, cap.y, cap.w, cap.h, capR, 2, true);
      }
      const int cy = cap.cy();
      if (it.isTask) {
        if (done) {
          ui_blit_icon_aa(cap.x + 22, cy - ICON_AA_STAR4_14.size / 2, ICON_AA_STAR4_14, true, true);
        } else {
          ui_draw_thick_round_rect(cap.x + 20, cy - 9, 18, 18, 9, 2, true);
        }
        ui::drawTextLeftCenteredY(cap.x + 52, cy, cap.w - 72, it.text.c_str(), 2, FontRole::REGULAR, true, done);
      } else if (!it.timeStr.isEmpty()) {
        ui_draw_thick_round_rect(cap.x + 20, cy - 9, 18, 18, 9, 2, true);
        ui::drawTextLeftCenteredY(cap.x + 50, cy, 74, it.timeStr.c_str(), 1, FontRole::MONO, true, true);
        ui::drawTextLeftCenteredY(cap.x + 122, cy, cap.w - 142, it.text.c_str(), 2, FontRole::REGULAR, true, false);
      } else {
        ui::drawTextLeftCenteredY(cap.x + 26, cy, cap.w - 46, it.text.c_str(), 2, FontRole::REGULAR, true, false);
      }
      curY += rowH;
    }
  } else {
    for (int i = 0; i < maxRows && i < static_cast<int>(agendaPreview.size()); ++i) {
      const AgendaPreviewItem& it = agendaPreview[i];
      const int cy = curY + rowH / 2;
      if (it.isTask) {
        const int cbY = cy - 13;
        ui_draw_thick_round_rect(22, cbY, 26, 26, 5, 2, true);
        if (it.checked) {
          ui_fill_aa_round_rect(22, cbY, 26, 26, 5, true);
          ui_blit_icon_aa(27, cbY + 5, ICON_AA_CHECK_16, false, false);
        }
        ui::drawTextLeftCenteredY(62, cy, w - 84, it.text.c_str(), 2, FontRole::REGULAR, true, it.checked);
      } else if (!it.timeStr.isEmpty()) {
        ui::drawTextLeftCenteredY(22, cy, 76, it.timeStr.c_str(), 2, FontRole::MONO, true, true);
        ui::drawTextLeftCenteredY(104, cy, w - 126, it.text.c_str(), 2, FontRole::REGULAR, true, false);
      } else {
        ui::drawTextLeftCenteredY(22, cy, w - 44, it.text.c_str(), 2, FontRole::REGULAR, true, false);
      }
      if (i + 1 < maxRows && i + 1 < static_cast<int>(agendaPreview.size())) {
        ui_draw_gray_hline(20, curY + rowH - 1, ui::Tok::CONTENT_W);
      }
      curY += rowH;
    }
  }

  if (partialWindow) {
    g_canvas.displayWindowPortrait(0, areaY, w, areaH);
    g_display.controllerIdle();
  }
}

inline void ui_draw_home_footer() {
  if (ui::isAstro()) {
    ui::drawButton(ui::footerFullRect(), ui::BtnStyle::FILLED_BLACK, "NOTES", 3,
                   FontRole::BOLD, ui::Tok::R_CARD, &ICON_AA_STAR4_18, &ICON_AA_STAR4_18);
  } else {
    ui::drawButton(ui::footerFullRect(), ui::BtnStyle::OUTLINE_2PX, "NOTES", 3,
                   FontRole::BOLD, ui::Tok::R_CARD, &ICON_AA_FOLDER_32);
  }
}

// ============================================================================
// 3. ASK TOAST OVERLAY (clears BOTH fb and grayPlane — zero ghosting!)
// ============================================================================
inline void ui_draw_ask_toast_overlay(const String& replyText) {
  const ui::Rect box = ui::deckRightCardRect();
  g_canvas.fillRect(box.x, box.y, box.w, box.h, true);
  ui_clear_gray_rect(box.x, box.y, box.w, box.h);
  if (ui::isAstro()) ui_draw_thick_round_rect_asym(box.x, box.y, box.w, box.h, UiRadii::leaf(26, 6), 2, false);
  else ui_draw_thick_round_rect(box.x, box.y, box.w, box.h, ui::Tok::R_CARD, 2, false);

  ui::drawTextLeftCenteredY(box.x + 16, box.y + 22, box.w - 32, "ASK CONFIRMED", 1, FontRole::MONO, false, true);
  g_canvas.setClipRect(box.x + 14, box.y + 42, box.w - 28, box.h - 78);
  ui_draw_text_wrapped_centered(box.x + 6, box.y + 40, box.w - 12, box.h - 78, replyText, 2, false);
  g_canvas.clearClipRect();
  ui::drawTextLeftCenteredY(box.x + 16, box.bottom() - 22, box.w - 32, "Saved to Notes", 1, FontRole::MONO, false, true);

  g_canvas.displayWindowPortrait(box.x, box.y, box.w, box.h);
  g_display.controllerIdle();
}

// ============================================================================
// 4. ASK REPLY (Full TopDeck + ANSWER lower canvas)
// ============================================================================
inline void ui_draw_ask_reply_screen(const String& replyText,
                                     const String& questionText = "\"Summarize my notes\"",
                                     const String& clockStr = "15:40",
                                     uint8_t batteryPct = 87) {
  ui_clear_canvas(true);

  ui::StatusBarConfig bar;
  bar.leftIcon = &ICON_AA_ASK_18;
  bar.leftText = "ASK · AI REPLY";
  bar.showBattery = true;
  bar.batteryPct = batteryPct;
  bar.showChevDown = true;

  ui::drawTopDeckBase(bar,
                      {"BTNA · SPEAK", nullptr, "NEW", nullptr},
                      {"BTNB", nullptr, "EXIT", nullptr});

  const ui::Rect card = ui::deckRightCardRect();
  if (ui::isAstro()) ui_fill_aa_round_rect_asym(card.x, card.y, card.w, card.h, UiRadii::leaf(26, 6), false);
  else ui_fill_aa_round_rect(card.x, card.y, card.w, card.h, ui::Tok::R_CARD, false);
  ui::drawTextLeftCenteredY(card.x + 16, card.y + 22, card.w - 32, "QUESTION", 1, FontRole::MONO, true, true);
  g_canvas.setClipRect(card.x + 14, card.y + 42, card.w - 28, 96);
  g_ttf.drawTextWrapped(g_canvas, card.x + 16, card.y + 48, card.right() - 16, questionText, 21, true, false, FontRole::BOLD);
  g_canvas.clearClipRect();
  char metaBuf[32];
  snprintf(metaBuf, sizeof(metaBuf), "Today · %s", clockStr.c_str());
  ui::drawTextLeftCenteredY(card.x + 16, card.bottom() - 22, card.w - 32, metaBuf, 1, FontRole::MONO, true, true);

  ui::drawSectionHeader(260, "ANSWER", "SAVED");

  if (ui::isAstro()) {
    const ui::Rect ansBox{ui::Tok::PAD, 298, ui::Tok::CONTENT_W, ui::Tok::FOOTER_Y - 16 - 298};
    ui_draw_thick_round_rect_asym(ansBox.x, ansBox.y, ansBox.w, ansBox.h, UiRadii::leaf(26, 8), 2, true);
    g_canvas.setClipRect(ansBox.x + 16, ansBox.y + 14, ansBox.w - 32, ansBox.h - 28);
    g_ttf.drawTextWrapped(g_canvas, ansBox.x + 18, ansBox.y + 18, ansBox.right() - 18, replyText,
                          24 + static_cast<int>(g_uiFontOffset));
    g_canvas.clearClipRect();
    ui::drawButton(ui::footerFullRect(), ui::BtnStyle::FILLED_BLACK,
                   "SAVED IN NOTES · TAP TO EXIT", 2, FontRole::BOLD,
                   ui::Tok::R_CARD, &ICON_AA_STAR4_18);
  } else {
    g_canvas.setClipRect(0, 298, ui::Tok::W, ui::Tok::FOOTER_Y - 12 - 298);
    g_ttf.drawTextWrapped(g_canvas, ui::Tok::PAD, 310, ui::Tok::W - ui::Tok::PAD, replyText,
                          24 + static_cast<int>(g_uiFontOffset));
    g_canvas.clearClipRect();
    ui::drawButton(ui::footerFullRect(), ui::BtnStyle::OUTLINE_2PX,
                   "SAVED IN NOTES · TAP TO EXIT", 2, FontRole::BOLD,
                   ui::Tok::R_CARD, &ICON_AA_FOLDER_32);
  }
  ui_present_frame(false);
}

// ============================================================================
// 5. CONTROL CENTER (Single Canonical Theme — No Style UI clutter!)
// ============================================================================
inline void ui_draw_cc_frontlight_slider(const ui::Rect& area, uint8_t frontlightPct, bool partialWindow = false) {
  if (partialWindow) {
    g_canvas.fillRect(area.x - 4, area.y - 2, area.w + 8, area.h + 4, true);
    ui_clear_gray_rect(area.x - 4, area.y - 2, area.w + 8, area.h + 4);
  }
  const int lblCy = area.y + 12;
  ui::drawTextLeftCenteredY(area.x, lblCy, 160, "Frontlight", 2, FontRole::REGULAR, false, false);
  char valBuf[24];
  if (frontlightPct == 0) snprintf(valBuf, sizeof(valBuf), "-  OFF  +");
  else snprintf(valBuf, sizeof(valBuf), "-  %u%%  +", static_cast<unsigned>(frontlightPct));
  ui::drawTextRightCenteredY(area.right(), lblCy, valBuf, 1, FontRole::MONO, false, false);

  const int barY = area.y + 32;
  const int barH = 14;
  ui_fill_gray_round_rect(area.x, barY, area.w, barH, 7);
  int fillW = area.w * frontlightPct / 100;
  if (fillW >= 14) {
    ui_fill_aa_round_rect(area.x, barY, fillW, barH, 7, false);
  } else if (fillW > 0) {
    ui_clear_gray_rect(area.x, barY, fillW, barH);
    g_canvas.fillRect(area.x, barY, fillW, barH, false);
  }
  if (partialWindow) {
    ui_present_frame(false);
  }
}

inline void ui_draw_control_center_screen(const ControlCenterView& v) {
  ui_clear_canvas(true);
  const CcLayout L = CcLayout::compute();

  // Sleek rounded-bottom dark drawer
  if (ui::isAstro()) {
    ui_fill_aa_round_rect_asym(0, 24, ui::Tok::W, L.drawerBottomY - 24, {0, 0, 42, 26}, true);
  } else {
    ui_fill_aa_round_rect(0, 24, ui::Tok::W, L.drawerBottomY - 24, ui::Tok::R_DRAWER, true);
  }

  char hdr[32];
  snprintf(hdr, sizeof(hdr), "CONTROL CENTER · %s", v.clockStr.c_str());
  ui::StatusBarConfig bar;
  bar.leftText = hdr;
  bar.rightAction = "CLOSE";
  bar.showChevUp = true;
  bar.height = ui::Tok::BAR_H;
  bar.bottomDivider = true;
  ui::drawStatusBar(bar);

  // 2x2 Toggle Tiles
  ui::drawTile(L.wifiTile, v.wifiEnabled, v.wifiEnabled ? "Wi-Fi: ON" : "Wi-Fi: OFF", "Tap to toggle");
  ui::drawTile(L.bleTile, v.blePaired, v.blePaired ? "BLE: Paired" : "BLE: Ready",
               v.blePaired ? "Tap: Unpair" : "Auto on SYNC");
  ui::drawTile(L.rotateTile, v.autoRotate, "Rotate", v.autoRotate ? "ON · Auto" : "OFF");
  const char* fSub = (g_uiFontOffset == 0) ? "[S]·M·L" : (g_uiFontOffset <= 2 ? "S·[M]·L" : "S·M·[L]");
  ui::drawTile(L.textSizeTile, false, "Text", fSub);
  ui::drawTile(L.themeTile, ui::isAstro(), "Theme", ui::isAstro() ? "Space Age" : "Classic");

  // Frontlight Pill Slider
  ui_draw_cc_frontlight_slider(L.sliderArea, v.frontlightPct, false);

  // 2x2 Quick Actions
  ui::drawTile(L.wifiScanTile, false, "WI-FI", "Scan net");
  ui::drawTile(L.usbSdTile, false, "USB SD", "Mount PC");
  ui::drawTile(L.blePadTile, false, "BT PAD", "KB & Mouse");
  ui::drawTile(L.otaTile, false, "OTA", "Update");

  // Dynamic Multi-Boot App Slots
  const int nApps = static_cast<int>(v.appLabels.size());
  if (nApps > 0) {
    auto slots = ui::hsplit(L.appRow, nApps, 12);
    for (int i = 0; i < nApps; ++i) {
      char slotLbl[16];
      snprintf(slotLbl, sizeof(slotLbl), "APP %d", i);
      ui::drawTile(slots[i], false, slotLbl, v.appLabels[i].c_str());
    }
  } else {
    ui::drawButton(L.appRow, ui::BtnStyle::GRAY_OUTLINE_1PX, "No other firmware slots", 1, FontRole::MONO);
  }

  // Calm white space below drawer
  const ui::Rect closeZone{ui::Tok::PAD, L.drawerBottomY, ui::Tok::CONTENT_W, ui::Tok::H - L.drawerBottomY};
  ui::drawTextCenteredIn(closeZone, "TAP BELOW TO CLOSE", 1, FontRole::MONO, true, true);

  ui_present_frame(false);
}

// ============================================================================
// 6. WI-FI SCAN (Open hairline list + bottom RESCAN NETWORKS)
// ============================================================================
inline void ui_draw_wifi_scan_screen_ext(const std::vector<WifiScanEntry>& nets) {
  ui_clear_canvas(true);

  ui::StatusBarConfig bar;
  bar.leftIcon = &ICON_AA_WIFI_18;
  bar.leftText = "WI-FI SCAN";
  bar.rightAction = "BACK x";
  bar.height = ui::Tok::BAR_H;
  ui::drawStatusBar(bar);

  int y = 78;
  const int rowH = 82;
  if (nets.empty()) {
    ui::drawTextLeftCenteredY(24, 180, ui::Tok::CONTENT_W, "No Wi-Fi networks found.", 2, FontRole::REGULAR, true, true);
  } else {
    for (int i = 0; i < static_cast<int>(nets.size()) && i < 7; ++i) {
      const auto& n = nets[i];
      const int cy = y + rowH / 2;
      ui_blit_icon_aa(24, cy - 9, ICON_AA_WIFI_18, true, false);
      char meta[32];
      snprintf(meta, sizeof(meta), "%d dBm · %s", n.rssi, n.saved ? "Saved" : "WPA2");
      ui::drawTextRightCenteredY(ui::Tok::W - 24, cy, meta, 1, FontRole::MONO, true, true);
      int mw = ui_measure_width_mono(meta, 1);
      ui::drawTextLeftCenteredY(56, cy, ui::Tok::W - 92 - mw, n.ssid.c_str(), 2, FontRole::BOLD, true, false);
      if (i + 1 < static_cast<int>(nets.size()) && i + 1 < 7) {
        ui_draw_gray_hline(20, y + rowH - 1, ui::Tok::CONTENT_W);
      }
      y += rowH;
    }
  }

  ui::drawButton(ui::footerFullRect(), ui::BtnStyle::FILLED_BLACK,
                 "RESCAN NETWORKS", 2, FontRole::BOLD, ui::Tok::R_CARD, &ICON_AA_SYNC_18);
  ui_present_frame(true);
}

inline void ui_draw_wifi_scan_screen(const std::vector<String>& ssids) {
  std::vector<WifiScanEntry> nets;
  nets.reserve(ssids.size());
  for (size_t i = 0; i < ssids.size(); ++i) {
    nets.push_back({ssids[i], -52 - static_cast<int>(i * 9), false});
  }
  ui_draw_wifi_scan_screen_ext(nets);
}

// ============================================================================
// 7. OTA UPDATES (Compact horizontal cards + standardized Button archetype)
// ============================================================================
inline void ui_draw_ota_screen(const OtaCardView& info) {
  ui_clear_canvas(true);

  ui::StatusBarConfig bar;
  bar.leftIcon = &ICON_AA_CHIP_18;
  bar.leftText = "OTA UPDATES";
  bar.rightAction = "BACK x";
  bar.height = ui::Tok::BAR_H;
  ui::drawStatusBar(bar);

  auto drawOtaCard = [&](const ui::Rect& r, const char* title, const String& inst,
                         const String& avail, bool updateAvail) {
    if (ui::isAstro()) ui_draw_thick_round_rect_asym(r.x, r.y, r.w, r.h, UiRadii::leaf(26, 7), 2, true);
    else ui_draw_thick_round_rect(r.x, r.y, r.w, r.h, 12, 2, true);
    const ui::Rect btn{r.right() - 18 - 112, r.cy() - 22, 112, 44};
    const int textMaxW = btn.x - (r.x + 18) - 12;

    ui::drawTextLeftCenteredY(r.x + 18, r.cy() - 17, textMaxW, title, 2, FontRole::BOLD, true, false);
    char sub[64];
    if (updateAvail) snprintf(sub, sizeof(sub), "%s -> %s available", inst.c_str(), avail.c_str());
    else snprintf(sub, sizeof(sub), "%s · Up to date", inst.c_str());
    ui::drawTextLeftCenteredY(r.x + 18, r.cy() + 17, textMaxW, sub, 1, FontRole::MONO, true, true);

    ui::drawButton(btn,
                   updateAvail ? ui::BtnStyle::FILLED_BLACK : ui::BtnStyle::GRAY_OUTLINE_2PX,
                   updateAvail ? "UPDATE" : "FLASH", 1, FontRole::MONO, ui::Tok::R_BTN);
  };

  const OtaLayout L = OtaLayout::compute();
  drawOtaCard(L.cpCard, "APP 0 · CrossPoint", info.cpInstalled, info.cpLatest, info.cpUpdateAvail);
  drawOtaCard(L.mmCard, "APP 1 · MonoMesh",   info.mmInstalled, info.mmLatest, info.mmUpdateAvail);

  ui::drawButton(ui::footerFullRect(), ui::BtnStyle::OUTLINE_2PX,
                 "HOME", 2, FontRole::BOLD, ui::Tok::R_CARD, &ICON_AA_ARROW_LEFT_16);
  ui_present_frame(true);
}

// ============================================================================
// 8. BLE HID PAD (Split Portrait: Top Bar [Vol -/+] + Touchpad + IT Keyboard)
// ============================================================================
struct BlePadView {
  bool connected = false;
  inkbrain::KbMode kbMode = inkbrain::KbMode::LETTERS;
  inkbrain::ShiftState shift = inkbrain::ShiftState::OFF;
};

struct BlePadLayout {
  static constexpr int BAR_H = 58;
  static constexpr int DIV_Y = 404;
  static constexpr int SCROLL_STRIP_X = 436;
  static constexpr int KB_START_Y = 414;
  static constexpr int KB_KEY_W = 40;
  static constexpr int KB_KEY_H = 70;
  static constexpr int KB_GAP_X = 4;
  static constexpr int KB_GAP_Y = 6;
  static constexpr int KB_SIDE_W = 64;
  static constexpr int KB_BOT_Y = 720;
  static constexpr int KB_BOT_H = 64;

  ui::Rect exitBtn{0, 0, 108, BAR_H};
  ui::Rect volDownBtn{ui::Tok::W - 134, 10, 56, 38};
  ui::Rect volUpBtn{ui::Tok::W - 70, 10, 56, 38};
  ui::Rect padZone{0, BAR_H, ui::Tok::W, DIV_Y - BAR_H};
  ui::Rect kbZone{0, DIV_Y + 2, ui::Tok::W, ui::Tok::H - (DIV_Y + 2)};
  ui::Rect symBtn{20, KB_BOT_Y, 96, KB_BOT_H};
  ui::Rect spaceBtn{126, KB_BOT_Y, ui::Tok::W - 252, KB_BOT_H};
  ui::Rect enterBtn{ui::Tok::W - 116, KB_BOT_Y, 96, KB_BOT_H};

  static BlePadLayout compute() { return {}; }
};

enum class BlePadKeyKind : uint8_t {
  NONE = 0,
  CHAR,
  BACKSPACE,
  ENTER,
  SPACE,
  SHIFT_TOGGLED,
  MODE_TOGGLED,
};

struct BlePadKeyHit {
  BlePadKeyKind kind = BlePadKeyKind::NONE;
  char ch = 0;
};

inline const char* const* ble_pad_kb_rows(inkbrain::KbMode mode, inkbrain::ShiftState shift) {
  static const char* const kLower[4] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
  static const char* const kUpper[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
  static const char* const kSyms[4]  = {"!@#$%^&*()", "-/:;\"$&@~|", ".,?!'[]{}", "_+=\\<>`"};
  if (mode == inkbrain::KbMode::SYMBOLS) return kSyms;
  return (shift == inkbrain::ShiftState::OFF) ? kLower : kUpper;
}

inline void ui_draw_ble_pad_bar(bool connected, bool partialWindow = false) {
  const BlePadLayout L = BlePadLayout::compute();
  const int w = ui::Tok::W;
  g_canvas.fillRect(0, 0, w, L.BAR_H, false);
  ui_clear_gray_rect(0, 0, w, L.BAR_H);

  if (ui::isAstro()) {
    ui_fill_aa_round_rect_asym(0, 0, w, L.BAR_H, UiRadii::visorBr(24), true);
  } else {
    g_canvas.fillRect(0, 0, w, L.BAR_H, true);
  }

  // Left: exit + live BLE HID status
  ui::drawTextLeftCenteredY(18, L.BAR_H / 2, 82, "< EXIT", 1, FontRole::MONO, false, false);
  g_canvas.fillRect(98, 16, 1, L.BAR_H - 32, false);

  const int statusX = 112;
  if (connected) {
    ui_fill_aa_round_rect(statusX, L.BAR_H / 2 - 4, 8, 8, 4, false);
    ui::drawTextLeftCenteredY(statusX + 16, L.BAR_H / 2, L.volDownBtn.x - statusX - 24,
                              "PAD · CONNECTED", 1, FontRole::MONO, false, false);
  } else {
    ui::drawTextLeftCenteredY(statusX, L.BAR_H / 2, L.volDownBtn.x - statusX - 8,
                              "PAD · PAIRING", 1, FontRole::MONO, false, true);
  }

  // Right: Volume [-] [+] buttons (matching sketch)
  ui::drawButton(L.volDownBtn, ui::BtnStyle::FILLED_WHITE, "-", 3, FontRole::BOLD, 8);
  ui::drawButton(L.volUpBtn, ui::BtnStyle::FILLED_WHITE, "+", 3, FontRole::BOLD, 8);

  if (partialWindow) {
    g_canvas.displayWindowPortrait(0, 0, w, L.BAR_H + 2);
    g_display.controllerIdle();
  }
}

inline void ui_draw_ble_pad_keyboard(inkbrain::KbMode kbMode, inkbrain::ShiftState shift,
                                     bool partialWindow = false) {
  const BlePadLayout L = BlePadLayout::compute();
  g_canvas.fillRect(0, L.DIV_Y + 2, ui::Tok::W, ui::Tok::H - (L.DIV_Y + 2), false);
  ui_clear_gray_rect(0, L.DIV_Y + 2, ui::Tok::W, ui::Tok::H - (L.DIV_Y + 2));

  const char* const* rows = ble_pad_kb_rows(kbMode, shift);
  for (int r = 0; r < 3; ++r) {
    const int len = static_cast<int>(strlen(rows[r]));
    const int rowW = len * L.KB_KEY_W + (len - 1) * L.KB_GAP_X;
    const int rowX = (ui::Tok::W - rowW) / 2;
    const int y = L.KB_START_Y + r * (L.KB_KEY_H + L.KB_GAP_Y);
    for (int c = 0; c < len; ++c) {
      const int x = rowX + c * (L.KB_KEY_W + L.KB_GAP_X);
      char chStr[2] = {rows[r][c], 0};
      ui::drawButton({x, y, L.KB_KEY_W, L.KB_KEY_H}, ui::BtnStyle::OUTLINE_1PX, chStr, 3, FontRole::BOLD, 8);
    }
  }

  // Row 3: [SHF] [z x c v b n m] [DEL]
  const int r3Y = L.KB_START_Y + 3 * (L.KB_KEY_H + L.KB_GAP_Y);
  if (shift == inkbrain::ShiftState::OFF || kbMode == inkbrain::KbMode::SYMBOLS) {
    ui::drawButton({20, r3Y, L.KB_SIDE_W, L.KB_KEY_H}, ui::BtnStyle::OUTLINE_1PX, "SHF", 1, FontRole::MONO, 8);
  } else {
    ui::drawButton({20, r3Y, L.KB_SIDE_W, L.KB_KEY_H}, ui::BtnStyle::FILLED_BLACK,
                   shift == inkbrain::ShiftState::ONESHOT ? "SHF" : "CAP", 1, FontRole::MONO, 8);
  }

  const int r3Len = static_cast<int>(strlen(rows[3]));
  const int r3StartX = 20 + L.KB_SIDE_W + L.KB_GAP_X;
  for (int c = 0; c < r3Len; ++c) {
    const int x = r3StartX + c * (L.KB_KEY_W + L.KB_GAP_X);
    char chStr[2] = {rows[3][c], 0};
    ui::drawButton({x, r3Y, L.KB_KEY_W, L.KB_KEY_H}, ui::BtnStyle::OUTLINE_1PX, chStr, 3, FontRole::BOLD, 8);
  }

  const int delX = ui::Tok::W - 20 - L.KB_SIDE_W;
  ui::drawButton({delX, r3Y, L.KB_SIDE_W, L.KB_KEY_H}, ui::BtnStyle::OUTLINE_1PX, "DEL", 1, FontRole::MONO, 8);

  // Row 4: [#+= / abc] [SPACE] [ENTER]
  ui::drawButton(L.symBtn, ui::BtnStyle::OUTLINE_1PX,
                 kbMode == inkbrain::KbMode::LETTERS ? "#+=" : "abc", 2, FontRole::BOLD, 8);
  ui::drawButton(L.spaceBtn, ui::BtnStyle::OUTLINE_1PX, "SPACE · IT", 1, FontRole::MONO, 8);
  ui::drawButton(L.enterBtn, ui::BtnStyle::FILLED_BLACK, "ENTER", 1, FontRole::MONO, 8);

  if (partialWindow) {
    g_canvas.displayWindowPortrait(0, L.DIV_Y + 2, ui::Tok::W, ui::Tok::H - (L.DIV_Y + 2));
    g_display.controllerIdle();
  }
}

inline void ui_draw_ble_pad_screen(const BlePadView& v) {
  ui_clear_canvas(true);
  const BlePadLayout L = BlePadLayout::compute();

  ui_draw_ble_pad_bar(v.connected, false);

  // Touchpad matte area + subtle right-edge scroll strip
  ui_draw_dotted_vline(L.SCROLL_STRIP_X, L.BAR_H + 14, L.DIV_Y - L.BAR_H - 28, true);
  const ui::Rect mainPad{0, L.BAR_H, L.SCROLL_STRIP_X, L.DIV_Y - L.BAR_H};
  ui::drawTextCenteredIn({mainPad.x, mainPad.cy() - 22, mainPad.w, 28},
                         "TOUCHPAD", 2, FontRole::BOLD, true, true);
  ui::drawTextCenteredIn({mainPad.x, mainPad.cy() + 10, mainPad.w, 22},
                         "TAP=CLICK · HOLD=R-CLICK", 1, FontRole::MONO, true, true);

  // Scroll strip hints
  const ui::Rect strip{L.SCROLL_STRIP_X, L.BAR_H, ui::Tok::W - L.SCROLL_STRIP_X, L.DIV_Y - L.BAR_H};
  ui::drawTextCenteredIn({strip.x, strip.y + 12, strip.w, 24}, "^", 2, FontRole::MONO, true, true);
  ui::drawTextCenteredIn({strip.x, strip.cy() - 12, strip.w, 24}, "SCR", 1, FontRole::MONO, true, true);
  ui::drawTextCenteredIn({strip.x, strip.bottom() - 36, strip.w, 24}, "v", 2, FontRole::MONO, true, true);

  // Crisp 2px divider between Touchpad and Keyboard
  g_canvas.fillRect(0, L.DIV_Y, ui::Tok::W, 2, true);

  ui_draw_ble_pad_keyboard(v.kbMode, v.shift, false);
  ui_present_frame(false);
}

inline BlePadKeyHit ble_pad_hit_test_keyboard(int tx, int ty,
                                              inkbrain::KbMode& kbMode,
                                              inkbrain::ShiftState& shift) {
  const BlePadLayout L = BlePadLayout::compute();
  const char* const* rows = ble_pad_kb_rows(kbMode, shift);

  for (int r = 0; r < 3; ++r) {
    const int y = L.KB_START_Y + r * (L.KB_KEY_H + L.KB_GAP_Y);
    if (ty >= y && ty <= y + L.KB_KEY_H) {
      const int len = static_cast<int>(strlen(rows[r]));
      const int rowW = len * L.KB_KEY_W + (len - 1) * L.KB_GAP_X;
      const int rowX = (ui::Tok::W - rowW) / 2;
      if (tx >= rowX) {
        const int c = (tx - rowX) / (L.KB_KEY_W + L.KB_GAP_X);
        const int inKeyX = (tx - rowX) % (L.KB_KEY_W + L.KB_GAP_X);
        if (c >= 0 && c < len && inKeyX < L.KB_KEY_W) {
          return {BlePadKeyKind::CHAR, rows[r][c]};
        }
      }
    }
  }

  const int r3Y = L.KB_START_Y + 3 * (L.KB_KEY_H + L.KB_GAP_Y);
  if (ty >= r3Y && ty <= r3Y + L.KB_KEY_H) {
    if (tx >= 20 && tx < 20 + L.KB_SIDE_W) {
      inkbrain::kb_press_shift(kbMode, shift);
      return {BlePadKeyKind::SHIFT_TOGGLED, 0};
    }
    const int delX = ui::Tok::W - 20 - L.KB_SIDE_W;
    if (tx >= delX) {
      return {BlePadKeyKind::BACKSPACE, 0};
    }
    const int r3Len = static_cast<int>(strlen(rows[3]));
    const int r3StartX = 20 + L.KB_SIDE_W + L.KB_GAP_X;
    if (tx >= r3StartX) {
      const int c = (tx - r3StartX) / (L.KB_KEY_W + L.KB_GAP_X);
      const int inKeyX = (tx - r3StartX) % (L.KB_KEY_W + L.KB_GAP_X);
      if (c >= 0 && c < r3Len && inKeyX < L.KB_KEY_W) {
        return {BlePadKeyKind::CHAR, rows[3][c]};
      }
    }
  }

  if (L.symBtn.contains(tx, ty)) {
    inkbrain::kb_toggle_mode(kbMode, shift);
    return {BlePadKeyKind::MODE_TOGGLED, 0};
  }
  if (L.spaceBtn.contains(tx, ty)) {
    return {BlePadKeyKind::SPACE, ' '};
  }
  if (L.enterBtn.contains(tx, ty)) {
    return {BlePadKeyKind::ENTER, '\n'};
  }
  return {};
}

