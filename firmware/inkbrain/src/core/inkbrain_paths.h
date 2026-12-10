#pragma once

namespace inkbrain::paths {

inline constexpr const char* kNotesDir = "/inkbrain";
inline constexpr const char* kVaultRoot = "/vault";
inline constexpr const char* kConfigPath = "/config/inkbrain.json";
inline constexpr const char* kCustomCaPath = "/config/ca.pem";
inline constexpr const char* kDirtyListPath = "/vault/.dirty.txt";
inline constexpr const char* kRemindersPath = "/vault/.inkbrain_reminders.json";
inline constexpr const char* kDismissedPath = "/vault/.inkbrain_dismissed.txt";
inline constexpr const char* kAgendaTodayPath = "/vault/00_Agenda_Oggi.md";
inline constexpr const char* kRepliesDir = "/vault/00_Risposte";

}  // namespace inkbrain::paths
