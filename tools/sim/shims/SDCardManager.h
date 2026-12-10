#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "Arduino.h"

#ifndef O_RDONLY
#define O_RDONLY 0
#endif
#ifndef O_WRONLY
#define O_WRONLY 1
#endif
#ifndef O_CREAT
#define O_CREAT 2
#endif
#ifndef O_TRUNC
#define O_TRUNC 4
#endif
#ifndef O_APPEND
#define O_APPEND 8
#endif

class FsFile {
 public:
  FsFile() = default;
  explicit FsFile(FILE* f, uint64_t sz) : fp_(f), size_(sz) {}
  explicit operator bool() const { return fp_ != nullptr; }
  uint64_t fileSize() const { return size_; }
  int available() {
    if (!fp_) return 0;
    long pos = std::ftell(fp_);
    return (pos >= 0 && static_cast<uint64_t>(pos) < size_) ? 1 : 0;
  }
  int read() {
    if (!fp_) return -1;
    return std::fgetc(fp_);
  }
  int read(void* buf, size_t n) {
    if (!fp_) return -1;
    return static_cast<int>(std::fread(buf, 1, n, fp_));
  }
  size_t print(const char*) { return 0; }
  size_t print(const String&) { return 0; }
  size_t println(const char*) { return 0; }
  size_t println(const String&) { return 0; }
  bool isDir() const { return false; }
  bool openNext(FsFile*, int) { return false; }
  void getName(char* buf, size_t len) { if (buf && len) buf[0] = '\0'; }
  void sync() {}
  int getWriteError() const { return 0; }
  void close() {
    if (fp_) {
      std::fclose(fp_);
      fp_ = nullptr;
    }
  }

 private:
  FILE* fp_ = nullptr;
  uint64_t size_ = 0;
};

class SDCardManager {
 public:
  static SDCardManager& getInstance() {
    static SDCardManager inst;
    return inst;
  }

  void setFontPath(const std::string& p) { fontPath_ = p; }
  void setBoldFontPath(const std::string& p) { boldFontPath_ = p; }
  void setMonoFontPath(const std::string& p) { monoFontPath_ = p; }
  bool ready() const { return true; }

  const std::string* resolveFont(const char* path) const {
    if (!path) return nullptr;
    if (std::strcmp(path, "/config/font.ttf") == 0) return &fontPath_;
    if (std::strcmp(path, "/config/font_bold.ttf") == 0) return &boldFontPath_;
    if (std::strcmp(path, "/config/font_mono.ttf") == 0) return &monoFontPath_;
    return nullptr;
  }

  bool exists(const char* path) const {
    const std::string* p = resolveFont(path);
    if (!p || p->empty()) return false;
    FILE* f = std::fopen(p->c_str(), "rb");
    if (f) { std::fclose(f); return true; }
    return false;
  }

  FsFile open(const char* path, int) const {
    const std::string* p = resolveFont(path);
    if (p && !p->empty()) {
      FILE* f = std::fopen(p->c_str(), "rb");
      if (!f) return FsFile();
      std::fseek(f, 0, SEEK_END);
      long sz = std::ftell(f);
      std::fseek(f, 0, SEEK_SET);
      return FsFile(f, sz > 0 ? static_cast<uint64_t>(sz) : 0);
    }
    return FsFile();
  }

  bool remove(const char*) { return false; }
  bool rename(const char*, const char*) { return false; }

 private:
  std::string fontPath_ = "/usr/share/fonts/liberation-sans-fonts/LiberationSans-Regular.ttf";
  std::string boldFontPath_ = "/usr/share/fonts/liberation-sans-fonts/LiberationSans-Bold.ttf";
  std::string monoFontPath_ = "/usr/share/fonts/JetBrainsMono/JetBrainsMonoNerdFontMono-Regular.ttf";
};
