#include "vault_storage.h"

#include <SDCardManager.h>
#include <algorithm>
#include <cstring>
#include <string>

#include "inkbrain_core.h"
#include "sd_atomic.h"

void mark_md_dirty(const String& fullPath) {
  auto& sd = SDCardManager::getInstance();
  std::string relStd = inkbrain::strip_vault_prefix(
      std::string_view(fullPath.c_str(), fullPath.length()), inkbrain::paths::kVaultRoot);
  String rel(relStd.c_str());

  if (sd.exists(inkbrain::paths::kDirtyListPath)) {
    FsFile rf = sd.open(inkbrain::paths::kDirtyListPath, O_RDONLY);
    String line;
    while (read_sd_line(rf, line)) {
      line.trim();
      if (line == rel) {
        rf.close();
        return;
      }
    }
    if (rf) rf.close();
  }

  FsFile f = sd.open(inkbrain::paths::kDirtyListPath, O_WRONLY | O_CREAT | O_APPEND);
  if (f) {
    f.println(rel);
    f.close();
  }
}

std::vector<VaultEntry> list_vault_dir(const String& dirPath) {
  auto& sd = SDCardManager::getInstance();
  std::vector<VaultEntry> out;
  if (!sd.exists(dirPath.c_str())) return out;
  FsFile dir = sd.open(dirPath.c_str(), O_RDONLY);
  if (!dir || !dir.isDir()) return out;

  out.reserve(32);
  FsFile entry;
  char nameBuf[192];
  while (entry.openNext(&dir, O_RDONLY)) {
    entry.getName(nameBuf, sizeof(nameBuf));
    const char* slash = strrchr(nameBuf, '/');
    const char* basePtr = slash ? (slash + 1) : nameBuf;
    const size_t baseLen = strlen(basePtr);
    const bool isDir = entry.isDir();
    const bool isMd = (baseLen >= 3 && strcmp(basePtr + baseLen - 3, ".md") == 0);
    if (baseLen > 0 && basePtr[0] != '.' && (isDir || isMd)) {
      String full;
      if (nameBuf[0] == '/') {
        full = nameBuf;
      } else {
        full.reserve(dirPath.length() + 1 + baseLen);
        full = dirPath;
        if (dirPath != "/") full += '/';
        full += nameBuf;
      }
      out.push_back({String(basePtr), std::move(full), isDir});
    }
    entry.close();
  }
  dir.close();

  bool newestFirst = inkbrain::is_newest_first_vault_dir(
      std::string_view(dirPath.c_str(), dirPath.length()));
  std::sort(out.begin(), out.end(), [newestFirst](const VaultEntry& a, const VaultEntry& b) {
    if (a.isDir != b.isDir) return a.isDir > b.isDir;
    String la = a.name;
    String lb = b.name;
    la.toLowerCase();
    lb.toLowerCase();
    if (newestFirst && !a.isDir) return la > lb;
    return la < lb;
  });
  return out;
}

std::vector<String> load_md_lines(const String& path) {
  auto& sd = SDCardManager::getInstance();
  std::vector<String> lines;
  lines.reserve(64);
  FsFile f = sd.open(path.c_str(), O_RDONLY);
  if (!f) return lines;
  String line;
  while (read_sd_line(f, line)) {
    lines.push_back(line);
  }
  f.close();
  return lines;
}

bool toggle_checkbox_line(const String& path, size_t lineIdx) {
  auto& sd = SDCardManager::getInstance();
  auto lines = load_md_lines(path);
  if (lineIdx >= lines.size()) return false;

  std::string lineStd(lines[lineIdx].c_str(), lines[lineIdx].length());
  if (!inkbrain::toggle_markdown_checkbox(lineStd)) return false;
  lines[lineIdx] = String(lineStd.c_str());

  String tmpPath = path + ".tmp";
  FsFile f = sd.open(tmpPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!f) return false;
  for (size_t i = 0; i < lines.size(); ++i) {
    f.println(lines[i]);
  }
  f.sync();
  bool writeErr = f.getWriteError() != 0;
  f.close();
  if (writeErr) {
    sd.remove(tmpPath.c_str());
    return false;
  }
  if (!atomic_replace_from_tmp(path, tmpPath)) return false;
  mark_md_dirty(path);
  return true;
}
