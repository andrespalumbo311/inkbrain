# InkBrain Backend API Specification

Use this specification to build (or prompt an AI coding agent such as Claude, Gemini, Codex, or Cursor to generate) a self-hosted backend compatible with the **InkBrain** M5Stack PaperMono firmware.

## Authentication
All `/api/v1/*` endpoints require the HTTP header:
- `X-API-Key: <your-secret-key>` (configured on the device in `/config/inkbrain.json`)

---

## Endpoints

### 1. `GET /health`
Returns server health status (`200 OK`).
```json
{ "status": "ok", "pending_jobs": 0 }
```

### 2. `POST /api/v1/recordings`
Uploads a 16 kHz mono 16-bit PCM `.wav` voice note.
- **Headers:**
  - `Content-Type: audio/wav`
  - `X-Filename: REC_YYYYMMDD_HHMMSS.wav`
  - `X-Highlights: 01:12,04:35` (optional comma-separated timestamps marked with `BtnB`)
- **Behavior:** Transcribe audio, compile/update your Markdown knowledge base (e.g. Obsidian vault), and return `200 OK` (device deletes the local `.wav` upon `200 OK`):
```json
{ "status": "ok", "summary": "Short summary" }
```

### 3. `POST /api/v1/ask`
Synchronous voice Q&A or action request (from Push-to-Talk or `ASK` mode).
- **Headers:** `Content-Type: audio/wav`, `X-API-Key`
- **Response (`200 OK`):**
```json
{ "reply": "Concise answer or action confirmation." }
```
- **UI Note:** Replies `<= 80` characters with no newlines are shown as a 10s confirmation toast directly on the Home screen; longer or multi-line replies open the full-screen reader with `A-` / `A+` font controls.
- For offline-queued `ASK_*.wav` questions, the device sends them during `SYNC`; your backend should also save answers as Markdown files under `00_Risposte/YYYY-MM-DD_<topic>.md` so they appear in the device's `Replies ->` shortcut.

### 4. `GET /api/v1/vault/tree`
Lists all `.md` files in the vault.
```json
[
  { "path": "00_Agenda_Oggi.md", "mtime": 1796117543, "size": 1024, "hash": "..." },
  { "path": "Liste/Spesa.md", "mtime": 1796097659, "size": 256, "hash": "..." }
]
```

### 5. `GET /api/v1/vault/file?path=<relative_path>`
Returns raw UTF-8 Markdown content (`text/markdown; charset=utf-8`).

### 6. `PUT /api/v1/vault/file?path=<relative_path>`
Saves locally toggled checkboxes (`- [ ]` ↔ `- [x]`) pushed from the PaperMono.
- **Body:** Raw UTF-8 Markdown content.
- **Response (`200 OK`):** `{ "status": "updated" }`

### 7. `POST /api/v1/vault/edit`
Queues a natural-language edit/correction instruction typed on the device's `EDIT` keyboard in `MD_VIEW`.
```json
{ "path": "01_VoiceNotes/2026/2026-11-25_call.md", "instruction": "Update quote to 450 EUR" }
```

### 8. `POST /api/v1/voiceprints/assign`
Assigns a speaker candidate ID (e.g. `Cand_04`) from `00_Agenda_Oggi.md` to a person name typed on the device.
```json
{ "cand_id": "Cand_04", "person_name": "Matteo Bianchi" }
```

### 9. `GET /api/v1/ota/check` & `GET /api/v1/ota/download/{slot}`
Optional OTA update endpoints for secondary app slots (`ota_0`, `ota_1`, etc.).
- `GET /api/v1/ota/check` returns latest available versions and byte sizes for your configured secondary firmware slots.
- `GET /api/v1/ota/download/{slot}` streams the raw ESP32-S3 `.bin` image (starting with `0xE9` magic byte, **not** `.factory.bin`).

### 10. `GET /api/v1/reminders`
Returns upcoming calendar reminders (JSON array from `cal-tool list --days 7 --json`):
```json
[
  { "id": "...", "title": "18:00 Meeting", "event_ts": 1796230800, "lead_min": 60 }
]
```

### 11. `POST /api/v1/ingest/file`
Ingests a shared external file (audio clip, PDF, image, or plain text) from the Android companion's **Share → InkBrain** action or Web UI.
- **Headers:**
  - `X-API-Key: <your-secret-key>`
  - `X-Filename: <original-filename>` (e.g. `PTT-20261210.opus`, `invoice.pdf`, `receipt.jpg`)
  - `Content-Type: <mime-type>` (e.g. `audio/ogg`, `application/pdf`, `image/jpeg`, `text/plain`)
  - `X-Note: <optional user context>` (optional short note)
- **Behavior:**
  - **Audio** (`audio/*` or `.wav`/`.ogg`/`.opus`/`.m4a`/`.mp3`/`.aac`/`.flac`): transcode to 16 kHz mono WAV and run the standard voice-note ingestion pipeline.
  - **Documents & Images** (`application/pdf`, `image/*`, `text/*`): store under `06_Attachments/`, extract key facts/dates/action items into the vault, and link the attachment.
- **Response (`200 OK`):**
```json
{ "status": "queued", "kind": "audio|document", "id": "20261210_223000", "filename": "..." }
```

### 12. Agent Drops (`GET /api/v1/drops`, `GET /api/v1/drops/{id}/download`, `DELETE /api/v1/drops/{id}`)
Generic outbox for files prepared by your AI agent (e.g., reports, attachments, or documents retrieved from a DMS) for quick download in the Android companion's **Files** tab.
- `GET /api/v1/drops` returns JSON array:
```json
[
  {
    "id": "drop_20261210_231000",
    "title": "Invoice November 2026",
    "filename": "invoice_2026_11.pdf",
    "mime_type": "application/pdf",
    "size_bytes": 142310,
    "created_at": "2026-12-10 23:10",
    "note": "Requested via ASK"
  }
]
```
- `GET /api/v1/drops/{id}/download` streams the binary file with `Content-Type` and `Content-Disposition`.
- `DELETE /api/v1/drops/{id}` removes the drop from the inbox.

> **Note on OTA slots:** `GET /api/v1/ota/check` and `/api/v1/ota/download/{slot}` serve secondary app partitions (`crosspoint`, `monomesh`). The primary `inkbrain` firmware resides on the `factory` partition and is flashed via USB.

---

## Web UI Endpoints (`/ui/api/*`, Authelia `Remote-User`)
Protected by reverse-proxy `Remote-User` header (instead of `X-API-Key`):
- `GET /ui/api/status` — Health & recent ingest jobs
- `GET /ui/api/vault/tree` & `GET /ui/api/vault/file?path=<path>` — Browse/read vault notes
- `GET /ui/api/search?q=<query>` — Full-text vault search
- `GET /ui/api/audio/<filename>` — Stream recorded `.wav` audio
- `POST /ui/api/lint` — Run on-demand vault lint pass
- `POST /ui/api/ingest/file` — Upload shared audio, PDF, image, or text file into the vault
- `POST /ui/api/chat` & `POST /ui/api/chat/reset` — Interactive `agy` chat session
