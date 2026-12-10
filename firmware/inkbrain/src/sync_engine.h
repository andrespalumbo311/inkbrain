#pragma once

#include <Arduino.h>
#include <cstdint>

#include "app_context.h"

struct SyncBannerResult {
  String message;
  uint32_t durationMs = 1800;
  bool hasMessage() const { return !message.isEmpty(); }
};

void show_sync_status(const char* msg);
SyncBannerResult run_full_sync(AppContext& ctx);
AskOutcome ask_uploaded_question(AppContext& ctx, const String& wavPath,
                                 String& outReply, SyncBannerResult* outBanner = nullptr);
