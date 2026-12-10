#pragma once

#include <Arduino.h>
#include <vector>

#include "md_viewer.h"

void mark_md_dirty(const String& fullPath);
std::vector<VaultEntry> list_vault_dir(const String& dirPath);
std::vector<String> load_md_lines(const String& path);
bool toggle_checkbox_line(const String& path, size_t lineIdx);
