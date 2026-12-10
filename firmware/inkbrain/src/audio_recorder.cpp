#include "audio_recorder.h"

#include <M5Ioe1.h>
#include <PaperMonoBoard.h>
#include <esp_heap_caps.h>
#include <cstdio>

#include "inkbrain_core.h"
#include "sd_atomic.h"

namespace {

bool alloc_psram_ring(AppContext& ctx) {
  auto& r = ctx.rec;
  if (!r.freeQueue) r.freeQueue = xQueueCreate(RING_SLOTS, sizeof(int16_t*));
  if (!r.readyQueue) r.readyQueue = xQueueCreate(RING_SLOTS, sizeof(AudioChunk));
  if (!r.freeQueue || !r.readyQueue) return false;

  xQueueReset(r.freeQueue);
  xQueueReset(r.readyQueue);

  for (size_t i = 0; i < RING_SLOTS; ++i) {
    if (!r.ringBuf[i]) {
      r.ringBuf[i] = static_cast<int16_t*>(
          heap_caps_malloc(AUDIO_CHUNK_SAMPLES * sizeof(int16_t), MALLOC_CAP_SPIRAM));
      if (!r.ringBuf[i]) return false;
    }
    int16_t* ptr = r.ringBuf[i];
    xQueueSend(r.freeQueue, &ptr, 0);
  }
  return true;
}

void mic_capture_task(void* arg) {
  auto* ctx = static_cast<AppContext*>(arg);
  auto& r = ctx->rec;
  while (!r.stopRequested.load()) {
    int16_t* buf = nullptr;
    if (xQueueReceive(r.freeQueue, &buf, pdMS_TO_TICKS(20)) == pdTRUE) {
      size_t filled = 0;
      while (!r.stopRequested.load() && filled < AUDIO_CHUNK_SAMPLES) {
        int n = ctx->hw.mic.read(buf + filled, AUDIO_CHUNK_SAMPLES - filled, 50);
        if (n > 0) {
          filled += static_cast<size_t>(n);
        } else if (n < 0) {
          vTaskDelay(pdMS_TO_TICKS(5));
        }
      }
      if (filled > 0) {
        AudioChunk chunk{buf, filled};
        if (xQueueSend(r.readyQueue, &chunk, 0) != pdTRUE) {
          r.droppedAudioChunks.fetch_add(1);
          xQueueSend(r.freeQueue, &buf, 0);
        }
      } else {
        xQueueSend(r.freeQueue, &buf, 0);
      }
    }
  }

  r.taskRunning.store(false);
  if (r.recDoneSem) xSemaphoreGive(r.recDoneSem);
  vTaskDelete(nullptr);
}

String build_wav_filename(AppContext& ctx, bool isAsk) {
  const char* prefix = isAsk ? "ASK" : "REC";
  Rtc::DateTime dt{};
  char buf[48];
  if (ctx.hw.rtc.present() && ctx.hw.rtc.now(dt) && dt.year >= 2024) {
    snprintf(buf, sizeof(buf), "%s/%s_%04u%02u%02u_%02u%02u%02u.wav",
             inkbrain::paths::kNotesDir, prefix, dt.year, dt.month, dt.day,
             dt.hour, dt.minute, dt.second);
  } else {
    snprintf(buf, sizeof(buf), "%s/%s_%08lu.wav", inkbrain::paths::kNotesDir, prefix, millis());
  }
  return String(buf);
}

}  // namespace

void set_recording_led(AppContext& ctx, bool on) {
  if (!ctx.hw.led.present()) return;
  ctx.hw.led.setColor(0, on ? LedColor::red() : LedColor::black());
  ctx.hw.led.show();
}

void write_wav_header(FsFile& f, uint32_t dataBytes) {
  inkbrain::WavHeader hdr =
      inkbrain::make_wav_header(dataBytes, SAMPLE_RATE, BITS_PER_SAMPLE, NUM_CHANNELS);
  f.seekSet(0);
  f.write(reinterpret_cast<const uint8_t*>(&hdr), sizeof(hdr));
}

int count_pending_wavs() {
  auto& sd = SDCardManager::getInstance();
  int count = 0;
  FsFile dir = sd.open(inkbrain::paths::kNotesDir, O_RDONLY);
  if (!dir || !dir.isDir()) return 0;
  FsFile e;
  char nameBuf[128];
  while (e.openNext(&dir, O_RDONLY)) {
    e.getName(nameBuf, sizeof(nameBuf));
    String n = nameBuf;
    if (!e.isDir() && (n.endsWith(".wav") || n.endsWith(".WAV") ||
                       ((n.startsWith("EDIT_") || n.startsWith("VPASS_")) && n.endsWith(".json")))) {
      count++;
    }
    e.close();
  }
  dir.close();
  return count;
}

void ensure_sd_dirs(AppContext& ctx) {
  auto& sd = SDCardManager::getInstance();
  sd.setPowerHook([]() { freeink::papermono::setSdPower(true); });
  ctx.sdOk = sd.begin();
  if (!ctx.sdOk) return;
  if (!sd.exists(inkbrain::paths::kNotesDir)) sd.mkdir(inkbrain::paths::kNotesDir);
  if (!sd.exists(inkbrain::paths::kVaultRoot)) sd.mkdir(inkbrain::paths::kVaultRoot);
  recover_tmp_files("/config");
  recover_vault_tmp_files(inkbrain::paths::kVaultRoot);
}

bool start_recording(AppContext& ctx, bool isAsk) {
  auto& sd = SDCardManager::getInstance();
  auto& r = ctx.rec;
  if (r.lifecycle != RecLifecycleState::IDLE) return false;
  if (!ctx.sdOk || !alloc_psram_ring(ctx)) return false;
  if (!r.recDoneSem) r.recDoneSem = xSemaphoreCreateBinary();
  if (!r.recDoneSem) return false;
  xSemaphoreTake(r.recDoneSem, 0);

  r.currentWavPath = build_wav_filename(ctx, isAsk);
  r.wavFile = sd.open(r.currentWavPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!r.wavFile) return false;

  freeink::papermono::ensureBooted();
  freeink::m5ioe1::write(freeink::m5ioe1::PIN_MIC_POWER, true);
  delay(20);

  if (!ctx.hw.mic.begin(SAMPLE_RATE)) {
    freeink::m5ioe1::write(freeink::m5ioe1::PIN_MIC_POWER, false);
    r.wavFile.close();
    sd.remove(r.currentWavPath.c_str());
    return false;
  }

  write_wav_header(r.wavFile, 0);
  r.recordedBytes = 0;
  r.sdWriteError.store(false);
  r.droppedAudioChunks.store(0);
  r.recStartMs = millis();
  r.lastRecDrawMs = r.recStartMs;
  r.lastWavFlushMs = r.recStartMs;
  r.recDrawCycles = 0;
  r.highlights = "";
  r.highlightCount = 0;
  r.stopRequested.store(false);
  r.taskRunning.store(true);
  set_recording_led(ctx, true);

  if (xTaskCreatePinnedToCore(mic_capture_task, "mic_cap", 8192, &ctx, 2,
                              &r.recTaskHandle, 1) != pdPASS) {
    r.stopRequested.store(true);
    r.taskRunning.store(false);
    r.recTaskHandle = nullptr;
    set_recording_led(ctx, false);
    ctx.hw.mic.end();
    freeink::m5ioe1::write(freeink::m5ioe1::PIN_MIC_POWER, false);
    r.wavFile.close();
    sd.remove(r.currentWavPath.c_str());
    return false;
  }
  r.lifecycle = RecLifecycleState::ACTIVE;
  set_cpu_profile(CpuProfile::LOW_POWER_80);
  return true;
}

void flush_ring_to_sd(AppContext& ctx) {
  auto& r = ctx.rec;
  if (!r.readyQueue || !r.freeQueue) return;
  AudioChunk chunk{};
  while (xQueueReceive(r.readyQueue, &chunk, 0) == pdTRUE) {
    if (!r.sdWriteError.load() && chunk.samples > 0) {
      size_t bytes = chunk.samples * sizeof(int16_t);
      size_t written = r.wavFile.write(reinterpret_cast<const uint8_t*>(chunk.data), bytes);
      r.recordedBytes += written;
      if (written != bytes) {
        r.sdWriteError.store(true);
        r.stopRequested.store(true);
        if (r.lifecycle == RecLifecycleState::ACTIVE) {
          r.lifecycle = RecLifecycleState::WRITE_ERROR;
        }
      }
    }
    xQueueSend(r.freeQueue, &chunk.data, 0);
  }
}

void stop_recording(AppContext& ctx) {
  auto& r = ctx.rec;
  if (r.lifecycle == RecLifecycleState::IDLE) return;

  r.lifecycle = RecLifecycleState::STOPPING;
  set_cpu_profile(CpuProfile::NORMAL_240);
  r.stopRequested.store(true);

  // Wait until mic_capture_task finishes cleanly before touching mic hardware.
  const uint32_t waitStart = millis();
  while (r.taskRunning.load() && (millis() - waitStart < 3000)) {
    if (r.recDoneSem) {
      xSemaphoreTake(r.recDoneSem, pdMS_TO_TICKS(100));
    } else {
      delay(10);
    }
  }
  r.recTaskHandle = nullptr;

  if (!r.taskRunning.load()) {
    ctx.hw.mic.end();
    freeink::m5ioe1::write(freeink::m5ioe1::PIN_MIC_POWER, false);
  }
  flush_ring_to_sd(ctx);
  if (r.wavFile) {
    write_wav_header(r.wavFile, r.recordedBytes);
    r.wavFile.sync();
    r.wavFile.close();
  }
  set_recording_led(ctx, false);
  r.subState = RecSubState::NONE;
  r.lifecycle = RecLifecycleState::IDLE;
}

bool promote_recording_to_ask(AppContext& ctx) {
  auto& r = ctx.rec;
  if (r.currentWavPath.indexOf("/REC_") < 0) return true;
  String askPath = r.currentWavPath;
  askPath.replace("/REC_", "/ASK_");
  if (askPath == r.currentWavPath) return true;
  if (SDCardManager::getInstance().rename(r.currentWavPath.c_str(), askPath.c_str())) {
    r.currentWavPath = askPath;
    return true;
  }
  return false;
}
