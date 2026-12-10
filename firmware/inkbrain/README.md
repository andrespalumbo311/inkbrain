# InkBrain Firmware (M5Stack PaperMono C153)

Custom E-Ink firmware for **M5Stack PaperMono (C153)** (`factory` partition @ `0x20000`, 2.5 MB) with dynamic multi-boot support (`ota_0..ota_3`).

## Build
```bash
pio run
```

The compiled binary is generated at `.pio/build/m5stack-papers3-mono/firmware.bin`.

## MicroSD Configuration
Create `/config/inkbrain.json` on your MicroSD card:
```json
{
  "server_url": "https://your-server.example.com",
  "api_key": "your-secret-api-key",
  "networks": [
    { "ssid": "YourWiFi", "pass": "YourPassword" }
  ]
}
```
