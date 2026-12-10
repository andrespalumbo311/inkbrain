# InkBrain PaperMono — Design Language Specification

## 1. Target Hardware & Physical Geometry (M5Stack PaperMono `C153`)
- **Display:** `480 × 800 px` portrait (`3.97"` SSD1677 monochrome E-Ink, 4-level grayscale / fast 1-bit UI).
- **Physical Body:** `61.0 × 101.0 × 8.0 mm`, matte warm light-gray shell.
- **Display Bezels:** `4.89 mm` top, `5.08 mm` left/right, `9.71 mm` bottom chin.
- **Left-Edge Hardware Controls (screen-relative Y coordinates):**
  - **`BtnA` (GPIO 2):** `y = 26..116 px` — Short click: `REC` (or `STOP` while recording). Hold (`>= 450 ms`): `ASK` Push-to-Talk.
  - **`BtnB` (GPIO 3):** `y = 137..227 px` — `SYNC` (Wi-Fi first → BLE fallback), or `MARK` highlight while recording.
  - **`Power` (M5PM1):** `y = 433..523 px` — Wake / Reset / Shutdown.

---

## 2. E-Ink Visual Tokens & Typography
- **High-Contrast Palette:**
  - Paper White (`0xFF` / `#F2F2EE`)
  - Ink Black (`0x00` / `#181818`)
  - Hairline / Dotted Dividers: alternating `1px` dot pattern on 1-bit buffers (`ui_draw_dotted_hline` / `ui_draw_dotted_vline`) for clean visual hierarchy without muddy dithering.
- **Dynamic Font Scaling:**
  - `g_uiFontOffset` (`0 = S`, `2 = M`, `4 = L`), persisted in NVS (`inkbrain_ui/"font_off"`).
  - All button labels pass through `ui_draw_text_fit` or centered layout guards to prevent overflow at `Text: L`.
- **Icons:** `16 × 16` 1-bit crisp monochrome bitmaps (`ui_icons.h`) scaled `1×` (status bar) or `2×` (action tiles, `NOTES` footer, `REC`/`SYNC`/`ASK`).

---

## 3. Switchable Dual Themes (`Edge` & `Deck`)
Saved in NVS (`inkbrain_ui/"ui_theme"`):
- **`0` — `Edge` (Default):**
  - Flush-left unified black hardware dock (`x = 0..206, y = 18..236`) aligned directly to `BtnA` and `BtnB`, with `3 px` white vertical ticks (`x = 16`), `REC` above `◀ BTNA · HOLD ASK`, inset dotted divider (`y = 127`), and `◀ BTNB · Q:XX` above `SYNC`.
  - Right column (`x = 218..460`): rounded Nav A status bar (`y = 18..62`) + crisp `2px` bordered white `ASK` pad (`y = 72..236`).
- **`1` — `Deck`:**
  - Full-bleed dark top deck (`0..480 × 0..242`).
  - Slim dark status bar (`y = 0..38`), left hardware column (`x = 20..196`) with inset dotted divider (`y = 138`), right inverted white `ASK` pad (`x = 218..460, y = 48..226`).

Both themes share **100% of the lower canvas (`y >= 256`)**:
- **Open Agenda & Notifications (`y = 256..702`):** Zero outer box around the Agenda; `[ICON_CAL] TODAY · AGENDA & TASKS` header, active notification banner with `[×]` dismiss and dot pagination, and up to 4–5 hairline rows from `/vault/00_Agenda_Oggi.md` with interactive-style checkboxes.
- **Single Footer (`y = 716..780`):** Full-width `[ICON_FOLDER] NOTES` button (no duplicate `SYSTEM` button).

---

## 4. Nav A · Control Center & Screen Matrix
Tapping the top status bar (`▾`) opens **Nav A · Control Center** (`AppState::CONTROL_CENTER`):
- **Style Switcher:** `Style: [Edge] | [Deck]` switches `g_uiTheme` live and persists to NVS.
- **Connectivity & UX Tiles:** `Wi-Fi` (`ON/OFF`), `BLE` (`Paired / Unpaired`, tap to unpair bonds safely), `Rotate` (`AUTO ON/OFF`), `Text` (`S / M / L`).
- **Frontlight Slider:** `-` / progress bar / `+` (`0..100%` with partial refresh).
- **Quick Actions:** `WI-FI SCAN`, `USB SD`, `OTA`, `SYNC`.
- **Multi-Boot Slots:** Dynamic `ota_0..ota_3` launch buttons.
