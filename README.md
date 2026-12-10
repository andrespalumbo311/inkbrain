# InkBrain — M5Stack PaperMono AI Voice Notes & Second Brain

> [!WARNING]
> **Pre-hardware status:** InkBrain has **not yet been tested on real M5Stack PaperMono (C153) hardware** — physical device testing is planned for **mid-December 2026**. The C++20 firmware core tests, pixel-exact `480×800` framebuffer simulator, Android companion app, and backend API are verified in simulation and unit tests.

**InkBrain** turns the **M5Stack PaperMono (C153)** into an ultra-low-power E-Ink voice recorder, AI Second Brain client, and dynamic multi-boot launcher.

## Key Features
- **PaperMono Atomic E-Ink UI & Nav A Control Center:**
  - Single canonical dark-deck E-Ink design built on a declarative C++ UI Kit (`ui_kit.h`: `StatusBar`, `TopDeck`, `Button`, `Tile`, `SectionHeader`) with 3-font PSRAM typography (Sans Regular, Sans Bold, Monospace), SDF anti-aliased rounded corners, and 3-tone hardware anti-aliasing.
  - CAD-aligned `BtnA` / `BtnB` hints with 3-tone AA Lucide SVG icons, **Open Agenda** (`00_Agenda_Oggi.md`) with interactive task checkboxes, and a single `NOTES` archive footer.
  - Tap the top statusbar (`INKBRAIN · 15:42 · BAT · BT v`) to open **Nav A Control Center**: `Wi-Fi` / `BLE Unpair` / `Rotate` / `Text Size` toggles, `Frontlight` pill slider, Quick Actions (`WI-FI`, `USB SD`, `OTA`), and dynamic Multi-Boot slots.
  - See [`docs/design-language.md`](./docs/design-language.md) for full geometry, typography, and icon specs.
- **Instant Capture (`BtnA`):**
  - **Short click:** Starts/stops standard voice recording (`REC_*.wav`, 16 kHz mono PCM in PSRAM ring buffer).
  - **Hold (`>= 450 ms`):** Push-to-Talk **ASK** mode — records from `t=0` and sends immediately on release.
  - **`BtnB` while recording:** Drops highlight timestamps (`X-Highlights`).
- **Low-Power Design:**
  - Wi-Fi is **OFF** at boot and during recording (`WIFI_OFF`), waking only on `SYNC`, `ASK`, `WI-FI`, or `OTA` with fast pre-scan + RSSI sorting.
  - **BLE Fallback On-Demand (`android/`):** If no known Wi-Fi or backend `/health` is reachable during `SYNC` or `ASK`, Wi-Fi turns off and PaperMono advertises over BLE (`InkBrain-PaperMono`) with Secure Connections bonding so the native Kotlin/Compose Android companion app can bridge transfers over the phone's connection (e.g. Tailscale) with automatic background wake-up.
  - CPU drops to **80 MHz** during recording, touch is disabled to prevent pocket taps, E-Ink updates every 60s aligned with SD sync, and inactivity triggers full **M5PM1 L0 shutdown** (~18–21 µA).
- **Offline-First Sync & Notes Viewer:**
  - Offline `ASK` questions queue as `ASK_*.wav`, upload silently after `REC_*.wav` during `SYNC`, and surface directly via the `replies ->` counter inside the `ASK` pad.
  - Built-in TTF Markdown viewer with `A-` / `A+` dynamic font sizing (persisted in NVS) and interactive checkboxes.
- **Dynamic Multi-Boot Launcher & OTA (`factory` partition):**
  - Automatically scans `ota_0..ota_3` partitions at boot (`esp_ota_get_partition_description`) and dynamically renders launch buttons in **Control Center** **only for the firmware actually installed**.
  - Built-in **OTA Updates** screen to update secondary firmware slots over Wi-Fi without touching `factory`.
  - Hold **`BtnA`** during power-on/reset (via `bootloader_custom`) to reset `otadata` and return to InkBrain.

## Partition Table (Example 16 MB Layout — `firmware/partitions.csv`)
InkBrain runs from the `factory` partition and discovers any `ota_0..ota_3` partitions dynamically. The included `firmware/partitions.csv` is an **example** balanced 16 MB layout — edit the number and sizes of `ota_0..ota_3` slots to match the secondary firmwares you plan to flash (or omit them for a single-app setup):

| Partition | Offset | Size | Role |
| :--- | :---: | :---: | :--- |
| `brain` (`factory`) | `0x20000` | 3.0 MB | **InkBrain** (primary boot & launcher) |
| `app0` (`ota_0`) | `0x320000` | 4.125 MB | Secondary Firmware Slot 0 (optional) |
| `app1` (`ota_1`) | `0x740000` | 4.125 MB | Secondary Firmware Slot 1 (optional) |
| `app2` (`ota_2`) | `0xb60000` | 4.25 MB | Secondary Firmware Slot 2 (optional) |

## Build & Setup
1. Clone with submodules:
   ```bash
   git clone --recursive https://github.com/andrespalumbo311/inkbrain.git
   ```
2. Build with PlatformIO:
   ```bash
   cd inkbrain/firmware/inkbrain
   pio run
   ```
3. Copy the 3 static TTF fonts into `/config/` on your MicroSD (`font.ttf` Sans Regular, `font_bold.ttf` Sans Bold, `font_mono.ttf` Monospace — optional bold/mono fall back gracefully to `font.ttf` if omitted), and put `/config/inkbrain.json` on your MicroSD:
   ```json
   {
     "server_url": "https://your-server.example.com",
     "api_key": "your-secret-api-key",
     "networks": [
       { "ssid": "YourWiFi", "pass": "YourPassword" }
     ]
   }
   ```
4. Build your own backend (Whisper + LLM + Calendar/Tasks) using [`BACKEND_API_SPEC.md`](./BACKEND_API_SPEC.md).

## Screenshots (Real C++ Firmware Framebuffer)

| Home | Control Center | Recording | ASK Recording |
| :---: | :---: | :---: | :---: |
| ![Home](docs/screenshots/ui_home.png) | ![Control Center](docs/screenshots/ui_control_center.png) | ![Recording](docs/screenshots/ui_recording.png) | ![ASK Recording](docs/screenshots/ui_ask.png) |

| ASK Toast | ASK Reply | Notes Archive | Markdown Viewer |
| :---: | :---: | :---: | :---: |
| ![ASK Toast](docs/screenshots/ui_ask_toast.png) | ![ASK Reply](docs/screenshots/ui_ask_reply.png) | ![Notes Archive](docs/screenshots/ui_vault.png) | ![Markdown Viewer](docs/screenshots/ui_markdown.png) |

| OTA Updates | Wi-Fi Scan | Wi-Fi Keyboard | Note Edit |
| :---: | :---: | :---: | :---: |
| ![OTA Updates](docs/screenshots/ui_ota.png) | ![Wi-Fi Scan](docs/screenshots/ui_wifi_scan.png) | ![Wi-Fi Keyboard](docs/screenshots/ui_wifi_kb.png) | ![Note Edit](docs/screenshots/ui_note_edit.png) |
