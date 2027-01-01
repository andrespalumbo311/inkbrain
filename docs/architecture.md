# Architecture — InkBrain Monorepo (`firmware/` + `android/`)

## 1. Repository Structure
```text
inkbrain/
├── AGENTS.md                        # Operational playbook & build commands
├── BACKEND_API_SPEC.md              # HTTP REST contract for self-hosted backend
├── docs/
│   ├── architecture.md              # System & BLE GATT v1 protocol architecture
│   ├── design-language.md           # PaperMono CAD geometry, 4-tone tokens, Edge & Deck spec
│   ├── historical-errors.md         # Abstracted error patterns & rules
│   ├── index.html                   # Interactive GitHub Pages showcase (Edge/Deck + E-Ink polarity)
│   └── screenshots/                 # 480x800 E-Ink UI screenshots (generated via tools/render_ui.py)
├── tools/
│   ├── gen_icons.py                 # Rasterizes Lucide SVGs into 2-bit 3-tone AA Flash arrays (ui_icons_aa.h)
│   ├── render_ui.py                 # Compiles & runs real C++ framebuffer screenshot generator
│   └── sim/                         # Host C++ framebuffer simulator + minimal FreeType2 shims
├── firmware/
│   ├── partitions.csv               # 16 MB multi-boot layout (brain = 3.0 MB @ 0x020000)
│   ├── common/                      # PortraitCanvas (epd_canvas.h) & logging
│   ├── freeink-sdk/                 # Submodule: Free-Ink/freeink-sdk
│   ├── bootloader_custom/           # Custom 2nd-stage bootloader
│   └── inkbrain/                    # PaperMono ESP32-S3 firmware (PlatformIO + NimBLE)
├── android/                         # Native Kotlin + Jetpack Compose Material 3 companion app
└── .github/workflows/
    ├── pages.yml                    # GitHub Pages deployment (workflow_dispatch)
    ├── release.yml                  # Firmware release workflow (workflow_dispatch)
    └── android-release.yml.disabled # Android APK release workflow (disabled while private)
```

---

## 2. Sync Precedence & Data Flow (Wi-Fi First → BLE Fallback)

Both `SYNC` and `ASK` follow a strict on-demand radio policy:

```mermaid
flowchart TD
    Start["User triggers SYNC or ASK"] --> WifiTry["1. Wi-Fi First\nScan saved SSIDs + GET /health (2.5s)"]
    WifiTry -->|"HTTP 200 OK"| WifiSync["Sync directly over Wi-Fi\n(WIFI_OFF on finish)"]
    WifiTry -->|"No known SSID / Health fail"| WifiOff["WiFi.disconnect(true); WiFi.mode(WIFI_OFF)"]
    WifiOff --> BleAdv["2. BLE Fallback On-Demand\nAdvertise InkBrain Service UUID (60s)"]
    BleAdv -->|"Android Auto-Wake / Manual"| BleBridge["GATT v1 Chunked Bridge\nPhone proxies HTTPS via Tailscale"]
    BleBridge --> BleDeinit["NimBLEDevice::deinit(true)\nUpdate E-Ink / RTC / Vault"]
    BleAdv -->|"Timeout / BtnA Cancel"| Queue["Queue offline on MicroSD\nNimBLEDevice::deinit(true)"]
```

---

## 3. BLE GATT v1 Protocol Specification

- **Device Name:** `InkBrain-PaperMono`
- **GATT Service UUID:** `7b5d0001-9f3a-4b1c-8e2d-1a2b3c4d5e6f`
  - `CTRL_RX` (`7b5d0002-...`, Write / Write With Response): JSON control commands (`<= 400` bytes).
  - `CTRL_TX` (`7b5d0003-...`, Notify): JSON control responses (`<= 400` bytes).
  - `DATA_TX` (`7b5d0004-...`, Notify): Chunked binary stream (PaperMono → Phone).
  - `DATA_RX` (`7b5d0005-...`, Write Without Response): Chunked binary stream (Phone → PaperMono).
- **Advertising Split (31-byte legacy ADV limit):**
  - Primary ADV payload: Flags + 128-bit Service UUID (21 bytes).
  - Scan Response payload: Complete Local Name `InkBrain-PaperMono` (20 bytes).
- **Binary Chunk Framing (`DATA_TX` & `DATA_RX`):**
  - 4-byte little-endian header: `uint16_t seq`, `uint16_t payload_len`, followed by `payload_len` bytes (`<= min(mtu - 7, 480)`).
  - Windowed flow control: `WINDOW = 16` packets per ACK (`ack` on `CTRL_RX` for `DATA_TX`; `put_ack` on `CTRL_TX` for `DATA_RX`).
  - End-to-end IEEE CRC32 verification on every file transfer.
- **Security & Pairing (BLE Secure Connections + Bonding):**
  - `NimBLEDevice::setSecurityAuth(true, true, true)` (bonding + MITM + LE Secure Connections) with `BLE_HS_IO_DISPLAY_ONLY`.
  - First-time pairing displays a random 6-digit PIN on PaperMono E-Ink; `CTRL_RX` and `DATA_RX` require `WRITE_ENC | WRITE_AUTHEN`.
  - Single-phone bond enforcement: when `getNumBonds() > 0`, unknown devices attempting to pair are disconnected (`BtnB` clears bonds while waiting).
  - Android `BleWakeReceiver` triggers Auto-Wake strictly for `BOND_BONDED` devices.
- **Control Commands:** `hello`, `get`, `ack`, `del`, `clear_dirty`, `put_begin`, `put_end`, `status`, `done`.

---

## 4. E-Ink Atomic UI Kit Architecture

- **Single Canonical Theme (`ui_kit.h`):** Full-bleed dark top deck (`0..480 × 0..242`) with crisp 2px solid white separators, inverted white action card, and dark sub-screen top bars (`52px`). All screens compose reusable C++ archetypes (`ui::StatusBar`, `ui::TopDeck`, `ui::Button`, `ui::Tile`, `ui::SectionHeader`, `ui::VStack`/`ui::hsplit`) with **exact 2D ink-bbox centering** (`TtfMarkdownRenderer::measureTextInkBox`) and **Single Source of Truth** `ui::Rect` hit-testing (`CcLayout`).
- **Hardware 3-Tone Rendering & Typography:** Every screen renders through `PaperMonoDriver`'s single-activation 3-tone grayscale path (`Paper White`, `Mid Gray ~40%`, `Ink Black`), loading 3 true TTF faces in PSRAM (`/config/font.ttf` Regular, optional `/config/font_bold.ttf` Bold, optional `/config/font_mono.ttf` Mono), SDF anti-aliased rounded rectangles (`ui_icons.h`), solid 1px gray hairlines, and 23 pre-rasterized 3-tone AA Lucide SVG icons in Flash (`ui_icons_aa.h`, ~2.9 KB).
- **Real Framebuffer Screenshot Pipeline (`tools/sim/`):** `tools/render_ui.py` compiles `sim_screenshots.cpp` directly against the exact firmware headers (`epd_canvas.h`, `ttf_renderer.h`, `ui_icons.h`, `ui_icons_aa.h`, `ui_kit.h`, `ui_screens.h`, `text_keyboard.h`, `md_viewer.h`) using minimal host shims (`tools/sim/shims/`) and `libfreetype`, matching `PaperMonoDriver.cpp`'s exact 3-tone truth table and asserting ±2px optical button centering across all 12 screens.
- **Shared Lower Canvas (`y >= 256`):** Open Agenda parsed from `/vault/00_Agenda_Oggi.md` (plus dismissible notification banner with dot pagination) and a single full-width `NOTES` archive footer (hidden during active recording).
- **Nav A · Control Center (`AppState::CONTROL_CENTER`):** Opened by tapping the top status bar; shared `CcLayout` (`ui_screens.h` + `main.cpp`) provides `Wi-Fi` / `BLE Unpair` / `Rotate` / `Text Size` toggles, `Frontlight` pill slider, 3-column Quick Actions (`WI-FI` / `USB SD` / `OTA`), and dynamic `ota_0..ota_3` multi-boot slots.
- **Explicit State Machines:**
  - Firmware BLE GATT server (`core/ble_protocol.h`, `ble_link.h/.cpp`, `ble_sync.h/.cpp`): `BleSessionState` (`ADVERTISING`, `PAIRING_PIN`, `CONNECTED_WAIT_HELLO`, `AUTHENTICATED`), `TransferState` (`IDLE`, `TX_STREAMING`, `TX_WAIT_ACK`, `RX_RECEIVING`), `BleLinkEvent` queue, and `BleSyncOutcome`.
  - Firmware UI (`main.cpp`): centralized `set_app_state()`, non-blocking `AppState::ASK_REPLY`, `AppState::SYNCING`, `NotifGesture`, `BannerState`, and `KeyboardSession`.
  - Android companion (`android/`): `sealed interface SyncState` with atomic `SyncStateHolder.tryStart(...)` and `InkBrainBleClient` `GattState` + `pendingOps` cancellation on disconnect.
- **Full Visual Spec:** [`docs/design-language.md`](design-language.md).

---

## Security, Storage & Native Tests (`firmware/inkbrain/`)
- **Fail-Closed TLS:** `ISRG Root X1` pinned in `PROGMEM` (`wifi_manager.h`, `main.cpp`) with optional `/config/ca.pem` override on MicroSD.
- **Atomic MicroSD Persistence (`sd_atomic.h`):** Two-phase `.tmp -> .bak -> target` replacement + boot-time recovery for both `/vault` and `/config/inkbrain.json`.
- **RAII & Native Tests:** Rule-of-Five RAII on `TtfMarkdownRenderer` (`ttf_renderer.h`) and pure C++20 core (`inkbrain_core.h`) verified via `[env:native]` (`test/test_core/`).
- **Modular Firmware Decomposition (`firmware/inkbrain/src/`):**
  - `core/` (`fsm_core.h`, `hid_core.h`, `inkbrain_paths.h`, `markdown_core.h`, `reminders_core.h`, `sync_core.h`, aggregated via `inkbrain_core.h`): Arduino-free pure C++20 domain logic and explicit FSMs (`PowerButtonFsm`, `OrientationFsm`, `MdPaginator`, `AtomicRecoveryAction`, `KbMode`/`ShiftState`, `SliderGestureFsm`, `BleSessionState`) verified by `[env:native]` unit tests (`test/test_core/`).
  - `app_context.h/.cpp`: Structured `AppContext` (`HardwareServices`, `UiPrefs`, `RecordingState`, `ReminderState`, `VaultViewState`, `AskToastState`, `SyncPhase`, explicit FSMs), centralized `setState()`, `CpuProfile` arbiter, `init_ttf_renderer()`, `sync_imu_power()`, OTA slot discovery, and minimal hardware/sim ABI globals.
  - `settings_store.h/.cpp`: Single owner of all NVS `Preferences` persistence (`inkbrain_ui`, `inkbrain_ota`).
  - `vault_storage.h/.cpp`: MicroSD vault directory listing, Markdown loading, checkbox toggling, and dirty-list persistence (decoupled from pure UI rendering in `md_viewer.h`).
  - `ui_kit.h`, `ui_screens.h`, `md_viewer.h`, `text_keyboard.h`: Pure UI rendering + unified Single Source of Truth `*Layout` structs (`CcLayout`, `HomeLayout`, `AskReplyLayout`, `VaultLayout`, `MdViewLayout`, `WifiScanLayout`, `OtaLayout`, `UsbMscLayout`, `BlePadLayout`), compiled directly by `tools/sim/sim_screenshots.cpp`.
  - `screens.h/.cpp`: Per-screen tick, button, touch, and gesture handlers + non-blocking `AppState::STATUS_BANNER` transitions.
  - `audio_recorder.h/.cpp`: PDM capture FreeRTOS task, PSRAM ring buffer, and crash-safe WAV persistence.
  - `reminders_notif.h/.cpp`: Power-off, RTC deep-sleep reminder scheduling, notification dismissal, and Home agenda preview.
  - `wifi_manager.h/.cpp`, `ota_updater.h/.cpp`, `ble_link.h/.cpp`, `ble_hid.h/.cpp`, `ble_sync.h/.cpp`, `sync_engine.h/.cpp`: Separately compiled networking, OTA, BLE GATT v1 Sync, composite BLE HID Pad (`InkBrain-Pad` over dedicated static random BLE address with NVS Sync/HID bond isolation: IT keyboard + relative mouse/scroll + Consumer Vol +/-), and Wi-Fi/BLE fallback sync modules.
  - `main.cpp`: Thin ~115-line entry point (`setup()`, global power single/double-click FSM, IMU auto-rotate poll, `screen_tick()`, and inactivity sleep).
