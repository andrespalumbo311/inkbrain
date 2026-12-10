# Historical Errors & Architectural Patterns

## Quick Index
- **1. ESP32-S3 BLE & NimBLE**: `Legacy 31-Byte Advertising Overflow`, `NimBLE Host Task Callback Race on SD/Display`, `Concurrent Wi-Fi and BLE Antenna Contention`, `Unencrypted BLE GATT Sync Exposing Credentials`, `Unreachable Post-Loop BleSyncResult Field Assignment`
- **2. Android BLE & Background Execution**: `Immutable PendingIntent Stripping BLE Scan Extras`, `Background Execution Kill on Long GATT Transfers`, `Ephemeral Debug Keystore Breaking In-Place APK Upgrades`, `Unfailed In-Flight GATT Deferreds on Unexpected BLE Disconnect`
- **3. Firmware Build & E-Ink UI Layout**: `Host Python Runtime Mismatch in PlatformIO Wrapper`, `Uninitialized SDK Submodule on Fresh Clone`, `Partial-Refresh Window Desynchronization on UI Redesign`, `Mid-Word Line Breaking in TTF Wrapped Renderer`, `Grayscale Plane Ghosting Under Partial Overlays`, `TTF Em-Box Centering Shifting Box & Status Labels Downward`, `Stale PMIC & Peripheral Radio State Across Multi-Boot / Reflashes`
- **4. UI Screenshot Rendering**: `Standalone Mockup Renderer Diverging from Firmware C++ UI`, `ImageMagick Em-Box vs Optical Cap-Height Misalignment`, `MVG Draw Quote Parsing & Annotate Percent Expansion`, `Screenshot Renderer Drift from Design System Tokens`

---

## 1. ESP32-S3 BLE & NimBLE

| Error Class / Technical Challenge | Root Cause (Abstract) | Preventive Action / Architectural Pattern |
| :--- | :--- | :--- |
| **Legacy 31-Byte Advertising Overflow** | Including both a 128-bit Service UUID (18 bytes) and a full device name in the primary BLE advertising packet exceeds the 31-byte legacy PDU limit, causing silent truncation or advertising failure. | Put Flags + 128-bit Service UUID in the primary advertising packet and move the device local name exclusively into the Scan Response packet. |
| **NimBLE Host Task Callback Race on SD/Display** | Performing `SDCardManager` SPI I/O, `EInkDisplay` updates, or `InputManager` polling directly inside NimBLE GATT callbacks executes on the NimBLE host task and causes SPI bus contention or watchdog panics. | Keep NimBLE callbacks strictly non-blocking: copy incoming payloads into mutex-protected queues and execute all SD, display, RTC, and GATT notify operations on the main Arduino loop task. |
| **Concurrent Wi-Fi and BLE Antenna Contention** | Initializing BLE while Wi-Fi STA remains active shares the single 2.4 GHz RF front-end, increasing current draw and packet drops. | Always call `WiFi.disconnect(true)` and `WiFi.mode(WIFI_OFF)` before `NimBLEDevice::init(...)`, and always call `NimBLEDevice::deinit(true)` via RAII on every exit path. |
| **Unencrypted BLE GATT Sync Exposing Credentials** | Serving GATT characteristics without link-layer encryption or bonding exposes `X-API-Key` and transferred payloads to passive BLE sniffers and allows arbitrary peers to initiate pairing. | Enable LE Secure Connections + MITM + Bonding (`BLE_HS_IO_DISPLAY_ONLY`), require `WRITE_ENC | WRITE_AUTHEN` on writable characteristics, reject new pairing when a bond exists unless explicitly unpaired (`BtnB`), and restrict Android Auto-Wake to `BOND_BONDED` devices. |
| **Unreachable Post-Loop BleSyncResult Field Assignment** | Assigning `outRes.bondedAfter` after a `while (true)` loop whose exit paths all use `return;` leaves the field stale whenever `run_ble_sync` exits early. | Finalize `BleSyncResult` (`outcome`, `bondedAfter`, transfer cleanup) inside a single `finishWith(...)` helper invoked on every return path before RAII `NimBLEDevice::deinit`. |

---

## 2. Android BLE & Background Execution

| Error Class / Technical Challenge | Root Cause (Abstract) | Preventive Action / Architectural Pattern |
| :--- | :--- | :--- |
| **Immutable PendingIntent Stripping BLE Scan Extras** | Registering `BluetoothLeScanner.startScan(..., PendingIntent)` with `FLAG_IMMUTABLE` prevents Android from attaching `EXTRA_LIST_SCAN_RESULT` to the wake intent. | Use `PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_MUTABLE` (restricted to an explicit component `Intent`) for background BLE scan wakeups on Android 12+. |
| **Background Execution Kill on Long GATT Transfers** | Running multi-megabyte BLE file transfers inside a plain `BroadcastReceiver` or background coroutine hits Android's short execution limit and drops the GATT link when the screen is off. | Immediately promote background BLE wakeups into a `ForegroundService` (`foregroundServiceType="connectedDevice"`) with an active progress notification. |
| **Ephemeral Debug Keystore Breaking In-Place APK Upgrades** | Building debug APKs inside ephemeral containers generates a fresh `debug.keystore` on every run, causing Android to reject updates with "App not installed" due to signature mismatch. | Sign all installable APKs with a single persistent release keystore backed up outside git and reused via GitHub Secrets (`ANDROID_KEYSTORE_*`), with monotonically increasing `VERSION_CODE`. |
| **Unfailed In-Flight GATT Deferreds on Unexpected BLE Disconnect** | Closing only `connectDeferred` and channels on `STATE_DISCONNECTED` leaves `servicesDeferred`, `descDeferred`, or `writeDeferred` suspended until their 5–15s timeouts expire. | Track all active GATT `CompletableDeferred` operations in a synchronized set alongside an explicit `GattState`, and fail all pending operations immediately on disconnect or `close()`. |

---

## 3. Firmware Build & E-Ink UI Layout

| Error Class / Technical Challenge | Root Cause (Abstract) | Preventive Action / Architectural Pattern |
| :--- | :--- | :--- |
| **Host Python Runtime Mismatch in PlatformIO Wrapper** | Invoking a global `pio` shim on hosts running newer Python versions (e.g., 3.15+) fails due to incompatible PlatformIO dependencies. | Invoke PlatformIO directly from its isolated virtualenv (`~/.platformio/penv/bin/pio run`) and document this fallback in `AGENTS.md`. |
| **Uninitialized SDK Submodule on Fresh Clone** | Cloning or copying a repository without `--recursive` leaves `firmware/freeink-sdk` empty, causing missing-header compilation errors. | Run `git submodule update --init --recursive` before building firmware on any fresh working copy. |
| **Partial-Refresh Window Desynchronization on UI Redesign** | Updating full-screen layout coordinates (such as slider `Y` offsets or header heights) without updating partial-refresh `displayWindowPortrait(...)` rects causes clipped or ghosted E-Ink updates. | Derive partial-refresh rectangles from shared layout constants or verify every partial-refresh caller whenever screen geometry changes. |
| **Mid-Word Line Breaking in TTF Wrapped Renderer** | Wrapping glyphs character-by-character in `TtfMarkdownRenderer::drawTextWrapped` breaks words awkwardly across line boundaries in Markdown notes and ASK replies. | Measure each space-delimited word's advance width before rasterizing and advance to a new line on word boundaries, only breaking mid-word if a single word exceeds the full line width. |
| **Grayscale Plane Ghosting Under Partial Overlays** | Filling only the 1-bit framebuffer (`g_canvas.fillRect`) when drawing an overlay (e.g., `ASK` toast or partial-refresh slider) leaves stale `grayPlane_` bits from the underlying screen, which `PaperMonoDriver` renders as gray artifacts over dark boxes. | Always call `ui_clear_gray_rect(x, y, w, h)` alongside `g_canvas.fillRect(x, y, w, h, ...)` before painting any partial overlay or window update. |
| **TTF Em-Box Centering Shifting Box & Status Labels Downward** | Positioning centered text via `y + (h - sizePx) / 2` centers the font's full ascent+descent em-box rather than its rendered glyph ink bounds, leaving ~3–4px of empty headroom above caps and shifting labels off-center inside buttons, tiles, and status bars. | Measure actual rendered glyph ink bounds (`TtfMarkdownRenderer::measureTextInkY`) inside `ui_text_y_for_center(...)` and build all buttons and 2-line tiles exclusively through standardized builders (`ui_draw_box`, `ui_draw_tile_2line`, `ui_draw_status_right`). |
| **Stale PMIC & Peripheral Radio State Across Multi-Boot / Reflashes** | On PaperMono (`C153`), the `M5PM1` PMIC retains `PWR_CFG`/GPIO states and I2C peripherals retain active modes across software reboots and multi-boot slot switches, leaving unused radios (SX1262 LoRa on `M5PM1 GPIO2`, ST25R3916 NFC on `0x50`) powered if previously enabled. | Explicitly assert each firmware's peripheral power policy at boot (`inkbrain::power_down_unused_radios()`): drive `M5PM1 GPIO2` (`LoRa_EN`) push-pull `LOW` and write `0x00` to `ST25R3916` `0x02` (`Op-Control`) if present on I2C. |

---

## 4. UI Screenshot Rendering

| Error Class / Technical Challenge | Root Cause (Abstract) | Preventive Action / Architectural Pattern |
| :--- | :--- | :--- |
| **Standalone Mockup Renderer Diverging from Firmware C++ UI** | Maintaining a separate Python/ImageMagick mockup script (`tools/render_ui.py`) independent of the C++ firmware allowed documentation screenshots to drift in labels, controls, and theme coverage from the real ESP32-S3 UI. | Extract pure firmware drawing functions into hardware-agnostic headers (`ui_screens.h`) and compile them directly on host (`tools/sim/sim_screenshots.cpp` + FreeType2 shims) so documentation screenshots are pixel-for-pixel dumps of the real framebuffer. |
| **ImageMagick Em-Box vs Optical Cap-Height Misalignment** | Centering text using raw pointsize or `-gravity Center` aligns the font's full ascent+descent em-box rather than its visual cap-height/x-height, shifting text and adjacent icons vertically off-center. | Compute `y_top = round(cy - (size * cap_or_x_ratio) / 2)` from measured FreeType metrics (`0.69` Sans / `0.73` Mono caps, `0.52`/`0.55` lowercase) and measure proportional widths via `magick -debug annotate` for exact horizontal centering. |
| **MVG Draw Quote Parsing & Annotate Percent Expansion** | Passing apostrophes or double quotes inside ImageMagick `-draw "text ..."` breaks MVG tokenization, while `-annotate` interprets `%` sequences as format specifiers. | Use `-gravity NorthWest -annotate +x+y_top` for text rendering (which handles arbitrary quotes natively) and escape `%` as `%%` before passing strings to `-annotate`. |
| **Screenshot Renderer Drift from Design System Tokens** | Leaving `tools/render_ui.py` on legacy monochrome-only fonts and 1-bit bitmaps after a UI redesign produces documentation screenshots that misrepresent the live design system. | Keep `tools/render_ui.py` synchronized with the 4-tone palette (`#F2F2EE`, `#DADAD3`, `#686862`, `#181818`), typography pairing, and SVG icon geometry, and visually inspect generated PNGs before pushing. |
