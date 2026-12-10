#pragma once

#include <SDCardManager.h>
#include <cstdint>

#include "app_context.h"

void set_recording_led(AppContext& ctx, bool on);
void write_wav_header(FsFile& f, uint32_t dataBytes);
int count_pending_wavs();
void ensure_sd_dirs(AppContext& ctx);
bool start_recording(AppContext& ctx, bool isAsk = false);
void flush_ring_to_sd(AppContext& ctx);
void stop_recording(AppContext& ctx);
// Safely promotes a closed REC_*.wav to ASK_*.wav so Ask questions stay Ask across crashes/offline.
bool promote_recording_to_ask(AppContext& ctx);
