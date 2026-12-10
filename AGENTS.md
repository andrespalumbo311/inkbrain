# AGENTS.md — InkBrain Monorepo Playbook

## 1. Scope & Single Source of Truth
- **Scope:** Unified repository for the **InkBrain** M5Stack PaperMono firmware (`firmware/`), native Android BLE companion bridge (`android/`), and CI release workflows (`.github/workflows/`).
- **Single Triad Boundary:** Maintain only this root documentation triad (`AGENTS.md`, `docs/architecture.md`, `docs/historical-errors.md`). Do not create nested triads inside `firmware/` or `android/`.
- **Architecture:** All module boundaries, BLE GATT v1 protocol specs, sync precedence, and data flows live in [`docs/architecture.md`](docs/architecture.md).

---

## 2. Build & Verification Commands

### Firmware (`firmware/inkbrain/`)
```bash
git submodule update --init --recursive   # required on fresh clones (firmware/freeink-sdk)
cd firmware/inkbrain
pio run                                   # or ~/.platformio/penv/bin/pio run if host Python >3.13
pio test -e native                        # host C++20 unit tests (src/core/)
```
- Target partition size (`brain` factory): `0x300000` (3,145,728 bytes). Always verify `.pio/build/m5stack-papers3-mono/firmware.bin` stays below 3.0 MB.

### UI Screenshots (`tools/render_ui.py` + `tools/sim/`)
```bash
python3 tools/render_ui.py
```
- Compiles and executes the **real C++ firmware UI headers** (`epd_canvas.h`, `ttf_renderer.h`, `ui_icons.h`, `ui_icons_aa.h`, `ui_kit.h`, `ui_screens.h`, `text_keyboard.h`, `md_viewer.h`) via `tools/sim/sim_screenshots.cpp` + FreeType2 host shims to dump all 12 canonical pixel-for-pixel `480×800` framebuffer PNGs into `docs/screenshots/` and run automated ±2px optical-centering assertions. Visually inspect regenerated PNGs before committing.

### Device Flashing & MicroSD Font Provisioning Checklist
- **Before flashing / provisioning a PaperMono MicroSD**, always copy the 3 static TTF font files into `/config/` on the MicroSD (staged locally at `/tmp/inkbrain_sd_ready/config/`):
  - `/config/font.ttf` — Sans Regular (e.g., `LiberationSans-Regular.ttf`)
  - `/config/font_bold.ttf` — Sans Bold (e.g., `LiberationSans-Bold.ttf`)
  - `/config/font_mono.ttf` — Monospace (e.g., `AdwaitaMono-Regular.ttf` or `JetBrainsMono-Regular.ttf`, static TTF)
- Also ensure `/config/inkbrain.json` is present on the MicroSD (never committed to git).

### Android Companion App (`android/`)
```bash
cd android
./gradlew testDebugUnitTest assembleDebug
```
- Release build (requires keystore env vars `KEYSTORE_PATH`, `KEYSTORE_PASSWORD`, `KEY_ALIAS`, `KEY_PASSWORD`):
```bash
cd android
./gradlew testDebugUnitTest assembleRelease
```

---

## 3. Operational Guardrails
1. **Radio Exclusivity:** Never enable Wi-Fi and BLE simultaneously on ESP32-S3; always tear down Wi-Fi (`WiFi.mode(WIFI_OFF)`) before `NimBLEDevice::init(...)` and always call `NimBLEDevice::deinit(true)` on every exit path.
2. **NimBLE Thread Safety:** NimBLE callbacks run on the NimBLE host task. Never access `SDCardManager`, `EInkDisplay`, `Rtc`, or `InputManager` inside NimBLE callbacks; enqueue events/buffers and process them on the Arduino loop task.
3. **GitHub Actions:** `.github/workflows/release.yml` (firmware), `.github/workflows/android-release.yml` (Android APK), and `.github/workflows/pages.yml` (docs showcase) are ready for `workflow_dispatch` and tag releases.
4. **No Secrets in Git:** Never commit `/config/inkbrain.json`, API keys, `.env`, or Android keystores (`*.jks`, `*.keystore`).
5. **Always Commit & Push to GitHub:** Whenever firmware (or companion/tooling) changes are made and verified, always commit and `git push` to `origin/main` before finishing.

- **Fail-Closed TLS & Atomic SD Writes:** Never use `tlsClient.setInsecure()`; pin Root CA (`ISRG Root X1` in `PROGMEM` + optional `/config/ca.pem`). Persist all MicroSD writes (Vault and `/config/inkbrain.json`) through `sd_atomic.h` (`atomic_replace_from_tmp`) with boot recovery.
