#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "epd_canvas.h"
#include "ttf_renderer.h"
#include "ui_icons.h"
#include "ui_kit.h"
#include "ui_screens.h"
#include "text_keyboard.h"
#include "md_viewer.h"

EInkDisplay g_display;
PortraitCanvas g_canvas(g_display);
TtfMarkdownRenderer g_ttf;
uint8_t g_uiFontOffset = 0;
uint8_t g_uiTheme = 0;

static void ttf_text_hook(int x, int y, const char* s, int scale, bool black) {
  g_ttf.drawTextLine(g_canvas, x, y, s, ui_scale_px(scale), black);
}

// Automated optical-centering invariant check: measures actual drawn ink pixels inside `r`
// (excluding the border inset) and verifies the ink centroid is within ±2px of `r` center in X and Y!
static bool verify_box_centered(const char* screen, const char* label, const ui::Rect& r, bool inkIsBlack) {
  constexpr int PANEL_H = PortraitCanvas::PANEL_H;
  constexpr int PANEL_W_BYTES = PortraitCanvas::PANEL_W_BYTES;
  const uint8_t* fb = g_display.getFrameBuffer();
  const ui::Rect inner = r.inset(4, 4);
  int minX = 10000, maxX = -10000, minY = 10000, maxY = -10000;
  for (int ly = inner.y; ly < inner.bottom(); ++ly) {
    for (int lx = inner.x; lx < inner.right(); ++lx) {
      const int phyX = ly;
      const int phyY = PANEL_H - 1 - lx;
      const uint32_t idx = static_cast<uint32_t>(phyY) * PANEL_W_BYTES + (phyX >> 3);
      const uint8_t mask = static_cast<uint8_t>(0x80u >> (phyX & 7));
      const bool isWhite = (fb[idx] & mask) != 0;
      const bool isInk = inkIsBlack ? !isWhite : isWhite;
      if (isInk) {
        if (lx < minX) minX = lx;
        if (lx > maxX) maxX = lx;
        if (ly < minY) minY = ly;
        if (ly > maxY) maxY = ly;
      }
    }
  }
  if (minX >= maxX || minY >= maxY) {
    std::fprintf(stderr, "CENTER_ASSERT FAIL [%s/%s]: no ink found inside rect!\n", screen, label);
    return false;
  }
  const int inkCx = (minX + maxX) / 2;
  const int inkCy = (minY + maxY) / 2;
  const int dx = std::abs(inkCx - r.cx());
  const int dy = std::abs(inkCy - r.cy());
  if (dx > 2 || dy > 2) {
    std::fprintf(stderr, "CENTER_ASSERT FAIL [%s/%s]: inkCenter=(%d,%d) vs rectCenter=(%d,%d) delta=(%d,%d)\n",
                 screen, label, inkCx, inkCy, r.cx(), r.cy(), dx, dy);
    return false;
  }
  return true;
}

static bool save_ppm(const std::string& path) {
  FILE* fp = std::fopen(path.c_str(), "wb");
  if (!fp) {
    std::fprintf(stderr, "Failed to open %s\n", path.c_str());
    return false;
  }
  constexpr int W = PortraitCanvas::WIDTH;
  constexpr int H = PortraitCanvas::HEIGHT;
  constexpr int PANEL_H = PortraitCanvas::PANEL_H;
  constexpr int PANEL_W_BYTES = PortraitCanvas::PANEL_W_BYTES;

  std::fprintf(fp, "P6\n%d %d\n255\n", W, H);
  const uint8_t* fb = g_display.getFrameBuffer();
  const uint8_t* gray = g_display.getGrayBuffer();
  const bool useGray = g_display.hasGrayOverlay();

  // E-ink 3-tone palette matching PaperMonoDriver (Paper White, Mid Gray ~40%, Ink Black)
  const uint8_t whiteRGB[3] = {0xF2, 0xF2, 0xEE};
  const uint8_t grayRGB[3]  = {0x8E, 0x8E, 0x88};
  const uint8_t blackRGB[3] = {0x18, 0x18, 0x18};

  std::vector<uint8_t> row(W * 3);
  for (int ly = 0; ly < H; ++ly) {
    for (int lx = 0; lx < W; ++lx) {
      const int phyX = ly;
      const int phyY = PANEL_H - 1 - lx;
      const uint32_t idx = static_cast<uint32_t>(phyY) * PANEL_W_BYTES + (phyX >> 3);
      const uint8_t mask = static_cast<uint8_t>(0x80u >> (phyX & 7));
      const bool isWhite = (fb[idx] & mask) != 0;
      const bool isGray = useGray && ((gray[idx] & mask) != 0);
      const uint8_t* rgb = isGray ? grayRGB : (isWhite ? whiteRGB : blackRGB);
      row[lx * 3 + 0] = rgb[0];
      row[lx * 3 + 1] = rgb[1];
      row[lx * 3 + 2] = rgb[2];
    }
    std::fwrite(row.data(), 1, row.size(), fp);
  }
  std::fclose(fp);
  return true;
}

int main(int argc, char** argv) {
  std::string outDir = (argc >= 2) ? argv[1] : ".";
  if (const char* envTheme = std::getenv("INKBRAIN_SIM_THEME")) {
    g_uiTheme = (std::strcmp(envTheme, "space-age") == 0 || std::strcmp(envTheme, "astro") == 0 || std::strcmp(envTheme, "1") == 0) ? 1 : 0;
  }
  if (const char* envFont = std::getenv("INKBRAIN_SIM_FONT")) {
    SDCardManager::getInstance().setFontPath(envFont);
  }
  if (const char* envBold = std::getenv("INKBRAIN_SIM_FONT_BOLD")) {
    SDCardManager::getInstance().setBoldFontPath(envBold);
  }
  if (const char* envMono = std::getenv("INKBRAIN_SIM_FONT_MONO")) {
    SDCardManager::getInstance().setMonoFontPath(envMono);
  }

  if (!g_ttf.begin()) {
    std::fprintf(stderr, "ERROR: Failed to initialize host TTF renderer!\n");
    return 1;
  }
  g_canvas.setTextHook(ttf_text_hook);

  bool allCentered = true;
  std::vector<AgendaPreviewItem> agenda = {
      {"16:30", "Supplier call", false, false},
      {"18:00", "Dentist checkup", false, false},
      {"", "Send weekly report", true, false},
      {"", "Server backup check", true, true},
  };
  std::vector<NotifItem> noNotifs;
  int notifIdx = 0;

  // 1. HOME
  {
    ui_clear_canvas(true);
    HomeUpperView v;
    v.clockStr = "15:42";
    v.batteryPct = 87;
    v.pendingWavs = 2;
    v.unreadReplies = 2;
    v.sdOk = true;
    v.blePaired = true;
    ui_draw_home_upper_deck(v, false);
    ui_draw_home_agenda_area(false, noNotifs, notifIdx, agenda, false, false);
    ui_draw_home_footer();
    ui_present_frame(false);
    allCentered &= verify_box_centered("ui_home", "NOTES", ui::footerFullRect(), !ui::isAstro());
    save_ppm(outDir + "/ui_home.ppm");
  }

  // 2. CONTROL CENTER
  {
    ControlCenterView cc;
    cc.clockStr = "15:42";
    cc.wifiEnabled = true;
    cc.blePaired = true;
    cc.autoRotate = true;
    cc.frontlightPct = 55;
    cc.appLabels = {"CrossPoint", "MonoMesh"};
    ui_draw_control_center_screen(cc);
    save_ppm(outDir + "/ui_control_center.ppm");
  }

  // 3. RECORDING
  {
    ui_clear_canvas(true);
    HomeUpperView v;
    v.clockStr = "15:45";
    v.batteryPct = 87;
    v.blePaired = true;
    v.isRecording = true;
    v.isAskRec = false;
    v.recMinutes = 12;
    v.recSeconds = 0;
    v.highlightCount = 3;
    ui_draw_home_upper_deck(v, false);
    ui_draw_home_agenda_area(true, noNotifs, notifIdx, agenda, false, false);
    ui_present_frame(false);
    save_ppm(outDir + "/ui_recording.ppm");
  }

  // 4. ASK RECORDING
  {
    ui_clear_canvas(true);
    HomeUpperView v;
    v.clockStr = "15:46";
    v.batteryPct = 87;
    v.blePaired = true;
    v.isRecording = true;
    v.isAskRec = true;
    v.recMinutes = 0;
    v.recSeconds = 4;
    ui_draw_home_upper_deck(v, false);
    ui_draw_home_agenda_area(true, noNotifs, notifIdx, agenda, false, true);
    ui_present_frame(false);
    save_ppm(outDir + "/ui_ask.ppm");
  }

  // 5. ASK TOAST
  {
    ui_clear_canvas(true);
    HomeUpperView v;
    v.clockStr = "15:42";
    v.batteryPct = 87;
    v.pendingWavs = 2;
    v.unreadReplies = 2;
    v.blePaired = true;
    ui_draw_home_upper_deck(v, false);
    ui_draw_home_agenda_area(false, noNotifs, notifIdx, agenda, false, false);
    ui_draw_home_footer();
    ui_draw_ask_toast_overlay("Dentist: Tue 15:00. Reminder 1h before.");
    ui_present_frame(false);
    save_ppm(outDir + "/ui_ask_toast.ppm");
  }

  // 6. ASK REPLY
  {
    ui_draw_ask_reply_screen(
        "• Power trace width increased to 0.3 mm for stable current.\n\n"
        "• LoRa antenna moved to top edge away from battery pack.\n\n"
        "• Verify pull-up resistors on GPIO2 and GPIO3 before rev B.",
        "\"Summarize the PCB notes\"",
        "15:40",
        87);
    allCentered &= verify_box_centered("ui_ask_reply", "FOOTER", ui::footerFullRect(), !ui::isAstro());
    save_ppm(outDir + "/ui_ask_reply.ppm");
  }

  // 7. VAULT / NOTES
  {
    std::vector<VaultEntry> entries = {
        {"Daily", "/vault/Daily", true},
        {"Projects", "/vault/Projects", true},
        {"00_Agenda_Oggi.md", "/vault/00_Agenda_Oggi.md", false},
        {"PCB_Project.md", "/vault/PCB_Project.md", false},
        {"InkBrain_Ideas.md", "/vault/InkBrain_Ideas.md", false},
        {"Groceries.md", "/vault/Groceries.md", false},
    };
    draw_vault_browser("/vault", entries, 0, false);
    auto fb = ui::footer3Rects();
    allCentered &= verify_box_centered("ui_vault", "PREV", fb[0], true);
    allCentered &= verify_box_centered("ui_vault", "HOME", fb[1], true);
    allCentered &= verify_box_centered("ui_vault", "NEXT", fb[2], true);
    save_ppm(outDir + "/ui_vault.ppm");
  }

  // 8. MARKDOWN READER
  {
    std::vector<String> mdLines = {
        "# Today's Agenda",
        "",
        "- 10:00 Project standup",
        "- 16:30 Supplier call",
        "",
        "## Open Tasks",
        "- [ ] Send weekly report",
        "- [x] Server backup check",
        "- [ ] Order roasted beans",
    };
    size_t nextLine = 0;
    std::vector<RenderedCheckbox> cbs;
    draw_markdown_page("/vault/00_Agenda_Oggi.md", mdLines, 0, nextLine, cbs, false);
    auto fb = ui::footer3Rects();
    allCentered &= verify_box_centered("ui_markdown", "PREV", fb[0], true);
    allCentered &= verify_box_centered("ui_markdown", "HOME", fb[1], true);
    allCentered &= verify_box_centered("ui_markdown", "NEXT", fb[2], true);
    save_ppm(outDir + "/ui_markdown.ppm");
  }

  // 9. OTA UPDATES
  {
    OtaCardView ota;
    ota.cpInstalled = "v1.4.2";
    ota.cpLatest = "v1.5.0";
    ota.cpSize = 1677721;
    ota.cpUpdateAvail = true;
    ota.mmInstalled = "v1.1.0";
    ota.mmLatest = "v1.1.0";
    ota.mmSize = 1468006;
    ota.mmUpdateAvail = false;
    ui_draw_ota_screen(ota);
    allCentered &= verify_box_centered("ui_ota", "HOME", ui::footerFullRect(), true);
    save_ppm(outDir + "/ui_ota.ppm");
  }

  // 10. WI-FI SCAN
  {
    std::vector<WifiScanEntry> nets = {
        {"FritzBox_5G", -52, true},
        {"Studio_Lab", -64, false},
        {"iPhone_Hotspot", -71, true},
        {"Guest_Office", -82, false},
    };
    ui_draw_wifi_scan_screen_ext(nets);
    allCentered &= verify_box_centered("ui_wifi_scan", "RESCAN", ui::footerFullRect(), false);
    save_ppm(outDir + "/ui_wifi_scan.ppm");
  }

  // 11. WI-FI PASSWORD KEYBOARD
  {
    draw_text_keyboard("Wi-Fi: FritzBox_5G", "my_password_123", KbMode::LETTERS, ShiftState::OFF, false, "SAVE");
    allCentered &= verify_box_centered("ui_wifi_kb", "SAVE", {KB_SAVE_X, 10, KB_SAVE_W, 38}, true);
    allCentered &= verify_box_centered("ui_wifi_kb", "BACK", {20, KB_BOT_Y, 100, KB_BOT_H}, true);
    save_ppm(outDir + "/ui_wifi_kb.ppm");
  }

  // 12. NOTE APPEND / EDIT KEYBOARD
  {
    draw_text_keyboard("ADD: 00_Agenda_Oggi", "Remember to verify the new ui_kit archetypes on Paper S3.",
                       KbMode::LETTERS, ShiftState::OFF, true, "QUEUE");
    allCentered &= verify_box_centered("ui_note_edit", "QUEUE", {KB_SAVE_X, 10, KB_SAVE_W, 38}, true);
    save_ppm(outDir + "/ui_note_edit.ppm");
  }


  // 13. BLE HID PAD (TOUCHPAD + IT KEYBOARD + VOL +/-)
  {
    BlePadView pad;
    pad.connected = true;
    pad.kbMode = inkbrain::KbMode::LETTERS;
    pad.shift = inkbrain::ShiftState::OFF;
    ui_draw_ble_pad_screen(pad);
    const BlePadLayout PL = BlePadLayout::compute();
    allCentered &= verify_box_centered("ui_ble_pad", "VOL-", PL.volDownBtn, true);
    allCentered &= verify_box_centered("ui_ble_pad", "VOL+", PL.volUpBtn, true);
    allCentered &= verify_box_centered("ui_ble_pad", "SPACE", PL.spaceBtn, true);
    allCentered &= verify_box_centered("ui_ble_pad", "ENTER", PL.enterBtn, false);
    save_ppm(outDir + "/ui_ble_pad.ppm");
  }

  if (!allCentered) {
    std::fprintf(stderr, "ERROR: One or more UI buttons failed optical centering assertions!\n");
    return 2;
  }
  std::printf("RENDERED_13_REAL_FIRMWARE_PPMS (ALL_CENTER_ASSERTIONS_PASS)\n");
  return 0;
}
