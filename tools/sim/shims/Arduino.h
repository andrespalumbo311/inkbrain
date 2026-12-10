#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

class String {
 public:
  String() = default;
  String(const char* s) : s_(s ? s : "") {}
  String(const std::string& s) : s_(s) {}
  String(char c) : s_(1, c) {}
  String(int v) : s_(std::to_string(v)) {}

  const char* c_str() const { return s_.c_str(); }
  size_t length() const { return s_.length(); }
  bool isEmpty() const { return s_.empty(); }
  char operator[](size_t i) const { return s_[i]; }
  char& operator[](size_t i) { return s_[i]; }

  String substring(size_t begin) const {
    if (begin >= s_.size()) return String("");
    return String(s_.substr(begin));
  }
  String substring(size_t begin, size_t end) const {
    if (begin >= s_.size() || end <= begin) return String("");
    if (end > s_.size()) end = s_.size();
    return String(s_.substr(begin, end - begin));
  }

  bool startsWith(const char* prefix) const {
    if (!prefix) return false;
    size_t n = std::strlen(prefix);
    return s_.size() >= n && s_.compare(0, n, prefix) == 0;
  }
  bool startsWith(const String& prefix) const { return startsWith(prefix.c_str()); }

  bool endsWith(const char* suffix) const {
    if (!suffix) return false;
    size_t n = std::strlen(suffix);
    return s_.size() >= n && s_.compare(s_.size() - n, n, suffix) == 0;
  }
  bool endsWith(const String& suffix) const { return endsWith(suffix.c_str()); }

  int indexOf(char c, size_t from = 0) const {
    size_t p = s_.find(c, from);
    return p == std::string::npos ? -1 : static_cast<int>(p);
  }
  int indexOf(const char* sub, size_t from = 0) const {
    size_t p = s_.find(sub ? sub : "", from);
    return p == std::string::npos ? -1 : static_cast<int>(p);
  }
  int lastIndexOf(char c) const {
    size_t p = s_.rfind(c);
    return p == std::string::npos ? -1 : static_cast<int>(p);
  }

  void trim() {
    size_t a = 0;
    while (a < s_.size() && std::isspace(static_cast<unsigned char>(s_[a]))) ++a;
    size_t b = s_.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s_[b - 1]))) --b;
    s_ = s_.substr(a, b - a);
  }

  void toLowerCase() {
    for (char& c : s_) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }

  void remove(size_t index, size_t count = 1) {
    if (index < s_.size()) s_.erase(index, count);
  }

  void replace(const char* from, const char* to) {
    if (!from || !*from) return;
    std::string f(from), t(to ? to : "");
    size_t pos = 0;
    while ((pos = s_.find(f, pos)) != std::string::npos) {
      s_.replace(pos, f.size(), t);
      pos += t.size();
    }
  }

  String& operator+=(char c) { s_.push_back(c); return *this; }
  String& operator+=(const char* rhs) { if (rhs) s_ += rhs; return *this; }
  String& operator+=(const String& rhs) { s_ += rhs.s_; return *this; }

  friend String operator+(const String& a, const String& b) { return String(a.s_ + b.s_); }
  friend String operator+(const String& a, const char* b) { return String(a.s_ + (b ? b : "")); }
  friend String operator+(const char* a, const String& b) { return String(std::string(a ? a : "") + b.s_); }
  friend String operator+(const String& a, char b) { return String(a.s_ + b); }

  bool operator==(const String& o) const { return s_ == o.s_; }
  bool operator==(const char* o) const { return s_ == (o ? o : ""); }
  bool operator!=(const String& o) const { return s_ != o.s_; }
  bool operator!=(const char* o) const { return s_ != (o ? o : ""); }
  bool operator<(const String& o) const { return s_ < o.s_; }
  bool operator>(const String& o) const { return s_ > o.s_; }

 private:
  std::string s_;
};

inline unsigned long millis() { return 0; }
inline void delay(unsigned long) {}
inline void setCpuFrequencyMhz(uint32_t) {}
