#pragma once

#include <Arduino.h>
#include <SDCardManager.h>
#include <algorithm>
#include <vector>

#include "core/fsm_core.h"

inline bool read_sd_line(FsFile& f, String& out) {
  out = "";
  if (!f || !f.available()) return false;
  char chunk[128];
  size_t len = 0;
  while (f.available()) {
    int c = f.read();
    if (c < 0) break;
    if (c == '\n') break;
    if (c == '\r') continue;
    chunk[len++] = static_cast<char>(c);
    if (len == sizeof(chunk) - 1) {
      chunk[len] = '\0';
      out += chunk;
      len = 0;
    }
  }
  if (len > 0) {
    chunk[len] = '\0';
    out += chunk;
  }
  return true;
}

inline bool atomic_replace_from_tmp(const String& path, const String& tmpPath) {
  auto& sd = SDCardManager::getInstance();
  String bakPath = path + ".bak";
  if (sd.exists(bakPath.c_str())) sd.remove(bakPath.c_str());

  bool hadOrig = sd.exists(path.c_str());
  if (hadOrig && !sd.rename(path.c_str(), bakPath.c_str())) {
    sd.remove(tmpPath.c_str());
    return false;
  }
  if (!sd.rename(tmpPath.c_str(), path.c_str())) {
    if (hadOrig && sd.exists(bakPath.c_str())) sd.rename(bakPath.c_str(), path.c_str());
    return false;
  }
  if (hadOrig && sd.exists(bakPath.c_str())) sd.remove(bakPath.c_str());
  return true;
}

inline void recover_tmp_files(const String& dirPath) {
  auto& sd = SDCardManager::getInstance();
  if (!sd.exists(dirPath.c_str())) return;
  FsFile dir = sd.open(dirPath.c_str(), O_RDONLY);
  if (!dir || !dir.isDir()) return;

  std::vector<String> subdirs;
  std::vector<String> basePaths;

  auto addUniqueBase = [&](const String& orig) {
    for (const auto& existing : basePaths) {
      if (existing == orig) return;
    }
    basePaths.push_back(orig);
  };

  FsFile entry;
  char nameBuf[192];
  while (entry.openNext(&dir, O_RDONLY)) {
    entry.getName(nameBuf, sizeof(nameBuf));
    String p = nameBuf;
    String full = p.startsWith("/") ? p : (dirPath == "/" ? "/" + p : dirPath + "/" + p);
    if (entry.isDir()) {
      subdirs.push_back(full);
    } else if (full.endsWith(".bak") || full.endsWith(".tmp")) {
      addUniqueBase(full.substring(0, full.length() - 4));
    }
    entry.close();
  }
  dir.close();

  for (const auto& orig : basePaths) {
    String tmp = orig + ".tmp";
    String bak = orig + ".bak";
    const bool hasOrig = sd.exists(orig.c_str());
    const bool hasTmp = sd.exists(tmp.c_str());
    const bool hasBak = sd.exists(bak.c_str());
    switch (inkbrain::decide_atomic_recovery(hasOrig, hasTmp, hasBak)) {
      case inkbrain::AtomicRecoveryAction::NONE:
        break;
      case inkbrain::AtomicRecoveryAction::REMOVE_BAK:
        sd.remove(bak.c_str());
        break;
      case inkbrain::AtomicRecoveryAction::REMOVE_TMP:
        sd.remove(tmp.c_str());
        break;
      case inkbrain::AtomicRecoveryAction::REMOVE_BAK_AND_TMP:
        sd.remove(bak.c_str());
        sd.remove(tmp.c_str());
        break;
      case inkbrain::AtomicRecoveryAction::PROMOTE_TMP_AND_REMOVE_BAK:
        if (sd.rename(tmp.c_str(), orig.c_str())) {
          sd.remove(bak.c_str());
        } else {
          sd.rename(bak.c_str(), orig.c_str());
        }
        break;
      case inkbrain::AtomicRecoveryAction::RESTORE_BAK:
        sd.rename(bak.c_str(), orig.c_str());
        break;
    }
  }

  for (const auto& sub : subdirs) {
    recover_tmp_files(sub);
  }
}

inline void recover_vault_tmp_files(const String& dirPath) {
  recover_tmp_files(dirPath);
}
